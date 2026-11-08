#include "engine/frame_renderer.hpp"
#include "fixtures.hpp"
#include "media/decoder.hpp"
#include "model/edit.hpp"
#include "render/compositor.hpp"
#include "render/raster.hpp"
#include "render/scopes.hpp"

#include <fmt/format.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <thread>

using namespace mf;

namespace {

struct Px {
    int r, g, b, a;
};

Px px(const Image& img, int x, int y) {
    const uint8_t* p = img.at(x, y);
    return {p[0], p[1], p[2], p[3]};
}

#define EXPECT_PX(img, x, y, R, G, B, tol)                  \
    do {                                                    \
        Px p_ = px(img, x, y);                              \
        EXPECT_NEAR(p_.r, R, tol) << "at " << x << "," << y; \
        EXPECT_NEAR(p_.g, G, tol) << "at " << x << "," << y; \
        EXPECT_NEAR(p_.b, B, tol) << "at " << x << "," << y; \
    } while (0)

Project smallProject() {
    Project p = Project::makeDefault();
    p.script = "";
    p.settings.width = 64;
    p.settings.height = 32;
    return p;
}

Id addSolid(Project& p, const char* track, double start, double dur, Color c) {
    Clip clip;
    clip.kind = ClipKind::Solid;
    clip.track = p.findTrackByName(track)->id;
    clip.start = start;
    clip.duration = dur;
    Id id = edit::addClip(p, clip);
    edit::setPropConstant(p, id, "color", c);
    return id;
}

struct Fixture {
    MediaCache cache;
    FrameRenderer renderer{cache};
    Evaluator ev;
    std::shared_ptr<Image> render(const Project& p, double t, int w = 64, int h = 32) {
        ev.setProject(p);
        return renderer.render(ev, t, w, h);
    }
};

const Color red{1, 0, 0, 1}, blue{0, 0, 1, 1}, white = Color::gray(1);

}  // namespace

TEST(Render, PolygonCoverageIsExactOnPixelEdges) {
    Image img(8, 4);
    Vec2 pts[4] = {{1.5f, 0}, {3.5f, 0}, {3.5f, 4}, {1.5f, 4}};
    fillPolygon(img, pts, white);
    EXPECT_EQ(px(img, 0, 1).a, 0);
    EXPECT_NEAR(px(img, 1, 1).a, 128, 1);
    EXPECT_EQ(px(img, 2, 1).a, 255);
    EXPECT_NEAR(px(img, 3, 1).a, 128, 1);
    EXPECT_EQ(px(img, 4, 1).a, 0);
}

TEST(Render, PolygonCoverageAtImageSidesMatchesAWiderImage) {
    // Slanted edges leave the image on both sides; the visible columns must
    // match the same columns of an image wide enough to hold the polygon.
    Vec2 narrow[5] = {{-9.3f, 2.2f}, {14.6f, -3.1f}, {31.7f, 9.4f}, {12.2f, 23.6f}, {-6.1f, 17.8f}};
    Vec2 wide[5];
    for (int i = 0; i < 5; ++i) wide[i] = {narrow[i].x + 20, narrow[i].y};
    Image actual(24, 20), expected(64, 20);
    fillPolygon(actual, narrow, white);
    fillPolygon(expected, wide, white);
    int worst = 0;
    for (int y = 0; y < actual.h; ++y)
        for (int x = 0; x < actual.w; ++x)
            worst = std::max(worst, std::abs(int(px(actual, x, y).a) - px(expected, x + 20, y).a));
    EXPECT_LE(worst, 1);
}

TEST(Render, OutlinesMatchNearestCoveredPixelAtOddDimensions) {
    for (auto [w, h] : {std::pair{13, 7}, std::pair{5, 19}, std::pair{1, 1}}) {
        Image mask(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) mask.at(x, y)[3] = (x * 7 + y * 11) % 5 == 0 ? 255 : 63;
        auto actual = outlineOf(mask, 2.5f, Color::gray(1));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                float distance = 1e20f;
                for (int sy = 0; sy < h; ++sy)
                    for (int sx = 0; sx < w; ++sx)
                        if (mask.at(sx, sy)[3] >= 128)
                            distance = std::min(distance, float((sx - x) * (sx - x) + (sy - y) * (sy - y)));
                float alpha = std::max(std::clamp(3.0f - std::sqrt(distance), 0.0f, 1.0f), mask.at(x, y)[3] / 255.0f);
                EXPECT_EQ(actual.at(x, y)[3], uint8_t(alpha * 255 + .5f));
            }
    }
    EXPECT_TRUE(outlineOf(Image(0, 7), 3, Color::gray(1)).empty());
}

