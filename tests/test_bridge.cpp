#include "session/server.hpp"
#include "shell_harness.hpp"

#include <fmt/format.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <fstream>
#include <future>
#include <sstream>

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace mf;
using namespace mf::ui;
namespace fs = std::filesystem;

namespace {

struct CliResult {
    int status = -1;
    std::string out;
};

std::string quote(const std::string& s) {
    std::string q = "'";
    for (char c : s) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return q + "'";
}

// Runs meshframe-cli with a shell `stdinFile` redirect when given, in `cwd` when given.
CliResult cli(const std::vector<std::string>& args, const std::string& stdinFile = {}, const std::string& cwd = {}) {
    std::string cmd = (cwd.empty() ? std::string() : "cd " + quote(cwd) + " && ") + quote(std::string(MF_TEST_BIN_DIR) + "/meshframe-cli");
    for (const auto& a : args) cmd += " " + quote(a);
    if (!stdinFile.empty()) cmd += " < " + quote(stdinFile);
    cmd += " 2>&1";
    CliResult r;
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return r;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), p)) > 0) r.out.append(buf, n);
    int st = pclose(p);
    r.status = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    return r;
}

// Runs the CLI on another thread while `pump` serves requests on this one.
CliResult cliWhile(const std::vector<std::string>& args, const std::function<void()>& pump, const std::string& stdinFile = {}) {
    auto f = std::async(std::launch::async, [&] { return cli(args, stdinFile); });
    while (f.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) pump();
    return f.get();
}

std::string writeFile(const fs::path& p, const std::string& text) {
    std::ofstream(p) << text;
    return p.string();
}

// A private runtime directory, so tests never see real sessions.
struct RuntimeDir {
    fs::path path = fs::path("/tmp") / ("mf-test-" + std::to_string(getpid()));
    RuntimeDir() {
        fs::remove_all(path);
        fs::create_directories(path);
        setenv("MESHFRAME_RUNTIME_DIR", path.c_str(), 1);
    }
    ~RuntimeDir() {
        unsetenv("MESHFRAME_RUNTIME_DIR");
        fs::remove_all(path);
    }
};

}  // namespace

TEST(Bridge, HeadlessProjectFile) {
    RuntimeDir runtime;  // --project looks for sessions with the file open
    fs::path dir = fixtures::dir() / "bridge";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string file = (dir / "demo.mfproj").string();

    CliResult r = cli({"--project", file, "clip.add", "solid", "V1", "0", "3", "bg"});
    ASSERT_EQ(r.status, 0) << r.out;
    EXPECT_NE(r.out.find("\"kind\": \"solid\""), std::string::npos) << r.out;
    ASSERT_TRUE(fs::exists(file)) << "a changing command saves the new file";

    r = cli({"--project", file, "prop.set", "bg", "color", "#ff0000"});
    EXPECT_EQ(r.status, 0) << r.out;
    r = cli({"--project", file, "prop.get", "bg", "color"});
    EXPECT_NE(r.out.find("#ff0000"), std::string::npos) << r.out;

    r = cli({"--project", file, "--no-save", "clip.remove", "bg"});
    EXPECT_EQ(r.status, 0) << r.out;
    r = cli({"--project", file, "status"});
    EXPECT_NE(r.out.find("\"clips\": 1"), std::string::npos) << "--no-save left the file unchanged: " << r.out;

    r = cli({"--project", file, "clip.add", "bogus"});
    EXPECT_EQ(r.status, 1);
    EXPECT_NE(r.out.find("error: "), std::string::npos) << r.out;
    EXPECT_EQ(cli({"--project", file}).status, 2) << "no command";
    EXPECT_EQ(cli({"--bogus", "status"}).status, 2);

    // Stdin: words and JSON lines, one reply per line, ids echoed, comments skipped.
    std::string input = writeFile(dir / "requests.txt",
                                  "# a comment\n"
                                  "seek 1.5\n"
                                  "{\"cmd\": \"prop.get\", \"args\": {\"target\": \"bg\", \"name\": \"color\"}, \"id\": 7}\n"
                                  "nope\n");
    r = cli({"--project", file, "-"}, input);
    EXPECT_EQ(r.status, 1) << "one request failed";
    std::istringstream lines(r.out);
    std::vector<json> replies;
    for (std::string line; std::getline(lines, line);) replies.push_back(json::parse(line));
    ASSERT_EQ(replies.size(), 3u) << r.out;
    EXPECT_TRUE(replies[0]["ok"].get<bool>());
    EXPECT_EQ(replies[1]["id"], 7);
    EXPECT_EQ(replies[1]["result"]["value"], "#ff0000");
    EXPECT_FALSE(replies[2]["ok"].get<bool>());
}

