#pragma once
//
//  scPolycombBetaBox.h
//  ofxOceanodeSuperCollider
//
//  polycombBetaBox: the Reaktor ensemble PolyComb 10 as a Box synth. The sound
//  is one synth, PolycombBetaBox<Channels> (synthdefs/Source/Special/
//  polycombbetabox.scd): 24 saws and resonators on a scale, played by ONE
//  note, placing its voices on the outputs itself. Around it the Boxes'
//  shared parts, under one root group per server:
//
//      ModGate24 (the note's gate, the same for every voice) -> modulation
//      sources (LFOs, envelopes) -> their routes -> the synth, which reads
//      one bus per target (\mpitch \mcut \mprecut \mres \mmix \mcombpitch
//      \mdetune \mviba \mlevel \mamp), 24 channels: one per voice (\modon 2)
//
//  Per-voice modulation, as PolyComb's: the shared modulation runs 24 voices,
//  always (an LFO's Spread / Random phases, the Random and Voice sources: each
//  voice its own value; envelopes and Velocity follow the one gate, so every
//  voice gets the same). The synth maps them onto the voices that sound:
//  voice V of Voices reads channel floor((V - 1) x 24 / Voices), so a spread
//  covers what is heard and Voices can move without restarting anything
//  (Voices 24: voice V reads channel V - 1; Voices 8: every third channel).
//  The displays (the matrix's source rows, the LFO cards) show the 24
//  modulation voices. With the same value on every channel the synth plays
//  sample for sample what it played when it read one value for all voices
//  (\modon 1, still understood; \modon 0, the generic node: no modulation).
//
//  The sound controls are not written here: they come from the .scd through
//  scPolycombBetaBoxData.h (tools/polycombbeta/gen_controls.py), so a control
//  the SynthDef gains shows up in the window, the snapshots and the sends
//  after running the generator again.
//
//  After the synth, the effect stages the PolyComb 1.7 ensemble had after its
//  instrument, as the Boxes' standard ones (scPolycombBetaBoxFx.inl):
//
//      the synth -> Compressor -> EQ -> Echo -> Reverb -> out
//
//  with PolyCombBox's controls for them (Comp ..., EQ ..., Echo ...,
//  Reverb ...): the node's own, not the SynthDef's. All off by default.
//
//  Not in this version: Global Pitch following, Extra Voices, Pulse, Drone
//  (the instrument is played by its Gate), and voices pausing themselves
//  when silent (the root group still pauses with a muted strip).
//
//  Header-only (this file, scPolycombBetaBoxFx.inl and
//  scPolycombBetaBoxWindow.inl), so the app projects need no new file.
//

#include "../../../scNode.h"
#include "../shared/scRootedBox.h"
#include "../shared/scKeyboardPiano.h"
#include "../shared/scAudioParam.h"
#include "../shared/scModulation.h"
#include "../shared/scSnapshots.h"
#include "../shared/scBoxMacroMorph.h"
#include "../shared/scBoxWidgets.h"
#include "../shared/scBoxControls.h"
#include "../shared/scBoxWindow.h"
#include "../shared/scGateVoices.h"
#include "../shared/scSynthdefIndex.h"
#include "../shared/scFxChain.h"
#include "../../../serverManager.h"
#include "../../../timing/scScheduledInputs.h"
#include "../../../ui/scTimelineMenu.h"
#include "../../../ui/scDropdowns.h"
#include "../../../ui/scEQEditor.h"
#include "../../../ui/scEnvelopeCurve.h"
#include "../../../audio/scSynthControlBatch.h"
#include "../../../audio/scLive.h"
#include "../../../audio/scFxRouting.h"
#include "../../../integration/scAssistantControls.h"
#include "scPolycombBetaBoxData.h"
#include "ofxSCSynth.h"
#include "ofxSCBus.h"
#include "ofxSCGroup.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <complex>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class scPolycombBetaBox : public scRootedBox<scPolycombBetaBox>, public scAssistantControls {
    friend class scRootedBox<scPolycombBetaBox>;   // its states, release, routeChain
    scKeyboardPiano keyboardPiano;
public:
    explicit scPolycombBetaBox(std::vector<serverManager*> servers);
    ~scPolycombBetaBox();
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
    int getOutputNumChannels(int) override { return channels.get(); }
    // "Load Only Used SynthDefs": the builds this node plays (the instrument's folder otherwise)
    std::string requiredSynthdefFolder() const override { return synthdefFolder().string(); }
    std::vector<std::string> requiredSynthdefFiles() override;
    void presetSave(ofJson&) override;
    void loadBeforeConnections(ofJson&) override;
    void presetRecallAfterSettingParameters(ofJson&) override;
    // MacroMixer: the sound saved in "polycombBetaBox" blends on the running
    // synth through the snapshot morph (apply)
    MorphKeys morphKeys() const override { return {{"polycombBetaBox"}, {}}; }
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override { macroMorph.apply(snaps, t, switched); }
    void morphEnd(bool completed) override { macroMorph.end(snaps, completed); }
    std::string getWindowTitle() override { return "PolycombBetaBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &show; }
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // Gate / Pitch, one note (timeline piano rolls)
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument&) override;
#endif
    // The composition assistant sets the window's controls (scAssistantControls.h)
    ofAbstractParameter* assistantControl(const std::string& key, int pad) override {
        auto* control = pad == 0 ? controls.find(key) : nullptr;
        return control != nullptr ? control->param : nullptr;
    }
    std::vector<std::string> assistantControlKeys(int) override {
        std::vector<std::string> keys;
        for(const auto& c : controls) keys.push_back(c.key);
        return keys;
    }

