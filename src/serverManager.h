//
//  serverManager.h
//  ofxOceanodeSupercollider
//
//  Created by Eduard Frigola on 31/8/23.
//

#ifndef serverManager_h
#define serverManager_h

#include "ofUtils.h"
#include <deque>
#include <vector>
#include <algorithm>
#include <map>
#include <string>
#include <ofConstants.h>
#include <ofEvent.h>
#include <set>
#include <memory>
#include <cstdint>
#include <functional>

class ofxSCServer;
class ofxSCSynth;
class ofxSCBus;
class scNode;
class scStart;
class scOutput;
class nodePort;

struct scPreferences{
    bool local = true;
    bool loadOnPreset = false;
    // With loadOnPreset: also load the SynthDefs of the other presets in the
    // loaded preset's bank (its folder), in the background once its graph
    // runs, so a later change within the bank needs no loading. Off: only
    // the loaded preset's own.
    bool preloadBank = false;
    // With loadOnPreset: load only what the nodes in use ask for. The big
    // Box folders of Defaults are left out at boot and loaded when a node that
    // needs them enters a graph (scLazyDefaults.h), and a generic SynthDef
    // node loads the one build it plays, not the folder of all its channel
    // counts. Changing N Chan then waits for that build to be read.
    bool loadUsedOnly = false;
    int udpPort = 57110; //u (0-65535)
    std::string bindAddress = "127.0.0.1"; //-B (set to 0.0.0.0 to listen to all)
    int numControlBusChannels = 16384; //c
    // Every output port in the graph takes MAX_NODE_CHANNELS (128) of these:
    // 4096 left room for only ~30 ports. ~8 MB of server memory at -z 64.
    int numAudioBusChannels = 32768; //a
    int numInputBusChannels = 2; //i
    int numOutputBusChannels = 16; //o
    int blockSize = 64; //z
    int hardwareBufferSize = 64; //Z
    int hardwareSampleRate = 44100; //S
    int numBuffers = 1024; //b
    int maxNodes = 1024; //n
    int maxSynthDefs = 1024; //d
    int memSize = 2048576; //m
    int numWireBufs = 8192; //w
    int numRGens = 64; //r
    int maxLogins = 1; //l
    float safetyClipThreshold = 1.26; //s
    std::string deviceName = "nil"; //H (output device, second arg)
    std::string inputDeviceName = "nil"; //H (input device, first arg)
    int verbosity = 0;
    std::string ugensPlugins = ""; //-U (list of paths separated by :)
    // Folders of the Extensions that this server does not load, comma
    // separated ("nn.ar,FluidCorpusManipulation"). Measured in an empty
    // scsynth: nn.ar (RAVE) 59 MB, FluCoMa 10 MB. A node that needs one does
    // not play on a server without it. Takes effect when the server restarts.
    std::string excludedExtensions = "";
};

// scsynth's -U: the custom UGen folders (a preference), else the app's own
// data/Supercollider/Extensions, plus scsynth's bundled plugins (scsynth does
// not search its standard locations once -U is given). Empty: no -U (the
// standard locations, ~/Library/Application Support/SuperCollider/Extensions).
// macOS uses a temporary symlink view that excludes Supernova plugin variants;
// installed packages remain unchanged, including across Sync updates.
std::string scUgenPluginPaths(const std::string& ugensPlugins, const std::string& scsynthPath, const std::string& excludedExtensions = "");

// scsynth's size options, the same for the live server (scStart) and for the
// one a render starts (renderNRTOnce): a score captured on the first must fit
// the second. Buses, buffers, nodes, SynthDefs, memory, wires, random
// generators, logins and the block size; the output channels are each one's own.
inline std::vector<std::string> scServerSizeArgs(const scPreferences& p){
    return {"-c", ofToString(p.numControlBusChannels),
            "-a", ofToString(p.numAudioBusChannels),
            "-i", ofToString(p.numInputBusChannels),
            "-z", ofToString(p.blockSize),
            "-b", ofToString(p.numBuffers),
            "-n", ofToString(p.maxNodes),
            "-d", ofToString(p.maxSynthDefs),
            "-m", ofToString(p.memSize),
            "-w", ofToString(p.numWireBufs),
            "-r", ofToString(p.numRGens),
            "-l", ofToString(p.maxLogins)};
}

