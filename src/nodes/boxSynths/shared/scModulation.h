//
//  scModulation.h
//  ofxOceanodeSuperCollider
//
//  The modulation shared by the synth nodes (PolyComb, SampleBox, ...): LFOs,
//  envelopes and external sources, added one by one, routed to the node's
//  targets by a matrix.
//
//  • Server side: small synths from synthdefs/Defaults/Modulation, N voices
//    wide: ModLfo<N> and ModEnv<N> (the sources, each writing its own bus in
//    the source block) and one ModRoute<N> per routed matrix cell (source *
//    amount * the target's range, added into the target's bus in the
//    modulation block). Nothing is created that is not used; a target left
//    without routes is zeroed. The node reads its targets' buses (W wide,
//    N channels used) and writes the gates (audio, N) the envelopes follow,
//    and the velocity / random sources if it has them.
//  • Node side: the parameters (publishable through the node's own
//    registry), the LFOs' per-voice phase offsets (Oceanode's indexer), the
//    tabs (Envelopes, LFOs, Routing) and the "Modulate with" right-click
//    entries for the node's target controls.
//
//  Sources: LFO 1-8, Env 1-4, Velocity, Random, Ext 1-8, Voice.
//

#pragma once

#include "ofMain.h"
#include "scModulationMorph.h"
#include "../../../timing/scTransportSync.h"
#include "scGeneratorMorph.h"
#include "ofxOceanodeShared.h"
#include "ofxSCServer.h"
#include "ofxSCSynth.h"
#include "ofxSCBus.h"
#include "baseIndexer.h"
#include "imgui.h"
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "scRamp.h"

class scMorphPolicies;
class ofxOceanodeNodeModel;
class ofxOceanodeAbstractParameter;

class scModulation {
public:
    static constexpr int MAX_LFOS = 8, MAX_ENVS = 4, MAX_EXT = 8, W = 16;
    static constexpr int NUM_SOURCES = MAX_LFOS + MAX_ENVS + 2 + MAX_EXT + 1;
    static constexpr int SRC_ENV = MAX_LFOS, SRC_VEL = MAX_LFOS + MAX_ENVS, SRC_RND = SRC_VEL + 1,
                         SRC_EXT = SRC_RND + 1, SRC_VOICE = SRC_EXT + MAX_EXT;
    // room for a host's own sources after the built-in ones (extraSources)
    static constexpr int MAX_EXTRA_SOURCES = 4, MAX_SOURCES = NUM_SOURCES + MAX_EXTRA_SOURCES;

    // An LFO route adds 0..1 x amount up from the control's value by default;
    // a route set Bipolar (right-click its matrix cell) swings around it.
    // unipolar: the target's routes in presets saved before routes had a
    // polarity were unipolar already (positions: +1 reaches the end)
    // range: what amount 1 moves the target by (its control's whole span).
    // legacyRange: the range saves made before targets spanned their controls
    // used (0: unchanged); their amounts are rescaled at load to sound the same.
    struct Target { std::string name; float range; std::string unit; bool unipolar = false; float legacyRange = 0.0f; };
    // What the module needs from its node
    struct Host {
        ofxOceanodeNodeModel* node = nullptr; // optional live LFO output pins
        // registers a parameter in the node's publishable registry; send runs on every change
        std::function<void(ofParameter<float>&, std::function<void()>)> regF;
        std::function<void(ofParameter<int>&, std::function<void()>)> regI;
        std::function<void(ofParameter<bool>&, std::function<void()>)> regB;
        std::function<void(ofParameter<std::vector<float>>&, std::function<void()>)> regV;
        std::function<void(const std::string& key)> publishMenu;          // the right-click menu of a control
        std::function<void(const std::string& key)> publishedUnderline;
        std::function<void(const std::string& key)> unpublish;
        std::function<const std::vector<std::string>&()> publishedKeys;
        std::function<int()> voices;                                      // N
        // any control of the node by key (for "Modulate" on every control); null: not modulatable
        std::function<ofAbstractParameter*(const std::string& key)> control;
        // Resend voice controls even when only voices after the first changed.
        std::function<void()> voiceParamsChanged;
        // A control registered after setup (a Routing cell's parameter): hosts
        // that build their publish registry once (GrainBox) rebuild it here
        std::function<void()> registryChanged;
    };

