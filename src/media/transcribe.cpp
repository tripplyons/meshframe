#include "media/transcribe.hpp"

#include "media/decoder.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace mf {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

std::string trim(std::string s) {
    size_t a = s.find_first_not_of(" \t\n"), b = s.find_last_not_of(" \t\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool writeWav16(const fs::path& path, const std::vector<int16_t>& samples, int rate) {
    std::ofstream out(path, std::ios::binary);
    auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    uint32_t bytes = uint32_t(samples.size() * 2);
    out.write("RIFF", 4), u32(36 + bytes), out.write("WAVEfmt ", 8), u32(16), u16(1), u16(1), u32(uint32_t(rate)),
        u32(uint32_t(rate * 2)), u16(2), u16(16), out.write("data", 4), u32(bytes);
    out.write(reinterpret_cast<const char*>(samples.data()), std::streamsize(bytes));
    return bool(out);
}

}  // namespace

std::string findWhisperCli() {
    std::vector<fs::path> dirs;
    if (const char* path = std::getenv("PATH"))
        for (std::string_view rest = path; !rest.empty();) {
            size_t colon = rest.find(':');
            dirs.emplace_back(rest.substr(0, colon));
            rest = colon == std::string_view::npos ? std::string_view() : rest.substr(colon + 1);
        }
    // An app started from Finder has a short PATH.
    dirs.emplace_back("/opt/homebrew/bin");
    dirs.emplace_back("/usr/local/bin");
    for (const auto& d : dirs)
        if (fs::path p = d / "whisper-cli"; access(p.c_str(), X_OK) == 0) return p.string();
    return {};
}

std::string defaultWhisperModel() {
    if (const char* m = std::getenv("MESHFRAME_WHISPER_MODEL"); m && *m) return m;
    const char* home = std::getenv("HOME");
    fs::path dir = fs::path(home ? home : "") / ".cache/meshframe/whisper";
    // On a 6-minute talk, large-v3-turbo got names and numbers right that
    // base.en missed (Makora, vLLM, "Qwen 3.5 122B"), in about 3 times as long.
    for (const char* name : {"ggml-large-v3-turbo.bin", "ggml-large-v3-turbo-q8_0.bin", "ggml-large-v3-turbo-q5_0.bin"})
        if (std::error_code ec; fs::exists(dir / name, ec)) return (dir / name).string();
    return (dir / "ggml-base.en.bin").string();
}

Transcript parseWhisperJson(const json& j, std::string model) {
    Transcript t;
    t.model = std::move(model);
    for (const auto& seg : j.value("transcription", json::array())) {
        std::string text = trim(seg.value("text", ""));
        if (text.empty() || (text.front() == '[' && text.back() == ']')) continue;
        const json& off = seg.at("offsets");
        t.segments.push_back({text, off.value("from", 0) / 1000.0, off.value("to", 0) / 1000.0});
        bool segmentStart = true;  // a segment's first token starts a word even without a space
        for (const auto& tok : seg.value("tokens", json::array())) {
            std::string piece = tok.value("text", "");
            if (piece.empty() || piece.starts_with("[_")) continue;
            double from = tok.at("offsets").value("from", 0) / 1000.0, to = tok.at("offsets").value("to", 0) / 1000.0;
            if (piece.front() == ' ' || segmentStart) {
                std::string word = trim(piece);
                if (!word.empty()) t.words.push_back({word, from, to});
                segmentStart = segmentStart && word.empty();
            } else {
                t.words.back().text += piece;
                t.words.back().end = to;
            }
        }
    }
    return t;
}

std::optional<Transcript> transcribeFile(const std::string& path, const std::string& model, const std::string& language,
                                         std::string* err) {
    return transcribeFile(path, TranscribeOptions{model, language}, err);
}

Transcript mergeTranscript(const Transcript& old, const Transcript& fresh, double start, double end) {
    Transcript t;
    t.model = fresh.model;
    auto merge = [&](const std::vector<Transcript::Span>& a, const std::vector<Transcript::Span>& b) {
        std::vector<Transcript::Span> out;
        for (const auto& s : a)
            if (s.end <= start || s.start >= end) out.push_back(s);
        out.insert(out.end(), b.begin(), b.end());
        std::ranges::stable_sort(out, {}, &Transcript::Span::start);
        return out;
    };
    t.segments = merge(old.segments, fresh.segments);
    t.words = merge(old.words, fresh.words);
    return t;
}