#ifdef TARGET_OSX
// Puts the audio devices scsynth is about to open at `wanted` Hz, so that it
// can be started without -S. scsynth 3.13's own handling of -S (the sample-rate
// merge in SC_CoreAudioDriver::DriverSetup) writes past a heap block when the
// input and output are different devices with different sample-rate lists,
// which aborted it at random a few seconds after launch.
// The names are the ones given to -H; one that matches no device means the
// system default. Returns the rate the devices were left at (the nearest one
// they all support when `wanted` is not), or 0 when they could not be brought
// to a common rate.
double scPrepareDeviceSampleRate(const std::string& inputDeviceName, const std::string& outputDeviceName, bool usesInput, double wanted);
#endif

class serverManager{
public:
    serverManager();
    ~serverManager();
    
    void setup();
    void draw();
    
    void boot();
    void initialize();
    void kill();
    void sendQuit();   // frees every node, then /quit
    void prepareForRestart();
    void loadDefs(bool loadAll = false);
    void setSynthdefReloadCallback(std::function<void()> callback){ synthdefReloadCallback = callback; }

    // Capture the same OSC graph used by realtime SC and prepare it for NRT.
    // The graph is restored to realtime operation when endNRTCapture() is
    // called, so nodes and SynthDefs do not need a second implementation.
    bool beginNRTCapture();
    void endNRTCapture(double endTime = -1.0);
    // Writes the patch's complete parameter state into the score. Called the
    // moment a capture starts rolling, while the clock still reads zero.
    void resendAllParametersForNRT();

    // One renderable layer: the audio arriving on `bus`, named after the
    // subgraph that produces it.
    struct NRTStem {
        std::string name;
        int bus = -1;
        // The mixer this input arrives at, so stems can be grouped by mixer.
        std::string mixerName;
    };
    // Every connected input of every mixer point in the graph. Empty inputs
    // are skipped, so a track with nothing patched in produces no file.
    std::vector<NRTStem> getNRTStems() const;
    bool writeNRTScore(const std::string& path, double endTime = -1.0) const;
    double nrtBlockSeconds() const;
    // Render Audio's live sources (scNode::getLiveSourceChannels): the synth
    // of each (its id in the capture) gets a player of its live recording
    // right after it in the master and stem scores, replacing what it writes.
    // delay: score seconds before the recording's start (the transport lead).
    struct NRTLiveTake { int node = -1; int channels = 2; std::string path; int bus = -1; };   // bus: the node's, when the score does not say
    void setNRTLiveTakes(const std::vector<NRTLiveTake>& takes, double delay) { nrtLiveTakes = takes; nrtLiveDelay = delay; }
    // Takes whose synth the last score written did not contain (not played).
    int getNRTLiveTakesMissing() const { return nrtLiveMissing; }
    // Same capture, but the file-writing synth reads `bus` instead.
    bool writeNRTStemScore(const std::string& path, double endTime, int bus) const;
    // Bake (scBake): the same capture, but the file is `channels` channels of
    // `bus`, raw. The output synth is pointed at a silent bus and muted, and a
    // BakeTap<channels> synth (loaded from tapFolder) copies the bus to the
    // file's outputs from the tail of the tree, after every node.
    bool writeNRTBakeScore(const std::string& path, double endTime, int bus, int channels,
                           const std::string& tapFolder) const;
    // Whether the current graph plays `node` (it is upstream of an Output).
    bool hasNode(const scNode* node) const {
        return std::find(nodesList.begin(), nodesList.end(), node) != nodesList.end();
    }
    std::size_t getNRTEventCount() const;
    // Whether any Output on this server has something patched into it. A
    // server with none makes no sound, so an offline render can skip it.
    bool hasConnectedOutput() const;
    // Renders a score with scsynth. A VST instrument the score sends notes
    // to carries a probe (OceanodeNRTProbe, see writeNRTScore); one that
    // stayed silent for the whole render -- a plugin can open without an
    // error and never sound -- makes it render again, up to three times.
    int renderNRT(const std::string& scorePath, const std::string& outputPath, int outputChannels = 2) const;
    int renderNRTOnce(const std::string& scorePath, const std::string& outputPath, int outputChannels) const;
    // The probed VST nodes of each score written (by score path).
    std::vector<NRTLiveTake> nrtLiveTakes;
    double nrtLiveDelay = 0.0;
    mutable int nrtLiveMissing = 0;
    mutable std::mutex nrtProbeMutex;
    mutable std::map<std::string, std::vector<int>> nrtProbeIds;
    
    void setVolume(float volume);
    void setDelay(int delay);
    
    void setStereoMix(bool stereomix);
    void setStereoMixSize(int stereomixSize);
    void setHardwareSampleRate(int sampleRate);
    int getSampleRate() const { return preferences.hardwareSampleRate; }
    
