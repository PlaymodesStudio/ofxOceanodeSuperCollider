#pragma once

#include "ofMain.h"
#include "ofxSCSynth.h"
#include "../../../audio/scSynthControlBatch.h"
#include <algorithm>
#include <string>
#include <vector>

// Extra Voices: a Box synth's voice pool, so a new note never restarts a
// voice that is still releasing (AnalogBox's, made shared 2026-12-18).
//
// The Box keeps Voices = its Gate / Pitch inputs (what the timeline and the
// sequencers see) and, while the pool is on, builds its voices at the pool
// size K = min(its limit, 2 x Voices). Its gate synth is then
// ModGateAlloc<Voices>_<K> (synthdefs/Defaults/Modulation/gateAlloc.scd)
// instead of ModGate<K>: same outputs (\out gates x level, audio K; \vel,
// \rnd, control K) plus \pitchout (audio, K), each pool voice's pitch, held
// through its release. The voices read that pitch as their audio pitch input
// (\pitch_ar mapped to it, \pitch_sel 1) instead of the Pitch values.
//
// Contract for a Box adding it:
//   - an "Extra Voices" bool parameter, default OFF (old presets must sound
//     the same), next to Voices in the window, saved like its other controls;
//   - active() off while droning, in a Pulse gate mode or with Voices at the
//     limit; size() is the voice count everything per voice is built at;
//   - rebuild when size() changes (Voices, Extra Voices, drone on/off);
//   - silent-voice pausing off while active (the server picks the voice, C++
//     cannot wake it): as with gate cables;
//   - getTimelineInstrument keeps reporting Voices (the inputs), not size().
namespace scVoicePool {
    constexpr int MAX_INPUTS = 16;            // ModGateAlloc is built for 1..16 inputs

    inline bool active(bool extraVoices, bool unavailable, int inputs, int limit) {
        return extraVoices && !unavailable && inputs >= 1 && inputs <= MAX_INPUTS && inputs < limit;
    }
    // The voice count: the pool's while active, else the inputs.
    inline int size(bool isActive, int inputs, int limit) {
        return isActive ? std::min({limit, 2 * inputs, 32}) : inputs;
    }
    inline std::string def(int inputs, int pool) {
        return "ModGateAlloc" + ofToString(inputs) + "_" + ofToString(pool);
    }

    // a value per input, cycled (empty: fallback)
    inline std::vector<float> cycled(const std::vector<float>& v, int n, float fallback) {
        std::vector<float> out(std::max(0, n), fallback);
        if(!v.empty()) for(int i = 0; i < n; ++i) out[i] = v[i % v.size()];
        return out;
    }

    struct Buses {
        int gateOut = 0;          // audio, K: the pool's gates x level (ModGate's \out)
        int pitchOut = 0;         // audio, K: the pool's pitches
        int vel = 0, rnd = 0;     // control, K: the modulation sources
        int gateCable = -1;       // an audio Gate cable (-1: Oceanode values)
        int pitchCable = -1;      // an audio Pitch cable (-1: Oceanode values)
        int velCable = -1;        // an audio Velocity cable (-1: \velocity values)
    };

    // Everything the allocator takes. velocities: the \velocity values
    // ({1} where the gate level carries the velocity).
    inline void send(ofxSCSynth* s, int inputs, const std::vector<float>& gates, const std::vector<float>& pitches,
                     const std::vector<float>& velocities, const Buses& b, float pitchFallback = 60.0f) {
        if(!s) return;
        s->set("gate", cycled(gates, inputs, 0.0f));
        s->set("pitch", cycled(pitches, inputs, pitchFallback));
        s->set("velocity", cycled(velocities, inputs, 1.0f));
        s->set("out", b.gateOut);
        s->set("pitchout", b.pitchOut);
        s->set("vel", b.vel);
        s->set("rnd", b.rnd);
        if(b.gateCable >= 0){ s->set("gate_sel", 1.0f); s->mapan("gate_ar", b.gateCable, inputs); } else s->set("gate_sel", 0.0f);
        if(b.pitchCable >= 0){ s->set("pitch_sel", 1.0f); s->mapan("pitch_ar", b.pitchCable, inputs); } else s->set("pitch_sel", 0.0f);
        if(b.velCable >= 0){ s->set("vel_sel", 1.0f); s->mapan("vel_ar", b.velCable, inputs); } else s->set("vel_sel", 0.0f);
    }

    // A live Gate or Pitch change: only that control, in one packet.
    inline void sendNotes(ofxSCSynth* s, ofxSCServer* server, int inputs, const std::vector<float>* gates,
                          const std::vector<float>* pitches, float pitchFallback = 60.0f) {
        if(!s || !s->isCreated()) return;
        scSynthControlBatch update(s, server);
        if(pitches) update.set("pitch", cycled(*pitches, inputs, pitchFallback));
        if(gates) update.set("gate", cycled(*gates, inputs, 0.0f));
        update.send();
    }
}