private:
    // The matrix columns: one control bus each, read by the synth. Append new
    // ones: saved matrices keep their targets by index.
    enum Target { TPitch, TCut, TPreCut, TRes, TCombMix, TCombPitch, TDetune, TVibA, TLevel, TAmp, NUM_TARGETS };
    // A SynthDef control (scPolycombBetaBoxData.h): a slider, or a named
    // choice (an int, so the window draws a combo and the node a dropdown)
    struct SoundControl {
        ofParameter<float> f;
        ofParameter<int> i;
        bool discrete = false, log = false;
        std::string sc, group, label, fmt, help;
        std::string key() const { return discrete ? i.getEscapedName() : f.getEscapedName(); }
        float value() const { return discrete ? float(i.get()) : f.get(); }
    };
    // The effect stages after the synth, in running order (scPolycombBetaBoxFx.inl)
    enum Stage { StComp, StEq, StEcho, StRvb, NumStages };
    struct Fx {
        ofxSCSynth* synth = nullptr;
        ofxSCBus* in = nullptr;
        bool running = false;
        float offAt = -1.0f;
        scSynthControlBatch::Cache sent;     // what its synth was last sent (cleared with it)
        std::string def;                     // the SynthDef its synth was made of
    };
    // one group per part, in running order; the effects after the synth
    enum Slot { SlGate, SlSrc, SlRoute, SlVoice, SlFx, NumSlots = SlFx + NumStages };
    struct State {
        ofxSCGroup* root = nullptr;
        std::array<ofxSCGroup*, NumSlots> groups{};
        std::array<Fx, NumStages> fx{};
        ofxSCSynth* gate = nullptr;          // ModGate24: the note's gate for the modulation (every voice the same)
        ofxSCSynth* synth = nullptr;         // PolycombBetaBox<Channels>
        scSynthControlBatch::Cache sent;     // what the synth was last sent (cleared with it)
        ofxSCBus* gates = nullptr;           // audio, ModVoices: the gate the envelopes follow
        ofxSCBus* meter = nullptr;           // control, 1: the compressor's gain reduction (the window)
        int out = -1, builtChannels = 0;
        ofxSCSynth* extFor = nullptr;        // the synth \ext was last sent to, and what it was sent
        std::vector<float> extSent;
        bool created = false;
    };

    std::vector<serverManager*> servers;
    std::map<ofxSCServer*, State> states;
    ofParameter<bool> show, tempoSync;
    // Incoming Pitches (0 off, 1 the oscillators, 2 the resonators, 3 both) and the two user tables (bit k: semitone k):
    // the SynthDef's \ext array
    ofParameter<int> pitchSource, userScaleA, userScaleB;
    enum { IncomingVoices = 12 };          // keys held at once while Incoming Pitches is on (keyboard, timeline)
    mutable std::vector<float> heldNotes;  // the last notes held: what a release keeps sounding
    ofParameter<void> resetLFOs;
    ofParameter<int> channels;
    ofParameter<float> master;
    ofParameter<std::vector<float>> gate, pitch;
    scAudioParam gateIn, pitchIn;
    scScheduledInputs scheduled;
    scModulation mod;
    scSnapshots snaps;
    scBoxMacroMorph macroMorph;            // a MacroMixer morph: the start, the arrival
    scDropdowns dropdowns;                 // the combos' names (a published combo is a dropdown)
    scTimelineMenu timeline;
    scBoxWidgets ui;                       // the window's widgets (shared/scBoxWidgets.h)
    scBoxControls controls;                // the editor's controls and which are published
    std::vector<std::unique_ptr<SoundControl>> sound;
    std::vector<std::string> groupOrder;   // the Sound tab's sections
    bool restoring = false, structureDirty = false, synthdefAsked = false;
    bool soundDirty = false, stagesDirty = false;   // the synth and the stages / only the stages
    float bpm = 120;
    // The effect stages' controls: PolyCombBox's, by the same names (scPolycombBetaBoxFx.inl)
    ofParameter<bool> compOn, compAuto;
    ofParameter<float> compThreshold, compRatio, compKnee, compAttack, compRelease,
                       compMakeup, compRms, compHpf, compMix;
    ofParameter<bool> eqOn;
    ofParameter<float> eqGain[5], eqFreq[5], eqShape[5];
    scEQEditor eqEditor;
    ofParameter<bool> echoOn, echoBeats;
    ofParameter<int> echoFilter, echoModel;
    ofParameter<float> echoDelay, echoBeatVal, echoFeed, echoCutoff, echoResonance, echoPingPong, echoMix;
    ofParameter<float> echoHi, echoLo, echoRes, echoSpread;   // Echo Model 1 (PCEchoR)
    ofParameter<bool> rvbOn;
    ofParameter<float> rvbMix, rvbDecay, rvbSize, rvbPredelay, rvbLate, rvbSpread, rvbLowpass,
                       rvbHiDamp, rvbLoDamp, rvbModRate, rvbSpin, rvbWander;
    float reduction = 0.0f, nextMeterRead = 0.0f;   // the compressor's meter
    ofJson initial;                        // the defaults: what a snapshot leaves out
    // the window's bank chooser (scPolycombBetaBoxWindow.inl)
    std::vector<std::string> bankFiles;
    std::string bankCurrent;
    float bankListAt = -1.0f;

    template<class T> void reg(ofParameter<T>& p, std::function<void()> send);
    // Per-voice modulation (see the top): the shared modulation's voices, one per instrument voice
    enum { ModVoices = 24 };
    void mapGateCable(ofxSCServer*, State&);
    enum NoteFields { NoteGate = 1, NotePitch = 2, NoteRouting = 4, NoteAll = 7 };
    void sendNotes(ofxSCServer*, State&, unsigned fields = NoteAll);
    void sendSound(ofxSCServer*, State&);
    std::vector<float> extValues() const;
    void sendAll() { soundDirty = true; }
    void flushSound();
    void refreshOutputs() { for(auto& output : outputs) output = output; }
    void release(ofxSCServer*, State&);
    void routeChain(State&);
    void rebuild();
    // the effect stages (scPolycombBetaBoxFx.inl)
    void setupEffects();
    void updateStages(ofxSCServer*, State&);
    void serviceStages();
    float stageOn(int stage) const;
    std::string stageDef(int stage, int channelCount) const;
    float stageTail(int stage) const;
    float echoDelaySec() const;
    void sendStage(int stage, ofxSCSynth*, ofxSCServer*, State&);
    std::filesystem::path synthdefFolder() const;
    std::string synthdefFile(int channelCount) const;
    std::string echoSynthdefFile(int channelCount) const;
    bool synthdefReady();
    void requireSynthdefs();
    ofJson capture() const;
    const ofJson& complete(const ofJson& saved, ofJson& scratch) const;
    void apply(const ofJson&, const ofJson&, float, bool);
    std::vector<ofJson> factory() const;
    ofJson snapshotOf(const ofJson& saved) const;   // a saved patch as a snapshot
    static ofJson blend(const ofJson& a, const ofJson& b, float t, bool sw, bool discrete);
    static std::string sliderFormat(const std::string& fmt);
    // the window
    void drawWindow();
    void drawHeader();
    void drawBankChooser(float w);
    // the designed tabs (scPolycombBetaBoxWindow.inl): columns of sections, each with an optional display
    enum Graphic { GNone, GOsc, GPre, GPost, GComb, GAmpEnv, GPostEnv, GVoices, GLfo1, GLfo2, GMono1, GMono2, GOscMap, GCombMap, GOscNotes, GCombNotes, GIncoming, GUserScales, GOscSeq, GCombSeq };
    struct LayoutSection { const char* title; int graphic; ImU32 color; std::vector<const char*> keys; };
    using LayoutColumn = std::vector<LayoutSection>;
    static const std::vector<LayoutColumn>& layoutOf(int tab);
    std::map<std::string, SoundControl*> soundByKey;
    SoundControl* soundControl(const std::string& key);
    float soundValue(const std::string& key, float fallback);
    void drawLayout(int tab, float w);
    void drawGraphic(int graphic, float w, ImU32 color);
    void drawLegacyTab(float w);
    void setupBuiltInRouting();
    static const std::set<std::string>& routedKeys();
    void drawIncoming(float w);
    void drawUserScales(float w, ImU32 color);
    bool pitchKeyUsed(const std::string& key);
    bool voiceNotes(bool comb, std::vector<std::pair<float, float>>& notes);
    void drawControl(SoundControl&, float w);
    void drawEffectsTab(float w);
    void drawCompressor(float w);
};

