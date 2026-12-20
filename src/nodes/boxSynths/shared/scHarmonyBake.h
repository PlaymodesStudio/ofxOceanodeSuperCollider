//
//  scHarmonyBake.h
//  ofxOceanodeSuperCollider
//
//  HarmonyBox / ChordBox -> the Harmony track: writes a box's chords into
//  the Harmony track of the first timeline of the box's canvas, from the bar
//  the playhead is in. One undo step in that timeline, with the re-voicing
//  of its Follow lanes (as the harmony row's own edits).
//

#pragma once

#include "../../../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE
#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeTimeline.h"
#include "ofxOceanodeTimelineHarmony.h"
#include <cmath>
#include <string>
#include <vector>

namespace harmonybake {

struct Item {
    harmonybox::Chord chord;
    double beats = 0.0; // its length; 0: one bar
};

// The written chords' count, 0 when there is no timeline in the canvas
// (`message` then says so). `key` goes in at the start bar when it is not
// already the key there; with `forceKey` false, only when the track has none.
inline int write(ofxOceanodeNodeModel& node, const std::vector<Item>& items, const harmonybox::Key& key, std::string& message,
                 bool forceKey = true) {
    message.clear();
    auto* host = node.getHostContainer();
    if(host == nullptr || items.empty()) return 0;
    auto& manager = host->getTimelineManager();
    const std::string id = host->getCanvasID();
    const std::string canvas = id.empty() || id == "Canvas" || id == "0" ? std::string() : id;
    const auto refs = manager.timelinesOfCanvas(canvas);
    auto* sequence = refs.empty() ? nullptr : manager.timelineFor(refs.front());
    if(sequence == nullptr) { message = "No timeline in this canvas"; return 0; }

    namespace theory = ofxOceanodeTimelineHarmonyTheory;
    const double bar = std::max(1e-6, manager.beatsPerBarOf(*sequence));
    double beat = 0.0;
    if(!manager.timelinePlayheadBeat(refs.front(), beat)) beat = 0.0;
    const double start = std::floor(std::max(0.0, beat) / bar + 1e-9) * bar;

    manager.beginTimelineEdit(*sequence); // (closed and recorded by the editor, with the click)
    auto& h = sequence->harmony;
    h.shown = true;
    double end = start;
    for(const auto& item : items) end += item.beats > 1e-6 ? item.beats : bar;
    const auto there = theory::keyAt(h, start);
    const auto afterwards = theory::keyAt(h, end);   // the key after the baked bars, as it was
    const bool hadKeys = !h.keys.empty();
    if(!hadKeys || (forceKey && (there.tonic != harmonybox::pc(key.tonic) || there.mode != key.mode))) {
        theory::putKey(h, hadKeys ? start : 0.0, key.tonic, key.mode);
        // Only for the baked bars: the song's key comes back after them.
        const auto now = theory::keyAt(h, end);
        if(hadKeys && (now.tonic != afterwards.tonic || now.mode != afterwards.mode)) theory::putKey(h, end, afterwards.tonic, afterwards.mode);
    }
    double at = start;
    for(const auto& item : items) {
        const double length = item.beats > 1e-6 ? item.beats : bar;
        theory::putChord(h, theory::fromChord(item.chord, at, length));
        at += length;
    }
    manager.reharmonize(*sequence);        // Follow lanes re-voice in the same undo step,
    manager.refreshPianoTools(*sequence);  // and an arp from the harmony
    message = std::to_string(items.size()) + " chords at bar " + std::to_string(static_cast<int>(std::llround(start / bar)) + 1) +
              " of " + manager.timelineName(refs.front());
    return static_cast<int>(items.size());
}

} // namespace harmonybake
#endif