    scModulation() = default;
    ~scModulation();
    void saveLfoOutputs(ofJson& j) const;
    void loadLfoOutputs(const ofJson& j); // before restoring node connections
    bool hasLfoOutputs() const;
    // Set before setup: each LFO also gets "across partials" phase controls
    // (Partial Spread, Partial Random), for a node that runs its own copies of
    // the LFOs per partial (AdditiveBox) with lfoTable / lfoRate / lfoPhase
    bool partialLfos = false;
    float defaultEnvSustain = 0.0f; // set before setup; amplitude envelopes normally sustain
    bool envelopeStages = false; // opt in to pre-delay and peak hold controls
    bool unifiedLfoModels = false; // PolyComb: Off / Classic / Noise / Random
    // Set before setup: the ensemble LFO controls (PolycombBetaBox: the Reaktor PolyComb's POLY / MONO LFOs as
    // ordinary LFOs). Each LFO card then also offers, all neutral at their defaults: the model Brown (a smooth curve
    // through one random value per cycle), the trigger "Restart" (a note restarts the cycle, the output runs on
    // through the release; retrigger() is a note without a gate edge), Exp (the wave to a power), Steps Round (Steps to
    // the nearest level instead of the level below), Out Scale / Offset
    // (held in 0..1), Detune Curve (the per voice random rate to a power), Fold and Jitter (below), AM across the
    // voices and Gated (a pluck each time the LFO rises through a threshold). An LFO that sets any of them runs
    // ModLfoXE (synthdefs/Defaults/Modulation/modulationRandom.scd); the others ModLfoX, as every other host's.
    //   Fold > 0: the voices' phase offsets by the ensemble's law instead of the indexer: voice i (0 .., from the last
    //   with Invert >= 0.5) + Offset, folded back at Fold (0, 1 .. Fold, Fold - 1 ..), wrapped at Mod, x Spread / N.
    //   Jitter: each voice a fixed random phase offset in -Jitter .. Jitter cycles (Seed > 0: the same every time).
    //   One Value: the LFO computed once and copied to every voice (ModFan<N>): a mono LFO's cost.
    //   Sequence (Random / Brown models): a fixed built-in sequence instead of the hash: 1 / 2 the PolyComb MONO LFO 1 / 2
    //   Random levels, 3 its Brown levels, read on from the synth's start through restarts (the ensemble's).
    bool ensembleLfos = false;
    // An LFO's AM phase as a matrix target: the host's target index for LFO li's AM phase (-1: none). The LFO reads
    // that target's bus (a block late) and adds it to AM Phase.
    std::function<int(int li)> amPhaseTarget;
    // A note without a gate edge (a new pitch while the gate is open): LFOs in trigger mode Restart start again
    void retrigger();
    // Set before setup: the most voices the node can have (the indexer ranges; GrainBox: 500)
    int maxVoices = 16;
    // The bus stride of every source and target: as many voices as the host
    // can have. W (16) for every host but PolyComb (32). Set before create().
    int busWidth = W;
    // Set before create: the buses as wide as the voices (CHUNK steps, at
    // least W), allocated again when the count changes (GrainBox: up to 512)
    bool fitBusWidth = false;
    // The widest Mod* defs: more voices run several copies, CHUNK voices each
    static constexpr int CHUNK = 32;
    // A host's own sources after the built-in ones (PolyComb: "Delta"): matrix
    // rows NUM_SOURCES..., written by the host on sourceBus(server, NUM_SOURCES + k).
    // Set before setup(). None: the layout every other host has.
    std::vector<std::string> extraSources;
    int sourceCount() const { return NUM_SOURCES + std::min((int)extraSources.size(), (int)MAX_EXTRA_SOURCES); }
    // Set before setup: appended to every parameter's name (GrainBox's engines: " 2"...)
    std::string nameSuffix;
    // How many LFOs / envelopes / external sources the node runs (the "+ Add" buttons stop there)
    int maxLfos = MAX_LFOS, maxEnvs = MAX_ENVS, maxExts = MAX_EXT;
    // Set before setup: GrainBox's extras per LFO: "Smp" (the cycle in
    // lengths of the sample region: regionSec()) and "Steps" (quantize)
    bool grainExtras = false;
    std::function<float()> regionSec;
    // A node that runs the sources itself (no create()): its live values for the window
    std::function<float(int source, int voice)> liveHook;
    // An LFO the node runs per partial (AdditiveBox): its value now on each partial
    // (0..1, voice 1), drawn as the card's bars instead of the voices'; empty: per voice
    std::function<std::vector<float>(int lfo)> partialBars;
    // A route the node runs itself: no ModRoute for it (AdditiveBox: LFO ->
    // per-partial targets, run inside the voices)
    std::function<bool(int source, int target)> skipRoute;
    // Anything an own LFO copy depends on changed (an LFO setting, the matrix,
    // the tempo, a reset, a preset)
    std::function<void()> changed;
    // Hosts with a latched Go action may release it at a Ramp's audio-clock end.
    std::function<void()> stopGo;
    // Hosts whose Gate switches the effect (GrainFxBox): every Ramp's trigger
    // is fixed to this (2 = Gate / Go, 0 = free running) and the Ramp card
    // hides Trigger / Restart. -1: each Ramp's own setting.
    void setRampTrigger(int mode);
    // perVoiceLfo: each voice its own LFO phase (the indexer); false: one LFO for all
    void setup(Host host, std::vector<Target> targets, bool perVoiceLfo, bool hasVelocity, bool hasRandom);

