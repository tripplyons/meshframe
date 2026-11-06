#include "ui/style.hpp"
#include "ui/views/common.hpp"
#include "ui/views/views.hpp"

#include <fmt/format.h>

namespace mf::ui::views {

namespace {

// The video or audio effect chain of the selected clip. The audio view can
// also show the master chain.
class EffectsView : public View {
public:
    explicit EffectsView(bool audio) : audio_(audio) {}

    void header(ViewEnv& env, const Rect& area) override {
        Context& ui = env.ui;
        Rect r = area;
        WidgetId menu = ui.id("##add-effect");
        Rect add = cutRight(r, std::min(r.w, ui.dp(60)));
        Target t = target(env);
        bool openAdd = button(ui, add, "Add", false, t.editable);
        if (t.editable) ui.tooltip("Add an effect to the end of the chain");
        else if (t.clip) ui.tooltip("Script clips are read-only. Edit them in the script view.");
        else {
            std::string why = t.message;
            std::replace(why.begin(), why.end(), '\n', ' ');
            ui.tooltip(why);
        }
        if (openAdd) ui.openPopup(menu, {add.x, add.b()});
        if (audio_) {
            static const std::vector<std::string> modes = {"Selected clip", "Master"};
            int m = master_ ? 1 : 0;
            bool changed = dropdown(ui, cutRight(r, std::min(r.w, ui.dp(120))), "##target", m, modes);
            ui.tooltip("Edit the effects of the selected clip, or of the master output");
            if (changed) master_ = m == 1;
        }
        if (beginMenu(ui, menu, ui.dp(200))) {
            const auto& specs = audio_ ? audioEffectSpecs() : videoEffectSpecs();
            for (const auto& spec : specs)
                if (menuItem(ui, spec.label)) {
                    std::string type = spec.type;
                    Id clip = t.clip;
                    env.shell.edit(fmt::format("Add {}", spec.label),
                                   [&](Project& p) { env.session.selection.effect = edit::addEffect(p, clip, audio_, type); });
                }
            endMenu(ui);
        }
    }

