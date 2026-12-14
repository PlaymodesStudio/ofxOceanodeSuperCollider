//
//  scNode.cpp
//  ofxOceanodeSuperCollider
//
//  Created by Eduard Frigola on 27/7/23.
//

#include "scNode.h"
#include "ofxSuperCollider.h"
#include "audio/scAudioRouting.h"
#include "nodes/recording/scBake.h"
#include "serverManager.h"
#include "synthdefs/scSynthdefCompiler.h"

#ifdef OFXOCEANODE_HAS_NODE_CONTEXT_MENU
bool scNode::drawNodeContextMenu(){
    return scBake::drawNodeMenu(*this);
}
#endif

ofxSCServer* scNode::graphTraversalServer = nullptr;
nodePort scNode::graphInputPort;
std::map<ofxSCServer*, std::set<scNode*>> scNode::externalTaps;
uint64_t scNode::externalTapEpoch = 0;
int scNode::tapSuppress = 0;

bool scNode::isExternallyTapped(ofxSCServer* server, scNode* node){
    const auto taps = externalTaps.find(server);
    return taps != externalTaps.end() && taps->second.count(node) > 0;
}

void scNode::clearExternalTaps(ofxSCServer* server){
    externalTaps.erase(server);
}

nodePort scNode::resolveAudioSource(nodePort port){
    return scResolveAudioSource(port,
        [](scNode* node){ return node->isAudioEnabled(); },
        [](scNode* node){ return node->getBypassSource(); });
}

nodePort scNode::getBypassSource() const {
    if(hasOnToggle && !onPassesInput) return nodePort();
    return inputs.empty() ? nodePort() : inputs.front().get();
}

void scNode::addOnToggle(bool passInputWhenOff){
    if(hasOnToggle) return;
    hasOnToggle = true;
    onPassesInput = passInputWhenOff;
    // Host control, like scSynthdef's: never sent to a synth
    ofxOceanodeParameterFlags onFlags = ofxOceanodeParameterFlags_DisableOutConnection;
#ifdef OFXOCEANODE_HAS_HEADER_TOGGLE
    onFlags |= ofxOceanodeParameterFlags_HeaderToggle;
#endif
    addParameter(nodeOn.set("On", true), onFlags);
    listeners.push(nodeOn.newListener([this](bool&){
        // Part of the graph (what consumers read): have the Outputs rebuild it
        for(auto& output : outputs) output = output;
    }));
}

void scNode::applyAudioEnabled(ofxSCServer* server){
    if(!hasOnToggle) return;
    const bool on = nodeOn.get();
    auto applied = appliedNodeOn.find(server);
    if(applied == appliedNodeOn.end()) applied = appliedNodeOn.emplace(server, true).first;
    if(applied->second == on) return;
    applied->second = on;
    applyGraphSuspended(server, isGraphSuspended(server));
}

int scNode::getBypassedOutputBus(ofxSCServer* server, int index) const {
    if(!hasOnToggle || nodeOn.get()) return -1;
    const auto node = bypassedOutputBuses.find(server);
    if(node == bypassedOutputBuses.end()) return -1;
    const auto bus = node->second.find(index);
    return bus == node->second.end() ? -1 : bus->second;
}

int nodePort::getBusIndex(ofxSCServer* server) const{
    if(nodeRef == nullptr) return -1;
    // Outside a graph build: somebody is about to read this bus (scNode.h)
    if(server != nullptr && scNode::graphTraversalServer == nullptr && scNode::tapSuppress == 0
       && scNode::externalTaps[server].insert(nodeRef).second)
        scNode::externalTapEpoch++;
    // Switched Off: readers outside the graph (a scope, a recorder) get what
    // its consumers get
    const int bypassed = nodeRef->getBypassedOutputBus(server, index);
    if(bypassed >= 0) return bypassed;
    return nodeRef->getOutputBusIndex(server, index);
}

void scNode::setContainer(ofxOceanodeContainer* container){
    ofxOceanodeNodeModel::setContainer(container);
    for(auto* manager : scSynthdefCompiler::get().getServers())
        if(manager) manager->requireLazyDefaultsFor(nodeName());
}

