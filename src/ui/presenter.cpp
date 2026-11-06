#include "ui/presenter.hpp"

#include <SDL3/SDL.h>

#include <cstring>
#include <unordered_map>
#include <vector>

namespace mf::ui {

namespace {

// The shape shader. Its coverage math mirrors shade() in draw_list.cpp; a
// change to one needs the same change in the other.
constexpr const char* kShaderMsl = R"msl(
#include <metal_stdlib>
using namespace metal;

struct Shape {
    float4 rect   [[attribute(0)]];
    float4 radii  [[attribute(1)]];
    float4 fill0  [[attribute(2)]];
    float4 fill1  [[attribute(3)]];
    float4 stroke [[attribute(4)]];
    float4 params [[attribute(5)]];  // stroke width, kind, soft, round
    float4 clip   [[attribute(6)]];
    float4 uv     [[attribute(7)]];
    float4 extra  [[attribute(8)]];  // p2.xy, line width
};

struct Uniforms {
    float2 viewport;
};

struct VOut {
    float4 pos [[position]];
    float2 p;
    float4 rect   [[flat]];
    float4 radii  [[flat]];
    float4 fill0  [[flat]];
    float4 fill1  [[flat]];
    float4 stroke [[flat]];
    float4 params [[flat]];
    float4 clip   [[flat]];
    float4 uv     [[flat]];
    float4 extra  [[flat]];
};

vertex VOut vs_main(Shape s [[stage_in]], uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]]) {
    float2 corner = float2(float(vid & 1u), float(vid >> 1u));
    float margin = 1.0 + (int(s.params.y) == 1 ? s.params.z : 0.0);
    float2 lo = s.rect.xy - margin, hi = s.rect.zw + margin;
    float2 p = mix(lo, hi, corner);
    VOut o;
    o.pos = float4(p.x / u.viewport.x * 2.0 - 1.0, 1.0 - p.y / u.viewport.y * 2.0, 0.0, 1.0);
    o.p = p;
    o.rect = s.rect;
    o.radii = s.radii;
    o.fill0 = s.fill0;
    o.fill1 = s.fill1;
    o.stroke = s.stroke;
    o.params = s.params;
    o.clip = s.clip;
    o.uv = s.uv;
    o.extra = s.extra;
    return o;
}

float sdRoundBox(float2 p, float4 rect, float4 radii) {
    float2 c = (rect.xy + rect.zw) * 0.5;
    float2 b = (rect.zw - rect.xy) * 0.5;
    float2 q = p - c;
    // radii: top-left, top-right, bottom-right, bottom-left; y grows downward
    float r = q.x > 0.0 ? (q.y > 0.0 ? radii.z : radii.y) : (q.y > 0.0 ? radii.w : radii.x);
    r = min(r, min(b.x, b.y));
    float2 a = abs(q) - b + r;
    return length(max(a, 0.0)) + min(max(a.x, a.y), 0.0) - r;
}

float sdSegment(float2 p, float2 a, float2 b, float hw, bool round) {
    float2 ab = b - a;
    float l = length(ab);
    if (l < 1e-5) return length(p - a) - hw;
    float2 dir = ab / l;
    float2 ap = p - a;
    if (round) {
        float t = clamp(dot(ap, dir), 0.0, l);
        return length(ap - dir * t) - hw;
    }
    float along = dot(ap, dir);
    float dx = max(-along, along - l);
    float dy = abs(dir.x * ap.y - dir.y * ap.x) - hw;
    return length(max(float2(dx, dy), 0.0)) + min(max(dx, dy), 0.0);
}

