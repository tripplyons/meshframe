#include "shell_harness.hpp"
#include "ui/views/common.hpp"
#include "ui/views/views.hpp"

#include <fmt/format.h>
#include <gtest/gtest.h>

using namespace mf;
using namespace mf::ui;

namespace {

json ok(ShellHarness& h, std::vector<std::string> words) {
    json r = h.run(words);
    EXPECT_TRUE(r["ok"].get<bool>()) << r.dump();
    return r["result"];
}

// The body of the only pane in the "single" layout.
Rect singleBody(ShellHarness& h) { return h.shell->paneParts(h.shell->paneLayout().panes[0]).body; }

void key(ShellHarness& h, SDL_Scancode k) {
    h.in.keys.push_back({k, 0});
    h.frame();
}

// Moves the pointer down column x of area until the tooltip reads `tip`.
// Returns the y where it showed, or -1.
float findByTooltip(ShellHarness& h, float x, const Rect& area, std::string_view tip) {
    for (float y = area.y + 2; y < area.b(); y += 4) {
        h.in.mouse = {x, y};
        h.frame();
        h.now += 1;  // past the tooltip delay
        h.frame();
        if (h.shell->ui().shownTooltip() == tip) return y;
    }
    return -1;
}

}  // namespace

TEST(Views, PropertyLabelsAreReadable) {
    EXPECT_EQ(views::propertyLabel("motionProgress"), "Motion progress");
    EXPECT_EQ(views::propertyLabel("anchorX"), "Anchor X");
    EXPECT_EQ(views::propertyLabel("strokeMiterLimit"), "Miter limit");
    EXPECT_EQ(views::propertyLabel("x"), "X");
    EXPECT_EQ(views::propertyLabel("lineHeight"), "Line height");
    EXPECT_EQ(views::choiceLabel("evenodd"), "Even-odd");
    EXPECT_EQ(views::choiceLabel("center"), "Center");
}

TEST(Views, ParentChoicesNameOtherVideoClips) {
    ShellHarness h;
    Id a = ok(h, {"clip.add", "solid", "V1", "0", "4", "box"})["id"];
    Id b = ok(h, {"clip.add", "solid", "V2", "0", "4", "box"})["id"];
    Id c = ok(h, {"clip.add", "text", "V3", "0", "4", "title"})["id"];
    ok(h, {"clip.add", "synth", "A1", "0", "4", "tone"});
    views::ClipChoices ch = views::parentChoices(h.session.project(), c);
    // Repeated names are stored as #id; audio clips and the clip itself are left out.
    std::vector<std::string> values = {"", fmt::format("#{}", a), fmt::format("#{}", b)};
    std::vector<std::string> labels = {"None", fmt::format("box (#{})", a), fmt::format("box (#{})", b)};
    EXPECT_EQ(ch.values, values);
    EXPECT_EQ(ch.labels, labels);
    ch = views::parentChoices(h.session.project(), a);
    EXPECT_EQ(ch.values, (std::vector<std::string>{"", fmt::format("#{}", b), "title"}));
    // A stored #id finds its clip even when the list names it.
    EXPECT_EQ(ch.find(fmt::format("#{}", c)), 2);
    EXPECT_EQ(ch.find("title"), 2);
    EXPECT_EQ(ch.find(""), 0);
    EXPECT_EQ(ch.find("gone"), -1);
}

TEST(Views, InspectorChoiceSegmentsAndFlagsEditProperties) {
    ShellHarness h({}, {}, 900, 1100);
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "inspector"});
    ok(h, {"clip.add", "text", "V1", "0", "4", "title"});
    ok(h, {"select", "clips=title"});
    h.frame();
    Rect body = singleBody(h);

    // Align is a row of segments: Left, Center, Right. Click Right, the last one.
    float y = findByTooltip(h, body.x + 60, body, "align in scripts");
    ASSERT_GE(y, 0);
    size_t edits = h.session.history().undoLabels().size();
    h.click(body.r() - 50, y);
    EXPECT_EQ(ok(h, {"prop.get", "title", "align"})["value"], "right");
    EXPECT_EQ(h.session.history().undoLabels().size(), edits + 1);

    // motionRotate is a checkbox that stores 0 or 1.
    y = findByTooltip(h, body.x + 60, body, "motionRotate in scripts. Click to edit it in the curves view.");
    ASSERT_GE(y, 0);
    h.click(body.x + 4 + 110 + 26 + 10, y);
    EXPECT_EQ(ok(h, {"prop.get", "title", "motionRotate"})["value"], 1.0);
    h.click(body.x + 4 + 110 + 26 + 10, y);
    EXPECT_EQ(ok(h, {"prop.get", "title", "motionRotate"})["value"], 0.0);
}

