//
//  scBoxSwap.h
//  ofxOceanodeSuperCollider
//
//  "Replace with" in a synth Box's right-click menu (node title): another
//  synth Box takes its place, as one undo step (ofxOceanodeContainer::
//  replaceNode). What moves is what the two nodes share by name: the audio
//  output cables (matched by port order, so "Output" and "Out" pair), the
//  audio input, Gate and Pitch (matched by their instrument role, so
//  SampleBox's "Trigger/Gate" pairs with a Gate), Voices, Channels, Master...
//  Their values, cables, timeline bindings (piano-roll lanes too), custom GUI
//  widgets and MIDI bindings follow. The sound starts from the new Box's
//  defaults: an engine's own controls, modulation routes and controls the old
//  Box published on demand have no counterpart and stay behind (the log lists
//  them; undo brings the old Box back with everything).
//
//  Header-only: included by scNode.cpp.
//

#pragma once

#include "../../../scNode.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeNodeRegistry.h"
#include "imgui.h"

#include <map>
#include <string>
#include <vector>

namespace scBoxSwap {

struct Entry { const char* type; const char* label; };

// nodeName() of each synth Box ("SC " + its scNode name), as registered.
// Instruments first, then kits; entries not registered in this app are not shown.
inline const std::vector<Entry>& instruments(){
    static const std::vector<Entry> list = {
        {"SC analogBox", "AnalogBox"},
        {"SC fmBox", "FMBox"},
        {"SC WavetableBox", "WavetableBox"},
        {"SC AdditiveBox", "AdditiveBox"},
        {"SC PulsarBox", "PulsarBox"},
        {"SC aliasingBox", "AliasingBox"},
        {"SC physicalBox", "PhysicalBox"},
        {"SC steampipeBox", "SteamPipeBox"},
        {"SC abyssBox", "AbyssBox"},
        {"SC polycombBox", "PolyComb"},
        {"SC polycombBetaBox", "PolycombBetaBox"},
        {"SC GrainBox", "GrainBox"},
        {"SC animaBox", "AnimaBox"},
        {"SC WaspBox*", "WaspBox"},
    };
    return list;
}
inline const std::vector<Entry>& kits(){
    static const std::vector<Entry> list = {
        {"SC SampleBox", "SampleBox"},
        {"SC DrumKitBox", "DrumKitBox"},
        {"SC synthPercBox", "SynthPercBox"},
        {"SC SlicerBox", "SlicerBox"},
    };
    return list;
}

inline bool isSwappable(const std::string& type){
    for(const auto* list : {&instruments(), &kits()})
        for(const auto& entry : *list) if(type == entry.type) return true;
    return false;
}

// Audio ports of a node in order: inputs (they connect from) and outputs.
inline void audioPorts(ofxOceanodeNodeModel& model, std::vector<std::string>& inputs, std::vector<std::string>& outputs){
    auto& group = model.getParameterGroup();
    for(int i = 0; i < (int)group.size(); i++){
        auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(i));
        if(parameter == nullptr || parameter->valueType() != typeid(nodePort).name()) continue;
        if(parameter->getFlags() & ofxOceanodeParameterFlags_DisableOutConnection) inputs.push_back(parameter->getName());
        else outputs.push_back(parameter->getName());
    }
}

// The pairs that differ by name between the two Boxes: ports by order, notes by role.
inline std::map<std::string, std::string> renames(ofxOceanodeNodeModel& from, ofxOceanodeNodeModel& to){
    std::map<std::string, std::string> names;
    std::vector<std::string> fromIn, fromOut, toIn, toOut;
    audioPorts(from, fromIn, fromOut);
    audioPorts(to, toIn, toOut);
    for(size_t i = 0; i < fromIn.size() && i < toIn.size(); i++) names[fromIn[i]] = toIn[i];
    for(size_t i = 0; i < fromOut.size() && i < toOut.size(); i++) names[fromOut[i]] = toOut[i];
    ofxOceanodeTimelineInstrument a, b;
    if(from.getTimelineInstrument(a) && to.getTimelineInstrument(b)){
        if(a.gate != nullptr && b.gate != nullptr) names[a.gate->getName()] = b.gate->getName();
        if(a.pitch != nullptr && b.pitch != nullptr) names[a.pitch->getName()] = b.pitch->getName();
    }
    return names;
}

// Draws "Replace with" for a synth Box. True when the node was replaced:
// `node` is gone then.
inline bool drawMenu(scNode& node){
#ifdef OFXOCEANODE_HAS_REPLACE_NODE
    const std::string own = node.nodeName();
    if(!isSwappable(own)) return false;
    auto* container = node.getHostContainer();
    if(container == nullptr || container->getRegistry() == nullptr) return false;
    const auto& registered = container->getRegistry()->getRegisteredModels();

    ImGui::Separator();
    if(!ImGui::BeginMenu("Replace with")) return false;
    ImGui::TextDisabled("Keeps cables, timeline, custom GUI and MIDI\non the controls both Boxes have.");
    ImGui::Separator();
    const char* chosen = nullptr;
    bool first = true;
    for(const auto* list : {&instruments(), &kits()}){
        bool any = false;
        for(const auto& entry : *list){
            if(entry.type == own || !registered.count(entry.type)) continue;
            if(!any && !first) ImGui::Separator();
            any = true;
            if(ImGui::MenuItem(entry.label)) chosen = entry.type;
        }
        if(any) first = false;
    }
    ImGui::EndMenu();
    if(chosen == nullptr) return false;

    ofxOceanodeNode* self = nullptr;
    auto& group = node.getParameterGroup();
    for(int i = 0; i < (int)group.size() && self == nullptr; i++)
        if(auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(i)))
            self = container->getNodeFromParameter(*parameter);
    if(self == nullptr) return false;

    const std::string from = group.getName();
    ofxOceanodeContainer::NodeReplacement report;
    auto* created = container->replaceNode(*self, chosen, renames, &report);
    if(created == nullptr){
        ofLogError("Replace with") << from << ": could not create " << chosen;
        return false;
    }
    // `node` is deleted: only locals from here
    std::string kept, dropped;
    for(const auto& name : report.kept) kept += (kept.empty() ? "" : ", ") + name;
    for(const auto& name : report.dropped) dropped += (dropped.empty() ? "" : "; ") + name;
    ofLogNotice("Replace with") << from << " -> " << created->getParameters().getName()
        << " | kept: " << (kept.empty() ? "-" : kept) << " | left behind: " << (dropped.empty() ? "-" : dropped);
    return true;
#else
    (void)node;
    return false;
#endif
}

} // namespace scBoxSwap
