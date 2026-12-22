//
//  scMetroBoxJson.h
//  ofxOceanodeSuperCollider
//
//  A MetroBox lane (metrobox::Layer) to and from JSON, as the node saves it
//  ("MetroBoxLayers") and as the timeline Drum Grid's MetroBox generator
//  keeps it (ui/scDrumGridMetro.h): one reading and one writing for both.
//  Pure (the engine and JSON). Header only.
//

#pragma once

#include "scMetroBoxEngine.h"
#include "ofJson.h"
#include <algorithm>
#include <type_traits>

namespace metrobox {

inline ofJson opsToJson(const std::vector<Op>& ops) {
    ofJson arr = ofJson::array();
    for(const auto& op : ops) arr.push_back({op.type, op.seed});
    return arr;
}

inline std::vector<Op> opsFromJson(const ofJson& arr) {
    std::vector<Op> ops;
    if(!arr.is_array()) return ops;
    for(const auto& j : arr) {
        if(!j.is_array() || j.size() < 2) continue;
        Op op;
        try {
            op.type = std::clamp(j[0].get<int>(), 0, (int)OP_COUNT - 1);
            op.seed = j[1].get<uint32_t>();
        } catch(...) { continue; }
        ops.push_back(op);
    }
    return ops;
}

// withState: with what belongs to one lane in one patch (mute, id, seed, genome, kept phrase), not to a role
inline ofJson layerToJson(const Layer& L, bool withState = true) {
    ofJson j = {
        {"name", L.name},
        {"division", L.division}, {"shift", L.shift}, {"density", L.density}, {"durTicks", L.durTicks},
        {"accent", L.accent}, {"change", L.change}, {"smart", L.smart},
        {"pattern", L.pattern}, {"cycleBeats", L.cycleBeats},
        {"eucSteps", L.eucSteps}, {"eucHits", L.eucHits}, {"eucRotation", L.eucRotation},
        {"complexity", L.complexity}, {"triplets", L.triplets}, {"grouping", L.grouping},
        {"swing", L.swing}, {"swingUnit", L.swingUnit}, {"humanize", L.humanize},
        {"push", L.push}, {"drag", L.drag},
        {"ghost", L.ghost}, {"flam", L.flam}, {"ratchet", L.ratchet}, {"ratchetUnit", L.ratchetUnit},
        {"longOnStrong", L.longOnStrong}, {"accentSource", L.accentSource}, {"accentHits", L.accentHits},
        {"ampMin", L.ampMin}, {"level", L.level},
        {"phraseLen", L.phraseLen}, {"fill", L.fill}, {"buildUp", L.buildUp},
        {"relMode", L.relMode}, {"relLane", L.relLane}, {"relAmount", L.relAmount}, {"respDelay", L.respDelay},
        {"chokeLane", L.chokeLane}, {"dynMode", L.dynMode}, {"dynLane", L.dynLane}, {"dynAmount", L.dynAmount},
    };
    if(withState) {
        j["mute"] = L.mute;
        j["id"] = L.id;
        j["advanced"] = L.advanced;
        j["seed"] = L.seed;
        j["ops"] = opsToJson(L.ops);
        j["keepPhrase"] = L.keepPhrase;
    }
    return j;
}

// Settings missing from the JSON take the defaults
inline Layer layerFromJson(const ofJson& j) {
    Layer L;
    auto get = [&](const char* key, auto& field) {
        try { if(j.contains(key)) field = j[key].get<std::decay_t<decltype(field)>>(); } catch(...) {}
    };
    get("name", L.name); get("id", L.id); get("mute", L.mute); get("advanced", L.advanced);
    get("division", L.division); get("shift", L.shift); get("density", L.density); get("durTicks", L.durTicks);
    get("accent", L.accent); get("change", L.change); get("smart", L.smart);
    get("pattern", L.pattern); get("cycleBeats", L.cycleBeats); get("seed", L.seed);
    get("eucSteps", L.eucSteps); get("eucHits", L.eucHits); get("eucRotation", L.eucRotation);
    get("complexity", L.complexity); get("triplets", L.triplets); get("grouping", L.grouping);
    get("swing", L.swing); get("swingUnit", L.swingUnit); get("humanize", L.humanize);
    get("push", L.push); get("drag", L.drag);
    get("ghost", L.ghost); get("flam", L.flam); get("ratchet", L.ratchet); get("ratchetUnit", L.ratchetUnit);
    get("longOnStrong", L.longOnStrong); get("accentSource", L.accentSource); get("accentHits", L.accentHits);
    get("ampMin", L.ampMin); get("level", L.level);
    get("phraseLen", L.phraseLen); get("fill", L.fill); get("buildUp", L.buildUp);
    get("relMode", L.relMode); get("relLane", L.relLane); get("relAmount", L.relAmount); get("respDelay", L.respDelay);
    get("chokeLane", L.chokeLane); get("dynMode", L.dynMode); get("dynLane", L.dynLane); get("dynAmount", L.dynAmount);
    get("keepPhrase", L.keepPhrase);
    if(j.contains("ops")) L.ops = opsFromJson(j["ops"]);

    // Ranges
    L.pattern      = std::clamp(L.pattern, 0, (int)PAT_FREE);
    L.cycleBeats   = std::clamp(L.cycleBeats, 1, MAX_CYCLE_BEATS);
    L.division     = std::max(1, L.division);
    L.shift        = std::clamp(L.shift, 0, L.cycleTicks() - 1);
    L.durTicks     = std::max(1, L.durTicks);
    L.eucSteps     = std::clamp(L.eucSteps, 1, 64);
    L.eucHits      = std::clamp(L.eucHits, 0, L.eucSteps);
    L.swingUnit    = std::clamp(L.swingUnit, 0, 1);
    L.ratchetUnit  = std::max(1, L.ratchetUnit);
    L.accentSource = std::clamp(L.accentSource, 0, (int)ACC_RANDOM);
    L.accentHits   = std::clamp(L.accentHits, 1, 16);
    L.phraseLen    = std::clamp(L.phraseLen, 1, 16);
    L.relMode      = std::clamp(L.relMode, 0, (int)REL_ANSWER);
    L.relLane      = std::clamp(L.relLane, 0, MAX_LAYERS);
    L.respDelay    = std::max(1, L.respDelay);
    L.chokeLane    = std::clamp(L.chokeLane, 0, MAX_LAYERS);
    L.dynMode      = std::clamp(L.dynMode, 0, (int)DYN_BOOST);
    L.dynLane      = std::clamp(L.dynLane, 0, MAX_LAYERS);
    return L;
}

}  // namespace metrobox