float sdTriangle(float2 p, float2 p0, float2 p1, float2 p2) {
    float2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    float2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    float2 pq0 = v0 - e0 * clamp(dot(v0, e0) / dot(e0, e0), 0.0, 1.0);
    float2 pq1 = v1 - e1 * clamp(dot(v1, e1) / dot(e1, e1), 0.0, 1.0);
    float2 pq2 = v2 - e2 * clamp(dot(v2, e2) / dot(e2, e2), 0.0, 1.0);
    float s = e0.x * e2.y - e0.y * e2.x > 0.0 ? 1.0 : -1.0;
    float dx = min(min(dot(pq0, pq0), dot(pq1, pq1)), dot(pq2, pq2));
    float dy = min(min(s * (v0.x * e0.y - v0.y * e0.x), s * (v1.x * e1.y - v1.y * e1.x)), s * (v2.x * e2.y - v2.y * e2.x));
    return -sqrt(dx) * sign(dy);
}

float sdDiamond(float2 p, float4 rect) {
    float hx = (rect.z - rect.x) * 0.5, hy = (rect.w - rect.y) * 0.5;
    if (hx <= 0.0 || hy <= 0.0) return 1e9;
    float2 q = abs(p - (rect.xy + rect.zw) * 0.5);
    return (q.x / hx + q.y / hy - 1.0) * (hx * hy / sqrt(hx * hx + hy * hy));
}

float coverage(float d) { return clamp(0.5 - d, 0.0, 1.0); }

float4 premul(float4 c, float cov) {
    float a = c.a * cov;
    return float4(c.rgb * a, a);
}

fragment float4 fs_main(VOut in [[stage_in]],
                        texture2d<float> atlas [[texture(0)]], texture2d<float> image [[texture(1)]],
                        sampler atlasSampler [[sampler(0)]], sampler imageSampler [[sampler(1)]]) {
    float2 p = in.p;
    if (p.x < in.clip.x || p.y < in.clip.y || p.x >= in.clip.z || p.y >= in.clip.w) return float4(0.0);
    int kind = int(in.params.y);
    if (kind == 0) {
        float d = sdRoundBox(p, in.rect, in.radii);
        float outer = coverage(d);
        float inner = in.params.x > 0.0 ? coverage(d + in.params.x) : outer;
        float t = in.rect.w > in.rect.y ? clamp((p.y - in.rect.y) / (in.rect.w - in.rect.y), 0.0, 1.0) : 0.0;
        float4 f = mix(in.fill0, in.fill1, t);
        return premul(f, inner) + premul(in.stroke, outer - inner);
    }
    if (kind == 1) {
        float d = sdRoundBox(p, in.rect, in.radii);
        float soft = in.params.z;
        float t = soft > 0.0 ? clamp(d / soft, 0.0, 1.0) : (d > 0.0 ? 1.0 : 0.0);
        return premul(in.fill0, (1.0 - t) * (1.0 - t));
    }
    if (kind == 2) return premul(in.fill0, coverage(sdSegment(p, in.uv.xy, in.uv.zw, in.extra.z * 0.5, in.params.w > 0.0)));
    if (kind == 3) return premul(in.fill0, coverage(sdTriangle(p, in.uv.xy, in.uv.zw, in.extra.xy)));
    if (kind == 4) return premul(in.fill0, coverage(sdDiamond(p, in.rect)));
    if (p.x < in.rect.x || p.y < in.rect.y || p.x >= in.rect.z || p.y >= in.rect.w) return float4(0.0);
    float2 f = (p - in.rect.xy) / (in.rect.zw - in.rect.xy);
    float2 uv = mix(in.uv.xy, in.uv.zw, f);
    if (kind == 5) return premul(in.fill0, atlas.sample(atlasSampler, uv).r);
    if (kind == 6) return image.sample(imageSampler, uv) * in.fill0.a;
    if (kind == 7) return premul(in.fill0, 1.0 - coverage(sdRoundBox(p, in.uv, in.radii)));
    return float4(0.0);
}
)msl";

struct GpuImage {
    SDL_GPUTexture* tex = nullptr;
    int w = 0, h = 0;
    uint64_t version = 0;
    uint64_t lastFrame = 0;
};

