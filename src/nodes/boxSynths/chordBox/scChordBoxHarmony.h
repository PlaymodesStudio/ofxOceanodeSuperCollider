//
//  scChordBoxHarmony.h
//  ofxOceanodeSuperCollider
//
//  A ChordBox progression as the timeline's Harmony track takes it: its
//  chords, each with its length, as its chord outputs play them (not the
//  Scale, Root, Key or Sum ones). Used by the node's "To Harmony track" and
//  by the Harmony track's Load menu, which reads ChordBox's saved snapshots,
//  banks and presets with no node in the patch.
//

#pragma once

#include "../../../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE
#include "scChordBoxEngine.h"
#include "ofxOceanodeHarmonyTheory.h"
#include "ofxOceanodeTimelineHarmony.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace chordbox {

// The chord a step's outputs play (only those whose source is the chord):
// its notes' pitch classes, its lowest note the bass. False: none plays one.
inline bool chordOfOutputs(const Engine& engine, const std::vector<std::vector<float>>& outs, harmonybox::Chord& chord) {
    std::vector<int> pcs;
    float lowest = 1e9f;
    for(size_t o = 0; o < outs.size(); o++) {
        if(o < engine.outputs.size() && engine.outputs[o].sourceMode != SOURCE_CHORD) continue;
        for(float n : outs[o]) { pcs.push_back(harmonybox::pc((int)std::lround(n))); lowest = std::min(lowest, n); }
    }
    if(pcs.empty()) return false;
    std::sort(pcs.begin(), pcs.end());
    pcs.erase(std::unique(pcs.begin(), pcs.end()), pcs.end());
    chord = harmonybox::fromPcs(pcs, harmonybox::pc((int)std::lround(lowest)));
    return true;
}

// Its key: the global key, its mode by the global scale's name ("dorian",
// "harmonic minor"...; another scale: major).
inline harmonybox::Key keyOf(const Engine& engine) {
    harmonybox::Key key;
    key.tonic = harmonybox::pc(engine.globalKey);
    std::string name = engine.globalScaleName;
    for(auto& ch : name) ch = (char)std::tolower((unsigned char)ch);
    auto has = [&](const char* word) { return name.find(word) != std::string::npos; };
    if(has("harmonic")) key.mode = harmonybox::MODE_HARMONIC;
    else if(has("melodic")) key.mode = harmonybox::MODE_MELODIC;
    else if(has("dorian")) key.mode = harmonybox::MODE_DORIAN;
    else if(has("phrygian")) key.mode = harmonybox::MODE_PHRYGIAN;
    else if(has("mixolydian")) key.mode = harmonybox::MODE_MIXOLYDIAN;
    else if(has("lydian")) key.mode = harmonybox::MODE_LYDIAN;
    else if(has("locrian")) key.mode = harmonybox::MODE_LOCRIAN;
    else if(has("minor") || has("aeolian")) key.mode = harmonybox::MODE_MINOR;
    return key;
}

// The progression from step 1: one lap (Ascending, Descending), else `span`
// beats of what it plays (Random, Markov: one take, by the engine's seed).
// The Index order has no lengths of its own: each step once, a bar each
// (beats 0). A step with no chord output: the chord before it holds.
inline std::vector<ofxOceanodeTimelineHarmonyTheory::ProgressionItem> harmonyItems(Engine& engine, double span) {
    std::vector<ofxOceanodeTimelineHarmonyTheory::ProgressionItem> items;
    if(engine.progressionOrder == ORDER_INDEX) {
        const auto rows = engine.indexTable();
        for(const auto& row : rows) {
            harmonybox::Chord chord;
            if(chordOfOutputs(engine, row, chord)) items.push_back({chord, 0.0});
        }
        return items;
    }
    const bool lap = engine.progressionOrder == ORDER_ASC || engine.progressionOrder == ORDER_DESC;
    if(lap) span = engine.lapBeats();
    double beat = engine.originBeat;
    while(beat < engine.originBeat + span - 1e-6 && items.size() < 128) {
        const auto ev = engine.eventAt(beat + 1e-9); // (a copy: the cache may grow)
        const double end = std::min(ev.start + ev.dur, engine.originBeat + span);
        const double length = std::max(1e-3, end - beat);
        harmonybox::Chord chord;
        if(chordOfOutputs(engine, ev.outs, chord)) items.push_back({chord, length});
        else if(!items.empty()) items.back().beats += length; // (a rest, or no chord output: the chord before holds)
        beat = std::max(end, beat + 1e-3);
    }
    return items;
}

} // namespace chordbox
#endif
