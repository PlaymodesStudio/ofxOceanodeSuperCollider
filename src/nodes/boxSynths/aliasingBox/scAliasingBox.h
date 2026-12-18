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
#include "scAliasingTableView.h"
#include "../../../ui/scEQEditor.h"
#include "../../../ui/scDropdowns.h"
#include <array>
#include <map>
#include <memory>
#include "../shared/scBoxWidgets.h"
#include "../shared/scBoxControls.h"
#include "../shared/scGateVoices.h"

// Dietrich Pank's Aliasing Synth: continuously rewrite a table with the read
// oscillator, then read it with that oscillator. Each voice owns its table.
// One synth per voice (sample-identical to the original), around it the
// shared modular parts: ModGate / Mod sources / routes, spreader, effects.
class scAliasingBox : public scRootedBox<scAliasingBox> {
    friend class scRootedBox<scAliasingBox>;   // its states, release, routeChain
    scKeyboardPiano keyboardPiano;
public:
    explicit scAliasingBox(std::vector<serverManager*> servers);
    ~scAliasingBox();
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
    // MacroMixer: the sound saved in "aliasingBox" blends on the running synths
    // through the snapshot morph (apply); Voices switches half way.
    MorphKeys morphKeys() const override;
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override { macroMorph.apply(snaps, t, switched); }
    void morphEnd(bool completed) override { macroMorph.end(snaps, completed); }
    std::string getWindowTitle() override { return "AliasingBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &show; }
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // Gate / Pitch (gate level carries velocity), one note per voice (timeline piano rolls)
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument&) override;
#endif
private:
    enum Target { Pitch, WritePitch, ReadPitch, Symmetry, LP, HP, LPRes, HPRes, LPFM, HPFM, Drive, Amp, Pan, NUM_TARGETS };
    struct SoundControl {
        ofParameter<float> p;
        std::string sc, group;
        bool discrete = false;
    };
    using Control = scBoxControls::Control;
    enum Stage {StSat,StEq,StEcho,StRvb,NumStages};
    struct Fx {ofxSCSynth* synth=nullptr;ofxSCBus* in=nullptr;bool running=false;float offAt=-1;};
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
    ofParameter<bool> echoOn, echoBeats;
    ofParameter<int> echoFilter;
    ofParameter<float> echoDelay, echoBeatVal, echoFeed, echoCutoff, echoResonance, echoPingPong, echoMix;
    ofParameter<bool> rvbOn;
    ofParameter<float> rvbMix, rvbDecay, rvbSize, rvbPredelay, rvbLate, rvbSpread, rvbLowpass,
                       rvbHiDamp, rvbLoDamp, rvbModRate, rvbSpin, rvbWander;

    ofParameter<bool> satOn;
    ofParameter<float> satDrive,satBias,satTone,satOutput,satMix;
    ofParameter<float> envCurves[2][3];
    scBoxWidgets ui;   // the window's widgets (shared/scBoxWidgets.h); its labelW is the label column
    void drawNativeEnvelope(int,float);
    void drawSoundTab(float);
    void drawFilterCard(int,float,float);
    void drawHeader();
    bool droning() const;
    // Extra Voices (shared/scVoicePool.h): Voices stays the Gate / Pitch
    // inputs; pooled, n() voices run (2 x Voices, 16 at most)
    static constexpr int VOICE_LIMIT = 16;
    bool allocating() const;
    int n() const;
    void drawCompactControl(SoundControl&,float,const std::string&);
    ofParameter<float>& soundParam(const std::string&);
    void drawFxTab(float);
    void updateStages(ofxSCServer*,State&);
    void routeChain(State&);
    float stageOn(int) const;
    std::string stageDef(int) const;
    float stageTail(int) const;
    float echoDelaySec() const;
    void sendStage(int,ofxSCSynth*,ofxSCServer*);
    void sendStageAll(int);
    std::vector<serverManager*> servers;
    std::map<ofxSCServer*, State> states;
    ofParameter<bool> show;
    ofParameter<void> resetLFOs;
    ofParameter<int> voices, channels;
    ofParameter<bool> drone, extraVoices;
    ofParameter<float> master;
    ofParameter<std::vector<float>> gate, pitch;
    scAudioParam gateIn, pitchIn;
    scScheduledInputs scheduled;
    scModulation mod;
    scSnapshots snaps;
    scAmpMorph ampMorph;   // the envelope VCA path blends across snapshot morphs
    bool liveVca() const;
    scDropdowns dropdowns;     // the combos' names (a published combo is a dropdown)
    scTimelineMenu timeline;
    std::vector<std::unique_ptr<SoundControl>> sound;
    scBoxControls controls;   // the editor's controls and which are published (shared/scBoxControls.h)
    bool restoring = false, structureDirty = false;
    float bpm = 120, nextRead = 0;
    int tableMode = 0;
    ofParameter<float>* tableRange = nullptr;
    std::vector<float> live;
    const ofJson* modSource = nullptr;
    ofJson initial;
    template<class T> void reg(ofParameter<T>&, std::function<void()>);
    enum NoteFields { NoteGate=1, NotePitch=2, NoteRouting=4, NoteAll=7 };
    void sendNotes(ofxSCServer*, State&, unsigned fields=NoteAll);
    bool canPause(ofxSCServer*, State&);
    void syncPause(ofxSCServer*, State&);
    void sendSound(ofxSCServer*, State&);
    bool soundOn(const std::string&);
    bool soundDirty = false, stagesDirty = false;   // the voices / only the effect stages
    void sendAll();
    void flushSound();
    void refreshOutputs() { for(auto& output : outputs) output = output; }
    void release(ofxSCServer*, State&);
    void rebuild();
    void requireSynthdefs();
    ofJson capture() const;
    scBoxMacroMorph macroMorph;                     // a MacroMixer morph: the start, the arrival
    ofJson snapshotOf(const ofJson& saved) const;   // a saved patch as a snapshot
    void apply(const ofJson&, const ofJson&, float, bool);
    std::vector<ofJson> factory() const;
    void drawWindow();
    void drawDisplay(float);
};