class GpuPresenter final : public Presenter {
public:
    GpuPresenter(SDL_Window* w, SDL_GPUDevice* d) : window_(w), dev_(d) {}
    ~GpuPresenter() override {
        SDL_WaitForGPUIdle(dev_);
        for (auto& [id, img] : images_) SDL_ReleaseGPUTexture(dev_, img.tex);
        if (atlas_) SDL_ReleaseGPUTexture(dev_, atlas_);
        if (dummy_) SDL_ReleaseGPUTexture(dev_, dummy_);
        if (instances_) SDL_ReleaseGPUBuffer(dev_, instances_);
        if (staging_) SDL_ReleaseGPUTransferBuffer(dev_, staging_);
        if (nearest_) SDL_ReleaseGPUSampler(dev_, nearest_);
        if (linear_) SDL_ReleaseGPUSampler(dev_, linear_);
        if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(dev_, pipeline_);
        SDL_ReleaseWindowFromGPUDevice(dev_, window_);
        SDL_DestroyGPUDevice(dev_);
    }

    const char* name() const override { return "gpu"; }

    bool init(std::string* err) {
        SDL_SetGPUSwapchainParameters(dev_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC);
        SDL_GPUShaderCreateInfo vs{};
        vs.code = reinterpret_cast<const Uint8*>(kShaderMsl);
        vs.code_size = std::strlen(kShaderMsl);
        vs.entrypoint = "vs_main";
        vs.format = SDL_GPU_SHADERFORMAT_MSL;
        vs.stage = SDL_GPU_SHADERSTAGE_VERTEX;
        vs.num_uniform_buffers = 1;
        SDL_GPUShaderCreateInfo fs = vs;
        fs.entrypoint = "fs_main";
        fs.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        fs.num_uniform_buffers = 0;
        fs.num_samplers = 2;
        SDL_GPUShader* v = SDL_CreateGPUShader(dev_, &vs);
        SDL_GPUShader* f = v ? SDL_CreateGPUShader(dev_, &fs) : nullptr;
        if (!v || !f) {
            if (err) *err = std::string("cannot compile the UI shader: ") + SDL_GetError();
            if (v) SDL_ReleaseGPUShader(dev_, v);
            return false;
        }

        SDL_GPUVertexBufferDescription buf{};
        buf.slot = 0;
        buf.pitch = sizeof(Shape);
        buf.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
        SDL_GPUVertexAttribute attrs[9];
        for (Uint32 i = 0; i < 9; ++i) attrs[i] = {i, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, i * 16};
        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GetGPUSwapchainTextureFormat(dev_, window_);
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = v;
        pi.fragment_shader = f;
        pi.vertex_input_state.vertex_buffer_descriptions = &buf;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = attrs;
        pi.vertex_input_state.num_vertex_attributes = 9;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.color_target_descriptions = &target;
        pi.target_info.num_color_targets = 1;
        pipeline_ = SDL_CreateGPUGraphicsPipeline(dev_, &pi);
        SDL_ReleaseGPUShader(dev_, v);
        SDL_ReleaseGPUShader(dev_, f);
        if (!pipeline_) {
            if (err) *err = std::string("cannot create the UI pipeline: ") + SDL_GetError();
            return false;
        }

        SDL_GPUSamplerCreateInfo si{};
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        nearest_ = SDL_CreateGPUSampler(dev_, &si);
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        linear_ = SDL_CreateGPUSampler(dev_, &si);
        dummy_ = createTexture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 1, 1);
        if (!nearest_ || !linear_ || !dummy_) {
            if (err) *err = std::string("cannot create UI textures: ") + SDL_GetError();
            return false;
        }
        return true;
    }

    void present(const DrawList& list) override {
        ++frame_;
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev_);
        if (!cmd) return;
        SDL_GPUTexture* target = nullptr;
        Uint32 tw = 0, th = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &target, &tw, &th) || !target) {
            SDL_SubmitGPUCommandBuffer(cmd);
            return;
        }

        // Uploads: instances, the glyph atlas, and image textures.
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        size_t bytes = list.shapes.size() * sizeof(Shape);
        if (bytes > 0) {
            if (bytes > capacity_) {
                if (instances_) SDL_ReleaseGPUBuffer(dev_, instances_);
                if (staging_) SDL_ReleaseGPUTransferBuffer(dev_, staging_);
                capacity_ = std::max<size_t>(bytes * 2, 64 * 1024);
                SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_VERTEX, Uint32(capacity_), 0};
                instances_ = SDL_CreateGPUBuffer(dev_, &bi);
                SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(capacity_), 0};
                staging_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
            }
            void* dst = SDL_MapGPUTransferBuffer(dev_, staging_, true);
            std::memcpy(dst, list.shapes.data(), bytes);
            SDL_UnmapGPUTransferBuffer(dev_, staging_);
            SDL_GPUTransferBufferLocation src{staging_, 0};
            SDL_GPUBufferRegion region{instances_, 0, Uint32(bytes)};
            SDL_UploadToGPUBuffer(copy, &src, &region, true);
        }
        if (list.atlas && (list.atlas->version != atlasVersion_ || !atlas_)) {
            if (!atlas_ || atlasSize_ != list.atlas->size) {
                if (atlas_) SDL_ReleaseGPUTexture(dev_, atlas_);
                atlas_ = createTexture(SDL_GPU_TEXTUREFORMAT_R8_UNORM, list.atlas->size, list.atlas->size);
                atlasSize_ = list.atlas->size;
            }
            upload(copy, atlas_, list.atlas->alpha.data(), list.atlas->size, list.atlas->size, 1);
            atlasVersion_ = list.atlas->version;
        }
        for (const Batch& b : list.batches) {
            if (!b.image || !b.image->valid()) continue;
            GpuImage& g = images_[b.image->id()];
            g.lastFrame = frame_;
            if (g.tex && g.version == b.image->version()) continue;
            if (!g.tex || g.w != b.image->w() || g.h != b.image->h()) {
                if (g.tex) SDL_ReleaseGPUTexture(dev_, g.tex);
                g.tex = createTexture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, b.image->w(), b.image->h());
                g.w = b.image->w();
                g.h = b.image->h();
            }
            if (g.tex) upload(copy, g.tex, b.image->image().px.data(), g.w, g.h, 4);
            g.version = b.image->version();
        }
        SDL_EndGPUCopyPass(copy);

        SDL_GPUColorTargetInfo ct{};
        ct.texture = target;
        const Color& c = list.clear;
        ct.clear_color = {c.r * c.a, c.g * c.a, c.b * c.a, c.a};
        ct.load_op = SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        if (bytes > 0 && atlas_) {
            SDL_BindGPUGraphicsPipeline(pass, pipeline_);
            float viewport[2] = {float(list.width > 0 ? list.width : tw), float(list.height > 0 ? list.height : th)};
            SDL_PushGPUVertexUniformData(cmd, 0, viewport, sizeof(viewport));
            for (const Batch& b : list.batches) {
                if (b.count == 0) continue;
                SDL_GPUBufferBinding vb{instances_, Uint32(b.first * sizeof(Shape))};
                SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
                SDL_GPUTexture* image = dummy_;
                if (b.image)
                    if (auto it = images_.find(b.image->id()); it != images_.end() && it->second.tex) image = it->second.tex;
                SDL_GPUTextureSamplerBinding tex[2] = {{atlas_, nearest_}, {image, linear_}};
                SDL_BindGPUFragmentSamplers(pass, 0, tex, 2);
                SDL_DrawGPUPrimitives(pass, 4, b.count, 0, 0);
            }
        }
        SDL_EndGPURenderPass(pass);
        SDL_SubmitGPUCommandBuffer(cmd);

        // Textures not drawn for a while go away; their Texture may be gone.
        std::erase_if(images_, [&](auto& kv) {
            if (frame_ - kv.second.lastFrame < 120) return false;
            SDL_ReleaseGPUTexture(dev_, kv.second.tex);
            return true;
        });
    }

