#pragma once

#include "ofxSCSynth.h"
#include <algorithm>
#include <optional>
#include <vector>

// The note path of the gen-2 Boxes (AbyssBox, AliasingBox, FMBox, SteamPipeBox,
// PhysicalBox): one Gate synth holding the n gate levels in \gate, n voices
// reading their pitch in \pitch, and voices that pause themselves when silent
// (\pauser 1) and are woken by /n_run 1 in the same packet as their gate.
// See CONVENTIONS.md, "Note gates and velocity" and pausing.
//
// The Box keeps what is its own, in this order:
//   if(!st.gate) return;
//   syncPause(server, st);                      // member: canPause() is per Box
//   auto now = scheduled.inEffectNow();
//   scGateVoices notes{...};
//   if(notes.sendBundle(fields)) return;        // a live note: one packet
//   if(fields & NoteGate) notes.sendGate();
//   if(fields & NoteRouting) { st.droneSent = ...; notes.sendRouting({...}); }
//   pulse.enable(...)                           // Boxes with a Pulse gate mode
//   notes.sendVoices(fields, pitchBus, globalPitchBus);
//
// Header-only and free of node / modulation / pulse types (the note tests
// compile it against stub synths); bus numbers come in as plain values.
//
// Extra Voices (shared/scVoicePool.h): with .pool(inputs, pitchBus) the Gate
// synth is ModGateAlloc<inputs>_<n>, which hands every new note the next of
// the n voices. Gate, Pitch and the cables then go to it, `inputs` wide; each
// voice reads its pitch from the allocator's \pitchout (pitchBus + i, audio),
// held through its release. The Box keeps silent voices awake meanwhile
// (canPause false): the server picks the voice, C++ cannot wake it.
struct scGateVoices {
    enum Fields { Gate = 1, Pitch = 2, Routing = 4 };   // the Boxes' NoteGate / NotePitch / NoteRouting

    ofxSCServer* server;
    ofxSCSynth* gate;                   // the Gate synth
    ofxSCSynth* const* voices;          // voices[0..n), entries may be null
    int n;
    float pauser;                       // \pauser as syncPause left it (> 0: silent voices sleep)
    const std::vector<float>& gates;    // Gate levels, cycled over the voices
    const std::vector<float>& pitches;  // Pitch, cycled over the voices
    float pitchFallback = 60;           // Pitch when empty
    int pulseBus = -1;                  // the Pulse generator's gates (-1: no Pulse running)
    int inputs = 0;                     // > 0: pooled, the Gate / Pitch inputs (Extra Voices)
    int poolPitchBus = -1;              // pooled: the allocator's \pitchout (audio, n)

    // The same notes through a voice pool (inputs 0: none, as built)
    scGateVoices pool(int poolInputs, int pitchBus) const {
        scGateVoices pooled = *this;
        pooled.inputs = poolInputs > 0 ? poolInputs : 0;
        pooled.poolPitchBus = pitchBus;
        return pooled;
    }
    bool pooled() const { return inputs > 0; }
    // what the Gate synth takes per input: n wide, or `inputs` through the pool
    int width() const { return pooled() ? inputs : n; }
    std::vector<float> perInput(const std::vector<float>& v, float fallback) const {
        std::vector<float> out(width());
        for(int i = 0; i < width(); ++i) out[i] = at(v, i, fallback);
        return out;
    }

    // the Box's `first`: a value per voice, cycled
    static float at(const std::vector<float>& v, int i, float fallback) {
        return v.empty() ? fallback : v[i % v.size()];
    }

    // Sends \pauser when it changes; turning pausing off resumes every voice.
    static void syncPause(ofxSCSynth* const* voices, int n, float& pauser, bool canPause) {
        const float p = canPause ? 1.0f : 0.0f;
        if(p == pauser) return;
        pauser = p;
        for(int i = 0; i < n; ++i) if(auto* v = voices[i]) {
            v->set("pauser", p);
            if(p == 0 && v->isCreated()) v->run(true);
        }
    }

    // A voice's controls changed (`changed`) while silent voices sleep: \wake
    // goes with them in `batch` (it holds the voice awake 0.2 s, until its
    // lags settle, as if it had never paused). True when the voice must also
    // be resumed (run(true), after the batch is sent): not for every change
    // of a moving control, once per 0.15 s.
    template<class Batch>
    static bool wake(Batch& batch, ofxSCSynth* v, bool changed, float pauser, float& wokeAt, float clock) {
        if(!(changed && pauser > 0 && v->isCreated())) return false;
        batch.set("wake", 1.0f);
        const bool resume = wokeAt <= 0 || clock - wokeAt > 0.15f;
        wokeAt = clock;
        return resume;
    }