    void recomputeGraph();
    // freeGroup false: only the graph's own nodes are freed (a rebuild in
    // place, after a SynthDef that was missing has been loaded)
    void teardownGraphForPresetLoad(bool freeGroup = true);
    // Visible scope renderers renew a lease; all viewers of a bus share one
    // capture. No polling or synths for folded nodes outside the viewport.
    const std::vector<float>* requestFoldedWaveform(const nodePort& port);
    
    void addOutput(scOutput* output);
    void removeOutput(scOutput* output);
    
    void setAudioDeviceNames(const std::string& outputDeviceName, const std::string& inputDeviceName, int inputChannels = 0, int outputChannels = 0);
    
    ofxSCServer* getServer(){return server;}
    // Bumped whenever every synth in the default group is gone at once: a
    // teardown (/g_freeAll) or a server (re)initialisation, which also resets
    // the bus allocators. Nodes that keep synths outside the graph compare it
    // with the value they built against (see scAnalyzerBinding).
    uint64_t getGraphGeneration() const { return graphGeneration; }
    static int getSampleRateForServer(ofxSCServer* server);

    // The servers behind these managers, in order, leaving out any that has
    // none: what ofxSCBuffer::onEveryServer and commonFreeIndex take.
    static std::vector<ofxSCServer*> serversOf(const std::vector<serverManager*>& managers){
        std::vector<ofxSCServer*> result;
        for(auto* manager : managers){
            if(manager != nullptr && manager->getServer() != nullptr) result.push_back(manager->getServer());
        }
        return result;
    }
    
    // Coalesced rebuild: an Output's input changing (a connection made or
    // removed) only marks the graph; it is rebuilt once, on the next update.
    // Rewiring several connections in one go (portalize, a node moving its
    // inputs) then costs one rebuild, and sources that are disconnected and
    // reconnected within the same frame are not freed and recreated.
    void requestRecomputeGraph(){ recomputePending = true; recomputeRetryAt = 0.0f; }
    // A rebuild that was asked for and has not announced itself yet: put off
    // to the next update (SynthDefs still loading), or sent and waiting for
    // the server's /synced (a graph with a mixer). graphComputed follows.
    bool isGraphRebuildPending() const { return recomputePending || mixerGraphSyncID >= 0; }

    // ── Graph suspension (SC Mixer Pro: "Mute Pauses Sources") ──────────────
    // A node whose audio only ever reaches silenced mixer strips is paused on
    // the server (/n_run 0) after a short delay, and resumed the moment any
    // path from it is heard again. It is a pass of its own over the built
    // graph: muting never rebuilds anything. Nodes decide what they are able
    // to pause (scNode::applyGraphSuspended); the rest keep running.
    // Call when what a node answers to needsInputAudio() may have changed.
    void requestSuspendUpdate(){ suspendDirty = true; }
    // Seconds a node stays running after it stops being heard (tails)
    void setSuspendDelay(float seconds){ suspendDelay = seconds < 0.0f ? 0.0f : seconds; }

    bool hasGraphNodes() const { return !nodesList.empty(); }
    const std::vector<scNode*>& getGraphNodes() const { return nodesList; }
    // Whether the graph runs nodes besides its Outputs and MacroMixer audio
    // bridges: a server that only plays a mixer's (silent) bridge is free for
    // the mixer's next graph (MacroMixerServerAllocator).
    bool hasSoundNodes() const;
    // The folder holding a SynthDef, by name; empty when unknown.
    std::string synthdefFolderOf(const std::string& synthdef) const {
        const auto found = synthdefFolders.find(synthdef);
        return found == synthdefFolders.end() ? std::string() : found->second;
    }
    // Tickets are submitted only by a successful rebuild. An older /synced
    // cannot release resources retired after that rebuild was submitted.
    uint64_t requestMixerRouting(std::shared_ptr<void> lease = {}) {
        if(!initialized) return 0;
        const auto ticket=++mixerRoutingRequested;
        if(lease) mixerRetirements.emplace_back(ticket,std::move(lease));
        requestRecomputeGraph(); return ticket;
    }
    bool mixerRoutingReady(uint64_t ticket) const { return mixerRoutingCompleted>=ticket; }

    void setSynthdefFolders(std::map<std::string, std::string> _synthdefFolders){
        synthdefFolders = _synthdefFolders;
    }

