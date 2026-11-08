#include "session/commands.hpp"

#include "model/captions.hpp"
#include "model/chapters.hpp"
#include "model/edit.hpp"
#include "model/path_edit.hpp"
#include "model/schema.hpp"
#include "audio/analysis.hpp"
#include "core/timecode.hpp"
#include "exporter/exporter.hpp"
#include "media/scenes.hpp"
#include "media/transcribe.hpp"
#include "render/font.hpp"
#include "render/image.hpp"
#include "render/raster.hpp"
#include "render/sheet.hpp"
#include "render/waveform.hpp"
#include "session/diff.hpp"
#include "session/inspect.hpp"
#include "script/lua_runtime.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <future>
#include <set>
#include <thread>

#include <unistd.h>

namespace mf {

namespace {

namespace fs = std::filesystem;

void writeTextFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    if (!(f << text) || !f.flush()) throw EditError("cannot write " + path);
}

std::optional<double> parseNumber(std::string_view s) {
    double d = 0;
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), d);
    if (ec != std::errc() || p != s.data() + s.size() || s.empty()) return std::nullopt;
    return d;
}

std::optional<Id> idOf(const json& v) {
    if (v.is_number_unsigned() || v.is_number_integer()) return v.get<Id>();
    if (v.is_number_float()) return Id(v.get<double>());
    if (v.is_string()) {
        const auto& s = v.get_ref<const std::string&>();
        if (s.starts_with('#')) return idOf(json(s.substr(1)));
        Id id = 0;
        auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), id);
        if (ec == std::errc() && p == s.data() + s.size() && !s.empty()) return id;
    }
    return std::nullopt;
}

std::string text(const json& v) { return v.is_string() ? v.get<std::string>() : v.dump(); }

const Effect* findEffectIn(const Project& p, Id id, const Clip** owner = nullptr) {
    Clip* c = nullptr;
    const Effect* e = const_cast<Project&>(p).findEffect(id, &c);
    if (owner) *owner = c;
    return e;
}

std::string usage(const CommandSpec& spec) {
    std::string u = spec.name;
    for (const auto& a : spec.args) u += a.required ? fmt::format(" <{}>", a.name) : fmt::format(" [{}]", a.name);
    return u;
}

json specToJson(const CommandSpec& spec) {
    json args = json::array();
    for (const auto& a : spec.args)
        args.push_back({{"name", a.name}, {"type", a.type}, {"required", a.required}, {"help", a.help}});
    return {{"name", spec.name}, {"summary", spec.summary}, {"usage", usage(spec)}, {"args", args}};
}

// Parses "@name", "@name+2f", or "@name-0:01" as a marker's timeline time
// plus an offset. Returns nullopt when s does not start with @.
std::optional<double> parseMarkerTime(std::string_view s, const Project& p) {
    if (!s.starts_with('@')) return std::nullopt;
    size_t sign = s.find_first_of("+-", 1);
    std::string name(s.substr(1, sign == std::string_view::npos ? sign : sign - 1));
    const Marker* m = p.findMarkerByName(name);
    if (!m) throw EditError(fmt::format("no marker named '{}'", name));
    if (sign == std::string_view::npos) return m->time;
    auto offset = parseTime(s.substr(sign + 1), p.settings.fps);
    if (!offset) throw EditError(fmt::format("bad offset in '{}'", s));
    return m->time + (s[sign] == '-' ? -*offset : *offset);
}

// Parses "NAME.start" or "NAME.end", optionally with an offset such as
// "bg.end+12f", as a clip edge. NAME is a clip name or id. Returns nullopt
// when s has no such suffix.
std::optional<double> parseClipTime(std::string_view s, const Project& p) {
    for (std::string_view edge : {".end", ".start"}) {
        size_t pos = s.rfind(edge);
        if (pos == std::string_view::npos || pos == 0) continue;
        size_t after = pos + edge.size();
        if (after < s.size() && s[after] != '+' && s[after] != '-') continue;
        const Clip& c = *p.findClip(resolveClip(p, std::string(s.substr(0, pos))));
        double t = edge == ".end" ? c.end() : c.start;
        if (after == s.size()) return t;
        auto offset = parseTime(s.substr(after + 1), p.settings.fps);
        if (!offset) throw EditError(fmt::format("bad offset in '{}'", s));
        return t + (s[after] == '-' ? -*offset : *offset);
    }
    return std::nullopt;
}

json coerceArg(const ArgSpec& a, const json& v, const std::string& cwd, const Project& project) {
    double fps = project.settings.fps;
    auto fail = [&]() -> json { throw EditError(fmt::format("argument {}: expected {}, got {}", a.name, a.type, text(v))); };
    const std::string& t = a.type;
    if (t == "number") {
        if (v.is_number()) return v;
        if (v.is_string())
            if (auto d = parseNumber(v.get<std::string>())) return *d;
        return fail();
    }
    if (t == "time" || t == "keytime") {
        if (v.is_number()) return v;
        if (v.is_string()) {
            // A clip-local key time keeps a marker's timeline time apart, so the
            // command can subtract its target's start.
            const std::string& str = v.get_ref<const std::string&>();
            if (auto d = parseTime(str, fps)) return *d;
            auto m = parseMarkerTime(str, project);
            if (!m) m = parseClipTime(str, project);
            if (m) return t == "time" ? json(*m) : json{{"timeline", *m}};
        }
        return fail();
    }
    if (t == "int") {
        if (v.is_number()) return int64_t(v.get<double>());
        if (v.is_string())
            if (auto d = parseNumber(v.get<std::string>()); d && *d == double(int64_t(*d))) return int64_t(*d);
        return fail();
    }
    if (t == "bool") {
        if (v.is_boolean()) return v;
        if (v.is_number()) return v.get<double>() != 0;
        if (v.is_string()) {
            std::string s = v.get<std::string>();
            if (s == "true" || s == "1" || s == "yes" || s == "on") return true;
            if (s == "false" || s == "0" || s == "no" || s == "off") return false;
        }
        return fail();
    }
    if (t == "string") return v.is_string() ? v : json(v.dump());
    if (t == "path") {
        if (!v.is_string()) return fail();
        fs::path p = v.get<std::string>();
        if (p.is_relative() && !cwd.empty()) p = fs::path(cwd) / p;
        return p.lexically_normal().string();
    }
    if (t == "value" || t == "json") {
        if (!v.is_string()) return v;
        json parsed = json::parse(v.get<std::string>(), nullptr, false);
        if (!parsed.is_discarded()) return parsed;
        if (t == "json") return fail();
        return v;
    }
    if (t == "id") {
        if (auto id = idOf(v)) return *id;
        if (v.is_string()) return v;
        return fail();
    }
    return v;
}

}  // namespace

std::string Commands::helpText(const json& r) {
    std::string out;
    auto str = [](const json& j, const char* key) { return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string(); };
    if (r.is_array()) {
        out += "usage: meshframe-cli [options] COMMAND [ARGS...]   (meshframe-cli --help for options)\n"
               "<arg> is required, [arg] optional. Pass args in order or as name=value.\n"
               "Run \"help COMMAND\" for its arguments, or add --json for JSON.\n\ncommands:\n";
        for (const auto& c : r) out += fmt::format("  {}\n      {}\n", str(c, "usage"), str(c, "summary"));
        return out;
    }
    out += fmt::format("usage: meshframe-cli {}\n\n{}\n", str(r, "usage"), str(r, "summary"));
    if (!r.contains("args") || r["args"].empty()) return out;
    out += "\narguments:\n";
    size_t width = 0;
    for (const auto& a : r["args"]) width = std::max(width, str(a, "name").size() + str(a, "type").size() + 3);
    bool times = false;
    for (const auto& a : r["args"]) {
        std::string head = fmt::format("{} ({})", str(a, "name"), str(a, "type"));
        std::string help = str(a, "help");
        if (a.value("required", false)) help = help.empty() ? "required" : "required; " + help;
        out += fmt::format("  {:<{}}  {}\n", head, width, help);
        times |= str(a, "type") == "time" || str(a, "type") == "keytime";
    }
    if (times)
        out += "\nA time is seconds (2.5), frames (90f), a clock (1:15.5), a timecode (00:00:03:12),\n"
               "a marker (@intro, @intro+12f), or a clip edge (bg.end, bg.start-0.5).\n";
    return out;
}

// ---- id resolution ----------------------------------------------------------

Id resolveClip(const Project& p, const json& v) {
    if (auto id = idOf(v)) {
        if (p.findClip(*id)) return *id;
        throw EditError(fmt::format("no clip {}", *id));
    }
    std::string name = text(v);
    Id found = 0;
    for (const auto& c : p.clips) {
        if (c.name != name) continue;
        if (found) throw EditError(fmt::format("clip name '{}' is ambiguous; use an id", name));
        found = c.id;
    }
    if (!found) throw EditError(fmt::format("no clip named '{}'", name));
    return found;
}

Id resolveTrack(const Project& p, const json& v) {
    if (auto id = idOf(v)) {
        if (p.findTrack(*id)) return *id;
        throw EditError(fmt::format("no track {}", *id));
    }
    if (const Track* t = p.findTrackByName(text(v))) return t->id;
    throw EditError(fmt::format("no track named '{}'", text(v)));
}

Id resolveMedia(const Project& p, const json& v) {
    if (auto id = idOf(v)) {
        if (p.findMedia(*id)) return *id;
        throw EditError(fmt::format("no media {}", *id));
    }
    std::string name = text(v);
    if (const MediaSource* m = p.findMediaByName(name)) return m->id;
    for (const auto& m : p.media)
        if (m.path == name || fs::path(m.path).filename() == name) return m.id;
    throw EditError(fmt::format("no media named '{}'", name));
}

Id resolveMarker(const Project& p, const json& v) {
    if (auto id = idOf(v)) {
        if (p.findMarker(*id)) return *id;
        throw EditError(fmt::format("no marker {}", *id));
    }
    std::string name = text(v);
    if (name.starts_with('@')) name.erase(0, 1);
    if (const Marker* m = p.findMarkerByName(name)) return m->id;
    throw EditError(fmt::format("no marker named '{}'", name));
}

Id resolveTarget(const Project& p, const json& v) {
    if (auto id = idOf(v)) {
        if (p.findClip(*id) || p.findTransition(*id) || findEffectIn(p, *id)) return *id;
        throw EditError(fmt::format("no clip, effect, or transition {}", *id));
    }
    return resolveClip(p, v);
}

// ---- dispatch -----------------------------------------------------------------

Commands::Commands(Session& s) : session_(s) { registerBuiltins(); }

void Commands::add(CommandSpec spec) {
    std::string name = spec.name;
    commands_[name] = std::move(spec);
}

json Commands::requestFromWords(const std::vector<std::string>& words, const std::string& cwd) {
    json r = {{"cmd", words.empty() ? "" : words[0]}, {"argv", json::array()}, {"cwd", cwd}};
    for (size_t i = 1; i < words.size(); ++i) r["argv"].push_back(words[i]);
    return r;
}

std::vector<std::string> Commands::splitWords(std::string_view line) {
    std::vector<std::string> out;
    std::string cur;
    bool inWord = false;
    char quote = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '\\' && i + 1 < line.size() && quote != '\'') {
            cur += line[++i];
            inWord = true;
        } else if (quote) {
            if (c == quote) quote = 0;
            else cur += c;
        } else if (c == '"' || c == '\'') {
            quote = c;
            inWord = true;
        } else if (std::isspace(uint8_t(c))) {
            if (inWord) out.push_back(std::move(cur)), cur.clear(), inWord = false;
        } else {
            cur += c;
            inWord = true;
        }
    }
    if (inWord) out.push_back(std::move(cur));
    return out;
}

json Commands::normalize(const CommandSpec& spec, const json& request) const {
    std::string cwd = request.value("cwd", "");
    json raw = json::object();
    if (request.contains("args")) {
        if (!request["args"].is_object()) throw EditError("args must be an object");
        raw = request["args"];
    }
    if (request.contains("argv")) {
        size_t next = 0;
        for (const auto& w : request["argv"]) {
            std::string word = text(w);
            // key=value fills a named argument when the key is declared.
            if (auto eq = word.find('='); eq != std::string::npos && eq > 0) {
                std::string key = word.substr(0, eq);
                if (std::ranges::any_of(spec.args, [&](const ArgSpec& a) { return a.name == key; })) {
                    raw[key] = word.substr(eq + 1);
                    continue;
                }
            }
            while (next < spec.args.size() && raw.contains(spec.args[next].name)) ++next;
            if (next >= spec.args.size())
                throw EditError(fmt::format("too many arguments; usage: {}", usage(spec)));
            raw[spec.args[next++].name] = w;
        }
    }
    json args = json::object();
    for (auto it = raw.begin(); it != raw.end(); ++it) {
        auto a = std::ranges::find(spec.args, it.key(), &ArgSpec::name);
        if (a == spec.args.end()) throw EditError(fmt::format("unknown argument '{}'; usage: {}", it.key(), usage(spec)));
        args[it.key()] = coerceArg(*a, it.value(), cwd, session_.project());
    }
    for (const auto& a : spec.args)
        if (a.required && !args.contains(a.name))
            throw EditError(fmt::format("missing argument '{}'; usage: {}", a.name, usage(spec)));
    return args;
}

