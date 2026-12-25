//
//  scAnalogBox.h
//  ofxOceanodeSuperCollider
//
//  AnalogBox: a polyphonic subtractive synth, N voices -> N channels.
//
//  • The node shows Show, Voices, Channels, Gate, Pitch, Master,
//    Reset and whatever is published. Gate takes Oceanode values and an audio
//    cable at the same time. The dockable window has everything else, in tabs
//    laid out in columns; right-click any control there to type a value,
//    publish it to the node or modulate it.
//  • Per voice (synthdefs/Defaults/AnalogBox): up to 6 oscillators, added at
//    will, each a MorphOsc (ugens/OceanodeAnalog: the LFOs' Width / Skew /
//    Round shape as a band-limited audio oscillator) with octave, semitones,
//    cents, ratio, hard sync to oscillator 1 and FM from any oscillator; noise
//    (with a color), ring 1 x 2 -> up to 4 filters, added at will, in series or
//    in parallel: AnalogFilter (SVF or ladder, 2 or 4 poles, LP / BP / HP /
//    notch, or a comb; drive, saturation, feedback; a high-pass before the
//    first) -> the amp envelope (VCA).
//  • Modulation: the shared system (scModulation): LFOs, envelopes, velocity,
//    a random value per note, external inputs and the voice index, routed to
//    13 targets by a matrix (and any other control: right-click, Modulate).
//  • Effects after the voices, at the speaker count: sine shaper, saturation,
//    ring modulator, frequency shifter, chorus, EQ, echo, SpaceMaster reverb (each created the
//    first time it is switched on, paused once its tail is over).
//  • Snapshots and a factory collection, as PolyComb's.
//

#pragma once
#include "../shared/scVoiceCountMorph.h"

#include "../../../scNode.h"
#include "../shared/scKeyboardPiano.h"
#include "../../../serverManager.h"
#include "ofxSCSynth.h"
#include "ofxSCBus.h"
#include "ofxSCGroup.h"
#include "../../../ui/scEQEditor.h"
#include "../shared/scModulation.h"
#include "../../../ui/scTimelineMenu.h"
#include "../shared/scSnapshots.h"
#include "../shared/scBoxMacroMorph.h"
#include "../shared/scBoxPinMorph.h"
#include "../shared/scAmpMorph.h"
#include "../../../ui/scDropdowns.h"
#include "../shared/scAudioParam.h"
#include "../../../timing/scScheduledInputs.h"
#include "../../../audio/scSynthControlBatch.h"
#include "imgui.h"
#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "../shared/scBoxWidgets.h"