    // A node that creates synths from SynthDefs outside the Defaults folder
    // (e.g. GrainBoxPoly's FX: Echo, SpaceMaster) registers their folder here.
    // Registered folders are loaded by loadDefs() — at boot, before the
    // initialization /sync, and at NRT capture start (score time 0) — and, when
    // registered while the server runs, right away followed by a /sync:
    // areRequiredSynthdefsLoading() is true until scsynth answers it, i.e.
    // until every one of those /d_loadDir has completed.
    void requireSynthdefFolder(const std::string& folder);
    // One build (a .scsyndef), for a node that knows which it plays: loaded
    // like a required folder, and again by loadDefs() after a restart. Only
    // with preferences.loadUsedOnly; otherwise its folder is what is loaded.
    void requireSynthdefFile(const std::string& file);
    // True once the build was asked of the server (or is in a folder that
    // was): a node holding live synths asks before replacing them.
    bool isSynthdefFileRequired(const std::string& file) const;
    bool loadsUsedOnly() const { return preferences.loadOnPreset && preferences.loadUsedOnly; }
    // The Defaults folders left out at boot that this node needs
    // (scLazyDefaults.h), asked for when it enters a graph of this server,
    // which waits for them. Only then: a Box asks every server for its
    // folders in setup(), and it plays on one (requiringForGraph).
    void requireLazyDefaultsFor(const std::string& nodeName);
    // After SynthDefs were installed or rebuilt (Sync, Load Defs), or a
    // preference now wants more of them: sends the builds the running server
    // does not have or has an older copy of, a few at a time.
    void reloadDefs(std::function<void()> done = {});   // done: once the server has read them
    bool areRequiredSynthdefsLoading() const;
    // Loads one .scsyndef into the running server (nothing if it is not
    // running: it is in a folder loaded at boot). Followed by a /sync, so
    // areRequiredSynthdefsLoading() is true until scsynth has read it.
    void loadSynthdefFile(const std::string& path);
    // The same for every .scsyndef in a folder (and its subfolders)
    void loadSynthdefFolder(const std::string& folder);
    // Re-reads the SynthDef metadata and registers new node types, as the
    // "Load Defs" menu does
    void reloadSynthdefModels(){ if(synthdefReloadCallback) synthdefReloadCallback(); }
    
    scPreferences preferences;
    ofEvent<void> graphComputed;
    // The Output nodes on this server
    const std::vector<scOutput*>& getOutputNodes() const { return outputs; }
private:
    // True for folders under the data SynthDef directory, which the full
    // scan in loadDefs() already covers
    static bool isInsideSynthdefRoot(const std::string& folder);
    static constexpr int foldedWaveformSamples = 64;
    struct FoldedWaveform {
        std::unique_ptr<ofxSCSynth> synth;
        std::unique_ptr<ofxSCBus> bus;
        uint64_t lastDrawFrame = 0;
    };
    std::map<int, FoldedWaveform> foldedWaveforms;
    bool foldedWaveformDefAttempted = false;
    bool foldedWaveformDefLoaded = false;
    double lastFoldedWaveformPoll = -1;
    void updateFoldedWaveforms();
    void clearFoldedWaveforms(bool serverReset = false);
    bool loadFoldedWaveformDef();
    // "Mute When Stopped": one OceanodeTransportGate per output of each node
    // that has it on, placed between the node and whatever reads it. They are
    // made again with every graph rebuild (the node order may have changed).
    struct TransportGates {
        std::vector<std::unique_ptr<ofxSCSynth>> synths;
        float level = 1.0f;
    };
    std::map<scNode*, TransportGates> transportGates;
    std::vector<bool> graphMuteWhenStopped;
    // serverGone: its nodes went with the server, there is nothing to free
    void clearTransportGates(bool serverGone = false);
    void updateTransportGates();
    struct SuspendState {
        bool applied = false;      // applyGraphSuspended(server, true) was called
        float deadline = 0.0f;     // when to call it (ofGetElapsedTimef)
    };
    std::map<scNode*, SuspendState> suspension;   // the unheard nodes of nodesList
    bool suspendDirty = false;
    bool suspendWasCapturing = false;
    uint64_t suspendTapEpoch = 0;
    float suspendDelay = 2.0f;
    std::set<scNode*> computeUnheardNodes();
    void updateGraphSuspension();
    // Resumes (when asked) and forgets every suspended node
    void clearGraphSuspension(bool resume);
    // graphComputed, with the readers outside the graph counted again
    void notifyGraphComputed();
    void loadNRTSynthdefs();
    void prepareNodesForNRTCapture();
    