TEST(Bridge, SocketSessionDrivesTheGui) {
    RuntimeDir runtime;
    ShellHarness h;
    h.frame();
    CommandServer server(h.commands, nullptr);
    std::string err;
    ASSERT_TRUE(server.startDefault(&err)) << err;
    EXPECT_EQ(server.path(), (runtime.path / (std::to_string(getpid()) + ".sock")).string());
    auto pump = [&] {
        server.poll();
        h.frame();
    };

    CliResult r = cliWhile({"sessions"}, pump);
    ASSERT_EQ(r.status, 0) << r.out;
    json sessions = json::parse(r.out);
    ASSERT_EQ(sessions.size(), 1u) << r.out;
    EXPECT_EQ(sessions[0]["pid"], getpid());
    EXPECT_EQ(sessions[0]["socket"], server.path());

    // Without --session, the only running session is used.
    r = cliWhile({"clip.add", "text", "V2", "0", "2", "title"}, pump);
    ASSERT_EQ(r.status, 0) << r.out;
    ASSERT_EQ(h.session.project().clips.size(), 1u);
    EXPECT_EQ(h.session.project().clips[0].name, "title");

    r = cliWhile({"--session", std::to_string(getpid()), "ui.pane", "1", "graph", "space=3"}, pump);
    ASSERT_EQ(r.status, 0) << r.out;
    EXPECT_EQ(h.shell->workspace().space(2).panes[0].view, "graph");

    // A deferred reply: the screenshot is taken after the next frame.
    fs::path shot = fixtures::dir() / "bridge-shot.png";
    fs::remove(shot);
    r = cliWhile({"--json", "ui.screenshot", shot.string()}, pump);
    ASSERT_EQ(r.status, 0) << r.out;
    EXPECT_EQ(json::parse(r.out)["result"]["width"], h.w);
    EXPECT_TRUE(fs::exists(shot));

    // Several requests share one connection; bad JSON gets an error reply.
    std::string input = writeFile(fixtures::dir() / "bridge-requests.txt", "undo\n{\"cmd\": \"status\", \"id\": \"s\"}\n{oops\n");
    r = cliWhile({"-"}, pump, input);
    EXPECT_EQ(r.status, 1) << r.out;
    std::istringstream lines(r.out);
    std::vector<json> replies;
    for (std::string line; std::getline(lines, line);) replies.push_back(json::parse(line));
    ASSERT_EQ(replies.size(), 3u) << r.out;
    EXPECT_EQ(replies[0]["result"], true);
    EXPECT_EQ(replies[1]["id"], "s");
    EXPECT_EQ(replies[1]["result"]["clips"], 0);
    EXPECT_FALSE(replies[2]["ok"].get<bool>());

    r = cliWhile({"clip.get", "missing"}, pump);
    EXPECT_EQ(r.status, 1) << r.out;
    r = cliWhile({"--session", "999999", "status"}, pump);
    EXPECT_EQ(r.status, 2) << r.out;

    server.stop();
    EXPECT_FALSE(fs::exists(server.path()));
    EXPECT_TRUE(fs::is_empty(runtime.path)) << "stop removes the socket and info file";
    r = cli({"status"});
    EXPECT_EQ(r.status, 2);
    EXPECT_NE(r.out.find("no running meshframe session"), std::string::npos) << r.out;
}

