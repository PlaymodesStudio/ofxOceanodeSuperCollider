//
//  scOldSynthdef.h
//  ofxOceanodeSuperCollider
//
//  Created by Eduard Frigola Bagué on 31/7/23.
//

#ifndef scOldSynthdef_h
#define scOldSynthdef_h

#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"
#include "../boxSynths/shared/scGlobalPitch.h"
#include <functional>

class ofxSCSynth;
class ofxSCServer;
class ofxSCServer;

struct oldSynthdefDesc{
    string filepath;
    string name;
    string type;
    int numInputs;
    int numBuffers;
    int numChannels;
    map<string, map<string, string>> params;
};

class scOldSynthdef : public scNode {
public:
    scOldSynthdef(oldSynthdefDesc description);
    // The folder holding this old-style SynthDef's .scsyndef (found when the
    // types are registered: OLD/, Source/..., Effect/...). Load On Preset
    // loads nothing else at boot, so it has to be asked for.
    std::string requiredSynthdefFolder() const override { return description.filepath; }
    ~scOldSynthdef(){
        scGlobalPitch::unfollow(this);
        freeAll();
    }

    void setup() override;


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
    void setBypassedOutputBus(ofxSCServer* server, int index, int bus) override {
        bypassedOutputBuses[server][index] = bus;
    }

    void buildSynth(ofxSCServer* server) override;
    void createSynth(ofxSCServer* server) override;
    void moveSynthBefore(ofxSCServer* server, int nodeID) override;
    void free(ofxSCServer* server) override;
    void freeAll();

    void setOutputBus(ofxSCServer* server, int index, int bus) override;
    void setInputBus(ofxSCServer* server, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* server, int targetBus = 0) override;
    
    int getOutputBusIndex(ofxSCServer* server, int index) override;
    // Read from its compiled file (scSynthdefOutputs.h); Off, it passes its input
    int getOutputWrittenChannels(int index) override;
    
    int getLastSynthID(ofxSCServer* server) override;

    void resendParametersForNRT() override { resendParams.notify(); }
    ofEvent<void> resendParams;
    // Like Mixer Pro, "Encapsulate All" on an old polymixer only takes its audio inputs
    bool canEncapsulateSubgraphFrom(ofxOceanodeAbstractParameter& parameter) const override {
        return ofToLower(description.name).rfind("polymixer", 0) != 0 || std::any_of(inputs.begin(), inputs.end(), [&](const ofParameter<nodePort>& input) {
            return input.getName() == parameter.getName();
        });
    }

    static oldSynthdefDesc readAndCreateSynthdef(string file);

private:
    ofEventListeners listeners;

    std::map<ofxSCServer*, ofxSCSynth*> synths;

    oldSynthdefDesc description;
    std::string synthdefName;
    string file;
    ofParameter<int> numChannels;
    ofParameter<bool> synthOn;
    std::map<ofxSCServer*, std::map<int, int>> bypassedOutputBuses;
    std::map<ofxSCServer*, int> outputBus;
    std::map<ofxSCServer*, std::map<scNode*, int>> inputBuses;

    vector<ofParameter<vector<int>>> buffers;
    vector<ofParameter<vector<int>>> legacyBuffers;
    bool syncingLegacyBuffer = false;
    // Global Pitch: the sends of the note controls, and whether it follows by default
    std::vector<std::function<void()>> pitchSends;
    bool pitchByDefault = true;
};

#endif /* scOldSynthdef_h */
