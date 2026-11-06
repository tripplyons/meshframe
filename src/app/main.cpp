#include "audio/audio_sink.hpp"
#include "session/commands.hpp"
#include "session/server.hpp"
#include "ui/presenter.hpp"
#include "ui/shell.hpp"

#include <SDL3/SDL.h>
#include <fmt/format.h>

#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>

#include <spawn.h>
#include <sys/wait.h>

extern char** environ;

namespace {

using namespace mf;
using namespace mf::ui;

// Native dialogs may answer on another thread; results wait here for the main loop.
struct DialogRequest {
    int id = 0;
    std::vector<std::string> patterns;
    std::vector<SDL_DialogFileFilter> filters;
};

std::mutex g_dialogMu;
std::vector<std::pair<int, std::string>> g_dialogResults;
Uint32 g_wakeEvent = 0;

void wake() {
    SDL_Event e{};
    e.type = g_wakeEvent;
    SDL_PushEvent(&e);
}

void SDLCALL dialogDone(void* userdata, const char* const* files, int) {
    auto* req = static_cast<DialogRequest*>(userdata);
    {
        std::lock_guard lock(g_dialogMu);
        g_dialogResults.emplace_back(req->id, files && files[0] ? files[0] : "");
    }
    delete req;
    wake();
}

class App {
public:
    int run(int argc, char** argv);

private:
    void buildInput();
    void processEvent(const SDL_Event& e);
    void updateCursor(Cursor c);
    void updateRelativeMouse(bool on);
    void updateTitle();
    void takeDialogResults();

    SDL_Window* window_ = nullptr;
    std::unique_ptr<Presenter> presenter_;
    std::unique_ptr<Session> session_;
    std::unique_ptr<Commands> commands_;
    std::unique_ptr<CommandServer> server_;
    std::unique_ptr<Painter> painter_;
    std::unique_ptr<Shell> shell_;

    Input in_;
    std::deque<SDL_Event> pending_;
    bool dropText_ = false;
    float density_ = 1;
    std::map<Cursor, SDL_Cursor*> cursors_;
    Cursor cursor_ = Cursor::Arrow;
    std::string title_;
    int nextDialog_ = 1;
    std::map<int, std::function<void(std::string)>> dialogs_;
};

int App::run(int argc, char** argv) {
    std::string projectPath, socketPath, settingsPath = Settings::defaultPath();
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--settings" && i + 1 < argc) settingsPath = argv[++i];
        else if (a == "--socket" && i + 1 < argc) socketPath = argv[++i];
        else if (a == "--help" || a == "-h") {
            fmt::print("usage: meshframe [--settings FILE] [--socket PATH] [PROJECT.mfproj]\n\n"
                       "meshframe-cli controls the session through a Unix socket, by default\n"
                       "{}/<pid>.sock.\n",
                       runtimeDir());
            return 0;
        } else projectPath = a;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fmt::print(stderr, "meshframe: SDL_Init failed: {}\n", SDL_GetError());
        return 1;
    }
    g_wakeEvent = SDL_RegisterEvents(1);
    window_ = SDL_CreateWindow("meshframe", 1440, 900, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window_) {
        fmt::print(stderr, "meshframe: cannot create a window: {}\n", SDL_GetError());
        return 1;
    }
    // MESHFRAME_UI_RENDERER=cpu draws with the CPU raster even when a GPU is available.
    std::string gpuErr;
    const char* forced = SDL_getenv("MESHFRAME_UI_RENDERER");
    if (!forced || std::string_view(forced) != "cpu") presenter_ = createGpuPresenter(window_, &gpuErr);
    if (!presenter_) {
        std::string cpuErr;
        presenter_ = createCpuPresenter(window_, &cpuErr);
        if (!presenter_) {
            fmt::print(stderr, "meshframe: cannot draw to the window: {}\n", cpuErr);
            return 1;
        }
    }
    SDL_StartTextInput(window_);

    std::string err;
    auto sink = openSdlAudio(48000, &err);
    session_ = std::make_unique<Session>(std::move(sink));
    if (!err.empty()) session_->log(LogLine::Level::Warn, "No audio output: " + err);
    if (!gpuErr.empty()) session_->log(LogLine::Level::Warn, "Drawing the UI on the CPU: " + gpuErr);
    if (!projectPath.empty() && !session_->open(projectPath, &err)) session_->log(LogLine::Level::Error, err);