TEST(Render, RectanglesMatchPolygonCoverageWithFractionalEdgesAndClipping) {
    uint32_t random = 17;
    auto next = [&] {
        random = random * 1664525u + 1013904223u;
        return float(int(random >> 16) % 800 - 300) / 13;
    };
    for (int i = 0; i < 256; ++i) {
        float x = next(), y = next(), w = next(), h = next();
        Color color{0.9f, 0.3f, 0.6f, i % 3 == 0 ? 1.0f : 0.37f};
        Image expected(37, 29), actual(37, 29);
        fill(actual, Color{0.2f, 0.6f, 0.4f, 0.7f});
        expected = actual;
        Vec2 points[4] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
        fillPolygon(expected, points, color);
        DrawList list;
        DrawCmd command;
        command.type = DrawCmd::Type::Rect;
        command.a = x;
        command.b = y;
        command.c = w;
        command.d = h;
        command.color = color;
        list.cmds.push_back(command);
        drawList(actual, list, 1);
        int worst = 0;
        for (size_t channel = 0; channel < actual.bytes(); ++channel)
            worst = std::max(worst, std::abs(int(actual.px[channel]) - expected.px[channel]));
        EXPECT_LE(worst, 1) << "rectangle " << x << ',' << y << ',' << w << ',' << h;
    }
}

TEST(Render, SolidTransformOpacityAndBackground) {
    Project p = smallProject();
    p.settings.background = Color::gray(0.0f);
    Id id = addSolid(p, "V1", 0, 2, red);
    edit::setPropConstant(p, id, "scale", 0.5);
    edit::setPropConstant(p, id, "x", 8.0);
    Fixture f;
    auto img = f.render(p, 1);
    EXPECT_PX(*img, 40, 16, 255, 0, 0, 1);  // center shifted right by 8
    EXPECT_PX(*img, 2, 2, 0, 0, 0, 0);       // outside the half-size layer
    EXPECT_PX(*img, 20, 16, 0, 0, 0, 0);

    edit::setPropConstant(p, id, "opacity", 0.5);
    img = f.render(p, 1);
    EXPECT_PX(*img, 40, 16, 128, 0, 0, 1);

    // Outside the clip's time range, only the background shows.
    img = f.render(p, 3);
    EXPECT_PX(*img, 40, 16, 0, 0, 0, 0);
}

TEST(Render, PreviewScaleUsesProjectUnits) {
    Project p = smallProject();
    Id id = addSolid(p, "V1", 0, 2, red);
    edit::setPropConstant(p, id, "scale", 0.5);
    edit::setPropConstant(p, id, "x", 16.0);
    Fixture f;
    auto img = f.render(p, 0, 32, 16);  // half size: x offset becomes 8 output pixels
    EXPECT_EQ(img->w, 32);
    EXPECT_PX(*img, 24, 8, 255, 0, 0, 1);
    EXPECT_PX(*img, 13, 8, 0, 0, 0, 0);
}

TEST(Render, RotationAndHigherTracksDrawOnTop) {
    Project p = smallProject();
    addSolid(p, "V1", 0, 2, red);
    Id top = addSolid(p, "V2", 0, 2, blue);
    edit::setPropConstant(p, top, "scale", 0.25);
    edit::setPropConstant(p, top, "rotation", 45.0);
    Fixture f;
    auto img = f.render(p, 0);
    EXPECT_PX(*img, 32, 16, 0, 0, 255, 1);
    EXPECT_PX(*img, 2, 2, 255, 0, 0, 1);
    // A 16x8 box rotated 45 degrees reaches about 5.7 px from center along x.
    EXPECT_PX(*img, 32 + 4, 16, 0, 0, 255, 1);
    EXPECT_PX(*img, 32 + 8, 16, 255, 0, 0, 1);
}

TEST(Render, BlendModes) {
    Project p = smallProject();
    addSolid(p, "V1", 0, 2, Color::gray(0.5f));
    Id top = addSolid(p, "V2", 0, 2, Color::gray(0.5f));
    Fixture f;
    edit::setPropConstant(p, top, "blend", std::string("add"));
    EXPECT_PX(*f.render(p, 0), 5, 5, 255, 255, 255, 1);
    edit::setPropConstant(p, top, "blend", std::string("multiply"));
    EXPECT_PX(*f.render(p, 0), 5, 5, 64, 64, 64, 1);
    edit::setPropConstant(p, top, "blend", std::string("screen"));
    EXPECT_PX(*f.render(p, 0), 5, 5, 191, 191, 191, 1);
}