    // Load On Preset: the SynthDef folders of every SC node in the preset and
    // its macros are required (requireSynthdefFolder), so the graph waits for
    // them. forceLoad (NRT capture) sends them all again, into the score.
    void loadSynthdefsFromPreset(const std::string& path, bool forceLoad = false);

    ofEventListeners listeners;
    
    ofxSCServer *server;
    
    bool initialized;
    
    std::vector<scOutput*> outputs;
    std::vector<scNode*> nodesList;
    std::vector<bool> graphAudioEnabled;

    static std::map<ofxSCServer*, int> serverSampleRates;
    
    // Stable allocation per node/output: adding a MacroMixer destination must
    // not renumber the origin's or an unrelated graph's audio buses.
    std::map<scNode*,std::map<int,std::unique_ptr<ofxSCBus>>> busses;
    void releaseGraphBusses();
    // The audio bus pool ran out while reserving a graph rebuild: writes what
    // the pool holds, by range size, and who the graph's share belongs to, to
    // Supercollider/Reports in the data folder. Returns the file's path, or
    // empty when a report of this burst of failures was already written.
    std::string reportAudioBusExhaustion(const std::vector<scNode*>& current, const std::vector<scNode*>& wanted,
                                         scNode* starved, int starvedOutput, int reservedNow);
    uint64_t lastBusReportMs = 0;
    void watchMixerGraphSync();
    ofEventListener mixerGraphSyncListener;
    int mixerGraphSyncID=-1;
    // Load On Preset: a /sync sent after the latest /d_loadDir of SynthDefs
    // the graph needs. recomputeGraph() builds nothing while it is pending:
    // a /s_new for a SynthDef still loading failed ("SynthDef not found")
    // and left its node silent. Its own id, so other nodes' /syncs (tables,
    // buffers) do not hold the graph.
    void watchSynthdefSync();
    void requestSynthdefSync();
    bool waitingForSynthdefs();
    ofEventListener synthdefSyncListener;
    int synthdefSyncID=-1;
    uint64_t synthdefSyncRequestMs=0;
    // Bank preload (preferences.preloadBank, loadSynthdefsFromPreset). Held
    // back until the graph has run a while, then sent a few folders per /sync
    // (sendDeferredPreload): scsynth reads them on its non-real-time thread,
    // which also drains the 1024-slot node notification FIFO, and while it is
    // busy the /n_go of a graph's new synths are dropped. preloadingFolders:
    // sent, not read yet (a preset needing one asks once for a /sync of its
    // own). Each bank once.
    int preloadSyncID=-1;
    std::set<std::string> preloadingFolders;
    std::set<std::string> deferredPreloadFolders;
    std::set<std::string> preloadedBanks;
    uint64_t preloadNotBeforeMs=0;
    void deferPreload();
    void sendDeferredPreload();
    std::map<scNode*, std::map<int, int>> outputBussesRefToNode;
    // source -> destination, with the bus between them, recorded as the graph
    // is built. Gives both the stem list and the chain to walk for its name.
    struct nodeLink { scNode* source = nullptr; scNode* destination = nullptr; int bus = -1; };
    std::vector<nodeLink> nodeLinks;
    std::map<nodePort, std::vector<scNode*>> connections;
    
    std::unique_ptr<ofxSCBus> busFromSilent;
    std::unique_ptr<ofxSCBus> transposeBus;   // Global Transpose / Scale (scGlobalPitch.h)
    // Global Pitch glide: the hidden block the values are written to, and the
    // GlobalPitchGlide synths (one per Global Pitch scope) copying it into
    // transposeBus (scGlobalPitch.h)
    std::unique_ptr<ofxSCBus> glideSourceBus;
    std::vector<std::unique_ptr<ofxSCSynth>> glideSynths;
    void allocateTransposeBus();
    // Timetagged sends closer than this go untimed (ofxSCServer): twice the
    // hardware buffer plus a margin, widened at run time by the lateness
    // scsynth reports (scStart::takeMaxLateSeconds).
    double baseLeadSeconds() const;
    void applyMinimumLead();
    void widenMinimumLead();
    int lateReports = 0;          // "late" lines in the current 5 s window
    double lateMax = 0.0;         // the furthest behind among them
    float lateWindowStart = 0.0f, lastLateAt = 0.0f;
    
    float volume;
    int delay;
    bool stereomix;
    int stereomixSize;
    bool dumpOsc;
    scStart* sc;
    int configuredNumInputBusChannels;
    int configuredNumOutputBusChannels;
    