void Commands::run(const json& request, Reply reply) {
    // A request "id" is copied to its reply so clients can match them.
    if (request.is_object() && request.contains("id") && !request["id"].is_null()) {
        reply = [inner = std::move(reply), id = request["id"]](json r) {
            r["id"] = id;
            inner(std::move(r));
        };
    }
    auto fail = [&](const std::string& msg) { reply({{"ok", false}, {"error", msg}}); };
    if (!request.is_object() || !request.contains("cmd") || !request["cmd"].is_string()) {
        fail("request needs a string 'cmd'");
        return;
    }
    std::string name = request["cmd"];
    auto it = commands_.find(name);
    if (it == commands_.end()) {
        fail(fmt::format("unknown command '{}'; run 'help' for the list", name));
        return;
    }
    CommandContext ctx(session_, [reply](json result) {
        if (result.is_object() && result.contains("error") && result.size() == 1)
            reply({{"ok", false}, {"error", result["error"]}});
        else
            reply({{"ok", true}, {"result", std::move(result)}});
    }, request.value("cwd", ""));
    std::string source = session_.setSource("cli");
    struct Restore {
        Session& s;
        std::string source;
        ~Restore() { s.setSource(std::move(source)); }
    } restore{session_, std::move(source)};
    try {
        json args = normalize(it->second, request);
        json result = it->second.fn(args, ctx);
        if (!ctx.deferred()) reply({{"ok", true}, {"result", std::move(result)}});
    } catch (const std::exception& e) {
        if (ctx.deferred()) session_.log(LogLine::Level::Error, fmt::format("{}: {}", name, e.what()));
        fail(e.what());
    }
}