TEST(Render, AlignedOpaqueLayerCopiesEveryChannelValueAndClips) {
    Image src(256, 4);
    for (int y = 0; y < src.h; ++y) for (int x = 0; x < src.w; ++x) {
        uint8_t* s = src.at(x, y);
        s[0] = uint8_t(x);
        s[1] = uint8_t(255 - x);
        s[2] = uint8_t(x * 73 + y);
        s[3] = 255;
    }
    for (auto [left, top] : {std::pair{0, 0}, {-43, -2}, {17, 5}, {400, 0}}) {
        Image actual(279, 8);
        fill(actual, Color{0.2f, 0.4f, 0.6f, 0.5f});
        Image expected = actual;
        for (int y = 0; y < src.h; ++y) for (int x = 0; x < src.w; ++x) {
            if (x + left >= 0 && x + left < actual.w && y + top >= 0 && y + top < actual.h)
                std::copy_n(src.at(x, y), 4, expected.at(x + left, y + top));
        }
        drawLayer(actual, src, Placement{left + src.w / 2.0, top + src.h / 2.0}, 1, Blend::Normal);
        EXPECT_EQ(actual.px, expected.px);
    }
}

TEST(Render, AlignedLayerBlendsAlphaOpacityAndModes) {
    const std::array<uint8_t, 4> alpha{0, 64, 128, 255};
    Image src(4, 1);
    for (int x = 0; x < src.w; ++x) {
        src.at(x, 0)[0] = alpha[x];
        src.at(x, 0)[3] = alpha[x];
    }
    for (float opacity : {0.0f, 0.5f, 1.0f}) {
        for (Blend blend : {Blend::Normal, Blend::Add, Blend::Multiply, Blend::Screen}) {
            Image dst(4, 1);
            fill(dst, Color{0, 0, 1, 1});
            drawLayer(dst, src, Placement{2, 0.5}, opacity, blend);
            for (int x = 0; x < dst.w; ++x) {
                int strength = int(std::lround(alpha[x] * opacity));
                int remaining = int(std::lround(255.0f - alpha[x] * opacity));
                EXPECT_EQ(px(dst, x, 0).r, blend == Blend::Multiply ? 0 : strength);
                EXPECT_EQ(px(dst, x, 0).g, 0);
                EXPECT_EQ(px(dst, x, 0).b, blend == Blend::Normal || blend == Blend::Multiply ? remaining : 255);
                EXPECT_EQ(px(dst, x, 0).a, 255);
            }
        }
    }
}

TEST(Render, ImageStorageSurvivesCopiesMovesAndResizes) {
    Image original(65, 33);
    for (size_t i = 0; i < original.px.size(); ++i) original.px[i] = uint8_t(i * 73);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(original.px.data()) % detail::pixelAlignment(), 0u);
    Image copy = original;
    EXPECT_EQ(copy.px, original.px);
    EXPECT_NE(copy.px.data(), original.px.data());
    Image moved = std::move(copy);
    EXPECT_EQ(moved.px, original.px);
    moved.resize(257, 127);
    EXPECT_EQ(moved.bytes(), size_t(257 * 127 * 4));
    EXPECT_TRUE(std::ranges::all_of(moved.px, [](uint8_t v) { return v == 0; }));
    EXPECT_EQ(reinterpret_cast<uintptr_t>(moved.px.data()) % detail::pixelAlignment(), 0u);
    moved.resize(1, 1);
    EXPECT_EQ(moved.px.size(), 4u);
    EXPECT_TRUE(std::ranges::all_of(moved.px, [](uint8_t v) { return v == 0; }));
}

TEST(Render, NegativeScaleMirrorsLayersAndSolidFallback) {
    Image source(8, 4), actual(8, 4);
    for (int y = 0; y < source.h; ++y)
        for (int x = 0; x < source.w; ++x) {
            auto* p = source.at(x, y);
            p[0] = uint8_t(x * 30);
            p[1] = uint8_t(y * 60);
            p[3] = 255;
        }
    drawLayer(actual, source, Placement{4, 2, -1, -1}, 1, Blend::Normal);
    for (int y = 0; y < actual.h; ++y)
        for (int x = 0; x < actual.w; ++x)
            for (int c = 0; c < 4; ++c) EXPECT_EQ(actual.at(x, y)[c], source.at(7 - x, 3 - y)[c]);
    EXPECT_FALSE(drawSolidLayer(actual, Placement{4, 2, -1, 1}, 8, 4, Color{1, 0, 0, 1}, 1, Blend::Normal));
}

