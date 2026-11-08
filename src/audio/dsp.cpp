#include "audio/dsp.hpp"

extern "C" {
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
}

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <numbers>

namespace mf {

double dbToGain(double db) { return db <= -96 ? 0.0 : std::pow(10.0, db / 20); }

void PeakLimiter::process(float* s, int frames, double ceilingDb, double release) {
    double ceiling = dbToGain(std::min(0.0, ceilingDb));
    double coeff = std::exp(-1.0 / (std::max(1e-3, release) * sr_));
    for (int i = 0; i < frames; ++i) {
        double peak = std::max(std::abs(s[i * 2]), std::abs(s[i * 2 + 1]));
        double target = peak > ceiling ? ceiling / peak : 1.0;
        gain_ = target < gain_ ? target : target + (gain_ - target) * coeff;
        float g = float(gain_);
        s[i * 2] *= g;
        s[i * 2 + 1] *= g;
    }
}

std::string defaultRnnoiseModel() {
    if (const char* m = std::getenv("MESHFRAME_RNNOISE_MODEL"); m && *m) return m;
    const char* home = std::getenv("HOME");
    std::filesystem::path dir = std::filesystem::path(home ? home : "") / ".cache/meshframe/rnnoise";
    std::error_code ec;
    std::vector<std::string> found;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".rnnn") found.push_back(e.path().string());
    std::ranges::sort(found);
    return found.empty() ? std::string() : found.front();
}
double gainToDb(double gain) { return gain <= 1e-5 ? -100.0 : 20 * std::log10(gain); }

namespace {

double num(const ParamFn& p, std::string_view name, double fallback) { return asNumber(p(name), fallback); }

class GainFx : public AudioEffect {
public:
    void process(float* s, int frames, const ParamFn& p) override {
        float g = float(dbToGain(num(p, "gain", 0)));
        for (int i = 0; i < frames * 2; ++i) s[i] *= g;
    }
};

class PanFx : public AudioEffect {
public:
    void process(float* s, int frames, const ParamFn& p) override {
        float l, r;
        panGains(std::clamp(num(p, "pan", 0), -1.0, 1.0), l, r);
        for (int i = 0; i < frames; ++i) {
            s[i * 2] *= l;
            s[i * 2 + 1] *= r;
        }
    }
};

// RBJ cookbook biquad, transposed direct form II, one state per channel.
class BiquadFx : public AudioEffect {
public:
    BiquadFx(bool highpass, int sr) : highpass_(highpass), sr_(sr) {}
    void process(float* s, int frames, const ParamFn& p) override {
        double cutoff = std::clamp(num(p, "cutoff", highpass_ ? 200 : 2000), 10.0, sr_ * 0.45);
        double q = std::max(0.05, num(p, "q", 0.707));
        if (cutoff != cutoff_ || q != q_) design(cutoff, q);
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < 2; ++c) {
                double x = s[i * 2 + c];
                double y = b0_ * x + z1_[c];
                z1_[c] = b1_ * x - a1_ * y + z2_[c];
                z2_[c] = b2_ * x - a2_ * y;
                s[i * 2 + c] = float(y);
            }
    }
    void reset() override { z1_[0] = z1_[1] = z2_[0] = z2_[1] = 0; }

private:
    void design(double f, double q) {
        cutoff_ = f;
        q_ = q;
        double w = 2 * std::numbers::pi * f / sr_, cw = std::cos(w), alpha = std::sin(w) / (2 * q);
        double a0 = 1 + alpha;
        if (highpass_) {
            b0_ = (1 + cw) / 2 / a0;
            b1_ = -(1 + cw) / a0;
        } else {
            b0_ = (1 - cw) / 2 / a0;
            b1_ = (1 - cw) / a0;
        }
        b2_ = b0_;
        a1_ = -2 * cw / a0;
        a2_ = (1 - alpha) / a0;
    }
    bool highpass_;
    double sr_;
    double cutoff_ = -1, q_ = -1;
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    double z1_[2] = {}, z2_[2] = {};
};

class DelayFx : public AudioEffect {
public:
    explicit DelayFx(int sr) : sr_(sr), buf_(size_t(sr) * 2 * 2 + 2, 0.0f) {}
    void process(float* s, int frames, const ParamFn& p) override {
        int len = int(buf_.size() / 2);
        int d = std::clamp(int(num(p, "time", 0.25) * sr_), 1, len - 1);
        float fb = float(std::clamp(num(p, "feedback", 0.35), 0.0, 0.95));
        float mix = float(std::clamp(num(p, "mix", 0.3), 0.0, 1.0));
        for (int i = 0; i < frames; ++i) {
            int rd = (pos_ - d + len) % len;
            for (int c = 0; c < 2; ++c) {
                float dry = s[i * 2 + c], wet = buf_[rd * 2 + c];
                buf_[pos_ * 2 + c] = dry + wet * fb;
                s[i * 2 + c] = dry + (wet - dry) * mix;
            }
            pos_ = (pos_ + 1) % len;
        }
    }
    void reset() override {
        std::fill(buf_.begin(), buf_.end(), 0.0f);
        pos_ = 0;
    }

private:
    int sr_;
    std::vector<float> buf_;
    int pos_ = 0;
};

