//
//  scCustomBuffer.cpp
//  ofxOceanodeSuperCollider
//
//  Created by Eduard Frigola on 30/8/23.
//

#include "scCustomBuffer.h"
#include "../../serverManager.h"
#include "ofxSCBuffer.h"
#include "ofxSCServer.h"
#include <cmath>

scCustomBuffer::scCustomBuffer(vector<serverManager*> outputServers) : ofxOceanodeNodeModel("SC Custom Buffer"){
	servers = outputServers;
		buffers.resize(servers.size());
}

scCustomBuffer::~scCustomBuffer(){
	for(auto b : buffers){
		for(auto bb : b){
			bb->free();
		}
	}
}

// Buffer j on every server under one number: the Buffer output carries one
// number per buffer, and its reader may play on any server. Each server keeps
// its own number only if none is free on all of them.
void scCustomBuffer::allocBuffer(int j){
	std::vector<ofxSCServer*> scServers;
	for(auto *manager : servers) scServers.push_back(manager->getServer());
	auto made = ofxSCBuffer::onEveryServer(1024, 1, scServers);
	for(int i = 0; i < servers.size(); i++){
		buffers[i][j] = made.empty() ? new ofxSCBuffer(1024, 1, scServers[i]) : made[i];
		buffers[i][j]->alloc();
	}
}

void scCustomBuffer::setup(){
	description = "Converts float vector data into SuperCollider buffer data. Includes temporal lag filtering to reduce artifacts from 60fps control rate updates. Buffer size is fixed at 1024 samples per buffer.";
	
	for(int i = 0; i < servers.size(); i++) buffers[i].resize(1);
	allocBuffer(0);
	
	
	
	addParameter(numBuffers.set("Num Bufs", 1, 1, INT_MAX));
	addParameter(input.set("Input", {0}, {0}, {1}));
	addParameter(rescale.set("Rescale", false));
	addOutputParameter(buffersParam.set("Buffer", {buffers[0][0]->index}, {0}, {INT_MAX}), ofxOceanodeParameterFlags_DisableSavePreset);
	addParameter(lagTime.set("Lag Time", 1.0f/30.0f, 0.001f, 1.0f));
	
	// Pre-calculate initial lag coefficient: 1 - e^(-dt/tau)
	float dt = 1.0f / frameRate;
	lagCoeff = 1.0f - exp(-dt / lagTime.get());
	
	listener = input.newListener([this](vector<float> &vf){
		if(vf.size() == 1024 * numBuffers){
			
			// Initialize lagged values on first run
			if(laggedValues.size() != vf.size()) {
				laggedValues = vf;  // Initialize to current values
			}
			
			// Update lag coefficient if lag time changed
			float dt = 1.0f / frameRate;
			lagCoeff = 1.0f - exp(-dt / lagTime.get());
			
			// Apply lag to each value
			for(size_t i = 0; i < vf.size(); i++) {
				laggedValues[i] += lagCoeff * (vf[i] - laggedValues[i]);
			}
			
			// Send lagged values instead of raw values
			for(int n = 0; n < numBuffers; n++){
				for(int i = 0; i < servers.size(); i++){
					ofxOscMessage m;
					
					m.setAddress("/b_setn");
					m.addIntArg(buffers[i][n]->index);
					m.addIntArg(0);
					m.addIntArg(1024);
					for(int j = 0; j < 1024; j++){
						float laggedValue = laggedValues[j + (n * 1024)];
						if(rescale){
							m.addFloatArg((laggedValue * 2) - 1); //Sample value
						}else{
							m.addFloatArg(laggedValue);
						}
					}
					
					servers[i]->getServer()->sendMsg(m);
				}
			}
		}
	});
	
	numBuffersListener = numBuffers.newListener([this](int &_i){
		if(oldNumBuffers != numBuffers){
			bool remove = oldNumBuffers > numBuffers;
			
			for(int i = 0; i < servers.size(); i++){
				if(remove){
					for(int j = oldNumBuffers-1; j >= numBuffers; j--){
						buffers[i][j]->free();
					}
					buffers[i].resize(numBuffers);
				}else{
					buffers[i].resize(numBuffers);
				}
			}
			if(!remove){
				for(int j = oldNumBuffers; j < numBuffers; j++) allocBuffer(j);
			}
			
			input = input;
			
			// Clear lagged values when buffer count changes
			laggedValues.clear();
			
			// One number per buffer on every server (see allocBuffer).
			vector<int> newIndexs(numBuffers);
			for(int i = 0; i < numBuffers; i++) newIndexs[i] = buffers[0][i]->index;
			buffersParam = newIndexs;
		}
		oldNumBuffers = numBuffers;
	});
}