TEST(Render, RecycledImageStorageIsZeroedAndIndependentAcrossThreads) {
    std::array<std::thread, 4> workers;
    for (size_t worker = 0; worker < workers.size(); ++worker) {
        workers[worker] = std::thread([worker] {
            for (int round = 0; round < 32; ++round) {
                Image retained(257, 127);
                const uint8_t value = uint8_t(worker * 32 + round + 1);
                std::fill(retained.px.begin(), retained.px.end(), value);
                for (int reuse = 0; reuse < 4; ++reuse) {
                    Image image(257 + round % 3, 127);
                    EXPECT_TRUE(std::ranges::all_of(image.px, [](uint8_t v) { return v == 0; }));
                    std::fill(image.px.begin(), image.px.end(), uint8_t(value + reuse));
                }
                EXPECT_TRUE(std::ranges::all_of(retained.px, [value](uint8_t v) { return v == value; }));
            }
        });
    }
    for (auto& worker : workers) worker.join();
}

TEST(Render, RetainedImagesSurviveStorageEvictionAndResizing) {
    Image retained(1024, 512);
    std::fill(retained.px.begin(), retained.px.end(), uint8_t(73));
    {
        std::vector<Image> temporary;
        for (int i = 0; i < 40; ++i) {
            temporary.emplace_back(1024 + 2 * i, 512);
            std::fill(temporary.back().px.begin(), temporary.back().px.end(), uint8_t(i + 1));
        }
    }
    for (int i = 0; i < 40; ++i) {
        Image image(1024 + 2 * i, 512);
        EXPECT_TRUE(std::ranges::all_of(image.px, [](uint8_t v) { return v == 0; }));
        image.resize(257, 127);
        std::fill(image.px.begin(), image.px.end(), uint8_t(29));
    }
    EXPECT_TRUE(std::ranges::all_of(retained.px, [](uint8_t v) { return v == 73; }));
}

TEST(Render, VideoEffects) {
    Fixture f;
    auto with = [&](Color c, const char* type, std::vector<std::pair<const char*, Value>> props) {
        Project p = smallProject();
        Id id = addSolid(p, "V1", 0, 2, c);
        Id fx = edit::addEffect(p, id, false, type);
        for (auto& [k, v] : props) edit::setPropConstant(p, fx, k, v);
        return f.render(p, 0);
    };
    EXPECT_PX(*with(white, "invert", {}), 5, 5, 0, 0, 0, 0);
    EXPECT_PX(*with(red, "saturation", {{"amount", 0.0}}), 5, 5, 54, 54, 54, 1);
    EXPECT_PX(*with(Color::gray(0.5f), "brightness_contrast", {{"brightness", 0.25}}), 5, 5, 191, 191, 191, 1);
    EXPECT_PX(*with(Color::gray(0.75f), "brightness_contrast", {{"contrast", 2.0}}), 5, 5, 255, 255, 255, 1);
    EXPECT_PX(*with(Color::gray(0.6f), "threshold", {{"level", 0.5}}), 5, 5, 255, 255, 255, 0);
    EXPECT_PX(*with(Color::gray(0.4f), "threshold", {{"level", 0.5}}), 5, 5, 0, 0, 0, 0);
    EXPECT_PX(*with(white, "tint", {{"color", blue}, {"amount", 1.0}}), 5, 5, 0, 0, 255, 1);
    auto vig = with(white, "vignette", {{"amount", 1.0}, {"softness", 0.5}});
    EXPECT_PX(*vig, 32, 16, 255, 255, 255, 1);
    EXPECT_LT(px(*vig, 0, 0).r, 10);
    // Blur spreads a hard edge inside the layer; layer borders clamp, so full frames do not darken.
    Project p = smallProject();
    p.script = R"(mf.generator("half", function(c) c:clear(gray(0)) c:rect(32, 0, 32, 32, gray(1)) end))";
    Clip gen;
    gen.kind = ClipKind::Generator;
    gen.track = p.findTrackByName("V1")->id;
    gen.duration = 2;
    Id gid = edit::addClip(p, gen);
    edit::setPropConstant(p, gid, "generator", std::string("half"));
    auto sharp = f.render(p, 0);
    EXPECT_EQ(px(*sharp, 30, 16).r, 0);
    EXPECT_EQ(px(*sharp, 33, 16).r, 255);
    Id blurFx = edit::addEffect(p, gid, false, "blur");
    edit::setPropConstant(p, blurFx, "radius", 8.0);
    auto soft = f.render(p, 0);
    EXPECT_GT(px(*soft, 30, 16).r, 20);
    EXPECT_LT(px(*soft, 33, 16).r, 235);
    EXPECT_PX(*soft, 63, 16, 255, 255, 255, 1);
}