// Stereo-linked peak compressor with smoothed gain reduction.
class CompressorFx : public AudioEffect {
public:
    explicit CompressorFx(int sr) : sr_(sr) {}
    void process(float* s, int frames, const ParamFn& p) override {
        double threshold = num(p, "threshold", -18), ratio = std::max(1.0, num(p, "ratio", 4));
        double attack = std::exp(-1.0 / (std::max(1e-4, num(p, "attack", 0.01)) * sr_));
        double release = std::exp(-1.0 / (std::max(1e-3, num(p, "release", 0.15)) * sr_));
        double makeup = dbToGain(num(p, "makeup", 0));
        for (int i = 0; i < frames; ++i) {
            double level = gainToDb(std::max(std::abs(s[i * 2]), std::abs(s[i * 2 + 1])));
            double over = level - threshold;
            double target = over > 0 ? over * (1 - 1 / ratio) : 0;  // dB of reduction
            double coeff = target > reductionDb_ ? attack : release;
            reductionDb_ = target + (reductionDb_ - target) * coeff;
            float g = float(dbToGain(-reductionDb_) * makeup);
            s[i * 2] *= g;
            s[i * 2 + 1] *= g;
        }
    }
    void reset() override { reductionDb_ = 0; }

private:
    double sr_;
    double reductionDb_ = 0;
};

}  // namespace

namespace {

// RBJ peaking EQ: boosts or cuts `gain` dB around `freq` with bandwidth `q`.
class EqFx : public AudioEffect {
public:
    explicit EqFx(int sr) : sr_(sr) {}
    void process(float* s, int frames, const ParamFn& p) override {
        double f = std::clamp(num(p, "freq", 1000), 10.0, sr_ * 0.45), g = num(p, "gain", 0), q = std::max(0.05, num(p, "q", 1));
        if (f != f_ || g != g_ || q != q_) design(f, g, q);
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < 2; ++c) {
                double x = s[i * 2 + c];
                double y = b0_ * x + z1_[c];
                z1_[c] = b1_ * x - a1_ * y + z2_[c];
                z2_[c] = b2_ * x - a2_ * y;
                s[i * 2 + c] = float(y);
            }
    }
    void reset() override { z1_[0] = z1_[1] = z2_[0] = z2_[1] = 0; }

private:
    void design(double f, double g, double q) {
        f_ = f, g_ = g, q_ = q;
        double A = std::pow(10.0, g / 40), w = 2 * std::numbers::pi * f / sr_, cw = std::cos(w), alpha = std::sin(w) / (2 * q);
        double a0 = 1 + alpha / A;
        b0_ = (1 + alpha * A) / a0;
        b1_ = -2 * cw / a0;
        b2_ = (1 - alpha * A) / a0;
        a1_ = -2 * cw / a0;
        a2_ = (1 - alpha / A) / a0;
    }
    double sr_;
    double f_ = -1, g_ = 0, q_ = -1;
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    double z1_[2] = {}, z2_[2] = {};
};

class LimiterFx : public AudioEffect {
public:
    explicit LimiterFx(int sr) : limiter_(sr) {}
    void process(float* s, int frames, const ParamFn& p) override {
        limiter_.process(s, frames, num(p, "ceiling", -1), num(p, "release", 0.06));
    }
    void reset() override { limiter_.reset(); }

private:
    PeakLimiter limiter_;
};

