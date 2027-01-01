//
//  scMixerPro.h
//  ofxOceanodeSuperCollider
//
//  SC Mixer Pro: a multichannel, multi-server mixer with a dockable DAW-style
//  window.
//
//  Multi-server. Every channel ("track") is assigned to one server, and the
//  node has one output per server ("Out S1".."Out Sn"), each to be connected
//  to an Output on that server. When server k builds its graph it walks up
//  from its Outputs; this node then only continues up the inputs of the
//  tracks assigned to k (appendOrderedNodes / getConnections), so each source
//  chain is built on its own track's server only. On server k the node runs
//  one synth per track of k, all summing into "Out Sk".
//
//  Follow Graph Server (Inspector, off by default). With every strip on one
//  server h and the switch on, "server h" means whichever server builds this
//  node's graph: the first server whose walk reaches the node runs all the
//  strips (writing "Out S(h+1)" on that server) and the others run none. A
//  MacroMixer can then start a source holding this mixer on a free server.
//  When that server stops building the node, the next one to reach it takes
//  the strips. Strips on different servers ignore the switch.
//
//  DSP (mixerpro.scd). mixerProTrackN is polyMixerTrackN verbatim (balance,
//  level, mute, masterLevel, NaN protection, VU). EQ / DC correction live in a
//  separate insert synth (mixerProEQN / mixerProDCN / mixerProEQDCN) created
//  the first time either is switched on, placed just before the track synth
//  and paused while both are off -- a track without them costs nothing.
//  HP, COMP, SAT, ECHO, RVB and WIDTH (mixerProHPN / CompN / SatN / EchoN /
//  RvbN / WidthN)
//  are more inserts with the same rule: created the first time they are
//  switched on, paused while off. Switching off first fades: HP / COMP / SAT /
//  WIDTH crossfade to dry (\on, 30 ms), ECHO and RVB stop feeding their loop and let
//  the tail ring out; then the node routes around the insert and pauses it
//  (update(), offAt). The compressor writes its gain reduction (dB) on the
//  track's vuBus, after the key channels, for the strip's GR meter. ECHO's
//  delay can follow the tempo (setBpm).
//
//  Aux sends / returns. Every track and submaster has MAX_RETURNS send levels
//  (post- or pre-fader). The track synth writes both taps to \sendBus (-1, no
//  cost, while nothing is sent); a mixerProSendN synth, created after it for
//  strips with a send, adds them into the return strips' buses. Returns are
//  strips like the submasters (same inserts, solo-safe), run after them and
//  go to the master.
//
//  Master section (per server): HP -> EQ -> Maximizer -> Limiter, the same
//  settings on every server. While one of them is on, the strips write into a
//  private master bus and mixerProMasterOutN copies the end of the chain to
//  the output (and meters it); while all are off there is no master synth.
//
//  Order on a server: tracks, submasters, returns, master.
//
//  Sidechain (hybrid). Each affected strip chooses a source track and a key
//  tap: Pre (before its fader/mute) or Post (after them, before its own ducking).
//  Every track writes both envelopes after its VU channels. On one server the
//  target reads the selected control bus directly; across servers the node
//  relays the selected held key every frame as scKey (~20-40 ms).
//  A strip can have more sources (its sidechain menu, "Add source", up to
//  MAX_SC_SOURCES in all): it ducks to the loudest of their keys. They share
//  the strip's key tap and shape; each one is same-server or relayed on its own.
//
//  Channel adapter. A track's source can have a different channel count (M)
//  than the mixer (N): Adapt Mode (Direct / Wrap / Blocks / Stretch), In Ch
//  (0 = the source node's "N Chan") and Rotate decide a gain matrix, computed
//  here and run by mixerProAdaptM_N, created only when the matrix is not the
//  plain direct one. Chain: source -> adapter -> HP -> EQ/DC -> Comp -> Sat ->
//  Echo -> Rvb -> Width -> track.
//
//  Width (strip knob beside Balance, WIDTH tab). Mid / side generalised to N
//  channels: Width scales each channel's difference from the mean, Diffuse
//  adds zero-sum decorrelated copies of the mean (mono sources become wide),
//  Bass Mono keeps the lows mono. The sum of the channels never changes.
//
//  Submasters (buses). A bus is a strip like a track (same synth, inserts,
//  sidechain) whose input is a private audio bus. A track's Out (0 master,
//  k bus k) sends it to a bus on its own server; buses run after the tracks
//  and go to the server's output. Tracks into a bus get masterLevel 1 (the
//  bus applies it). Solo: a soloed bus keeps its tracks audible, a soloed
//  track keeps its bus audible.
//
//  Node GUI: Show, Show Faders, Gain Vec, Master Level, the outputs and the
//  inputs. Everything else lives in the window, and any of its controls can
//  be published to the node with its right-click menu. Track state is stored
//  in the node's preset JSON, not as Oceanode parameters, so large mixers
//  load quickly.
//

#pragma once