TEST(Render, BlurMatchesClampedKernelOnNarrowAndWideImages) {
    for (auto [w, h] : {std::pair{1, 1}, {1, 9}, {11, 1}, {3, 5}, {19, 13}, {67, 33}}) {
        for (int radius : {0, 1, 3, 24}) {
            SCOPED_TRACE(::testing::Message() << w << 'x' << h << " radius " << radius);
            Image actual(w, h);
            uint32_t seed = 17;
            for (auto& c : actual.px) {
                seed = seed * 1664525u + 1013904223u;
                c = uint8_t(seed >> 24);
            }
            Image expected = actual;
            if (radius > 0) {
                const float norm = 1.0f / (2 * radius + 1);
                for (int pass = 0; pass < 6; ++pass) {
                    Image next(w, h);
                    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                        std::array<int, 4> sum{};
                        for (int offset = -radius; offset <= radius; ++offset) {
                            int sx = pass < 3 ? std::clamp(x + offset, 0, w - 1) : x;
                            int sy = pass < 3 ? y : std::clamp(y + offset, 0, h - 1);
                            for (int c = 0; c < 4; ++c) sum[c] += expected.at(sx, sy)[c];
                        }
                        for (int c = 0; c < 4; ++c) next.at(x, y)[c] = uint8_t(sum[c] * norm + 0.5f);
                    }
                    expected = std::move(next);
                }
            }
            applyEffect(actual, "blur", [&](std::string_view name) -> Value {
                return name == "radius" ? Value{double(radius * 2)} : Value{};
            }, 1);
            EXPECT_EQ(actual.px, expected.px);
        }
    }
}

TEST(Render, TransitionsMixAcrossTheCut) {
    Project p = smallProject();
    Id a = addSolid(p, "V1", 0, 2, red);
    Id b = addSolid(p, "V1", 2, 2, blue);
    Id tr = edit::addTransition(p, a, b, "crossfade", 1.0);
    Fixture f;
    // Window is 1.5..2.5; at 2.0 the ease-in-out curve gives a mix of 0.5.
    EXPECT_PX(*f.render(p, 2.0), 5, 5, 128, 0, 128, 2);
    EXPECT_PX(*f.render(p, 1.4), 5, 5, 255, 0, 0, 0);
    EXPECT_PX(*f.render(p, 2.6), 5, 5, 0, 0, 255, 0);
    // Clip A extends past its end inside the window.
    auto late = f.render(p, 2.2);
    EXPECT_GT(px(*late, 5, 5).r, 0);
    EXPECT_GT(px(*late, 5, 5).b, px(*late, 5, 5).r);

    edit::setTransition(p, tr, std::string("wipe"), std::nullopt);
    edit::setPropConstant(p, tr, "softness", 0.0);
    auto wipe = f.render(p, 2.0);  // B covers from the right
    EXPECT_PX(*wipe, 5, 16, 255, 0, 0, 0);
    EXPECT_PX(*wipe, 58, 16, 0, 0, 255, 0);

    edit::setTransition(p, tr, std::string("dip"), std::nullopt);
    EXPECT_PX(*f.render(p, 2.0), 5, 5, 0, 0, 0, 1);

    edit::setTransition(p, tr, std::string("slide"), std::nullopt);
    auto slide = f.render(p, 2.0);  // A pushed half out to the left, B half in from the right
    EXPECT_PX(*slide, 5, 16, 255, 0, 0, 0);
    EXPECT_PX(*slide, 58, 16, 0, 0, 255, 0);
}

TEST(Render, TextAndGeneratorClips) {
    Project p = smallProject();
    p.settings.width = 256;
    p.settings.height = 128;
    Clip text;
    text.kind = ClipKind::Text;
    text.track = p.findTrackByName("V1")->id;
    text.duration = 2;
    Id tid = edit::addClip(p, text);
    edit::setPropConstant(p, tid, "text", std::string("HI"));
    edit::setPropConstant(p, tid, "size", 64.0);
    Fixture f;
    auto img = f.render(p, 0, 256, 128);
    int lit = 0;
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 256; ++x) lit += px(*img, x, y).r > 128;
    EXPECT_GT(lit, 200);
    EXPECT_EQ(px(*img, 2, 2).r, 0);
    EXPECT_EQ(px(*img, 128, 10).r, 0);  // text is centered vertically, so the top stays dark

    Project g = smallProject();
    g.script = R"(
