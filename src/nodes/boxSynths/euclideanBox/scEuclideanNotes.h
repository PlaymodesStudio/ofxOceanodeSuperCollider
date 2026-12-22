//
//  scEuclideanNotes.h
//  ofxOceanodeSuperCollider
//
//  A euclidean track as a list of notes over a stretch of beats, for the
//  timeline piano roll's Euclid tab (ui/scPianoRollEuclidean.h): the
//  EuclideanBox engine (scEuclideanEngine.h) read from beat 0 of a clip
//  instead of the transport's start.
//
//  - Seed above 0: every draw (the period's random values, Chance) comes
//    from the seed, as in a Box whose node Seed is it: each repeat of the
//    clip and each render play the same.
//  - Seed 0: draws come from a `take` (the notes as written) or from a
//    repeat's own salt, and Chance is not applied here: each note carries it
//    as its own chance, for the timeline to roll in every repeat.
//
//  Pure (no timeline, no GUI): the tab turns these into the lane's notes.
//  Header only.
//

#pragma once

#include "scEuclideanEngine.h"

namespace eucroll {

enum ScaleMode : int { SCALE_HARMONY = 0, SCALE_CHORD_TONES, SCALE_NAMED };

struct Roll {
    eucbox::Settings track;
    int scaleMode = SCALE_HARMONY;       // the Harmony track's scale or chord tones under each note, or a named scale from Root
    std::string scaleName = "major";
    int seed = 1;
    // (The draws a repeat can make again: those that keep the number of notes.)
    bool rollsPerRepeat() const {
        return seed == 0 && !track.rndHits && !track.rndSteps &&
               (track.rndRotate || track.rndAccents || track.rndAccRotate || track.rndLong || track.rndLongRotate);
    }
};

struct Note {
    double startBeat, durationBeats;
    float velocity, chance;
    float pitch;        // on `scale` from Root (as the Box plays it)
    int64_t degree;     // the walk's degree: for a scale read elsewhere (the Harmony track)
};

// `scale`: semitones from Root (empty: semitones). salt: seed 0 only, the
// take or the repeat the draws belong to.
inline std::vector<Note> notes(const Roll& roll, double contentBeats, const std::vector<float>& scale, uint64_t salt) {
    eucbox::Settings values = roll.track;
    if(roll.seed == 0) values.chance = 1.0f;
    const int seed = roll.seed;
    const eucbox::Track track{values, 4.0, 1, &scale, [seed, salt](int64_t period) {
        return seed != 0 ? metrobox::hashOf((uint64_t)(uint32_t)seed, 1u, 0xEB0Bu) : metrobox::hashOf(salt, (uint64_t)period, 0, 0xF5EEu);
    }};
    std::vector<Note> out;
    const int64_t to = (int64_t)std::ceil(contentBeats * eucbox::TPB - 1e-6);
    for(const auto& onset : track.onsets(0, std::max<int64_t>(0, to)))
        out.push_back({(double)onset.tick / eucbox::TPB, (double)onset.dur / eucbox::TPB, onset.amp,
                       roll.seed == 0 ? roll.track.chance : 1.0f, onset.pitch, onset.degree});
    return out;
}

}  // namespace eucroll
