//
//  scOutput.cpp
//  ofxOceanodeSupeCollider
//
//  Created by Eduard Frigola on 6/5/24.
//

#include "scOutput.h"
#include "../../serverManager.h"
#include "ofxSCSynth.h"
#include "ofxSCServer.h"
#include "../../ofxOceanodeSuperColliderConfig.h"
#include <algorithm>

scOutput::scOutput(vector<serverManager*> _outputServers) : scNode("Output"){
    outputServers = _outputServers;
    synth = nullptr;
    volume = 0;
    delay = 0;
    stereomix = false;
    stereomixSize = 2;
    serverIndex = -1;
}

scOutput::~scOutput(){
    if(serverIndex != -1)
    outputServers[serverIndex]->removeOutput(this);
    // A container clear deliberately suppresses graph traversal. In that path
    // recomputeGraph cannot free this Output before its pointer disappears.
    if(synth) { synth->free(); delete synth; synth=nullptr; }
}

void scOutput::setup(){
    scNode::addInput("In");
    listeners.push(inputs[0].newListener([this](nodePort &port){
        outputServers[serverIndex]->requestRecomputeGraph();
    }));
    
    addParameter(serverIndex.set("Server", 0, 0, outputServers.size()-1));
    listeners.push(serverIndex.newListener([this](int &serverIdx){
        if(lastServerIndex != serverIdx){
            outputServers[lastServerIndex]->removeOutput(this);
            outputServers[serverIndex]->addOutput(this);
            outputServers[serverIndex]->recomputeGraph();
            lastServerIndex = serverIdx;
        }
    }));
    
    lastServerIndex = serverIndex;
    outputServers[serverIndex]->addOutput(this);
    
    addParameter(outputChannel.set("Chan", 0, 0, INT_MAX));
    listeners.push(outputChannel.newListener([this](int &ch){
        if(synth != nullptr){
            synth->set("out", ch);
        }
    }));

    addParameter(delayMsParam.set("Delay Ms", 0.0f, 0.0f, 10000.0f));
    listeners.push(delayMsParam.newListener([this](float &ms){
        setDelay((int)ms);
    }));

}

const std::vector<std::string>& scOutput::synthDefNames(){
    static const std::vector<std::string> names{"output2", "output4", "output8", "output16", "output32", "output64", "output"};
    return names;
}

int scOutput::findInScore(const ofxSCServer* server){
    // One Output keeps one build through a render; the newest synth if not
    int found = -1;
    for(const auto& name : synthDefNames()) found = std::max(found, server->findNRTNodeID(name));
    return found;
}

std::string scOutput::wantedSynthDef(){
    // The narrow builds are loaded with Defaults/Core when the server starts:
    // without all of them there (an app not synced yet) it is always "output".
    static const bool installed = [](){
        for(const auto& name : synthDefNames()){
            if(!ofFile::doesFileExist(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults/Core/" + name + ".scsyndef", true), false)) return false;
        }
        return true;
    }();
    if(!installed) return getSynthDefName();
    int width = getInputWrittenChannels();
    if(width < 0) return getSynthDefName();          // not certain: all 128
    if(stereomix) width = std::max(width, stereomixSize);   // the mix reads that many
    for(int channels : {2, 4, 8, 16, 32, 64}){
        if(width <= channels) return "output" + ofToString(channels);
    }
    return getSynthDefName();
}

void scOutput::sendSettings(ofxSCServer* server){
    synth->set("out", outputChannel);
    synth->set("levels", volume);
    synth->set("delay", delay / 1000.0f);   // ms → seconds for DelayN
    synth->set("stereomix", stereomix);
    synth->set("stereomixsize", stereomixSize);
    synth->set("in", inputBus[server]);
}

void scOutput::followInputWidth(){
    if(synth == nullptr || !synth->isCreated()) return;
    const std::string wanted = wantedSynthDef();
    if(wanted == synthDef) return;
    // In the old synth's place, without the fade a new graph starts with
    ofxSCServer* server = outputServers[serverIndex]->getServer();
    ofxSCSynth* old = synth;
    synth    = new ofxSCSynth(wanted, server);
    synthDef = wanted;
    sendSettings(server);
    synth->set("softStart", 0.0f);
    synth->createAndRun(4, old->nodeID, getActive());   // replace
    delete old;
}

int scOutput::getSynthNodeID() const{
    return synth != nullptr ? synth->nodeID : -1;
}

void scOutput::setVolume(float _volume){
    volume = _volume;
    if(synth != nullptr){
        synth->set("levels", volume);
    }
}

void scOutput::setDelay(int _delay){
    delay = _delay;
    if(synth != nullptr){
        // DelayN \delay argument is in seconds; delay is stored in ms
        synth->set("delay", delay / 1000.0f);
    }
}

void scOutput::setStereoMix(bool _stereomix){
    stereomix = _stereomix;
    if(synth != nullptr){
        synth->set("stereomix", stereomix);
    }
}

void scOutput::setStereoMixSize(int _stereomixSize){
    stereomixSize = _stereomixSize;
    if(synth != nullptr){
        synth->set("stereomixsize", stereomixSize);
    }
}

void scOutput::activate(){
    if(synth != nullptr) synth->run(true);
}

void scOutput::deactivate(){
    if(synth != nullptr) synth->run(false);
}

void scOutput::buildSynth(ofxSCServer *server){
    if(server == outputServers[serverIndex]->getServer()){
        synthDef = wantedSynthDef();
        synth = new ofxSCSynth(synthDef, server);
    }
}

void scOutput::createSynth(ofxSCServer* server){
    if(server == outputServers[serverIndex]->getServer()){
        sendSettings(server);
        synth->createAndRun(0, 1, getActive());
    }
}

void scOutput::moveSynthBefore(ofxSCServer* server, int nodeID){
    if(server == outputServers[serverIndex]->getServer()){
        sendSettings(server);
        synth->moveBefore(nodeID);
    }
}

void scOutput::free(ofxSCServer* server){
    if(synth != nullptr){
        synth->free();
        delete synth;
        synth = nullptr;
    }
}

void scOutput::setInputBus(ofxSCServer* server, scNode* node, int bus){
    inputBus[server] = bus;
    if(synth != nullptr && inputs[0]->getNodeRef() == node){
        synth->set("in", bus);
    }
}

void scOutput::resetInputBusses(ofxSCServer* server, int targetBus){
    // The bus it is reset to, not 0: 0 is the first hardware output, and a
    // later move/re-send of "in" would have read the speakers back in
    inputBus[server] = targetBus;
    if(synth != nullptr){
        synth->set("in", targetBus);
    }
}

int scOutput::getLastSynthID(ofxSCServer* server){
    if(synth != nullptr && server == outputServers[serverIndex]->getServer()){
        return synth->nodeID;
    }
    return -1;
}