    // ── Server side ──────────────────────────────────────────────────────────
    // the node's groups for the sources and for the routes (sources before
    // routes; the node reads the targets after, or a block later); gateBus:
    // an audio bus of N gates the envelopes follow
    void create(ofxSCServer* server, int sourceGroup, int routeGroup, int gateBus);
    void free(ofxSCServer* server, bool sendFree = true);     // the synths and buses
    // Transfer a running, identically configured voice bank without restarting
    // its LFOs/envelopes. Frontend parameter bindings remain with this module.
    bool hasVoiceBank(ofxSCServer* server, int voices) const;
    bool adoptServerState(scModulation& source, ofxSCServer* server);
    void rebuild(ofxSCServer* server);                        // a new voice count: the synths again
    void setGateBus(ofxSCServer* server, int gateBus);
    int targetBus(ofxSCServer* server, int target) const;     // W wide, N channels used
    int sourceBus(ofxSCServer* server, int source) const;
    void resend();                                            // everything again (NRT)
    void sendChanged();                                       // morph frames: only values the server needs
    void setBpm(float bpm);
    bool followsTransport(int li) const {return lfoTransport[li].get() && lfoSync[li].get() && !lfoRegion[li].get();}
    int transportBus(ofxSCServer* server) const;
    float lfoCyclesPerBeat(int li,int voice=0) const;
    // a positive Seed always replays its sequence each loop; Seed 0 chooses
    bool lfoRepeatsLoop(int li) const {return lfoRandomRepeat[li].get() || lfoSeed[li].get()>0;}
    float lfoHoldCyclesPerBeat(int li) const {return lfoSampleHold(li)*60.0f/std::max(1.0f,currentBpm);}
    void resetLfos();
    void voicesChanged();                                     // a new voice count (no server synths: GrainBox)
    int resets() const { return resetCounter; }
    bool isRamp(int li) const {return lfoRamp[li].get();}
    bool rampEnabled(int li) const {return lfoRampEnabled[li].get();}
    int rampEnding(int li) const {return lfoRampEnd[li].get();}
    int rampBounds(int li) const {return lfoRampBounds[li].get();}
    float rampTail(int li) const {return scRamp::tail(lfoRampFrom[li].get(),lfoRampTo[li].get(),lfoRampCurve[li].get(),lfoRampRate[li].get(),lfoPow[li].get().empty()?0:lfoPow[li].get()[0],lfoBiPow[li].get().empty()?0:lfoBiPow[li].get()[0]);}
    int lfoTriggerMode(int li) const { return lfoTrigger[li].get(); }
    float lfoRestartSeconds(int li) const { return lfoRestartBeats[li].get()*60.0f/std::max(1.0f,currentBpm); }
    // The LFOs for a node's own copies (first value of vector settings)
    std::vector<float> lfoTable(int li, int size) const;      // one cycle, 0..1, last point = first
    float lfoRate(int li, int voice) const;                   // Hz
    float lfoPhase(int li, int voice) const;                  // start phase + the voice's offset
    float lfoPartialSpread(int li) const { return lfoPSpread[li].get(); }
    float lfoPartialRandom(int li) const { return lfoPRand[li].get(); }
    float lfoInitPhase(int li) const { return lfoInit[li].get(); }
    float lfoVoiceOffset(int li, int voice) const;            // the indexer's offset of a voice
    std::vector<float> lfoVoiceOffsets(int li) const;         // every voice's
    float lfoSampleHold(int li) const;                        // S&H steps per second (first value), 0 off
    float lfoShGlide(int li) const { return lfoSHGlide[li].get(); }   // S&H glide (s)
    // Noise (smooth 2D random values): x the rising counter, y = index x Scale + seed
    static float noise2(float x, float y, float salt = 0.0f);   // salt: each LFO (voice) its own field
    bool lfoIsNoise(int li) const { return !isRamp(li) && effectiveNoise(li); }
    float lfoNoiseScale(int li) const { return lfoNScale[li].get(); }
    float lfoNoiseSeed(int li) const;
    std::vector<float> lfoTransfer(int li, int size) const;   // Gain / Steps / Pow / BiPow as a curve
    struct EnvValues { float a, d, s, r, ca, cd, cr; };
    EnvValues envValues(int e) const;
    std::vector<float> extValues(int k) const;                // one per voice (n)
    void update();                                            // reads the live values (while shown)
    bool hasLiveValues() const { return !live.empty(); }
    float liveValue(int source, int voice) const;
    bool showing = false;                                     // set by the node: read live values