#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeShared.h"
#include "../../scNode.h"
#include "../../serverManager.h"
#include "ofxSCSynth.h"
#include "ofxSCBus.h"
#include "../../ui/scEQEditor.h"
#include "../../ui/scDropdowns.h"
#include "../../ui/scGuiMeshCache.h"
#include "imgui.h"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class scMixerPro : public scNode {
public:
    // its window (SC Mixer Pro's "Go to origin synth window" opens and focuses it)
    // gains (Levels, sends, the master level): their timeline curves in dB
    std::string getTimelineValueScale(ofxOceanodeAbstractParameter& parameter) const override;
    std::string getWindowTitle() override { return (canvasID == "Canvas" ? "" : canvasID + "/") + "SC Mixer Pro " + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &showWindow; }

    // ---- Track strips for other code (the timeline's channel tracks) ----
    // Called from the root update, outside any GUI traversal. Nothing here
    // changes the existing paths: the window and Num Inputs work as before.
    // The first track strip with nothing patched to its input, else a new
    // one at the end; it takes this name and colour. Its index, -1 when the
    // mixer is full.
    int claimStrip(const std::string& name, const ofColor& color);
    // Track strip `index`'s audio input, for a cable; nullptr out of range.
    ofxOceanodeAbstractParameter* stripInput(int index);
    // The track strip whose audio input is `input`; -1 when none is.
    int stripOfInput(ofxOceanodeAbstractParameter& input) const;
    // Track strip `index` takes this name and colour (its input and fader
    // are renamed, as when the window renames it). False out of range.
    bool setStripLook(int index, const std::string& name, const ofColor& color);
    int stripCount() const { return (int)tracks.size(); }
    // The order the window shows the track strips in (the timeline's track
    // order); strips not listed follow. Only the view: no strip moves (their
    // inputs and cables stay), so canvas undo is untouched. Not saved.
    void setDisplayOrder(const std::vector<int>& order) { displayOrder = order; }
    // The timeline's selected track's strip, outlined (-1: none); and the
    // track strip last clicked in the window, taken once (-1: none since).
    void setHighlightedStrip(int index) { highlightedStrip = index; }
    int takeClickedStrip() { return std::exchange(clickedStrip, -1); }
private:
    std::vector<int> displayOrder;
    int highlightedStrip = -1, clickedStrip = -1;
public:
    // The name of the track strip whose source writes `bus` (a render's stem
    // takes it: the timeline's track name); empty when none.
    std::string stripNameForBus(int bus) const {
        for(const auto& t : tracks) if(t->srcBus == bus && bus >= 0) return t->name;
        return std::string();
    }
private:
    struct Track;
    Track* stripByKind(int kind, int index);   // 0 a track, 1 a bus, 2 a return
public:
    // Track strip `index`'s settings, as a preset keeps them (name, colour,
    // fader, pan, mute, EQ, sends...); null out of range.
    ofJson stripState(int index);
    // Track strip `index` takes these settings (from stripState).
    bool setStripState(int index, const ofJson& state);
    // Track strip `index` taken out, as the window's Delete does: the strips
    // after it move up one, each with its source, settings and published
    // controls. The only strip is reset instead (unpatched, its default look).
    // False out of range.
    bool removeStrip(int index);
    // A new track strip at `index` with `state` (from stripState): the strips
    // from there move down one, with their sources. False when full.
    bool insertStrip(int index, const ofJson& state);
    // Submasters (buses, "group" tracks) and aux returns ("return" tracks),
    // by index. kind: 0 a track strip, 1 a bus, 2 a return.
    int busCount() const { return (int)buses.size(); }
    int returnCount() const { return (int)returns.size(); }
    // A new one at the end, named and coloured; a return comes with its
    // reverb on and fully wet (a shared reverb). Its index, -1 when full.
    int addBusStrip(const std::string& name, const ofColor& color);
    int addReturnStrip(const std::string& name, const ofColor& color);
    // The last one taken out (undo), or put back with its settings (redo).
    bool removeLastStrip(int kind);
    bool appendStrip(int kind, const ofJson& state);
    ofJson stripStateOf(int kind, int index);
    // Where track strip `index` goes: 0 the master, k bus k (1-based).
    int stripOutput(int index) const;
    bool setStripOutput(int index, int output);
    // A strip's controls by name, as the timeline's pads show them: "Level",
    // "Pan", "Mute", "Solo", "Send N" (to return N, 1-based), "Reverb",
    // "Reverb Mix", "Decay", "Size", "Predelay". The master's (kind 3) "Level".
    // The parameter (made a node parameter, hidden, while the timeline binds
    // it) for automation: timelineControl.
    ofParameter<float>* stripFloatControl(int kind, int index, const std::string& control);
    ofParameter<bool>* stripBoolControl(int kind, int index, const std::string& control);
    std::shared_ptr<ofxOceanodeAbstractParameter> timelineControl(int kind, int index, const std::string& control);
    bool setStripLookOf(int kind, int index, const std::string& name, const ofColor& color);
    // The timeline's Mute tracks (ofxOceanodeTimelineMuteTracks.inl): a strip's
    // mute gate, 0 open .. 1 silent, gliding linearly over its glide (ms) in
    // the strip synth (\mgate, \mglide: after the fader, before the sends).
    // Not Mute: solo, Mute Pauses Sources and the strip's M button ignore it,
    // and so does every saved state (a preset never loads silenced). The
    // gate's node parameter is made on demand, hidden and never saved, and
    // takes timestamped values (ofxOceanodeScheduling) so a gap lands on
    // the grid with the notes. It lives as long as its strip.
    std::shared_ptr<ofxOceanodeAbstractParameter> muteGateParameter(int kind, int index);
    bool setMuteGlide(int kind, int index, float milliseconds);
    // A strip's level now (its loudest channel, 0..2; 0 out of range): a
    // track, a bus, a return or the master (kind 3). Asking keeps the meters
    // read for half a second, as while the window shows them: a meter
    // elsewhere (a timeline track) asks each frame.
    float stripLevelOf(int kind, int index);
    // ---- The timeline's FX tracks (ofxOceanodeTimelineFxTracks.inl) ----
    // A track carries what the strips it targets play through effects of
    // its own: those strips write into output "FX k" instead of the master
    // (or their bus); FX k feeds an SC FeedbackNode (one block later, so
    // the effects can come back into this mixer) that feeds a dry strip
    // and one strip per effect. The timeline crossfades between them with
    // their mute gates (muteGateParameter), on the grid.
    static constexpr int MAX_FX_SENDS = 4;
    // Outputs "FX 1".."FX n", after the server outputs: made on demand (no
    // fewer again while the node lives), their count saved with the mixer so
    // their cables come back on load.
    bool ensureFxOutputs(int count);
    // FX slot `slot`'s (0-based) output port; nullptr when it has none.
    ofxOceanodeAbstractParameter* fxOutput(int slot);
    // The strips (kind 0 a track, 1 a bus, 2 a return) that write into FX slot `slot`
    // instead of where they go: exactly these, the others it had go back.
    // Transient (the timeline sets them from its rule; never saved). A
    // routed strip gets master level 1 (the FX strips apply it), like a
    // track into a bus.
    bool setFxRoutes(int slot, const std::vector<std::pair<int, int>>& strips);
    // Every strip back to where it goes. On a preset load: the routes are
    // the timeline that was playing's, and that timeline is gone with the
    // preset (left in place they would write into an FX output nothing reads:
    // meters moving, no sound). fxRouteEpoch counts those resets, so an FX
    // track that is still there knows to set its routes again.
    void clearFxRoutes();
    uint64_t fxRouteEpoch() const { return fxRouteResets; }
    // A strip's part in an FX track: 0 none, 1 its dry strip, 2 an effect's
    // strip, which rests closed (mute gate 1) until the timeline opens it.
    // Both are solo-safe (a soloed track keeps them), and are never routed.
    // Saved with the strip.
    bool setFxRole(int kind, int index, int role);