TEST(Bridge, SessionsSkipsAndRemovesDeadProcesses) {
    RuntimeDir runtime;
    // A process id that is not running: a child that already exited.
    pid_t child = fork();
    if (child == 0) _exit(0);
    waitpid(child, nullptr, 0);
    std::string info = writeFile(runtime.path / (std::to_string(child) + ".json"),
                                 json{{"pid", child}, {"socket", (runtime.path / "gone.sock").string()}}.dump());
    EXPECT_TRUE(listSessions().empty());
    EXPECT_FALSE(fs::exists(info));
}

TEST(Bridge, ServeKeepsOneSessionAcrossCalls) {
    RuntimeDir runtime;
    fs::path dir = fixtures::dir() / "serve";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string file = (dir / "served.mfproj").string();

    CliResult r = cli({"--idle-timeout", "30", "serve", file});
    ASSERT_EQ(r.status, 0) << r.out;
    json info = json::parse(r.out);
    int pid = info["pid"];
    EXPECT_TRUE(fs::exists(file)) << "serve creates the file";
    EXPECT_TRUE(json::parse(cli({"serve", file}).out)["running"].get<bool>()) << "a second serve finds the first";
    json sessions = json::parse(cli({"sessions"}).out);
    ASSERT_EQ(sessions.size(), 1u);
    EXPECT_EQ(sessions[0]["kind"], "headless");
    EXPECT_EQ(sessions[0]["pid"], pid);

    // Separate calls share one history, and each change is saved.
    ASSERT_EQ(cli({"--project", file, "clip.add", "solid", "V1", "0", "3", "bg"}).status, 0);
    ASSERT_EQ(cli({"--project", file, "clip.add", "solid", "V2", "0", "3", "top"}).status, 0);
    ASSERT_EQ(cli({"--project", file, "undo"}).status, 0);
    json history = json::parse(cli({"--project", file, "history"}).out);
    EXPECT_EQ(history["undo"].size(), 1u);
    EXPECT_EQ(history["redo"].size(), 1u);
    std::ifstream in(file);
    EXPECT_EQ(json::parse(in)["clips"].size(), 1u);

    // quit saves and stops the session.
    EXPECT_EQ(cli({"--project", file, "quit"}).status, 0);
    for (int i = 0; i < 200 && kill(pid, 0) == 0; ++i) usleep(10000);
    EXPECT_NE(kill(pid, 0), 0) << "the session exited";
    EXPECT_NE(cli({"sessions"}).out.find("No running sessions"), std::string::npos);

    // An idle session stops by itself.
    r = cli({"--idle-timeout", "0.2", "serve", file});
    ASSERT_EQ(r.status, 0) << r.out;
    pid = json::parse(r.out)["pid"];
    for (int i = 0; i < 300 && kill(pid, 0) == 0; ++i) usleep(10000);
    EXPECT_NE(kill(pid, 0), 0) << "the idle session exited";

    EXPECT_EQ(cli({"serve", (dir / "missing" / "x.mfproj").string()}).status, 2);
}

namespace {

std::string fileBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

}  // namespace