    // ── Node side ────────────────────────────────────────────────────────────
    int lfoCount = 0, envCount = 0, extCount = 0;
    std::vector<float> matrix;                                // sources x targets
    std::map<std::string, int> targetOfKey;                   // the node's controls that are targets
    std::string sourceName(int s) const;
    bool sourceUsed(int s) const;
    ImU32 sourceColor(int s) const;
    const std::vector<Target>& targets() const { return targetList; }
    // A matrix saved with fewer targets (rows of sources x targets): the new columns at 0
    static std::vector<float> fitMatrix(const std::vector<float>& m, int sources, int targets);
    // A saved matrix (already fitted) with the params json saved next to it:
    // saves from before the full-span ranges get their amounts rescaled
    void rescaleSavedMatrix(std::vector<float>& m, const ofJson& params) const;
    static bool savedWithFullSpans(const ofJson& params);
    void sendMatrix();
    void modulateMenu(const std::string& key);                // inside a control's right-click menu
    // A modulated control's slider (ImGui's last item) shows it in place: a
    // pale band for the range its routes reach, a bright line per voice where
    // it is now. value: what the slider shows; low/high: its ends. Display
    // only: nothing about the modulation changes. Call it after the slider.
    void drawOverlay(const std::string& key, float value, float low, float high, bool logarithmic = false);
    // The same for a control drawn as bars, one per voice (the last item, bars
    // from its bottom to its top with no padding): one pale ribbon across the
    // bars and a bright line tracing the modulated values.
    void drawBarsOverlay(const std::string& key, const std::vector<float>& values, float low, float high, bool logarithmic = false);
    // "New modulation source" (that menu): an envelope, LFO, random LFO or
    // ramp is made, routed to the control, and the window jumps to its editor.
    // Hosts pass jumpFlags to the BeginTabItem of the tab that draws the
    // envelopes (JumpEnvelopes), the LFOs (JumpLfos) or both (JumpBoth).
    enum { JumpEnvelopes = 1, JumpLfos = 2, JumpBoth = 3 };
    ImGuiTabItemFlags jumpFlags(int tabs);
    bool jumpPending() const { return jumpTab != 0 && ImGui::GetFrameCount() - jumpFrame <= 4; }
    // NewLfoAsLeft: the "+ Add LFO" button (the slot's last waveform / random setting kept)
    enum { NewLfo, NewRandomLfo, NewRamp, NewLfoAsLeft };
    int addLfo(int kind);                                     // the new source, -1 none left
    int addEnvelope();
    // the mod envelopes (cards, 4 per row); lead: a card of the node's own first (PolyComb's amp envelope)
    void drawEnvelopeCards(float w, const std::vector<std::function<void(float)>>& leads);
    void drawEnvelopes(float w, const std::function<void(float)>& lead = nullptr);
    // the sources created / freed after lfoCount / envCount changed, and the routes
    void refresh();
    void drawLfos(float w);
    void drawRouting(float w);
    // ── Rows the host owns ───────────────────────────────────────────────────
    // An instrument's built-in modulators (PolycombBetaBox's own LFOs) shown in
    // the routing matrix above the sources, over the same columns: each cell is
    // one of the host's own controls, so nothing about the modulation's synths
    // or its saved state changes. extraColumns come after the targets and the
    // "Modulate with" columns; only the host's rows reach them. A host column:
    // 0..T()-1 a target, T() + k an extra column.
    struct HostCell {
        bool bound = false;     // false: no route there (an inert cell)
        bool bipolar = false;   // value -1..1 around the middle (else 0..1 from the left)
        float value = 0.0f;
        std::string text;       // the amount in the control's own units
    };
    struct HostRouting {
        std::vector<std::string> rows;
        std::vector<ImU32> colors;
        std::vector<std::string> extraColumns;
        std::function<HostCell(int row, int column)> cell;
        std::function<void(int row, int column, float value)> edit;     // a drag (the new value) or a double-click (0)
        std::function<std::string(int row, int column)> tip;
        std::function<void(int row, int column)> menu;                  // after the cell's item: its right-click menu
    };
    HostRouting hostRouting;
    // ── Routing cells as node parameters ─────────────────────────────────────
    // Right-click a cell: the host's control menu (Publish to Node GUI, the
    // timeline, MIDI...) on a parameter of the cell's own, "LFO 1 to Cutoff"
    // (-1..1), created on demand and registered with the host like every
    // other control. The cell and the parameter are one value: the parameter
    // follows the matrix every frame, a change of the parameter writes the
    // cell. column: a target (0..T()-1) or T() + a "Modulate with" column.
    ofParameter<float>* cellParameter(int source, int column, bool create);
    bool isCellKey(const std::string& key) const { return cellParams.count(key) != 0; }
    // ── Any control as a target ("Modulate" in its right-click menu) ─────────
    // The control's own value moves: its value (the base) + the routed sources
    // x its range (amount 1: the whole range), written every frame (so steps
    // at the frame rate). The base is what is saved; the node's own saving
    // calls patchBases on its json of controls.
    bool isParamTarget(const std::string& key) const;
    // Scalar editor controls whose DSP input belongs to each voice. Effects,
    // transport and structural settings remain shared unless explicitly added.
    void addVoiceParam(const ofAbstractParameter& p) { voiceParamKeys.insert(p.getEscapedName()); }
    float voiceValue(const ofParameter<float>& p, int voice) const;
    float morphVoiceValue(const ofParameter<float>& p,int voice,const scMorphPolicies& policies) const;
    std::vector<float> voiceValues(const ofParameter<float>& p) const;
    void patchBases(ofJson& controls) const;                   // modulated keys in it -> their base
    ofJson paramsJson() const;                                 // the targets, amounts, bases
    void loadParamsJson(const ofJson& j);                      // (set the bases: afterLoad / applyParamBases)
    void applyParamBases();
    void save(ofJson& j, const std::string& prefix) const;
    void load(const ofJson& j, const std::string& prefix);
    void loadMorph(const ofJson& a,const ofJson& b,float t,bool switched,const std::string& prefix,
                   const scModulationMorph::Blocked& blocked={});
    void morphGenerators(const ofJson& a,const ofJson& b,float t,const std::string& prefix = "",
                         const scModulationMorph::Blocked& blocked = {});
    void loadGeneratorState(const ofJson& j, const std::string& prefix = "");
    void captureGeneratorState(ofJson& j, const std::string& prefix = "") const {
        if(!generatorMorph.empty()) j[prefix + "Generators"] = generatorMorph;
    }
    std::vector<float> lfoModeWeights(int li) const;
    float lfoManualValue(int li) const;
    float lfoGeneratorValue(int li, const char* key, float fallback) const;
    void afterLoad();                                          // after the node's controls are back
    // Does a saved sound route one of its envelopes to `target` (e.g. Amp)?
    // Snapshot morphs evaluate each endpoint's VCA/drone path from it.
    bool envRoutes(const ofJson& j, const std::string& prefix, int target) const;

private:
    // Tables depend on shape settings, not tempo, routing or envelope edits.
    // Keep each LFO's last cycle and transfer at their requested size.
    struct TableCache {
        std::array<float, 9> key{};
        std::vector<float> values;
        float phasePower=1,seed=0;int trigger=0;
    };
    mutable std::array<TableCache, MAX_LFOS> cycleCache, transferCache;
    struct PreviewCache {
        std::array<float, 8> key{};
        std::array<float, 97> values{};
        bool valid = false;
        float phasePower=1,seed=0;
    };
    std::array<PreviewCache, MAX_LFOS> previewCache;