mf.generator("box", function(c)
  c:rect(10, 4, 20, 10, rgb(0, 1, 0))
  c:circle(48, 20, 6, "#0000ff")
end)
)";
    Clip gen;
    gen.kind = ClipKind::Generator;
    gen.track = g.findTrackByName("V1")->id;
    gen.duration = 2;
    Id gid = edit::addClip(g, gen);
    edit::setPropConstant(g, gid, "generator", std::string("box"));
    img = f.render(g, 0);
    EXPECT_PX(*img, 15, 8, 0, 255, 0, 0);
    EXPECT_PX(*img, 48, 20, 0, 0, 255, 0);
    EXPECT_PX(*img, 5, 25, 0, 0, 0, 0);
    EXPECT_TRUE(f.ev.errors().empty());

    edit::setPropConstant(g, gid, "generator", std::string("missing"));
    f.render(g, 0);
    ASSERT_FALSE(f.ev.errors().empty());
    EXPECT_NE(f.ev.errors()[0].message.find("missing"), std::string::npos);
}

TEST(Render, MediaClipShowsTheSourceFrame) {
    if (!fixtures::haveFfmpeg()) GTEST_SKIP() << "ffmpeg CLI not installed";
    Project p = smallProject();
    MediaSource m;
    std::string err;
    ASSERT_TRUE(probeMedia(fixtures::countingVideo(), m, &err)) << err;
    Id mid = edit::addMedia(p, m);
    auto ids = edit::addMediaClips(p, mid, 1.0);
    edit::trimClip(p, ids[0], 1.0, 1.0);  // keep the timeline position
    Clip* c = p.findClip(ids[0]);
    c->in = 0.5;
    Fixture f;
    // Timeline 1.3 -> source 0.8 -> frame 8. The 64x48 source fits the 64x32 frame as 43x32.
    auto img = f.render(p, 1.3);
    double y = 16 + px(*img, 32, 16).g * 219.0 / 255.0;
    EXPECT_NEAR((y - 20) / 7, 8, 0.5);
    EXPECT_EQ(px(*img, 2, 16).a, 255);
    EXPECT_PX(*img, 2, 16, 0, 0, 0, 0);  // pillarbox
}

TEST(Render, KnownOpaqueSourceMatchesAlphaInspectionAcrossTransformsAndBlends) {
    Image source(19, 11);
    for (int y = 0; y < source.h; ++y)
        for (int x = 0; x < source.w; ++x) {
            auto* p = source.at(x, y);
            p[0] = uint8_t(x * 13);
            p[1] = uint8_t(y * 23);
            p[2] = uint8_t(x * 7 + y * 11);
            p[3] = 255;
        }
    for (const Placement at : {Placement{15.5, 10.5}, Placement{2.5, 1.5}, Placement{15.25, 9.75},
                               Placement{13, 8, 1.7, .6, .37}, Placement{3, 17, -.8, 1.2, -.61}})
        for (float opacity : {.37f, 1.0f})
            for (Blend blend : {Blend::Normal, Blend::Add, Blend::Multiply, Blend::Screen}) {
                Image expected(31, 21);
                fill(expected, Color{.2f, .4f, .6f, .7f});
                Image actual = expected;
                drawLayer(expected, source, at, opacity, blend);
                drawLayer(actual, source, at, opacity, blend, true);
                EXPECT_EQ(actual.px, expected.px);
            }
}

TEST(Render, OverwriteStoragePreservesCopyAndZeroInitializationRules) {
    Image image = Image::forOverwrite(19, 11);
    for (size_t i = 0; i < image.px.size(); ++i) image.px[i] = uint8_t(i * 73);
    const Image copy = image;
    EXPECT_EQ(copy.px, image.px);
    EXPECT_NE(copy.px.data(), image.px.data());
    size_t oldSize = image.px.size();
    image.px.resize(oldSize + 37);
    EXPECT_TRUE(std::all_of(image.px.begin() + oldSize, image.px.end(), [](uint8_t byte) { return byte == 0; }));
    image.resize(23, 17);
    EXPECT_TRUE(std::all_of(image.px.begin(), image.px.end(), [](uint8_t byte) { return byte == 0; }));
    Image ordinary(19, 11);
    EXPECT_TRUE(std::all_of(ordinary.px.begin(), ordinary.px.end(), [](uint8_t byte) { return byte == 0; }));
}

