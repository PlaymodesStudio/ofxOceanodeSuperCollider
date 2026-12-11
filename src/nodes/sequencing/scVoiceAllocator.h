//
//  scVoiceAllocator.h
//  ofxOceanodeSuperCollider
//
//  Voice Allocator: notes of any number of lanes onto a fixed number of
//  slots, for a patch that plays its notes in fixed slots (N Chan): a macro
//  with an oscillator, a filter and an envelope per channel, say. Patched
//  before the patch's Gate and Pitch, it gives every new note the slot that
//  has been free the longest, so a note's release rings on while the same
//  lane plays its next note on another slot.
//
//   - Gate: levels, one lane each. A lane that rises takes a slot at that
//     level; when it falls, the slot's gate goes to 0.
//   - Pitch, Pan, Aux: a value per lane (or one for all). A slot takes its
//     lane's values when its note starts and keeps them through the release.
//     With Follow on, a held note also follows its lane's later changes.
//   - Voices: how many slots; set it to the patch's N Chan.
//   - Steal: with every slot held, a new note takes the oldest one's slot
//     (off: the new note is not played).
//   - Out: Gate Out, Pitch Out, Pan Out, Aux Out, of Voices entries each, and
//     Lane Out (the lane that holds each slot, -1 for none).
//
//  A stolen slot's gate goes to 0 for a moment (30 ms) before the
//  new note's level, so that an envelope after it starts again.
//
//  The slots all keep running: this is the comfort of voices, not their CPU
//  saving. A SynthDef node's own Voice Mode (scSynthdefVoices.h) frees its
//  notes. Which slot plays what is scVoiceAllocatorEngine's.
//
//  Header only: nothing to add to an app's project.
//

#ifndef scVoiceAllocator_h
#define scVoiceAllocator_h

#include <cfloat>
#include "ofxOceanodeNodeModel.h"
#include "scVoiceAllocatorEngine.h"

class scVoiceAllocator : public ofxOceanodeNodeModel {
public:
    scVoiceAllocator() : ofxOceanodeNodeModel("Voice Allocator"){}

    void setup() override {
        description = "Plays notes of any number of lanes on a fixed number of slots: patch it before the Gate and Pitch of a patch "
                      "that has one voice per channel. A new note takes the slot that has been free the longest, so releases ring on. "
                      "Set Voices to the patch's N Chan.";
        addParameter(gate.set("Gate", {0.0f}, {0.0f}, {1.0f}));
        addParameter(pitch.set("Pitch", {60.0f}, {0.0f}, {127.0f}));
        addParameter(pan.set("Pan", {0.0f}, {0.0f}, {1.0f}));
        addParameter(aux.set("Aux", {0.0f}, {-FLT_MAX}, {FLT_MAX}));
        addParameter(voices.set("Voices", 8, 1, scVoiceAllocatorEngine::MaxSlots));
        addParameter(follow.set("Follow", false));
        addParameter(steal.set("Steal", true));
        addOutputParameter(gateOut.set("Gate Out", {0.0f}, {0.0f}, {1.0f}));
        addOutputParameter(pitchOut.set("Pitch Out", {60.0f}, {0.0f}, {127.0f}));
        addOutputParameter(panOut.set("Pan Out", {0.0f}, {0.0f}, {1.0f}));
        addOutputParameter(auxOut.set("Aux Out", {0.0f}, {-FLT_MAX}, {FLT_MAX}));
        addOutputParameter(laneOut.set("Lane Out", {-1}, {-1}, {scVoiceAllocatorEngine::MaxLanes}));

        engine.setSlots(voices.get());
        engine.setValues(0, pitch.get(), true, 0.0);
        engine.setValues(1, pan.get(), true, 0.0);
        engine.setValues(2, aux.get(), true, 0.0);

        listeners.push(gate.newListener([this](std::vector<float>& v){
            engine.gate(v, steal.get(), ofGetElapsedTimef());
            publish();
        }));
        listeners.push(pitch.newListener([this](std::vector<float>& v){ valuesChanged(0, v); }));
        listeners.push(pan.newListener([this](std::vector<float>& v){ valuesChanged(1, v); }));
        listeners.push(aux.newListener([this](std::vector<float>& v){ valuesChanged(2, v); }));
        listeners.push(voices.newListener([this](int& n){
            engine.setSlots(n);
            publish();
        }));
        listeners.push(follow.newListener([this](bool& on){
            if(!on) return;
            // held notes take their lanes' values as they are now
            const double now = ofGetElapsedTimef();
            engine.setValues(0, pitch.get(), true, now);
            engine.setValues(1, pan.get(), true, now);
            engine.setValues(2, aux.get(), true, now);
            publish();
        }));
        publish();
    }

    void update(ofEventArgs& e) override {
        engine.tick(ofGetElapsedTimef());
        publish();
    }

private:
    void valuesChanged(int which, const std::vector<float>& v){
        engine.setValues(which, v, follow.get(), ofGetElapsedTimef());
        publish();
    }

    // What changed goes out: a slot's values before its gate, so that a note
    // starts at its own pitch
    void publish(){
        const auto pitches = engine.values(0), pans = engine.values(1), auxes = engine.values(2), gates = engine.gates();
        const auto lanes = engine.lanes();
        if(pitches != pitchOut.get()) pitchOut = pitches;
        if(pans != panOut.get()) panOut = pans;
        if(auxes != auxOut.get()) auxOut = auxes;
        if(lanes != laneOut.get()) laneOut = lanes;
        if(gates != gateOut.get()) gateOut = gates;
    }

    ofParameter<std::vector<float>> gate, pitch, pan, aux;
    ofParameter<int> voices;
    ofParameter<bool> follow, steal;
    ofParameter<std::vector<float>> gateOut, pitchOut, panOut, auxOut;
    ofParameter<std::vector<int>> laneOut;
    scVoiceAllocatorEngine engine;
    ofEventListeners listeners;
};

#endif /* scVoiceAllocator_h */