    struct ParamTarget {
        std::string key, name;
        ofAbstractParameter* p = nullptr;
        int kind = 0;                                          // 0 float, 1 int, 2 vector<float>, 3 vector<int>
        float lo = 0.0f, hi = 1.0f;
        std::vector<float> base, written, voiceWritten;
        std::array<float, MAX_SOURCES> amount{};
        std::array<bool, MAX_SOURCES> bipolar{};               // an LFO swings around the value (else adds up)
        bool applied = false;                                  // the control holds base + modulation now
        bool pending = false;                                  // a loaded base, not set yet
        bool routed() const { for(float a : amount) if(std::abs(a) > 1e-4f) return true; return false; }
    };
    std::vector<ParamTarget> params;
    std::set<std::string> voiceParamKeys;
    std::set<std::string> ownKeys;                             // the module's own controls (not targets)
    bool resolveParam(const std::string& key, ParamTarget& pt) const;
    std::vector<float> readParam(const ParamTarget& pt) const;
    void writeParam(ParamTarget& pt, const std::vector<float>& v);
    ParamTarget* findParam(const std::string& key);
    // What drawOverlay / drawBarsOverlay need of a control's routes. Returns 0
    // not modulated, 1 an engine target (offset: each voice's share of the
    // range now), 2 a "Modulate with" control (pt). reach: in amounts.
    int overlayRoutes(const std::string& key, int voices, float& reachLow, float& reachHigh,
                      std::vector<float>& offset, const ParamTarget*& pt);
    void applyParams();
    float paramSource(int s, int voice, bool bipolar) const;   // a source's value as it moves a control
    // The built-in matrix cells' polarity (sources x targets): 1 an LFO swings
    // around the target, 0 adds up from it. Saved as a "@routes" entry of the
    // params json (every node saves that), so no node's own save changes.
    std::vector<uint8_t> routeBipolar;
    bool cellBipolar(int s, int t) const;
    // A built-in cell's polarity: 0 up from the value, 1 around it (bipolar), 2 Down (amount x (source - 1): the
    // source's top leaves the target at its value; an LFO "share" that scales something). LFO rows only.
    int cellPolarity(int s, int t) const;
    bool polarityEditable(int s, int t) const;                 // an LFO route this module runs itself
    bool paramsActive() const;
    void removeParam(size_t i);
    struct EnvParams { ofParameter<float> a, d, s, r, ca, cd, cr, vt, delay, hold; ofParameter<bool> beats,transport; };   // vt: velocity tracking 0..1
    struct ServerState {
        ofxSCBus* clockBus = nullptr;
        ofxSCSynth* clock = nullptr;
        ofxSCBus* srcBlock = nullptr;                          // NUM_SOURCES * W
        ofxSCBus* modBlock = nullptr;                          // (targets + 1) * W
        // one copy per CHUNK voices (see chunks())
        std::array<std::vector<ofxSCSynth*>, MAX_LFOS> lfo;
        std::array<std::vector<ofxSCSynth*>, MAX_LFOS> fan;    // One Value: ModFan<N> after the LFO, one per chunk
        std::array<bool, MAX_LFOS> lfoOneBuilt{};               // the LFO synths run as one voice
        std::array<std::unique_ptr<ofEventListener>, MAX_LFOS> rampDoneListeners;
        std::array<std::string, MAX_LFOS> lfoDef;   // ModLfo or ModLfoRnd
        std::array<std::vector<ofxSCSynth*>, MAX_ENVS> env;
        std::map<int, std::vector<ofxSCSynth*>> routes;
        int sourceGroup = -1, routeGroup = -1, gateBus = -1;
        bool created = false;
        int builtVoices = 0;
        // What each synth / bus last received: morph frames resend only what
        // changed (scSynthControlBatch caches). resend() clears them (NRT).
        using Sent = std::map<std::string, std::vector<float>>;
        std::array<std::vector<Sent>, MAX_LFOS> lfoSent;   // per copy
        std::array<std::vector<Sent>, MAX_ENVS> envSent;
        std::map<int, std::pair<float, float>> routeSent;   // amount, decor
        std::map<int, float> routeBip;                      // bipolar
        std::map<int, std::vector<float>> busSent;          // source buses
        std::vector<bool> zeroed;                           // unrouted target buses already cleared
        void clearSent() {
            for(auto& v : lfoSent) for(auto& c : v) c.clear();
            for(auto& v : envSent) for(auto& c : v) c.clear();
            routeSent.clear(); routeBip.clear(); busSent.clear(); zeroed.clear();
        }
    };
    scTransportSync::Follower transportFollower;
    scTransportSync::StepClock transportStepClock;
    double transportAnchorId=0,transportAnchorHard=0;
    float transportBpm=120;
    void updateTransport();
    void bindRampCompletion(ServerState& st,int li);
    Host host;
    ofJson generatorMorph = ofJson::object();
    std::array<ofParameter<std::vector<float>>, MAX_LFOS> lfoOutputs;
    std::array<std::shared_ptr<ofxOceanodeAbstractParameter>, MAX_LFOS> lfoOutputPins{};
    bool publishLfoOutput(int li, bool publish);
    void updateLfoOutputs();
    std::vector<Target> targetList;
    bool perVoice = true, velocity = false, random = false;
    // Random: each destination its own value per note (a hash of the note's draw),
    // unless the user wants one value everywhere
    bool randomShared = false;
    static float decorrelate(float r, float salt) {
        const float x = std::sin(r * 91.3458f + salt) * 437.5853f;
        return (x - std::floor(x)) * 2.0f - 1.0f;
    }
    std::map<ofxSCServer*, ServerState> states;
    std::vector<float> live;
    float nextLiveRead = 0.0f;
    float currentBpm = 120.0f;
    int resetCounter = 0;
    int n() const { return host.voices ? std::max(1, host.voices()) : 1; }
    int T() const { return (int)targetList.size(); }