// RNNoise through FFmpeg's arnndn filter. RNNoise runs at 48 kHz, so the graph
// resamples to it and back. Output trails input by the filter's frame, about
// 10 ms; the first samples after a reset are silent.
class DenoiseFx : public AudioEffect {
public:
    explicit DenoiseFx(int sr) : sr_(sr) {}
    ~DenoiseFx() override { close(); }
    void process(float* s, int frames, const ParamFn& p) override {
        std::string model = asString(p("model"));
        if (model.empty()) model = defaultRnnoiseModel();
        double mix = std::clamp(num(p, "mix", 1), 0.0, 1.0);
        if (!graph_ || model != model_) open(model, mix);
        if (!graph_) return;  // passes audio through; error() says why
        if (mix != mix_) {
            mix_ = mix;
            std::string value = fmt::format("{}", mix);
            avfilter_graph_send_command(graph_, "dn", "mix", value.c_str(), nullptr, 0, 0);
        }
        AVFrame* in = av_frame_alloc();
        in->format = AV_SAMPLE_FMT_FLT;
        in->sample_rate = sr_;
        av_channel_layout_default(&in->ch_layout, 2);
        in->nb_samples = frames;
        in->pts = pts_;
        pts_ += frames;
        if (av_frame_get_buffer(in, 0) < 0 || av_buffersrc_add_frame(src_, in) < 0) {
            av_frame_free(&in);
            fail("cannot feed the denoise filter");
            return;
        }
        av_frame_free(&in);
        AVFrame* out = av_frame_alloc();
        while (av_buffersink_get_frame(sink_, out) >= 0) {
            const float* d = reinterpret_cast<const float*>(out->data[0]);
            out_.insert(out_.end(), d, d + out->nb_samples * 2);
            av_frame_unref(out);
        }
        av_frame_free(&out);
        // Until the filter has output, the first frames stay silent.
        size_t want = size_t(frames) * 2, have = std::min(want, out_.size());
        std::fill_n(s, want - have, 0.0f);
        std::copy_n(out_.begin(), have, s + (want - have));
        out_.erase(out_.begin(), out_.begin() + std::ptrdiff_t(have));
    }
    void reset() override { close(); }
    std::string error() const override { return error_; }

private:
    void fail(std::string msg) {
        error_ = std::move(msg);
        close();
    }
    void close() {
        if (graph_) avfilter_graph_free(&graph_);
        graph_ = nullptr;
        src_ = sink_ = nullptr;
        out_.clear();
        pts_ = 0;
    }
    void open(const std::string& model, double mix) {
        close();
        model_ = model;
        mix_ = mix;
        error_.clear();
        if (model.empty()) {
            error_ = "denoise needs an RNNoise model: set model=PATH.rnnn, $MESHFRAME_RNNOISE_MODEL, or put one in ~/.cache/meshframe/rnnoise";
            return;
        }
        if (std::error_code ec; !std::filesystem::exists(model, ec)) {
            error_ = "no RNNoise model at " + model;
            return;
        }
        graph_ = avfilter_graph_alloc();
        // Filters are made one by one, so the model path needs no escaping.
        auto make = [&](AVFilterContext** ctx, const char* filter, const char* name, const std::string& args) {
            return avfilter_graph_create_filter(ctx, avfilter_get_by_name(filter), name, args.empty() ? nullptr : args.c_str(),
                                                nullptr, graph_) >= 0;
        };
        AVFilterContext *up = nullptr, *dn = nullptr, *downRate = nullptr, *fmt = nullptr;
        bool ok = make(&src_, "abuffer", "in", fmt::format("sample_rate={}:sample_fmt=flt:channel_layout=stereo:time_base=1/{}", sr_, sr_)) &&
                  make(&up, "aresample", "up", "48000") && make(&downRate, "aresample", "down", std::to_string(sr_)) &&
                  make(&fmt, "aformat", "fmt", "sample_fmts=flt:channel_layouts=stereo") &&
                  make(&sink_, "abuffersink", "out", "");
        if (ok) {
            dn = avfilter_graph_alloc_filter(graph_, avfilter_get_by_name("arnndn"), "dn");
            ok = dn && av_opt_set(dn, "model", model.c_str(), AV_OPT_SEARCH_CHILDREN) >= 0 &&
                 av_opt_set_double(dn, "mix", mix, AV_OPT_SEARCH_CHILDREN) >= 0 && avfilter_init_str(dn, nullptr) >= 0;
        }
        ok = ok && avfilter_link(src_, 0, up, 0) >= 0 && avfilter_link(up, 0, dn, 0) >= 0 && avfilter_link(dn, 0, downRate, 0) >= 0 &&
             avfilter_link(downRate, 0, fmt, 0) >= 0 && avfilter_link(fmt, 0, sink_, 0) >= 0 &&
             avfilter_graph_config(graph_, nullptr) >= 0;
        if (!ok) {
            close();
            error_ = "cannot load the RNNoise model " + model;
        }
    }
    int sr_;
    std::string model_, error_;
    double mix_ = 1;
    AVFilterGraph* graph_ = nullptr;
    AVFilterContext *src_ = nullptr, *sink_ = nullptr;
    std::deque<float> out_;
    int64_t pts_ = 0;
};

}  // namespace

std::unique_ptr<AudioEffect> makeAudioEffect(std::string_view type, int sr) {
    if (type == "eq") return std::make_unique<EqFx>(sr);
    if (type == "limiter") return std::make_unique<LimiterFx>(sr);
    if (type == "denoise") return std::make_unique<DenoiseFx>(sr);
    if (type == "gain") return std::make_unique<GainFx>();
    if (type == "pan") return std::make_unique<PanFx>();
    if (type == "lowpass") return std::make_unique<BiquadFx>(false, sr);
    if (type == "highpass") return std::make_unique<BiquadFx>(true, sr);
    if (type == "delay") return std::make_unique<DelayFx>(sr);
    if (type == "compressor") return std::make_unique<CompressorFx>(sr);
    return nullptr;
}

}  // namespace mf