// ── Setup ────────────────────────────────────────────────────────────────────

inline scPolycombBetaBox::scPolycombBetaBox(std::vector<serverManager*> s) : scRootedBox("polycombBetaBox"), servers(std::move(s)) {
    // the window's widgets: this Box's marks, menu, modulation overlay and names
    ui.mark = [this](const std::string& k){ controls.mark(k); };
    ui.menu = [this](const std::string& k){ controls.menu(k); };
    ui.overlay = [this](const std::string& k, float v, float lo, float hi, bool lg){ mod.drawOverlay(k, v, lo, hi, lg); };
    ui.items = [this](const std::string& k){ return dropdowns.names(k); };
    description = "The Reaktor ensemble PolyComb 10 as a Box synth: 24 saws and comb resonators on a scale, "
                  "played by one note (Gate / Pitch), each voice at its own place on the outputs. "
                  "Its own LFO 1 / LFO 2 / Mono LFO are part of the sound; the LFOs, envelopes and routing "
                  "tabs are the Boxes' shared modulation. Effects after it: compressor, EQ, echo and reverb "
                  "(off by default). Snapshot banks hold the ensemble's presets. "
                  "Right-click controls to publish, automate or modulate.";
}

inline scPolycombBetaBox::~scPolycombBetaBox() {
    scheduled.disable();
    listeners.unsubscribeAll();
    for(auto& [s, st] : states) release(s, st);
}

template<class T> void scPolycombBetaBox::reg(ofParameter<T>& p, std::function<void()> send) {
    controls.add(p);
    listeners.push(p.newListener([this, &p, send](T&) { snaps.morph.edited(p); if(!restoring) send(); }));
}