    bool recomputePending = false;
    // A rebuild waiting for SynthDefs is tried again at most this often (it
    // walks the whole graph); their /synced or a new request retries at once
    float recomputeRetryAt = 0.0f;
    static constexpr float kRecomputeRetrySec = 0.1f;
    std::map<scNode*, ofEventListener> nodeDestroyedListeners;
    bool nodesListChanged = false;
    uint64_t graphGeneration = 0;
    uint64_t mixerRoutingRequested=0,mixerRoutingSubmitted=0,mixerRoutingCompleted=0;
    std::vector<std::pair<uint64_t,std::shared_ptr<void>>> mixerRetirements;
    void completeMixerRouting(uint64_t ticket) {
        mixerRoutingCompleted=std::max(mixerRoutingCompleted,ticket);
        // Destroy leases after compacting the pending list: native destruction
        // can request another graph rebuild from an event callback.
        std::vector<std::shared_ptr<void>> released;
        for(auto it=mixerRetirements.begin();it!=mixerRetirements.end();) {
            if(it->first<=mixerRoutingCompleted) { released.push_back(std::move(it->second)); it=mixerRetirements.erase(it); }
            else ++it;
        }
    }
    std::map<std::string, std::string> synthdefFolders;
    std::function<void()> synthdefReloadCallback;
    
    std::set<std::string> requiredSynthdefFolders;   // see requireSynthdefFolder
    std::set<std::string> requiredSynthdefFiles;     // see requireSynthdefFile
    // Load Only Used SynthDefs: a folder scLazyDefaults leaves out at boot is
    // only loaded for a node that is in a graph here (or for a SynthDef that
    // was found missing), not for a node's setup(), which asks all servers.
    bool requiringForGraph = false;
    // "SynthDef not found" answers already reported (synthdefNotFound)
    std::set<std::string> reportedMissingSynthdefs;
    void synthdefNotFound(const std::string& name);
    // A synth was refused because its SynthDef was not on the server: once
    // what was missing has been read the whole graph is freed and built
    // again, as after a preset load, so nothing stays silent.
    bool rebuildAfterSynthdefLoad = false;
    int missingSynthdefRebuilds = 0;      // since the server booted
    bool everythingRequired = false;      // the fallback of a server whose console is not ours
    bool unnamedSynthdefMissing = false;  // /fail "SynthDef not found" seen (set by the OSC listener)
    void rebuildGraphAfterMissingSynthdef();

    // Load Only Used SynthDefs: what the preset just loaded does not use is
    // taken off the server (sweepUnusedSynthdefs, a few seconds after its
    // graph is up): the single builds of SynthDef nodes that are gone and the
    // Box folders of Defaults no node needs. scsynth frees a SynthDef through
    // a queue of 512 that its audio thread empties once per hardware buffer,
    // and one that does not fit is never freed (measured: 1042 /d_free at
    // once gave back nothing, 16 every 30 ms gave back 200 of 394 MB and the
    // rest was reused). So the names go out a few per frame (sendSynthdefFrees).
    bool sweepPending = false;
    bool graphBuiltSinceSweepAsked = false;   // never on a graph that was not built: its node list is empty
    uint64_t sweepNotBeforeMs = 0;
    std::deque<std::pair<std::string, std::string>> synthdefsToFree;   // name, the file or folder it came from
    uint64_t lastSynthdefFreeMs = 0;
    void sweepUnusedSynthdefs();
    void sendSynthdefFrees();
    void cancelSynthdefFrees(const std::string& origin);   // asked for again

    // reloadDefs(): size and time of every build the server was sent, and the
    // builds still to send
    std::set<std::string> synthdefPathsToLoad(bool loadAll) const;
    std::map<std::string, std::pair<uintmax_t, long long>> synthdefStamps;
    void stampSynthdefs(const std::string& path);
    std::deque<std::string> synthdefFilesToLoad;
    std::deque<std::string> synthdefReloadFrees;   // names of the rebuilt ones: freed before they are loaded
    std::vector<std::function<void()>> synthdefReloadCallbacks;
    bool synthdefReloading = false, synthdefReloadSyncAsked = false;
    uint64_t lastSynthdefReloadMs = 0;
    void sendSynthdefReloads();
    void sendSynthdefLoad(const std::string& path);   // /d_load or /d_loadDir, by what it is
    // Required after loadDefs() ran but before the server was initialized
    std::set<std::string> foldersRequiredDuringInit;
};

#endif /* serverManager_h */
