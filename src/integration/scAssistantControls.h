//
//  scAssistantControls.h
//  ofxOceanodeSuperCollider
//
//  What a Box lets the timeline's composition assistant set (phase 3, build
//  sound): its window's controls by their saved key, the real parameters the
//  window's widgets edit, so a value set here is clamped, sent and saved as
//  one typed in the window is. A kit also gives its pads' controls and loads
//  a sample onto a pad; a synth with a modulation matrix sets a route.
//
//  A Box implements it beside scNode (a few lines in its header); the
//  provider (scTimelineAssistant.h) finds it with a dynamic_cast. Header only.
//

#pragma once

#include "ofParameter.h"
#include "ofJson.h"
#include <functional>
#include <string>
#include <vector>

class scAssistantControls {
public:
    virtual ~scAssistantControls() = default;
    // The control saved under `key` ("Env2_Decay"); pad 0: the node's own,
    // 1..: that pad's (its key without the pad's suffix: "Cutoff"). nullptr: none.
    virtual ofAbstractParameter* assistantControl(const std::string& key, int pad) = 0;
    // Every key, for a refusal to list what there is.
    virtual std::vector<std::string> assistantControlKeys(int pad) = 0;
    // A kit's pads (0: not a kit).
    virtual int assistantPads() { return 0; }
    // How many it can have: loading a sample onto a pad past the last adds the pads up to it.
    virtual int assistantPadLimit() { return assistantPads(); }
    // `path` onto pad (1..). `previous`: what it played, to put back. False with `error`.
    virtual bool assistantLoadSample(int /*pad*/, const std::string& /*path*/, std::string& /*previous*/, std::string& error) {
        error = "This node loads no samples.";
        return false;
    }
    // A modulation route by matrix indices; `previous` its amount before. False: no matrix.
    virtual bool assistantRoute(int /*source*/, int /*target*/, float /*amount*/, float& /*previous*/) { return false; }
    // The matrix's target names, in order (empty: no matrix).
    virtual std::vector<std::string> assistantRouteTargets() { return {}; }
};

// AnalogBox's modulation matrix targets, in the matrix's order: for the node
// (assistantRouteTargets) and for a saved AnalogBox described without one
// (scTimelineAssistant.h).
namespace scAssistantRouteTargets {
inline std::vector<std::string> analogBox() {
    return {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise", "Cutoff", "Reso", "Drive", "Filter Fb", "Amp", "Pan",
            "Cutoff 2", "Reso 2", "Cutoff 3", "Reso 3", "Cutoff 4", "Reso 4"};
}
}

// assistantControl and assistantControlKeys for a Box whose window controls
// are a list of { key, param } (scBoxControls' registry, or its own): pad 0
// only, by the saved key.
namespace scAssistantControlList {
template<class Controls>
ofAbstractParameter* find(Controls& controls, const std::string& key, int pad) {
    if(pad == 0) for(auto& c : controls) if(c.key == key) return c.param;
    return nullptr;
}
template<class Controls>
std::vector<std::string> keys(const Controls& controls) {
    std::vector<std::string> out;
    for(const auto& c : controls) out.push_back(c.key);
    return out;
}
}

// A node that says in words what the assistant's get_node should know of it
// beyond its parameters (a ChordBox: its progression as chord symbols).
class scAssistantDescribed {
public:
    virtual ~scAssistantDescribed() = default;
    virtual std::string assistantDescription() = 0;
};

// A Box that plays a pattern of its own (a step sequencer): the assistant
// sets it from a request of plain values (its set_step_pattern), and takes it
// back with `undo`. `result` says what is there now; false with `error`.
class scAssistantPattern {
public:
    virtual ~scAssistantPattern() = default;
    virtual bool assistantSetPattern(const ofJson& request, std::string& result, std::string& error, std::function<void()>& undo) = 0;
};