inline void scPolycombBetaBox::setup() {
    controls.setup(this, &timeline, &dropdowns, "##pcbeta", [this](const std::string& k){ mod.modulateMenu(k); });
    addOnToggle();   // On switch in the node bar (scNode.h)
    timeline.setup(this, [this](const std::string& k){ controls.publish(k); }, [this](const std::string& k){ controls.unpublish(k); }, [this](){ return controls.publishedKeys; });
    addParameter(show.set("Show", false));
    addParameter(channels.set("Channels", 2, 1, 16));
    // Gate (a level: the note's velocity, for the modulation) and Pitch, the
    // first value of each: Oceanode values or audio cables
    gateIn.attach(addParameter(gate.set("Gate", {0.0f}, {0.0f}, {1.0f})), availableInputs, [this](){ refreshOutputs(); });
    pitchIn.attach(addParameter(pitch.set("Pitch", {60.0f}, {0.0f}, {127.0f})), availableInputs, [this](){ refreshOutputs(); });
    addParameter(master.set("Master", 1.0f, 0.0f, 1.0f));
    addParameter(resetLFOs.set("Reset"));
    addOutput("Out");

    scheduled.add(gateIn.handle, gate); scheduled.add(pitchIn.handle, pitch);
    scheduled.enable(this, [this](){ for(auto& [s, st] : states) if(st.created) return true; return false; });
    for(auto* p : {&gate, &pitch}) {
        listeners.push(p->newListener([this, p](std::vector<float>&) {
            // the timeline's frame set of a value it already sent timetagged: nothing to do
            if(scScheduling::isBackendSendSuppressed()) return;
            for(auto& [s, st] : states) sendNotes(s, st, p == &gate ? NoteGate : NotePitch);
        }));
    }
    listeners.push(channels.newListener([this](int&) { structureDirty = true; }));
    listeners.push(master.newListener([this](float&) { if(!restoring) sendAll(); }));
    listeners.push(resetLFOs.newListener([this]() { mod.resetLfos(); }));

    // The SynthDef's controls, as the generator read them from the .scd
    try {
        groupOrder = ofJson::parse(polycombBetaBoxData::groups).get<std::vector<std::string>>();
        for(const auto& item : ofJson::parse(polycombBetaBoxData::controls)) {
            auto c = std::make_unique<SoundControl>();
            const std::string name = item["name"].get<std::string>();
            c->sc = item["sc"].get<std::string>(); c->group = item["group"].get<std::string>();
            c->label = item.value("label", name); c->help = item.value("description", std::string());
            c->fmt = sliderFormat(item.value("fmt", std::string("%.3f"))); c->log = item.value("log", false);
            c->discrete = item["mode"] == "switch";
            if(c->discrete) {
                const auto options = item.value("options", std::vector<std::string>());
                c->i.set(name, item["def"].get<int>(), item["min"].get<int>(), item["max"].get<int>());
                reg(c->i, [this](){ sendAll(); });
                if(!options.empty()) dropdowns.set(c->i.getEscapedName(), options);
            } else {
                c->f.set(name, item["def"].get<float>(), item["min"].get<float>(), item["max"].get<float>());
                reg(c->f, [this](){ sendAll(); });
            }
            // bank files are written with this key (tools/polycombbeta/bank.py)
            if(c->key() != item.value("key", c->key()))
                ofLogError("polycombBetaBox") << "control " << c->sc << ": key " << c->key() << " is not the generated " << item.value("key", std::string());
            if(std::find(groupOrder.begin(), groupOrder.end(), c->group) == groupOrder.end()) groupOrder.push_back(c->group);
            sound.push_back(std::move(c));
        }
    } catch(const std::exception& e) { ofLogError("polycombBetaBox") << "scPolycombBetaBoxData.h: " << e.what(); }
    // The SynthDef's \bpm follows the patch's tempo (its Tempo control when off)
    tempoSync.set("Tempo Sync", true);
    reg(tempoSync, [this](){ sendAll(); });
    // the SynthDef's \ext: where the voices take their notes from, and the two user tables (their defaults: a major
    // scale and a minor chord; a sound that does not name them plays as before, since no stored Scale points at them)
    pitchSource.set("Incoming Pitches", 0, 0, 3);
    reg(pitchSource, [this](){ sendAll(); });
    dropdowns.set(pitchSource.getEscapedName(), {"Off", "Oscillators", "Resonators", "Both"});
    userScaleA.set("User Scale A", 2741, 1, 4095);
    reg(userScaleA, [this](){ sendAll(); });
    userScaleB.set("User Scale B", 137, 1, 4095);
    reg(userScaleB, [this](){ sendAll(); });
    // The effect stages' controls (the node's own: not in the generated list)
    setupEffects();
    {   // a SynthDef control named like one of them would share its key
        std::set<std::string> keys;
        for(const auto& c : controls)
            if(!keys.insert(c.key).second) ofLogError("polycombBetaBox") << "two controls share the key " << c.key;
    }

    snaps.setupParameters();
    for(auto* p : {&snaps.snapshotP, &snaps.morphAP, &snaps.morphBP, &snaps.morphCurveP, &snaps.morphSwitchP}) reg(*p, [](){});
    for(auto* p : {&snaps.morphP, &snaps.morphTimeP}) reg(*p, [](){});
    for(auto* p : {&snaps.morphBeatsP, &snaps.morphGlideP}) reg(*p, [](){});

    scModulation::Host h;
    h.node = this;
    h.voiceParamsChanged = [this](){ if(!restoring) sendAll(); };
    h.regF = [this](ofParameter<float>& p, std::function<void()> f){ reg(p, f); };
    h.regI = [this](ofParameter<int>& p, std::function<void()> f){ reg(p, f); };
    h.regB = [this](ofParameter<bool>& p, std::function<void()> f){ reg(p, f); };
    h.regV = [this](ofParameter<std::vector<float>>& p, std::function<void()> f){ reg(p, f); };
    h.control = [this](const std::string& k) -> ofAbstractParameter* { for(auto& c : controls) if(c.key == k && !scSnapshots::isOwnKey(k)) return c.param; return nullptr; };
    h.publishMenu = [this](const std::string& k){ controls.menu(k); };
    h.publishedUnderline = [this](const std::string& k){ controls.mark(k); };
    h.unpublish = [this](const std::string& k){ controls.unpublish(k); };
    h.publishedKeys = [this]() -> const std::vector<std::string>& { return controls.publishedKeys; };
    // one modulation voice per instrument voice: 24, whatever Voices is (the synth maps them onto the ones that sound)
    h.voices = [](){ return int(ModVoices); };
    mod.maxVoices = ModVoices;      // the LFO phase controls' ranges (Spread, Quantize, Modulo ...)
    mod.busWidth = ModVoices;       // every source and target bus 24 wide: \mpitch ... read 24 channels
    mod.unifiedLfoModels = true;    // the same LFO models and editor as PolyComb
    mod.defaultEnvSustain = 0.8f;
    // amount 1: what the SynthDef reads on the target's bus (its own units)
    mod.setup(h, {{"Pitch", 48, "st"}, {"Cut", 1, ""}, {"Pre Cut", 100, "st"}, {"Resonance", 1, ""}, {"Comb Mix", 1, ""},
                  {"Comb Pitch", 48, "st"}, {"Detune", 1, ""}, {"Vib A", 1, ""}, {"Level", 1, ""}, {"Amp", 1, ""}},
              true, true, true);
    for(int i = 1; i <= scModulation::MAX_LFOS; ++i)
        dropdowns.set("LFO" + ofToString(i) + "_Model", {"Off", "Classic", "Noise", "Random"});
    setupBuiltInRouting();
    // No sources and an empty matrix: the SynthDef has its own amp envelope
    mod.lfoCount = mod.envCount = mod.extCount = 0;
    {   // "Modulate with..." on these controls picks the SynthDef's own target
        const std::map<std::string, int> targets = {{"transpose", TPitch}, {"cut", TCut}, {"precut", TPreCut}, {"postres", TRes},
            {"combmix", TCombMix}, {"detune", TDetune}, {"viba", TVibA}, {"level", TLevel}};
        for(const auto& c : sound) { auto it = targets.find(c->sc); if(it != targets.end()) mod.targetOfKey[c->key()] = it->second; }
    }
    mod.changed = [this](){ if(!restoring) sendAll(); };
    initial = capture();

    scSnapshots::Host sh;
    sh.folder = "PolycombBetaBox"; sh.title = "PolycombBetaBox";
    sh.capture = [this](){ return capture(); };
    sh.apply = [this](const ofJson& a, const ofJson& b, float t, bool sw){ apply(a, b, t, sw); };
    sh.factory = [this](){ return factory(); };
    sh.bpm = [this](){ return bpm; };
    sh.paramMenu = [this](const std::string& k){ controls.mark(k); controls.menu(k); };
    sh.morphChanged = [this]() { sendAll(); };
    sh.morphBlocked = [this](const std::string& k) { return controls.driven(k); };
    snaps.setup(sh);
    requireSynthdefs();
}

