//
//  scSynthdef.h
//  ofxOceanodeSuperCollider
//
//  Created by Eduard Frigola Bagué on 31/7/23.
//

#ifndef scSynthdef_h
#define scSynthdef_h

#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"
#include "../../timing/scSchedulingCompat.h"
#include "../../timing/scTransportSync.h"
#include "../../synthdefs/scSynthdefCompiler.h"
#include "../boxSynths/shared/scGlobalPitch.h"
#include <set>

class ofxSCSynth;
class ofxSCServer;
class ofxSCServer;

struct synthdefDesc{
    string filepath;
    string name;
    string type;
    map<string, map<string, string>> params;
    string description;
    string category;
    vector<std::pair<string, int>> variables;
    // The value a new node starts each variable with (the SynthDef's
    // variableDefaults; 1 where it names none). Same order as `variables`.
    // A preset saved before the synth had the variable has no value for it,
    // so it opens at this one: the size the synth used to have.
    vector<int> variableDefaults;
    int variableDefault(size_t index) const {
        if(index >= variables.size()) return 1;
        const int value = index < variableDefaults.size() ? variableDefaults[index] : 1;
        return std::max(1, std::min(value, std::max(1, variables[index].second)));
    }
};

class scSynthdef : public scNode {
public:
    scSynthdef(synthdefDesc description);
    ~scSynthdef(){
        instances().erase(this);
        scGlobalPitch::unfollow(this);
        // Every scheduled-event handler this node registered points at members
        // that are about to go away.
        scScheduling::unregisterOwner(this);
        scSynthdefCompiler::get().cancel(this);
        freeAll();
    }
    
    void setup() override;
    void update(ofEventArgs &e) override;
    void loadBeforeConnections(ofJson& json) override;
    void presetRecallBeforeSettingParameters(ofJson& json) override;


    void presetWillBeLoaded() override{
        //        isPresetLoading = true;
    }
    
    void activateConnections() override{
        //        isPresetLoading = false;
    }
    
    void presetHasLoaded() override{
        //        isPresetLoading = false;
    }
    
    void activate() override;
    
    void deactivate() override;

    bool isAudioEnabled() const override { return synthOn.get(); }
    void applyAudioEnabled(ofxSCServer* server) override;
    void applyGraphSuspended(ofxSCServer* server, bool suspended) override;
    // Every run state sent for a synth goes through this
    bool shouldRun(ofxSCServer* server);
    void setBypassedOutputBus(ofxSCServer* server, int index, int bus) override {
        bypassedOutputBuses[server][index] = bus;
    }
    
    void buildSynth(ofxSCServer* server) override;
    std::string requiredSynthdefFolder() const override { return ofFilePath::getEnclosingDirectory(synthDescription.filepath,false); }
    std::vector<std::string> requiredSynthdefFiles() override;
    void createSynth(ofxSCServer* server) override;
    void moveSynthBefore(ofxSCServer* server, int nodeID) override;
    void free(ofxSCServer* server) override;
    void freeAll();
    
    void setOutputBus(ofxSCServer* server, int index, int bus) override;
    void setInputBus(ofxSCServer* server, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* server, int targetBus = 0) override;
    
    int getOutputBusIndex(ofxSCServer* server, int index) override;
    // Read from the build that is running (scSynthdefOutputs.h)
    int getOutputWrittenChannels(int index) override;
    
    int getLastSynthID(ofxSCServer* server) override;
    
    void resendParametersForNRT() override { resendParams.notify(); }
    // The generic mixer SynthDefs are mixer points as much as the C++ one.
    bool isNRTStemPoint() const override {
        return synthdefName.rfind("PolyMixer", 0) == 0 || synthdefName.rfind("Mixer", 0) == 0;
    }
    // Like Mixer Pro, "Encapsulate All" on a mixer SynthDef only takes its audio inputs
    bool canEncapsulateSubgraphFrom(ofxOceanodeAbstractParameter& parameter) const override {
        return !isNRTStemPoint() || std::any_of(inputs.begin(), inputs.end(), [&](const ofParameter<nodePort>& input) {
            return input.getName() == parameter.getName();
        });
    }
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // A SynthDef with a gate and a pitch control (pitch / note / midinote;
    // velocity / vel optional) plays notes: one per channel (N Chan).
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override;
#endif
    ofEvent<void> resendParams;
    ofEvent<std::pair<ofxSCServer*, int>> resetAudioRateBusAssignments;
    ofEvent<std::tuple<ofxSCServer*, scNode*, int>> setAudioRateBusAssignment;
    
    static synthdefDesc readAndCreateSynthdef(string file);

