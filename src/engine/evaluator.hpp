#pragma once

#include "core/reactive.hpp"
#include "model/project.hpp"
#include "model/schema.hpp"
#include "script/lua_runtime.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace mf {

struct NodeError {
    std::string key;
    std::string message;
    int line = 0;          // script line, when known: in `file` when that is set
    std::string file;      // script file, for scripts made of files
    int sourceLine = 0;    // line in the whole script text
};

// Evaluates a project's properties, signals, and transitions over time through
// a reactive graph. Holds the effective project: the user's project plus the
// clips the script declares.
class Evaluator : public LuaRuntime::Host {
public:
    Evaluator();

    // Copies the project, reruns the script if its text changed, and rebuilds the graph.
    void setProject(const Project& p);
    const Project& project() const { return effective_; }
    const ScriptOutput& script() const { return script_; }

    void setTime(double t);
    double time() const { return time_; }

    Value prop(const Clip& c, std::string_view name);
    double num(const Clip& c, std::string_view name, double fallback = 0);
    Color color(const Clip& c, std::string_view name, Color fallback = {});
    std::string str(const Clip& c, std::string_view name);
    Value effectProp(const Effect& e, std::string_view name);
    Value transitionProp(const Transition& tr, std::string_view name);
    // Parameter lookups that fall back to the spec default for unset names.
    ParamFn effectParams(const Effect& e, bool audio);
    ParamFn transitionParams(const Transition& tr);
    // Eased 0..1 mix of a transition at the current time.
    double transitionMix(const Transition& tr);
    Value signal(std::string_view name);

    // Runs a generator clip's script at the current time in project pixels.
    bool drawGenerator(const Clip& c, DrawList& out, std::string* err);
    // Runs a synth clip's script for `frames` stereo samples from timeline time t0.
    bool renderSynth(const Clip& c, double t0, int frames, float* stereo, std::string* err);

    // Time window of a transition: centered on clip B's start.
    static std::pair<double, double> window(const Project& p, const Transition& tr);
    // Whether a clip contributes at time t, including transition overhang.
    bool clipVisibleAt(const Clip& c, double t) const;
    struct ClipTransition {
        const Transition* transition;
        double start, end;
    };
    const std::vector<const Clip*>& trackClips(Id track) const;
    // The clip that a clip's `parent` prop names: a clip name or #id. Null when unset or invalid.
    const Clip* parentOf(const Clip& c) const;
    const std::vector<ClipTransition>& clipTransitions(Id clip) const;

    // Pulls output nodes so the graph shows current state.
    void refreshOutputs();

    Graph& graph() { return graph_; }
    const Graph& graph() const { return graph_; }
    LuaRuntime& lua() { return lua_; }
    Value eval(const std::string& code, std::string* err);

    std::vector<NodeError> errors() const;
    void reportRuntimeError(const std::string& key, std::string message);
    void clearRuntimeError(const std::string& key);

    std::function<void(std::string)> onLog;

    // LuaRuntime::Host
    double hostTime() override;
    double hostLocalTime() override;
    double hostProgress() override;
    Value hostSignal(std::string_view name) override;
    Value hostProp(std::string_view clip, std::string_view prop) override;
    void hostLog(std::string line) override;
    const MediaSource* hostMedia(std::string_view name) override;

private:
    struct Context {
        double start = 0;
        double duration = 1;
    };
    struct PropNode {
        std::string name;
        Graph::Index node;
    };

    void instantiateScriptClips();
    void resolveParents();
    void rebuildGraph();
    Graph::Index addPropertyNode(const std::string& key, uint64_t owner, const std::string& name, const std::string& label,
                                 const Property& prop,
                                 const PropSpec* spec, Context ctx, bool localCurveTime,
                                 Graph::Kind kind = Graph::Kind::Property);
    Value lookup(uint64_t owner, std::string_view name, const PropertyMap& props);

    std::unordered_map<Id, std::vector<const Clip*>> trackClips_;
    std::unordered_map<Id, std::vector<ClipTransition>> clipTransitions_;
    std::vector<Marker> lastMarkers_;
    Project effective_;
    ScriptOutput script_;
    std::vector<ScriptError> scriptClipErrors_;
    std::unordered_map<Id, const Clip*> parents_;
    std::vector<std::string> parentErrors_;
    std::string lastScript_;
    std::string lastMediaKey_;
    const Transcript* lastTranscript_ = nullptr;
    const std::vector<MediaSource>* scriptMedia_ = nullptr;  // what media() reads
    bool scriptRan_ = false;
    LuaRuntime lua_;
    Graph graph_;
    Graph::Index timeNode_ = Graph::kNone;
    Graph::Index outVideo_ = Graph::kNone, outAudio_ = Graph::kNone;
    std::unordered_map<uint64_t, std::vector<PropNode>> propNodes_;
    std::unordered_map<Id, Graph::Index> transitionNodes_;
    std::vector<Context> ctx_;
    std::unordered_map<std::string, std::string> runtimeErrors_;
    double time_ = 0;
};

}  // namespace mf