private:
    SDL_GPUTexture* createTexture(SDL_GPUTextureFormat fmt, int w, int h) {
        SDL_GPUTextureCreateInfo ti{};
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = fmt;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = Uint32(w);
        ti.height = Uint32(h);
        ti.layer_count_or_depth = 1;
        ti.num_levels = 1;
        return SDL_CreateGPUTexture(dev_, &ti);
    }

    void upload(SDL_GPUCopyPass* copy, SDL_GPUTexture* tex, const uint8_t* data, int w, int h, int bpp) {
        Uint32 size = Uint32(w) * Uint32(h) * Uint32(bpp);
        SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
        SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
        if (!tb) return;
        void* dst = SDL_MapGPUTransferBuffer(dev_, tb, false);
        std::memcpy(dst, data, size);
        SDL_UnmapGPUTransferBuffer(dev_, tb);
        SDL_GPUTextureTransferInfo src{tb, 0, Uint32(w), Uint32(h)};
        SDL_GPUTextureRegion region{};
        region.texture = tex;
        region.w = Uint32(w);
        region.h = Uint32(h);
        region.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &region, false);
        SDL_ReleaseGPUTransferBuffer(dev_, tb);
    }

    SDL_Window* window_;
    SDL_GPUDevice* dev_;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUSampler* nearest_ = nullptr;
    SDL_GPUSampler* linear_ = nullptr;
    SDL_GPUTexture* dummy_ = nullptr;
    SDL_GPUTexture* atlas_ = nullptr;
    int atlasSize_ = 0;
    uint64_t atlasVersion_ = 0;
    SDL_GPUBuffer* instances_ = nullptr;
    SDL_GPUTransferBuffer* staging_ = nullptr;
    size_t capacity_ = 0;
    std::unordered_map<uint64_t, GpuImage> images_;
    uint64_t frame_ = 0;
};

