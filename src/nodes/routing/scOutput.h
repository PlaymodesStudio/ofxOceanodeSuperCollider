//
//  scOutput.hpp
//  ofxOceanodeSuperCollider
//
//  Created by Eduard Frigola on 6/5/24.
//

#ifndef scOutput_hpp
#define scOutput_hpp

#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"

class serverManager;
class ofxSCSynth;

class scOutput : public scNode {
public:
    std::string macroMixerBlocker() const override { return "Keep SC Output outside MacroMixer; its server assignment places the mixed graph."; }
    scOutput(vector<serverManager*> outputServers);
    ~scOutput();
    
    void setup() override;
    
    void setVolume(float volume);
    
    void setDelay(int delay);
    
    void setStereoMix(bool stereomix);
    void setStereoMixSize(int stereomixSize);
    
    void activate() override;
    void deactivate() override;

    void buildSynth(ofxSCServer* server) override;
    void createSynth(ofxSCServer* server) override;
    void moveSynthBefore(ofxSCServer* server, int nodeID) override;
    // The master: its input is the full mix.
    bool isNRTStemPoint() const override { return true; }
    // The SynthDef this node instantiates. Editing a captured NRT score means
    // finding that synth inside the score, which is done by this name.
    static const char* getSynthDefName(){ return "output"; }
    // The output synth comes in narrower builds too (output.scd: output2 ...
    // output64, then "output" with 128 channels): the node runs the smallest
    // that holds what is cabled into it, and "output" when that is not known.
    // Channel for channel they give the same samples.
    static const std::vector<std::string>& synthDefNames();
    // The output synth inside a captured score, whichever build it is
    static int findInScore(const ofxSCServer* server);
    // Called every frame: moves to another build when the input's width changed
    void followInputWidth();
    int getSynthNodeID() const;
    void free(ofxSCServer* server) override;
    
    bool isInputConnected(){return inputs[0]->getNodeRef() != nullptr;}
    // The first output channel it writes to (its Chan)
    int getOutputChannel() const { return outputChannel.get(); }
    // How many channels its input carries: 0 with nothing wired in, -1 when
    // the node wired in does not say.
    int getInputNumChannels(){
        scNode* node = inputs[0]->getNodeRef();
        return node == nullptr ? 0 : node->getOutputNumChannels(inputs[0]->getIndex());
    }
    // How many channels its input writes at most: 0 with nothing wired in,
    // -1 when that is not certain.
    int getInputWrittenChannels(){
        scNode* node = inputs[0]->getNodeRef();
        return node == nullptr ? 0 : node->getOutputWrittenChannels(inputs[0]->getIndex());
    }
    scNode* getInputNode(){return inputs[0]->getNodeRef();}
    
    void setInputBus(ofxSCServer* server, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* server, int targetBus = 0) override;
    
    int getLastSynthID(ofxSCServer* server) override;
    
//    void presetRecallBeforeSettingParameters(ofJson &json) override;
//
//    void presetHasLoaded() override;
    
private:
    ofEventListeners listeners;
    
    ofParameter<int>   outputChannel;
    ofParameter<int>   serverIndex;
    ofParameter<float> delayMsParam;   // user-facing knob / inlet

    float volume;
    int delay;
    bool stereomix;
    int stereomixSize;
    
    int lastServerIndex;
    
    vector<serverManager*> outputServers;
    std::map<ofxSCServer*, int> inputBus;
    
    ofxSCSynth* synth;
    std::string synthDef = "output";   // the build `synth` is
    std::string wantedSynthDef();
    void sendSettings(ofxSCServer* server);
//    bool isLoadingPreset;
};

#endif /* scOutput_hpp */