// A slider's printf format from the data: one float conversion, or the plain one
inline std::string scPolycombBetaBox::sliderFormat(const std::string& fmt) {
    const size_t percent = fmt.find('%');
    if(percent == std::string::npos || fmt.find('%', percent + 1) != std::string::npos) return "%.3f";
    size_t q = percent + 1;
    while(q < fmt.size() && (std::isdigit((unsigned char)fmt[q]) || fmt[q] == '.' || fmt[q] == '-' || fmt[q] == '+')) ++q;
    return q < fmt.size() && (fmt[q] == 'f' || fmt[q] == 'g' || fmt[q] == 'e') ? fmt : std::string("%.3f");
}

// ── SynthDefs ────────────────────────────────────────────────────────────────

inline std::filesystem::path scPolycombBetaBox::synthdefFolder() const {
    return scSynthdefIndex::find("PolycombBetaBox2.scsyndef");   // one walk of the tree per process
}
// The build for a channel count, empty when it is not installed
inline std::string scPolycombBetaBox::synthdefFile(int channelCount) const {
    const auto folder = synthdefFolder();
    if(folder.empty()) return {};
    const auto file = folder / ("PolycombBetaBox" + ofToString(channelCount) + ".scsyndef");
    std::error_code error;
    return std::filesystem::exists(file, error) ? file.string() : std::string();
}
// Echo Model "PolyComb 1.7": PCEchoR<Channels> (Defaults/PolyComb), empty when not installed
inline std::string scPolycombBetaBox::echoSynthdefFile(int channelCount) const {
    const std::string name = "PCEchoR" + ofToString(channelCount) + ".scsyndef";
    const auto folder = scSynthdefIndex::find(name);
    return folder.empty() ? std::string() : (folder / name).string();
}
// The builds of this Channels count: the instrument and the PolyComb 1.7 echo
// (the other stages are MixerPro's folder: scLazyDefaults.h)
inline std::vector<std::string> scPolycombBetaBox::requiredSynthdefFiles() {
    std::vector<std::string> files;
    for(const auto& file : {synthdefFile(channels.get()), echoSynthdefFile(channels.get())})
        if(!file.empty()) files.push_back(file);
    return files;
}
// A new Channels count plays another build: asked for where only the used
// SynthDefs are loaded, and waited for before the synth is made again
inline bool scPolycombBetaBox::synthdefReady() {
    const auto files = requiredSynthdefFiles();
    if(files.empty()) return true;   // not installed: nothing to wait for (the server reports it)
    bool loading = false;
    for(auto* sm : servers) {
        if(!sm || !sm->loadsUsedOnly() || !states.count(sm->getServer())) continue;
        for(const auto& file : files)
            if(!sm->isSynthdefFileRequired(file)) { sm->requireSynthdefFile(file); synthdefAsked = true; }
        loading = loading || sm->areRequiredSynthdefsLoading();
    }
    if(synthdefAsked && loading) return false;
    synthdefAsked = false;
    return true;
}
inline void scPolycombBetaBox::requireSynthdefs() {
    try {
        // the instrument: the build of this Channels count (its folder unless only the used SynthDefs are loaded)
        const auto folder = synthdefFolder();
        if(folder.empty()) ofLogError("polycombBetaBox") << "PolycombBetaBox SynthDefs not found: compile synthdefs/Source/Special/polycombbetabox.scd";
        else for(auto* sm : servers) if(sm) {
            const auto file = synthdefFile(channels.get());
            if(sm->loadsUsedOnly() && !file.empty()) sm->requireSynthdefFile(file);
            else sm->requireSynthdefFolder(folder.string());
        }
        // the shared modulation (ModGate, ModLfo, ModEnv, ModRoute)
        auto modulation = scSynthdefIndex::find("ModLfo1.scsyndef");
        if(modulation.empty()) modulation = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / "synthdefs/Defaults/Modulation/CompiledSynthdefs/Modulation";
        if(!std::filesystem::exists(modulation / "ModLfo1.scsyndef")) ofLogError("polycombBetaBox") << "Compile synthdefs/Defaults/Modulation first";
        else for(auto* sm : servers) if(sm) sm->requireSynthdefFolder(modulation.string());
        // the effect stages: MixerPro's inserts (mixerProComp, mixerProEQ, mixerProEcho, mixerProRvb)
        auto inserts = scSynthdefIndex::find("mixerProComp2.scsyndef");
        if(inserts.empty()) inserts = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / "synthdefs/Defaults/MixerPro/CompiledSynthdefs/mixerpro";
        if(!std::filesystem::exists(inserts / "mixerProComp2.scsyndef")) ofLogError("polycombBetaBox") << "Compile synthdefs/Defaults/MixerPro first";
        else for(auto* sm : servers) if(sm) sm->requireSynthdefFolder(inserts.string());
        // Echo Model "PolyComb 1.7": PCEchoR of this Channels count (its folder,
        // Defaults/PolyComb, unless only the used SynthDefs are loaded)
        const auto echo = echoSynthdefFile(channels.get());
        if(echo.empty()) ofLogError("polycombBetaBox") << "PCEchoR SynthDefs not found: compile synthdefs/Defaults/PolyComb (Echo Model PolyComb 1.7 stays dry until then)";
        else for(auto* sm : servers) if(sm) sm->requireSynthdefFile(echo);
    } catch(const std::exception& e) { ofLogError("polycombBetaBox") << e.what(); }
}

