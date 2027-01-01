#pragma once
//
//  scPolycombBetaBox.h
//  ofxOceanodeSuperCollider
//
//  polycombBetaBox: the Reaktor ensemble PolyComb 10 as a Box synth: up to
//  24 saws and resonators on a scale, played by ONE note, each voice at its
//  own place on the outputs. The sound is the voice chain of synthdefs/
//  Source/Special/polycombbetabox.scd, played as one synth per voice
//  (synthdefs/Defaults/PolycombBetaBox/polycombBetaParts.scd), in the voice
//  group (SlVoice), in this order:
//
//      PolycombBetaShared        once: MONO LFOs, envelopes, clocks, the draws
//                                for all voices, Global Pitch, and all that is
//                                the same for every voice -> \sbus
//      PolycombBetaVoice<Ch> x V one per sounding voice (\vi), -> \vbus
//      PolycombBetaOut<Ch>       \vbus + SubOSC, x amp envelope, 8 Hz HP -> out
//
//  Only the Voices that sound are made (Voices adds or frees voice synths, the
//  others go on), and only the resonator circuit that is heard runs: a sound
//  costs what its voices cost. Every control, Gate / Pitch and their cables go
//  to the voice group (all three kinds read them); a voice made later gets
//  them as creation arguments (State::full). Around them the Boxes' shared
//  parts, under one root group per server:
//
//      ModGate24 (the note's gate, the same for every voice) -> modulation
//      sources (LFOs, envelopes) -> Delta (PolycombBetaDelta, while routed) ->
//      the routes -> the voice synths, which read one bus per target (\mpitch
//      \mcut ... \mpostcut \moscpitch ...), 24 channels: one per voice (\modon 2)
//
//  The ensemble's own modulators (POLY LFO 1 / 2, MONO LFO 1 / 2) are ordinary
//  LFOs of the shared modulation since 2026-12-25 (scModulation ensembleLfos:
//  ModLfoXE), their destinations ordinary matrix targets (Post Cut, Osc Pitch,
//  FM Depth, Osc Level, Pre Level, Comb Wet, Comb Color, Saturator, PWM, Ring
//  Mod, Transpose, Interval, Sub Level, LFO 1 / 2 AM Phase) and an LFO "share"
//  a Down route. An older sound's LFO settings become them when it loads
//  (migrateLfos; the banks: tools/polycombbeta/lfobanks.py, the same rules).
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
//  Engine (the window's chip): the ensemble's voice (PolyComb) or PolycombBox's
//  (SuperSaw / White / Dust sources, its FM index, Classic / 1.7 filters,
//  Classic comb saturator, sine shaper, tremolo, fixed equal-power spread,
//  pitch motion), each a SynthDef switch at its stage. With PolycombBox's
//  engine the shared modulation runs as many voices as sound and voice V reads
//  channel V - 1 (\modon 3), as PolycombBox does. Drone holds the gate open
//  (any preset).
//
//  Not in this version: Global Pitch following, Extra Voices pool, Pulse, and
//  voices pausing themselves when silent (the root group still pauses with a
//  muted strip).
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
#include "../polyComb/scPitchMapView.h"   // PolycombBox's pitch-map views (the Pitch tab)
#include "../chordBox/scChordBoxEngine.h" // the global scale / chord bank's file format (parsePitchClassFile)
#include "../../../serverManager.h"
#include "../../../timing/scScheduledInputs.h"
#include "../../../ui/scTimelineMenu.h"
#include "../../../ui/scDropdowns.h"
#include "../../../ui/scEQEditor.h"
#include "../../../ui/scEnvelopeCurve.h"
#include "../../../audio/scSynthControlBatch.h"
#include "../../../audio/scSynthStartup.h"
#include "../../../audio/scLive.h"
#include "../../../audio/scFxRouting.h"
#include "../../../integration/scAssistantControls.h"
#include "scPolycombBetaBoxData.h"
#include "scPolycombBetaPitch.h"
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
    enum Target { TPitch, TCut, TPreCut, TRes, TCombMix, TCombPitch, TDetune, TVibA, TLevel, TAmp,
                  TFm, TPan, TTremDepth, TTremRate,     // (PolycombBox's engine: read from \mbox, contiguous)
                  // the ensemble's LFO destinations (2026-12-25): \mpostcut ... (the shared synth reads the first voice of
                  // Transpose, Interval, Sub Level); LFO 1 / 2 AM Phase: read by those LFOs (scModulation amPhaseTarget)
                  TPostCut, TOscPitch, TFmDepth, TOscLevel, TPreLevel, TCombWet, TCombColor, TSat, TPwm, TRing,
                  TTranspose, TInterval, TSubLevel, TAm1, TAm2,
                  NUM_TARGETS };
    static constexpr int OldTargets = 14;   // a matrix saved before 2026-12-25
    // A SynthDef control (scPolycombBetaBoxData.h): a slider, or a named
    // choice (an int, so the window draws a combo and the node a dropdown)
    struct SoundControl {
        ofParameter<float> f;
        ofParameter<int> i;
        bool discrete = false, log = false;
        float def = 0.0f;         // the SynthDef's default (a character chip switched off goes back to it)
        bool node = false;        // the node's own (the pitch map's older controls): sent inside the pitch arrays, not by name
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
        ofxSCSynth* shared = nullptr;        // PolycombBetaShared (first in the voice group)
        std::vector<ofxSCSynth*> voices;     // PolycombBetaVoice<Channels>, voice 1 .. (as many as sound)
        ofxSCSynth* outSynth = nullptr;      // PolycombBetaOut<Channels> (last)
        ofxSCSynth* delta = nullptr;         // PolycombBetaDelta: the source "Delta", only while routed (head of the route group)
        ofxSCSynth* voiceEnv = nullptr;      // PolycombBetaVoiceEnv: Voice Gates' per-voice envelopes, only while on (after the shared synth)
        scSynthControlBatch::Cache deltaSent;
        scSynthControlBatch::Cache sent;     // what the voice group was last sent (cleared with it)
        scSynthControlBatch::Cache full;     // every control the voice group holds now: a synth made later starts with them
        int gateMap = -1, pitchMap = -1;     // the Gate / Pitch cables mapped on the voice group (-1: none)
        ofxSCBus* gates = nullptr;           // audio, ModVoices: the gate the envelopes follow
        ofxSCBus* meter = nullptr;           // control, 1: the compressor's gain reduction (the window)
        ofxSCBus* shareBus = nullptr;        // control, SharedBusChannels: the shared synth's values for the others
        ofxSCBus* voiceBus = nullptr;        // audio, Channels: the voices' sum, read by the out synth
        int out = -1, builtChannels = 0;
        bool created = false;
        int followSent = -1;                 // the held set (followSerial) this server's follow arrays were sent for
        float gateLevelSent = -1.0f;         // \gatelevel the notes were last sent for
        int followOnSent = -1;               // whether a set followed the held notes when the notes were last sent
    };

    std::vector<serverManager*> servers;
    std::map<ofxSCServer*, State> states;
    ofParameter<bool> show, tempoSync;
    // Drone: the gate held open (synth and modulation). Engine: 0 the ensemble's voice, 1 PolycombBox's (the chip sets
    // the SynthDef's stage switches; the switches are what is sent). Mod Voices: 0 the 24 modulation voices spread over
    // the voices that sound (\modon 2), 1 one per sounding voice (\modon 3, PolycombBox).
    ofParameter<bool> drone;
    ofParameter<int> engine, modVoices;
    int modVoicesBuilt = -1;               // the modulation's voice count the servers run
    int modVoiceCount() const;
    void setEngine(int e);                 // the stage switches of an engine (the chip)
    bool engineKeyShown(const std::string& key);   // the Sound tab: a PolycombBox stage's controls only when used
    // The pitch map (scPolycombBetaPitch.h): one parameter per map setting (fields(); the Custom lists: vectorFields()),
    // saved in the snapshots with "Pitch_Map_Version" 2 (the single law). Its Notes "Incoming pitches" makes a set's voices
    // play the notes held on the Pitch input.
    struct MapParam { ofParameter<float> f; ofParameter<int> i; ofParameter<bool> b; ofParameter<std::vector<float>> v; int kind = 0; std::string key; };
    enum { MapVector = 3 };                // MapParam::kind of a Custom list (the others: pcbPitch::FieldKind)
    std::vector<std::unique_ptr<MapParam>> mapParams;
    std::map<std::string, MapParam*> mapByKey;
    pcbPitch::Map mapDefaults;             // what the older controls' defaults make: a sound without map keys
    pcbPitchV1::Map mapDefaultsV1;         // the same as a version-1 map (what a version-1 sound's missing keys were)
    std::vector<std::pair<std::string, std::pair<std::string, float>>> legacyKeys;   // an older sound's pitch keys: key -> (SynthDef name, default)
    float mapValue(const std::string& key) const;
    void setMapValue(const std::string& key, float v);
    std::vector<float> mapVector(const std::string& key) const;
    void setMapVector(const std::string& key, const std::vector<float>& v);
    int playedNotes() const;               // \ext[0]: 1 the oscillators, 2 the resonators play the held notes
    void migrateSaved(ofJson& j) const;    // a sound saved before the single law -> its map settings (in place)
    // A sound saved before 2026-12-25 (no "LFO_Version" 2): the ensemble's LFO settings and amounts (legacyLfo keys) ->
    // shared modulation LFOs and routes (in place; tools/polycombbeta/lfobanks.py runs the same rules on bank files)
    void migrateLfos(ofJson& j) const;
    std::map<std::string, std::pair<std::string, float>> legacyLfo;   // SynthDef name -> (an older sound's key, default)
    ofJson initSound;                      // "Init" and a new node: the SynthDef's defaults with the ensemble's default LFOs
    // Delta (a source: how much two LFOs moved): which LFOs (1 .., 0 none)
    ofParameter<int> deltaA, deltaB;
    void updateDelta(ofxSCServer*, State&);
    float lastNote = -1.0f;                // a new pitch restarts the LFOs in trigger mode Restart (mod.retrigger)
    // The global scale / chord bank (Supercollider/Pitchclass scales.txt, chords.txt: the files ChordBox and PolycombBox
    // read): the Scale menus' "Scale: ..." / "Chord: ..." entries, so what is added to the files shows up here. Read when
    // the node is made, and again when a Scale menu opens after a file changed (no file access per frame). A table picked
    // from it is saved as its notes (the map's _Bank field, Scale = BANK_TABLE) and, for its label, the entry's name
    // ("Pitch_Table_Names"): editing the files never changes a saved sound; a table no longer in them still plays.
    struct BankEntry { std::string name; std::vector<float> notes; int bits = 0; };   // name: "Scale: minPent", "Chord: m9"
    std::vector<BankEntry> scaleBank, chordBank;
    std::filesystem::file_time_type bankStamp[2]{};
    bool bankRead = false;
    std::map<std::string, std::string> tableNames;   // a table (its key prefix: Osc_Map_, Pitch_Step_2_ ...) -> the entry picked
    static const std::vector<std::string>& tablePrefixes();
    static const std::vector<std::string>& legacyScaleNames();
    void loadPitchBank(bool force = false);
    std::string bankLabel(const std::string& prefix) const;    // the table's bank notes as the bank names them
    std::string tableLabel(const std::string& prefix) const;   // what its Scale menu shows
    void syncScaleDropdowns();
    void pickBankEntry(const std::string& prefix, const BankEntry& e);
    void tableCombo(const std::string& prefix, const char* label, float w);   // (scPolycombBetaBoxWindow.inl)
    enum { IncomingVoices = 12 };          // keys held at once while a set plays the incoming pitches (keyboard, timeline)
    mutable std::vector<float> heldNotes;  // the notes laid over the voices: re-laid when a note starts, kept through releases
    mutable std::vector<float> lastGates, lastPitches;   // the Gate / Pitch vectors heldNotes was last checked against
    // PolycombBox's ways with notes (2026-12-26). Follow Input (a map's Osc/Comb_Map_Follow_Input): the held notes (open gates'
    // pitches, sorted, each once; kept through releases) make the following set's scale, and the lowest is the played note.
    // Voice Gates (\voicegates): every voice its own lane of Gate / Pitch (PolycombBox's voices), its own envelope
    // (PolycombBetaVoiceEnv). Gate Level (\gatelevel): the gate's level reaches the synth (its \gate), not just 1.
    std::vector<float> followNotes;
    int followSerial = 0;                                 // counts the held sets (a server compares it with its followSent)
    std::vector<int> laneSrc, laneOct, laneHeld;          // Voice Gates + Extra Voices "Octave up": PolycombBox's expansion
    pcbPitch::VoicePool voicePool;                        // Voice Gates + Voice Pool (Pitch_Voice_Pool): notes to free voices, tails kept
    float soundSc(const std::string& sc) const;           // a sound control's value by its SynthDef name (const)
    bool followsInput() const;                            // a set follows the held notes (scale steps)
    bool updateFollowNotes();                             // the held notes now; true when they changed
    float playedNote() const;                             // the note sent as \pitch: the first Pitch value, or the lowest held one
    void voiceLanes(std::vector<float>& notes, std::vector<float>& levels);   // Voice Gates: each voice's note and gate level
    void updateVoiceEnv(ofxSCServer*, State&);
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
    // the shared synth's bus (polycombBetaParts.scd): its values for the others (ShareOut / ShareIn: this block's and the
    // block before's) and, from channel 512, the user tables, the voices' places and played notes
    enum { SharedBusChannels = 1024 };
    // A control change for the voice group: /n_setn of what changed since its last send, and kept in State::full
    struct GroupSend {
        ofxSCServer* server; State& st; ofxOscMessage message; bool pending = false; size_t bytes = 32;
        GroupSend(ofxSCServer* s, State& state) : server(s), st(state) { reset(); }
        void reset() { message.clear(); message.setAddress("/n_setn"); message.addIntArg(st.groups[SlVoice]->nodeID); bytes = 32; }
        // (One value: compared in place, a vector made only when it changed.)
        void set(const std::string& name, float v) {
            auto& full = st.full[name];
            if(full.size() == 1) full[0] = v; else full.assign(1, v);
            const auto it = st.sent.find(name);
            if(it != st.sent.end() && it->second.size() == 1 && it->second[0] == v) return;
            set(name, std::vector<float>{v});
        }
        void set(const std::string& name, const std::vector<float>& v) {
            if(v.empty()) return;
            st.full[name] = v;
            auto it = st.sent.find(name);
            if(it != st.sent.end() && it->second == v) return;
            st.sent[name] = v;
            const size_t b = ((name.size() + 4) & ~size_t(3)) + 12 + v.size() * 5;
            if(pending && bytes + b > 4096) send();     // (a vector is never split)
            bytes += b;
            message.addStringArg(name); message.addIntArg(int(v.size()));
            for(float x : v) message.addFloatArg(x);
            pending = true;
        }
        void send() { if(pending) server->sendMsg(message); pending = false; reset(); }
    };
    int soundVoices() const;                                 // the voices that sound (the SynthDef's Voices, rounded)
    void creationArguments(ofxSCSynth*, const State&) const;  // every control the voice group holds, and its cables
    void syncVoices(ofxSCServer*, State&);                   // as many voice synths as sound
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
    std::string synthdefFile(const std::string& name) const;
    std::vector<std::string> soundSynthdefFiles(int channelCount) const;
    std::string echoSynthdefFile(int channelCount) const;
    bool synthdefReady();
    void requireSynthdefs();
    ofJson capture() const;
    const ofJson& complete(const ofJson& saved, ofJson& scratch) const;
    bool foldSaved(ofJson& j, bool test) const;      // the pitch map's fold-aways (pcbPitch::foldKeyStart) on a saved sound
    void apply(const ofJson&, const ofJson&, float, bool);
    std::vector<ofJson> factory() const;
    ofJson snapshotOf(const ofJson& saved) const;   // a saved patch as a snapshot
    static ofJson blend(const ofJson& a, const ofJson& b, float t, bool sw, bool discrete);
    static std::string sliderFormat(const std::string& fmt);
    // the window
    void drawWindow();
    void drawHeader();
    void drawEngineChip();
    void drawBankChooser(float w);
    // the designed tabs (scPolycombBetaBoxWindow.inl): columns of sections, each with an optional display
    enum Graphic { GNone, GOsc, GPre, GPost, GComb, GAmpEnv, GPostEnv, GVoices, GLfo1, GLfo2, GMono1, GMono2, GOscMap, GCombMap, GOscNotes, GCombNotes, GOscSeq, GCombSeq };
    struct LayoutSection { const char* title; int graphic; ImU32 color; std::vector<const char*> keys; };
    using LayoutColumn = std::vector<LayoutSection>;
    static const std::vector<LayoutColumn>& layoutOf(int tab);
    std::map<std::string, SoundControl*> soundByKey, soundBySc;
    SoundControl* soundControl(const std::string& key);
    float soundValue(const std::string& key, float fallback);
    void drawLayout(int tab, float w);
    void drawSource2(float w);             // the oscillator's "+ Source 2" / its row (Sound tab)
    void drawGraphic(int graphic, float w, ImU32 color);
    void drawLegacyTab(float w);
    void drawCharacter(float w);           // the Sound tab's character chips: the older ensembles' stages a sound uses
    bool pitchKeyUsed(const std::string& key);
    // the Pitch tab (scPolycombBetaBoxWindow.inl): PolycombBox's map columns over the pitch map
    void drawPitchTab(float w);
    void drawMapCard(int set, float w);
    void drawHarmonySteps(float w);
    // the map cards' motion (2026-12-26, the "Harmony and Motion" design): the notes with where they can move, knobs
    void drawNotesView(int set, float w, float h, ImU32 color);
    void drawMotionKnobs(int set, float w, ImU32 color);
    bool knob(const char* id, const char* label, float value, float lo, float hi, const std::string& text, bool lit, ImU32 color,
              const std::function<void(float)>& set, const std::string& menuKey, const char* tip, bool log = false);
    bool whenCombo(const char* id, int& when, const std::vector<const char*>& names, float w, const char* tip);
    bool scaleGlideMatters(int set, const pcbPitch::Map& map);
    void noteRange(int set, std::vector<std::pair<float, float>>& range);   // each voice's lowest / highest note under the motion
    bool motionMore[2] = {false, false};   // the "+" of a map's knobs: show what this sound does not use
    bool pitchMore = false;                // the Pitch tab's top row "...": the rarer instrument settings
    bool ownRedrawClock = false;          // the oscillators' clock shown apart while it equals the steps' (to set it apart)
    int auditionStep = 0;                 // a Harmony step held to be heard (1 .. 8; 0: the steps run): \pseq slot 3, never saved
    float clockStart = -1.0f;             // ofGetElapsedTimef() when the synth was made: the steps' progress bar (an estimate)
    void customBars(int set, const std::string& key, float w, float h, bool offsets, ImU32 color);
    void mapControl(const std::string& key, const char* label, float w = 0, const char* fmt = "%.2f", bool log = false);
    // map settings the window shows but the node never publishes (no right-click publish, no timeline lane): saved and
    // loaded with the snapshots as the others
    static bool windowOnly(const std::string& key) {
        return key == "Pitch_Gate_Trans" || key == "Comb_Map_Vib_Random" || key == "Osc_Map_Group" || key == "Comb_Map_Reverse";
    }
    void soundSlider(const std::string& key, const char* label, float w, const char* fmt, const char* tip);
    void combined(const char* id, const char* label, float w, float value, float lo, float hi, const char* fmt, const char* tip,
                  const std::function<void(float)>& set, const std::vector<std::string>& keys);
    bool voiceNotes(bool comb, std::vector<std::pair<float, float>>& notes);
    // the pitch model (scPolycombBetaPitch.h): the library, the map the controls make, the arrays sent, the tuning after the law
    static const pcbPitch::Library& pitchLibrary();
    float scValue(const std::string& sc);
    pcbPitch::Map pitchMap();
    const pcbPitch::Map& drawnPitchMap();
    pcbPitch::Map drawnMap;
    uint64_t drawnMapFrame = 0;   // the frame drawnMap was read at, + 1
    pcbPitch::Tuning pitchTuning();
    void drawControl(SoundControl&, float w);
    void drawEffectsTab(float w);
    void drawCompressor(float w);
};