// The kit reported a black or stale first `frame` after `script.set`. A frame
// must show the script that was set before it, in one-shot calls, in stdin
// batches, and in a long-lived session whose caches outlive the change.
TEST(Bridge, FrameAfterScriptSetShowsTheNewScript) {
    if (!fixtures::haveFfmpeg()) GTEST_SKIP() << "ffmpeg not installed";
    std::string video = fixtures::countingVideo();
    ASSERT_FALSE(video.empty());
    RuntimeDir runtime;
    fs::path dir = fixtures::dir() / "script-frame";
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto script = [](double in, const char* color) {
        return fmt::format(R"(mf.clip{{ track = "V1", kind = "solid", color = "{}", start = 0, duration = 3 }}
mf.clip{{ track = "V2", media = "counting.mp4", start = 0, duration = 1, ["in"] = {}, scale = 0.5,
  effects = {{ {{ type = "drop_shadow" }} }} }})", color, in);
    };
    std::string a = writeFile(dir / "a.lua", script(0, "#202020"));
    std::string b = writeFile(dir / "b.lua", script(1.5, "#d0c0a0"));
    auto init = [&](const std::string& file) {
        ASSERT_EQ(cli({"--project", file, "settings", "width=64", "height=48", "fps=10"}).status, 0);
        ASSERT_EQ(cli({"--project", file, "media.import", video}).status, 0);
    };

    // References: each script in its own project, rendered once.
    std::string refA = (dir / "refA.mfproj").string(), refB = (dir / "refB.mfproj").string();
    init(refA);
    init(refB);
    ASSERT_EQ(cli({"--project", refA, "script.set", "file=" + a}).status, 0);
    ASSERT_EQ(cli({"--project", refB, "script.set", "file=" + b}).status, 0);
    ASSERT_EQ(cli({"--project", refA, "frame", (dir / "refA.png").string(), "time=0.5"}).status, 0);
    ASSERT_EQ(cli({"--project", refB, "frame", (dir / "refB.png").string(), "time=0.5"}).status, 0);
    std::string wantA = fileBytes(dir / "refA.png"), wantB = fileBytes(dir / "refB.png");
    ASSERT_FALSE(wantA.empty());
    ASSERT_NE(wantA, wantB);

    // One-shot calls: render A, switch to B, render right away.
    std::string file = (dir / "p.mfproj").string();
    init(file);
    ASSERT_EQ(cli({"--project", file, "script.set", "file=" + a}).status, 0);
    ASSERT_EQ(cli({"--project", file, "frame", (dir / "1.png").string(), "time=0.5"}).status, 0);
    EXPECT_EQ(fileBytes(dir / "1.png"), wantA);
    ASSERT_EQ(cli({"--project", file, "script.set", "file=" + b}).status, 0);
    ASSERT_EQ(cli({"--project", file, "frame", (dir / "2.png").string(), "time=0.5"}).status, 0);
    EXPECT_EQ(fileBytes(dir / "2.png"), wantB) << "the frame after script.set shows the new script";

    // One stdin batch in one process.
    std::string input = writeFile(dir / "batch.txt", fmt::format("script.set file={}\nframe {} time=0.5\nscript.set file={}\nframe {} time=0.5\n",
                                                                 a, (dir / "3.png").string(), b, (dir / "4.png").string()));
    ASSERT_EQ(cli({"--project", file, "-"}, input).status, 0);
    EXPECT_EQ(fileBytes(dir / "3.png"), wantA);
    EXPECT_EQ(fileBytes(dir / "4.png"), wantB);

    // A served session keeps its media and layer caches across calls.
    CliResult r = cli({"--idle-timeout", "30", "serve", file});
    ASSERT_EQ(r.status, 0) << r.out;
    int pid = json::parse(r.out)["pid"];
    for (int round = 0; round < 2; ++round) {
        ASSERT_EQ(cli({"--project", file, "script.set", "file=" + a}).status, 0);
        ASSERT_EQ(cli({"--project", file, "frame", (dir / "5.png").string(), "time=0.5"}).status, 0);
        EXPECT_EQ(fileBytes(dir / "5.png"), wantA) << "round " << round;
        ASSERT_EQ(cli({"--project", file, "script.set", "file=" + b}).status, 0);
        ASSERT_EQ(cli({"--project", file, "frame", (dir / "6.png").string(), "time=0.5"}).status, 0);
        EXPECT_EQ(fileBytes(dir / "6.png"), wantB) << "round " << round;
    }
    EXPECT_EQ(cli({"--project", file, "quit"}).status, 0);
    for (int i = 0; i < 200 && kill(pid, 0) == 0; ++i) usleep(10000);
}

