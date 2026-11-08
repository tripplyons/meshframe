#pragma once

#include "model/project.hpp"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace mf {

// Speech to text through the whisper-cli program from whisper.cpp.

// whisper-cli on PATH or in the usual Homebrew places; empty when missing.
std::string findWhisperCli();
// $MESHFRAME_WHISPER_MODEL, else a large-v3-turbo model in
// ~/.cache/meshframe/whisper when one is there, else ggml-base.en.bin there.
std::string defaultWhisperModel();

// Converts whisper-cli --output-json-full output. Words join the tokens
// between leading spaces; bracketed non-speech segments are dropped.
Transcript parseWhisperJson(const nlohmann::json& j, std::string model);

struct TranscribeOptions {
    std::string model;
    std::string language;  // empty or "auto" detects it
    std::string prompt;    // text whisper continues from: names to spell, and a punctuated style
    double start = 0;      // source range in seconds; times in the result stay source times
    double end = -1;       // negative is the end of the file
};

// Decodes a file's audio, runs whisper-cli on it, and parses the result.
// Blocks for as long as transcription takes; run it off the UI thread.
std::optional<Transcript> transcribeFile(const std::string& path, const TranscribeOptions& options, std::string* err);
std::optional<Transcript> transcribeFile(const std::string& path, const std::string& model, const std::string& language,
                                         std::string* err);

// Replaces the spans of `old` that overlap [start, end) with those of `fresh`.
Transcript mergeTranscript(const Transcript& old, const Transcript& fresh, double start, double end);

// whisper can give several words one start and no length. Spreads each such
// run across its time by letter count, so every word has its own start.
void separateSharedStarts(std::vector<Transcript::Span>& words, double shortest = 1.0 / 15);

}  // namespace mf