    std::string settingsErr;
    Settings settings = Settings::load(settingsPath, &settingsErr);
    if (!settingsErr.empty()) session_->log(LogLine::Level::Warn, settingsErr);
    painter_ = std::make_unique<Painter>();
    shell_ = std::make_unique<Shell>(*session_, *painter_, std::move(settings), settingsPath);
    commands_ = std::make_unique<Commands>(*session_);
    shell_->registerCommands(*commands_);
    server_ = std::make_unique<CommandServer>(*commands_, wake);
    if (!(socketPath.empty() ? server_->startDefault(&err) : server_->start(socketPath, true, &err)))
        session_->log(LogLine::Level::Error, "No CLI bridge: " + err);
    else session_->log(LogLine::Level::Info, "CLI bridge: " + server_->path());
    if (!settingsPath.empty())
        shell_->enableRecovery((std::filesystem::path(settingsPath).parent_path() / "recovery").string());
#ifdef __APPLE__
    shell_->hooks.revealLabel = "Reveal in Finder";
    shell_->hooks.reveal = [](const std::string& path) {
        const char* args[] = {"open", "-R", path.c_str(), nullptr};
        pid_t pid = 0;
        if (posix_spawnp(&pid, "open", nullptr, nullptr, const_cast<char* const*>(args), environ) == 0)
            std::thread([pid] { waitpid(pid, nullptr, 0); }).detach();  // reap it
    };
#else
    shell_->hooks.reveal = [](const std::string& path) {
        SDL_OpenURL(("file://" + std::filesystem::path(path).parent_path().string()).c_str());
    };
#endif
    shell_->hooks.fileDialog = [this](bool save, const std::string& title, const std::vector<std::string>& exts,
                                      std::function<void(std::string)> done) {
        auto* req = new DialogRequest{nextDialog_++, {}, {}};
        dialogs_[req->id] = std::move(done);
        if (!exts.empty()) {
            std::string pattern;
            for (const auto& e : exts) pattern += (pattern.empty() ? "" : ";") + e;
            req->patterns = {title, pattern};
            req->filters.push_back({req->patterns[0].c_str(), req->patterns[1].c_str()});
        }
        auto* filters = req->filters.empty() ? nullptr : req->filters.data();
        int count = int(req->filters.size());
        if (save) SDL_ShowSaveFileDialog(dialogDone, req, window_, filters, count, nullptr);
        else SDL_ShowOpenFileDialog(dialogDone, req, window_, filters, count, nullptr, false);
    };

    while (!shell_->quitRequested()) {
        if (pending_.empty()) {
            SDL_Event e;
            if (shell_->wantsFrame()) {
                while (SDL_PollEvent(&e)) pending_.push_back(e);
            } else if (SDL_WaitEventTimeout(&e, 250)) {
                pending_.push_back(e);
                while (SDL_PollEvent(&e)) pending_.push_back(e);
            }
        } else {
            SDL_Event e;
            while (SDL_PollEvent(&e)) pending_.push_back(e);
        }
        takeDialogResults();
        server_->poll();
        buildInput();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        density_ = SDL_GetWindowPixelDensity(window_);
        float scale = SDL_GetWindowDisplayScale(window_);
        shell_->frame(in_, {0, 0, float(w), float(h)}, scale > 0 ? scale : 1, double(SDL_GetTicksNS()) / 1e9);
        shell_->afterDraw();
        presenter_->present(painter_->drawList());
        updateRelativeMouse(shell_->ui().wantsRelativeMouse());
        updateCursor(shell_->ui().cursor());
        updateTitle();
    }

    server_.reset();
    shell_.reset();
    commands_.reset();
    painter_.reset();
    session_.reset();
    for (auto& [c, cur] : cursors_) SDL_DestroyCursor(cur);
    presenter_.reset();
    SDL_DestroyWindow(window_);
    SDL_Quit();
    return 0;
}

// Moves queued events into this frame's input. A button event waits for the
// next frame after a mouse move or another button event, so widgets see the
// hover before the press and the press before the release.
void App::buildInput() {
    for (int i = 0; i < 3; ++i) in_.pressed[i] = in_.released[i] = false;
    in_.keys.clear();
    in_.text.clear();
    in_.wheelX = in_.wheelY = 0;
    in_.motion = {};
    in_.clicks = 0;
    bool moved = false, button = false;
    while (!pending_.empty()) {
        const SDL_Event& e = pending_.front();
        bool isButton = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP;
        if (isButton && (moved || button)) break;
        if (e.type == SDL_EVENT_MOUSE_MOTION) moved = true;
        button |= isButton;
        processEvent(e);
        pending_.pop_front();
    }
    in_.mods = modsFromSdl(SDL_GetModState());
}

