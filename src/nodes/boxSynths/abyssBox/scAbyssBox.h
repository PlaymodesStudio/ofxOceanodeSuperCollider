#pragma once

#include "../../../scNode.h"
#include "../shared/scRootedBox.h"
#include "../shared/scKeyboardPiano.h"
#include "../../../serverManager.h"
#include "ofxSCSynth.h"
#include "ofxSCBus.h"
#include "ofxSCGroup.h"
#include "../shared/scAudioParam.h"
#include "../../../timing/scScheduledInputs.h"
#include "../../../ui/scTimelineMenu.h"
#include "../shared/scModulation.h"
#include "../shared/scSnapshots.h"
#include "../shared/scBoxMacroMorph.h"
#include "../shared/scAmpMorph.h"

#include "../../../ui/scEQEditor.h"
#include "../../../ui/scDropdowns.h"
#include "../shared/scPulseGate.h"
#include "../../../audio/scSynthControlBatch.h"
#include <array>
#include <map>
#include <memory>
#include "../shared/scBoxWidgets.h"
#include "../shared/scBoxControls.h"
#include "../shared/scGateVoices.h"

// AbyssBox: the sound of ABYSS, the experimental noise synth for the M-VAVE
// FM-1 (https://github.com/Tentacletunes/abyss), as a Box synth.
// One synth per voice (AbyssVoice, ugens/OceanodeAbyss: three oscillators
// bending each other sample by sample with FM, cross mod, ring, sync and
// chaos, a sub, six noises, a saturating filter). ABYSS's two LFOs, random
// and envelope are the shared modulation here (LFOs, envelopes, routing
// matrix); its drive runs in each voice, its two feedback delays and its big
// reverb are own effect stages, the EQ the Boxes' standard one. Around it the shared modular parts:
// ModGate / Mod sources / routes, spreader, effects.
class scAbyssBox : public scRootedBox<scAbyssBox> {
    friend class scRootedBox<scAbyssBox>;   // its states, release, routeChain
    scKeyboardPiano keyboardPiano;
public:
    explicit scAbyssBox(std::vector<serverManager*> servers);
    ~scAbyssBox();
    void setup() override;
    void update(ofEventArgs&) override;
    void draw(ofEventArgs&) override;
    void setBpm(float bpm) override;
    // A published LFO output is read back from the server: keep running
    bool keepsGraphAlive() const override { return mod.hasLfoOutputs(); }
    void createSynth(ofxSCServer*) override;
    void setInputBus(ofxSCServer*, scNode*, int) override;
    void resetInputBusses(ofxSCServer*, int) override;
    void resendParametersForNRT() override;
    void presetSave(ofJson&) override;
    void loadBeforeConnections(ofJson&) override;
    void presetRecallAfterSettingParameters(ofJson&) override;
    // MacroMixer: the sound saved in "abyssBox" blends on the running voices
    // through the snapshot morph (apply); Voices switches half way.
    MorphKeys morphKeys() const override;
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override { macroMorph.apply(snaps, t, switched); }
    void morphEnd(bool completed) override { macroMorph.end(snaps, completed); }
    std::string getWindowTitle() override { return "AbyssBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &show; }
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // Gate / Pitch (gate level carries velocity), one note per voice (timeline piano rolls)
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument&) override;
#endif
private:
    // (Pan stays last: it is the spreader's; saved matrices keep targets by index)
    enum Target { Pitch, Osc2, Cutoff, Res, Fm, XMod, Chaos, Noise, Level, Amp, Pan, NUM_TARGETS };
    struct SoundControl {
        ofParameter<float> p;
        std::string sc, group, help;
        bool discrete = false;
    };
    using Control = scBoxControls::Control;
    enum Stage {StDelays,StEq,StRvb,NumStages};
    struct Fx {ofxSCSynth* synth=nullptr;ofxSCBus* in=nullptr;bool running=false;float offAt=-1;
               scSynthControlBatch::Cache sent;};   // what its synth was last sent (cleared with it)
    // one group per part, in running order; the effects after the spreader
    enum Slot { SlGate, SlSrc, SlRoute, SlVoice, SlSpread, SlFx, NumSlots = SlFx + NumStages };
    struct State {
        ofxSCGroup* root = nullptr;
        std::array<ofxSCGroup*, NumSlots> groups{};
        std::array<Fx,NumStages> fx{};
        ofxSCSynth* gate = nullptr;
        ofxSCSynth* spread = nullptr;
        std::array<ofxSCSynth*, 16> voices{};
        std::array<std::map<std::string,float>,16> sent;   // per voice: only changes are sent
        scSynthControlBatch::Cache spreadSent;   // what the spreader was last sent (cleared with it)
        ofxSCBus* gates = nullptr;
        ofxSCBus* audio = nullptr;      // one channel per voice, into the spreader
        ofxSCBus* vis = nullptr;
        int out = -1, builtVoices = 0, builtChannels = 0;
        int poolInputs = 0;                  // built with Extra Voices: the inputs (0: no pool)
        ofxSCBus* poolPitch = nullptr;       // pooled: each voice's pitch (ModGateAlloc \pitchout)
        bool created = false;
        int droneSent = -1;
        float pauser = -1;                   // \pauser sent to the voices (-1: not yet)
        std::array<float,16> wokeAt{};       // per voice: the last \wake (s)
    };
    ofParameter<bool> eqOn;
    ofParameter<float> eqGain[5], eqFreq[5], eqShape[5];
    scEQEditor eqEditor;
    ofParameter<bool> driveOn, delaysOn;
    ofParameter<int> driveType, delayRouting;
    ofParameter<float> driveAmount, driveTone, driveMix;
    ofParameter<float> delaysMix, delayXfb, delayTone;
    ofParameter<float> delayTime[2], delayFb[2], delayWobble[2], delayPan[2];
    ofParameter<bool> rvbOn;
    ofParameter<float> rvbMix, rvbSize, rvbTone, rvbMod, rvbShimmer;