// ── Setup ────────────────────────────────────────────────────────────────────

inline scPolycombBetaBox::scPolycombBetaBox(std::vector<serverManager*> s) : scRootedBox("polycombBetaBox"), servers(std::move(s)) {
    // the window's widgets: this Box's marks, menu, modulation overlay and names
    ui.mark = [this](const std::string& k){ if(!windowOnly(k)) controls.mark(k); };
    ui.menu = [this](const std::string& k){ if(!windowOnly(k)) controls.menu(k); };
    ui.overlay = [this](const std::string& k, float v, float lo, float hi, bool lg){ mod.drawOverlay(k, v, lo, hi, lg); };
    ui.items = [this](const std::string& k){ return dropdowns.names(k); };
    description = "The Reaktor ensemble PolyComb 10 as a Box synth: 24 saws and comb resonators on a scale, "
                  "played by one note (Gate / Pitch), each voice at its own place on the outputs. "
                  "Its LFOs (the ensemble's LFO 1 / LFO 2 / Mono LFOs among them), envelopes and routing "
                  "are the Boxes' shared modulation. Effects after it: compressor, EQ, echo and reverb "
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
    timeline.setup(this, [this](const std::string& k){ if(!windowOnly(k)) controls.publish(k); }, [this](const std::string& k){ controls.unpublish(k); }, [this](){ return controls.publishedKeys; });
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
            // a new pitch: the ensemble restarted its synced LFOs on it (gate edges restart them on the server)
            if(p == &pitch) {
                const float note = scGateVoices::at(pitch.get(), 0, 60.0f);
                if(lastNote >= 0.0f && note != lastNote) mod.retrigger();
                lastNote = note;
            }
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
            c->node = item.value("node", false);
            c->def = item["def"].get<float>();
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
    drone.set("Drone", false);
    reg(drone, [this](){ for(auto& [s, st] : states) sendNotes(s, st, NoteGate); });
    engine.set("Engine", 0, 0, 1);
    reg(engine, [](){});
    dropdowns.set(engine.getEscapedName(), {"PolyComb", "PolycombBox"});
    modVoices.set("Mod Voices", 0, 0, 1);
    reg(modVoices, [this](){ sendAll(); });
    dropdowns.set(modVoices.getEscapedName(), {"24 across the voices", "One per voice"});
    // The pitch map: its parameters, at what the older controls' defaults make (so a sound without them plays as before)
    try {
        for(const auto& item : ofJson::parse(polycombBetaBoxData::legacyPitch))
            legacyKeys.push_back({item["key"].get<std::string>(), {item["sc"].get<std::string>(), item["def"].get<float>()}});
    } catch(const std::exception& e) { ofLogError("polycombBetaBox") << "scPolycombBetaBoxData.h legacyPitch: " << e.what(); }
    try {
        for(const auto& item : ofJson::parse(polycombBetaBoxData::legacyLfo))
            legacyLfo[item["sc"].get<std::string>()] = {item["key"].get<std::string>(), item["def"].get<float>()};
    } catch(const std::exception& e) { ofLogError("polycombBetaBox") << "scPolycombBetaBoxData.h legacyLfo: " << e.what(); }
    deltaA.set("Delta LFO A", 1, 0, scModulation::MAX_LFOS);
    reg(deltaA, [this](){ sendAll(); });
    deltaB.set("Delta LFO B", 2, 0, scModulation::MAX_LFOS);
    reg(deltaB, [this](){ sendAll(); });
    {   // what the older controls' defaults make, as a version-1 map and in the single law
        const auto legacyDefault = [this](const char* sc) {
            for(const auto& k : legacyKeys) if(k.second.first == sc) return k.second.second;
            return 0.0f;
        };
        mapDefaultsV1 = pcbPitchV1::migrate(legacyDefault);
        float voices = 24.0f;
        try { for(const auto& item : ofJson::parse(polycombBetaBoxData::controls)) if(item["sc"] == "voices") voices = item["def"].get<float>(); } catch(...) {}
        mapDefaults = pcbPitch::migrate(mapDefaultsV1, voices, pitchLibrary());
    }
    {
        std::vector<std::string> scales = legacyScaleNames();
        scales.push_back("User");
        scales.push_back("Global bank");   // (syncScaleDropdowns: the entry picked)
        const std::vector<std::string> notes = {"Scale", "Harmonic series", "Key map", "Incoming pitches"};
        const std::vector<std::string> shapes = {"Ramp", "Triangle", "Sine", "Custom"};
        // (each parameter is named by its key: the key is what a snapshot saves and a bank file holds)
        for(const auto& f : pcbPitch::fields()) {
            auto m = std::make_unique<MapParam>();
            m->kind = f.kind; m->key = f.key;
            const float def = f.get(mapDefaults);
            if(f.kind == pcbPitch::KFloat) { m->f.set(f.key, def, f.min, f.max); reg(m->f, [this](){ sendAll(); }); }
            else if(f.kind == pcbPitch::KInt) { m->i.set(f.key, int(std::lround(def)), int(f.min), int(f.max)); reg(m->i, [this](){ sendAll(); }); }
            else { m->b.set(f.key, def > 0.5f); reg(m->b, [this](){ sendAll(); }); }
            const std::string key = f.kind == pcbPitch::KFloat ? m->f.getEscapedName() : f.kind == pcbPitch::KInt ? m->i.getEscapedName() : m->b.getEscapedName();
            if(key != f.key) ofLogError("polycombBetaBox") << "map parameter " << f.label << ": key " << key << " is not " << f.key;
            const auto ends = [&](const char* s){ return f.key.size() >= std::strlen(s) && f.key.compare(f.key.size() - std::strlen(s), std::string::npos, s) == 0; };
            if(ends("_Notes")) dropdowns.set(key, notes);
            else if(ends("_Scale")) dropdowns.set(key, scales);
            else if(ends("_Shape")) dropdowns.set(key, shapes);
            else if(ends("_Oct_Dir")) dropdowns.set(key, {"Up", "Down", "Up or down"});
            else if(ends("_Tr_Dir")) dropdowns.set(key, {"Up or down", "Up only", "Down only"});
            mapByKey[f.key] = m.get();
            mapParams.push_back(std::move(m));
        }
        for(const auto& f : pcbPitch::vectorFields()) {   // Custom: each voice's step and offset (24 values each)
            auto m = std::make_unique<MapParam>();
            m->kind = MapVector; m->key = f.key;
            const auto& def = f.of(mapDefaults);
            m->v.set(f.key, std::vector<float>(def.begin(), def.end()), std::vector<float>(pcbPitch::NV, f.min), std::vector<float>(pcbPitch::NV, f.max));
            reg(m->v, [this](){ sendAll(); });
            mapByKey[f.key] = m.get();
            mapParams.push_back(std::move(m));
        }
        loadPitchBank(true);
    }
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
    h.voices = [this](){ return modVoiceCount(); };
    mod.maxVoices = ModVoices;      // the LFO phase controls' ranges (Spread, Quantize, Modulo ...)
    mod.busWidth = ModVoices;       // every source and target bus 24 wide: \mpitch ... read 24 channels
    mod.unifiedLfoModels = true;    // the same LFO models and editor as PolyComb
    mod.defaultEnvSustain = 0.8f;
    mod.ensembleLfos = true;        // the ensemble's LFOs: Brown, Restart, Exp, Out Scale / Offset, Fold, Jitter, AM, Gated
    mod.extraSources = {"Delta"};   // PolycombBetaDelta (updateDelta)
    mod.amPhaseTarget = [](int li) { return li == 0 ? int(TAm1) : li == 1 ? int(TAm2) : -1; };
    // amount 1: what the SynthDef reads on the target's bus (its own units)
    mod.setup(h, {{"Pitch", 48, "st"}, {"Cut", 1, ""}, {"Pre Cut", 100, "st"}, {"Resonance", 1, ""}, {"Comb Mix", 1, ""},
                  {"Comb Pitch", 48, "st"}, {"Detune", 1, ""}, {"Vib A", 1, ""}, {"Level", 1, ""}, {"Amp", 1, ""},
                  // PolycombBox's engine: FM index, pan place, post tremolo depth / rate
                  {"FM", 1, ""}, {"Pan", 1, ""}, {"Trem Depth", 1, ""}, {"Trem Rate", 20, "Hz"},
                  // the ensemble's LFO destinations: Post Cut on POST-CUT (not held like Cut), Osc Pitch the oscillators only,
                  // FM Depth in Hz, Osc Level added to it, Pre Level / Comb Wet / Saturator factors 1 + x, Comb Color, PWM,
                  // Ring Mod, Transpose (degrees of the oscillators' index), Interval (their Step), Sub Level, the AM phases
                  {"Post Cut", 100, "st"}, {"Osc Pitch", 64, "st"}, {"FM Depth", 5000, "Hz"}, {"Osc Level", 1, ""},
                  {"Pre Level", 1, ""}, {"Comb Wet", 1, ""}, {"Comb Color", 127, ""}, {"Saturator", 1, ""}, {"PWM", 2, ""},
                  {"Ring Mod", 1, ""}, {"Transpose", 24, "deg"}, {"Interval", 12, "st"}, {"Sub Level", 1, ""},
                  {"LFO 1 AM Phase", 1, "cyc"}, {"LFO 2 AM Phase", 1, "cyc"}},
              true, true, true);
    for(int i = 1; i <= scModulation::MAX_LFOS; ++i)
        dropdowns.set("LFO" + ofToString(i) + "_Model", {"Off", "Classic", "Noise", "Random", "Brown"});
    // No sources and an empty matrix: the SynthDef has its own amp envelope
    mod.lfoCount = mod.envCount = mod.extCount = 0;
    {   // "Modulate with..." on these controls picks the SynthDef's own target
        const std::map<std::string, int> targets = {{"transpose", TPitch}, {"cut", TCut}, {"precut", TPreCut}, {"postres", TRes},
            {"combmix", TCombMix}, {"detune", TDetune}, {"viba", TVibA}, {"level", TLevel},
            {"fmindex", TFm}, {"posttrem", TTremDepth}, {"posttremrate", TTremRate},
            {"fmamp", TFmDepth}, {"osclevel", TOscLevel}, {"color", TCombColor}, {"oscpw", TPwm}, {"ringamt", TRing}, {"sublevel", TSubLevel}};
        for(const auto& c : sound) { auto it = targets.find(c->sc); if(it != targets.end()) mod.targetOfKey[c->key()] = it->second; }
    }
    mod.changed = [this](){ if(!restoring) sendAll(); };
    initial = capture();
    // "Init" and a new node: the ensemble's defaults, its default LFOs included (what the SynthDef played before they
    // left it); `initial` stays the plain controls (what a saved sound's missing keys mean)
    initSound = initial;
    initSound.erase("LFO_Version");
    migrateLfos(initSound);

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
    apply(initSound, initSound, 1, true);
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

// Defaults/PolycombBetaBox (polycombBetaParts.scd)
inline std::filesystem::path scPolycombBetaBox::synthdefFolder() const {
    return scSynthdefIndex::find("PolycombBetaVoice2.scsyndef");   // one walk of the tree per process
}
// A build of that folder, empty when it is not installed
inline std::string scPolycombBetaBox::synthdefFile(const std::string& name) const {
    const auto folder = synthdefFolder();
    if(folder.empty()) return {};
    const auto file = folder / (name + ".scsyndef");
    std::error_code error;
    return std::filesystem::exists(file, error) ? file.string() : std::string();
}
// The sound's builds for a channel count: the shared synth, the voice, the out synth (the installed ones)
inline std::vector<std::string> scPolycombBetaBox::soundSynthdefFiles(int channelCount) const {
    std::vector<std::string> files;
    for(const auto& name : {std::string("PolycombBetaShared"), "PolycombBetaVoice" + ofToString(channelCount), "PolycombBetaOut" + ofToString(channelCount),
                            std::string("PolycombBetaVoiceEnv")}) {
        const auto file = synthdefFile(name);
        if(!file.empty()) files.push_back(file);
    }
    return files;
}
// Echo Model "PolyComb 1.7": PCEchoR<Channels> (Defaults/PolyComb), empty when not installed
inline std::string scPolycombBetaBox::echoSynthdefFile(int channelCount) const {
    const std::string name = "PCEchoR" + ofToString(channelCount) + ".scsyndef";
    const auto folder = scSynthdefIndex::find(name);
    return folder.empty() ? std::string() : (folder / name).string();
}
// The builds of this Channels count: the sound's three and the PolyComb 1.7 echo
// (the other stages are MixerPro's folder: scLazyDefaults.h)
inline std::vector<std::string> scPolycombBetaBox::requiredSynthdefFiles() {
    std::vector<std::string> files = soundSynthdefFiles(channels.get());
    const auto echo = echoSynthdefFile(channels.get());
    if(!echo.empty()) files.push_back(echo);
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
        // the sound: the builds of this Channels count (their folder unless only the used SynthDefs are loaded)
        const auto folder = synthdefFolder();
        if(folder.empty()) ofLogError("polycombBetaBox") << "PolycombBetaBox SynthDefs not found: compile synthdefs/Defaults/PolycombBetaBox/polycombBetaParts.scd";
        else for(auto* sm : servers) if(sm) {
            const auto files = soundSynthdefFiles(channels.get());
            if(sm->loadsUsedOnly() && !files.empty()) { for(const auto& file : files) sm->requireSynthdefFile(file); }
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

// ── Notes ──────────────────────────────────────────────────────────────────
// One note: the first Gate and Pitch values. The sound's own \gate opens over
// 0 (polycombBetaParts.scd), so it gets 1 for any positive level and ModGate24
// gets the level itself on every modulation voice: the note's velocity reaches
// the sound through the modulation (Velocity -> Level, an envelope's velocity
// tracking). A live note is one bundle, so the controls share a scheduled
// note's timetag. Gate, Pitch and \ext go to the voice group: the shared synth
// and every voice read them.
// A Gate / Pitch cable: \gate and \pitch are control-rate, so the cable is
// mapped onto them (/n_mapan on the voice group: every synth in it; one made
// later maps it as a creation argument) and read once per block.
inline void scPolycombBetaBox::sendNotes(ofxSCServer* server, State& st, unsigned fields) {
    if(!st.created || !st.gate || !st.groups[SlVoice]) return;
    auto now = scheduled.inEffectNow();   // not a scheduled send: the notes as they stand now
    // Incoming Pitches: several notes can be held (one gate each): the instrument's one gate is open while any is
    float level = scGateVoices::at(gate.get(), 0, 0.0f);
    const bool voiceGates = soundSc("voicegates") > 0.5f;
    if(playedNotes() != 0 || voiceGates) for(float g : gate.get()) level = std::max(level, g);
    const bool follow = followsInput();
    if(follow && (fields & (NoteGate | NotePitch))) updateFollowNotes();
    const bool followChanged = follow && st.followSent != followSerial;
    if(follow) st.followSent = followSerial;
    st.gateLevelSent = soundSc("gatelevel"); st.followOnSent = follow ? 1 : 0;
    const float note = playedNote();
    // Gate Level: the level itself (1 while droning); else 1 for any open gate
    const float open = drone.get() ? 1.0f : level > 0.0f ? (soundSc("gatelevel") > 0.5f ? level : 1.0f) : 0.0f;
    std::vector<float> levels(ModVoices, level);   // every modulation voice the one gate
    std::vector<float> laneNotes, laneLevels;
    if(voiceGates) {   // each voice its own lane (the modulation's voices too: Mod Voices "One per voice" is voice for voice)
        voiceLanes(laneNotes, laneLevels);
        for(int v = 0; v < int(ModVoices); ++v) levels[v] = v < (int)laneLevels.size() ? laneLevels[v] : 0.0f;
    }
    const int group = st.groups[SlVoice]->nodeID;
    // a value for the voice group (and what it holds now)
    auto setn = [&](const char* name, const std::vector<float>& v) {
        st.full[name] = v; st.sent[name] = v;
        ofxOscMessage m;
        m.setAddress("/n_setn"); m.addIntArg(group); m.addStringArg(name); m.addIntArg(int(v.size()));
        for(float x : v) m.addFloatArg(x);
        return m;
    };
    if(fields & (NoteGate | NotePitch)) {
        ofxOscBundle bundle;
        if((fields & NotePitch) || followChanged) bundle.addMessage(setn("pitch", {note}));
        // every voice's own note (the keys held now), with the same timetag
        if(playedNotes() != 0) bundle.addMessage(setn("ext", extValues()));
        // Follow Input: a new held set is a new scale for the following set(s), in the same bundle as its note
        if(followChanged) {
            pcbPitch::Map map = pitchMap();
            map.audition = auditionStep;
            pcbPitch::applyFollow(map, followNotes);
            const auto arrays = pcbPitch::pitchArrays(map, scValue("voices"), pitchLibrary());
            bundle.addMessage(setn("pseq", std::vector<float>(arrays.seq.begin(), arrays.seq.end())));
            bundle.addMessage(setn("ptab", std::vector<float>(arrays.tab.begin(), arrays.tab.end())));
        }
        if(fields & NoteGate) {
            // Voice Gates: each voice's gate level (PolycombBetaVoiceEnv reads them)
            if(voiceGates) {
                std::vector<float> vg(ModVoices, 0.0f);
                for(int v = 0; v < int(ModVoices) && v < (int)laneLevels.size(); ++v) vg[v] = drone.get() ? 1.0f : laneLevels[v];
                bundle.addMessage(setn("vgate", vg));
            }
            bundle.addMessage(setn("gate", {open}));
            if(st.gate->isCreated()) {
                bundle.addMessage(scGateVoices::setn(st.gate, "gate", levels));
                bundle.addMessage(scGateVoices::setn(st.gate, "drone", {drone.get() ? 1.0f : 0.0f}));
            } else {   // (before ModGate24 exists: kept as its creation arguments)
                st.gate->set("gate", levels);
                st.gate->set("drone", drone.get() ? 1.0f : 0.0f);
            }
        }
        server->sendBundle(bundle);
    }
    if(fields & NoteRouting) {
        const int gateBus = gateIn.bus(server), pitchBus = pitchIn.bus(server);
        const int velBus = mod.sourceBus(server, scModulation::SRC_VEL), rndBus = mod.sourceBus(server, scModulation::SRC_RND);
        // ModGate24: what scGateVoices::sendRouting sends, but the one gate cable goes to every voice (mapGateCable)
        st.gate->set("velocity", std::vector<float>(ModVoices, 1.0f));   // Gate carries note velocity
        st.gate->set("out", st.gates->index);
        st.gate->set("vel", velBus);
        st.gate->set("rnd", rndBus);
        st.gate->set("drone", drone.get() ? 1.0f : 0.0f);
        st.gate->set("vel_sel", 0.0f);
        if(gateBus < 0 || st.gate->isCreationRequested()) mapGateCable(server, st);
        else st.gate->set("gate_sel", 0.0f);   // mapped once /s_new has gone (createSynth)
        // the sound's cables, on the voice group (-1 unmaps: the control's own value again). A synth made later maps
        // them as creation arguments, only when there is a cable (written "a<bus>" there, "a-1" would read bus 0)
        auto cable = [&](const char* name, int bus, int& mapped) {
            if(bus == mapped) return;
            ofxOscMessage m;
            m.setAddress("/n_mapan"); m.addIntArg(group); m.addStringArg(name); m.addIntArg(bus); m.addIntArg(1);
            server->sendMsg(m);
            mapped = bus;
        };
        cable("gate", gateBus, st.gateMap);
        cable("pitch", pitchBus, st.pitchMap);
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
    if(!st.created || !st.groups[SlVoice]) return;
    static const char* const targetControls[TFm] = {"mpitch", "mcut", "mprecut", "mres", "mmix", "mcombpitch", "mdetune", "mviba", "mlevel", "mamp"};
    GroupSend batch(server, st);   // to the voice group, only what changed
    for(const auto& c : sound) {
        if(c->node) continue;   // (in the pitch arrays below)
        float v = c->value();
        // the SynthDef has no master: Master scales its Level
        if(c->sc == "level") v *= master.get();
        // Tempo Sync: the patch's tempo, in the control's own range
        else if(c->sc == "bpm" && tempoSync.get() && !c->discrete) v = ofClamp(bpm, c->f.getMin(), c->f.getMax());
        // Transpose holds the older Global Pitch Knob too (folded in: migrateSaved): its whole part goes where that knob
        // went (\gpitch), the rest to \transpose, so the SynthDef adds them in the order it always did
        else if(c->sc == "transpose") { const float whole = std::round(v); batch.set("gpitch", whole); v = v - whole; }
        batch.set(c->sc, v);
    }
    {   // the pitch map, packed (scPolycombBetaPitch.h): what the SynthDef's PITCH block reads
        const pcbPitch::Map plain = pitchMap();
        pcbPitch::Map map = plain;
        map.audition = auditionStep;   // (a Harmony step the window holds: not a setting)
        if(followsInput()) pcbPitch::applyFollow(map, followNotes);   // (Follow Input: the held notes' scale)
        const auto arrays = pcbPitch::pitchArrays(map, scValue("voices"), pitchLibrary());
        batch.set("pgeo", std::vector<float>(arrays.geo.begin(), arrays.geo.end()));
        batch.set("poff", std::vector<float>(arrays.off.begin(), arrays.off.end()));
        batch.set("pset", std::vector<float>(arrays.set.begin(), arrays.set.end()));
        batch.set("pseq", std::vector<float>(arrays.seq.begin(), arrays.seq.end()));
        batch.set("ptab", std::vector<float>(arrays.tab.begin(), arrays.tab.end()));
        const auto motion = pcbPitch::motionArray(plain);   // PolycombBox's pitch motion (\pmot)
        batch.set("pmot", std::vector<float>(motion.begin(), motion.end()));
    }
    // each voice reads its own channel: of the 24 spread over the voices (2), or channel V - 1 (3, Mod Voices "One per voice")
    batch.set("modon", modVoices.get() == 1 ? 3.0f : 2.0f);
    for(int t = 0; t < TFm; ++t) batch.set(targetControls[t], mod.targetBus(server, t));
    batch.set("mbox", mod.targetBus(server, TFm));   // FM, Pan, Trem Depth, Trem Rate: one block from here
    {   // the ensemble's LFO destinations
        static const std::pair<Target, const char*> more[] = {{TPostCut, "mpostcut"}, {TOscPitch, "moscpitch"}, {TFmDepth, "mfmdepth"},
            {TOscLevel, "mosclevel"}, {TPreLevel, "mprelevel"}, {TCombWet, "mcombwet"}, {TCombColor, "mcombcolor"}, {TSat, "msat"},
            {TPwm, "mpwm"}, {TRing, "mring"}, {TTranspose, "mtranspose"}, {TInterval, "minterval"}, {TSubLevel, "msublevel"}};
        for(const auto& [t, name] : more) batch.set(name, mod.targetBus(server, t));
    }
    batch.set("ext", extValues());
    batch.send();
    syncVoices(server, st);   // (a new Voices count: voice synths made or freed, with what was just sent)
    updateDelta(server, st);
    updateVoiceEnv(server, st);
    // Gate Level or Follow Input switched: the notes again (the gate's level / the played note and the held set's scale)
    if(soundSc("gatelevel") != st.gateLevelSent || (followsInput() ? 1 : 0) != st.followOnSent) {
        st.followSent = -1;
        sendNotes(server, st, NoteGate | NotePitch);
    }
}
// Voice Gates: PolycombBetaVoiceEnv while it is on (right after the shared synth: it writes the voices' envelopes over the
// shared synth's 1s), freed when it goes (the shared synth's 1s come back the next block)
inline void scPolycombBetaBox::updateVoiceEnv(ofxSCServer* server, State& st) {
    if(!st.created || !st.shared || !st.shared->isCreationRequested() || !st.shareBus) return;
    const bool wanted = soundSc("voicegates") > 0.5f;
    if(!wanted) {
        if(st.voiceEnv) { st.voiceEnv->free(); delete st.voiceEnv; st.voiceEnv = nullptr; }
        return;
    }
    if(st.voiceEnv) return;
    if(st.full.find("vgate") == st.full.end()) for(auto& [s, other] : states) if(&other == &st) sendNotes(s, st, NoteGate);
    st.voiceEnv = new ofxSCSynth("PolycombBetaVoiceEnv", server);
    creationArguments(st.voiceEnv, st);
    st.voiceEnv->set("sbus", st.shareBus->index);
    st.voiceEnv->createAndRun(3, st.shared->nodeID, true);   // (after the shared synth)
}
inline float scPolycombBetaBox::soundSc(const std::string& sc) const {
    for(const auto& c : sound) if(c->sc == sc) return c->value();
    return 0.0f;
}
inline bool scPolycombBetaBox::followsInput() const {
    for(const char* k : {"Osc_Map_Follow_Input", "Comb_Map_Follow_Input"}) if(mapValue(k) > 0.5f) return true;
    return false;
}
// the held notes as PolycombBox finds them (scPolyCombPitchMap.h heldNotes): over the sounding voices, Pitch and Gate
// spread with their last value, each open gate's pitch rounded, sorted, each once; nothing held: the last set stays
inline bool scPolycombBetaBox::updateFollowNotes() {
    const int n = soundVoices();
    const auto& p = pitch.get(); const auto& g = gate.get();
    std::vector<float> held;
    for(int i = 0; i < n; ++i) {
        const float gi = g.empty() ? 0.0f : g[std::min((size_t)i, g.size() - 1)];
        if(gi <= 0.0f || p.empty()) continue;
        const float x = std::round(p[std::min((size_t)i, p.size() - 1)]);
        if(std::find(held.begin(), held.end(), x) == held.end()) held.push_back(x);
    }
    std::sort(held.begin(), held.end());
    if(held.empty() || held == followNotes) return false;
    followNotes = held;
    ++followSerial;
    return true;
}
inline float scPolycombBetaBox::playedNote() const {
    if(followsInput() && !followNotes.empty()) return followNotes.front();
    return scGateVoices::at(pitch.get(), 0, 60.0f);
}
// Voice Gates: voice v plays lane v of Pitch / Gate (a short vector repeats its last value), as PolycombBox's voices; with
// Extra Voices "Octave up" PolycombBox's expansion (the voices beyond the held lanes copy them an octave up each round,
// re-laid when a new lane opens, kept through releases)
inline void scPolycombBetaBox::voiceLanes(std::vector<float>& notes, std::vector<float>& levels) {
    const int n = soundVoices();
    const auto& p = pitch.get(); const auto& g = gate.get();
    // Voice Pool: each new note on a free voice, releases keep theirs (incoming pitches only)
    if(playedNotes() != 0 && mapValue("Pitch_Voice_Pool") > 0.5f) { voicePool.update(n, p, g, notes, levels); return; }
    auto at = [](const std::vector<float>& v, int i, float d) { return v.empty() ? d : v[std::min((size_t)i, v.size() - 1)]; };
    notes.assign(n, 60.0f); levels.assign(n, 0.0f);
    for(int i = 0; i < n; ++i) { notes[i] = at(p, i, 60.0f); levels[i] = std::max(0.0f, at(g, i, 0.0f)); }
    const int k = std::min((int)p.size(), n);
    if(int(std::lround(mapValue("Pitch_Extra_Voices"))) != 2 || k <= 0) { laneSrc.clear(); laneHeld.clear(); return; }
    std::vector<int> held;
    for(int i = 0; i < k; ++i) if(at(g, i, 0.0f) > 0.0f) held.push_back(i);
    bool relay = (int)laneSrc.size() != n;
    for(int h : held) if(std::find(laneHeld.begin(), laneHeld.end(), h) == laneHeld.end()) relay = true;
    if(relay) {
        if(held.empty()) { for(int h : laneHeld) if(h < k) held.push_back(h); if(held.empty()) for(int i = 0; i < k; ++i) held.push_back(i); }
        laneHeld = held;
        const int hc = (int)held.size();
        laneSrc.assign(n, 0); laneOct.assign(n, 0);
        std::vector<bool> isHeld(n, false);
        for(int h : held) isHeld[h] = true;
        for(int i = 0, j = hc; i < n; ++i) {
            if(isHeld[i]) { laneSrc[i] = i; continue; }
            laneSrc[i] = held[j % hc]; laneOct[i] = j / hc; ++j;
        }
    }
    for(int i = 0; i < n; ++i) { notes[i] = at(p, laneSrc[i], 60.0f) + 12.0f * float(laneOct[i]); levels[i] = std::max(0.0f, at(g, laneSrc[i], 0.0f)); }
}
// Delta, the source: PolycombBetaDelta while any route reads it (first in the route group: after the LFOs it reads,
// before the routes), its bus zeroed when it goes
inline void scPolycombBetaBox::updateDelta(ofxSCServer* server, State& st) {
    if(!st.created || !st.groups[SlRoute]) return;
    const int tn = (int)mod.targets().size(), src = scModulation::NUM_SOURCES;
    bool wanted = false;
    for(int t = 0; t < tn; ++t) if(size_t(src * tn + t) < mod.matrix.size() && std::abs(mod.matrix[src * tn + t]) > 1e-4f) wanted = true;
    if(!wanted) {
        if(st.delta) {
            st.delta->free(); delete st.delta; st.delta = nullptr; st.deltaSent.clear();
            ofxOscMessage m;
            m.setAddress("/c_fill"); m.addIntArg(mod.sourceBus(server, src)); m.addIntArg(int(ModVoices)); m.addFloatArg(0.0f);
            server->sendMsg(m);
        }
        return;
    }
    auto send = [&](ofxSCSynth* synth) {
        scSynthControlBatch c(synth, server, &st.deltaSent);
        auto lfoBus = [&](int slot) { return slot >= 1 && slot <= mod.lfoCount ? float(mod.sourceBus(server, slot - 1)) : -1.0f; };
        c.set("abus", lfoBus(deltaA.get()));
        c.set("bbus", lfoBus(deltaB.get()));
        c.set("out", float(mod.sourceBus(server, src)));
        for(const char* sc : {"deltalfo1", "deltalfo2", "deltatime", "deltagain", "deltapow", "deltalp"}) c.set(sc, scValue(sc));
        c.send();
    };
    if(!st.delta) {
        st.deltaSent.clear();
        st.delta = new ofxSCSynth("PolycombBetaDelta", server);
        scStartConfiguredSynth(st.delta, server, 0, st.groups[SlRoute]->nodeID, [&](){ send(st.delta); });
    } else send(st.delta);
}
// The voices that sound: the SynthDef's Voices, rounded as it rounds it (voices.round.clip(1, 24))
inline int scPolycombBetaBox::soundVoices() const {
    for(const auto& c : sound) if(c->sc == "voices") return std::clamp(int(std::floor(c->value() + 0.5f)), 1, int(ModVoices));
    return int(ModVoices);
}
// A synth of the voice group made now starts with what the group holds (State::full) and its Gate / Pitch cables
inline void scPolycombBetaBox::creationArguments(ofxSCSynth* synth, const State& st) const {
    for(const auto& [name, v] : st.full) {
        if(v.size() == 1) synth->set(name, double(v[0]));
        else synth->set(name, v);
    }
    if(st.gateMap >= 0) synth->mapan("gate", st.gateMap, 1);
    if(st.pitchMap >= 0) synth->mapan("pitch", st.pitchMap, 1);
}
// As many voice synths as sound: a new one before the out synth (so after the voices there: voice order), the last ones
// freed. The others go on undisturbed.
inline void scPolycombBetaBox::syncVoices(ofxSCServer* server, State& st) {
    if(!st.created || !st.outSynth || !st.outSynth->isCreationRequested() || !st.shareBus || !st.voiceBus) return;
    const size_t want = size_t(soundVoices());
    while(st.voices.size() < want) {
        auto* v = new ofxSCSynth("PolycombBetaVoice" + ofToString(st.builtChannels), server);
        creationArguments(v, st);
        v->set("vi", double(st.voices.size() + 1));
        v->set("sbus", st.shareBus->index);
        v->set("vbus", st.voiceBus->index);
        v->createAndRun(2, st.outSynth->nodeID, true);
        st.voices.push_back(v);
    }
    while(st.voices.size() > want) {
        st.voices.back()->free();
        delete st.voices.back();
        st.voices.pop_back();
    }
}
// \ext (the .scd's PITCH block, scPolycombBetaPitch.h ExtSlot): [0] Played notes (Incoming Pitches: 1 the oscillators,
// 2 the resonators, 3 both), [16..39] each voice's played note (the Pitch values in turn; 60 while it is off).
// (The user tables travel in \ptab.)
inline std::vector<float> scPolycombBetaBox::extValues() const {
    std::vector<float> e(pcbPitch::EXT_SIZE, 0.0f);
    e[pcbPitch::E_PLAYED] = float(playedNotes());
    // the notes shared out over the voices. With a gate per note (keyboard, piano roll: full-width vectors whose other
    // slots keep stale pitches) only the held ones: the slots below Pitch's length whose gate is open, a short Gate
    // vector repeating its last value. They are laid out again only when a note starts (a gate opens, or an open
    // slot's pitch changes) and kept through releases and after the last one, so a release never moves the others.
    // With one Gate value: every Pitch value, as before.
    std::vector<float> notes = pitch.get();
    const auto& gates = gate.get();
    if(gates.size() > 1) {
        auto gateAt = [](const std::vector<float>& g, size_t i) { return g.empty() ? 0.0f : g[std::min(i, g.size() - 1)]; };
        std::vector<float> held;
        bool starts = false;
        for(size_t i = 0; i < notes.size(); ++i) {
            if(gateAt(gates, i) <= 0.0f) continue;
            held.push_back(notes[i]);
            const bool wasOpen = gateAt(lastGates, i) > 0.0f && i < lastPitches.size();
            if(!wasOpen || lastPitches[i] != notes[i]) starts = true;
        }
        lastGates = gates; lastPitches = notes;
        if(starts && !held.empty()) heldNotes = held;
        if(!heldNotes.empty()) notes = heldNotes;
    }
    const bool played = playedNotes() != 0;
    if(played && soundSc("voicegates") > 0.5f) {   // Voice Gates: each voice its own lane (voiceLanes)
        std::vector<float> lane, lv;
        const_cast<scPolycombBetaBox*>(this)->voiceLanes(lane, lv);
        for(int v = 0; v < 24; ++v) e[pcbPitch::E_VOICES + v] = lane.empty() ? 60.0f : lane[std::min((size_t)v, lane.size() - 1)];
        return e;
    }
    // (more voices than notes: the map's Extra Voices rule: repeat, the last note, or an octave up each round)
    const int rule = int(std::lround(mapValue("Pitch_Extra_Voices")));
    for(int v = 0; v < 24; ++v) e[pcbPitch::E_VOICES + v] = played && !notes.empty() ? pcbPitch::voiceNote(notes, v, rule) : 60.0f;
    return e;
}
// The modulation's voices: 24 (spread over the voices that sound), or with Mod Voices "One per voice" the voices that sound
inline int scPolycombBetaBox::modVoiceCount() const {
    if(modVoices.get() != 1) return int(ModVoices);
    for(const auto& c : sound) if(c->sc == "voices") return std::clamp(int(std::lround(c->value())), 1, int(ModVoices));
    return int(ModVoices);
}
// The Engine chip: the stage switches of the ensemble's voice (0) or of PolycombBox's (1). Only the switches: the
// amounts, the LFO shares, the modulation stay as they are.
inline void scPolycombBetaBox::setEngine(int e) {
    struct Law { const char* sc; float polyComb, polycombBox; };
    static const Law laws[] = {
        {"oscwave", 0, 9}, {"oscshape", 1, 0}, {"pretype", 2, 7}, {"posttype", 2, 6}, {"combtype", 0, 2}, {"combpostsat", 1, 2},
        {"mixlaw", 1, 0}, {"combextra", 0, 0}, {"combdc", 0, 0}, {"shaper", 0, 1}, {"tremlaw", 0, 1}, {"panlaw", 0, 3},
        {"amplaw", 0, 1}, {"gatelevel", 0, 1}, {"voicegates", 0, 1}};
    for(const auto& l : laws)
        for(auto& c : sound) if(c->sc == l.sc) {
            const float v = e == 1 ? l.polycombBox : l.polyComb;
            if(c->discrete) c->i = int(v); else c->f = v;
        }
    setMapValue("Pitch_Vibrato_Law", e == 1 ? 1.0f : 0.0f);
    setMapValue("Pitch_Detune_Once", e == 1 ? 1.0f : 0.0f);
    modVoices = e == 1 ? 1 : 0;
    engine = e;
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
    st.shareBus = new ofxSCBus(RATE_CONTROL, SharedBusChannels, server);
    st.voiceBus = new ofxSCBus(RATE_AUDIO, std::max(1, channels.get()), server);
    if(!scLive::bus(server, st.gates) || !scLive::bus(server, st.shareBus) || !scLive::bus(server, st.voiceBus)) {
        if(st.root) st.root->free();
        release(server, st);
        return;
    }
    scLive::ensureBus(server, st.meter, RATE_CONTROL, 1);   // none left: no meter
    st.builtChannels = channels.get();
    st.created = true;
    clockStart = ofGetElapsedTimef();   // (the SynthDef's clocks count from its start: the Harmony cards' progress)
    // the modulation first: its target buses are what the voices are told to read
    mod.create(server, st.groups[SlSrc]->nodeID, st.groups[SlRoute]->nodeID, st.gates->index);
    st.gate = new ofxSCSynth("ModGate" + ofToString(int(ModVoices)), server);
    st.shared = new ofxSCSynth("PolycombBetaShared", server);
    st.outSynth = new ofxSCSynth("PolycombBetaOut" + ofToString(st.builtChannels), server);
    // every control into State::full (the voice group is still empty), then everything as creation arguments: the
    // SynthDefs' own defaults are an open gate and bus 0
    st.full.clear(); st.sent.clear(); st.gateMap = st.pitchMap = -1;
    sendNotes(server, st); sendSound(server, st);
    updateStages(server, st);   // the stages that are on, and the route through them (the out synth's \out)
    st.gate->createAndRun(1, st.groups[SlGate]->nodeID, true);
    mapGateCable(server, st);   // (ModGate24: a gate cable goes to every voice once the synth is on its way)
    {   // the shared bus from zero (a bus reused from another node holds its values)
        ofxOscMessage m;
        m.setAddress("/c_fill"); m.addIntArg(st.shareBus->index); m.addIntArg(SharedBusChannels); m.addFloatArg(0.0f);
        server->sendMsg(m);
    }
    // shared synth, out synth, then the voices between them (syncVoices)
    creationArguments(st.shared, st);
    st.shared->set("sbus", st.shareBus->index);
    st.shared->createAndRun(1, st.groups[SlVoice]->nodeID, true);
    creationArguments(st.outSynth, st);
    st.outSynth->set("sbus", st.shareBus->index);
    st.outSynth->set("vbus", st.voiceBus->index);
    st.outSynth->createAndRun(1, st.groups[SlVoice]->nodeID, true);
    syncVoices(server, st);
    if(!runsOn(server)) st.root->run(false);
}
inline void scPolycombBetaBox::release(ofxSCServer* server, State& st) {
    if(st.created && st.root) st.root->free();
    if(st.created) mod.free(server, false);
    for(auto& f : st.fx) {
        delete f.synth; f.synth = nullptr; scLive::dropBus(server, f.in);
        f.running = false; f.offAt = -1.0f; f.sent.clear(); f.def.clear();
    }
    // (the synths went with the root)
    delete st.gate; st.gate = nullptr;
    delete st.shared; st.shared = nullptr;
    for(auto* v : st.voices) delete v;
    st.voices.clear();
    delete st.outSynth; st.outSynth = nullptr;
    delete st.delta; st.delta = nullptr; st.deltaSent.clear();
    delete st.voiceEnv; st.voiceEnv = nullptr;
    st.sent.clear(); st.full.clear(); st.gateMap = st.pitchMap = -1;
    for(auto*& g : st.groups) { delete g; g = nullptr; }
    delete st.root; st.root = nullptr; st.created = false;
    scLive::dropBus(server, st.gates); scLive::dropBus(server, st.meter);
    scLive::dropBus(server, st.shareBus); scLive::dropBus(server, st.voiceBus);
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
    out.gate = gateIn.handle.get(); out.pitch = pitchIn.handle.get(); out.velocity = nullptr; out.voices = playedNotes() != 0 ? IncomingVoices : 1;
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
    // Mod Voices "One per voice": the modulation runs as many voices as sound (rebuilt when that count changes)
    if(modVoiceCount() != modVoicesBuilt) {
        const bool first = modVoicesBuilt < 0;
        modVoicesBuilt = modVoiceCount();
        if(!first) { mod.voicesChanged(); for(auto& [server, st] : states) if(st.created) mod.rebuild(server); sendAll(); }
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
    j[pcbPitch::MAP_MARKER] = pcbPitch::MAP_VERSION;   // the pitch as map settings of the single law (an older sound: migrateSaved)
    j["LFO_Version"] = 2;                              // the ensemble's LFOs as the shared modulation's (an older sound: migrateLfos)
    {   // the names of the tables picked from the global bank (their notes are map settings): only for the label
        ofJson names = ofJson::object();
        for(const auto& prefix : tablePrefixes()) {
            if(int(std::lround(mapValue(prefix + "Scale"))) != pcbPitch::BANK_TABLE) continue;
            const auto it = tableNames.find(prefix);
            const std::string name = it != tableNames.end() ? it->second : bankLabel(prefix);
            if(!name.empty()) names[prefix] = name;
        }
        if(!names.empty()) j["Pitch_Table_Names"] = names;
    }
    mod.patchBases(j); mod.save(j, "polycombBetaMod"); return j;
}
// A bank file's sound may hold only what differs from the defaults (tools/
// polycombbeta/bank.py). The controls fall back to `initial` one by one in
// apply(); the modulation state loads only the keys it finds, so a sound
// without them gets the defaults' here (no sources, an empty matrix) instead
// of keeping the last sound's LFOs and routes.
// A sound saved before the single law has its pitch as a version-1 map ("Pitch_Map_Version" 1: the Law and Rules) or,
// before the map (no marker: banks, patches, preset 204), as the older controls: they become the single law's map
// settings here (migrateSaved), so it plays the same notes.
inline const ofJson& scPolycombBetaBox::complete(const ofJson& saved, ofJson& scratch) const {
    if(!saved.is_object()) return saved;
    const auto marker = saved.find(pcbPitch::MAP_MARKER);
    const bool older = marker == saved.end() || !marker->is_number() || marker->get<int>() != pcbPitch::MAP_VERSION;
    const bool noMod = !saved.contains("polycombBetaModMatrix");
    const auto lfoMarker = saved.find("LFO_Version");
    const bool olderLfos = lfoMarker == saved.end() || !lfoMarker->is_number() || lfoMarker->get<int>() != 2;
    if(!older && !noMod && !olderLfos) {
        ofJson probe = saved;
        if(!foldSaved(probe, true)) return saved;
    }
    scratch = saved;
    if(noMod)
        for(auto it = initial.begin(); it != initial.end(); ++it)
            if(it.key().rfind("polycombBetaMod", 0) == 0 && !scratch.contains(it.key())) scratch[it.key()] = it.value();
    if(older) migrateSaved(scratch);
    if(olderLfos) migrateLfos(scratch);
    foldSaved(scratch, false);
    return scratch;
}
// The fold-aways (scPolycombBetaPitch.h): a saved sound whose resonators' random key is never drawn (no Harmony steps
// for them, not on their clock, scale steps) loads with that key in Shift and the key's start at 0: the same notes, bit
// for bit (tools/polycombbeta/pitchdesign/fold_test.py), one setting less. Not while Shift or the key's start is
// published (driven from outside: the sum would not hold). `test`: only say whether it would fold.
inline bool scPolycombBetaBox::foldSaved(ofJson& j, bool test) const {
    if(!j.is_object()) return false;
    const auto marker = j.find(pcbPitch::MAP_MARKER);
    if(marker == j.end() || !marker->is_number() || marker->get<int>() != pcbPitch::MAP_VERSION) return false;
    static const char* shiftKey = "Comb_Map_Shift";
    static const char* startKey = "Comb_Map_Key_Start";
    if(controls.driven(shiftKey) || controls.driven(startKey)) return false;
    pcbPitch::Map m = pcbPitch::fromParams([&](const std::string& key, float& v) {
        const auto it = j.find(key);
        if(it == j.end()) return false;
        if(it->is_boolean()) { v = it->get<bool>() ? 1.0f : 0.0f; return true; }
        if(!it->is_number()) return false;
        v = it->get<float>(); return true;
    }, mapDefaults);
    if(!pcbPitch::foldKeyStart(m)) return false;
    if(!test) { j[shiftKey] = m.set[1].shift; j[startKey] = m.set[1].keyStart; }
    return true;
}
// The one migration of a saved sound's pitch to the single law (pcbPitch::migrate(), the function the bank converter
// tools/polycombbeta/pitchdesign/mapbanks.py runs too): a version-1 map (its keys, their version-1 defaults where it
// leaves them out) or the older pitch controls (their defaults; Global Pitch "Pitch", default -15, joins Transpose)
// -> the map settings, the Custom lists, the marker 2. The keys only the older versions had are removed. Every voice
// plays at rest the note it played (tools/polycombbeta/pitchdesign/onelaw_test.py).
inline void scPolycombBetaBox::migrateSaved(ofJson& j) const {
    auto number = [&](const std::string& key, float fallback) {
        const auto it = j.find(key);
        if(it == j.end()) return fallback;
        if(it->is_boolean()) return it->get<bool>() ? 1.0f : 0.0f;
        return it->is_number() ? it->get<float>() : fallback;
    };
    // the sound's controls the migration reads: Voices (the older laws' places depend on it), the Mono LFOs' destinations
    auto sound = [&](const char* sc, float fallback) {
        for(const auto& c : this->sound) if(c->sc == sc) return number(c->key(), initial.value(c->key(), fallback));
        // (the Mono LFOs' destinations: older keys since 2026-12-25, read before migrateLfos takes them out)
        const auto it = legacyLfo.find(sc);
        if(it != legacyLfo.end()) return number(it->second.first, it->second.second);
        return fallback;
    };
    const float voices = sound("voices", 24.0f);
    const bool interval = std::lround(sound("mono1dest", 0.0f)) == 5 || std::lround(sound("mono2dest", 0.0f)) == 5;
    const auto marker = j.find(pcbPitch::MAP_MARKER);
    const bool version1 = marker != j.end() && marker->is_number() && marker->get<int>() == 1;
    pcbPitchV1::Map old;
    if(version1) {
        old = pcbPitchV1::fromParams([&](const std::string& key, float& v) {
            const auto it = j.find(key);
            if(it == j.end() || !(it->is_number() || it->is_boolean())) return false;
            v = number(key, 0.0f); return true;
        }, mapDefaultsV1);
    } else {
        float gpitch = -15.0f;
        const auto legacy = [&](const char* sc) {
            for(const auto& k : legacyKeys) if(k.second.first == sc) return number(k.first, k.second.second);
            return 0.0f;
        };
        for(const auto& k : legacyKeys) if(k.second.first == "gpitch") gpitch = number(k.first, k.second.second);
        old = pcbPitchV1::migrate(legacy, int(number("Incoming_Pitches", 0)), int(number("User_Scale_A", 2741)), int(number("User_Scale_B", 137)));
        const float transpose = number("Transpose", initial.value("Transpose", 0.0f));
        j["Transpose"] = transpose + gpitch;
        for(const auto& k : legacyKeys) j.erase(k.first);
        for(const char* k : {"Incoming_Pitches", "User_Scale_A", "User_Scale_B"}) j.erase(k);
    }
    const pcbPitch::Map m = pcbPitch::migrate(old, voices, pitchLibrary(), nullptr, interval);
    for(const auto& f : pcbPitchV1::fields()) j.erase(f.key);   // (the version-1 keys; the ones still used are written again)
    for(const auto& f : pcbPitch::fields()) {
        const float v = f.get(m);
        if(f.kind == pcbPitch::KBool) j[f.key] = v > 0.5f;
        else if(f.kind == pcbPitch::KInt) j[f.key] = int(std::lround(v));
        else j[f.key] = v;
    }
    for(const auto& f : pcbPitch::vectorFields()) { const auto& v = f.of(m); j[f.key] = std::vector<float>(v.begin(), v.end()); }
    j[pcbPitch::MAP_MARKER] = pcbPitch::MAP_VERSION;
}
// The ensemble's own LFOs (before 2026-12-25 inside the SynthDef) as the shared modulation's: the rules of
// tools/polycombbeta/lfobanks.py migrate(), line for line (the bank files were converted with it). Each built-in LFO that
// reaches anything takes the next free LFO slot; its settings become that LFO's controls (ModLfoXE: Exp, Out Scale /
// Offset, Fold, Jitter, AM, Gated, Restart), each amount a route in the target's units (a "share" (1 - s) + s x LFO: a
// Down route of s), a Mono LFO's destination a route of its amount; Delta reads the LFOs that were LFO 1 / LFO 2; Mod
// Voices "One per voice" (the ensemble's phases count the voices that sound). The older keys go.
inline void scPolycombBetaBox::migrateLfos(ofJson& j) const {
    auto num = [&](const std::string& key, float fallback) {
        const auto it = j.find(key);
        if(it == j.end()) return fallback;
        if(it->is_boolean()) return it->get<bool>() ? 1.0f : 0.0f;
        return it->is_number() ? it->get<float>() : fallback;
    };
    auto old = [&](const char* sc) { const auto it = legacyLfo.find(sc); return it == legacyLfo.end() ? 0.0f : num(it->second.first, it->second.second); };
    auto snd = [&](const char* sc) {
        for(const auto& c : sound) if(c->sc == sc) return num(c->key(), initial.value(c->key(), c->discrete ? float(c->i.get()) : c->f.get()));
        return 0.0f;
    };
    auto keyOf = [&](const char* sc) { for(const auto& c : sound) if(c->sc == sc) return c->key(); return std::string(); };
    const int nv = std::clamp(int(std::floor(snd("voices") + 0.5f)), 1, int(ModVoices));
    const int S = mod.sourceCount(), T = NUM_TARGETS, NS = scModulation::NUM_SOURCES;
    enum { Up = 0, Around = 1, Down = 2 };
    // the modulation the sound already has (kept; the LFOs come after its own)
    int lfos = std::clamp(int(num("polycombBetaModLfos", 0)), 0, int(scModulation::MAX_LFOS));
    std::vector<float> matrix(size_t(S * T), 0.0f);
    std::vector<int> pol(size_t(S * T), Up);
    ofJson params = j.contains("polycombBetaModParams") && j["polycombBetaModParams"].is_array() ? j["polycombBetaModParams"] : ofJson::array();
    ofJson routes;
    for(const auto& e : params) if(e.is_object() && e.value("key", std::string()) == "@routes") routes = e;
    if(j.contains("polycombBetaModMatrix") && j["polycombBetaModMatrix"].is_array()) {
        const auto m = scModulationMorph::numbers(j["polycombBetaModMatrix"]);
        int rows = 0, cols = 0;
        if(m.size() == size_t(NS * OldTargets)) { rows = NS; cols = OldTargets; }
        else if(m.size() == size_t(S * T)) { rows = S; cols = T; }
        for(int r = 0; r < rows; ++r) for(int c = 0; c < cols; ++c) matrix[size_t(r * T + c)] = m[size_t(r * cols + c)];
        if(rows && routes.is_object())
            for(const auto& [k, v] : std::vector<std::pair<const char*, int>>{{"bipolar", Around}, {"down", Down}})
                if(routes.contains(k) && routes[k].is_array())
                    for(const auto& c : routes[k]) if(c.is_number_integer() && c.get<int>() >= 0 && c.get<int>() < rows * cols)
                        pol[size_t((c.get<int>() / cols) * T + c.get<int>() % cols)] = v;
    }
    ofJson kept = ofJson::array();
    for(const auto& e : params) { const std::string k = e.is_object() ? e.value("key", std::string()) : std::string(); if(k != "@routes" && k != "@span") kept.push_back(e); }
    // the older amounts and LFO settings, then their keys out
    std::map<std::string, float> P;
    for(const auto& [sc, kd] : legacyLfo) P[sc] = num(kd.first, kd.second);
    for(const auto& [sc, kd] : legacyLfo) j.erase(kd.first);
    struct R { int t; float amount; int pol; };
    const float combmix = snd("combmix"), osclevel = snd("osclevel"), level = snd("level"), deltagain = snd("deltagain");
    std::vector<std::pair<int, float>> deltaRoutes;
    for(const auto& [t, sc] : std::vector<std::pair<int, const char*>>{{TPostCut, "postdelta"}, {TOscPitch, "oscdelta"}, {TCombPitch, "combdelta"}})
        if(std::abs(P[sc]) > 1e-9f) deltaRoutes.push_back({t, P[sc]});
    const bool deltaUsed = deltagain > 0 && !deltaRoutes.empty();
    std::vector<R> poly[3];
    if(P["osclfo1"] != 0) poly[1].push_back({TOscLevel, P["osclfo1"] * osclevel, Down});
    if(P["premod1"] != 0) poly[1].push_back({TPreCut, P["premod1"], Up});
    if(P["pretremlfo1"] != 0) poly[1].push_back({TPreLevel, P["pretremlfo1"], Down});
    if(P["posttremlfo1"] != 0) poly[1].push_back({TAmp, P["posttremlfo1"], Down});
    if(P["combmixlfo1"] != 0) {
        const int to = int(std::lround(P["comblfo1to"]));
        if(to == 0) poly[1].push_back({TCombMix, P["combmixlfo1"] * combmix, Down});
        else if(to == 1) poly[1].push_back({TCombWet, P["combmixlfo1"], Down});
        else poly[1].push_back({TCombColor, -127.0f * P["combmixlfo1"], Up});
    }
    if(P["postmod1"] != 0) poly[1].push_back({TPostCut, P["postmod1"], Up});
    if(P["presatlfo1"] != 0) poly[1].push_back({TSat, P["presatlfo1"], Down});
    if(P["fmlfo2"] != 0) poly[2].push_back({TFmDepth, P["fmlfo2"], Up});
    if(P["premod2"] != 0) poly[2].push_back({TPreCut, P["premod2"], Up});
    if(P["osclfo2"] != 0) poly[2].push_back({TOscPitch, P["osclfo2"], Up});
    if(P["comblfo2"] != 0) poly[2].push_back({TCombPitch, P["comblfo2"], Up});
    if(P["combmixmod"] != 0) poly[2].push_back({TCombMix, P["combmixmod"] * combmix, Down});
    if(P["postmod2"] != 0) poly[2].push_back({TPostCut, P["postmod2"], Up});
    const auto& targets = mod.targets();
    auto route = [&](int src, int t, float amount, int p) {
        const float a = amount / targets[size_t(t)].range;
        if(std::abs(a) < 1e-9f) return;
        matrix[size_t(src * T + t)] += a;
        pol[size_t(src * T + t)] = p;
    };
    auto pk = [](int k, const char* n) { return "lfo" + ofToString(k) + n; };
    auto mk = [](int k, const char* n) { return "mono" + ofToString(k) + n; };
    auto f32 = [](double x) { return float(x); };
    auto wrap01 = [](double x) { return x - std::floor(x); };
    auto lfoKey = [](int li, const std::string& name) { std::string n = name; for(auto& ch : n) if(ch == ' ') ch = '_'; return "LFO" + ofToString(li + 1) + "_" + n; };
    std::map<int, int> made;                               // built-in LFO -> slot
    std::map<int, ofJson> settings;                        // slot -> its controls
    auto base = []() {
        return ofJson{{"Ramp", false}, {"Sync", true}, {"Transport", false}, {"Hz", {1.0f}}, {"S&H", {0.0f}}, {"Gain", {1.0f}}, {"Pow", {0.0f}},
            {"BiPow", {0.0f}}, {"Centered", true}, {"Noise", false}, {"Random Same", false}, {"Random Smooth", 0.0f}, {"Seed", 0},
            {"Smooth", 0.0f}, {"Wander", 0.0f}, {"Damp", false}, {"Normalize", false}, {"Symmetry", 0}, {"Shuffle", 0.0f},
            {"Random", 0.0f}, {"Offset", 0.0f}, {"Quantize", 24}, {"Combination", 0.0f}, {"Modulo", 24}, {"Fold", 0}, {"Jitter", 0.0f},
            {"Invert", 0.0f}, {"Spread", 0.0f}, {"Detune", {0.0f}}, {"Detune Curve", 1.0f}, {"Exp", 1.0f}, {"Out Scale", 1.0f},
            {"Out Offset", 0.0f}, {"Steps", 0}, {"Steps Round", false}, {"Sequence", 0}, {"One Value", false}, {"Trigger Mode", 0}, {"Restart Beats", 0.0f}, {"Ramp Power", 1.0f}, {"Phase", 0.0f},
            {"Gated", false}, {"AM", 0.0f}};
    };
    // an ensemble wave: model, round, skew, width, phase shift, rate factor
    struct Wave { int model; float round, skew, width; double shift; int f; };
    auto waveOf = [](int wave, float width) {
        if(wave == 0) return Wave{1, 0.0f, -1.0f, 0.5f, 0.0, 1};
        if(wave == 1) return Wave{1, 0.0f, 1.0f, 0.5f, 0.0, 1};
        if(wave == 2) { const float d = std::clamp(0.5f + 0.5f * width, 0.001f, 1.0f); return Wave{1, 1.0f, 0.0f, d, 0.5 - d * 0.5, 1}; }
        if(wave == 3) return Wave{1, 0.0f, 0.0f, 0.5f, 0.0, 1};
        if(wave == 4) return Wave{1, 0.5f, 0.0f, 0.5f, 0.0, 1};
        if(wave == 5) return Wave{3, 0.5f, 0.0f, 0.5f, 0.0, 2};
        return Wave{4, 0.5f, 0.0f, 0.5f, 0.0, 1};
    };
    auto stepsOf = [](float st) { return st <= 0.5f ? 0 : int(std::min(32.0f, std::round(st) + 1.0f)); };
    auto place = [&]() { if(lfos >= scModulation::MAX_LFOS) return -1; return lfos++; };
    // ── POLY LFO 1 / 2 ──
    for(int k = 1; k <= 2; ++k) {
        std::vector<R> rs = poly[k];
        // Scale / Offset holding it at one level (no AM, no pluck): only what that level adds stays
        const float sc = P[pk(k, "scale")], off = P[pk(k, "offset")];
        const float lo = std::clamp(off + std::min(0.0f, sc), 0.0f, 1.0f), hi = std::clamp(off + std::max(0.0f, sc), 0.0f, 1.0f);
        const bool constant = hi - lo <= 1e-6f && P[pk(k, "am")] <= 0 && !(k == 1 && P["lfo1gated"] > 0.5f);
        if(constant) rs.erase(std::remove_if(rs.begin(), rs.end(), [&](const R& r){ return !((r.pol == Up && lo > 0) || (r.pol == Down && lo < 1)); }), rs.end());
        const bool needed = !rs.empty() || (deltaUsed && !constant && snd(k == 1 ? "deltalfo1" : "deltalfo2") > 0);
        if(!needed) continue;
        const int li = place();
        if(li < 0) { ofLogWarning("polycombBetaBox") << "migrateLfos: no LFO slot left for LFO " << k; continue; }
        made[k] = li;
        auto g = [&](const char* n) { return P[pk(k, n)]; };
        const Wave wv = waveOf(int(std::lround(g("wave"))), g("width"));
        ofJson st = base();
        st["Model"] = wv.model; st["Round"] = {wv.round}; st["Skew"] = {wv.skew}; st["Width"] = {wv.width};
        st["Beats"] = {f32(g("beats") / wv.f)};
        st["Exp"] = f32(std::clamp(double(g("exp")), 0.01, 100.0));
        st["Steps"] = stepsOf(g("steps")); st["Steps Round"] = st["Steps"].get<int>() > 0;
        st["Out Scale"] = sc; st["Out Offset"] = off;
        st["Smooth"] = f32(std::min(4.0, double(g("smooth"))));
        if(wv.model == 3) st["Random Smooth"] = g("rndlp") > 0 ? f32(g("rndlp") / (2000.0 * M_PI)) : 0.0f;
        st["Trigger Mode"] = g("sync") > 0.5f ? 3 : 0;
        if(g("rnd") > 0) { st["Detune"] = {f32(g("rnd") * wv.f)}; st["Detune Curve"] = 2.0f; }
        const int first = k == 1 ? 1 - int(std::lround(P["lfo1index"])) : 0;
        const bool inv = g("inv") > 0.5f;
        const double symm = std::max(1.0f, g("symm"));
        const int wrap = k == 2 ? int(std::lround(std::max(1.0f, g("wrap")))) : 80;
        const double W = double(g("spread")) * wv.f;
        const bool folds = W > 0 && symm < nv - 1 + first;
        double phase = (double(g("phase")) + wv.shift) * wv.f;
        if(folds) {
            const double Wl = W > 24 ? W - nv * std::floor(W / nv) : W;
            st["Fold"] = int(std::lround(symm)); st["Offset"] = float(first); st["Invert"] = inv ? 1.0f : 0.0f;
            st["Modulo"] = wrap < nv ? wrap : 24; st["Spread"] = f32(Wl);
        } else {
            double Wl = W; int jj = 0;
            while(Wl > 24) { Wl -= nv; ++jj; }
            st["Invert"] = inv ? 0.0f : 1.0f; st["Modulo"] = wrap < nv ? wrap : 24; st["Spread"] = f32(Wl);
            phase += (first - 0.5) * Wl / nv + jj * 0.5;
        }
        st["Phase"] = f32(wrap01(phase));
        st["Jitter"] = f32(std::min(1.0, double(g("phrand")) * W / nv));
        if(g("am") > 0) {
            st["AM"] = g("am"); st["AM Wave"] = int(std::lround(g("amwave"))); st["AM Length"] = g("amlen");
            st["AM Phase"] = f32(wrap01(double(g("amphase")) + 0.25 + (k == 2 ? double(g("amlen")) / nv : 0.0)));
            st["AM Power"] = g("ampow"); st["AM Invert"] = g("aminv") > 0.5f;
        }
        if(k == 1 && P["lfo1gated"] > 0.5f) {
            st["Gated"] = true; st["Gate Threshold"] = P["lfo1gthresh"];
            st["Gate Decay"] = f32(double(P["lfo1gdec"]) * 7.0); st["Gate Release"] = f32(double(P["lfo1grel"]) * 7.0);
        }
        settings[li] = st;
        for(const auto& r : rs) route(li, r.t, r.amount, r.pol);
    }
    // ── MONO LFO 1 / 2 ──
    static const std::vector<std::string> dests[3] = {{},
        {"Off", "Post Cut", "FM", "Reso Mix", "Transpose", "Interval", "Pitch", "PWM", "Pre Cut", "Amp", "Ring Mod", "LFO 1 AM Phase", "LFO 2 AM Phase", "Sub Level"},
        {"Off", "Post Cut", "FM", "Reso Mix", "Transpose", "Interval", "Pitch", "PWM", "Pre Cut", "Ring Mod", "LFO 1 AM Phase", "LFO 2 AM Phase", "Sub Level"}};
    for(int k = 1; k <= 2; ++k) {
        const float amt = P[mk(k, "amt")];
        const int d = int(std::lround(P[mk(k, "dest")]));
        const std::string dest = d >= 0 && d < (int)dests[k].size() ? dests[k][size_t(d)] : "Off";
        if(amt <= 0 || dest == "Off") continue;
        std::vector<R> rs;
        if(dest == "Post Cut") rs.push_back({TPostCut, 60 * amt, Up});
        else if(dest == "FM") rs.push_back({TFmDepth, 5000 * amt, Up});
        else if(dest == "Reso Mix") rs.push_back({TCombMix, amt, Up});
        else if(dest == "Transpose") rs.push_back({TTranspose, 24 * amt, Up});
        else if(dest == "Interval") rs.push_back({TInterval, 12 * amt, Up});
        else if(dest == "Pitch") rs.push_back({TPitch, 12 * amt, Up});
        else if(dest == "PWM") rs.push_back({TPwm, 2 * amt, Up});
        else if(dest == "Pre Cut") rs.push_back({TPreCut, 100 * amt, Up});
        else if(dest == "Ring Mod") rs.push_back({TRing, amt, Up});
        else if(dest == "Sub Level") rs.push_back({TSubLevel, amt, Up});
        else if(dest == "Amp") {   // Level + amount x LFO: Level + amount, and a Down route on Level (1 + x) of amount / that
            const float top = level + amt;
            if(top > 0) { j[keyOf("level")] = top; rs.push_back({TLevel, amt / top, Down}); }
        } else {                   // LFO 1 / 2 AM Phase: the AM phase of the slot that LFO took (slots 1 and 2 have targets)
            const auto it = made.find(dest == "LFO 1 AM Phase" ? 1 : 2);
            if(it != made.end() && it->second < 2) rs.push_back({it->second == 0 ? TAm1 : TAm2, -amt, Up});
        }
        if(rs.empty()) continue;
        const int li = place();
        if(li < 0) { ofLogWarning("polycombBetaBox") << "migrateLfos: no LFO slot left for Mono LFO " << k; continue; }
        auto g = [&](const char* n) { return P[mk(k, n)]; };
        const float width = g("width");
        const Wave wv = waveOf(int(std::lround(g("wave"))), width);
        ofJson st = base();
        st["Model"] = wv.model; st["Round"] = {wv.round}; st["Skew"] = {wv.skew}; st["Width"] = {wv.width};
        st["Beats"] = {g("beats")};
        st["Exp"] = f32(std::clamp((1.0 + std::min(width, 0.0f)) + 7.0 * std::max(width, 0.0f), 0.01, 100.0));
        st["Steps"] = stepsOf(g("steps")); st["Steps Round"] = st["Steps"].get<int>() > 0;
        const float e = g("ease");
        if(e > 0) { const double hz = e <= 1 ? 3 - 2.0 * e : 1 - 0.99 * (e - 1); st["Smooth"] = f32(std::min(4.0, 1.0 / std::max(hz, 1e-3))); }
        st["Trigger Mode"] = g("gate") > 0.5f ? 3 : 0;
        st["Phase"] = f32(wrap01(wv.shift));
        st["One Value"] = true;    // one value for all voices: computed once (ModFan<N> copies it)
        // the ensemble's MONO Random / Brown: its fixed sequences (Sequence 1 / 2 Random of MONO LFO 1 / 2, 3 Brown)
        if(wv.model == 3) st["Sequence"] = k; else if(wv.model == 4) st["Sequence"] = 3;
        settings[li] = st;
        for(const auto& r : rs) route(li, r.t, r.amount, r.pol);
    }
    // ── Delta reads the LFOs that were LFO 1 / LFO 2 ──
    const int dA = made.count(1) && deltaUsed ? made[1] + 1 : 0, dB = made.count(2) && deltaUsed ? made[2] + 1 : 0;
    j[deltaA.getEscapedName()] = dA; j[deltaB.getEscapedName()] = dB;
    if(deltaUsed && (dA || dB)) for(const auto& [t, a] : deltaRoutes) route(NS, t, a, Up);
    for(const auto& [li, st] : settings) for(auto it = st.begin(); it != st.end(); ++it) j[lfoKey(li, it.key())] = it.value();
    if(!made.empty()) j[modVoices.getEscapedName()] = 1;
    j["polycombBetaModLfos"] = lfos;
    j["polycombBetaModMatrix"] = matrix;
    ofJson bip = ofJson::array(), down = ofJson::array();
    for(size_t i = 0; i < pol.size(); ++i) { if(pol[i] == Around) bip.push_back(int(i)); else if(pol[i] == Down) down.push_back(int(i)); }
    ofJson rt{{"key", "@routes"}, {"pol", 1}, {"bipolar", bip}};
    if(!down.empty()) rt["down"] = down;
    kept.push_back(rt); kept.push_back(ofJson{{"key", "@span"}});
    j["polycombBetaModParams"] = kept;
    for(const char* k : {"polycombBetaModEnvs", "polycombBetaModExts"}) if(!j.contains(k)) j[k] = 0;
    if(!j.contains("polycombBetaModRandomShared")) j["polycombBetaModRandomShared"] = false;
    j["LFO_Version"] = 2;
}
inline float scPolycombBetaBox::mapValue(const std::string& key) const {
    const auto it = mapByKey.find(key);
    if(it == mapByKey.end() || it->second->kind == MapVector) return 0.0f;
    const auto& m = *it->second;
    return m.kind == pcbPitch::KFloat ? m.f.get() : m.kind == pcbPitch::KInt ? float(m.i.get()) : (m.b.get() ? 1.0f : 0.0f);
}
inline void scPolycombBetaBox::setMapValue(const std::string& key, float v) {
    const auto it = mapByKey.find(key);
    if(it == mapByKey.end() || it->second->kind == MapVector) return;
    auto& m = *it->second;
    if(m.kind == pcbPitch::KFloat) m.f = v; else if(m.kind == pcbPitch::KInt) m.i = int(std::lround(v)); else m.b = v > 0.5f;
}
inline std::vector<float> scPolycombBetaBox::mapVector(const std::string& key) const {
    const auto it = mapByKey.find(key);
    std::vector<float> v = it == mapByKey.end() || it->second->kind != MapVector ? std::vector<float>() : it->second->v.get();
    v.resize(pcbPitch::NV, 0.0f);
    return v;
}
inline void scPolycombBetaBox::setMapVector(const std::string& key, const std::vector<float>& v) {
    const auto it = mapByKey.find(key);
    if(it == mapByKey.end() || it->second->kind != MapVector) return;
    it->second->v = v;
}
// ── The global scale / chord bank ──
inline const std::vector<std::string>& scPolycombBetaBox::tablePrefixes() {
    static const std::vector<std::string> p = [] {
        std::vector<std::string> out = {"Osc_Map_", "Comb_Map_"};
        for(int k = 2; k <= pcbPitch::MAX_STEPS; ++k) out.push_back("Pitch_Step_" + std::to_string(k) + "_");
        return out;
    }();
    return p;
}
inline const std::vector<std::string>& scPolycombBetaBox::legacyScaleNames() {
    static const std::vector<std::string> names = [] {
        auto n = pcbPitch::parseNames(polycombBetaBoxData::scaleNames);
        n.resize(pcbPitch::LIB_ROWS);
        return n;
    }();
    return names;
}
inline void scPolycombBetaBox::loadPitchBank(bool force) {
    const std::filesystem::path dir = ofToDataPath("Supercollider/Pitchclass/", true);
    const std::filesystem::path files[2] = {dir / "scales.txt", dir / "chords.txt"};
    std::filesystem::file_time_type stamps[2]{};
    for(int i = 0; i < 2; ++i) { std::error_code ec; stamps[i] = std::filesystem::last_write_time(files[i], ec); }
    if(!force && bankRead && stamps[0] == bankStamp[0] && stamps[1] == bankStamp[1]) return;
    bankRead = true; bankStamp[0] = stamps[0]; bankStamp[1] = stamps[1];
    for(int i = 0; i < 2; ++i) {
        auto& list = i == 0 ? scaleBank : chordBank;
        list.clear();
        for(const auto& item : chordbox::Engine::parsePitchClassFile(files[i].string())) {
            BankEntry e;
            e.name = (i == 0 ? "Scale: " : "Chord: ") + item.name;
            e.notes = item.values;
            e.bits = pcbPitch::bankBits(item.values);   // (0: notes the map cannot hold; shown, not offered)
            list.push_back(std::move(e));
        }
    }
    syncScaleDropdowns();
}
inline std::string scPolycombBetaBox::bankLabel(const std::string& prefix) const {
    const int bits = int(std::lround(mapValue(prefix + "Bank")));
    if(bits <= 0) return "";
    const auto named = tableNames.find(prefix);
    const BankEntry* first = nullptr;
    for(const auto* list : {&scaleBank, &chordBank})
        for(const auto& e : *list) {
            if(e.bits != bits) continue;
            if(named != tableNames.end() && named->second == e.name) return e.name;
            if(!first) first = &e;
        }
    if(first) return first->name;
    // no longer in the files (or edited there): the saved notes still play
    std::string notes;
    for(float n : pcbPitch::bankNotes(bits)) notes += (notes.empty() ? "" : " ") + ofToString(n);
    if(named != tableNames.end()) return named->second + " (saved: " + notes + ")";
    return "Custom: " + notes;
}
inline std::string scPolycombBetaBox::tableLabel(const std::string& prefix) const {
    const int v = int(std::lround(mapValue(prefix + "Scale")));
    if(v == pcbPitch::USER_TABLE) return "User";
    if(v >= pcbPitch::BANK_TABLE) { const std::string l = bankLabel(prefix); return l.empty() ? "Global bank (none)" : l; }
    const auto& legacy = legacyScaleNames();
    return v >= 0 && v < (int)legacy.size() ? legacy[v] + "  (legacy)" : "?";
}
inline void scPolycombBetaBox::syncScaleDropdowns() {
    for(const auto& prefix : tablePrefixes()) {
        const auto it = mapByKey.find(prefix + "Scale");
        if(it == mapByKey.end()) continue;
        std::vector<std::string> names = legacyScaleNames();
        names.push_back("User");
        const std::string l = bankLabel(prefix);
        names.push_back(l.empty() ? "Global bank" : l);
        const std::string key = it->second->i.getEscapedName();
        dropdowns.set(key, names, controls.published.count(key) ? controls.published[key] : nullptr);
    }
}
inline void scPolycombBetaBox::pickBankEntry(const std::string& prefix, const BankEntry& e) {
    if(e.bits <= 0) return;
    tableNames[prefix] = e.name;
    setMapValue(prefix + "Bank", float(e.bits));
    setMapValue(prefix + "Scale", float(pcbPitch::BANK_TABLE));
    syncScaleDropdowns();
}
inline int scPolycombBetaBox::playedNotes() const {
    return (int(std::lround(mapValue("Osc_Map_Notes"))) == pcbPitch::PlayedNotes ? 1 : 0)
         | (int(std::lround(mapValue("Comb_Map_Notes"))) == pcbPitch::PlayedNotes ? 2 : 0);
}
inline void scPolycombBetaBox::apply(const ofJson& aSaved, const ofJson& bSaved, float t, bool sw) {
    ofJson aScratch, bScratch;
    const ofJson& a = complete(aSaved, aScratch);
    const ofJson& b = complete(bSaved, bScratch);
    auditionStep = 0;   // (a Harmony step held to be heard belongs to the sound that was playing)
    restoring = true;
    for(const auto& c : controls) if(!scSnapshots::isOwnKey(c.key) && !controls.driven(c.key)) {
        auto value = [&](const ofJson& state) -> ofJson {
            if(state.contains(c.key)) return state[c.key];
            return initial.contains(c.key) ? initial[c.key] : c.save();
        };
        c.load(blend(value(a), value(b), t, sw, c.discrete));
    }
    {   // the bank tables' names switch with the tables (discrete, as the map's ints)
        const ofJson& chosen = sw ? b : a;
        tableNames.clear();
        if(chosen.is_object() && chosen.contains("Pitch_Table_Names") && chosen["Pitch_Table_Names"].is_object())
            for(auto it = chosen["Pitch_Table_Names"].begin(); it != chosen["Pitch_Table_Names"].end(); ++it)
                if(it.value().is_string()) tableNames[it.key()] = it.value().get<std::string>();
        syncScaleDropdowns();
    }
    mod.loadMorph(a, b, t, sw, "polycombBetaMod", [this](const std::string& key){ return controls.driven(key); });
    mod.afterLoad();
    mod.refresh();
    restoring = false; sendAll();
}
// "Init": the SynthDef's defaults. The ensemble's presets come as bank files
// (nodeSnapshots/PolycombBetaBox/banks, tools/polycombbeta/BANKS.md).
inline std::vector<ofJson> scPolycombBetaBox::factory() const {
    ofJson j = initSound.empty() ? initial : initSound; j["name"] = "Init";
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
    if(j.contains("polycombBetaBoxPublished") && j["polycombBetaBoxPublished"].is_array()) {   // (a window-only key published before: not again)
        auto& keys = j["polycombBetaBoxPublished"];
        for(auto it = keys.begin(); it != keys.end();) it = it->is_string() && windowOnly(it->get<std::string>()) ? keys.erase(it) : it + 1;
    }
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