// ── Notes ────────────────────────────────────────────────────────────────────
// One note: the first Gate and Pitch values. The synth's own \gate opens over
// 0.5 (polycombbetabox.scd), so it gets 1 for any positive level and ModGate24
// gets the level itself on every modulation voice: the note's velocity reaches
// the sound through the modulation (Velocity -> Level, an envelope's velocity
// tracking). A live note is one bundle, so the three controls share a
// scheduled note's timetag.
// A Gate / Pitch cable: the synth's \gate and \pitch are control-rate, so the
// cable is mapped onto them (/n_mapan) and read once per block.
inline void scPolycombBetaBox::sendNotes(ofxSCServer* server, State& st, unsigned fields) {
    if(!st.gate || !st.synth) return;
    auto now = scheduled.inEffectNow();   // not a scheduled send: the notes as they stand now
    // Incoming Pitches: several notes can be held (one gate each): the instrument's one gate is open while any is
    float level = scGateVoices::at(gate.get(), 0, 0.0f);
    if(pitchSource.get() != 0) for(float g : gate.get()) level = std::max(level, g);
    const float note = scGateVoices::at(pitch.get(), 0, 60.0f);
    const float open = level > 0.0f ? 1.0f : 0.0f;
    const std::vector<float> levels(ModVoices, level);   // every modulation voice the one gate
    if(!(fields & NoteRouting) && st.gate->isCreated() && st.synth->isCreated()) {
        ofxOscBundle bundle;
        if(fields & NotePitch) bundle.addMessage(scGateVoices::setn(st.synth, "pitch", {note}));
        if(fields & (NotePitch | NoteGate)) {
            if(pitchSource.get() != 0) {   // every voice's own note (the keys held now), with the same timetag
                const auto ext = extValues();
                bundle.addMessage(scGateVoices::setn(st.synth, "ext", ext));
                st.extFor = st.synth; st.extSent = ext;
            }
        }
        if(fields & NoteGate) {
            bundle.addMessage(scGateVoices::setn(st.synth, "gate", {open}));
            bundle.addMessage(scGateVoices::setn(st.gate, "gate", levels));
        }
        server->sendBundle(bundle);
        return;
    }
    // before the synths exist, or with the routing: through ofxSCSynth (kept as creation arguments)
    if(fields & NoteGate) {
        st.gate->set("gate", levels);
        st.synth->set("gate", std::vector<float>{open});
    }
    if(fields & NotePitch) st.synth->set("pitch", std::vector<float>{note});
    if(fields & (NotePitch | NoteGate)) {
        if(pitchSource.get() != 0) { st.extSent = extValues(); st.extFor = st.synth; st.synth->set("ext", st.extSent); }
    }
    if(fields & NoteRouting) {
        const int gateBus = gateIn.bus(server), pitchBus = pitchIn.bus(server);
        const int velBus = mod.sourceBus(server, scModulation::SRC_VEL), rndBus = mod.sourceBus(server, scModulation::SRC_RND);
        // ModGate24: what scGateVoices::sendRouting sends, but the one gate cable goes to every voice (mapGateCable)
        st.gate->set("velocity", std::vector<float>(ModVoices, 1.0f));   // Gate carries note velocity
        st.gate->set("out", st.gates->index);
        st.gate->set("vel", velBus);
        st.gate->set("rnd", rndBus);
        st.gate->set("drone", 0.0f);
        st.gate->set("vel_sel", 0.0f);
        if(gateBus < 0 || st.gate->isCreationRequested()) mapGateCable(server, st);
        else st.gate->set("gate_sel", 0.0f);   // mapped once /s_new has gone (createSynth)
        // -1 unmaps (the control's own value again), but only once /s_new has gone:
        // as a creation argument a mapping is written "a<bus>", and scsynth reads "a-1" as bus 0
        auto cable = [&](const char* name, int bus) {
            if(bus >= 0 || st.synth->isCreationRequested()) st.synth->mapan(name, bus, 1);
        };
        cable("gate", gateBus);
        cable("pitch", pitchBus);
    }
}

// The gate cable into ModGate24: every voice's \gate_ar element mapped to the
// cable's first channel ("/n_set gate_ar [a<bus> ...]": scsynth maps an
// array's elements one by one, where /n_mapan would take the next buses), and
// \gate_sel with it. Only once /s_new has gone: createSynth calls it again
// after creating ModGate. No cable: \gate_sel 0 (the Oceanode values).
inline void scPolycombBetaBox::mapGateCable(ofxSCServer* server, State& st) {
    if(!st.gate) return;
    const int bus = gateIn.bus(server);
    if(bus < 0) { st.gate->set("gate_sel", 0.0f); return; }
    if(!st.gate->isCreationRequested()) return;
    ofxOscMessage m;
    m.setAddress("/n_set"); m.addIntArg(st.gate->nodeID); m.addStringArg("gate_ar");
    m.addCharArg('[');                       // (ofxOsc writes the '[' ']' char args as an OSC array)
    for(int i = 0; i < ModVoices; ++i) m.addStringArg("a" + ofToString(bus));
    m.addCharArg(']');
    m.addStringArg("gate_sel"); m.addFloatArg(1.0f);   // with it (ofxSCSynth would hold it back until /n_go) ...
    server->sendMsg(m);
    st.gate->set("gate_sel", 1.0f);          // ... and through it, so a value it holds for /n_go is this one
}

// ── Sound ────────────────────────────────────────────────────────────────────