scNode::scNode(std::string name) : ofxOceanodeNodeModel("SC " + name){
    addInspectorParameter(muteWhenStopped.set("Mute When Stopped", false));
    listeners.push(muteWhenStopped.newListener([this](bool&){
        // The gate is part of the graph: have the Outputs rebuild it
        for(auto &output : outputs) output = output;
    }));
};

bool scNode::isMutedByTransport() const {
    return muteWhenStopped.get() && !getFrameTransportState().current.isPlaying;
}

scNode::~scNode(){
    for(auto& taps : externalTaps) taps.second.erase(this);
    destroyedNode.notify();
};

void scNode::addInput(std::string name){
    inputs.emplace_back(name, nodePort());
    addParameter(inputs.back());
    auto availableInput = availableInputs.emplace_back(std::make_shared<nodePort>(inputs.back().get()));
    listeners.push(inputs.back().newListener([this, availableInput](nodePort &port){
        *availableInput = port;
        // A node rewiring several inputs at once re-sends its outputs itself, once
        if(!suppressInputRefresh) for(auto &output : outputs) output = output;
    }));
}

scNode* scNode::getInputNode(const std::string& name) const {
    for(const auto& in : inputs) if(in.getName() == name) return in.get().getNodeRef();
    return nullptr;
}

void scNode::removeOutput(int index) {
	if(index < 0 || index >= (int)outputs.size()) {
		return;
	}
	try {
		string outputName = outputs[index].getName();
		removeParameter(outputName);
		outputs.erase(outputs.begin() + index);
	} catch(const std::exception& e) {
		ofLogError("scNode") << "Error removing output at index " << index << ": " << e.what();
	}
}

void scNode::removeInput(int index) {
	if(index < 0 || index >= inputs.size()) {
		return;
	}
	try {
		string inputName = inputs[index].getName();
		removeParameter(inputName);
		inputs.erase(inputs.begin() + index);
		
		if(index < availableInputs.size()) {
			availableInputs.erase(availableInputs.begin() + index);
		}
	} catch(const std::exception& e) {
		ofLogError("scNode") << "Error removing input at index " << index << ": " << e.what();
	}
}

void scNode::addOutput(std::string name){
    outputs.emplace_back(name, nodePort(outputs.size(), this));
    addOutputParameter(outputs.back());
}

//DIY Implementation of BFS https://www.geeksforgeeks.org/breadth-first-search-or-bfs-for-a-graph/
bool scNode::appendOrderedNodes(vector<scNode*> &nodesList, map<scNode*, std::pair<int, vector<int>>> &visitedNodeChilds, vector<scNode*> parents){
    if(visitedNodeChilds.count(this) == 0){
        visitedNodeChilds[this] = std::make_pair(0, vector<int>(0, 0));
    }
    parents.push_back(this);
    int i = visitedNodeChilds[this].first;
    while(visitedNodeChilds[this].second.size() < availableInputs.size()){
        if(availableInputs[i]->getNodeRef() != nullptr &&
           std::find(parents.begin(), parents.end(), availableInputs[i]->getNodeRef()) == parents.end() &&
           availableInputs[i]->getNodeRef()->appendOrderedNodes(nodesList, visitedNodeChilds, parents)){
            visitedNodeChilds[this].first = (visitedNodeChilds[this].first+1) % availableInputs.size();
//            nodesList.push_back(this);
//            return true;
        }else if(std::find(visitedNodeChilds[this].second.begin(), visitedNodeChilds[this].second.end(), i) == visitedNodeChilds[this].second.end()){
            visitedNodeChilds[this].second.push_back(i);
        }
        i = (i+1) % availableInputs.size();
    }
    if(std::find(nodesList.begin(), nodesList.end(), this) == nodesList.end()){
        nodesList.push_back(this);
        return true;
    }
    return false;
}


void scNode::getConnections(std::map<nodePort, vector<scNode*>> &connections){
    for(int i = 0; i < availableInputs.size(); i++){
        if(availableInputs[i]->getNodeRef() != nullptr)
            connections[*availableInputs[i]].push_back(this);
    }
}