void separateSharedStarts(std::vector<Transcript::Span>& words, double shortest) {
    size_t i = 0;
    while (i < words.size()) {
        size_t stop = i + 1;
        while (stop < words.size() && words[stop].start - words[i].start < shortest) ++stop;
        if (stop - i > 1) {
            double at = words[i].start, end = at;
            size_t letters = 0;
            for (size_t k = i; k < stop; ++k) end = std::max(end, words[k].end), letters += std::max<size_t>(1, words[k].text.size());
            double span = end - at;
            for (size_t k = i; k < stop; ++k) {
                double length = span * double(std::max<size_t>(1, words[k].text.size())) / double(letters);
                words[k].start = at;
                words[k].end = at + length;
                at += length;
            }
        }
        i = stop;
    }
}

std::optional<Transcript> transcribeFile(const std::string& path, const TranscribeOptions& o, std::string* err) {
    const std::string& model = o.model;
    const std::string& language = o.language;
    auto fail = [&](std::string msg) -> std::optional<Transcript> {
        if (err) *err = std::move(msg);
        return std::nullopt;
    };
    std::string cli = findWhisperCli();
    if (cli.empty()) return fail("whisper-cli is not installed; install it with: brew install whisper-cpp");
    if (!fs::exists(model))
        return fail(fmt::format("no whisper model at {}; download one from https://huggingface.co/ggerganov/whisper.cpp "
                                "(for example ggml-base.en.bin) or pass model=PATH",
                                model));

    constexpr int kRate = 16000;
    std::string decodeErr;
    auto audio = decodeAudio(path, kRate, &decodeErr);
    if (!audio) return fail("cannot decode audio: " + decodeErr);
    // whisper-cli ignores its own offset options, so cut the range here.
    size_t first = size_t(std::clamp(std::llround(std::max(0.0, o.start) * kRate), 0LL, (long long)audio->frames()));
    size_t last = o.end < 0 ? audio->frames()
                            : size_t(std::clamp(std::llround(o.end * kRate), (long long)first, (long long)audio->frames()));
    if (last <= first) return fail("the range has no audio");
    std::vector<int16_t> mono(last - first);
    for (size_t i = 0; i < mono.size(); ++i) {
        float v = (audio->samples[2 * (first + i)] + audio->samples[2 * (first + i) + 1]) / 2;
        mono[i] = int16_t(std::clamp(v, -1.0f, 1.0f) * 32767);
    }

    static std::atomic<int> counter = 0;
    fs::path dir = fs::temp_directory_path() / fmt::format("meshframe-whisper-{}-{}", getpid(), counter++);
    fs::create_directories(dir);
    struct Cleanup {
        fs::path dir;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(dir, ec);
        }
    } cleanup{dir};
    fs::path wav = dir / "audio.wav", base = dir / "out", log = dir / "stderr.txt";
    if (!writeWav16(wav, mono, kRate)) return fail("cannot write " + wav.string());

    std::vector<std::string> args = {cli, "-m", model, "-f", wav.string(), "-l", language.empty() ? "auto" : language,
                                     "-ojf", "-of", base.string(), "-np"};
    if (!o.prompt.empty()) args.insert(args.end(), {"--prompt", o.prompt});
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 2, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    pid_t pid = 0;
    int rc = posix_spawn(&pid, cli.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (rc != 0) return fail(fmt::format("cannot run {}: {}", cli, std::strerror(rc)));
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::ifstream in(log);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        return fail(fmt::format("whisper-cli failed: {}", trim(text.size() > 2000 ? text.substr(text.size() - 2000) : text)));
    }
    std::ifstream in(base.string() + ".json");
    json j = json::parse(in, nullptr, false);
    if (j.is_discarded()) return fail("whisper-cli wrote no readable JSON");
    Transcript t = parseWhisperJson(j, model);
    double offset = double(first) / kRate;
    for (auto* spans : {&t.segments, &t.words})
        for (auto& s : *spans) s.start += offset, s.end += offset;
    return t;
}

}  // namespace mf
