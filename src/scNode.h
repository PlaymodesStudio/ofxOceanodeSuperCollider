//
//  scNode.h
//  ofxOceanodeSuperCollider
//
//  Created by Eduard Frigola on 27/7/23.
//

#ifndef scNode_h
#define scNode_h

#include "ofxOceanodeNodeModel.h"
#include <map>
#include <set>
#include <cstdint>

class ofxSCServer;
class scNode;

class nodePort{
public:
    nodePort() = default;
    nodePort(int _index, scNode* _nodeRef, std::shared_ptr<void> _owner = {}) : index(_index), nodeRef(_nodeRef), owner(std::move(_owner)){};
    
    int getIndex() const {return index;};
    scNode* getNodeRef() const {return nodeRef;};
    
    int getBusIndex(ofxSCServer* server) const;
    
    // Define the less-than operator for nodePort
    bool operator<(const nodePort& other) const {
        if (index != other.index) {
            return index < other.index;
        }
        return nodeRef < other.nodeRef;
    }
    
    bool operator==(const nodePort& other) const {
        return (index == other.index && nodeRef == other.nodeRef);
    }
private:
    int index = -1;
    scNode* nodeRef = nullptr;
    // Resource ports keep their private audio processor alive across
    // ordinary Router/Macro copies. Ordinary SC ports remain non-owning.
    std::shared_ptr<void> owner;
};

class scNode : public ofxOceanodeNodeModel {
public:
    scNode(std::string name);
    ~scNode();
    
    void addInput(std::string name);
    void addOutput(std::string name);
    
    virtual bool appendOrderedNodes(vector<scNode*> &nodesList, map<scNode*, std::pair<int, vector<int>>> &visitedNodeChilds, vector<scNode*> parents = {});
    
    virtual void getConnections(std::map<nodePort, vector<scNode*>> &connections);

    // Paused nodes stay in the graph (and retain their synths and buses), but
    // consumers read their first audio input instead of their processed output.
    virtual bool isAudioEnabled() const { return isNodeOn(); }
    // Called for every node at the end of each graph rebuild. A node with the
    // shared On switch has its run state re-sent through applyGraphSuspended(),
    // and only when On changed: resuming re-anchors a transport-locked player.
    virtual void applyAudioEnabled(ofxSCServer* server);
    virtual void setBypassedOutputBus(ofxSCServer* server, int index, int bus) { bypassedOutputBuses[server][index] = bus; }
    // What an Off node's outputs carry instead: an empty port is silence.
    // Default: the first audio input (an effect passes its dry signal).
    virtual nodePort getBypassSource() const;

    // ── "On" switch in the node bar ─────────────────────────────────────────
    // The checkbox scSynthdef nodes have, for any other node: call
    // addOnToggle() first thing in setup(). Off pauses the node on the server
    // (/n_run 0) to save CPU; it keeps its synths, buses and place in the
    // graph. The node must
    //  - override applyGraphSuspended() and pause / resume there, and
    //  - send runsOn(server) as the run state of its top-level synths or root
    //    group everywhere: createSynth, activate, replace-in-place, rebuilds.
    // passInputWhenOff: an effect, whose consumers read its first input while
    // it is Off. A source (the default) gives silence.
    void addOnToggle(bool passInputWhenOff = false);
    bool isNodeOn() const { return !hasOnToggle || nodeOn.get(); }
    // Activated, switched On and not suspended by a muted mixer strip
    bool runsOn(ofxSCServer* server){ return getActive() && isNodeOn() && !isGraphSuspended(server); }

    // ── Graph suspension (SC Mixer Pro: "Mute Pauses Sources") ──────────────
    // serverManager works out which nodes nobody can hear -- everything they
    // produce ends in a silenced mixer strip -- and pauses them (/n_run 0) to
    // save CPU. See serverManager::updateGraphSuspension().
    //
    // A node that is heard through more than what the graph's cables show
    // (control data read by the patch: a VU, an envelope follower): it and
    // everything upstream of it are never suspended.
    virtual bool keepsGraphAlive() const { return false; }
    // Whether this node, being heard itself, does anything with the audio of
    // `source` (one of its inputs) on `server`. A mixer answers false for a
    // port that only reaches silenced strips.
    virtual bool needsInputAudio(ofxSCServer* server, const nodePort& source) { return true; }
    // Pause / resume every synth of this node on `server`. The node keeps the
    // flag: whatever it creates, replaces or runs later on that server stays
    // paused until it is called with false. Must tolerate missing synths.
    // Default: the node cannot pause and simply keeps running unheard (its
    // own upstream can still be suspended).
    virtual void applyGraphSuspended(ofxSCServer* server, bool suspended) {}