void App::processEvent(const SDL_Event& e) {
    auto buttonIndex = [](Uint8 b) { return b == SDL_BUTTON_LEFT ? 0 : b == SDL_BUTTON_RIGHT ? 1 : b == SDL_BUTTON_MIDDLE ? 2 : -1; };
    switch (e.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: shell_->requestQuit(); break;
    case SDL_EVENT_MOUSE_MOTION:
        // In relative mode the pointer stays where the drag began, and widgets
        // read the summed motion instead.
        if (in_.relative) in_.motion = {in_.motion.x + e.motion.xrel * density_, in_.motion.y + e.motion.yrel * density_};
        else in_.mouse = {e.motion.x * density_, e.motion.y * density_};
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        if (!in_.relative) in_.mouse = {e.button.x * density_, e.button.y * density_};
        int b = buttonIndex(e.button.button);
        if (b < 0) break;
        in_.down[b] = in_.pressed[b] = true;
        if (b == 0) in_.clicks = e.button.clicks;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (!in_.relative) in_.mouse = {e.button.x * density_, e.button.y * density_};
        int b = buttonIndex(e.button.button);
        if (b < 0) break;
        in_.down[b] = false;
        in_.released[b] = true;
        break;
    }
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        if (!in_.down[0] && !in_.down[1]) in_.mouse = {-1, -1};
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        // SDL already applies the system's natural-scrolling setting, and its
        // positive x scrolls right, which moves content left.
        in_.wheelX -= e.wheel.x;
        in_.wheelY += e.wheel.y;
        break;
    }
    case SDL_EVENT_KEY_DOWN: {
        dropText_ = false;
        if (isModifierKey(e.key.scancode)) break;
        KeyChord c{e.key.scancode, modsFromSdl(e.key.mod)};
        // Actions run before text input, so Cmd+1 switches spaces even in the
        // script editor, and an action bound to an Option key does not also
        // type the character that key makes.
        if (shell_->handleKey(c)) {
            dropText_ = (c.mods & (ModAlt | ModCtrl | ModGui)) != 0 || !shell_->ui().typing();
            break;
        }
        in_.keys.push_back(c);
        break;
    }
    case SDL_EVENT_TEXT_INPUT:
        if (dropText_) dropText_ = false;
        else in_.text += e.text.text;
        break;
    // Files dropped on the window and files macOS asks the app to open both
    // arrive here; projects open and anything else imports as media.
    case SDL_EVENT_DROP_FILE: {
        if (!e.drop.data) break;
        std::string err;
        if (std::filesystem::path(e.drop.data).extension() == ".mfproj") shell_->openProjectFile(e.drop.data);
        else if (!session_->importMedia(e.drop.data, &err)) shell_->notify(err, true);
        break;
    }
    default: break;
    }
}

// Hides the pointer and reports raw motion while a number field scrubs, so
// the drag never stops at a screen edge. The pointer returns to where the drag began.
void App::updateRelativeMouse(bool on) {
    if (on == in_.relative) return;
    if (!SDL_SetWindowRelativeMouseMode(window_, on)) return;
    in_.relative = on;
    in_.motion = {};
    if (!on && in_.mouse.x >= 0) SDL_WarpMouseInWindow(window_, in_.mouse.x / density_, in_.mouse.y / density_);
}

void App::updateCursor(Cursor c) {
    if (c == cursor_) return;
    cursor_ = c;
    SDL_SystemCursor sys = SDL_SYSTEM_CURSOR_DEFAULT;
    switch (c) {
    case Cursor::Arrow: sys = SDL_SYSTEM_CURSOR_DEFAULT; break;
    case Cursor::Text: sys = SDL_SYSTEM_CURSOR_TEXT; break;
    case Cursor::ResizeH: sys = SDL_SYSTEM_CURSOR_EW_RESIZE; break;
    case Cursor::ResizeV: sys = SDL_SYSTEM_CURSOR_NS_RESIZE; break;
    case Cursor::Hand: sys = SDL_SYSTEM_CURSOR_POINTER; break;
    case Cursor::Move: sys = SDL_SYSTEM_CURSOR_MOVE; break;
    }
    auto& cur = cursors_[c];
    if (!cur) cur = SDL_CreateSystemCursor(sys);
    SDL_SetCursor(cur);
}

void App::updateTitle() {
    const std::string& path = session_->path();
    std::string name = path.empty() ? session_->project().name : std::filesystem::path(path).filename().string();
    std::string title = fmt::format("{}{} - meshframe", name, session_->dirty() ? " (modified)" : "");
    if (title == title_) return;
    title_ = title;
    SDL_SetWindowTitle(window_, title.c_str());
}

void App::takeDialogResults() {
    std::vector<std::pair<int, std::string>> results;
    {
        std::lock_guard lock(g_dialogMu);
        results.swap(g_dialogResults);
    }
    for (auto& [id, path] : results) {
        auto it = dialogs_.find(id);
        if (it == dialogs_.end()) continue;
        auto done = std::move(it->second);
        dialogs_.erase(it);
        done(path);
    }
}

}  // namespace

int main(int argc, char** argv) { return App().run(argc, argv); }
