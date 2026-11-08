#include <gtest/gtest.h>

#include "engine/evaluator.hpp"
#include "model/edit.hpp"
#include "render/font.hpp"
#include "render/raster.hpp"

#include <fmt/format.h>

#include <algorithm>

using namespace mf;

namespace {

Id addText(Project& p, const char* track, double start, double dur, const char* name = "") {
    Clip c;
    c.kind = ClipKind::Text;
    c.track = p.findTrackByName(track)->id;
    c.start = start;
    c.duration = dur;
    c.name = name;
    return edit::addClip(p, c);
}

}  // namespace

TEST(Script, ExpressionsReadTimeAndTrackDependencies) {
    Project p = Project::makeDefault();
    p.script = "";
    Id clip = addText(p, "V1", 1, 4);
    edit::setPropExpr(p, clip, "x", "t * 100");
    edit::setPropExpr(p, clip, "y", "lt * 10");
    Evaluator ev;
    ev.setProject(p);
    ev.setTime(2.0);
    const Clip& c = *ev.project().findClip(clip);
    EXPECT_DOUBLE_EQ(ev.num(c, "x"), 200.0);
    EXPECT_DOUBLE_EQ(ev.num(c, "y"), 10.0);
    auto node = ev.graph().find(fmt::format("prop:{}.x", clip));
    ASSERT_NE(node, Graph::kNone);
    ASSERT_EQ(ev.graph().node(node).deps.size(), 1u);
    EXPECT_EQ(ev.graph().node(ev.graph().node(node).deps[0]).key, "time");
}

TEST(Script, SignalsFromScriptAndProject) {
    Project p = Project::makeDefault();
    p.script = R"(
mf.signal("beat", function() return floor(t * 2) end)
mf.signal("base", 10)
function double(x) return x * 2 end
)";
    edit::setSignal(p, "boost", Property::expression("sig.beat + sig.base"));
    Id clip = addText(p, "V1", 0, 10);
    edit::setPropExpr(p, clip, "rotation", "double(sig.boost)");
    Evaluator ev;
    ev.setProject(p);
    ev.setTime(1.6);
    EXPECT_DOUBLE_EQ(asNumber(ev.signal("beat")), 3.0);
    EXPECT_DOUBLE_EQ(ev.num(*ev.project().findClip(clip), "rotation"), 26.0);
    // rotation depends on boost, which depends on beat and base.
    auto& g = ev.graph();
    auto boost = g.find("signal:boost");
    std::vector<std::string> deps;
    for (auto d : g.node(boost).deps) deps.push_back(g.node(d).key);
    std::sort(deps.begin(), deps.end());
    EXPECT_EQ(deps, (std::vector<std::string>{"signal:base", "signal:beat"}));
    EXPECT_TRUE(ev.errors().empty());
}

TEST(Script, CurvesUseClipLocalTime) {
    Project p = Project::makeDefault();
    Id clip = addText(p, "V1", 10, 4);
    edit::setKeyframe(p, clip, "opacity", 0, 0);
    edit::setKeyframe(p, clip, "opacity", 2, 1);
    Evaluator ev;
    ev.setProject(p);
    ev.setTime(11);
    EXPECT_DOUBLE_EQ(ev.num(*ev.project().findClip(clip), "opacity"), 0.5);
}

TEST(Script, ErrorsAreReportedNotThrown) {
    Project p = Project::makeDefault();
    p.script = "local x = 1\nerror('broken here')\n";
    Id clip = addText(p, "V1", 0, 4);
    edit::setPropExpr(p, clip, "x", "nil + 1");
    edit::setPropExpr(p, clip, "y", "sig.missing");
    Evaluator ev;
    ev.setProject(p);
    ev.setTime(1);
    const Clip& c = *ev.project().findClip(clip);
    EXPECT_DOUBLE_EQ(ev.num(c, "x"), 0.0);
    ev.num(c, "y");
    auto errs = ev.errors();
    ASSERT_GE(errs.size(), 3u);
    EXPECT_EQ(errs[0].key, "script");
    EXPECT_EQ(errs[0].line, 2);
    EXPECT_NE(errs[0].message.find("broken here"), std::string::npos);
}

TEST(Script, ScriptDeclaresClips) {
    Project p = Project::makeDefault();
    p.script = R"(
for i = 0, 2 do
  mf.clip{ track = "V2", text = "Item " .. i, start = i, duration = 1, x = function() return lt * 100 end }
end
mf.clip{ track = "V1", kind = "solid", color = "#202020", start = 0, duration = 3 }
mf.clip{ track = "V1", kind = "bogus" }
)";
    Evaluator ev;
    ev.setProject(p);
    // The bogus kind is a script error; nothing is declared after a failed run.
    EXPECT_FALSE(ev.errors().empty());
    p.script.erase(p.script.find("mf.clip{ track = \"V1\", kind = \"bogus\" }"));
    ev.setProject(p);
    EXPECT_TRUE(ev.errors().empty()) << ev.errors()[0].message;
    ASSERT_EQ(ev.project().clips.size(), 4u);
    const Clip& c = ev.project().clips[1];
    EXPECT_TRUE(c.scriptOwned());
    EXPECT_EQ(asString(c.props.at("text").constant), "Item 1");
    ev.setTime(1.5);
    EXPECT_DOUBLE_EQ(ev.num(c, "x"), 50.0);
    EXPECT_EQ(formatColor(ev.color(ev.project().clips[3], "color")), "#202020");
}