class CpuPresenter final : public Presenter {
public:
    CpuPresenter(SDL_Renderer* r) : r_(r) {}
    ~CpuPresenter() override {
        if (tex_) SDL_DestroyTexture(tex_);
        SDL_DestroyRenderer(r_);
    }
    const char* name() const override { return "cpu"; }

    void present(const DrawList& list) override {
        rasterize(list, frame_);
        if (frame_.empty()) return;
        if (!tex_ || w_ != frame_.w || h_ != frame_.h) {
            if (tex_) SDL_DestroyTexture(tex_);
            tex_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, frame_.w, frame_.h);
            w_ = frame_.w;
            h_ = frame_.h;
        }
        if (!tex_) return;
        SDL_UpdateTexture(tex_, nullptr, frame_.px.data(), frame_.w * 4);
        SDL_RenderTexture(r_, tex_, nullptr, nullptr);
        SDL_RenderPresent(r_);
    }

private:
    SDL_Renderer* r_;
    SDL_Texture* tex_ = nullptr;
    int w_ = 0, h_ = 0;
    Image frame_;
};

}  // namespace

std::unique_ptr<Presenter> createGpuPresenter(SDL_Window* window, std::string* err) {
    SDL_GPUDevice* dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
    if (!dev) {
        if (err) *err = std::string("no GPU device: ") + SDL_GetError();
        return nullptr;
    }
    if (!SDL_ClaimWindowForGPUDevice(dev, window)) {
        if (err) *err = std::string("cannot use the window for the GPU: ") + SDL_GetError();
        SDL_DestroyGPUDevice(dev);
        return nullptr;
    }
    auto p = std::make_unique<GpuPresenter>(window, dev);
    if (!p->init(err)) return nullptr;
    return p;
}

std::unique_ptr<Presenter> createCpuPresenter(SDL_Window* window, std::string* err) {
    SDL_Renderer* r = SDL_CreateRenderer(window, nullptr);
    if (!r) {
        if (err) *err = std::string("cannot create a renderer: ") + SDL_GetError();
        return nullptr;
    }
    SDL_SetRenderVSync(r, 1);
    return std::make_unique<CpuPresenter>(r);
}

}  // namespace mf::ui