inline void scPolycombBetaBox::sendSound(ofxSCServer* server, State& st) {
    if(!st.created || !st.synth) return;
    static const char* const targetControls[NUM_TARGETS] = {"mpitch", "mcut", "mprecut", "mres", "mmix", "mcombpitch", "mdetune", "mviba", "mlevel", "mamp"};
    scSynthControlBatch batch(st.synth, server, &st.sent);   // only what changed
    for(const auto& c : sound) {
        float v = c->value();
        // the SynthDef has no master: Master scales its Level
        if(c->sc == "level") v *= master.get();
        // Tempo Sync: the patch's tempo, in the control's own range
        else if(c->sc == "bpm" && tempoSync.get() && !c->discrete) v = ofClamp(bpm, c->f.getMin(), c->f.getMax());
        batch.set(c->sc, v);
    }
    batch.set("modon", 2.0f);   // each voice reads its own channel of the 24 (the .scd's modulation inputs)
    for(int t = 0; t < NUM_TARGETS; ++t) batch.set(targetControls[t], mod.targetBus(server, t));
    batch.send();
    const auto ext = extValues();
    if(st.extFor != st.synth || st.extSent != ext) { st.extFor = st.synth; st.extSent = ext; st.synth->set("ext", ext); }
}
// \ext (the .scd's PITCH block): [0] Incoming Pitches, [1] User A's size and [2..13] its notes, [14] / [15..26] User B's,
// [27..50] each voice's incoming pitch (the Pitch values in turn; 60 while Incoming Pitches is off)
inline std::vector<float> scPolycombBetaBox::extValues() const {
    std::vector<float> e(51, 0.0f);
    e[0] = float(pitchSource.get());
    auto table = [&](int mask, int at) {
        int n = 0;
        for(int k = 0; k < 12; ++k) if((mask >> k) & 1) e[at + 1 + n++] = float(k);
        e[at] = float(std::max(1, n));
    };
    table(userScaleA.get(), 1);
    table(userScaleB.get(), 14);
    // the notes shared out over the voices: with a gate per note (keyboard, piano roll) the ones held, and after
    // the last release the ones that were; else every Pitch value
    std::vector<float> notes = pitch.get();
    const auto& gates = gate.get();
    if(gates.size() > 1 && gates.size() == notes.size()) {
        std::vector<float> held;
        for(size_t i = 0; i < notes.size(); ++i) if(gates[i] > 0.0f) held.push_back(notes[i]);
        if(!held.empty()) heldNotes = held;
        if(!heldNotes.empty()) notes = heldNotes;
    }
    for(int v = 0; v < 24; ++v) e[27 + v] = pitchSource.get() != 0 && !notes.empty() ? notes[v % notes.size()] : 60.0f;
    return e;
}
// An effect control alone: only the stages go out
inline void scPolycombBetaBox::flushSound() {
    if(!soundDirty) {
        if(!stagesDirty) return;
        stagesDirty = false;
        for(auto& [s, st] : states) if(st.created) updateStages(s, st);
        return;
    }
    soundDirty = stagesDirty = false;
    auto now = scheduled.inEffectNow();
    for(auto& [s, st] : states) { sendSound(s, st); updateStages(s, st); }
}

// ── Server ───────────────────────────────────────────────────────────────────

inline void scPolycombBetaBox::createSynth(ofxSCServer* server) {
    auto it = states.find(server); if(it == states.end() || !it->second.root) return;
    auto& st = it->second;
    createRoot(server, st);   // the root in place and its part groups (shared/scRootedBox.h)
    st.gates = new ofxSCBus(RATE_AUDIO, ModVoices, server);
    if(!scLive::bus(server, st.gates)) { release(server, st); return; }
    scLive::ensureBus(server, st.meter, RATE_CONTROL, 1);   // none left: no meter
    st.builtChannels = channels.get();
    st.created = true;
    // the modulation first: its target buses are what the synth is told to read
    mod.create(server, st.groups[SlSrc]->nodeID, st.groups[SlRoute]->nodeID, st.gates->index);
    st.gate = new ofxSCSynth("ModGate" + ofToString(int(ModVoices)), server);
    st.synth = new ofxSCSynth("PolycombBetaBox" + ofToString(st.builtChannels), server);
    // everything as creation arguments: the SynthDef's own defaults are an open gate on bus 0
    sendNotes(server, st); sendSound(server, st);
    updateStages(server, st);   // the stages that are on, and the route through them
    st.gate->createAndRun(1, st.groups[SlGate]->nodeID, true);
    mapGateCable(server, st);   // (ModGate24: a gate cable goes to every voice once the synth is on its way)
    st.synth->createAndRun(1, st.groups[SlVoice]->nodeID, true);
    if(!runsOn(server)) st.root->run(false);
}
inline void scPolycombBetaBox::release(ofxSCServer* server, State& st) {
    if(st.created && st.root) st.root->free();
    if(st.created) mod.free(server, false);
    for(auto& f : st.fx) {
        delete f.synth; f.synth = nullptr; scLive::dropBus(server, f.in);
        f.running = false; f.offAt = -1.0f; f.sent.clear(); f.def.clear();
    }
    delete st.gate; st.gate = nullptr;
    delete st.synth; st.synth = nullptr; st.sent.clear();
    for(auto*& g : st.groups) { delete g; g = nullptr; }
    delete st.root; st.root = nullptr; st.created = false;
    scLive::dropBus(server, st.gates); scLive::dropBus(server, st.meter);
}
inline void scPolycombBetaBox::rebuild() {
    structureDirty = false;
    rebuildInPlace();   // in the old root's place (shared/scRootedBox.h)
}
inline void scPolycombBetaBox::setInputBus(ofxSCServer* s, scNode* node, int bus) {
    auto& st = states[s];
    if(gateIn.take(s, node, bus) | pitchIn.take(s, node, bus)) sendNotes(s, st);
}
inline void scPolycombBetaBox::resetInputBusses(ofxSCServer* s, int) { gateIn.reset(s); pitchIn.reset(s); sendNotes(s, states[s]); }
// Tempo: the shared LFOs / envelopes in beats, the SynthDef's \bpm while
// Tempo Sync is on, and the echo's delay while it is in beats (Echo Sync)
inline void scPolycombBetaBox::setBpm(float v) {
    const float b = std::max(1.0f, v);
    if(b == bpm) return;
    bpm = b; mod.setBpm(bpm);
    if(tempoSync.get()) sendAll();
    if(echoBeats.get()) stagesDirty = true;
}
inline void scPolycombBetaBox::resendParametersForNRT() {
    for(auto& [s, st] : states) {
        st.sent.clear();
        for(auto& f : st.fx) f.sent.clear();
        sendNotes(s, st);
    }
    mod.resend(); sendAll(); flushSound();
}
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
inline bool scPolycombBetaBox::getTimelineInstrument(ofxOceanodeTimelineInstrument& out) {
    if(!gateIn.handle || !pitchIn.handle) return false;
    out.gate = gateIn.handle.get(); out.pitch = pitchIn.handle.get(); out.velocity = nullptr; out.voices = pitchSource.get() != 0 ? IncomingVoices : 1;
    return true;
}
#endif