TEST(Script, GeneratorsAndSynths) {
    Project p = Project::makeDefault();
    p.script = R"(
mf.generator("bars", function(g)
  g:clear("#000000")
  for i = 0, 3 do g:rect(i * 10, 0, 5, g.h * g.progress, gray(i / 3)) end
end)
mf.synth("tone", function(time) return sin(time * 2 * pi * 100) * 0.5 end)
)";
    Evaluator ev;
    ev.setProject(p);
    DrawList dl;
    std::string err;
    ASSERT_TRUE(ev.lua().draw("bars", dl, 1, 1, 0.5, 100, 50, &err)) << err;
    ASSERT_EQ(dl.cmds.size(), 5u);
    EXPECT_FLOAT_EQ(dl.cmds[2].d, 25.0f);
    std::vector<float> buf(2 * 480);
    ASSERT_TRUE(ev.lua().synth("tone", 0, 48000, 480, buf.data(), &err)) << err;
    EXPECT_NEAR(buf[2 * 120], 0.5f, 1e-4);  // quarter period of 100 Hz at 48 kHz
}

TEST(Script, ConsoleEvalAndInfiniteLoopBudget) {
    Project p = Project::makeDefault();
    p.script = "answer = 42";
    Evaluator ev;
    ev.setProject(p);
    std::string err;
    EXPECT_DOUBLE_EQ(asNumber(ev.eval("answer + 1", &err)), 43.0);
    EXPECT_TRUE(err.empty());
    ev.eval("os.exit(1)", &err);
    EXPECT_FALSE(err.empty());
    err.clear();
    ev.eval("local n = 0; while true do n = n + 1; if n < 0 then break end end", &err);
    EXPECT_NE(err.find("time budget"), std::string::npos) << err;
}

TEST(Script, UnchangedSignalSkipsDependents) {
    Project p = Project::makeDefault();
    p.script = R"(mf.signal("step", function() return floor(t) end))";
    Id clip = addText(p, "V1", 0, 10);
    edit::setPropExpr(p, clip, "x", "sig.step * 10");
    Evaluator ev;
    ev.setProject(p);
    const Clip& c = *ev.project().findClip(clip);
    ev.setTime(0.1);
    ev.num(c, "x");
    auto node = ev.graph().find(fmt::format("prop:{}.x", clip));
    auto before = ev.graph().node(node).evalCount;
    ev.setTime(0.5);
    ev.num(c, "x");
    EXPECT_EQ(ev.graph().node(node).evalCount, before);
    ev.setTime(1.5);
    EXPECT_DOUBLE_EQ(ev.num(c, "x"), 10.0);
    EXPECT_EQ(ev.graph().node(node).evalCount, before + 1);
}

TEST(Script, SynthBlockErrorsAndTimeoutRemainRecoverable) {
    Project p = Project::makeDefault();
    p.script = "mf.synth('bad', function(t) error('sample failed') end)\n"
               "mf.synth('loop', function(t) while true do end end)\n"
               "mf.synth('good', function(t) return t, -t end)";
    Evaluator ev; ev.setProject(p);
    float samples[8] = {};
    std::string err;
    EXPECT_FALSE(ev.lua().synth("bad", 0, 48000, 4, samples, &err));
    EXPECT_NE(err.find("sample failed"), std::string::npos);
    err.clear();
    EXPECT_FALSE(ev.lua().synth("loop", 0, 48000, 4, samples, &err));
    EXPECT_NE(err.find("time budget exceeded"), std::string::npos);
    err.clear();
    ASSERT_TRUE(ev.lua().synth("good", .25, 48000, 4, samples, &err)) << err;
    EXPECT_FLOAT_EQ(samples[0], .25f);
    EXPECT_FLOAT_EQ(samples[1], -.25f);
}

