#ifndef scA2k_h
#define scA2k_h

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"
#include "scAnalyzerBinding.h"
#include "scOutputDemand.h"

class scA2k : public ofxOceanodeNodeModel {
public:
	scA2k(vector<serverManager*> outputServers) : ofxOceanodeNodeModel("SC A2k") {
		servers = outputServers;
		synth = nullptr;
		valueBus = nullptr;
	}

	~scA2k() {
		clearSynth();
	}

	void setup(){
		addParameter(input.set("In", nodePort()), ofxOceanodeParameterFlags_DisableOutConnection);
		addParameter(serverIndex.set("Server", 0, 0, servers.size() - 1));
		addParameter(numChannels.set("N Chan", 1, 1, MAX_NODE_CHANNELS));
		demand.watch(addOutputParameter(values.set("Values", {0}, {-FLT_MAX}, {FLT_MAX})));

		listeners.push(input.newListener([this](nodePort &port){
			if(port.getNodeRef() != nullptr){
				recreateSynth();
			} else {
				clearSynth();
			}
		}));

		listeners.push(serverIndex.newListener([this](int &i){
			if(input->getNodeRef() != nullptr){
				recreateSynth();
			}
			serverGraphListener.unsubscribe();
			serverGraphListener = servers[serverIndex]->graphComputed.newListener([this](){
				rebindOrRecreateSynth();
			});
		}));
		// From the start too (not only when Server changes): a node added from
		// the menu never re-bound after a server reboot or an NRT capture
		if(serverIndex.get() >= 0 && serverIndex.get() < (int)servers.size())
			serverGraphListener = servers[serverIndex]->graphComputed.newListener([this](){
				rebindOrRecreateSynth();
			});

		listeners.push(numChannels.newListener([this](int &i){
            if(i < 1 || i > MAX_NODE_CHANNELS) return;
			if(input->getNodeRef() != nullptr){
				recreateSynth();
			}
		}));
	}

	void update(ofEventArgs &args) override {
		// Values not read anywhere: no poll or notify (resumes when read)
		if(synth != nullptr && demand.needed(*this)){
			values = valueBus->readValues;
			valueBus->requestValues();
		}
	}

private:
	void activate() override {
		if(synth) synth->run(true);
	}

	void deactivate() override {
		if(synth) synth->run(false);
	}

	void recreateSynth(){
		clearSynth();
		if(input->getNodeRef() != nullptr){
			string defName = "a2k" + ofToString(numChannels);
			synth = new ofxSCSynth(defName, servers[serverIndex]->getServer());

			valueBus = new ofxSCBus(RATE_CONTROL, numChannels, servers[serverIndex]->getServer());
			const int inBus = input->getBusIndex(servers[serverIndex]->getServer());
			synth->set("in", inBus);
			binding.bind(servers[serverIndex], inBus);
			synth->set("value", valueBus->index);
			synth->createAndRun(1, 1, getActive()); // addToTail, its buses already in the /s_new
		}
	}

	// After a graph rebuild: the synth keeps running and only follows its
	// input to the new bus (see scAnalyzerBinding.h).
	void rebindOrRecreateSynth(){
		if(synth == nullptr || input->getNodeRef() == nullptr || !binding.canRebind(servers[serverIndex])){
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
		if(synth != nullptr){
			synth->free();
			delete synth;
			synth = nullptr;
		}
		if(valueBus != nullptr){
			valueBus->free();
			delete valueBus;
			valueBus = nullptr;
		}
	}

	ofEventListeners listeners;
	ofEventListener serverGraphListener;

	ofParameter<nodePort> input;
	ofParameter<int> serverIndex;
	ofParameter<int> numChannels;
	ofParameter<vector<float>> values;

	ofxSCBus* valueBus;
	ofxSCSynth* synth;
	scAnalyzerBinding binding;
	scOutputDemand demand;
	vector<serverManager*> servers;
};

#endif /* scA2k_h */
