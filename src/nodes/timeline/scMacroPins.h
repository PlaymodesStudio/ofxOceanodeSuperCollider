//
//  scMacroPins.h
//  ofxOceanodeSuperCollider
//
//  Following a cable across a macro's edge. A macro's pin and the router
//  inside it are one endpoint on two canvases: a value set on the pin is the
//  router's Value, and the router's Value is the pin. Cables don't say so:
//  a cable into a pin ends at the macro node, a cable into a router ends at
//  the router. These helpers step across:
//
//    into    a macro pin   -> the router of the same name inside
//    out of  a router      -> the pin of the same name on its macro
//
//  so the timeline's channel tracks (a track's graph in a macro of its own,
//  scTimelineChannels.h) and the Timeline Piano Roll node (timestamped notes
//  to a synth inside that macro, scPianoRollNode.h) see through macros.
//  Header only, no SuperCollider types.
//

#ifndef scMacroPins_h
#define scMacroPins_h

#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeNodeMacro.h"
#include "ofxOceanodeShared.h"
#include "ofxOceanodeScheduling.h"
#include "ofxOceanodeConnection.h"
#include "router.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace scMacroPins {

// A router's Value ("Val" on a trigger router).
inline ofxOceanodeAbstractParameter* routerValue(ofxOceanodeNodeModel& model) {
    if(dynamic_cast<abstractRouter*>(&model) == nullptr) return nullptr;
    auto& group = model.getParameterGroup();
    for(const char* name : {"Value", "Val"})
        if(group.contains(name)) return dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(name));
    return nullptr;
}

// The router inside a macro whose pin `pin` is; nullptr when `pin` is not a
// macro's pin.
inline abstractRouter* routerBehindPin(ofxOceanodeAbstractParameter& pin) {
    auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(pin.getNodeModel());
    auto inside = macro == nullptr ? nullptr : macro->getContainer();
    if(inside == nullptr) return nullptr;
    for(auto* node : inside->getAllModules())
        if(auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel()))
            if(router->getNameParam().get() == pin.getName()) return router;
    return nullptr;
}
inline ofxOceanodeAbstractParameter* valueBehindPin(ofxOceanodeAbstractParameter& pin) {
    auto* router = routerBehindPin(pin);
    return router == nullptr ? nullptr : routerValue(*router);
}

// A macro's pin of that name (its parameter); nullptr when none.
inline ofxOceanodeAbstractParameter* pinNamed(ofxOceanodeNodeMacro& macro, const std::string& name) {
    for(auto& entry : macro.getParameterGroup())
        if(entry->getName() == name)
            if(auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get())) return parameter;
    return nullptr;
}

// The macro whose canvas is `canvas`, looked for from the root canvas down;
// nullptr for the root (or a canvas no macro holds). Remembered (the mixer
// strips' meters ask every frame): a macro holds its canvas until it goes,
// and a canvas gone has no owner left to answer for it.
inline ofxOceanodeNodeMacro* macroHolding(const ofxOceanodeContainer* canvas) {
    auto* root = ofxOceanodeShared::getRootContainer();
    if(canvas == nullptr || root == nullptr || canvas == root) return nullptr;
    struct Known { ofxOceanodeNodeMacro* macro; std::weak_ptr<ofxOceanodeContainer> inside; };
    static std::map<const ofxOceanodeContainer*, Known> known;
    if(const auto it = known.find(canvas); it != known.end()) {
        if(const auto inside = it->second.inside.lock(); inside != nullptr && inside.get() == canvas) return it->second.macro;
        known.erase(it);
    }
    if(known.size() > 256) known.clear();
    std::function<ofxOceanodeNodeMacro*(ofxOceanodeContainer&)> visit = [&](ofxOceanodeContainer& container) -> ofxOceanodeNodeMacro* {
        for(auto* node : container.getAllModules()) {
            auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&node->getNodeModel());
            auto inside = macro == nullptr ? nullptr : macro->getContainer();
            if(inside == nullptr) continue;
            if(inside.get() == canvas) { known[canvas] = {macro, inside}; return macro; }
            if(auto* found = visit(*inside)) return found;
        }
        return nullptr;
    };
    return visit(*root);
}

// The pin a router is, on the macro around it; nullptr when not a router or
// not inside a macro.
inline ofxOceanodeAbstractParameter* pinOfRouter(ofxOceanodeNodeModel& model) {
    auto* router = dynamic_cast<abstractRouter*>(&model);
    if(router == nullptr) return nullptr;
    auto* macro = macroHolding(model.getHostContainer());
    return macro == nullptr ? nullptr : pinNamed(*macro, router->getNameParam().get());
}

// Where the cables from `from` end, through any macro edges on the way:
// every parameter reached that is neither a macro's pin nor a router's Value.
inline std::vector<ofxOceanodeAbstractParameter*> sinksThrough(ofxOceanodeAbstractParameter& from) {
    std::vector<ofxOceanodeAbstractParameter*> sinks;
    std::set<ofxOceanodeAbstractParameter*> seen{&from};
    std::vector<ofxOceanodeAbstractParameter*> frontier{&from};
    while(!frontier.empty()) {
        auto* at = frontier.back();
        frontier.pop_back();
        for(auto* cable : at->getOutConnections()) {
            auto* sink = &cable->getSinkParameter();
            if(!seen.insert(sink).second) continue;
            auto* model = sink->getNodeModel();
            ofxOceanodeAbstractParameter* across = nullptr;
            if(dynamic_cast<ofxOceanodeNodeMacro*>(model) != nullptr) across = valueBehindPin(*sink);
            else if(model != nullptr && dynamic_cast<abstractRouter*>(model) != nullptr) across = pinOfRouter(*model);
            if(across == nullptr) sinks.push_back(sink);
            else if(seen.insert(across).second) frontier.push_back(across);
        }
    }
    return sinks;
}

} // namespace scMacroPins

#endif /* scMacroPins_h */