    // parameters
    std::array<ofParameter<bool>, MAX_LFOS> lfoSync, lfoCentered, lfoNorm, lfoNoise;
    std::array<ofParameter<bool>, MAX_LFOS> lfoRndSame;    // Random: one value for every voice (else each its own)
    // Random type (ModLfoRnd): 0 off (the waveform / noise), 1 stepped, 2 smooth, 3 jumps;
    // Random Smooth: the stepped values' glide (s)
    std::array<ofParameter<bool>,MAX_LFOS> lfoRamp,lfoRampEnabled,lfoRampRate,lfoTransport,lfoRandomRepeat;
    std::array<ofParameter<float>,MAX_LFOS> lfoRampFrom,lfoRampTo,lfoRampCurve,lfoRampOffset,lfoRampDuration;
    std::array<ofParameter<int>,MAX_LFOS> lfoRampEnd,lfoRampBounds;
    float rampValue(int li,float phase) const;
    void drawRampCard(int li,float w);
    std::array<ofParameter<int>, MAX_LFOS> lfoRndType, lfoModel, lfoTrigger,lfoSeed;
    int rampTriggerFixed=-1;                     // setRampTrigger
    std::array<bool,MAX_LFOS> rampMore{};          // Ramp card: More section open (UI only)
    std::array<float,MAX_LFOS> freshSeeds{};
    std::array<ofParameter<float>, MAX_LFOS> lfoRestartBeats, lfoPhasePower;
    std::array<ofParameter<float>, MAX_LFOS> lfoManual;
    // (model 4 Brown, ensembleLfos: the smooth random, rtype 2)
    int effectiveRandom(int li) const { return unifiedLfoModels ? (lfoModel[li].get() == 3 ? 1 : lfoModel[li].get() == 4 ? 2 : 0) : lfoRndType[li].get(); }
    bool effectiveNoise(int li) const { return unifiedLfoModels ? lfoModel[li].get() == 2 : lfoNoise[li].get(); }
    bool manualLfo(int li) const { return unifiedLfoModels && lfoModel[li].get() == 0; }
    std::array<ofParameter<float>, MAX_LFOS> lfoRndSmooth;
    float rndPreview(int li, float ph, int type, float smooth) const;   // a fixed random pattern, for the drawings
    std::array<ofParameter<std::vector<float>>, MAX_LFOS> lfoGain;
    std::array<ofParameter<std::vector<float>>, MAX_LFOS> lfoBeats, lfoHz, lfoDetune, lfoRound, lfoSkew, lfoPw,
                                                          lfoPow, lfoBiPow, lfoSH;
    std::array<ofParameter<float>, MAX_LFOS> lfoPSpread, lfoPRand, lfoSHGlide;
    // Smooth: a one-pole on the output (s, 0 off). Wander: Hz of per-voice
    // random rate wobble (free-running only) at Wander Rate Hz. Damp: a static
    // taper across the voices (Curve: its tension; Invert: 1 - taper).
    std::array<ofParameter<float>, MAX_LFOS> lfoSmooth, lfoWander, lfoWanderRate, lfoDampCurve;
    std::array<ofParameter<bool>, MAX_LFOS> lfoDamp, lfoDampInvert;
    // ensembleLfos (ModLfoXE): see there
    std::array<ofParameter<float>, MAX_LFOS> lfoExp, lfoOScale, lfoOOffset, lfoGThresh, lfoGDecay, lfoGRelease,
                                             lfoAm, lfoAmLen, lfoAmPhase, lfoAmPow, lfoDetCurve, lfoJitter;
    std::array<ofParameter<bool>, MAX_LFOS> lfoGated, lfoAmInv, lfoStepRound, lfoOne;
    // One Value: the LFO runs as one voice (its def at N 1) and ModFan<N> copies that value to every voice's channel:
    // for an LFO every voice reads the same (no phase spread, jitter, detune, wander, per-voice random)
    bool oneValue(int li) const { return li >= 0 && li < MAX_LFOS && lfoOne[li].get() && !lfoRamp[li].get(); }
    std::vector<float> lfoSlice(int li, const std::vector<float>& v, int c) const;   // a copy's values (One Value: voice 1)
    std::array<ofParameter<int>, MAX_LFOS> lfoAmWave, lfoFold, lfoSeq;
    bool extendedLfo(int li) const;                          // ModLfoXE needed
    std::vector<float> lfoJitterOffsets(int li) const;       // per voice (n)
    int retrigCounter = 0;
    void drawEnsembleExtras(int li, float w);
    std::vector<float> lfoDampGains(int li) const;           // one per voice (n), all 1 when off
    std::array<ofParameter<bool>, MAX_LFOS> lfoRegion;
    std::array<ofParameter<int>, MAX_LFOS> lfoSteps;
    std::array<ofParameter<float>, MAX_LFOS> lfoNScale, lfoInit, lfoNWaves, lfoInvert, lfoShuffle, lfoRand, lfoOffset, lfoComb;
    std::array<ofParameter<int>, MAX_LFOS> lfoSym, lfoQuant, lfoModulo;
    std::array<baseIndexer, MAX_LFOS> lfoIndexers;
    std::array<std::vector<float>, MAX_LFOS> lfoPhases;
    // the offsets unwrapped, for a Random Same LFO (one series travelling across the voices)
    std::array<std::vector<float>, MAX_LFOS> lfoTravel;
    bool travelling(int li) const { return perVoice && lfoRndSame[li].get() && effectiveRandom(li) > 0 && !lfoTravel[li].empty(); }
    const std::vector<float>& sentPhases(int li) const { return travelling(li) ? lfoTravel[li] : lfoPhases[li]; }
    std::array<std::string, MAX_LFOS> lfoNoiseKeys;          // lfoNoise's escaped names: generatorMorph's keys
    // updatePhases: the indexer inputs each LFO's phases were computed from
    std::array<std::array<float, 15>, MAX_LFOS> phaseKeys{};
    std::array<bool, MAX_LFOS> phaseKeyValid{};
    std::array<EnvParams, MAX_ENVS> envs;
    std::array<ofParameter<std::vector<float>>, MAX_EXT> exts;