private:
    float metersWantedUntil = 0.0f;   // stripLevelOf's demand (ofGetElapsedTimef)
public:
    static constexpr int MAX_CHANNELS = 16;
    static constexpr int MAX_TRACKS   = 64;
    static constexpr int MAX_SC_SOURCES = 4;   // per strip: SC Source + 3 more (mixerpro.scd \scBusMore)
    static constexpr int MAX_BUSES    = 16;
    static constexpr int MAX_RETURNS  = 4;
    void setBpm(float bpm) override;

    explicit scMixerPro(std::vector<serverManager*> servers);
    ~scMixerPro() override;

    void setup() override;
    void update(ofEventArgs&) override;
    void draw(ofEventArgs&) override;
    void activate() override;
    void deactivate() override;

    // Multi-server graph membership (see top of file)
    bool appendOrderedNodes(vector<scNode*>& nodesList,
                            map<scNode*, std::pair<int, vector<int>>>& visitedNodeChilds,
                            vector<scNode*> parents = {}) override;
    void getConnections(std::map<nodePort, vector<scNode*>>& connections) override;
    // "Mute Pauses Sources": a port that only reaches silenced strips
    bool needsInputAudio(ofxSCServer* server, const nodePort& source) override;

    void buildSynth(ofxSCServer* server) override;
    void createSynth(ofxSCServer* server) override;
    void free(ofxSCServer* server) override;
    void moveSynthBefore(ofxSCServer* server, int nodeID) override;
    void setOutputBus(ofxSCServer* server, int index, int bus) override;
    void setInputBus(ofxSCServer* server, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* server, int targetBus = 0) override;
    int  getOutputBusIndex(ofxSCServer* server, int index) override;
    int  getLastSynthID(ofxSCServer* server) override;
    bool isNRTStemPoint() const override { return true; }
    bool canEncapsulateSubgraphFrom(ofxOceanodeAbstractParameter& parameter) const override;
    void resendParametersForNRT() override;

    void presetSave(ofJson& json) override;
    void loadBeforeConnections(ofJson& json) override;
    void presetRecallAfterSettingParameters(ofJson& json) override;
    // Follow Graph Server switches mid-morph only by replacing the node.
    MorphHint inspectorMorphHint(const ofAbstractParameter& p) const override;
    // MacroMixer sound morph: the mixerPro block (strip levels, balance,
    // mutes, EQ, inserts, sends, sidechain, the master section) blends on the
    // running node, so a different mix no longer replaces the mixer. Numbers
    // glide (frequencies and times in log), switches and modes jump half way.
    // Strip and channel counts and each strip's server are structural.
    MorphKeys morphKeys() const override { return {{"mixerPro"}, {}}; }
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override;
    void morphEnd(bool completed) override;