TEST(Views, FrameRatePresetsSetNtscRates) {
    ShellHarness h({}, {}, 900, 800);
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "inspector"});
    ok(h, {"select"});
    h.frame();
    Rect body = singleBody(h);
    float x = body.r() - 20;
    float y = findByTooltip(h, x, body, "Common values");  // frame rate comes before sample rate
    ASSERT_GE(y, 0);
    h.click(x, y);
    // The menu filters as you type; Enter picks the match.
    h.in.text = "29.97";
    h.frame();
    key(h, SDL_SCANCODE_RETURN);
    EXPECT_DOUBLE_EQ(h.session.project().settings.fps, 30000.0 / 1001);
    ok(h, {"undo"});
    EXPECT_DOUBLE_EQ(h.session.project().settings.fps, 30);
}

TEST(Views, EveryViewDrawsAPopulatedProject) {
    ShellHarness h;
    ok(h, {"script.set", "source=mf.signal(\"beat\", function() return floor(t * 2) end)\n"
                         "mf.generator(\"bars\", function(g) g:clear(\"#000000\") end)\n"
                         "mf.clip{ track = \"V2\", text = \"Title\", start = 0, duration = 2 }"});
    Id bg = ok(h, {"clip.add", "solid", "V1", "0", "4", "bg"})["id"];
    ok(h, {"prop.key", "bg", "opacity", "0", "0"});
    ok(h, {"prop.key", "bg", "opacity", "2", "1", "ease-in"});
    ok(h, {"prop.expr", "bg", "scale", "1 + sig.beat"});
    ok(h, {"prop.expr", "bg", "x", "nil + 1"});
    json fx = ok(h, {"effect.add", "bg", "blur"});
    ok(h, {"effect.add", "master", "compressor"});
    json right = ok(h, {"clip.split", "bg", "3"});
    json tr = ok(h, {"transition.add", std::to_string(bg), right[0].dump(), "duration=0.5"});
    if (fixtures::haveFfmpeg()) {
        json m = ok(h, {"media.import", fixtures::videoWithAudio()});
        ok(h, {"clip.media", m["name"], "start=1"});
    }
    ok(h, {"ui.layout", "single"});

    // Each selection kind reaches the inspector, effects, and curves views.
    std::string bgId = std::to_string(bg);
    std::vector<std::vector<std::string>> selections = {
        {"select"},
        {"select", "clips=" + bgId, "prop=opacity"},
        {"select", "clips=" + bgId, "effect=" + fx["id"].dump()},
        {"select", "transition=" + tr["id"].dump()},
        {"select", "track=V1"},
    };
    Rect body = singleBody(h);
    for (const ViewType& type : viewTypes()) {
        SCOPED_TRACE(type.id);
        ok(h, {"ui.pane", "1", type.id});
        for (const auto& sel : selections) {
            ok(h, sel);
            h.in.mouse = {body.x + body.w / 2, body.y + body.h / 2};
            h.frame();
            h.in.wheelY = -1;
            h.frame();
            h.frame();
        }
        EXPECT_EQ(h.shell->workspace().active().panes[0].view, type.id);
    }
}

TEST(Views, HistoryClickUndoesOrRedoesToThatEntry) {
    ShellHarness h;
    for (const char* name : {"a", "b", "c"}) ok(h, {"clip.add", "solid", "V1", "0", "1", name});
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "history"});
    h.frame();
    Rect body = singleBody(h);
    float row = h.shell->ui().rowHeight();
    auto clickRow = [&](int i) { h.click(body.x + 40, body.y + row * (float(i) + 0.5f)); };

    clickRow(1);  // after the first edit
    EXPECT_EQ(h.session.history().undoLabels().size(), 1u);
    EXPECT_EQ(h.session.history().redoLabels().size(), 2u);
    EXPECT_EQ(h.session.project().clips.size(), 1u);
    clickRow(0);  // the initial state
    EXPECT_TRUE(h.session.project().clips.empty());
    clickRow(3);  // redo everything
    EXPECT_EQ(h.session.project().clips.size(), 3u);
    EXPECT_TRUE(h.session.history().redoLabels().empty());
}