    // The .scsyndef files of `name` were rebuilt and loaded (SC Code's
    // Promote): every node made from it replaces its synths with the new
    // definition. A channel count that no longer has a build is offered for
    // compiling first, as when N Chan asks for one.
    static int reloadAll(const std::string& name);
    
protected:
    // (protected, not private: scSynthdefVoices plays the same SynthDefs as
    // voices and takes over where a node runs something other than one synth)
    static std::set<scSynthdef*>& instances();
    void reloadDefinition();
    virtual string getSynthdefFilename();
    // Single-type builds (synthdefs/Oceanode/oceanodeTypeBuild.sc): a synth
    // that computes all its types and selects one also comes as builds that
    // hold one type, named <build>@<control><type> (MultimodeFilter12@type3).
    // "@type3" while that control is one plain value with no cable and the
    // build is installed, else "": the ordinary build, which does everything.
    std::string typeBuildSuffix(const std::string& build);
    // Every frame: moves the synths to the build the type control now asks for
    void followTypeBuild();
    static void forgetTypeBuilds();
    bool hasTypeBuilds();
    const std::set<std::string>* typeBuildNames();
    uint64_t typeBuildsKnown = 0;
    bool typeBuildsFound = false;
    // getOutputWrittenChannels' last answer
    struct WrittenMemo {
        std::string build;
        int index = -1, width = -1;
        uint64_t generation = 0;
        float until = 0.0f;
    } writtenMemo;
    // A type that keeps changing (a timeline lane or snapshots stepping
    // through it) would swap the synth at every step, with a click each time:
    // two changes within 2 s keep the ordinary build for the next 10 s.
    int   typeSeen = -1;
    int   typeChanges = 0;          // the first one is the preset's own value
    float typeChangedAt = -100.0f;
    float typeHoldUntil = 0.0f;
    // The channel count of that build, for compiling it when it is missing
    virtual int synthdefBuildChannels() { return numChannels; }
    // Replace every synth with one of getSynthdefFilename(), parameters and
    // bus wiring included, in place of the old one.
    virtual void replaceSynths();
    // A variable of the SynthDef that is not an ordinary node parameter (a
    // subclass shows it its own way): then the subclass holds its value.
    virtual bool hasVariableParameter(const std::string& name) const { return true; }
    virtual int variableValue(const std::string& name) { return getParameter<int>(name); }
    virtual void setVariableValueSilently(const std::string& name, int value) {
        getParameter<int>(name).setWithoutEventNotifications(value);
    }
    // A timeline value for a control, ahead of its instant: true when a
    // subclass sent it its own way (inside the instant's ScopedTimetag).
    virtual bool sendScheduledValue(const std::string& control, const std::string& value) { return false; }
    void resizeAudioInputs();
    // N Chan / a variable asks for a definition with no .scsyndef: keep the
    // current synths paused and ask scSynthdefCompiler for it.
    void waitForSynthdef(const std::string& defName);
    // Declined or failed: go back to what the synths were built with.
    void revertToBuiltSynthdef();
    // True when unknown (no metadata path): then the server decides, as before.
    bool isSynthdefCompiled(const std::string& defName) const;
    // "Load Only Used SynthDefs": the build exists but the server has not
    // read it. Live synths are paused and replaced once it has, as while a
    // build is compiled (waitingForSynthdef); the N Chan listener runs again.
    std::string synthdefFile(const std::string& defName) const;
    bool isSynthdefLoaded(const std::string& defName) const;
    // Something of this node is on a server (Voice Mode: its voices' group)
    virtual std::set<ofxSCServer*> liveServers() const {
        std::set<ofxSCServer*> servers;
        for(const auto& synth : synths) servers.insert(synth.first);
        return servers;
    }
    bool hasLiveSynths() const { return !liveServers().empty(); }
    void waitForSynthdefLoad(const std::string& defName);
    // inChannels and the input / output bus controls of the synth on server
    void resendBusesToSynth(ofxSCServer* server);
    
    ofEventListeners listeners;
    
    std::map<ofxSCServer*, ofxSCSynth*> synths;
    // Bumped whenever a synth object is created, replaced or deleted: the
    // per-parameter "last value sent" caches are only valid for the synths
    // they were filled for (a new synth can even reuse a freed address).
    uint64_t sendCacheEpoch = 0;
    
    synthdefDesc synthDescription;
    std::string synthdefName;
    string file;
    ofParameter<int> numChannels;
    ofParameter<bool> synthOn;
    std::map<ofxSCServer*, std::map<int, int>> bypassedOutputBuses;
    int oldNumChannels;
    bool variableChanged;
    std::map<ofxSCServer*, std::map<int, int>> outputBuses;
    // the bus patched to each audio input, by the input's index: two cables
    // from one multi-output node feed two inputs from two different buses
    std::map<ofxSCServer*, std::map<int, int>> inputBuses;
    std::map<ofxSCServer*, std::map<std::string, std::pair<int, int>>> audioRateState; // name -> (_sel, bus)
    
    ofParameter<bool> doNotDistributeInputs;
    ofParameter<bool> doNotDistributeOutputs;

    // What the synths actually run. While waitingForSynthdef the parameters
    // already ask for another definition, which is being compiled; the synths
    // stay paused, since they would read parameter vectors of the wrong size.
    std::string builtSynthdef;
    int builtNumChannels = 1;
    std::map<std::string, int> builtVariables;
    // Last value seen per variable, to tell a real change from a re-notify
    std::map<std::string, int> lastVariableValues;
    bool waitingForSynthdef = false;

    // A void output banging a trigger input sends 1; the parameter's own value
    // goes back to the synths on a later frame, so SC sees a rising edge.
    struct PendingTriggerRestore {
        uint64_t frame;
        std::function<void(bool force)> resend;
    };
    std::vector<PendingTriggerRestore> pendingTriggerRestores;

    // Sync To Transport, for a SynthDef that uses OceanodeTransport
    // (oceanodeParameter.sc: it declares \tsync with "transport" units). The
    // inspector switch puts the synth's clock on the transport's beat; off
    // (the default) the synth runs free, as it always has.
    bool transportAware = false;
    ofParameter<bool> syncToTransport;
    scTransportSync::Follower transportFollower;
    int transportAnchorId = 0;
    int transportHardId = 0;
    bool transportForceHard = true;
    double transportLastHi = 0.0;
    // The next anchor is a jump: a new or resumed synth starts from it.
    void requestTransportAnchor();
    // Once per frame while synced: the anchors due, timetagged at their instant.
    void sendTransportAnchors();

    // Times in beats (OceanodeTime in oceanodeParameter.sc): its Sec / Beats
    // dropdowns, and the tempo the synths were last told (\tbpm).
    bool tempoAware = false;
    std::vector<std::string> tempoUnitParams;
    float sentTempo = -1.0f;
    void sendTempo(bool force);
};

#endif /* scSynthdef_h */