private:
    // An on-demand insert (Comp, Rvb): created when first switched on, paused while off
    struct FxStage {
        ofxSCSynth* synth = nullptr;
        ofxSCBus* bus = nullptr;
        bool running = false;                // in the chain (fading out still counts)
        float offAt = -1.0f;                 // switched off: pause at this time (s)
        float madeAt = -1.0f;                // its /s_new was sent at this time (s)
        int revived = 0;                     // times made again since the server last confirmed it
    };

    // Strip inserts with an FxStage, and their place in the chain
    // (positions: 0 HP, 1 EQ/DC insert, 2 Comp, 3 Sat, 4 Echo, 5 Rvb, 6 Width, 7 track)
    enum FxKind { FX_HP = 0, FX_COMP, FX_SAT, FX_ECHO, FX_RVB, FX_WIDE, FX_COUNT };
    static constexpr int CHAIN_TRACK = 7;
    static int fxPos(int k) { static const int p[FX_COUNT] = {0, 2, 3, 4, 5, 6}; return p[k]; }
    static int fxAtPos(int pos) { static const int k[8] = {FX_HP, -1, FX_COMP, FX_SAT, FX_ECHO, FX_RVB, FX_WIDE, -1}; return pos >= 0 && pos < 8 ? k[pos] : -1; }
    static const char* fxDefBase(int k) {
        static const char* b[FX_COUNT] = {"mixerProHP", "mixerProComp", "mixerProSat", "mixerProEcho", "mixerProRvb", "mixerProWidth"};
        return b[k];
    }

    // Master section stages
    enum MasterStage { MST_HP = 0, MST_EQ, MST_MAX, MST_LIM, MST_COUNT };

    struct NChanCache {
        scNode* node = nullptr;
        size_t pos = 0;
        int kind = 0;                        // 0 none, 1 int, 2 float
        ofParameter<int> i;                  // handles share the source's value
        ofParameter<float> f;
    };
    struct Track {
        int index = 0;
        std::string name;
        ofColor color;
        ofParameter<std::function<void()>> inputBadge; // colour key beside the node inlet
        ofParameter<std::function<void()>> faderBadge; // colour key beside the node fader
        int server = 0;                      // index into servers
        bool isBus = false;                  // a submaster
        bool isReturn = false;               // an aux return
        ofParameter<int> output;             // tracks: 0 master, k = bus k

        // Publishable controls
        ofParameter<float> level;            // linear gain, 0..4
        std::string levelKey;                 // stable publish identity while its label changes
        ofParameter<float> balance;          // -1..1
        ofParameter<bool>  mute, solo;
        ofParameter<bool>  eq, dc;
        ofParameter<vector<float>> vuOut;    // node output, when published
        ofParameter<int>   scSource;         // 1-based track, 0 = off
        std::vector<int>   scMore;           // more sources (1-based tracks), at most MAX_SC_SOURCES - 1
        ofParameter<int>   scKeyTap;         // 0 pre-fader/mute, 1 post-fader/mute
        ofParameter<float> scStrength, scAttack, scRelease, scThreshold;
        ofParameter<int>   adaptMode;        // 0 Direct, 1 Wrap, 2 Blocks, 3 Stretch
        ofParameter<int>   inChannels;       // 0 = auto (source's N Chan)
        ofParameter<int>   rotate;           // output rotation, channels
        std::array<ofParameter<float>, scEQEditor::NUM_BANDS> eqFreq, eqGain, eqShape;
        // High-pass insert
        ofParameter<bool>  hp, hp24;
        ofParameter<float> hpFreq;
        // Saturation insert
        ofParameter<bool>  sat, satAuto;
        ofParameter<float> satDrive, satBias, satTone, satOutput, satMix;
        // Echo insert (GrainBox's Echo)
        ofParameter<bool>  echo, echoBeats;
        ofParameter<float> echoTime, echoBeatVal, echoFeed, echoCutoff, echoResonance, echoPingPong, echoMix;
        ofParameter<int>   echoFilter;       // 0 LowPass 1 HighPass 2 BandPass 3 PeakEQ
        ofParameter<int>   echoPingPongMode; // 0 Pairs 1 Rotate 2 Rotate Back 3 Halves 4 Mirror 5 Spread (mixerProEcho \pingmode)
        // Width insert: Width (0 mono .. 1 .. 2), Diffuse, Bass Mono below a frequency
        ofParameter<bool>  wide, wideBassMono;
        ofParameter<float> wideWidth, wideDiffuse, wideBassFreq;
        // Aux sends (tracks and submasters)
        std::array<ofParameter<float>, MAX_RETURNS> sendLevel;
        std::array<ofParameter<bool>,  MAX_RETURNS> sendPre;
        // Compressor insert
        ofParameter<bool>  comp, compAuto;
        ofParameter<float> compThreshold, compRatio, compKnee, compAttack, compRelease;
        ofParameter<float> compMakeup, compRms, compHpf, compMix;
        // Reverb insert (SpaceMaster)
        ofParameter<bool>  rvb;
        ofParameter<float> rvbMix, rvbDecay, rvbSize, rvbPredelay, rvbPosition, rvbSpread;
        ofParameter<float> rvbLowpass, rvbHighDamp, rvbLowDamp, rvbModFreq, rvbSpin, rvbWander;
        // Mute tracks' gate (see muteGateParameter): transient, never saved
        ofParameter<float> muteGate;
        float muteGlideMs = 10.0f;
        std::shared_ptr<ofxOceanodeAbstractParameter> muteGateHandle;
        // FX tracks (see setFxRoutes / setFxRole): the FX slot this strip
        // writes into instead (-1: none; transient), and its role.
        int fxRoute = -1;
        int fxRole = 0;
        ofEventListeners listeners;

        // Runtime, on liveServer only
        ofxSCServer* liveServer = nullptr;
        ofxSCSynth* synth  = nullptr;
        ofxSCSynth* insert = nullptr;
        int  insertVariant = 0;              // 1 EQ, 2 DC, 3 both
        ofxSCSynth* adapt = nullptr;         // channel adapter, before the insert
        ofxSCBus* adaptBus = nullptr;
        int  adaptInputs = 0;                // M of the adapter synth
        bool adaptRunning = false;
        int  detectedInputs = 0;             // last effective M, polled in update()
        NChanCache nChan;                    // sourceChannels' lookup of the source's N_Chan
        std::vector<float> sentMatrix;
        bool insertRunning = false;
        FxStage fx[FX_COUNT];
        ofxSCSynth* sendSynth = nullptr;     // mixerProSendN, after the track synth
        ofxSCBus* sendBus = nullptr;         // the track's taps: post ++ pre (2N)
        bool sendRunning = false;
        float gr = 0.0f;                     // compressor gain reduction (dB), read with the VU
        ofxSCBus* vuBus     = nullptr;
        ofxSCBus* insertBus = nullptr;
        ofxSCBus* mixBus    = nullptr;       // buses: what the tracks write into
        int  srcBus = -1;
        float sentMute = -1.0f;
        int   sentScBus = -2;                // -2: nothing sent yet
        float sentScKey = -1.0f;
        float sentScGain = -1.0f;
        int   scMode = 0;                    // 0 off, 1 same server, 2 via Oceanode (any source relayed)
        std::array<int, 3>   sentScBusMore{{-2, -2, -2}};
        std::array<float, 3> sentScGainMore{{-1.0f, -1.0f, -1.0f}};
        float sentScKeyMore = -1.0f;
        int   scFirstRelay = -1;             // track index of a relayed first source, -1 none
        std::array<int, 3>   scMoreRelay{{-1, -1, -1}};      // track index of a relayed extra source, -1 none
        std::array<float, 3> scMoreRelayGain{{1.0f, 1.0f, 1.0f}};
        std::array<float, 2> key{0.0f, 0.0f}; // held pre/post keys for other servers
        int   keyNeededMask = 0;             // cross-server taps: bit 0 pre, bit 1 post

        // Meters and display
        std::vector<float> vu, peak, peakAge;
        scEQEditor eqEditor;
        bool eqCurveDirty = true;
        scGuiMeshCache miniCurveMesh;
    };

    struct MasterRuntime {
        ofxSCBus* bus = nullptr;             // the strips write here while active
        ofxSCBus* vuBus = nullptr;           // MasterOut's meter
        ofxSCSynth* out = nullptr;           // mixerProMasterOutN, last
        bool outRunning = false;
        bool active = false;                 // strips routed into bus
        FxStage st[MST_COUNT];
        std::vector<float> vu;
    };

    struct ServerState {
        MasterRuntime master;
        bool active = false;                 // this node is part of the server's graph
        std::vector<ofxSCSynth*> order;      // our synths in execution order
        int placedBefore = -1;               // the node the last graph build put us before (-1: none)
        std::map<int, int> outputBuses;
        int silentBus = 0;
    };

    // --- servers ---
    std::vector<serverManager*> servers;
    std::map<ofxSCServer*, ServerState> serverStates;
    // A strip's server index <-> the server running it. With Follow Graph
    // Server on and every strip on one server (the "home" index), the home
    // index means the server that runs this node's graph (followServer) and
    // every other server runs none of its strips. Otherwise as named.
    int serverIndexOf(ofxSCServer* server) const;
    ofxSCServer* serverAt(int index) const;
    bool isServerActive(int index) const;

    // --- Follow Graph Server (Inspector, off by default) ---
    // For a mixer inside a MacroMixer source: its strips play on whichever
    // server builds its graph, so the MacroMixer can start the source on a
    // free server. Only when every strip names the same server.
    ofParameter<bool> followGraphServer;
    // --- Mute Pauses Sources (Inspector, on by default) ---
    // A strip silenced by mute or solo stops asking for its input: the nodes
    // that feed nothing else are paused on the server (serverManager::
    // updateGraphSuspension) after Pause Delay seconds, and resume at once.
    ofParameter<bool> pauseMuted;
    ofParameter<float> pauseDelay;
    // Whether the strip still uses what arrives at its input
    bool stripNeedsSource(const Track& tr);
    std::vector<bool> sentNeedsSource;     // per track, as last told to the servers
    void updateSourcePausing();
    ofxSCServer* followServer = nullptr;   // the server running the strips while following
    int followHome() const;                // the strips' common server, or -1 (not following)
    int rawServerIndexOf(ofxSCServer* server) const;
    ofxSCServer* rawServerAt(int index) const;
    // A graph walk by `server` reached the node: the first one takes the strips.
    void noteFollowWalk(ofxSCServer* server);
    // The switch or the strips' servers changed: move the strips to the
    // servers they now name and rebuild every server's graph.
    void resetFollow();

    // --- node parameters ---
    ofParameter<bool> showWindow;
    ofParameter<bool> showFaders;
    ofParameter<vector<float>> gainVec;
    ofParameter<vector<float>> balanceVec;
    ofParameter<vector<float>> masterLevel;
    ofParameter<int> numTracks;
    ofParameter<int> numChannels;
    ofParameter<float> vuAttack, vuRelease;
    ofEventListeners nodeListeners;
    int currentChannels = 2;
    float nextMeterRead = 0.0f;
    bool rebuildingTracks = false;
    int  pendingTrackCount = -1;   // a Num Inputs change, applied in update()
                                   // (inputs can't change while the node GUI draws)
    bool pendingFaderUpdate = false; // Show Faders also changes the node layout
    bool pendingTrackLabelsUpdate = false;

    // --- tracks ---
    std::vector<std::unique_ptr<Track>> tracks;
    void setTrackCount(int count);
    void addTrack();
    void removeLastTrack();
    void syncTrackInputNames();
    void useLegacyInputNames();
    void syncFaderNames();
    void useLegacyFaderNames();
    void reorderNodeParameters();
    std::vector<std::unique_ptr<Track>> buses;
    int pendingBusCount = -1;
    std::vector<std::unique_ptr<Track>> returns;
    int pendingReturnCount = -1;
    void setReturnCount(int count);
    void addReturn();
    void removeLastReturn();
    void updateSends(Track& tr);
    void dropSends(Track& tr, bool sendFree);
    void refreshSends();
    float currentBpm = 120.0f;

    // --- master section (node parameters, one runtime per server) ---
    ofParameter<bool>  mHp, mHp24, mEq, mMax, mMaxIsp, mLim;
    ofParameter<float> mHpFreq, mMaxDrive, mMaxCeiling, mMaxCharacter, mLimCeiling;
    std::array<ofParameter<float>, scEQEditor::NUM_BANDS> mEqFreq, mEqGain, mEqShape;
    scEQEditor mEqEditor;
    bool mEqCurveDirty = true;
    bool masterWanted(int k) const;
    void updateMaster(ofxSCServer* server);
    void updateMasterAll();
    void masterRouting(ofxSCServer* server);
    void sendMasterStage(ofxSCServer* server, int k);
    void destroyMaster(ofxSCServer* server, bool sendFree);
    int  masterInput(ofxSCServer* server);
    void refreshStripOuts(ofxSCServer* server);
    ofxSCSynth* firstSynthOfZone(ofxSCServer* server, int zone);   // 2 returns+master, 3 master
    void orderInsertAfter(ofxSCServer* server, ofxSCSynth* added, ofxSCSynth* after);
    // Track reorder / delete from the window, applied in update()
    int pendingMoveFrom = -1, pendingMoveTo = -1, pendingDelete = -1;
    std::vector<ofAbstractParameter*> stripParams(Track& t);
    void reorderTracks(const std::vector<int>& order);   // order[new] = old
    bool holdGraphRefresh = false;                       // refreshGraph deferred while true
    void initStrip(Track& t, const std::string& n);
    void setBusCount(int count);
    void addBus();
    void removeLastBus();
    void setStripServer(Track& tr, int server);
    std::vector<Track*> allStrips();
    // allStrips() order without building the vector; for per-frame loops whose
    // bodies add or remove no strips
    template<class F> void forEachStrip(F&& f) {
        for(auto& t : tracks) f(t.get());
        for(auto& b : buses) f(b.get());
        for(auto& r : returns) f(r.get());
    }
    // FX tracks: the outputs made, and where slot k's is among the outputs
    int fxOutputs = 0;
    uint64_t fxRouteResets = 0;   // clearFxRoutes calls (fxRouteEpoch)
    int fxPortIndex(int slot) const { return (int)servers.size() + slot; }
    int fxBusFor(ofxSCServer* server, int slot);   // -1: none (yet)
    bool routedToFx(Track& tr);                    // writes into an FX output now
    void applyFxRole(Track& t, int role);
    Track* busFor(const Track& tr) const;    // the live-able bus a track goes to
    bool routedToBus(const Track& tr) const; // ... and that bus is running
    int  trackOutBus(Track& tr);
    void refreshTrackOutputs();
    bool isSilenced(const Track& tr) const;
    int  eqId(const Track& tr) const { return tr.isReturn ? 1500 + tr.index : (tr.isBus ? 1000 + tr.index : tr.index); }
    static constexpr int MASTER_PANEL = 2000;
    Track* eqTarget();
    // A strip's insert settings as one list: the block and key each is saved
    // under ("comp" / "ratio"), its parameter, and what it is when a saved
    // state lacks it. saveStrip, loadStrip and applyStripMorph all read it, so
    // a control added here is saved, loaded and morphed. In loadStrip's order
    // of setting: every value first, the six On switches last (an insert
    // switched on takes its settings as they then stand).
    struct StripField {
        enum Kind { Float, Bool, Int };
        const char* block;
        const char* key;
        Kind kind;
        ofParameter<float> Track::*f;
        ofParameter<bool> Track::*b;
        ofParameter<int> Track::*i;
        float fallback;          // a state without it
        float returnFallback;    // the same on a return strip
        bool isSwitch;           // the insert's On
    };
    static const std::vector<StripField>& stripFields();
    ofJson saveStrip(Track& tr);
    void loadStrip(Track& tr, const ofJson& j);
    // The mixerPro block presetSave writes
    ofJson mixerState();
    // --- MacroMixer sound morph ---
    ofJson morphStart, morphTarget;
    bool isStripControl(const std::string& name) const;
    // Sets only the sound of a strip / the master from a (blended) block,
    // leaving names, colours, servers and the adapter alone; each value is
    // sent only when it changes.
    void applyStripMorph(Track& tr, const ofJson& j);
    void applyMasterMorph(const ofJson& m);
    void applyMorphState(const ofJson& state);
    void setChannelCount(int channels);
    bool anySolo() const;
    void updateMutes();
    void refreshGraph();

    // --- synths ---
    std::string trackDefName() const;
    std::string insertDefName(int variant) const;
    void createRuntime(Track& tr, ofxSCServer* server);
    void destroyRuntime(Track& tr, bool sendFree);
    void updateInsert(Track& tr);
    // Strip inserts (FxKind) and the chain
    std::vector<ofAbstractParameter*> fxParams(Track& t);
    ofParameter<bool>& fxSwitch(Track& tr, int k);
    void updateFx(Track& tr, int k);
    void sendFx(Track& tr, int k);
    void sendHP(Track& tr);
    void sendComp(Track& tr);
    void sendSat(Track& tr);
    void sendEcho(Track& tr);
    void sendRvb(Track& tr);
    void sendWide(Track& tr);
    void processFxTimers();
    float fxOffDelay(const Track& tr, int k) const;
    float rvbTail(const Track& tr) const;
    float echoDelaySec(const Track& tr) const;
    int  stageOutBus(const Track& tr, int pos) const;
    ofxSCSynth* stageSynth(const Track& tr, int pos) const;
    int  stageInput(const Track& tr, int pos) const;
    ofxSCSynth* chainSynthAfter(const Track& tr, int pos) const;
    void applyInputRouting(Track& tr);
    void sendAll(Track& tr);
    void sendLevel(Track& tr);
    void sendMasterLevel(Track& tr);
    void sendEQ(Track& tr);
    int  outBusFor(ofxSCServer* server);
    void orderInsertBefore(ofxSCServer* server, ofxSCSynth* added, ofxSCSynth* before);
    void orderReplace(ofxSCServer* server, ofxSCSynth* oldSynth, ofxSCSynth* newSynth);
    void orderRemove(ofxSCServer* server, ofxSCSynth* synth);
    void requireSynthdefs();
    void routeSidechains();
    int  sourceChannels(Track& tr);
    std::vector<float> adaptMatrix(const Track& tr, int inputs) const;
    void updateAdapter(Track& tr);
    void dropAdapter(Track& tr, bool sendFree);
    int  chainInput(const Track& tr) const;
    void sendSidechainKeys();
    void sendSidechainShape(Track& tr);
    // Every valid sidechain source of a strip (track indices, the first one first)
    int sidechainSources(const Track& tr, std::array<int, MAX_SC_SOURCES>& out) const;
    void setSidechainMore(Track& tr, const ofJson& list);
    int  vuBusChannels() const { return currentChannels + 5; }   // VU + pre/post keys + held keys + comp GR

    // --- publishing (as GrainBox / BeatRepeat Pro) ---
    struct PublishAction {
        std::string key;
        ofAbstractParameter* parameter = nullptr;
        std::function<std::shared_ptr<ofxOceanodeAbstractParameter>()> add;
        bool output = false;                 // a node output (VU): no typed value
    };
    std::map<std::string, PublishAction> publishActions;
    scDropdowns dropdowns;               // option names of the window combos: published, they are dropdowns
    std::vector<std::string> publishedKeys;
    std::map<std::string, std::shared_ptr<ofxOceanodeAbstractParameter>> nodeHandles; // published or fader
    std::vector<std::string> faderKeys;
    bool publishedSeparatorAdded = false;
    bool faderSeparatorAdded = false;
    bool submasterFaderSeparatorAdded = false;
    void registerTrackActions(Track& tr);
    void unregisterTrackActions(Track& tr);
    bool isPublished(const std::string& key) const;
    bool hasNodeConnection(const std::string& key) const;
    bool publishKey(const std::string& key);
    bool unpublishKey(const std::string& key);
    void syncPublished(const std::vector<std::string>& keys);
    void updateFaders();
    void syncFaderSeparators();
    Track* stripForLevelKey(const std::string& key);
    void ensureFaderBadge(Track& tr);
    void removeFaderBadge(Track& tr);
    void removeNodeHandleIfUnused(const std::string& key);
    void drawPublishPopup(const std::string& key);
    void drawPublishItems(const std::string& key, const char* title, bool focus);
    void markPublished(const std::string& key) const;
    // --- timeline: "Add to Timeline" straight from the window ---
    // A control added to the timeline gets a node parameter (the timeline
    // binds parameters by their path in the node), hidden from the node GUI
    // (ofxOceanodeParameterFlags_NoGuiWidget) unless it is also published
    // or a shown fader. Kept while a timeline track binds it (saved with the
    // mixer, recreated before the timeline resolves its bindings).
    std::vector<std::string> timelineKeys;
    float nextTimelinePrune = 0.0f;
    // A Level's parameter is named after its track: renaming the track moves
    // its timeline bindings to the new name (syncFaderNames). Not while
    // reordering: the names follow the tracks to their new strips, and so
    // does the timeline, by name.
    bool reorderingTracks = false;
    std::shared_ptr<ofxOceanodeAbstractParameter> timelineHandle(const std::string& key);
    bool isOnTimeline(const std::string& key) const;
    void updateHandleVisibility(const std::string& key);
    void drawTimelineItems(const std::string& key);
    void pruneTimelineKeys();
    template<typename T>
    void addAction(const std::string& key, ofParameter<T>& parameter) {
        PublishAction action;
        action.key = key;
        action.parameter = &parameter;
        ofParameter<T>* p = &parameter;
        action.add = [this, p]() -> std::shared_ptr<ofxOceanodeAbstractParameter> { return addParameter(*p); };
        publishActions[key] = action;
    }
    void addOutputAction(const std::string& key, ofParameter<vector<float>>& parameter) {
        PublishAction action;
        action.key = key;
        action.parameter = &parameter;
        action.output = true;
        ofParameter<vector<float>>* p = &parameter;
        action.add = [this, p]() -> std::shared_ptr<ofxOceanodeAbstractParameter> { return addOutputParameter(*p); };
        publishActions[key] = action;
    }
    void drawVuPublishMenu(const std::string& key);
    ofParameter<vector<float>> masterVuOut;

    // --- window ---
    bool windowVisible = false;
    int editTracks = 0, editChannels = 0, editBuses = 0, editReturns = 0;   // toolbar fields while being typed in
    int selectedEqTrack = -1;
    int panelTab = 0;                          // channel panel: 0 EQ, 1 HP, 2 Comp, 3 Sat, 4 Echo, 5 Reverb, 6 Width
    int masterTab = 0;                         // master panel: MasterStage
    std::vector<float> masterVU, masterPeak, masterPeakAge;
    void drawWindow();
    void drawToolbar();
    void drawMasterStrip(float w, float h);
    void drawTrackStrip(Track& tr, float w, float h);
    // (its parts, and what they share: the strip's rectangle, its paddings and where the next row goes)
    struct StripDraw {
        float w, h, zoom, pad, innerW;
        ImDrawList* dl;
        ImVec2 start, end;
        bool silenced;
        ImU32 edge;
        float y;
    };
    void drawStripRouting(Track& tr, StripDraw& v);
    void drawStripInserts(Track& tr, StripDraw& v);
    void drawStripFader(Track& tr, StripDraw& v);
    // The least height a strip needs without overlapping (a fader of 40 px);
    // compact: without the EQ curve preview, the first thing dropped when the
    // window (or an open editor) leaves too little room
    float trackStripMinHeight(float w, bool compact) const;
    // Its master is as wide as its N Chan.
    int getOutputNumChannels(int) override { return numChannels.get(); }
    // A track's origin synth: from the node wired into it, up its "In"
    // cables (through the effects) to the node that makes the sound
    scNode* originOf(Track& tr);
    void viewInCanvas(scNode* node);
    void goToWindow(scNode* node);
    std::string pendingWindowFocus;          // a window to focus once it exists
    int pendingWindowFocusFrames = 0;
    float masterStripMinHeight() const;
    bool stripCompact = false;
    void drawEqPanel(float w, float h);
    void drawCompPanel(Track& tr);
    void drawRvbPanel(Track& tr);
    void drawHpPanel(Track& tr);
    void drawSatPanel(Track& tr);
    void drawEchoPanel(Track& tr);
    void drawWidePanel(Track& tr);
    void drawMasterPanel(float w, float h);
    bool drawSendKnob(const char* id, float& value, float radius, bool pre, ImU32 colour, bool disabled);
    void drawMiniCurve(Track& tr, ImVec2 pos, ImVec2 size);
    bool drawFader(const char* id, float& gain, ImVec2 pos, ImVec2 size, float maxGain = 2.0f);
    bool drawKnob(const char* id, float& value, float radius, const char* tooltip = nullptr, ImU32 arc = IM_COL32(110, 190, 255, 255));
    void drawMeters(const std::vector<float>& vu, const std::vector<float>& peak, ImVec2 pos, ImVec2 size, bool bus = false);
    void updatePeaks(std::vector<float>& vu, std::vector<float>& peak, std::vector<float>& age, float dt);
    void recomputeEqCurve(Track& tr);

    static float gainToPos(float gain);
    static float ampToDb(float amp);
};