TEST(Render, IdentityEffectsPreservePremultipliedBytesAtEveryAlpha) {
    Image original(256, 256);
    for (int alpha = 0; alpha < 256; ++alpha)
        for (int value = 0; value < 256; ++value) {
            auto* pixel = original.at(value, alpha);
            pixel[0] = uint8_t(std::min(value, alpha));
            pixel[1] = uint8_t(std::min((value * 73) % 256, alpha));
            pixel[2] = uint8_t(std::min(255 - value, alpha));
            pixel[3] = uint8_t(alpha);
        }
    for (std::string_view type : {"brightness_contrast", "saturation", "invert", "tint", "vignette", "drop_shadow", "blur"}) {
        SCOPED_TRACE(type);
        ParamFn params = [=](std::string_view name) -> Value {
            if (name == "brightness" || name == "mix" || name == "opacity" || name == "radius") return 0.0;
            if (name == "contrast") return 1.0;
            if (name == "amount") return type == "saturation" ? 1.0 : 0.0;
            if (name == "color") return Color{.7f, .3f, .8f, .6f};
            if (name == "blur") return 17.0;
            if (name == "x") return -6.5;
            if (name == "y") return 8.25;
            return {};
        };
        Image actual = original;
        applyEffect(actual, type, params, .7);
        EXPECT_EQ(actual.px, original.px);
    }
}

TEST(Render, FrameScopesCountLumaAndDensityWithoutChangingColorRounding) {
    Image source(17, 31);
    fill(source, Color::gray(128.0f / 255));
    auto scopes = analyzeFrameScopes(source, Color{.4f, .8f, .6f, 1});
    EXPECT_EQ(scopes.histogram[128], 17u * 31);
    EXPECT_EQ(scopes.waveform.w, 17);
    EXPECT_EQ(scopes.waveform.h, 128);
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 17; ++x) {
            const uint8_t* pixel = scopes.waveform.at(x, y);
            EXPECT_EQ(pixel[3], y == 63 ? 255 : 0);
            if (y == 63) {
                EXPECT_EQ(pixel[0], 102);
                EXPECT_EQ(pixel[1], 204);
                EXPECT_EQ(pixel[2], 153);
            }
        }
    EXPECT_TRUE(analyzeFrameScopes(Image(), Color::gray(1)).waveform.empty());
}

TEST(Render, ThresholdPreservesEveryAlphaByteAndBinaryCutoffs) {
    Image source(256, 256);
    for (int alpha = 0; alpha < 256; ++alpha)
        for (int x = 0; x < 256; ++x) {
            auto* p = source.at(x, alpha);
            p[0] = uint8_t(x % (alpha + 1));
            p[1] = uint8_t((x * 13 + alpha) % (alpha + 1));
            p[2] = uint8_t((x * 7 + 3) % (alpha + 1));
            p[3] = uint8_t(alpha);
        }
    source.at(1, 0)[0] = 71;
    for (float level : {0.0f, .2126f, .5f, .7152f, 1.0f}) {
        Image actual = source;
        applyEffect(actual, "threshold", [=](std::string_view) -> Value { return double(level); }, 1);
        for (int alpha = 0; alpha < 256; ++alpha)
            for (int x = 0; x < 256; ++x) {
                const auto* input = source.at(x, alpha);
                const auto* output = actual.at(x, alpha);
                EXPECT_EQ(output[3], alpha);
                if (alpha == 0) {
                    for (int c = 0; c < 3; ++c) EXPECT_EQ(output[c], input[c]);
                    continue;
                }
                float a = alpha / 255.0f;
                float r = input[0] / 255.0f / a, g = input[1] / 255.0f / a, b = input[2] / 255.0f / a;
                int expected = .2126f * r + .7152f * g + .0722f * b >= level ? alpha : 0;
                for (int c = 0; c < 3; ++c) EXPECT_EQ(output[c], expected);
            }
    }
}

TEST(Render, ScriptClipEffectsRender) {
    Project p = smallProject();
    p.settings.background = Color::gray(0.0f);
    p.script = R"(mf.clip{ track = "V1", kind = "solid", color = "#ff0000", start = 0, duration = 2,
  effects = { { type = "invert", mix = function() return t / 2 end } } })";
    Fixture f;
    auto img = f.render(p, 0);
    EXPECT_PX(*img, 32, 16, 255, 0, 0, 1);
    img = f.render(p, 1);  // half inverted: red (1,0,0) mixes with cyan (0,1,1)
    EXPECT_PX(*img, 32, 16, 128, 128, 128, 2);
}