inline void scPolycombBetaBox::update(ofEventArgs&) {
    timeline.update(); snaps.update();
    {   // the snapshot names, to a published Snapshot / Morph A / B dropdown
        const auto& names = snaps.slotNames();
        for(const auto& k : snaps.slotKeys()) dropdowns.set(k, names, controls.published.count(k) ? controls.published[k] : nullptr);
    }
    if(structureDirty) {
        // (a graph rebuild may already have made the synth at the new Channels count)
        bool differs = false;
        for(auto& [server, st] : states) differs = differs || (st.created && st.builtChannels != channels.get());
        if(!differs) structureDirty = false;
        else if(synthdefReady()) rebuild();
    }
    mod.showing = show.get(); mod.update();
    flushSound();
    serviceStages();
}

// ── Snapshots and presets ────────────────────────────────────────────────────

inline ofJson scPolycombBetaBox::blend(const ofJson& a, const ofJson& b, float t, bool sw, bool discrete) {
    if(!discrete && a.is_number() && b.is_number()) return ofLerp(a.get<float>(), b.get<float>(), t);
    if(!discrete && a.is_array() && b.is_array() && !a.empty() && !b.empty()) {
        ofJson out = ofJson::array();
        for(size_t i = 0; i < std::max(a.size(), b.size()); ++i) out.push_back(blend(a[i % a.size()], b[i % b.size()], t, sw, false));
        return out;
    }
    return sw ? b : a;
}
inline ofJson scPolycombBetaBox::capture() const {
    ofJson j = ofJson::object();
    for(const auto& c : controls) if(!scSnapshots::isOwnKey(c.key)) j[c.key] = c.save();
    mod.patchBases(j); mod.save(j, "polycombBetaMod"); return j;
}
// A bank file's sound may hold only what differs from the defaults (tools/
// polycombbeta/bank.py). The controls fall back to `initial` one by one in
// apply(); the modulation state loads only the keys it finds, so a sound
// without them gets the defaults' here (no sources, an empty matrix) instead
// of keeping the last sound's LFOs and routes.
inline const ofJson& scPolycombBetaBox::complete(const ofJson& saved, ofJson& scratch) const {
    if(!saved.is_object() || saved.contains("polycombBetaModMatrix")) return saved;
    scratch = saved;
    for(auto it = initial.begin(); it != initial.end(); ++it)
        if(it.key().rfind("polycombBetaMod", 0) == 0 && !scratch.contains(it.key())) scratch[it.key()] = it.value();
    return scratch;
}
inline void scPolycombBetaBox::apply(const ofJson& aSaved, const ofJson& bSaved, float t, bool sw) {
    ofJson aScratch, bScratch;
    const ofJson& a = complete(aSaved, aScratch);
    const ofJson& b = complete(bSaved, bScratch);
    restoring = true;
    for(const auto& c : controls) if(!scSnapshots::isOwnKey(c.key) && !controls.driven(c.key)) {
        auto value = [&](const ofJson& state) -> ofJson {
            if(state.contains(c.key)) return state[c.key];
            return initial.contains(c.key) ? initial[c.key] : c.save();
        };
        c.load(blend(value(a), value(b), t, sw, c.discrete));
    }
    mod.loadMorph(a, b, t, sw, "polycombBetaMod", [this](const std::string& key){ return controls.driven(key); });
    mod.afterLoad();
    mod.refresh();
    restoring = false; sendAll();
}
// "Init": the SynthDef's defaults. The ensemble's presets come as bank files
// (nodeSnapshots/PolycombBetaBox/banks, tools/polycombbeta/BANKS.md).
inline std::vector<ofJson> scPolycombBetaBox::factory() const {
    ofJson j = initial; j["name"] = "Init";
    return {j};
}
inline void scPolycombBetaBox::presetSave(ofJson& j) {
    mod.saveLfoOutputs(j);
    j["polycombBetaBox"] = capture();
    // Snapshot controls belong in a patch, but never inside a sound snapshot.
    for(const auto& c : controls) if(scSnapshots::isOwnKey(c.key)) j["polycombBetaBox"][c.key] = c.save();
    controls.savePublished(j, "polycombBetaBoxPublished"); timeline.save(j, "polycombBetaBoxTimeline");
}
inline void scPolycombBetaBox::loadBeforeConnections(ofJson& j) {
    mod.loadLfoOutputs(j);
    controls.loadPublished(j, "polycombBetaBoxPublished"); timeline.load(j, "polycombBetaBoxTimeline");
}
inline void scPolycombBetaBox::presetRecallAfterSettingParameters(ofJson& j) {
    if(!j.contains("polycombBetaBox")) return;
    auto state = j["polycombBetaBox"];
    apply(state, state, 1, true);
    restoring = true;
    for(const auto& c : controls) if(scSnapshots::isOwnKey(c.key) && state.contains(c.key)) c.load(state[c.key]);
    restoring = false;
}

// ── MacroMixer: a saved sound blends on the running synth ────────────────────

inline ofxOceanodeNodeModel::MorphHint scPolycombBetaBox::morphHint(const ofxOceanodeAbstractParameter& p) const {
    const std::string key = p.getEscapedName();
    if(key == channels.getEscapedName()) return MorphHint::Structural;
    // the window; a published control blends with the rest of the sound
    if(key == show.getEscapedName() || controls.published.count(key)) return MorphHint::Skip;
    return MorphHint::Interpolate;
}
inline bool scPolycombBetaBox::morphCheck(const ofJson& target, std::string& reason) const {
    if(target.contains("polycombBetaBox") && target["polycombBetaBox"].is_object()) return true;
    reason = "no saved polycombBetaBox sound";
    return false;
}
// capture()'s format: the saved state without the snapshot controls
inline ofJson scPolycombBetaBox::snapshotOf(const ofJson& j) const {
    ofJson s = j.value("polycombBetaBox", ofJson::object());
    for(const auto& c : controls) if(scSnapshots::isOwnKey(c.key)) s.erase(c.key);
    return s;
}
inline bool scPolycombBetaBox::morphBegin(const ofJson& target, std::string& reason) {
    return morphCheck(target, reason) && macroMorph.begin(snaps, snapshotOf(target), reason);
}

#include "scPolycombBetaBoxFx.inl"
#include "scPolycombBetaBoxWindow.inl"