    void notify() { if(changed) changed(); }
    bool ownsKey(const std::string& key) const;
    void forStates(const std::function<void(ofxSCServer*, ServerState&)>& f);
    void sendVec(ofxSCSynth* s, const std::string& name, const std::vector<float>& v);
    void sendLfo(ofxSCServer* server, ServerState& st, int li);
    void sendLfoPart(ofxSCServer* server, ServerState& st, int li, int c);
    void sendEnv(ofxSCServer* server, ServerState& st, int e);
    void sendEnvPart(ofxSCServer* server, ServerState& st, int e, int c);
    void updateSources(ofxSCServer* server, ServerState& st);
    void syncRoutes(ofxSCServer* server, ServerState& st);
    void writeSources(ofxSCServer* server, ServerState& st);
    void loadState(const ofJson& j, const std::string& prefix, bool generators);
    void updatePhases();
    std::vector<float> lfoHzFor(int li) const;
    std::vector<float> lfoShFor(int li) const;
    // copy c of a Mod* def: CHUNK voices (the last one the rest)
    int chunks() const { return (n() + CHUNK - 1) / CHUNK; }
    int chunkN(int c) const { return std::min(CHUNK, n() - c * CHUNK); }
    std::string def(const std::string& name, int c = 0) const { return name + ofToString(chunkN(c)); }
    std::vector<float> slice(const std::vector<float>& v, int c) const;   // copy c's voices of n values
    int fittedBusWidth() const { return fitBusWidth ? std::max((int)W, chunks() * CHUNK) : busWidth; }
    void allocBlocks(ofxSCServer* server, ServerState& st);

