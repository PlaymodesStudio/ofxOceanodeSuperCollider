//
//  scAnalyzerNode.h
//  ofxOceanodeSuperCollider
//
//  The shared part of the plain-model analysis nodes (SC Info, A2k,
//  PitchTracker, BeatTracker, FFT, FFT HD, Spectrogram, Lissajous): one synth
//  at the tail of the default group reading the In port, and the control buses
//  it writes into. The base keeps
//    - the In / Server / N Chan parameters and their listeners,
//    - the graphComputed subscription (from setup, then on every Server change),
//    - recreate / rebind / clear of the synth (see scAnalyzerBinding.h),
//    - the control buses the synth writes (validated, freed before delete),
//    - activate / deactivate and the output demand (scOutputDemand.h).
//  A node keeps its own parameters, its update() and drawing, and says how its
//  synth is built in buildSynth().
//
//  Header-only, so the app projects need no new file.
//

#ifndef scAnalyzerNode_h
#define scAnalyzerNode_h

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"
#include "../../audio/scLive.h"
#include "scAnalyzerBinding.h"
#include "scOutputDemand.h"

class scAnalyzerNode : public ofxOceanodeNodeModel {
public:
    scAnalyzerNode(const string& name, vector<serverManager*> outputServers)
        : ofxOceanodeNodeModel(name), servers(std::move(outputServers)) {}

    // A node's destructor calls clearSynth(): the bus pointers are its members.
    virtual ~scAnalyzerNode() {}

    void activate() override {
        nodeActive = true;
        if(synth) synth->run(runWanted);
    }

    void deactivate() override {
        nodeActive = false;
        if(synth) synth->run(false);
    }

protected:
    // Registers In, Server and (when maxChannels > 0) N Chan, in that order,
    // and listens to them.
    void addInputParameters(int maxChannels = MAX_NODE_CHANNELS){
        channelLimit = maxChannels;
        addParameter(input.set("In", nodePort()), ofxOceanodeParameterFlags_DisableOutConnection);
        addParameter(serverIndex.set("Server", 0, 0, servers.empty() ? 0 : (int)servers.size() - 1));
        if(maxChannels > 0) addParameter(numChannels.set("N Chan", 1, 1, maxChannels));

        analyzerListeners.push(input.newListener([this](nodePort &){
            refreshSynth();
        }));
        analyzerListeners.push(serverIndex.newListener([this](int &){
            if(wantsSynth()) recreateSynth();
            followServer();
        }));
        if(maxChannels > 0) analyzerListeners.push(numChannels.newListener([this](int &n){
            if(n < 1 || n > channelLimit) return;
            if(wantsSynth()) recreateSynth();
        }));
        // From the start too (not only when Server changes): a node added from
        // the menu never re-bound after a server reboot or an NRT capture
        followServer();
    }

    // For an analyzer whose synth only feeds a display: whether anything
    // reads the result this frame (scOutputDemand.h), with the synth paused
    // on the server while nothing does. The node's own update already skipped
    // its work then, but the synth kept analysing: a hidden Spectrogram cost
    // 2.2 % of a core for a picture nobody saw (2026-12-23). It picks up where
    // it was as soon as it is shown or read again.
    bool runWhileNeeded(){
        const bool needed = demand.needed(*this);
        if(synth != nullptr && (needed != runWanted || synth != runSentTo)){
            runWanted = needed;
            runSentTo = synth;
            synth->run(needed && nodeActive);
        }
        return needed;
    }

    // Whether the synth should run. Nodes with an Enable switch add it here.
    virtual bool wantsSynth() const {
        return input->getNodeRef() != nullptr;
    }

    // Allocates the buses (newControlBus) and creates and runs the synth with
    // "in" = inBus. False when a bus could not be had: the base clears up.
    virtual bool buildSynth(ofxSCServer* server, int inBus) = 0;

    // After the synth and its buses are gone (display state to reset)
    virtual void onSynthCleared() {}

    void refreshSynth(){
        if(wantsSynth()) recreateSynth();
        else clearSynth();
    }

    void recreateSynth(){
        clearSynth();
        if(!wantsSynth()) return;
        if(channelLimit > 0 && (numChannels < 1 || numChannels > channelLimit)) return;
        if(serverIndex < 0 || serverIndex >= (int)servers.size()) return;
        serverManager* manager = servers[serverIndex];
        const int inBus = input->getBusIndex(manager->getServer());
        if(buildSynth(manager->getServer(), inBus) && synth != nullptr) binding.bind(manager, inBus);
        else clearSynth();
    }

    // After a graph rebuild: the synth keeps running and only follows its
    // input to the new bus (see scAnalyzerBinding.h).
    void rebindOrRecreateSynth(){
        if(synth == nullptr || !wantsSynth()
           || serverIndex < 0 || serverIndex >= (int)servers.size()
           || !binding.canRebind(servers[serverIndex])){
            recreateSynth();
            return;
        }
        const int inBus = input->getBusIndex(servers[serverIndex]->getServer());
        if(inBus != binding.inBus()){
            synth->set("in", inBus);
            binding.setInBus(inBus);
        }
    }

    void clearSynth(){
        binding.clear();
        runSentTo = nullptr;   // the next synth starts running
        runWanted = true;
        if(synth != nullptr){
            synth->free();
            delete synth;
            synth = nullptr;
        }
        for(ofxSCBus** slot : ownedBuses){
            if(*slot != nullptr){
                (*slot)->free();
                delete *slot;
                *slot = nullptr;
            }
        }
        ownedBuses.clear();
        onSynthCleared();
    }

    // A control bus of `channels` channels on the server, owned until
    // clearSynth(). False when the server has no such range left.
    bool newControlBus(ofxSCBus*& slot, int channels, ofxSCServer* server){
        slot = new ofxSCBus(RATE_CONTROL, channels, server);
        ownedBuses.push_back(&slot);
        return scLive::bus(server, slot);
    }

    ofParameter<nodePort> input;
    ofParameter<int> serverIndex;
    ofParameter<int> numChannels;

    ofxSCSynth* synth = nullptr;
    scAnalyzerBinding binding;
    scOutputDemand demand;
    bool        nodeActive = true;
    bool        runWanted  = true;      // runWhileNeeded: what the synth was last told
    ofxSCSynth* runSentTo  = nullptr;   // ... and which synth
    vector<serverManager*> servers;

private:
    void followServer(){
        serverGraphListener.unsubscribe();
        if(serverIndex.get() >= 0 && serverIndex.get() < (int)servers.size())
            serverGraphListener = servers[serverIndex]->graphComputed.newListener([this](){
                // Same as answering every rebuild: with no synth and none
                // wanted, a recreate would only clear what is already clear
                if(synth != nullptr || wantsSynth()) rebindOrRecreateSynth();
            });
    }

    int channelLimit = MAX_NODE_CHANNELS;
    vector<ofxSCBus**> ownedBuses;
    ofEventListeners analyzerListeners;
    ofEventListener serverGraphListener;
};

#endif /* scAnalyzerNode_h */