TEST(Views, EffectsAddMenuAddsTheClickedEffect) {
    ShellHarness h;
    Id bg = ok(h, {"clip.add", "solid", "V1", "0", "4", "bg"})["id"];
    ok(h, {"select", "clips=" + std::to_string(bg)});
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "video-effects"});
    h.frame();
    Rect head = h.shell->paneParts(h.shell->paneLayout().panes[0]).headerRow;
    Context& ui = h.shell->ui();
    float row = ui.rowHeight();
    // The menu opens below the header's Add button and extends past the header.
    h.click(head.r() - ui.dp(30), head.y + row / 2);
    h.click(head.r() - ui.dp(100), head.b() + ui.dp(4) + row / 2);
    const Clip* c = h.session.project().findClip(bg);
    ASSERT_NE(c, nullptr);
    ASSERT_EQ(c->videoEffects.size(), 1u);
    EXPECT_EQ(c->videoEffects[0].type, videoEffectSpecs()[0].type);
}

TEST(Views, ConsoleEvaluatesLuaAndRunsCommands) {
    ShellHarness h;
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "console"});
    h.frame();
    Rect body = singleBody(h);
    float row = h.shell->ui().rowHeight();
    h.click(body.x + body.w / 2, body.b() - row / 2);

    h.in.text = "1 + 2";
    h.frame();
    key(h, SDL_SCANCODE_RETURN);
    ASSERT_FALSE(h.session.logLines().empty());
    EXPECT_EQ(h.session.logLines().back().text, "3");

    // The prompt keeps focus, so the next line needs no click.
    h.in.text = ":clip.add solid V1 0 2 \"my clip\"";
    h.frame();
    key(h, SDL_SCANCODE_RETURN);
    ASSERT_EQ(h.session.project().clips.size(), 1u);
    EXPECT_EQ(h.session.project().clips[0].name, "my clip");

    h.in.text = ":clip.add bogus";
    h.frame();
    key(h, SDL_SCANCODE_RETURN);
    EXPECT_EQ(h.session.logLines().back().level, LogLine::Level::Error);
}

namespace {

// Opens the settings view in a single pane and filters it by typing in the header.
void openSettings(ShellHarness& h, const std::string& filter) {
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "settings"});
    h.frame();
    float row = h.shell->ui().rowHeight();
    h.click(float(h.w) - 60, row / 2);
    h.in.text = filter;
    h.frame();
    key(h, SDL_SCANCODE_RETURN);
}

}  // namespace

TEST(Views, SettingsRebindsByCaptureAndPersists) {
    auto path = (fixtures::dir() / "ui" / "settings-view.json").string();
    std::filesystem::create_directories(fixtures::dir() / "ui");
    std::filesystem::remove(path);
    const KeyChord cmdK{SDL_SCANCODE_K, ModGui}, redo{SDL_SCANCODE_Z, ModGui | ModShift};
    {
        ShellHarness h({}, path);
        openSettings(h, "edit.undo");
        // Rows: two panels the filter empties, the key bindings panel header,
        // the hint, the group, then Undo. Panel rows are inset by 4 px.
        Rect body = singleBody(h);
        float row = h.shell->ui().rowHeight(), rowH = row;
        float head = row + 4, empty = head + 8;
        float y = body.y + 2 * empty + head + rowH + row + rowH / 2;
        float chordX = body.x + 4 + std::min(170.0f, body.w * 0.4f) + 6;
        h.click(chordX, y);
        ASSERT_TRUE(h.shell->capture());
        EXPECT_EQ(h.shell->capture()->action, "edit.undo");

        // Escape cancels; the binding stays.
        EXPECT_TRUE(h.shell->handleKey({SDL_SCANCODE_ESCAPE, 0}));
        EXPECT_FALSE(h.shell->capture());
        EXPECT_EQ(h.shell->actions().bindings("edit.undo")[0], (KeyChord{SDL_SCANCODE_Z, ModGui}));

        // A captured key replaces the chord and does not run an action.
        h.click(chordX, y);
        ASSERT_TRUE(h.shell->capture());
        EXPECT_TRUE(h.shell->handleKey(cmdK));
        EXPECT_EQ(h.shell->actions().bindings("edit.undo"), std::vector<KeyChord>{cmdK});
        h.frame();

        // Binding a chord that another action uses moves it.
        h.click(chordX, y);
        EXPECT_TRUE(h.shell->handleKey(redo));
        EXPECT_EQ(h.shell->actions().bindings("edit.undo"), std::vector<KeyChord>{redo});
        EXPECT_TRUE(h.shell->actions().bindings("edit.redo").empty());

        // A mouse press elsewhere cancels a capture.
        h.click(chordX, y);
        ASSERT_TRUE(h.shell->capture());
        h.click(body.x + body.w - 10, body.b() - 10);
        EXPECT_FALSE(h.shell->capture());
    }  // saved on destruction
    ShellHarness h(Settings::load(path), path);
    EXPECT_EQ(h.shell->actions().bindings("edit.undo"), std::vector<KeyChord>{redo});
    EXPECT_TRUE(h.shell->actions().bindings("edit.redo").empty());
}