TEST(Render, AnchorKeepsItsPointInPlace) {
    Project p = smallProject();
    p.settings.background = Color::gray(0.0f);
    // A 64x32 red frame zoomed 2x on the point 16 px right of center: that
    // point stays put, so the left edge moves from x=0 to x=-16 and pixel 0..15 stay red,
    // and the right half grows past the frame.
    Id id = addSolid(p, "V1", 0, 2, red);
    Fixture f;
    edit::setPropConstant(p, id, "scale", 0.5);
    auto img = f.render(p, 1);
    EXPECT_PX(*img, 10, 16, 0, 0, 0, 0);  // centered 32x16 box spans x 16..48
    edit::setPropConstant(p, id, "anchorX", 32.0);
    img = f.render(p, 1);
    // Anchored on the right edge, the half-size box spans x 32..64.
    EXPECT_PX(*img, 30, 16, 0, 0, 0, 0);
    EXPECT_PX(*img, 34, 16, 255, 0, 0, 1);
    EXPECT_PX(*img, 62, 16, 255, 0, 0, 1);
    // At scale 1 and no rotation, the anchor does not move the clip.
    edit::setPropConstant(p, id, "scale", 1.0);
    edit::setPropConstant(p, id, "anchorY", -10.0);
    img = f.render(p, 1);
    EXPECT_PX(*img, 1, 1, 255, 0, 0, 1);
    EXPECT_PX(*img, 62, 30, 255, 0, 0, 1);
}

TEST(Render, ParentsComposePositionScaleRotationAndOpacity) {
    Project p = smallProject();
    p.settings.width = 64;
    p.settings.height = 64;
    p.settings.background = Color::gray(0.0f);
    p.script = R"(
local g = mf.clip{ track = "V1", kind = "group", start = 0, duration = 2, x = 10, y = 4, scale = 2,
                   rotation = 90, opacity = 0.5 }
mf.clip{ track = "V2", kind = "solid", color = "#ff0000", start = 0, duration = 2, parent = g,
         x = 8, scale = 0.125, opacity = function() return 1 end }
)";
    Fixture f;
    auto img = f.render(p, 1, 64, 64);
    ASSERT_TRUE(f.ev.errors().empty()) << f.ev.errors()[0].message;
    // Child center: (8, 0) scaled 2x and turned 90 degrees is (0, 16), plus the
    // group's (10, 4): (10, 20) from the frame center, so pixel (42, 52). Its
    // 64 * 0.125 * 2 = 16 px square spans x 34..50 and y 44..60, at half opacity.
    EXPECT_PX(*img, 42, 52, 128, 0, 0, 2);
    EXPECT_PX(*img, 35, 45, 128, 0, 0, 2);
    EXPECT_PX(*img, 32, 32, 0, 0, 0, 0);
    EXPECT_PX(*img, 42, 41, 0, 0, 0, 0);
    // The group itself draws nothing.
    EXPECT_PX(*img, 10, 10, 0, 0, 0, 0);
}

TEST(Render, ParentByNameAndBadParentsReportErrors) {
    Project p = smallProject();
    p.settings.background = Color::gray(0.0f);
    Clip g;
    g.kind = ClipKind::Group;
    g.track = p.findTrackByName("V1")->id;
    g.duration = 2;
    g.name = "rig";
    Id gid = edit::addClip(p, g);
    edit::setPropConstant(p, gid, "x", 16.0);
    Id child = addSolid(p, "V2", 0, 2, red);
    edit::setPropConstant(p, child, "scale", 0.25);
    edit::setPropConstant(p, child, "parent", std::string("rig"));
    Fixture f;
    auto img = f.render(p, 1);
    EXPECT_TRUE(f.ev.errors().empty());
    EXPECT_PX(*img, 48, 16, 255, 0, 0, 1);  // moved 16 px right with the group
    EXPECT_PX(*img, 32, 16, 0, 0, 0, 0);

    edit::setPropConstant(p, child, "parent", std::string("nobody"));
    f.render(p, 1);
    ASSERT_EQ(f.ev.errors().size(), 1u);
    EXPECT_NE(f.ev.errors()[0].message.find("no parent clip 'nobody'"), std::string::npos);

    // A cycle is reported and ignored.
    edit::setPropConstant(p, child, "parent", std::string("rig"));
    edit::setPropConstant(p, gid, "parent", fmt::format("#{}", child));
    img = f.render(p, 1);
    ASSERT_EQ(f.ev.errors().size(), 2u);
    EXPECT_NE(f.ev.errors()[0].message.find("cycle"), std::string::npos);
    EXPECT_PX(*img, 32, 16, 255, 0, 0, 1);
}