#include "../../../integration/scAssistantControls.h"
class scAnalogBox : public scNode, public scAssistantControls {
    scKeyboardPiano keyboardPiano;
public:
    // The composition assistant sets the window's controls and matrix routes (scAssistantControls.h)
    ofAbstractParameter* assistantControl(const std::string& key, int pad) override {
        if(pad == 0) for(auto& c : controls) if(c.key == key) return c.param;
        return nullptr;
    }
    std::vector<std::string> assistantControlKeys(int) override {
        std::vector<std::string> keys;
        for(const auto& c : controls) keys.push_back(c.key);
        return keys;
    }
    bool assistantRoute(int source, int target, float amount, float& previous) override {
        if(source < 0 || source >= NUM_SOURCES || target < 0 || target >= NUM_TARGETS) return false;
        previous = matrixCell(source, target);
        setMatrixCell(source, target, amount);
        return true;
    }
    std::vector<std::string> assistantRouteTargets() override {
        return {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise", "Cutoff", "Reso", "Drive", "Filter Fb", "Amp", "Pan",
                "Cutoff 2", "Reso 2", "Cutoff 3", "Reso 3", "Cutoff 4", "Reso 4"};
    }
    // its window (SC Mixer Pro's "Go to origin synth window" opens and focuses it)
    std::string getWindowTitle() override { return "AnalogBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &showWindow; }
private:
public:
    static constexpr int MAX_VOICES = 16;
    static constexpr int MAX_OSCS = 6;
    static constexpr int MAX_FILTERS = 4;
    static constexpr int NUM_LFOS = scModulation::MAX_LFOS;
    static constexpr int NUM_ENVS = scModulation::MAX_ENVS;
    static constexpr int NUM_EXT = scModulation::MAX_EXT;
    static constexpr int NUM_SOURCES = scModulation::NUM_SOURCES;
    static constexpr int SRC_ENV = scModulation::SRC_ENV, SRC_VEL = scModulation::SRC_VEL, SRC_RND = scModulation::SRC_RND,
                         SRC_EXT = scModulation::SRC_EXT, SRC_VOICE = scModulation::SRC_VOICE;
    // (new targets go at the end: presets keep the matrix by index)
    enum Target { TPitch, TSlave, TWidth, TSkew, TRound, TFm, TNoise, TCut, TRes, TDrive, TFb, TAmp, TPan,
                  TCut2, TRes2, TCut3, TRes3, TCut4, TRes4, NUM_TARGETS };
    enum Stage { StShaper, StSat, StRing, StShift, StComb, StChorus, StEq, StEcho, StRvb, NumStages };

    explicit scAnalogBox(std::vector<serverManager*> servers);
    ~scAnalogBox();

    void setup() override;
    void update(ofEventArgs&) override;
    void draw(ofEventArgs&) override;
    void setBpm(float bpm) override;
    void activate() override;
    void deactivate() override;
    void applyGraphSuspended(ofxSCServer* server, bool suspended) override;
    // A published LFO output is read back from the server: keep running
    bool keepsGraphAlive() const override { return modulation.hasLfoOutputs(); }

    void buildSynth(ofxSCServer* s) override;
    void createSynth(ofxSCServer* s) override;
    void free(ofxSCServer* s) override;
    void moveSynthBefore(ofxSCServer* s, int nodeID) override;
    int  getLastSynthID(ofxSCServer* s) override;
    void setOutputBus(ofxSCServer* s, int idx, int bus) override;
    int  getOutputBusIndex(ofxSCServer* s, int idx) override;
    void setInputBus(ofxSCServer* s, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* s, int targetBus) override;
    void resendParametersForNRT() override;

    void presetSave(ofJson& j) override;
    void loadBeforeConnections(ofJson& j) override;
    void presetRecallAfterSettingParameters(ofJson& j) override;
    // MacroMixer: the sound saved in "analogBox*" blends on the running synths
    // through the snapshot morph (applyState); Voices switches half way.
    MorphKeys morphKeys() const override;
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override { macroMorph.apply(snaps, t, switched); }
    void morphEnd(bool completed) override { macroMorph.end(snaps, completed); }
    // Published pins follow the saved patch (scBoxPinMorph)
    std::vector<std::string> morphPins(const ofJson& saved) const override { return pinMorph.pins(saved); }
    bool morphPinValue(const ofJson& saved, const std::string& name, ofJson& value) const override { return pinMorph.value(saved, name, value); }
    void morphPinsBegin(const ofJson& target) override { pinMorph.begin(target, publishedKeys, [this](const std::string& k){ publish(k); }); }
    void morphPinsEnd(bool completed) override { pinMorph.end(completed, publishedKeys, [this](const std::string& k){ unpublish(k); }); }
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // Gate / Pitch, one note per voice (timeline piano rolls)
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override;
#endif

private:
    // ── Per server: a root group, one subgroup per slot (in this order) ─────
    static constexpr int W = 16;                       // every voice bus is 16 wide
    static constexpr int VIS_PAN = W;                  //   the voices' positions
    static constexpr int VIS_CUT = 2 * W;              //   their cutoffs (notes), then resonances (W each)
    enum Slot { SlGate, SlSrc, SlRoute, SlPitch, SlOsc, SlOscLast = SlOsc + MAX_OSCS - 1, SlNoise, SlFilter, SlAmp,
                SlSpread, SlFx, SlFxLast = SlFx + NumStages - 1, NumSlots };
    struct Fx { ofxSCSynth* synth = nullptr; ofxSCBus* in = nullptr; bool running = false; float offAt = -1.0f;
                scSynthControlBatch::Cache sent; };   // what its synth was last sent (cleared with it)
    using Sent = scSynthControlBatch::Cache;
    // an oscillator synth on its way out (swapped ABOsc <-> ABOscMorph): faded by \presence, then freed
    struct Retiring { ofxSCSynth* synth = nullptr; float freeAt = 0.0f; };
    // One bank normally. Channel Detune fans out only the oscillator and
    // audio chain. Gate allocation, pitch, modulation and inserts stay shared.
    struct VoiceBank {
        ofxSCBus* panScratch = nullptr;
        float offset = 0; // -0.5 .. +0.5 of the requested cents span
        // 1: silent voices sleep in the oscillators / filters (\sleep): set with
        // the VCA / Drone values sendAmp gives this bank's ABAmp, so they always agree
        float sleep = 0;
        std::array<ofxSCSynth*, MAX_OSCS> osc{};        // ABOsc, one per oscillator in use
        std::array<bool, MAX_OSCS> oscMorph{};          //   true: it is ABOscMorph (two MorphOscs, Sync morphing)
        std::vector<Retiring> retiring;                 // swapped-out oscillators, fading
        // per synth, the controls last sent (only changes go out; cleared when its synth is new / freed)
        std::array<Sent, MAX_OSCS> oscSent;
        std::array<Sent, MAX_FILTERS> filterSent;
        Sent noiseSent, ringSent;
        ofxSCSynth* noise = nullptr;                    // ABNoise (while its level is up)
        ofxSCSynth* ring = nullptr;                     // ABRing (two oscillators, its level up)
        ofxSCSynth* filter = nullptr;                   // ABFilter (filter 1)
        std::array<ofxSCSynth*, MAX_FILTERS - 1> moreFilters{};   // filters 2.. (in use)
        std::array<ofxSCBus*, MAX_FILTERS - 1> chainBus{};        // audio: in series, filter k's output
        ofxSCSynth* amp = nullptr;                      // ABAmp
        ofxSCSynth* spread = nullptr;                   // PolyCombSpread<C>
        ofxSCBus* mixBus = nullptr;                     // audio: the oscillators, noise, ring
        std::array<ofxSCBus*, MAX_OSCS> raw{};          // audio: each oscillator alone (FM, ring)
        std::array<ofxSCBus*, MAX_OSCS> freq{};         // control: each oscillator's frequency (sync)
        ofxSCBus* filtBus = nullptr;                    // audio: the filter's output
        ofxSCBus* voiceBus = nullptr;                   // audio: the voices, to the spreader
    };
    struct ServerState {
        ofxSCGroup* root = nullptr;
        std::array<ofxSCGroup*, NumSlots> groups{};
        bool created = false;
        ofxSCServer* server = nullptr;
        bool modCreated = false;
        ofxSCSynth* gateS = nullptr;                    // ModGate: gates, velocity, random
        ofxSCSynth* pitchS = nullptr;                   // ABPitch
        std::vector<VoiceBank> banks;
        std::array<Fx, NumStages> fx;
        ofxSCBus* gateBus = nullptr;                    // audio: the gates
        ofxSCBus* noteBus = nullptr;                    // control, 2W: the note (modulated), the note before
        ofxSCBus* poolPitch = nullptr;                  // audio: the pool voices' pitches (ABGateAlloc)
        ofxSCBus* visBlock = nullptr;                   // control: positions, cutoffs, resonances (the window)
        int outBus = -1;
        int builtVoices = 0, builtChannels = 0;
    };
    std::vector<serverManager*> servers;
    std::map<ofxSCServer*, ServerState> states;
    // Gate, Pitch: Oceanode values or audio cables
    scAudioParam gateIn, pitchIn;
    void refreshOutputs() { for(auto& output : outputs) output = output; }

    // ── Publishable controls (the window's) ──────────────────────────────────
    struct Control {
        std::string key, name;
        ofAbstractParameter* param = nullptr;
        std::function<std::shared_ptr<ofxOceanodeAbstractParameter>()> add;
        std::function<ofJson()> save;
        std::function<void(const ofJson&)> load;
    };
    std::vector<Control> controls;
    std::map<std::string, std::shared_ptr<ofxOceanodeAbstractParameter>> published;
    std::vector<std::string> publishedKeys;
    scTimelineMenu timeline;              // "Add to Timeline" from the window
    bool publishedSeparator = false;
    template<typename T> void reg(ofParameter<T>& p, std::function<void()> send);
    void publish(const std::string& key);
    void unpublish(const std::string& key);
    bool isConnected(const std::string& key) const;
    void publishMenu(const std::string& key);
    void publishedUnderline(const std::string& key) const;

    // ── Engine ───────────────────────────────────────────────────────────────
    // Voices: the gate / pitch inputs (gate level carries velocity). Gated, with Extra Voices, the
    // synth runs a pool of min(16, 2 x Voices) voices (ABGateAlloc hands each
    // new note the next one): a note never restarts a voice still releasing
    int nIn() const { return voices.get(); }
    bool allocating() const { return extraVoices.get() && !droning() && voices.get() < MAX_VOICES; }
    int n() const { return allocating() ? std::min(MAX_VOICES, 2 * voices.get()) : voices.get(); }
    std::vector<float> oscillatorWeights;
    int oscillatorCapacity=0;
    float oscillatorRetireAt=-1;
    int oscs() const { return std::clamp(std::max(oscCount.get(),oscillatorCapacity), 1, MAX_OSCS); }
    float oscillatorPresence(int index) const {
        return oscillatorWeights.empty()?1.0f:scVoiceCountMorph::presence(oscillatorWeights,index);
    }
    std::string def(const std::string& name) const { return name + ofToString(n()); }
    int src(const ServerState& st, int s) const;
    int mod(const ServerState& st, int t) const;
    void forStates(const std::function<void(ofxSCServer*, ServerState&)>& f);
    void sendVec(ofxSCSynth* s, const std::string& name, const std::vector<float>& v);
    void sendGate(ServerState& st, bool notesOnly=false, bool pitchOnly=false);
    void sendPitch(ServerState& st);
    int bankCount() const;
    void syncBanks(ServerState& st);
    void releaseBank(ofxSCServer* server, VoiceBank& bank, bool freeNodes);
    void updateBank(ServerState& st, VoiceBank& bank);
    void sendOsc(ServerState& st, int k);
    void sendOsc(ServerState& st, VoiceBank& bank, int k);
    // Sync crossfade: ABOscMorph (free + synced MorphOsc) only while Sync's activation is
    // between 0 and 1 (and SYNC_SETTLE after, for the def's 0.03 s lag); else ABOsc (one)
    static constexpr float SYNC_SETTLE = 0.15f, SWAP_FADE = 0.1f, SWAP_FADE_IN = 0.03f;
    std::array<float, MAX_OSCS> syncMorphUntil{};
    bool syncMorphing(int k);
    void swapOsc(ofxSCServer* server, ServerState& st, VoiceBank& bank, int k, bool morph);
    void retireOscs(VoiceBank& bank, bool all);
    void clearSent(ServerState& st);
    void sendNoise(ServerState& st);
    void sendNoise(ServerState& st, VoiceBank& bank);
    void sendRing(ServerState& st);
    void sendRing(ServerState& st, VoiceBank& bank);
    void sendFilter(ServerState& st);           // every filter (and its buses: series / parallel)
    void sendFilterK(ServerState& st, VoiceBank& bank, int k);
    int filters() const { return std::clamp(filterCount.get(), 1, MAX_FILTERS); }
    void sendAmp(ServerState& st);
    void sendAmp(ServerState& st, VoiceBank& bank);
    void sleepControls(ServerState& st, VoiceBank& bank, scSynthControlBatch& updates);
    void sendSpread(ServerState& st);
    void sendSpread(ServerState& st, VoiceBank& bank);
    bool noiseWanted() const;
    bool ringWanted() const;
    void updateParts(ofxSCServer* server, ServerState& st);    // oscillators, noise, ring: as many as wanted
    void createAll(ofxSCServer* server, ServerState& st);
    void freeSynths(ServerState& st);
    void freeAll(ofxSCServer* server, ServerState& st);
    void ensureBuses(ofxSCServer* server, ServerState& st);
    void rebuildAll();
    void rebuildOutput();
    std::vector<float> panPositions() const;

    // ── Effects ──────────────────────────────────────────────────────────────
    float stageOn(int s) const;
    std::string stageDef(int s) const;
    float stageTail(int s) const;
    float echoDelaySec() const;
    void sendStage(int s, ServerState& st);
    void sendStageAll(int s);
    void updateStages(ofxSCServer* server, ServerState& st);
    void routeChain(ServerState& st);
    void requireSynthdefs();

    // ── Node parameters ──────────────────────────────────────────────────────
    ofParameter<bool> showWindow;
    ofParameter<int> voices, outChannels;
    ofParameter<int> spreadMode, spreadLayout;
    // Channel Detune: how many detuned copies of the voice chain (0: one per
    // output channel, as before it existed: older presets recall 0)
    ofParameter<int> detuneCopies;
    ofParameter<float> spreadWidth, spreadCenter;
    ofParameter<std::vector<float>> panP;
    ofParameter<std::vector<float>> gate, pitch;
    scScheduledInputs noteInputs;    // the timeline's notes, timetagged
    ofParameter<float> master;
    ofParameter<void> resetLFOs;

    // ── Voice ────────────────────────────────────────────────────────────────
    ofParameter<bool> drone;
    ofParameter<bool> extraVoices;
    int sentDrone = -1;
    bool droning() const;
    void sendEnvMode(bool force = false);
    // no amp envelope of its own: an envelope routed to Amp is the VCA (else it drones)
    bool vcaOn() const;
    bool ampDirty = false;
    // Snapshot morph frames: the listeners mark what changed, morphChanged sends it once
    bool pitchDirty = false, spreadDirty = false, gateDirty = false;
    unsigned stageDirty = 0;
    void flushMorphSends();
    scAmpMorph ampMorph;                  // Drone / envelope VCA paths blend across morphs
    ofParameter<float> velSens, glide, vibRate, vibRand, vibAmt, drift;
    ofParameter<std::vector<float>> transpose, detune;
    // ── Oscillators ──────────────────────────────────────────────────────────
    ofParameter<int> oscCount;
    struct Osc {
        ofParameter<int> oct, fmFrom;
        ofParameter<float> semi, fine, channelDetune, ratio, skew, round, width, noise;
        ofParameter<bool> centered, sync;
        ofParameter<std::vector<float>> level, fm;
    };
    std::array<Osc, MAX_OSCS> osc;
    ofParameter<std::vector<float>> noiseLevel, ringLevel;
    ofParameter<float> noiseColor;
    // ── Filter ───────────────────────────────────────────────────────────────
    ofParameter<bool> filterOn;
    ofParameter<int> fMode, fType;
    ofParameter<std::vector<float>> cutoff, res;
    ofParameter<float> keyTrack, fDrive, fSat, fFeedback, hpf, fLevel;
    ofParameter<int> filterCount, filterRouting;          // 1..4; 0 series, 1 parallel
    struct MoreFilter {
        ofParameter<bool> on;
        ofParameter<int> mode, type;
        ofParameter<std::vector<float>> cutoff, res;
        ofParameter<float> keyTrack, drive, sat, feedback, level;
    };
    std::array<MoreFilter, MAX_FILTERS - 1> moreF;
    // filter k's settings (0: the first's own parameters)
    struct FilterRef {
        ofParameter<bool>* on; ofParameter<int>* mode; ofParameter<int>* type;
        ofParameter<std::vector<float>>* cutoff; ofParameter<std::vector<float>>* res;
        ofParameter<float>* keyTrack; ofParameter<float>* drive; ofParameter<float>* sat;
        ofParameter<float>* feedback; ofParameter<float>* level;
    };
    FilterRef filterRef(int k);
    void drawFilterCard(int k, float w);
    // ── Modulation ───────────────────────────────────────────────────────────
    scModulation modulation;
    // ── Effects ──────────────────────────────────────────────────────────────
    ofParameter<bool> shaperOn, satOn, ringFxOn, chorusOn, shiftOn, shiftBoth;
    ofParameter<float> shiftHz, shiftSpread, shiftFeed, shiftDelay, shiftTone, shiftMix;
    // Comb: a comb filter at a pitch, or one per voice at its note (Follow), + coarse / fine
    ofParameter<bool> combOn, combFollow;
    ofParameter<float> combPitch, combCoarse, combFine, combDecay, combTone, combMix;
    ofParameter<float> shaperDrive, shaperMix;
    ofParameter<float> satDrive, satBias, satTone, satOutput, satMix;
    ofParameter<float> ringFreq, ringSpread, ringMix;
    ofParameter<float> chorusRate, chorusDepth, chorusDelay, chorusSpread, chorusMix;
    ofParameter<bool> eqOn;
    ofParameter<float> eqGain[5], eqFreq[5], eqShape[5];
    scEQEditor eqEditor;
    ofParameter<bool> echoOn, echoBeats;
    ofParameter<int> echoFilter;
    ofParameter<float> echoDelay, echoBeatVal, echoFeed, echoCutoff, echoResonance, echoPingPong, echoMix;
    ofParameter<bool> rvbOn;
    ofParameter<float> rvbMix, rvbDecay, rvbSize, rvbPredelay, rvbLate, rvbSpread, rvbLowpass,
                       rvbHiDamp, rvbLoDamp, rvbModRate, rvbSpin, rvbWander;

    // ── State ────────────────────────────────────────────────────────────────
    float currentBpm = 120.0f;
    std::vector<float> visValues;
    float nextVisRead = 0.0f;
    bool restoring = false;
    ofEventListeners listeners;

    // ── Window ───────────────────────────────────────────────────────────────
    void drawWindow();
    void drawOscTab(float w);
    void drawOscCard(int k, float w);
    void drawFilterTab(float w);
    void drawFxTab(float w);
    void drawPanTab(float w);
    int panDragVoice = -1;
    void sliderVec(ofParameter<std::vector<float>>& p, const char* label, float w, const char* fmt = "%.2f", bool log = false);
    void syncDropdowns();
    std::array<int, 1 + MAX_FILTERS> dropdownSignature{};   // oscs(), comb filters: what the lists were built for
    bool dropdownSignatureValid = false;
    scBoxWidgets ui;   // the window's widgets (shared/scBoxWidgets.h); its labelW is the label column
    float matrixCell(int source, int target) const;
    void setMatrixCell(int source, int target, float v);

    // ── Snapshots (scSnapshots, shared by the synths) ──
    scSnapshots snaps;
    scDropdowns dropdowns;   // the combos' names (a published combo is a dropdown)
    ofJson defaultSnap;                   // the factory snapshots start from it
    scBoxMacroMorph macroMorph;           // a MacroMixer morph: the start, the arrival
    scBoxPinMorph pinMorph{"analogBoxPublished", "analogBox"};   // a MacroMixer morph: pins it published, the arrival's
    ofJson snapshotOf(const ofJson& saved) const;   // a saved patch as a snapshot
    bool snapExcluded(const std::string& key) const;
    bool drivenByConnection(const std::string& key) const;
    ofJson captureSnapshot() const;
    void applyState(const ofJson& a, const ofJson& b, float t, bool sw);   // sw: switches take b's
    // applyState's work per snapshot pair (see there): the migrated pair, and
    // its pinned controls for one side of t and one set of driven selectors
    struct MorphPairCache {
        unsigned stamp = 0;
        const ofJson* aSaved = nullptr;
        const ofJson* bSaved = nullptr;
        ofJson a, b;
        bool pinned = false;
        int side = -1;
        unsigned revision = 0;
        std::vector<char> pinBlocked;
        ofJson ca, cb, oscA, oscB;   // controls (with the newer defaults), and for the oscillator count
    } morphCache;
    int morphCacheDepth = 0;
    std::vector<ofJson> factorySnapshots() const;
};