TEST(Bridge, HelpWorksWithoutASessionAsTextOrJson) {
    RuntimeDir runtime;  // no sessions
    fs::path dir = fixtures::dir() / "help-cwd";
    fs::remove_all(dir);
    fs::create_directories(dir);
    unsetenv("MESHFRAME_PROJECT");

    CliResult r = cli({"help"}, {}, dir.string());
    ASSERT_EQ(r.status, 0) << r.out;
    EXPECT_NE(r.out.find("usage: meshframe-cli"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("  clip.add <kind> <track> <start> <duration>"), std::string::npos) << r.out;

    r = cli({"help", "clip.add"}, {}, dir.string());
    ASSERT_EQ(r.status, 0) << r.out;
    EXPECT_NE(r.out.find("arguments:"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("track (id)"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("required; track id or name"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("A time is seconds"), std::string::npos) << r.out;

    r = cli({"--json", "help", "clip.add"}, {}, dir.string());
    ASSERT_EQ(r.status, 0) << r.out;
    json j = json::parse(r.out);
    EXPECT_EQ(j["result"]["name"], "clip.add");
    EXPECT_FALSE(j["result"]["args"].empty());

    r = cli({"schema", "audioEffects"}, {}, dir.string());
    ASSERT_EQ(r.status, 0) << r.out;
    EXPECT_NE(r.out.find("denoise"), std::string::npos);
    EXPECT_EQ(fs::directory_iterator(dir), fs::directory_iterator()) << "help writes no project file";
    EXPECT_EQ(cli({"status"}, {}, dir.string()).status, 2) << "other commands still need a session or a project";
}

TEST(Bridge, ProjectFromTheEnvironmentOrTheOnlyFileInTheFolder) {
    RuntimeDir runtime;
    fs::path dir = fixtures::dir() / "find-project";
    fs::remove_all(dir);
    fs::create_directories(dir / "other");
    unsetenv("MESHFRAME_PROJECT");
    std::string here = (dir / "film.mfproj").string(), other = (dir / "other" / "b.mfproj").string();
    ASSERT_EQ(cli({"--project", here, "clip.add", "solid", "V1", "0", "2", "here"}).status, 0);
    ASSERT_EQ(cli({"--project", other, "clip.add", "solid", "V1", "0", "2", "there"}).status, 0);

    // The only .mfproj in the working directory.
    CliResult r = cli({"clip.get", "here"}, {}, dir.string());
    EXPECT_EQ(r.status, 0) << r.out;
    ASSERT_EQ(cli({"clip.add", "solid", "V1", "2", "1", "more"}, {}, dir.string()).status, 0);
    EXPECT_EQ(cli({"--project", here, "clip.get", "more"}).status, 0) << "the change was saved to film.mfproj";

    // $MESHFRAME_PROJECT wins over the folder.
    setenv("MESHFRAME_PROJECT", other.c_str(), 1);
    r = cli({"clip.get", "there"}, {}, dir.string());
    EXPECT_EQ(r.status, 0) << r.out;
    unsetenv("MESHFRAME_PROJECT");

    // Two project files: no guess.
    ASSERT_EQ(cli({"--project", (dir / "second.mfproj").string(), "status"}).status, 0);
    std::ofstream(dir / "second.mfproj") << fileBytes(here);
    r = cli({"status"}, {}, dir.string());
    EXPECT_EQ(r.status, 2) << r.out;
    EXPECT_NE(r.out.find("MESHFRAME_PROJECT"), std::string::npos) << r.out;
}

TEST(Bridge, EveryCommandArgumentHasHelp) {
    ShellHarness h;  // registers the ui.* commands as well
    json list = h.run({"help"});
    ASSERT_TRUE(list["ok"].get<bool>());
    size_t args = 0;
    for (const auto& c : list["result"]) {
        json spec = h.run({"help", c["name"].get<std::string>()})["result"];
        EXPECT_FALSE(spec["summary"].get<std::string>().empty()) << c["name"];
        for (const auto& a : spec["args"]) {
            ++args;
            EXPECT_FALSE(a["help"].get<std::string>().empty()) << c["name"].get<std::string>() << " " << a["name"].get<std::string>();
        }
    }
    EXPECT_GT(args, 200u);
}