    // A port whose bus is asked for outside a graph build is being read by
    // something the graph does not know (an analyzer, a recorder, a buffer
    // writer...): its node must keep running. Recorded by nodePort::
    // getBusIndex(); serverManager forgets them before each graphComputed,
    // which those readers answer by asking again.
    static bool isExternallyTapped(ofxSCServer* server, scNode* node);
    static void clearExternalTaps(ofxSCServer* server);
    static uint64_t getExternalTapEpoch(){ return externalTapEpoch; }
    // Asking for a bus without reading it (a display, the node's own wiring)
    struct ScopedNoTap {
        ScopedNoTap(){ ++tapSuppress; }
        ~ScopedNoTap(){ --tapSuppress; }
    };

    // "Mute When Stopped" (inspector): the node's outputs fade to silence
    // while the transport it follows is stopped. serverManager puts a gate
    // synth after the node for it, so every SC node has it without any code
    // of its own, and the node keeps running underneath.
    bool getMuteWhenStopped() const { return muteWhenStopped.get(); }
    bool isMutedByTransport() const;
    static nodePort resolveAudioSource(nodePort port);

    // The server whose graph serverManager::recomputeGraph() is building while
    // it calls appendOrderedNodes() and getConnections(); nullptr otherwise.
    // Lets a node that spans several servers (SC Mixer Pro) take part in each
    // server's graph with only the inputs that belong to it.
    static ofxSCServer* getGraphTraversalServer(){ return graphTraversalServer; }
    // The source port serverManager is wiring while it calls setInputBus();
    // an empty port otherwise (then nodes match inputs by source node only)
    static const nodePort& getGraphInputPort(){ return graphInputPort; }
    struct ScopedInputPort {
        explicit ScopedInputPort(const nodePort& port) : previous(graphInputPort) { graphInputPort = port; }
        ~ScopedInputPort(){ graphInputPort = previous; }
        nodePort previous;
    };
    struct ScopedGraphTraversal {
        explicit ScopedGraphTraversal(ofxSCServer* server) : previous(graphTraversalServer) { graphTraversalServer = server; }
        ~ScopedGraphTraversal(){ graphTraversalServer = previous; }
        ofxSCServer* previous;
    };
    
    int getNumOutputs(){return outputs.size();};
    std::string getOutputName(int index) const {
        return index >= 0 && index < (int)outputs.size() ? outputs[index].getName() : std::string();
    }
#ifdef OFXOCEANODE_HAS_NODE_CONTEXT_MENU
    // Right-click menu: "Bake to Texture Loop" on every node with an output
    // (scBake). A node overriding this should call scNode's too.
    bool drawNodeContextMenu() override;
#endif
    
    // Called for every node of a graph about to be built on `server`, before
    // anything is built: a node that keeps samples loads here the ones this
    // server does not have yet and returns true. The graph then waits for the
    // server to have read them (a synth made at once would start on an empty
    // buffer), and this is called again: by then it loads nothing.
    virtual bool loadResourcesForGraph(ofxSCServer* server){ return false; }
    virtual void buildSynth(ofxSCServer* server){};
    virtual std::string requiredSynthdefFolder() const { return {}; }
    // With "Load Only Used SynthDefs": the builds (.scsyndef paths) this node
    // plays now, for a node that knows them; its folder is not loaded then.
    // Empty: requiredSynthdefFolder() is loaded as a whole.
    virtual std::vector<std::string> requiredSynthdefFiles() { return {}; }
    virtual bool isMacroMixerBridge() const { return false; }
    virtual void graphWillRebuild(ofxSCServer* server) {};
    virtual void graphDidRebuild(ofxSCServer* server,bool success) {};

    // A node whose inputs are each worth rendering on their own: a mixer
    // point. Every connected input of one becomes a stem in an NRT render.
    virtual bool isNRTStemPoint() const { return false; };

    // Push every parameter's current value, whether or not it changed. A
    // score needs the patch's complete state at time zero: a parameter nobody
    // has touched is never sent, so the render would run on the SynthDef's own
    // default until the first change -- a trigger left at its default fires a
    // note at the top of the render that was never played.
    virtual void resendParametersForNRT(){};