    // A live pitch or gate event: one bundle with one timetag. A pitch event
    // never resends Gate, nor a gate event Pitch; a note's /n_run 1 wakes its
    // paused voice in the gate's own packet. False (nothing sent) when routing
    // is asked for, Pulse runs, or a synth is not created yet.
    bool sendBundle(unsigned fields) const {
        bool ready = gate->isCreated();
        for(int i = 0; i < n; ++i) ready = ready && voices[i] && voices[i]->isCreated();
        if(!ready || (fields & Routing) || pulseBus >= 0) return false;
        ofxOscBundle bundle;
        if((fields & Pitch) && pooled()) bundle.addMessage(setn(gate, "pitch", perInput(pitches, pitchFallback)));
        if((fields & Pitch) && !pooled()) for(int i = 0; i < n; ++i) {
            ofxOscMessage message;
            message.setAddress("/n_set"); message.addIntArg(voices[i]->nodeID);
            message.addStringArg("pitch"); message.addFloatArg(at(pitches, i, pitchFallback));
            bundle.addMessage(message);
        }
        if(fields & Gate) {
            if(pauser > 0 && !pooled()) for(int i = 0; i < n; ++i) if(at(gates, i, 0) > 0) {
                ofxOscMessage run;
                run.setAddress("/n_run"); run.addIntArg(voices[i]->nodeID); run.addIntArg(1);
                bundle.addMessage(run);
            }
            bundle.addMessage(setn(gate, "gate", perInput(gates, 0)));
        }
        server->sendBundle(bundle);
        return true;
    }
    static ofxOscMessage setn(ofxSCSynth* s, const char* name, const std::vector<float>& v) {
        ofxOscMessage message;
        message.setAddress("/n_setn"); message.addIntArg(s->nodeID);
        message.addStringArg(name); message.addIntArg(int(v.size()));
        for(float x : v) message.addFloatArg(x);
        return message;
    }

    // Gate through ofxSCSynth::set (queued before creation). Under Pulse the
    // Gate synth takes the generator's gates and \gate holds zeros. The wake
    // test reads the raw gates: pauser > 0 implies no Pulse (canPause).
    void sendGate() const {
        std::vector<float> out = perInput(gates, 0);
        if(pulseBus >= 0) std::fill(out.begin(), out.end(), 0.0f);
        gate->set("gate", out);
        if(pauser > 0 && !pooled()) for(int i = 0; i < n; ++i)
            if(at(gates, i, 0) > 0 && voices[i] && voices[i]->isCreated()) voices[i]->run(true);
    }

    // The Gate synth's routing. gateBus is the gate cable's bus (-1: none);
    // a running Pulse takes its place.
    struct Route {
        int out;                     // \out: the gates bus
        std::optional<int> velOut;   // \velout (none: the Box's Gate synth has no \velout)
        int vel, rnd;                // modulation sources Velocity, Random
        float drone;
        bool velSel;                 // send \vel_sel 0 (PhysicalBox's Gate synth has none)
        int gateBus;
    };
    void sendRouting(const Route& r) const {
        if(pooled()) {
            // ModGateAlloc: no \velout, no \drone (the pool is off while droning)
            gate->set("velocity", std::vector<float>(inputs, 1.0f));   // Gate carries note velocity
            gate->set("out", r.out);
            gate->set("pitchout", poolPitchBus);
            gate->set("vel", r.vel);
            gate->set("rnd", r.rnd);
            gate->set("vel_sel", 0.0f);
            gate->set("gate_sel", r.gateBus >= 0 ? 1.0f : 0.0f);
            if(r.gateBus >= 0) gate->mapan("gate_ar", r.gateBus, inputs);
            return;
        }
        gate->set("velocity", std::vector<float>(n, 1.0f));   // Gate carries note velocity
        gate->set("out", r.out);
        if(r.velOut) gate->set("velout", *r.velOut);
        gate->set("vel", r.vel);
        gate->set("rnd", r.rnd);
        gate->set("drone", r.drone);
        if(r.velSel) gate->set("vel_sel", 0.0f);
        const int bus = pulseBus >= 0 ? pulseBus : r.gateBus;
        gate->set("gate_sel", bus >= 0 ? 1.0f : 0.0f);
        if(bus >= 0) gate->mapan("gate_ar", bus, n);
    }

    // The voices: Pitch, and with Routing the pitch cable (one channel per
    // voice) and Global Pitch. Pooled, Pitch and the pitch cable go to the
    // allocator and every voice reads its pool pitch.
    void sendVoices(unsigned fields, int pitchBus, int globalPitchBus) const {
        if(pooled()) {
            if(fields & Pitch) gate->set("pitch", perInput(pitches, pitchFallback));
            if(fields & Routing) {
                gate->set("pitch_sel", pitchBus >= 0 ? 1.0f : 0.0f);
                if(pitchBus >= 0) gate->mapan("pitch_ar", pitchBus, inputs);
                for(int i = 0; i < n; ++i) if(auto* v = voices[i]) {
                    v->set("pitch_sel", 1.0f);
                    v->set("gtrbus", globalPitchBus);
                    v->mapan("pitch_ar", poolPitchBus + i, 1);
                }
            }
            return;
        }
        for(int i = 0; i < n; ++i) if(auto* v = voices[i]) {
            if(fields & Pitch) v->set("pitch", at(pitches, i, pitchFallback));
            if(fields & Routing) {
                v->set("pitch_sel", pitchBus >= 0 ? 1.0f : 0.0f);
                v->set("gtrbus", globalPitchBus);
                if(pitchBus >= 0) v->mapan("pitch_ar", pitchBus + i, 1);
            }
        }
    }
};
