#pragma once

#include "model/serialize.hpp"
#include "session/session.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mf {

// Argument types: id (number or name), number, int, bool, string, value (JSON
// if it parses, else a string), json, path (resolved against the client's cwd),
// time (seconds, 90f, timecode, clock, or @marker), and keytime (a clip-local
// time; @marker is measured from the target's start).
struct ArgSpec {
    std::string name;
    std::string type;
    bool required = false;
    std::string help;
};

using Reply = std::function<void(json)>;

class CommandContext {
public:
    CommandContext(Session& s, Reply reply, std::string cwd = "") : session(s), cwd(std::move(cwd)), reply_(std::move(reply)) {}
    Session& session;
    const std::string cwd;  // the client's working directory
    // Takes over the reply; the handler's return value is ignored. Call the
    // returned function once with the result (or throw-free {"error": ...}).
    Reply defer() {
        deferred_ = true;
        return reply_;
    }
    bool deferred() const { return deferred_; }

private:
    Reply reply_;
    bool deferred_ = false;
};

using Handler = std::function<json(const json& args, CommandContext& ctx)>;

struct CommandSpec {
    std::string name;
    std::string summary;
    std::vector<ArgSpec> args;
    Handler fn;
};

// Named commands over a Session. Requests are {"cmd", "args", "argv", "cwd", "id"};
// positional argv strings fill declared args in order. Replies are
// {"ok": true, "result": ...} or {"ok": false, "error": "..."}, plus the
// request's "id" when it has one.
class Commands {
public:
    explicit Commands(Session& s);

    void add(CommandSpec spec);
    const std::map<std::string, CommandSpec>& all() const { return commands_; }

    void run(const json& request, Reply reply);
    // Runs to completion, ticking the session while a reply is deferred.
    json runSync(const json& request);

    // Builds a request from CLI-style words: name, positional values, key=value pairs.
    static json requestFromWords(const std::vector<std::string>& words, const std::string& cwd);
    // Splits a command line into words. Single and double quotes group words;
    // a backslash escapes the next character outside single quotes.
    static std::vector<std::string> splitWords(std::string_view line);
    // Plain text for a `help` result: the command list, or one command's
    // usage, summary, and arguments.
    static std::string helpText(const json& result);

private:
    json normalize(const CommandSpec& spec, const json& request) const;
    void registerBuiltins();

    Session& session_;
    std::map<std::string, CommandSpec> commands_;
};

// Target lookups that accept ids or names. Throw EditError when not found.
Id resolveClip(const Project& p, const json& v);
Id resolveTrack(const Project& p, const json& v);
Id resolveMedia(const Project& p, const json& v);
Id resolveMarker(const Project& p, const json& v);
// A property owner: clip (id or name), effect id, or transition id.
Id resolveTarget(const Project& p, const json& v);

}  // namespace mf