    // ── Routing cells as parameters ──────────────────────────────────────────
    struct CellParam {
        int source = 0, target = -1;            // target: a built-in target; -1: a "Modulate with" column
        std::string columnKey;                  // that column's control key (resolved when used)
        std::unique_ptr<ofParameter<float>> p;  // never destroyed: the host keeps its address
    };
    std::map<std::string, CellParam> cellParams;   // by the parameter's key
    bool cellSyncing = false;
    std::string stableSourceName(int s) const;     // "LFO 1" whether a Ramp or not: names must not change
    std::string columnName(int column) const;
    int cellColumn(const CellParam& c) const;      // its column now, -1 gone
    const CellParam* cellAt(int source, int column) const;
    ofParameter<float>* createCell(int source, int target, const std::string& columnKey, const std::string& name);
    void cellParamChanged(const std::string& key);  // the parameter -> the cell
    void syncCellParams();                          // the matrix -> the parameters
    void unpublishCells(const std::function<bool(const CellParam&)>& which);
    void drawCellMenuItems(const std::string& key); // inside the host's menu (modulateMenu)
    float cellAmount(int source, int column) const;
    void setCellAmount(int source, int column, float v);
    bool cellIsBipolar(int source, int column) const;
    void setCellBipolar(int source, int column, bool b);

    int newSourceMenu();
    void scrollToNewCard(int source);
    int jumpTab = 0, jumpFrame = 0, scrollSource = -1, scrollFrames = 0;

    // widgets (GrainBox's look)
    float labelW = 70.0f;
    int matrixDrag = -1;
    float matrixDragStart = 0.0f, matrixDragValue = 0.0f;
    void sectionHeader(const char* title, float w, ImU32 accent);
    void slider(ofParameter<float>& p, const char* label, float w, const char* fmt, bool log = false);
    void sliderVec(ofParameter<std::vector<float>>& p, const char* label, float w, const char* fmt, bool log = false);
    void sliderInt(ofParameter<int>& p, const char* label, float w);
    void toggle(ofParameter<bool>& p, const char* label);
    void drawEnvCard(int e, float w);
    void drawLfoCard(int li, float w);
};