TEST(Script, ScriptClipsHoldVideoAndAudioEffects) {
    Project p = Project::makeDefault();
    p.script = R"(
mf.synth("tone", function(time) return 0 end)
mf.clip{ track = "V1", kind = "solid", start = 0, duration = 2, effects = {
  { type = "drop_shadow", opacity = function() return t / 4 end, x = 12, color = "#ff0000" },
  { "blur", radius = 3, enabled = false },
} }
mf.clip{ track = "A1", synth = "tone", start = 0, duration = 2, effects = { { type = "gain", gain = -6 } } }
)";
    Evaluator ev;
    ev.setProject(p);
    ASSERT_TRUE(ev.errors().empty()) << ev.errors()[0].message;
    ASSERT_EQ(ev.project().clips.size(), 2u);
    const Clip& v = ev.project().clips[0];
    ASSERT_EQ(v.videoEffects.size(), 2u);
    const Effect& shadow = v.videoEffects[0];
    EXPECT_EQ(shadow.type, "drop_shadow");
    EXPECT_GE(shadow.id, kScriptIdBase);
    ev.setTime(1.0);
    auto params = ev.effectParams(shadow, false);
    EXPECT_DOUBLE_EQ(asNumber(params("opacity")), 0.25);
    EXPECT_DOUBLE_EQ(asNumber(params("x")), 12.0);
    EXPECT_DOUBLE_EQ(asNumber(params("blur")), 8.0);  // the spec default
    EXPECT_EQ(formatColor(asColor(params("color"))), "#ff0000");
    EXPECT_EQ(v.videoEffects[1].type, "blur");
    EXPECT_FALSE(v.videoEffects[1].enabled);
    const Clip& a = ev.project().clips[1];
    ASSERT_EQ(a.audioEffects.size(), 1u);
    EXPECT_DOUBLE_EQ(asNumber(ev.effectParams(a.audioEffects[0], true)("gain")), -6.0);
}

TEST(Script, ScriptClipEffectErrorsNameTheEffect) {
    Project p = Project::makeDefault();
    p.script = R"(
mf.clip{ track = "V1", kind = "solid", effects = { { type = "gain" } } }
mf.clip{ track = "V1", kind = "solid", effects = { { type = "blur", size = 3 } } }
)";
    Evaluator ev;
    ev.setProject(p);
    auto errs = ev.errors();
    ASSERT_EQ(errs.size(), 2u);
    EXPECT_NE(errs[0].message.find("unknown video effect 'gain'"), std::string::npos) << errs[0].message;
    EXPECT_NE(errs[1].message.find("blur has no parameter 'size'"), std::string::npos) << errs[1].message;
}

TEST(Script, MeasureMatchesTheTextMeasureCommandLayout) {
    Project p = Project::makeDefault();
    p.script = R"(
local m = measure("Hello world", 64)
W, H, N = m.width, m.height, #m.lines
local wrapped = measure("Hello world", { size = 64, wrap = 200, lineHeight = 1.5 })
WW, WN, LH = wrapped.width, #wrapped.lines, wrapped.lineHeight
mf.clip{ track = "V1", kind = "solid", start = 0, duration = 1, x = W }
)";
    Evaluator ev;
    ev.setProject(p);
    ASSERT_TRUE(ev.errors().empty()) << ev.errors()[0].message;
    auto font = Font::sans();
    ASSERT_TRUE(font);
    TextBlock one = layoutTextBlock(*font, "Hello world", TextLayout{64, 0, 1, 0});
    TextBlock two = layoutTextBlock(*font, "Hello world", TextLayout{64, 200, 1.5, 0});
    std::string err;
    EXPECT_DOUBLE_EQ(asNumber(ev.eval("W", &err)), one.w);
    EXPECT_DOUBLE_EQ(asNumber(ev.eval("H", &err)), one.h);
    EXPECT_DOUBLE_EQ(asNumber(ev.eval("N", &err)), 1);
    EXPECT_DOUBLE_EQ(asNumber(ev.eval("WW", &err)), two.w);
    EXPECT_DOUBLE_EQ(asNumber(ev.eval("WN", &err)), 2);
    EXPECT_FLOAT_EQ(float(asNumber(ev.eval("LH", &err))), two.lineHeight);
    EXPECT_GT(one.w, 64);
    ev.eval("measure('x', 12, '/no/such/font.ttf')", &err);
    EXPECT_NE(err.find("cannot load font"), std::string::npos) << err;
}

TEST(Script, MediaLookupReadsTheProjectMediaAndRerunsOnImport) {
    Project p = Project::makeDefault();
    p.script = R"(
local m = media("clip.mp4")
if m then
  mf.clip{ track = "V1", kind = "solid", start = 0, duration = m.duration, x = m.width, y = m.h, name = m.kind }
end
)";
    Evaluator ev;
    ev.setProject(p);
    ASSERT_TRUE(ev.errors().empty()) << ev.errors()[0].message;
    EXPECT_TRUE(ev.project().clips.empty());
    MediaSource m;
    m.id = p.newId();
    m.name = "clip.mp4";
    m.path = "/tmp/clip.mp4";
    m.kind = MediaKind::Video;
    m.duration = 2.5;
    m.width = 640;
    m.height = 360;
    m.hasVideo = true;
    p.media.push_back(m);
    ev.setProject(p);  // same script text, new media: the script reruns
    ASSERT_EQ(ev.project().clips.size(), 1u);
    const Clip& c = ev.project().clips[0];
    EXPECT_DOUBLE_EQ(c.duration, 2.5);
    EXPECT_EQ(c.name, "video");
    EXPECT_DOUBLE_EQ(asNumber(c.props.at("x").constant), 640);
    EXPECT_DOUBLE_EQ(asNumber(c.props.at("y").constant), 360);
    std::string err;
    EXPECT_TRUE(std::holds_alternative<std::monostate>(ev.eval("media('nope')", &err))) << err;
}