    void draw(ViewEnv& env, const Rect& body) override {
        env.ui.painter.fill(body, env.ui.col(Slot::Panel));  // Blender's properties region
        Context& ui = env.ui;
        Session& s = env.session;
        Target t = target(env);
        if (!t.message.empty()) {
            paragraph(ui, body.inset(ui.pad()), t.message, Slot::TextFaint);
            return;
        }
        Rect info = body;
        Rect title = cutTop(info, ui.rowHeight());
        ui.painter.textIn(title.inset(ui.dp(10), 0), t.title, ui.col(Slot::TextDim));
        if (t.chain.empty()) {
            paragraph(ui, info.inset(ui.dp(10), ui.dp(4)), t.editable ? "No effects. Use Add." : "No effects.", Slot::TextFaint);
            return;
        }

        float labelW = std::min(ui.dp(110), body.w * 0.4f);
        float rowH = ui.rowHeight();
        ListLayout list(ui, info, "##chain", contentH_);
        float top = list.next(0).y;
        for (size_t i = 0; i < t.chain.size(); ++i) {
            const Effect& e = t.chain[i];
            const EffectSpec* spec = audio_ ? findAudioEffect(e.type) : findVideoEffect(e.type);
            ui.pushId(e.id);
            // Each effect is a collapsible panel: its header holds the on
            // switch, the name, and the chain buttons.
            Rect head = list.next(ui.rowHeight() + ui.dp(2));
            Panel panel = beginPanel(ui, head, "##panel");
            bool selected = s.selection.effect == e.id;
            if (selected) ui.painter.roundOutline(panel.header, widgetRadius(ui), ui.col(Slot::Accent), std::max(1.0f, ui.dp(1)),
                                                  panel.open ? CornersTop : CornersAll);
            Rect r = panel.header;
            cutLeft(r, ui.dp(22));
            Id id = e.id;
            if (t.editable) {
                bool enabled = e.enabled;
                bool toggled = toggle(ui, cutLeft(r, ui.dp(24)), "##enabled", enabled);
                ui.tooltip(e.enabled ? "Turn this effect off" : "Turn this effect on");
                if (toggled)
                    env.shell.edit(enabled ? "Enable effect" : "Disable effect", [&](Project& p) { edit::setEffectEnabled(p, id, enabled); });
                float b = ui.dp(24);
                Rect btn = r.inset(0, ui.dp(1));
                bool remove = button(ui, cutRight(btn, b), "x##remove");
                ui.tooltip("Remove this effect");
                if (remove) {
                    env.shell.edit("Remove effect", [&](Project& p) { edit::removeEffect(p, id); });
                    s.pruneSelection();
                }
                cutRight(btn, ui.dp(4));
                bool last = i + 1 == t.chain.size();
                bool down = button(ui, cutRight(btn, b), "v##down", false, !last, CornersRight);
                ui.tooltip(last ? "Already last in the chain" : "Move later in the chain");
                if (down) env.shell.edit("Move effect", [&](Project& p) { edit::moveEffect(p, id, 1); });
                bool up = button(ui, cutRight(btn, b), "^##up", false, i > 0, CornersLeft);
                ui.tooltip(i == 0 ? "Already first in the chain" : "Move earlier in the chain");
                if (up) env.shell.edit("Move effect", [&](Project& p) { edit::moveEffect(p, id, -1); });
                r.w = btn.r() - r.x;
            }
            // The name selects the effect; the rest of the header folds the panel.
            Hit h = ui.interact(ui.id("head"), r, true);
            if (h.pressed) s.selection.effect = e.id;
            std::string label = spec ? spec->label : e.type;
            ui.painter.textIn(r.inset(ui.dp(6), 0), e.enabled ? label : label + " (off)", ui.col(e.enabled ? Slot::Text : Slot::TextDim));
            list.next(ui.dp(2));
            if (panel.open && spec) {
                for (const PropSpec& ps : spec->props) {
                    Rect row = list.next(rowH).inset(ui.dp(4), 0);
                    if (list.visible(row)) propertyRow(env, row, e.id, ps, labelW, !t.editable);
                }
                endPanel(ui, panel, list.next(0).y);
                list.next(ui.dp(4));
            }
            list.next(ui.dp(4));
            ui.popId();
        }
        contentH_ = list.next(0).y - top;
    }

private:
    struct Target {
        Id clip = 0;  // 0 = master
        bool editable = false;
        std::string title, message;
        std::vector<Effect> chain;  // a copy: edits replace the project
    };

    Target target(ViewEnv& env) const {
        Session& s = env.session;
        Target t;
        if (audio_ && master_) {
            t.editable = true;
            t.title = "Master audio";
            t.chain = s.project().masterAudio;
            return t;
        }
        const Project& p = s.evaluator().project();
        const Clip* c = p.findClip(s.selection.primaryClip());
        if (!c) {
            t.message = audio_ ? "Select a clip on an audio track,\nor choose Master above." : "Select a clip on a video track.";
            return t;
        }
        const Track* tr = p.findTrack(c->track);
        if (tr && (tr->kind == TrackKind::Audio) != audio_) {
            t.message = audio_ ? "The selected clip is on a video track.\nIts effects are in the video effects view."
                               : "The selected clip is on an audio track.\nIts effects are in the audio effects view.";
            return t;
        }
        t.clip = c->id;
        t.editable = !c->scriptOwned();
        t.title = c->scriptOwned() ? c->name + " (script, read-only)" : c->name;
        if (size_t n = s.selection.clips.size(); n > 1) t.title += fmt::format(", 1 of {} selected clips", n);
        t.chain = audio_ ? c->audioEffects : c->videoEffects;
        return t;
    }

    bool audio_;
    bool master_ = false;
    float contentH_ = 0;
};

}  // namespace

std::unique_ptr<View> videoEffects() { return std::make_unique<EffectsView>(false); }
std::unique_ptr<View> audioEffects() { return std::make_unique<EffectsView>(true); }

}  // namespace mf::ui::views