json Commands::runSync(const json& request) {
    std::optional<json> out;
    run(request, [&](json r) { out = std::move(r); });
    while (!out) {
        session_.tick();
        if (!out) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return *out;
}

// ---- builtin commands -----------------------------------------------------------

namespace {

// The changes from revision `since` to the current one, with the label and
// source of each revision in between.
json revisionDiff(const Session& s, int64_t since) {
    const auto& revs = s.revisions();
    if (since > int64_t(s.revision()))
        throw EditError(fmt::format("revision {} is newer than the current revision {}", since, s.revision()));
    auto base = std::ranges::find_if(revs, [&](const Revision& r) { return int64_t(r.number) == since; });
    if (base == revs.end())
        throw EditError(fmt::format("revision {} is no longer kept; the oldest is {}", since, revs.front().number));
    json out = diffProjects(*base->project, s.project());
    json steps = json::array();
    for (auto it = std::next(base); it != revs.end(); ++it)
        steps.push_back({{"revision", it->number}, {"label", it->label}, {"source", it->source}});
    out["since"] = since;
    out["revision"] = s.revision();
    out["revisions"] = std::move(steps);
    return out;
}

ArgSpec req(std::string name, std::string type, std::string help = {}) { return {std::move(name), std::move(type), true, std::move(help)}; }
ArgSpec opt(std::string name, std::string type, std::string help = {}) { return {std::move(name), std::move(type), false, std::move(help)}; }

template <class T>
T get(const json& args, const char* name, T fallback) {
    return args.contains(name) ? args[name].get<T>() : fallback;
}

json summaryJson(Session& s) {
    const Project& p = s.project();
    json tracks = json::array();
    for (auto it = p.tracks.rbegin(); it != p.tracks.rend(); ++it) {
        json t = trackToJson(*it);
        json clips = json::array();
        std::vector<const Clip*> cs;
        for (const auto& c : p.clips)
            if (c.track == it->id) cs.push_back(&c);
        std::ranges::sort(cs, {}, &Clip::start);
        for (const Clip* c : cs) {
            json cj = {{"id", c->id}, {"kind", clipKindName(c->kind)}, {"name", c->name},
                       {"start", c->start}, {"end", c->end()}};
            if (c->link) cj["link"] = c->link;
            size_t fx = c->videoEffects.size() + c->audioEffects.size();
            if (fx) cj["effects"] = fx;
            clips.push_back(cj);
        }
        t["clips"] = clips;
        tracks.push_back(t);
    }
    return tracks;
}

json selectionJson(const Selection& sel) {
    return {{"clips", sel.clips}, {"effect", sel.effect}, {"transition", sel.transition},
            {"track", sel.track}, {"media", sel.media},   {"prop", sel.prop}};
}

// Errors after evaluating the frame at time t, so expression errors on
// visible clips are current.
// Decibels rounded to 0.01, or null for silence.
json db(double v) {
    if (!std::isfinite(v)) return nullptr;
    return std::round(v * 100) / 100;
}
json db(std::optional<double> v) { return v ? db(*v) : json(); }

json analysisJson(const AudioAnalysis& a) {
    auto sec = [](double t) { return std::round(t * 1e6) / 1e6; };
    json silence = json::array(), clipping = json::array(), steps = json::array();
    for (const auto& r : a.silence) silence.push_back({{"start", sec(r.start)}, {"end", sec(r.end)}});
    for (const auto& r : a.clipping) clipping.push_back({{"start", sec(r.start)}, {"end", sec(r.end)}, {"samples", r.samples}});
    for (const auto& s : a.steps) steps.push_back({{"time", sec(s.time)}, {"lufs", db(s.lufs)}, {"peakDbfs", db(dbOf(s.peak))}});
    return {{"start", sec(a.start)},
            {"end", sec(a.start + a.duration)},
            {"integratedLufs", db(a.integrated)},
            {"loudnessRangeLu", db(a.range)},
            {"truePeakDbtp", db(dbOf(a.truePeak))},
            {"samplePeakDbfs", db(dbOf(a.samplePeak))},
            {"rmsDbfs", db(dbOf(a.rms))},
            {"silence", silence},
            {"clipping", clipping},
            {"steps", steps}};
}

constexpr const char* kWhisperModelHelp =
    "whisper model file (default $MESHFRAME_WHISPER_MODEL, else ggml-large-v3-turbo*.bin or ggml-base.en.bin in ~/.cache/meshframe/whisper)";
constexpr const char* kWhisperLanguageHelp = "spoken language, or auto (default en for .en models, else auto)";
constexpr const char* kWhisperPromptHelp =
    "text whisper continues from; a punctuated sentence with the names to spell keeps capitals, punctuation, and spellings";

// A list of names from a JSON list or a comma-separated string.
std::vector<std::string> nameList(const json& v, const char* what) {
    std::vector<std::string> out;
    if (v.is_array()) {
        for (const auto& item : v) {
            if (!item.is_string()) throw EditError(fmt::format("{} must be a list of names", what));
            out.push_back(item.get<std::string>());
        }
    } else if (v.is_string()) {
        std::string rest = v.get<std::string>();
        for (size_t at = 0; at <= rest.size();) {
            size_t comma = rest.find(',', at);
            if (comma == std::string::npos) comma = rest.size();
            if (comma > at) out.push_back(rest.substr(at, comma - at));
            at = comma + 1;
        }
    } else {
        throw EditError(fmt::format("{} must be a list of names", what));
    }
    if (out.empty()) throw EditError(fmt::format("{} is empty", what));
    return out;
}

json transcriptSummary(const MediaSource& m) {
    if (!m.transcript) return nullptr;
    std::string text;
    for (const auto& s : m.transcript->segments) text += (text.empty() ? "" : " ") + s.text;
    return {{"media", m.id}, {"name", m.name}, {"model", m.transcript->model}, {"words", m.transcript->words.size()},
            {"segments", m.transcript->segments.size()}, {"text", text}};
}

json errorsJson(Session& s, double t) {
    Evaluator& ev = s.evaluator();
    ev.setTime(t);
    ev.refreshOutputs();
    json out = json::array();
    for (const auto& e : ev.errors()) {
        json j = {{"node", e.key}, {"message", e.message}};
        if (e.line) j["line"] = e.line;
        if (!e.file.empty()) j["file"] = e.file;
        out.push_back(j);
    }
    return out;
}

json exportStatus(Session& s) {
    auto& job = s.exportJob();
    json j = {{"running", job.running()}, {"progress", job.progress()}, {"finished", job.finished()},
              {"path", job.options().path}};
    if (job.finished() && !job.error().empty()) j["error"] = job.error();
    if (job.options().lufs) {
        j["lufs"] = *job.options().lufs;
        if (std::isfinite(job.measuredLufs())) j["measuredLufs"] = job.measuredLufs();
        j["gain"] = job.appliedGain();
    }
    return j;
}

// Evaluated value of a property at time t, using the effective project.
Value evaluatedProp(Session& s, Id target, const std::string& name, double t) {
    Evaluator& ev = s.evaluator();
    ev.setTime(t);
    const Project& ep = ev.project();
    if (const Clip* c = ep.findClip(target)) return ev.prop(*c, name);
    if (const Transition* tr = ep.findTransition(target)) return ev.transitionParams(*tr)(name);
    const Clip* owner = nullptr;
    if (const Effect* e = findEffectIn(ep, target, &owner)) {
        bool audio = owner ? std::ranges::any_of(owner->audioEffects, [&](const Effect& x) { return x.id == target; }) : true;
        return ev.effectParams(*e, audio)(name);
    }
    return {};
}

// The session time if the target is active then, otherwise the start of the
// span where it is: its clip's, or its transition's window.
double activeTime(Session& s, Id target) {
    const Project& ep = s.evaluator().project();
    double t = s.time();
    const Clip* owner = ep.findClip(target);
    if (!owner) findEffectIn(ep, target, &owner);
    if (owner) return t >= owner->start && t < owner->end() ? t : owner->start;
    if (const Transition* tr = ep.findTransition(target)) {
        auto [ws, we] = Evaluator::window(ep, *tr);
        return t >= ws && t < we ? t : ws;
    }
    return t;
}

const Property& propOf(const Project& p, Id target, const std::string& name) {
    const auto& props = edit::propsOf(const_cast<Project&>(p), target);
    auto it = props.find(name);
    if (it == props.end()) throw EditError(fmt::format("no property '{}'", name));
    return it->second;
}

// A keytime argument in clip-local seconds. Marker times are timeline times,
// so they are measured from the start of the target's clip or transition window.
double keyTime(const Project& p, Id target, const json& v) {
    if (!v.is_object()) return v.get<double>();
    double t = v["timeline"];
    const Clip* owner = p.findClip(target);
    if (!owner) findEffectIn(p, target, &owner);
    if (owner) return t - owner->start;
    if (const Transition* tr = p.findTransition(target)) return t - Evaluator::window(p, *tr).first;
    return t;
}

Curve curveArg(const json& v) {
    if (v.is_string()) {
        std::string name = v;
        if (!findEase(name) && !parseInterp(name)) throw EditError(fmt::format("unknown ease '{}'", name));
        return Curve::ramp(name);
    }
    return curveFromJson(v);
}

json propSpecToJson(const PropSpec& spec) {
    json j = {{"name", spec.name}, {"type", typeName(spec.type)}, {"default", valueToJson(spec.def)}};
    if (spec.type == ValueType::Number) {
        j["min"] = spec.min;
        j["max"] = spec.max;
        j["step"] = spec.step;
        if (*spec.unit) j["unit"] = spec.unit;
    }
    if (!spec.choices.empty()) j["choices"] = spec.choices;
    if (!spec.animatable) j["animatable"] = false;
    return j;
}

json propSpecsToJson(std::span<const PropSpec> specs) {
    json out = json::array();
    for (const auto& s : specs) out.push_back(propSpecToJson(s));
    return out;
}

json effectSpecsToJson(const std::vector<EffectSpec>& specs) {
    json out = json::array();
    for (const auto& e : specs) out.push_back({{"type", e.type}, {"label", e.label}, {"params", propSpecsToJson(e.props)}});
    return out;
}

json luaEntriesToJson(const std::vector<LuaApiEntry>& entries) {
    json out = json::array();
    for (const auto& e : entries) out.push_back({{"name", e.name}, {"signature", e.signature}, {"summary", e.summary}});
    return out;
}

// Everything an agent needs to name things correctly, generated from the
// specs the editor itself uses.
json schemaJson() {
    json clips = json::array();
    auto clip = [&](ClipKind kind, TrackKind track) {
        clips.push_back({{"kind", clipKindName(kind)}, {"track", trackKindName(track)}, {"props", propSpecsToJson(clipPropSpecs(kind, track))}});
    };
    clip(ClipKind::Text, TrackKind::Video);
    clip(ClipKind::Solid, TrackKind::Video);
    clip(ClipKind::Path, TrackKind::Video);
    clip(ClipKind::Generator, TrackKind::Video);
    clip(ClipKind::Media, TrackKind::Video);
    clip(ClipKind::Media, TrackKind::Audio);
    clip(ClipKind::Synth, TrackKind::Audio);

    json eases = {interpName(Interp::Hold)};  // the presets include linear
    for (const auto& e : easePresets()) eases.push_back(e.name);

    const LuaApi& lua = luaApi();
    return {{"trackKinds", {trackKindName(TrackKind::Video), trackKindName(TrackKind::Audio)}},
            {"clips", clips},
            {"blendModes", findClipProp(ClipKind::Solid, TrackKind::Video, "blend")->choices},
            {"videoEffects", effectSpecsToJson(videoEffectSpecs())},
            {"audioEffects", effectSpecsToJson(audioEffectSpecs())},
            {"transitions", effectSpecsToJson(transitionSpecs())},
            {"eases", eases},
            {"lua",
             {{"variables", luaEntriesToJson(lua.variables)},
              {"functions", luaEntriesToJson(lua.functions)},
              {"canvas", luaEntriesToJson(lua.canvas)},
              {"declarations", luaEntriesToJson(lua.declarations)}}}};
}

}  // namespace

void Commands::registerBuiltins() {
    using A = const json&;
    using C = CommandContext&;
    auto edit = [](Session& s, const std::string& label, const std::function<void(Project&)>& fn) { s.apply(label, fn); };

    // ---- project ----
    add({"help", "List commands, or describe one", {opt("command", "string", "command to describe; omit to list every command")}, [this](A a, C) -> json {
             if (a.contains("command")) {
                 auto it = commands_.find(a["command"]);
                 if (it == commands_.end()) throw EditError(fmt::format("unknown command '{}'", text(a["command"])));
                 return specToJson(it->second);
             }
             json out = json::array();
             for (const auto& [name, spec] : commands_) out.push_back({{"name", name}, {"usage", usage(spec)}, {"summary", spec.summary}});
             return out;
         }});
    add({"schema", "Show clip kinds, properties, effects, transitions, eases, and the Lua API",
         {opt("section", "string", "trackKinds, clips, blendModes, videoEffects, audioEffects, transitions, eases, or lua")},
         [](A a, C) -> json {
             json j = schemaJson();
             if (!a.contains("section")) return j;
             std::string section = a["section"];
             if (!j.contains(section)) throw EditError(fmt::format("unknown section '{}'", section));
             return j[section];
         }});
    add({"batch", "Run commands as one undo step; if any fails, none take effect",
         {req("commands", "json", "list of command lines or {cmd, args} objects"), opt("label", "string", "undo label")},
         [this](A a, C c) -> json {
             const json& list = a["commands"];
             if (!list.is_array()) throw EditError("commands must be a list");
             std::vector<json> requests;
             for (const auto& item : list) {
                 json r = item.is_string() ? requestFromWords(splitWords(item.get<std::string>()), c.cwd) : item;
                 if (r.is_object() && !r.contains("cwd")) r["cwd"] = c.cwd;
                 requests.push_back(std::move(r));
             }
             // These change files, history, or playback, or reply later.
             auto allowed = [](const std::string& name) {
                 static const std::set<std::string> excluded = {"batch", "undo", "redo", "new", "open", "save", "export",
                                                                "export.cancel", "play", "pause", "toggle", "media.transcribe", "timeline.transcribe", "wait"};
                 return !excluded.contains(name) && !name.starts_with("ui.");
             };
             for (size_t i = 0; i < requests.size(); ++i) {
                 const json& r = requests[i];
                 std::string name = r.is_object() && r.contains("cmd") && r["cmd"].is_string() ? r["cmd"].get<std::string>() : "";
                 if (!name.empty() && !allowed(name)) throw EditError(fmt::format("command {} ({}) cannot run in a batch", i + 1, name));
             }
             Session& s = c.session;
             s.beginBatch();
             json results = json::array();
             for (size_t i = 0; i < requests.size(); ++i) {
                 json r = runSync(requests[i]);
                 if (!r.value("ok", false)) {
                     s.rollbackBatch();
                     std::string name = requests[i].is_object() ? requests[i].value("cmd", "") : "";
                     throw EditError(fmt::format("command {} ({}) failed: {}; no changes were made", i + 1, name,
                                                 r.value("error", std::string("unknown error"))));
                 }
                 results.push_back(r.contains("result") ? r["result"] : json());
             }
             std::string label = get<std::string>(a, "label", "batch");
             bool edited = s.commitBatch(label);
             return {{"results", results}, {"undo", edited ? json(label) : json()}};
         }});
    add({"diff", "Show what changed since a revision: added, removed, and changed objects",
         {req("since", "int", "a revision from status, diff, or wait")},
         [](A a, C c) -> json { return revisionDiff(c.session, a["since"].get<int64_t>()); }});
    add({"wait", "Wait until the project changes after a revision, then show the diff",
         {opt("since", "int", "default: the current revision"), opt("timeout", "number", "seconds, default 30")},
         [](A a, C c) -> json {
             Session& s = c.session;
             int64_t since = get<int64_t>(a, "since", int64_t(s.revision()));
             double timeout = std::clamp(get<double>(a, "timeout", 30.0), 0.0, 3600.0);
             json now = revisionDiff(s, since);  // checks that `since` is known
             if (int64_t(s.revision()) > since) return now;
             auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(timeout);
             Reply reply = c.defer();
             s.pollers.push_back([&s, since, deadline, reply] {
                 bool changed = int64_t(s.revision()) > since;
                 if (!changed && std::chrono::steady_clock::now() < deadline) return false;
                 try {
                     json r = revisionDiff(s, since);
                     r["timedOut"] = !changed;
                     reply(std::move(r));
                 } catch (const std::exception& e) {
                     reply({{"error", e.what()}});
                 }
                 return true;
             });
             return nullptr;
         }});
    add({"status", "Session summary: file, time, size, counts, errors, export", {}, [](A, C c) -> json {
             Session& s = c.session;
             const Project& p = s.project();
             Evaluator& ev = s.evaluator();
             return {{"path", s.path()},
                     {"dirty", s.dirty()},
                     {"revision", s.revision()},
                     {"name", p.name},
                     {"time", s.time()},
                     {"playing", s.player().playing()},
                     {"duration", ev.project().duration()},
                     {"settings", settingsToJson(p.settings)},
                     {"tracks", p.tracks.size()},
                     {"clips", p.clips.size()},
                     {"scriptClips", ev.project().clips.size() - p.clips.size()},
                     {"media", p.media.size()},
                     {"transitions", p.transitions.size()},
                     {"markers", p.markers.size()},
                     {"errors", errorsJson(s, s.time())},
                     {"undo", s.history().undoLabels().empty() ? json() : json(s.history().undoLabels().back())},
                     {"export", exportStatus(s)}};
         }});
    add({"show", "Show part of the project as JSON",
         {opt("what", "string", "summary (default), project, tracks, clips, media, transitions, signals, markers, master, settings, script, selection")},
         [](A a, C c) -> json {
             Session& s = c.session;
             const Project& p = s.project();
             std::string what = get<std::string>(a, "what", "summary");
             auto list = [](const auto& items, auto fn) {
                 json out = json::array();
                 for (const auto& x : items) out.push_back(fn(x));
                 return out;
             };
             if (what == "summary") return summaryJson(s);
             if (what == "project") return projectToJson(p);
             if (what == "tracks") return list(p.tracks, trackToJson);
             if (what == "clips") return list(s.evaluator().project().clips, clipToJson);
             if (what == "media") return list(p.media, mediaToJson);
             if (what == "transitions") return list(p.transitions, transitionToJson);
             if (what == "signals")
                 return list(p.signals, [](const SignalDef& d) { return json{{"id", d.id}, {"name", d.name}, {"value", propertyToJson(d.value)}}; });
             if (what == "markers") return list(p.markers, markerToJson);
             if (what == "master") return list(p.masterAudio, effectToJson);
             if (what == "settings") return settingsToJson(p.settings);
             if (what == "script") return p.script;
             if (what == "selection") return selectionJson(s.selection);
             throw EditError(fmt::format("unknown section '{}'", what));
         }});
    add({"new", "Replace the session with a new default project", {}, [](A, C c) -> json {
             c.session.newProject();
             return nullptr;
         }});
    add({"open", "Open a project file", {req("path", "path", ".mfproj file to open")}, [](A a, C c) -> json {
             std::string err;
             if (!c.session.open(a["path"], &err)) throw EditError(err);
             return c.session.path();
         }});
    add({"save", "Save the project (to path, or its current file)", {opt("path", "path", "file to save to (default the open file)")}, [](A a, C c) -> json {
             std::string err;
             if (!c.session.save(get<std::string>(a, "path", ""), &err)) throw EditError(err);
             return c.session.path();
         }});
    add({"settings", "Show or change project settings",
         {opt("width", "int", "frame width in pixels"), opt("height", "int", "frame height in pixels"), opt("fps", "number", "frames per second"), opt("sampleRate", "int", "audio sample rate in Hz"), opt("background", "value", "background color, such as \"#101820\" or [r, g, b, a] in 0..1")},
         [edit](A a, C c) -> json {
             if (!a.empty()) {
                 json patch = a;
                 ProjectSettings next = settingsFromJson(patch, c.session.project().settings);
                 edit(c.session, "settings", [&](Project& p) { edit::setSettings(p, next); });
             }
             return settingsToJson(c.session.project().settings);
         }});

    // ---- media and tracks ----
    add({"media.import", "Probe a file and add it to the media pool", {req("path", "path", "video, audio, or image file")}, [](A a, C c) -> json {
             std::string err;
             Id id = c.session.importMedia(a["path"], &err);
             if (!id) throw EditError(err);
             return mediaToJson(*c.session.project().findMedia(id));
         }});
    add({"media.refresh", "Probe media files again that changed on disk since import (open and the editor do this on their own)",
         {opt("force", "bool", "probe every file, changed or not")}, [](A a, C c) -> json {
             return {{"refreshed", c.session.refreshMedia(get<bool>(a, "force", false))}};
         }});
    add({"media.list", "List media sources", {}, [](A, C c) -> json {
             json out = json::array();
             for (const auto& m : c.session.project().media) {
                 json j = mediaToJson(m);
                 std::string err = c.session.cache().error(m.path);
                 if (!err.empty()) j["error"] = err;
                 out.push_back(j);
             }
             return out;
         }});
    add({"media.inspect", "Describe a media file: scene cuts, silence, loudness, transcript status, and a thumbnail sheet",
         {req("media", "id", "media id or name"), opt("sheet", "path", "also write a contact sheet of the file"), opt("count", "int", "sheet frames (default 12)"),
          opt("threshold", "number", "scene cut sensitivity, 0..1 (default 0.15; lower finds more)")},
         [](A a, C c) -> json {
             Session& s = c.session;
             const MediaSource& m = *s.project().findMedia(resolveMedia(s.project(), a["media"]));
             json j = mediaToJson(m);
             std::string err;
             if (m.hasVideo && m.kind != MediaKind::Image) {
                 std::vector<SceneCut> cuts;
                 if (!detectCuts(m.path, m.duration, get<double>(a, "threshold", 0.15), cuts, &err)) throw EditError(fmt::format("cannot read {}: {}", m.name, err));
                 json list = json::array();
                 for (const auto& cut : cuts) list.push_back({{"time", cut.time}, {"score", std::round(cut.score * 1000) / 1000}});
                 j["cuts"] = list;
             }
             if (m.hasAudio) {
                 int sr = s.project().settings.sampleRate;
                 auto buffer = s.cache().audio(m, sr, true);
                 if (!buffer) throw EditError(fmt::format("cannot decode audio of {}: {}", m.name, s.cache().error(m.path)));
                 AudioAnalyzer analyzer(buffer->sampleRate, 0, int64_t(buffer->frames()), {.step = std::max(1.0, buffer->duration())});
                 analyzer.push(buffer->samples.data(), int(buffer->frames()));
                 json audio = analysisJson(analyzer.finish());
                 audio.erase("steps");
                 j["audio"] = audio;
             }
             j["transcript"] = transcriptSummary(m);
             if (a.contains("sheet")) {
                 if (!m.hasVideo) throw EditError(fmt::format("{} has no video", m.name));
                 int count = get<int>(a, "count", 12);
                 if (count < 1 || count > 400) throw EditError("count must be 1 to 400");
                 VideoDecoder dec;
                 if (!dec.open(m.path, 320, 320, &err)) throw EditError(fmt::format("cannot read {}: {}", m.name, err));
                 double fps = m.fps > 0 ? m.fps : 30, last = std::max(0.0, m.duration - 1 / fps);
                 std::vector<SheetCell> cells;
                 for (int i = 0; i < count; ++i) {
                     double t = count == 1 ? 0 : last * i / (count - 1);
                     ImagePtr frame = dec.frameAt(t);
                     if (!frame) break;
                     if (!cells.empty() && (frame->w != cells[0].frame->w || frame->h != cells[0].frame->h)) break;
                     cells.push_back({frame, formatTimecode(t, fps)});
                 }
                 if (cells.empty()) throw EditError(fmt::format("cannot decode frames of {}", m.name));
                 Image sheet = composeSheet(cells, squareColumns(int(cells.size()), cells[0].frame->w, cells[0].frame->h));
                 std::string path = a["sheet"];
                 if (!savePng(sheet, path.c_str())) throw EditError("cannot write " + path);
                 j["sheet"] = path;
             }
             return j;
         }});
    add({"media.transcribe", "Transcribe speech with whisper-cli; stores words with source times in the project",
         {req("media", "id", "media id or name"), opt("model", "path", kWhisperModelHelp), opt("language", "string", kWhisperLanguageHelp),
          opt("force", "bool", "transcribe again"),
          opt("start", "time", "source time to start at; with start or end, only that range is transcribed and replaces the words there"),
          opt("end", "time", "source time to stop at"), opt("prompt", "string", kWhisperPromptHelp)},
         [](A a, C c) -> json {
             Session& s = c.session;
             Id id = resolveMedia(s.project(), a["media"]);
             const MediaSource& m = *s.project().findMedia(id);
             if (!m.hasAudio) throw EditError(fmt::format("{} has no audio", m.name));
             bool ranged = a.contains("start") || a.contains("end");
             if (m.transcript && !ranged && !get<bool>(a, "force", false)) return transcriptSummary(m);
             TranscribeOptions o;
             o.model = a.contains("model") ? a["model"].get<std::string>() : defaultWhisperModel();
             o.language = get<std::string>(a, "language", fs::path(o.model).stem().extension() == ".en" ? "en" : "auto");
             o.prompt = get<std::string>(a, "prompt", "");
             o.start = get<double>(a, "start", 0.0);
             o.end = get<double>(a, "end", -1.0);
             if (o.start < 0) throw EditError("start must be 0 or later");
             if (o.end >= 0 && o.end <= o.start) throw EditError("end must be after start");
             auto job = std::make_shared<std::future<std::pair<std::optional<Transcript>, std::string>>>(
                 std::async(std::launch::async, [path = m.path, o, old = m.transcript, ranged] {
                     std::string err;
                     auto t = transcribeFile(path, o, &err);
                     // A range replaces the words there and keeps the rest.
                     if (t && ranged && old) t = mergeTranscript(*old, *t, o.start, o.end < 0 ? 1e300 : o.end);
                     return std::pair{std::move(t), err};
                 }));
             s.log(LogLine::Level::Info, "transcribing " + m.name);
             Reply reply = c.defer();
             s.pollers.push_back([&s, job, id, reply] {
                 if (job->wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
                 auto [transcript, err] = job->get();
                 if (!transcript) {
                     reply({{"error", err}});
                     return true;
                 }
                 std::string source = s.setSource("cli");
                 try {
                     auto shared = std::make_shared<const Transcript>(std::move(*transcript));
                     s.apply("transcribe", [&](Project& p) { edit::setTranscript(p, id, shared); });
                     reply(transcriptSummary(*s.project().findMedia(id)));
                 } catch (const std::exception& e) {
                     reply({{"error", e.what()}});
                 }
                 s.setSource(std::move(source));
                 return true;
             });
             return nullptr;
         }});
    add({"timeline.transcribe", "Transcribe the timeline's audio mix with whisper-cli; the script reads the words as transcript.words",
         {opt("tracks", "value", "audio tracks to mix, as a JSON list or comma-separated names (default every unmuted audio track)"),
          opt("start", "time", "default: the first clip on those tracks"), opt("end", "time", "default: the last clip's end"),
          opt("prompt", "string", kWhisperPromptHelp), opt("model", "path", kWhisperModelHelp),
          opt("language", "string", kWhisperLanguageHelp)},
         [](A a, C c) -> json {
             Session& s = c.session;
             Project copy = s.project();
             const Project& ep = s.evaluator().project();
             std::set<Id> chosen;
             if (a.contains("tracks")) {
                 for (const std::string& name : nameList(a["tracks"], "tracks")) {
                     Id t = resolveTrack(ep, name);
                     if (ep.findTrack(t)->kind != TrackKind::Audio) throw EditError(fmt::format("{} is not an audio track", name));
                     chosen.insert(t);
                 }
             } else {
                 for (const auto& t : ep.tracks)
                     if (t.kind == TrackKind::Audio && !t.muted) chosen.insert(t.id);
             }
             for (auto& t : copy.tracks)
                 if (t.kind == TrackKind::Audio) t.muted = !chosen.contains(t.id);
             // whisper puts the first word at 0 s, even after silence, so start at the first clip.
             double first = std::numeric_limits<double>::infinity(), last = 0;
             for (const auto& clip : ep.clips)
                 if (chosen.contains(clip.track)) first = std::min(first, clip.start), last = std::max(last, clip.end());
             if (!std::isfinite(first)) throw EditError("no clips on those audio tracks");
             ExportOptions eo;
             eo.start = get<double>(a, "start", first);
             eo.end = get<double>(a, "end", last);
             if (eo.end <= eo.start) throw EditError("end must be after start");
             TranscribeOptions o;
             o.model = a.contains("model") ? a["model"].get<std::string>() : defaultWhisperModel();
             o.language = get<std::string>(a, "language", fs::path(o.model).stem().extension() == ".en" ? "en" : "auto");
             o.prompt = get<std::string>(a, "prompt", "");
             static std::atomic<int> counter = 0;
             eo.path = (fs::temp_directory_path() / fmt::format("meshframe-mix-{}-{}.wav", getpid(), counter++)).string();
             auto job = std::make_shared<std::future<std::pair<std::optional<Transcript>, std::string>>>(
                 std::async(std::launch::async, [copy = std::move(copy), eo, o] {
                     std::string err;
                     std::optional<Transcript> t;
                     if (exportProject(copy, eo, nullptr, &err)) t = transcribeFile(eo.path, o, &err);
                     std::error_code ec;
                     fs::remove(eo.path, ec);
                     if (t) {
                         for (auto* spans : {&t->segments, &t->words})
                             for (auto& sp : *spans) sp.start += eo.start, sp.end += eo.start;
                         separateSharedStarts(t->words);
                     }
                     return std::pair{std::move(t), err};
                 }));
             s.log(LogLine::Level::Info, "transcribing the timeline");
             Reply reply = c.defer();
             s.pollers.push_back([&s, job, reply, eo] {
                 if (job->wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
                 auto [transcript, err] = job->get();
                 if (!transcript) {
                     reply({{"error", err}});
                     return true;
                 }
                 std::string source = s.setSource("cli");
                 try {
                     auto shared = std::make_shared<const Transcript>(std::move(*transcript));
                     s.apply("transcribe timeline", [&](Project& p) { edit::setTimelineTranscript(p, shared); });
                     std::string text;
                     for (const auto& sp : shared->segments) text += (text.empty() ? "" : " ") + sp.text;
                     reply({{"start", eo.start}, {"end", eo.end}, {"model", shared->model}, {"words", shared->words.size()},
                            {"segments", shared->segments.size()}, {"text", text}});
                 } catch (const std::exception& e) {
                     reply({{"error", e.what()}});
                 }
                 s.setSource(std::move(source));
                 return true;
             });
             return nullptr;
         }});
    add({"timeline.transcript", "Show the timeline transcript's words or segments between timeline times",
         {opt("start", "time", "timeline time (default 0)"), opt("end", "time", "timeline time (default the end)"), opt("words", "bool", "include each word (default true)")},
         [](A a, C c) -> json {
             const auto& t = c.session.project().timelineTranscript;
             if (!t) throw EditError("no timeline transcript; run timeline.transcribe first");
             double start = get<double>(a, "start", 0.0), end = get<double>(a, "end", std::numeric_limits<double>::infinity());
             auto spans = [&](const std::vector<Transcript::Span>& v) {
                 json out = json::array();
                 for (const auto& sp : v)
                     if (sp.end > start && sp.start < end) out.push_back({{"text", sp.text}, {"start", sp.start}, {"end", sp.end}});
                 return out;
             };
             json j = {{"model", t->model}, {"segments", spans(t->segments)}};
             if (get<bool>(a, "words", true)) j["words"] = spans(t->words);
             return j;
         }});
    add({"transcript.get", "Show a media file's transcript between source times",
         {req("media", "id", "media id or name"), opt("start", "time", "source time (default 0)"), opt("end", "time", "source time (default the end)"), opt("words", "bool", "include each word")},
         [](A a, C c) -> json {
             const MediaSource& m = *c.session.project().findMedia(resolveMedia(c.session.project(), a["media"]));
             if (!m.transcript) throw EditError(fmt::format("{} has no transcript; run media.transcribe first", m.name));
             double start = get<double>(a, "start", 0.0), end = get<double>(a, "end", std::numeric_limits<double>::infinity());
             auto spans = [&](const std::vector<Transcript::Span>& v) {
                 json out = json::array();
                 for (const auto& sp : v)
                     if (sp.end > start && sp.start < end) out.push_back({{"text", sp.text}, {"start", sp.start}, {"end", sp.end}});
                 return out;
             };
             json j = {{"media", m.id}, {"name", m.name}, {"segments", spans(m.transcript->segments)}};
             if (get<bool>(a, "words", false)) j["words"] = spans(m.transcript->words);
             return j;
         }});
    add({"captions", "Write captions (SRT, or WebVTT for .vtt) for the speech on the timeline, from media transcripts",
         {req("path", "path", ".srt or .vtt file to write"), opt("replace", "value", R"(words to respell, such as {"VLLM": "vLLM"})"),
          opt("lineLength", "int", "most characters on a line, default 42; captions have up to two lines")},
         [](A a, C c) -> json {
             CaptionOptions o;
             o.lineLength = get<int>(a, "lineLength", 42);
             if (a.contains("replace")) {
                 if (!a["replace"].is_object()) throw EditError(R"(replace must be an object such as {"VLLM": "vLLM"})");
                 for (const auto& [from, to] : a["replace"].items()) o.replace[from] = to.get<std::string>();
             }
             auto captions = timelineCaptions(c.session.evaluator().project(), o);
             if (captions.empty()) throw EditError("no speech to caption; transcribe the media on unmuted audio tracks first");
             std::string path = a["path"];
             writeTextFile(path, formatCaptions(captions, fs::path(path).extension() == ".vtt"));
             return {{"path", path}, {"captions", captions.size()}, {"start", captions.front().start}, {"end", captions.back().end}};
         }});
    add({"transcript.find", "Find spoken words in transcripts; returns source times and where they play on the timeline",
         {req("text", "string", "words to find, matched without case or punctuation"), opt("media", "id", "search one media file (default all)")}, [](A a, C c) -> json {
             const Project& p = c.session.evaluator().project();
             Id media = a.contains("media") ? resolveMedia(p, a["media"]) : 0;
             return findSpeech(p, a["text"], media);
         }});
    add({"media.speech", "Find the spoken ranges of a media file between its pauses, padded; optionally place them as jump cuts",
         {req("media", "id", "media id or name"), opt("start", "time", "source time (default 0)"), opt("end", "time", "source time (default the file's end)"),
          opt("pad", "time", "seconds kept on each side of a removed pause (default 0.07)"),
          opt("min", "time", "shortest quiet that counts as a pause (default 0.5)"),
          opt("threshold", "number", "RMS in dBFS below which 20 ms of audio is quiet (default -40)"),
          opt("place", "time", "place the ranges back to back from this timeline time, as linked media clips"),
          opt("track", "id", "video track for placed clips"), opt("audioTrack", "id", "audio track for placed clips")},
         [edit](A a, C c) -> json {
             Session& s = c.session;
             const Project& cur = s.project();
             const MediaSource& m = *cur.findMedia(resolveMedia(cur, a["media"]));
             if (!m.hasAudio) throw EditError(fmt::format("{} has no audio", m.name));
             auto buffer = s.cache().audio(m, cur.settings.sampleRate, true);
             if (!buffer) throw EditError(fmt::format("cannot decode audio of {}: {}", m.name, s.cache().error(m.path)));
             SpeechOptions o;
             o.pad = get<double>(a, "pad", o.pad);
             o.minPause = get<double>(a, "min", o.minPause);
             o.quietDb = get<double>(a, "threshold", o.quietDb);
             if (o.pad < 0 || o.minPause <= 0) throw EditError("pad must be 0 or more and min above 0");
             double start = get<double>(a, "start", 0.0), end = get<double>(a, "end", buffer->duration());
             if (end <= start) throw EditError("end must be after start");
             auto ranges = spokenRanges(buffer->samples.data(), int64_t(buffer->samples.size() / 2), buffer->sampleRate, start, end, o);
             auto round = [](double v) { return std::round(v * 1000) / 1000; };
             json list = json::array();
             double kept = 0;
             for (auto& r : ranges) {
                 r.start = round(r.start), r.end = round(r.end);
                 kept += r.end - r.start;
                 list.push_back({{"start", r.start}, {"end", r.end}});
             }
             json j = {{"media", m.id}, {"start", start}, {"end", std::min(end, buffer->duration())}, {"kept", round(kept)}, {"ranges", list}};
             if (!a.contains("place")) return j;
             if (ranges.empty()) throw EditError("no speech to place");
             Id mediaId = m.id;
             Id vt = a.contains("track") ? resolveTrack(cur, a["track"]) : 0;
             Id at = a.contains("audioTrack") ? resolveTrack(cur, a["audioTrack"]) : 0;
             double t = get<double>(a, "place", 0.0);
             json clips = json::array();
             edit(s, "place speech", [&](Project& p) {
                 for (const auto& r : ranges) {
                     auto ids = edit::addMediaClips(p, mediaId, t, vt, at);
                     for (Id id : ids) {
                         Clip& clip = *p.findClip(id);
                         clip.in = r.start;
                         clip.duration = r.end - r.start;
                     }
                     clips.push_back(ids);
                     t += r.end - r.start;
                 }
             });
             j["clips"] = clips;
             j["placedEnd"] = t;
             return j;
         }});
    add({"media.remove", "Remove a media source and its clips", {req("media", "id", "media id or name; clips that use it are removed too")}, [edit](A a, C c) -> json {
             Id id = resolveMedia(c.session.project(), a["media"]);
             edit(c.session, "remove media", [&](Project& p) { edit::removeMedia(p, id); });
             return nullptr;
         }});
    add({"track.add", "Add a track", {req("kind", "string", "video or audio"), opt("name", "string", "default V1, V2, ... or A1, A2, ...")}, [edit](A a, C c) -> json {
             std::string kind = a["kind"];
             if (kind != "video" && kind != "audio") throw EditError("track kind must be video or audio");
             Id id = 0;
             edit(c.session, "add track", [&](Project& p) {
                 id = edit::addTrack(p, kind == "audio" ? TrackKind::Audio : TrackKind::Video, get<std::string>(a, "name", ""));
             });
             return trackToJson(*c.session.project().findTrack(id));
         }});
    add({"track.ensure", "Add the listed tracks that are missing and put them in order from the bottom; returns every track",
         {req("tracks", "value", "NAME:KIND entries, bottom first, as a JSON list or comma-separated (V1:video,V2:video,A1:audio); "
                                 "KIND may be left out for a track that exists"),
          opt("order", "bool", "move the listed tracks to the bottom in list order (default true); other tracks stay above them")},
         [edit](A a, C c) -> json {
             struct Want {
                 std::string name;
                 std::optional<TrackKind> kind;
             };
             std::vector<Want> wants;
             std::set<std::string> seen;
             for (const std::string& entry : nameList(a["tracks"], "tracks")) {
                 size_t colon = entry.find(':');
                 Want w{entry.substr(0, colon), std::nullopt};
                 if (colon != std::string::npos) {
                     std::string kind = entry.substr(colon + 1);
                     if (kind != "video" && kind != "audio") throw EditError(fmt::format("{}: kind must be video or audio", entry));
                     w.kind = kind == "audio" ? TrackKind::Audio : TrackKind::Video;
                 }
                 if (w.name.empty()) throw EditError(fmt::format("{}: no track name", entry));
                 if (!seen.insert(w.name).second) throw EditError(fmt::format("{} is listed twice", w.name));
                 wants.push_back(std::move(w));
             }
             bool order = get<bool>(a, "order", true);
             json added;
             bool moved = false;
             auto run = [&](Project& p) {
                 added = json::array();
                 moved = false;
                 for (const Want& w : wants) {
                     const Track* t = p.findTrackByName(w.name);
                     if (t && w.kind && t->kind != *w.kind)
                         throw EditError(fmt::format("{} is an {} track, not {}", w.name, trackKindName(t->kind), trackKindName(*w.kind)));
                     if (t) continue;
                     if (!w.kind) throw EditError(fmt::format("no track {}; give its kind as {}:video or {}:audio", w.name, w.name, w.name));
                     edit::addTrack(p, *w.kind, w.name);
                     added.push_back(w.name);
                 }
                 if (order)
                     for (size_t i = 0; i < wants.size(); ++i) {
                         Id id = p.findTrackByName(wants[i].name)->id;
                         if (p.trackIndex(id) != int(i)) edit::moveTrack(p, id, int(i)), moved = true;
                     }
             };
             // Only a change makes an undo step, so repeated calls leave no trace.
             Project trial = c.session.project();
             run(trial);
             if (!added.empty() || moved) edit(c.session, "ensure tracks", run);
             json tracks = json::array();
             for (const auto& t : c.session.project().tracks) tracks.push_back(trackToJson(t));
             return {{"added", added}, {"tracks", tracks}};
         }});
    add({"track.remove", "Remove a track and its clips", {req("track", "id", "track id or name")}, [edit](A a, C c) -> json {
             Id id = resolveTrack(c.session.project(), a["track"]);
             edit(c.session, "remove track", [&](Project& p) { edit::removeTrack(p, id); });
             return nullptr;
         }});
    add({"track.set", "Rename, mute, hide, or lock a track, or set an audio track's gain and limiter",
         {req("track", "id", "track id or name"), opt("name", "string", "new name"), opt("muted", "bool", "audio tracks: leave out of the mix"), opt("hidden", "bool", "video tracks: leave out of the frame"), opt("locked", "bool", "refuse edits to its clips"),
          opt("gain", "number", "audio tracks: static gain in dB"),
          opt("limit", "value", "audio tracks: peak limiter ceiling in dBFS, or off")},
         [edit](A a, C c) -> json {
             Id id = resolveTrack(c.session.project(), a["track"]);
             edit::TrackFlags f;
             if (a.contains("name")) f.name = a["name"].get<std::string>();
             if (a.contains("muted")) f.muted = a["muted"].get<bool>();
             if (a.contains("hidden")) f.hidden = a["hidden"].get<bool>();
             if (a.contains("locked")) f.locked = a["locked"].get<bool>();
             if (a.contains("gain")) f.gain = a["gain"].get<double>();
             if (a.contains("limit")) {
                 const json& l = a["limit"];
                 if (l.is_string() && l == "off") f.limit = std::optional<double>();
                 else if (l.is_number()) f.limit = std::optional<double>(l.get<double>());
                 else throw EditError("limit must be a number of dBFS or off");
             }
             edit(c.session, "track settings", [&](Project& p) { edit::setTrack(p, id, f); });
             return trackToJson(*c.session.project().findTrack(id));
         }});
    add({"track.loudness", "Set an audio track's static gain to reach a loudness target, with a peak limiter",
         {req("track", "id", "audio track id or name"), req("lufs", "number", "integrated loudness target of the track alone"),
          opt("peak", "value", "limiter ceiling in dBFS (default -1), or off for no limiter"),
          opt("start", "time", "default: the track's first clip"), opt("end", "time", "default: its last clip's end")},
         [edit](A a, C c) -> json {
             Session& s = c.session;
             Id id = resolveTrack(s.project(), a["track"]);
             const Track& track = *s.project().findTrack(id);
             if (track.kind != TrackKind::Audio) throw EditError(fmt::format("{} is not an audio track", track.name));
             // Measure the track alone, before its own gain and limiter and the master chain.
             Project solo = s.project();
             for (auto& t : solo.tracks) {
                 if (t.kind == TrackKind::Audio) t.muted = t.id != id;
                 if (t.id == id) t.gain = 0, t.limit.reset();
             }
             solo.masterAudio.clear();
             Evaluator ev;
             ev.setProject(solo);
             double first = std::numeric_limits<double>::infinity(), last = 0;
             for (const auto& clip : ev.project().clips)
                 if (clip.track == id) first = std::min(first, clip.start), last = std::max(last, clip.end());
             if (!std::isfinite(first)) throw EditError(fmt::format("{} has no clips", track.name));
             double start = get<double>(a, "start", first), end = get<double>(a, "end", last);
             if (end <= start) throw EditError("end must be after start");
             auto measured = measureMixLoudness(ev, start, end);
             if (!measured) throw EditError(fmt::format("{} is silent from {} to {}", track.name, start, end));
             double target = a["lufs"].get<double>();
             edit::TrackFlags f;
             bool off = a.contains("peak") && a["peak"].is_string() && a["peak"] == "off";
             std::optional<double> limit;
             if (!off) {
                 const json& pk = a.contains("peak") ? a["peak"] : json(-1.0);
                 if (!pk.is_number()) throw EditError("peak must be a number of dBFS or off");
                 limit = pk.get<double>();
             }
             double gain = std::clamp(target - *measured, -60.0, 40.0);
             // The limiter can take some loudness off; measure with it and make that up.
             for (int pass = 0; limit && pass < 2; ++pass) {
                 for (auto& t : solo.tracks)
                     if (t.id == id) t.gain = gain, t.limit = limit;
                 ev.setProject(solo);
                 auto limited = measureMixLoudness(ev, start, end);
                 if (!limited || std::abs(target - *limited) < 0.1) break;
                 gain = std::clamp(gain + target - *limited, -60.0, 40.0);
             }
             f.gain = gain;
             f.limit = limit;
             edit(s, "track loudness", [&](Project& p) { edit::setTrack(p, id, f); });
             json j = trackToJson(*s.project().findTrack(id));
             j["measuredLufs"] = *measured;
             j["start"] = start;
             j["end"] = end;
             return j;
         }});
    add({"track.move", "Move a track to an index (0 = bottom)", {req("track", "id", "track id or name"), req("index", "int", "new position, 0 at the bottom")}, [edit](A a, C c) -> json {
             Id id = resolveTrack(c.session.project(), a["track"]);
             edit(c.session, "move track", [&](Project& p) { edit::moveTrack(p, id, a["index"].get<int>()); });
             return nullptr;
         }});

    // ---- clips ----
    add({"clip.add", "Add a text, solid, path, group, generator, or synth clip",
         {req("kind", "string", "text, solid, path, group, generator, synth"), req("track", "id", "track id or name"), req("start", "time", "timeline time"),
          req("duration", "time", "seconds, or a timecode"), opt("name", "string", "name for prop and clip commands; need not be unique, but ids are then required"), opt("props", "json", "property object; for path clips use shape, path, fill, stroke, width, height; see schema clips"),
          opt("insert", "bool", "push later clips right to make room")},
         [edit](A a, C c) -> json {
             auto kind = parseClipKind(a["kind"].get<std::string>());
             if (!kind || *kind == ClipKind::Media) throw EditError("kind must be text, solid, path, group, generator, or synth; use clip.media for media");
             Clip clip;
             clip.kind = *kind;
             clip.track = resolveTrack(c.session.project(), a["track"]);
             clip.start = a["start"];
             clip.duration = a["duration"];
             clip.name = get<std::string>(a, "name", "");
             json props = get<json>(a, "props", json::object());
             if (!props.is_object()) throw EditError("props must be an object");
             Id id = 0;
             edit(c.session, "add clip", [&](Project& p) {
                 id = edit::addClip(p, clip);
                 for (auto it = props.begin(); it != props.end(); ++it) edit::setProp(p, id, it.key(), propertyFromJson(it.value()));
                 if (get<bool>(a, "insert", false)) edit::rippleInsert(p, {id});
             });
             return clipToJson(*c.session.project().findClip(id));
         }});
    add({"path.import", "Import SVG or raw .path/.txt geometry as editable clips in paint order; embeds geometry and paint, returns clip objects, and undoes as one step",
         {req("path", "path", "SVG geometry or raw SVG path data; unsupported SVG features fail without edits"),
          req("track", "id", "destination video track"), req("start", "time", "shared timeline start"),
          req("duration", "time", "shared clip duration"), opt("name", "string", "name prefix; multiple elements receive numbered names")},
         [edit](A a, C c) -> json {
             auto paths = importPaths(a["path"].get<std::string>());
             Id track = resolveTrack(c.session.project(), a["track"]);
             std::vector<Id> ids;
             edit(c.session, "import paths", [&](Project& p) {
                 ids = edit::addImportedPaths(p, paths, track, a["start"], a["duration"], get<std::string>(a, "name", ""));
             });
             json result = json::array();
             for (Id id : ids) result.push_back(clipToJson(*c.session.project().findClip(id)));
             return result;
         }});
    add({"clip.media", "Place a media source on the timeline (linked A/V pair when it has both)",
         {req("media", "id", "media id or name"), opt("start", "time", "timeline time (default 0)"), opt("track", "id", "video track"), opt("audioTrack", "id", "audio track (default the first)"),
          opt("insert", "bool", "push later clips right to make room")},
         [edit](A a, C c) -> json {
             const Project& cur = c.session.project();
             Id media = resolveMedia(cur, a["media"]);
             Id vt = a.contains("track") ? resolveTrack(cur, a["track"]) : 0;
             Id at = a.contains("audioTrack") ? resolveTrack(cur, a["audioTrack"]) : 0;
             std::vector<Id> ids;
             edit(c.session, "add media clip", [&](Project& p) {
                 ids = edit::addMediaClips(p, media, get<double>(a, "start", 0.0), vt, at);
                 if (get<bool>(a, "insert", false)) edit::rippleInsert(p, ids);
             });
             return ids;
         }});
    add({"clip.move", "Move a clip in time and optionally to another track",
         {req("clip", "id", "clip id or name"), req("start", "time", "new timeline start"), opt("track", "id", "move to this track too"), opt("linked", "bool", "move linked clips (default true)")},
         [edit](A a, C c) -> json {
             const Project& cur = c.session.project();
             Id id = resolveClip(cur, a["clip"]);
             std::optional<Id> track;
             if (a.contains("track")) track = resolveTrack(cur, a["track"]);
             edit(c.session, "move clip", [&](Project& p) { edit::moveClip(p, id, a["start"], track, get<bool>(a, "linked", true)); });
             return clipToJson(*c.session.project().findClip(id));
         }});
    add({"clip.trim", "Set a clip's start and duration (source offset follows the start)",
         {req("clip", "id", "clip id or name"), req("start", "time", "new timeline start"), req("duration", "time", "new duration"), opt("linked", "bool", "trim linked clips too (default true)"),
          opt("ripple", "bool", "shift later clips by the change in end time")},
         [edit](A a, C c) -> json {
             Id id = resolveClip(c.session.project(), a["clip"]);
             bool linked = get<bool>(a, "linked", true);
             edit(c.session, "trim clip", [&](Project& p) {
                 if (get<bool>(a, "ripple", false)) edit::rippleTrimClip(p, id, a["start"], a["duration"], linked);
                 else edit::trimClip(p, id, a["start"], a["duration"], linked);
             });
             return clipToJson(*c.session.project().findClip(id));
         }});
    add({"clip.split", "Split a clip at a timeline time; returns the new right-hand ids",
         {req("clip", "id", "clip id or name"), req("time", "time", "timeline time inside the clip"), opt("linked", "bool", "split linked clips too (default true)")}, [edit](A a, C c) -> json {
             Id id = resolveClip(c.session.project(), a["clip"]);
             std::vector<Id> ids;
             edit(c.session, "split clip", [&](Project& p) { ids = edit::splitClip(p, id, a["time"], get<bool>(a, "linked", true)); });
             return ids;
         }});
    add({"clip.remove", "Remove a clip",
         {req("clip", "id", "clip id or name"), opt("linked", "bool", "remove linked clips too (default true)"), opt("ripple", "bool", "pull later clips left to fill its time")},
         [edit](A a, C c) -> json {
             Id id = resolveClip(c.session.project(), a["clip"]);
             bool linked = get<bool>(a, "linked", true);
             edit(c.session, "remove clip", [&](Project& p) {
                 if (get<bool>(a, "ripple", false)) edit::rippleRemoveClip(p, id, linked);
                 else edit::removeClip(p, id, linked);
             });
             return nullptr;
         }});
    add({"close-gaps", "Remove empty time where no track has a clip, pulling later clips left",
         {opt("start", "time", "timeline time to start from (default 0)"), opt("end", "time", "timeline time to stop at (default the end)")}, [edit](A a, C c) -> json {
             std::vector<std::pair<double, double>> gaps;
             edit(c.session, "close gaps", [&](Project& p) {
                 gaps = edit::closeGaps(p, get<double>(a, "start", 0.0), get<double>(a, "end", std::numeric_limits<double>::infinity()));
             });
             json out = json::array();
             for (auto [start, end] : gaps) out.push_back({{"start", start}, {"end", end}});
             return out;
         }});
    add({"clip.rename", "Rename a clip", {req("clip", "id", "clip id or name"), req("name", "string", "new name")}, [edit](A a, C c) -> json {
             Id id = resolveClip(c.session.project(), a["clip"]);
             edit(c.session, "rename clip", [&](Project& p) { edit::renameClip(p, id, a["name"]); });
             return nullptr;
         }});
    add({"clip.speed", "Set playback speed, including linked clips by default",
         {req("clip", "id", "clip id or name"), req("speed", "number", "playback rate; 2 plays twice as fast and halves the duration"), opt("linked", "bool", "change linked clips too (default true)")}, [edit](A a, C c) -> json {
             Id id = resolveClip(c.session.project(), a["clip"]);
             edit(c.session, "clip speed", [&](Project& p) { edit::setClipSpeed(p, id, a["speed"], get<bool>(a, "linked", true)); });
             return clipToJson(*c.session.project().findClip(id));
         }});
    add({"clip.unlink", "Unlink a clip from its A/V partner", {req("clip", "id", "clip id or name")}, [edit](A a, C c) -> json {
             Id id = resolveClip(c.session.project(), a["clip"]);
             edit(c.session, "unlink clip", [&](Project& p) { edit::unlinkClip(p, id); });
             return nullptr;
         }});
    add({"clip.get", "Show a clip with its evaluated property values", {req("clip", "id", "clip id or name"), opt("time", "time", "timeline time to evaluate at (default the playhead)")}, [](A a, C c) -> json {
             Session& s = c.session;
             Evaluator& ev = s.evaluator();
             const Project& ep = ev.project();
             Id id = resolveClip(ep, a["clip"]);
             const Clip& clip = *ep.findClip(id);
             double t = get<double>(a, "time", s.time());
             ev.setTime(t);
             json j = clipToJson(clip);
             json values = json::object();
             const Track* track = ep.findTrack(clip.track);
             for (const auto& spec : clipPropSpecs(clip.kind, track ? track->kind : TrackKind::Video))
                 values[spec.name] = valueToJson(ev.prop(clip, spec.name));
             j["time"] = t;
             j["values"] = values;
             return j;
         }});

    add({"clip.bounds", "Show the box of pixels a video clip covers at a time, and how it sits in the frame",
         {req("clip", "id", "clip id or name"), opt("time", "time", "timeline time (default the playhead)")}, [](A a, C c) -> json {
             Session& s = c.session;
             const Project& ep = s.evaluator().project();
             const Clip& clip = *ep.findClip(resolveClip(ep, a["clip"]));
             const Track* track = ep.findTrack(clip.track);
             if (!track || track->kind != TrackKind::Video) throw EditError(fmt::format("clip '{}' is not on a video track", clip.name));
             double t = get<double>(a, "time", s.time());
             const auto& st = ep.settings;
             ClipBounds b = measureClip(s, clip, t);
             json j = {{"clip", clip.id}, {"time", t}, {"visible", b.visible}};
             if (!b.visible) return j;
             j["box"] = {{"left", b.left}, {"top", b.top}, {"right", b.right}, {"bottom", b.bottom},
                         {"width", b.right - b.left}, {"height", b.bottom - b.top}};
             j["center"] = {{"x", (b.left + b.right) / 2 - st.width / 2.0}, {"y", (b.top + b.bottom) / 2 - st.height / 2.0}};
             j["inFrame"] = std::round(b.inFrame * 1000) / 1000;
             json edges = json::array();
             if (b.left < 0) edges.push_back("left");
             if (b.top < 0) edges.push_back("top");
             if (b.right > st.width) edges.push_back("right");
             if (b.bottom > st.height) edges.push_back("bottom");
             j["crosses"] = edges;
             j["titleSafe"] = b.titleSafe(st);
             if (b.truncated) j["truncated"] = true;
             return j;
         }});
    add({"check", "Look for problems: gaps, missing media, black frames, unsafe or overlapping text, clipping, loudness, errors",
         {opt("step", "time", "seconds between sampled frames (default 0.5)"), opt("lufs", "number", "loudness target (default -14)"),
          opt("truePeak", "number", "true peak limit in dBTP (default -1)"),
          opt("ignore", "value", "issues to leave out, as a JSON list or comma-separated: KIND (such as unused-media), or KIND:GLOB to match a clip name, media name, or media path (unused-media:whoosh*.wav, unused-media:*/sfx/*)")},
         [](A a, C c) -> json {
             CheckOptions o;
             if (a.contains("ignore")) o.ignore = nameList(a["ignore"], "ignore");
             o.step = get<double>(a, "step", o.step);
             if (o.step <= 0) throw EditError("step must be positive");
             o.lufs = get<double>(a, "lufs", o.lufs);
             o.truePeak = get<double>(a, "truePeak", o.truePeak);
             return checkProject(c.session, o);
         }});
    add({"text.measure", "Measure a text clip's block before scale and rotation",
         {req("text", "string", "text to lay out; a newline starts a line"), opt("size", "number", "default 96"), opt("font", "path", "font file; default the built-in sans"),
          opt("wrap", "number", "width in px to wrap at"), opt("lineHeight", "number", "multiple of the font's line height"),
          opt("outline", "number", "outline width in px")},
         [](A a, C) -> json {
             std::string err;
             std::shared_ptr<Font> font = a.contains("font") ? Font::load(a["font"], &err) : Font::sans();
             if (!font) throw EditError(err.empty() ? "cannot load the font" : err);
             double size = get<double>(a, "size", 96.0);
             if (size < 1) throw EditError("size must be at least 1");
             TextLayout layout{float(size), float(get<double>(a, "wrap", 0.0)), float(get<double>(a, "lineHeight", 1.0)),
                               float(get<double>(a, "outline", 0.0))};
             TextBlock b = layoutTextBlock(*font, a["text"], layout);
             return {{"width", b.w}, {"height", b.h}, {"lines", b.lines}, {"lineHeight", b.lineHeight}};
         }});

    // ---- properties ----
    add({"prop.set", "Set a property to a constant", {req("target", "id", "clip, effect, or transition"), req("name", "string", "property name; see schema clips"), req("value", "value", "number, string, bool, color \"#rrggbb\", or JSON")},
         [edit](A a, C c) -> json {
             Id id = resolveTarget(c.session.project(), a["target"]);
             edit(c.session, "set " + a["name"].get<std::string>(),
                  [&](Project& p) { edit::setPropConstant(p, id, a["name"], valueFromJson(a["value"])); });
             return propertyToJson(propOf(c.session.project(), id, a["name"]));
         }});
    add({"prop.expr", "Set a property to a Lua expression (t, lt, progress, sig.*, prop(clip, name))",
         {req("target", "id", "clip, effect, or transition id or name"), req("name", "string", "property name"), req("expr", "string", "Lua expression; see schema lua for its variables")}, [edit](A a, C c) -> json {
             Id id = resolveTarget(c.session.project(), a["target"]);
             edit(c.session, "expression " + a["name"].get<std::string>(), [&](Project& p) { edit::setPropExpr(p, id, a["name"], a["expr"]); });
             // Evaluate the new expression once while its clip is active, so errors show now.
             evaluatedProp(c.session, id, a["name"], activeTime(c.session, id));
             return {{"errors", errorsJson(c.session, c.session.time())}};
         }});
    add({"prop.key", "Add or replace a keyframe at clip-local time",
         {req("target", "id", "clip, effect, or transition id or name"), req("name", "string", "property name"), req("time", "keytime", "clip-local seconds, or @marker for a timeline time"), req("value", "number", "value at the key"),
          opt("ease", "string", "hold, linear, bezier, or a preset like ease-in-out")},
         [edit](A a, C c) -> json {
             Id id = resolveTarget(c.session.project(), a["target"]);
             std::string name = a["name"];
             double t = keyTime(c.session.project(), id, a["time"]);
             std::string ease = get<std::string>(a, "ease", "");
             const EasePreset* preset = ease.empty() || parseInterp(ease) ? nullptr : findEase(ease);
             if (!ease.empty() && !preset && !parseInterp(ease)) throw EditError(fmt::format("unknown ease '{}'", ease));
             edit(c.session, "keyframe " + name, [&](Project& p) {
                 std::optional<Interp> interp = preset ? std::optional(Interp::Bezier) : (ease.empty() ? std::nullopt : parseInterp(ease));
                 edit::setKeyframe(p, id, name, t, a["value"], interp);
                 if (preset) {
                     const auto& keys = edit::propsOf(p, id).at(name).curve.keys;
                     size_t index = std::ranges::find_if(keys, [&](const Keyframe& k) { return std::abs(k.t - t) < 1e-6; }) - keys.begin();
                     edit::setKeyframeEase(p, id, name, index, Interp::Bezier, preset->x1, preset->y1, preset->x2, preset->y2);
                 }
             });
             return propertyToJson(propOf(c.session.project(), id, name));
         }});
    add({"prop.unkey", "Remove the keyframe at clip-local time", {req("target", "id", "clip, effect, or transition id or name"), req("name", "string", "property name"), req("time", "keytime", "clip-local time of the key")},
         [edit](A a, C c) -> json {
             Id id = resolveTarget(c.session.project(), a["target"]);
             double t = keyTime(c.session.project(), id, a["time"]);
             edit(c.session, "remove keyframe", [&](Project& p) { edit::removeKeyframe(p, id, a["name"], t); });
             return nullptr;
         }});
    add({"prop.get", "Show a property definition and its value at a time", {req("target", "id", "clip, effect, or transition id or name"), req("name", "string", "property name"), opt("time", "time", "timeline time (default the playhead)")},
         [](A a, C c) -> json {
             Session& s = c.session;
             const Project& ep = s.evaluator().project();
             Id id = resolveTarget(ep, a["target"]);
             std::string name = a["name"];
             const Property& prop = propOf(ep, id, name);
             double t = get<double>(a, "time", s.time());
             return {{"mode", propModeName(prop.mode)}, {"property", propertyToJson(prop)}, {"time", t},
                     {"value", valueToJson(evaluatedProp(s, id, name, t))}};
         }});

    // ---- effects and transitions ----
    add({"effect.add", "Add a video or audio effect to a clip, or an audio effect to 'master'",
         {req("target", "id", "clip or master"), req("type", "string", "effect type; see schema videoEffects and audioEffects"), opt("index", "int", "position in the chain (default the end)")}, [edit](A a, C c) -> json {
             std::string type = a["type"];
             bool master = a["target"].is_string() && a["target"] == "master";
             Id clip = master ? 0 : resolveClip(c.session.project(), a["target"]);
             bool audio = findAudioEffect(type) != nullptr;
             if (!audio && !findVideoEffect(type)) throw EditError(fmt::format("unknown effect '{}'", type));
             Id id = 0;
             edit(c.session, "add " + type, [&](Project& p) { id = edit::addEffect(p, clip, audio, type, get<int>(a, "index", -1)); });
             return effectToJson(*findEffectIn(c.session.project(), id));
         }});
    add({"effect.remove", "Remove an effect", {req("effect", "id", "effect id")}, [edit](A a, C c) -> json {
             Id id = a["effect"].is_number() ? a["effect"].get<Id>() : throw EditError("effect needs an id");
             edit(c.session, "remove effect", [&](Project& p) { edit::removeEffect(p, id); });
             return nullptr;
         }});
    add({"effect.move", "Move an effect up (-1) or down (+1) its chain", {req("effect", "id", "effect id"), req("delta", "int", "steps to move: -1 earlier, +1 later")}, [edit](A a, C c) -> json {
             Id id = a["effect"].is_number() ? a["effect"].get<Id>() : throw EditError("effect needs an id");
             edit(c.session, "move effect", [&](Project& p) { edit::moveEffect(p, id, a["delta"]); });
             return nullptr;
         }});
    add({"effect.enable", "Enable or bypass an effect", {req("effect", "id", "effect id"), opt("enabled", "bool", "default true")}, [edit](A a, C c) -> json {
             Id id = a["effect"].is_number() ? a["effect"].get<Id>() : throw EditError("effect needs an id");
             bool on = get<bool>(a, "enabled", true);
             edit(c.session, on ? "enable effect" : "bypass effect", [&](Project& p) { edit::setEffectEnabled(p, id, on); });
             return nullptr;
         }});
    add({"transition.add", "Add a transition across the cut from clip a to clip b",
         {req("a", "id", "outgoing clip id or name"), req("b", "id", "incoming clip id or name, starting where a ends"), opt("type", "string", "crossfade, wipe, dip, slide"), opt("duration", "time", "seconds, centered on the cut (default 1)")},
         [edit](A a, C c) -> json {
             const Project& cur = c.session.project();
             Id ca = resolveClip(cur, a["a"]), cb = resolveClip(cur, a["b"]);
             Id id = 0;
             edit(c.session, "add transition", [&](Project& p) {
                 id = edit::addTransition(p, ca, cb, get<std::string>(a, "type", "crossfade"), get<double>(a, "duration", 1.0));
             });
             return transitionToJson(*c.session.project().findTransition(id));
         }});
    add({"transition.remove", "Remove a transition", {req("transition", "id", "transition id")}, [edit](A a, C c) -> json {
             Id id = a["transition"].is_number() ? a["transition"].get<Id>() : throw EditError("transition needs an id");
             edit(c.session, "remove transition", [&](Project& p) { edit::removeTransition(p, id); });
             return nullptr;
         }});
    add({"transition.set", "Change a transition's type or duration", {req("transition", "id", "transition id"), opt("type", "string", "crossfade, wipe, dip, or slide"), opt("duration", "time", "seconds, centered on the cut")},
         [edit](A a, C c) -> json {
             Id id = a["transition"].is_number() ? a["transition"].get<Id>() : throw EditError("transition needs an id");
             std::optional<std::string> type;
             std::optional<double> dur;
             if (a.contains("type")) type = a["type"].get<std::string>();
             if (a.contains("duration")) dur = a["duration"].get<double>();
             edit(c.session, "transition settings", [&](Project& p) { edit::setTransition(p, id, type, dur); });
             return transitionToJson(*c.session.project().findTransition(id));
         }});
    add({"transition.curve", "Set a transition's mix curve: an ease name or a JSON key list",
         {req("transition", "id", "transition id"), req("curve", "value", "ease name, or a JSON list of keys [{\"t\": 0, \"v\": 0}, ...]")}, [edit](A a, C c) -> json {
             Id id = a["transition"].is_number() ? a["transition"].get<Id>() : throw EditError("transition needs an id");
             Curve curve = curveArg(a["curve"]);
             edit(c.session, "transition curve", [&](Project& p) { edit::setTransitionCurve(p, id, curve); });
             return transitionToJson(*c.session.project().findTransition(id));
         }});

    // ---- script and evaluation ----
    add({"signal.set", "Define a project signal as a constant or an expression",
         {req("name", "string", "signal name; expressions read it as sig.NAME"), opt("value", "value", "constant value"), opt("expr", "string", "Lua expression")}, [edit](A a, C c) -> json {
             if (a.contains("value") == a.contains("expr")) throw EditError("give exactly one of value or expr");
             Property prop = a.contains("expr") ? Property::expression(a["expr"]) : Property::of(valueFromJson(a["value"]));
             edit(c.session, "signal " + a["name"].get<std::string>(), [&](Project& p) { edit::setSignal(p, a["name"], prop); });
             return {{"errors", errorsJson(c.session, c.session.time())}};
         }});
    add({"marker.add", "Add a timeline marker (at the playhead by default); returns it",
         {opt("name", "string", "letters, digits, and _; default M1, M2, ..."), opt("time", "time", "timeline time (default the playhead)"),
          opt("title", "string", "chapter title; titled markers become chapters in exports")},
         [edit](A a, C c) -> json {
             Id id = 0;
             double t = get<double>(a, "time", c.session.time());
             edit(c.session, "add marker", [&](Project& p) {
                 id = edit::addMarker(p, get<std::string>(a, "name", ""), t, get<std::string>(a, "title", ""));
             });
             return markerToJson(*c.session.project().findMarker(id));
         }});
    add({"marker.move", "Move a marker to a time", {req("marker", "id", "marker id or name"), req("time", "time", "new timeline time")}, [edit](A a, C c) -> json {
             Id id = resolveMarker(c.session.project(), a["marker"]);
             edit(c.session, "move marker", [&](Project& p) { edit::moveMarker(p, id, a["time"]); });
             return markerToJson(*c.session.project().findMarker(id));
         }});
    add({"marker.rename", "Rename a marker", {req("marker", "id", "marker id or name"), req("name", "string", "letters, digits, and _")}, [edit](A a, C c) -> json {
             Id id = resolveMarker(c.session.project(), a["marker"]);
             edit(c.session, "rename marker", [&](Project& p) { edit::renameMarker(p, id, a["name"]); });
             return markerToJson(*c.session.project().findMarker(id));
         }});
    add({"marker.title", "Set a marker's chapter title; an empty title makes it a plain marker",
         {req("marker", "id", "marker id or name"), req("title", "string", "chapter title; empty removes it")}, [edit](A a, C c) -> json {
             Id id = resolveMarker(c.session.project(), a["marker"]);
             edit(c.session, "title marker", [&](Project& p) { edit::setMarkerTitle(p, id, a["title"]); });
             return markerToJson(*c.session.project().findMarker(id));
         }});
    add({"chapters", "List the chapters that titled markers make, as YouTube description lines",
         {opt("path", "path", "also write the lines to this file")}, [](A a, C c) -> json {
             const Project& p = c.session.evaluator().project();
             auto chapters = chaptersIn(p, 0, p.duration());
             std::string text = youtubeChapterList(chapters);
             if (a.contains("path")) writeTextFile(a["path"], text);
             json list = json::array();
             for (const Chapter& ch : chapters) list.push_back({{"title", ch.title}, {"start", ch.start}, {"end", ch.end}});
             return {{"chapters", list}, {"text", text}, {"problems", youtubeChapterProblems(chapters)}};
         }});
    add({"marker.remove", "Remove a marker", {req("marker", "id", "marker id or name")}, [edit](A a, C c) -> json {
             Id id = resolveMarker(c.session.project(), a["marker"]);
             edit(c.session, "remove marker", [&](Project& p) { edit::removeMarker(p, id); });
             return nullptr;
         }});
    add({"signal.remove", "Remove a project signal", {req("name", "string", "signal name")}, [edit](A a, C c) -> json {
             edit(c.session, "remove signal", [&](Project& p) { edit::removeSignal(p, a["name"]); });
             return nullptr;
         }});
    add({"script.get", "Show the project script and its error", {}, [](A, C c) -> json {
             const auto& out = c.session.evaluator().script();
             json j = {{"source", c.session.project().script}, {"signals", out.signals}, {"generators", out.generators},
                       {"synths", out.synths}, {"clips", out.clips.size()}};
             if (out.error) j["error"] = {{"line", out.error->line}, {"message", out.error->message}};
             return j;
         }});
    add({"script.set", "Replace the project script from text, a file, or a list of files",
         {opt("source", "string", "Lua source"), opt("file", "path", "a Lua file"),
          opt("files", "value", "Lua files run in order in one environment, as a JSON list or comma-separated; errors name the file and line")},
         [edit](A a, C c) -> json {
             if (int(a.contains("source")) + int(a.contains("file")) + int(a.contains("files")) != 1)
                 throw EditError("give exactly one of source, file, or files");
             auto read = [](const std::string& path) {
                 std::ifstream in(path, std::ios::binary);
                 if (!in) throw EditError("cannot read " + path);
                 return std::string(std::istreambuf_iterator<char>(in), {});
             };
             std::string src;
             if (a.contains("file")) {
                 src = read(a["file"].get<std::string>());
             } else if (a.contains("files")) {
                 std::vector<std::string> list;
                 const json& f = a["files"];
                 if (f.is_array()) {
                     for (const auto& item : f) {
                         if (!item.is_string()) throw EditError("files must be a list of paths");
                         list.push_back(item.get<std::string>());
                     }
                 } else if (f.is_string()) {
                     std::string rest = f.get<std::string>();
                     for (size_t at = 0; at <= rest.size();) {
                         size_t comma = rest.find(',', at);
                         if (comma == std::string::npos) comma = rest.size();
                         if (comma > at) list.push_back(rest.substr(at, comma - at));
                         at = comma + 1;
                     }
                 } else throw EditError("files must be a list of paths");
                 if (list.empty()) throw EditError("files is empty");
                 // Name each file by its path from the client's folder when it is
                 // inside it, else from the project's folder, else in full.
                 fs::path cwd = c.cwd.empty() ? fs::current_path() : fs::path(c.cwd);
                 fs::path projectDir = c.session.path().empty() ? fs::path() : fs::path(c.session.path()).parent_path();
                 auto inside = [](const fs::path& p, const fs::path& dir) {
                     if (dir.empty()) return false;
                     auto rel = p.lexically_relative(dir);
                     return !rel.empty() && *rel.begin() != "..";
                 };
                 std::vector<std::pair<std::string, std::string>> files;
                 for (const auto& item : list) {
                     fs::path p = item;
                     if (p.is_relative()) p = cwd / p;
                     p = p.lexically_normal();
                     std::string name = inside(p, cwd)          ? p.lexically_relative(cwd).string()
                                        : inside(p, projectDir) ? p.lexically_relative(projectDir).string()
                                                                : p.string();
                     files.emplace_back(name, read(p.string()));
                 }
                 src = bundleScriptFiles(files);
             } else {
                 src = a["source"];
             }
             edit(c.session, "edit script", [&](Project& p) { edit::setScript(p, src); });
             const auto& out = c.session.evaluator().script();
             json j = {{"signals", out.signals}, {"generators", out.generators}, {"synths", out.synths}, {"clips", out.clips.size()}};
             if (!out.files.empty()) j["files"] = out.files;
             if (out.error) {
                 j["error"] = {{"line", out.error->line}, {"message", out.error->message}};
                 if (!out.error->file.empty()) j["error"]["file"] = out.error->file;
             }
             json clipErrors = json::array();
             for (const auto& e : c.session.evaluator().errors())
                 if (e.key == "script" && (!out.error || e.message != out.error->message)) {
                     json ej = {{"message", e.message}};
                     if (e.line) ej["line"] = e.line;
                     if (!e.file.empty()) ej["file"] = e.file;
                     clipErrors.push_back(std::move(ej));
                 }
             if (!clipErrors.empty()) j["clipErrors"] = clipErrors;
             return j;
         }});
    add({"eval", "Evaluate a Lua expression or statement at a time", {req("code", "string", "Lua expression, or statements"), opt("time", "time", "timeline time (default the playhead)")}, [](A a, C c) -> json {
             Evaluator& ev = c.session.evaluator();
             ev.setTime(get<double>(a, "time", c.session.time()));
             std::string err;
             Value v = ev.eval(a["code"], &err);
             if (!err.empty()) throw EditError(err);
             return valueToJson(v);
         }});
    add({"graph", "Show the reactive graph: nodes, values, and dependencies", {opt("time", "time", "timeline time (default the playhead)")}, [](A a, C c) -> json {
             Evaluator& ev = c.session.evaluator();
             ev.setTime(get<double>(a, "time", c.session.time()));
             ev.refreshOutputs();
             json nodes = json::array();
             const Graph& g = ev.graph();
             for (size_t i = 0; i < g.size(); ++i) {
                 const auto& n = g.node(Graph::Index(i));
                 json deps = json::array();
                 for (auto d : n.deps) deps.push_back(g.node(d).key);
                 json j = {{"key", n.key}, {"kind", kindName(n.kind)}, {"value", valueToJson(n.value)}, {"deps", deps}, {"evals", n.evalCount}};
                 if (!n.label.empty()) j["label"] = n.label;
                 if (!n.error.empty()) j["error"] = n.error;
                 nodes.push_back(j);
             }
             return nodes;
         }});
    add({"errors", "List script, expression, and render errors", {}, [](A, C c) -> json { return errorsJson(c.session, c.session.time()); }});

    // ---- transport and output ----
    add({"seek", "Move the playhead", {req("time", "time", "timeline time")}, [](A a, C c) -> json {
             c.session.seek(a["time"]);
             return c.session.time();
         }});
    add({"play", "Start playback", {}, [](A, C c) -> json {
             if (!c.session.player().playing()) c.session.togglePlay();
             return c.session.time();
         }});
    add({"pause", "Pause playback", {}, [](A, C c) -> json {
             c.session.player().pause();
             return c.session.time();
         }});
    add({"toggle", "Toggle playback", {}, [](A, C c) -> json {
             c.session.togglePlay();
             return {{"playing", c.session.player().playing()}, {"time", c.session.time()}};
         }});
    add({"time", "Show the playhead and transport state", {}, [](A, C c) -> json {
             return {{"time", c.session.time()}, {"playing", c.session.player().playing()},
                     {"duration", c.session.evaluator().project().duration()}};
         }});
    add({"frame", "Render the frame at a time to a PNG",
         {req("path", "path", "PNG file to write"), opt("time", "time", "timeline time (default the playhead)"), opt("width", "int", "output width (default the project width)"), opt("height", "int", "output height (default keeps the aspect)")}, [](A a, C c) -> json {
             Session& s = c.session;
             const auto& st = s.project().settings;
             int w = get<int>(a, "width", 0), h = get<int>(a, "height", 0);
             if (w > 0 && h <= 0) h = std::max(2, int(std::lround(double(w) * st.height / st.width)));
             if (h > 0 && w <= 0) w = std::max(2, int(std::lround(double(h) * st.width / st.height)));
             if (w <= 0) w = st.width, h = st.height;
             if (w > 16384 || h > 16384) throw EditError("frame size too large");
             double t = get<double>(a, "time", s.time());
             auto img = s.renderFrame(t, w, h);
             std::string path = a["path"];
             if (!savePng(*img, path.c_str())) throw EditError("cannot write " + path);
             return {{"path", path}, {"time", t}, {"width", img->w}, {"height", img->h}, {"errors", errorsJson(s, t)}};
         }});
    add({"sheet", "Render a grid of frames with timecodes to a PNG (a contact sheet)",
         {req("path", "path", "PNG file to write"), opt("start", "time", "default: project or clip start"), opt("end", "time", "default: project or clip end"),
          opt("count", "int", "evenly spaced frames (default 12)"), opt("every", "time", "a frame at this step instead of count"),
          opt("clip", "id", "use this clip's range"), opt("width", "int", "cell width (default 320)"), opt("columns", "int", "cells per row (default about square)")},
         [](A a, C c) -> json {
             Session& s = c.session;
             const Project& ep = s.evaluator().project();
             const auto& st = ep.settings;
             double start = 0, end = ep.duration();
             if (a.contains("clip")) {
                 const Clip& clip = *ep.findClip(resolveClip(ep, a["clip"]));
                 start = clip.start, end = clip.end();
             }
             start = get<double>(a, "start", start);
             end = get<double>(a, "end", end);
             if (a.contains("count") && a.contains("every")) throw EditError("give count or every, not both");
             double frame = 1 / st.fps;
             auto snap = [&](double t) { return std::round(t * st.fps) / st.fps; };
             double last = snap(end - frame);
             start = snap(start);
             if (last < start) throw EditError("the range is empty; give start and end, or add clips");
             std::vector<double> times;
             if (a.contains("every")) {
                 double every = a["every"];
                 if (every < frame) throw EditError("every must be at least one frame");
                 for (double t = start; t <= last + 1e-9 && times.size() <= 400; t += every) times.push_back(snap(t));
             } else {
                 int count = get<int>(a, "count", 12);
                 if (count < 1) throw EditError("count must be at least 1");
                 for (int i = 0; i < count && i <= 400; ++i)
                     times.push_back(snap(count == 1 ? start : start + (last - start) * i / (count - 1)));
             }
             times.erase(std::unique(times.begin(), times.end()), times.end());
             if (times.size() > 400) throw EditError("a sheet holds at most 400 frames");

             int w = get<int>(a, "width", 320);
             if (w < 16 || w > 4096) throw EditError("width must be 16 to 4096");
             int h = std::max(2, int(std::lround(double(w) * st.height / st.width)));
             std::vector<SheetCell> cells;
             json info = json::array();
             json errors = json::array();
             for (double t : times) {
                 std::string label = formatTimecode(t, st.fps);
                 json cell = {{"time", t}, {"timecode", label}};
                 for (const Marker& m : ep.markers)
                     if (std::llround(m.time * st.fps) == std::llround(t * st.fps)) {
                         label += "  @" + m.name;
                         cell["marker"] = m.name;
                         break;
                     }
                 cells.push_back({s.renderFrame(t, w, h), label});
                 for (auto& e : errorsJson(s, t)) {
                     e["time"] = t;
                     errors.push_back(std::move(e));
                 }
                 info.push_back(std::move(cell));
             }
             int columns = get<int>(a, "columns", squareColumns(int(cells.size()), w, h));
             SheetLayout layout;
             Image sheet = composeSheet(cells, columns, &layout);
             std::string path = a["path"];
             if (!savePng(sheet, path.c_str())) throw EditError("cannot write " + path);
             return {{"path", path}, {"width", sheet.w}, {"height", sheet.h}, {"columns", layout.columns}, {"rows", layout.rows},
                     {"cells", info}, {"errors", errors}};
         }});
    add({"audio.analyze", "Measure loudness, peaks, silence, and clipping of the mix or a media file",
         {opt("start", "time", "default: project, clip, or media start"), opt("end", "time", "default: project, clip, or media end"),
          opt("clip", "id", "use this clip's range of the mix"), opt("media", "id", "analyze a media file; times are source times"),
          opt("step", "time", "loudness step (default 0.5)"), opt("silence", "number", "silence threshold in dBFS (default -50)"),
          opt("waveform", "path", "also draw a waveform PNG"), opt("width", "int", "waveform width (default 1200)")},
         [](A a, C c) -> json {
             Session& s = c.session;
             const Project& ep = s.evaluator().project();
             int sr = ep.settings.sampleRate;
             if (a.contains("clip") && a.contains("media")) throw EditError("give clip or media, not both");
             std::shared_ptr<const AudioBuffer> buffer;
             double start = 0, end = ep.duration();
             if (a.contains("media")) {
                 const MediaSource& m = *ep.findMedia(resolveMedia(ep, a["media"]));
                 if (!m.hasAudio) throw EditError(fmt::format("{} has no audio", m.name));
                 buffer = s.cache().audio(m, sr, true);
                 if (!buffer) throw EditError(fmt::format("cannot decode audio of {}: {}", m.name, s.cache().error(m.path)));
                 end = buffer->duration();
             } else if (a.contains("clip")) {
                 const Clip& clip = *ep.findClip(resolveClip(ep, a["clip"]));
                 start = clip.start, end = clip.end();
             }
             start = std::max(0.0, get<double>(a, "start", start));
             end = get<double>(a, "end", end);
             if (buffer) end = std::min(end, buffer->duration()), sr = buffer->sampleRate;
             int64_t first = std::llround(start * sr), frames = std::llround(end * sr) - first;
             if (frames <= 0) throw EditError("the range is empty; give start and end, or add clips");

             AudioAnalysisOptions opt;
             opt.step = get<double>(a, "step", 0.5);
             if (opt.step <= 0) throw EditError("step must be positive");
             opt.silenceDb = get<double>(a, "silence", -50.0);
             int width = get<int>(a, "width", 1200);
             if (a.contains("waveform")) {
                 if (width < 16 || width > 8192) throw EditError("width must be 16 to 8192");
                 opt.columns = width;
             }
             AudioAnalysis result;
             if (buffer) {
                 AudioAnalyzer analyzer(sr, double(first) / sr, frames, opt);
                 analyzer.push(buffer->samples.data() + first * 2, int(frames));
                 result = analyzer.finish();
             } else {
                 result = analyzeMix(s, start, end, opt);
             }
             json j = analysisJson(result);
             j["source"] = buffer ? "media" : "mix";
             if (a.contains("waveform")) {
                 std::vector<std::pair<double, std::string>> marks;
                 if (!buffer)
                     for (const Marker& m : ep.markers) marks.push_back({m.time, m.name});
                 Image img = drawWaveform(result, 200, marks);
                 std::string path = a["waveform"];
                 if (!savePng(img, path.c_str())) throw EditError("cannot write " + path);
                 j["waveform"] = path;
             }
             return j;
         }});
    add({"export", "Export MP4 (H.264 + AAC) or WAV in the background",
         {req("path", "path", ".mp4 or .wav file to write"), opt("width", "int", "output width (default the project width)"), opt("height", "int", "output height (default the project height)"), opt("start", "time", "timeline time (default 0)"), opt("end", "time", "timeline time (default the end of the last clip, script clips included)"),
          opt("crf", "int", "x264 quality, lower is better (default 18)"), opt("wait", "bool", "reply when the export finishes"),
          opt("lufs", "number", "loudness target: measure the mix, apply a static gain to reach it, and limit peaks"),
          opt("peak", "number", "peak ceiling in dBFS with lufs (default -1)")},
         [](A a, C c) -> json {
             Session& s = c.session;
             ExportOptions o;
             o.path = a["path"];
             o.width = get<int>(a, "width", 0);
             o.height = get<int>(a, "height", 0);
             o.start = get<double>(a, "start", 0.0);
             o.end = get<double>(a, "end", -1.0);
             o.crf = get<int>(a, "crf", 18);
             if (a.contains("lufs")) o.lufs = a["lufs"].get<double>();
             o.peak = get<double>(a, "peak", -1.0);
             if (o.peak > 0) throw EditError("peak must be 0 dBFS or lower");
             std::string err;
             if (!s.exportJob().start(s.project(), o, &err)) throw EditError(err);
             s.log(LogLine::Level::Info, "export started: " + o.path);
             if (!get<bool>(a, "wait", false)) return exportStatus(s);
             Reply reply = c.defer();
             s.pollers.push_back([&s, reply] {
                 if (s.exportJob().running()) return false;
                 json st = exportStatus(s);
                 if (st.contains("error")) reply({{"error", st["error"]}});
                 else reply(st);
                 return true;
             });
             return nullptr;
         }});
    add({"export.status", "Show export progress", {}, [](A, C c) -> json { return exportStatus(c.session); }});
    add({"export.cancel", "Cancel the running export", {}, [](A, C c) -> json {
             c.session.exportJob().cancel();
             return nullptr;
         }});

    // ---- history and session state ----
    add({"undo", "Undo the last edit", {}, [](A, C c) -> json { return c.session.undo(); }});
    add({"redo", "Redo the last undone edit", {}, [](A, C c) -> json { return c.session.redo(); }});
    add({"history", "List undo and redo steps", {}, [](A, C c) -> json {
             return {{"undo", c.session.history().undoLabels()}, {"redo", c.session.history().redoLabels()}};
         }});
    add({"select", "Show or set the selection",
         {opt("clips", "value", "id, name, or list"), opt("track", "id", "track id or name"), opt("media", "id", "media id or name"), opt("effect", "id", "effect id"),
          opt("transition", "id", "transition id"), opt("prop", "string", "property name of the selected clip")},
         [](A a, C c) -> json {
             Session& s = c.session;
             const Project& p = s.project();
             if (!a.empty()) {
                 Selection sel;
                 if (a.contains("clips")) {
                     json list = a["clips"].is_array() ? a["clips"] : json::array({a["clips"]});
                     for (const auto& v : list)
                         if (!(v.is_string() && v.get<std::string>().empty())) sel.clips.push_back(resolveClip(p, v));
                 }
                 if (a.contains("track")) sel.track = resolveTrack(p, a["track"]);
                 if (a.contains("media")) sel.media = resolveMedia(p, a["media"]);
                 if (a.contains("effect")) sel.effect = resolveTarget(p, a["effect"]);
                 if (a.contains("transition")) sel.transition = resolveTarget(p, a["transition"]);
                 sel.prop = get<std::string>(a, "prop", "");
                 s.selection = sel;
             }
             return selectionJson(s.selection);
         }});
    add({"log", "Show log lines after a sequence number", {opt("since", "int", "sequence number; lines after it (default all)")}, [](A a, C c) -> json {
             c.session.evaluator();  // run a pending script so its log lines are included
             const auto& lines = c.session.logLines();
             uint64_t first = c.session.logCount() - lines.size();
             uint64_t since = get<uint64_t>(a, "since", 0);
             json out = json::array();
             for (size_t i = 0; i < lines.size(); ++i) {
                 uint64_t seq = first + i + 1;
                 if (seq <= since) continue;
                 const char* lv = lines[i].level == LogLine::Level::Error ? "error" : lines[i].level == LogLine::Level::Warn ? "warn" : "info";
                 out.push_back({{"seq", seq}, {"level", lv}, {"text", lines[i].text}});
             }
             return out;
         }});
    add({"levels", "Show the master meter levels (linear peak and RMS)", {}, [](A, C c) -> json {
             const auto& l = c.session.player().levels();
             return {{"peak", l.peak}, {"rms", l.rms}};
         }});
}

}  // namespace mf