TEST(Views, SettingsColorEditsApplyLiveAndPersist) {
    auto path = (fixtures::dir() / "ui" / "settings-colors.json").string();
    std::filesystem::create_directories(fixtures::dir() / "ui");
    std::filesystem::remove(path);
    {
        ShellHarness h({}, path);
        openSettings(h, "panel");
        Rect body = singleBody(h);
        float row = h.shell->ui().rowHeight(), rowH = row;
        // The panel color row follows the emptied Interface panel and the Colors panel header.
        float head = row + 4, empty = head + 8;
        float y = body.y + empty + head + rowH / 2;
        float hexX = body.x + 4 + std::min(170.0f, body.w * 0.4f) + rowH * 1.6f + 20;
        h.click(hexX, y);
        h.in.keys.push_back({SDL_SCANCODE_A, ModGui});
        h.frame();
        h.in.text = "#204060";
        h.frame();
        key(h, SDL_SCANCODE_RETURN);
        Color want = *parseColor("#204060");
        EXPECT_EQ(h.shell->settings().theme[Slot::Panel], want);
        // The pane header uses the panel color on the next frame.
        h.frame();
        SDL_Color px = h.pixel(int(body.x) + 200, int(row / 2));
        EXPECT_EQ(px.r, 0x20);
        EXPECT_EQ(px.g, 0x40);
        EXPECT_EQ(px.b, 0x60);
    }
    Settings loaded = Settings::load(path);
    EXPECT_EQ(loaded.theme[Slot::Panel], *parseColor("#204060"));
}

TEST(Views, MarkerKeysAddAndJump) {
    ShellHarness h;
    ok(h, {"ui.layout", "single"});
    ok(h, {"ui.pane", "1", "timeline"});
    ok(h, {"clip.add", "solid", "V1", "0", "10"});
    ok(h, {"seek", "2"});
    EXPECT_TRUE(h.shell->handleKey({SDL_SCANCODE_M, 0}));
    ok(h, {"seek", "5"});
    EXPECT_TRUE(h.shell->handleKey({SDL_SCANCODE_M, 0}));
    json markers = ok(h, {"show", "markers"});
    ASSERT_EQ(markers.size(), 2u);
    EXPECT_EQ(markers[0]["name"], "M1");
    EXPECT_EQ(markers[1]["time"], 5.0);

    EXPECT_TRUE(h.shell->handleKey({SDL_SCANCODE_LEFT, ModAlt}));
    EXPECT_DOUBLE_EQ(h.session.time(), 2.0);
    EXPECT_TRUE(h.shell->handleKey({SDL_SCANCODE_RIGHT, ModAlt}));
    EXPECT_DOUBLE_EQ(h.session.time(), 5.0);
    EXPECT_TRUE(h.shell->handleKey({SDL_SCANCODE_RIGHT, ModAlt}));
    EXPECT_DOUBLE_EQ(h.session.time(), 5.0);
    EXPECT_EQ(ok(h, {"ui.state"})["notice"]["text"], "No later marker");
    h.frame();  // draws the markers
}

TEST(Views, QuitCommandAsksAboutUnsavedChanges) {
    ShellHarness h;
    ok(h, {"clip.add", "solid", "V1", "0", "1"});
    json state = ok(h, {"quit"});
    EXPECT_FALSE(h.shell->quitRequested());
    EXPECT_TRUE(state["dialog"]["choices"].dump().find("discard") != std::string::npos) << state.dump();
    ok(h, {"ui.dialog", "discard"});
    EXPECT_TRUE(h.shell->quitRequested());
}