    // Called once while the realtime server is still reachable, immediately
    // before an NRT capture switches the server to capture-only. A node whose
    // state lives inside the server (a VST plugin's program, say) uses this to
    // pull that state back, because once capture starts nothing is transmitted
    // and no reply can ever arrive.
    virtual void prepareForNRTCapture(){};
    // True while that pull is still in flight.
    virtual bool isNRTCapturePreparationPending() const { return false; };
    virtual void createSynth(ofxSCServer* server){};
    virtual void moveSynthBefore(ofxSCServer* server, int nodeID){};
    virtual void free(ofxSCServer* server){};
    virtual void setOutputBus(ofxSCServer* server, int index, int bus){};
    virtual void setInputBus(ofxSCServer* server, scNode* node, int bus){};
    virtual void resetInputBusses(ofxSCServer* server, int targetBus = 0){};
    
    virtual int getOutputBusIndex(ofxSCServer* server, int index){return -1;};
    // How many of an output's channels carry values (a sequencer's voices; its
    // bus is wider). -1: not known, the reader assumes as many as it needs.
    virtual int getOutputNumChannels(int index){return -1;};
    // How many of an output's 128 buses the node writes at most, for a reader
    // that may leave the rest unread (the Output node sizes its synth by it).
    // -1 whenever that is not certain: too small a number cuts channels off.
    // Apart from getOutputNumChannels so that the nodes reading that one keep
    // seeing what they always saw from a SynthDef node (-1).
    virtual int getOutputWrittenChannels(int index){return getOutputNumChannels(index);};

    // What a channel of an output carries, in a few words ("Kick" for a
    // sequencer's lane): shown by the node it is wired into. "" = nothing to say.
    virtual std::string getOutputChannelName(int outputIndex, int channel){return "";};

    // The node wired into this node's input called `name` (nullptr: none)
    scNode* getInputNode(const std::string& name) const;

    // A node with its own (dockable) window: the title it gives ImGui::Begin,
    // exactly, and its Show switch. "" / nullptr: no window. Lets another node
    // open and focus it (SC Mixer Pro: "Go to origin synth window").
    virtual std::string getWindowTitle(){return "";};
    virtual ofParameter<bool>* getWindowToggle(){return nullptr;};
    
    virtual int getLastSynthID(ofxSCServer* server){return -1;};
    // A source that plays what only exists in real time (a radio stream):
    // Render Audio records its output bus live first, then plays that file
    // in its place in the offline render. Its channel count (1-8); 0 for
    // every other node.
    virtual int getLiveSourceChannels(){ return 0; }
    
    ofEvent<void> destroyedNode;
    
	void removeInput(int index);
    void removeOutput(int index);
protected:
    // While true, an input change does not re-send the outputs (no graph
    // rebuild per connection while a node rewires many inputs at once)
    bool suppressInputRefresh = false;

    // For applyGraphSuspended(): the servers this node is suspended on. A
    // node that can pause ANDs !isGraphSuspended(server) into every run state
    // it sends for its top-level synths / root group.
    std::set<ofxSCServer*> graphSuspendedServers;
    bool isGraphSuspended(ofxSCServer* server) const { return graphSuspendedServers.count(server) > 0; }
    void setGraphSuspendedFlag(ofxSCServer* server, bool suspended){
        if(suspended) graphSuspendedServers.insert(server);
        else graphSuspendedServers.erase(server);
    }

    // The shared On switch (addOnToggle)
    ofParameter<bool> nodeOn;
    bool hasOnToggle = false;
    bool onPassesInput = false;
    std::map<ofxSCServer*, bool> appliedNodeOn;   // the On state last sent, per server
    std::map<ofxSCServer*, std::map<int, int>> bypassedOutputBuses;
    // The bus consumers read while this node is Off (-1: not bypassed)
    int getBypassedOutputBus(ofxSCServer* server, int index) const;

    static ofxSCServer* graphTraversalServer;
    static nodePort graphInputPort;
    friend class nodePort;
    static std::map<ofxSCServer*, std::set<scNode*>> externalTaps;
    static uint64_t externalTapEpoch;
    static int tapSuppress;
    ofEventListeners listeners;
    ofParameter<bool> muteWhenStopped;
    
    vector<ofParameter<nodePort>> inputs;
    vector<ofParameter<nodePort>> outputs;
    
    vector<std::shared_ptr<nodePort>> availableInputs;
};

#endif /* scNode_h */