    // Pulse: the automatic gates (scPulseGate); their vis after the spreader's
    static constexpr int VIS_PULSE=112, VIS_PAN=VIS_PULSE+scPulseGate::VIS_SIZE, VIS_SIZE=VIS_PAN+16;
    ofParameter<int> placement, speakerLayout;
    ofParameter<float> spreadWidth, spreadCenter;
    ofParameter<std::vector<float>> panP;
    int panDragVoice = -1;
    std::vector<float> panPositions() const;
    void drawPanTab(float);
    void sliderVec(ofParameter<std::vector<float>>&,const char*,float,const char* = "%.2f");
    scPulseGate pulse;
    bool pulsing() const { return pulseEnabled.get(); }
    scBoxWidgets ui;   // the window's widgets (shared/scBoxWidgets.h); its labelW is the label column
    void drawSoundTab(float);
    void drawHeader();
    bool droning() const;
    // Extra Voices (shared/scVoicePool.h): Voices stays the Gate / Pitch
    // inputs; pooled (gated, not Pulse), n() voices run (2 x Voices, 16 at most)
    static constexpr int VOICE_LIMIT = 16;
    bool allocating() const;
    int n() const;
    void drawCompactControl(SoundControl&,float,const std::string&);
    void drawFxTab(float);
    void updateStages(ofxSCServer*,State&);
    void routeChain(State&);
    float stageOn(int) const;
    std::string stageDef(int) const;
    float stageTail(int) const;
    void sendStage(int,ofxSCSynth*,ofxSCServer*);
    void sendStageAll(int);
    std::vector<serverManager*> servers;
    std::map<ofxSCServer*, State> states;
    ofParameter<bool> show;
    ofParameter<void> resetLFOs;
    ofParameter<int> voices, channels;
    ofParameter<bool> drone, pulseEnabled, extraVoices;
    ofParameter<float> master;
    ofParameter<std::vector<float>> gate, pitch;
    scAudioParam gateIn, pitchIn;
    scScheduledInputs scheduled;
    scModulation mod;
    scSnapshots snaps;
    scBoxMacroMorph macroMorph;           // a MacroMixer morph: the start, the arrival
    ofJson snapshotOf(const ofJson& saved) const;   // a saved patch as a snapshot
    scAmpMorph ampMorph;   // the envelope VCA path blends across snapshot morphs
    bool liveVca() const;
    scDropdowns dropdowns;     // the combos' names (a published combo is a dropdown)
    scTimelineMenu timeline;
    std::vector<std::unique_ptr<SoundControl>> sound;
    scBoxControls controls;   // the editor's controls and which are published (shared/scBoxControls.h)
    bool restoring = false, structureDirty = false;
    float bpm = 120, nextRead = 0;
    std::vector<float> live;
    const ofJson* modSource = nullptr;
    ofJson initial;
    template<class T> void reg(ofParameter<T>&, std::function<void()>);
    enum NoteFields { NoteGate=1, NotePitch=2, NoteRouting=4, NoteAll=7 };
    void sendNotes(ofxSCServer*, State&, unsigned fields=NoteAll);
    bool canPause(ofxSCServer*, State&);
    void syncPause(ofxSCServer*, State&);
    void sendSound(ofxSCServer*, State&);
    bool soundDirty = false, stagesDirty = false;   // the voices / only the effect stages
    void sendAll();
    void flushSound();
    void refreshOutputs() { for(auto& output : outputs) output = output; }
    void release(ofxSCServer*, State&);
    void rebuild();
    void requireSynthdefs();
    ofJson capture() const;
    void apply(const ofJson&, const ofJson&, float, bool);
    std::vector<ofJson> factory() const;
    void drawWindow();
};
