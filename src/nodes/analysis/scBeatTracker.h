#ifndef scBeatTracker_h
#define scBeatTracker_h

#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"
#include "scAnalyzerBinding.h"
#include "scOutputDemand.h"

class scBeatTracker : public ofxOceanodeNodeModel {
public:
	scBeatTracker(vector<serverManager*> outputServers) : ofxOceanodeNodeModel("SC BeatTracker") {
		servers = outputServers;
		synth = nullptr;
		quarterBus = nullptr;
		eighthBus = nullptr;
		sixteenthBus = nullptr;
		tempoBus = nullptr;
	}

	~scBeatTracker() {
		clearSynth();
	}

	void setup(){
		addParameter(input.set("In", nodePort()), ofxOceanodeParameterFlags_DisableOutConnection);
		addParameter(serverIndex.set("Server", 0, 0, servers.size() - 1));
		addParameter(numChannels.set("N Chan", 1, 1, 16));

		demand.watch(addOutputParameter(quarter.set("Quarter", {0}, {0}, {1})));
		demand.watch(addOutputParameter(eighth.set("Eighth", {0}, {0}, {1})));
		demand.watch(addOutputParameter(sixteenth.set("Sixteenth", {0}, {0}, {1})));
		demand.watch(addOutputParameter(tempo.set("Tempo", {0}, {0}, {300})));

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
			if(i < 1 || i > 16) return;
			if(input->getNodeRef() != nullptr){
				recreateSynth();
			}
		}));
	}

	void update(ofEventArgs &args) override {
		// No output read anywhere: no poll or notify (resumes when read)
		const bool polling = synth != nullptr && demand.needed(*this);
		// The first frame back only asks: what was read before the pause is
		// old, and would fire a beat pulse that is not there any more
		const bool resuming = polling && !wasPolling;
		wasPolling = polling;
		if(resuming){
			quarterBus->requestValues();
			eighthBus->requestValues();
			sixteenthBus->requestValues();
			tempoBus->requestValues();
		}else if(polling){
			const auto& rawQuarter = quarterBus->readValues;
			const auto& rawEighth = eighthBus->readValues;
			const auto& rawSixteenth = sixteenthBus->readValues;
			const auto& newTempo = tempoBus->readValues;

			// Members, so their memory is reused frame after frame
			intQuarter.clear();
			intEighth.clear();
			intSixteenth.clear();

			for(size_t i = 0; i < rawQuarter.size(); ++i){
				intQuarter.push_back(rawQuarter[i] > 0.1f ? 1 : 0);
				intEighth.push_back(rawEighth[i] > 0.1f ? 1 : 0);
				intSixteenth.push_back(rawSixteenth[i] > 0.1f ? 1 : 0);
			}

			if(intQuarter != quarter.get()) quarter = intQuarter;
			if(intEighth != eighth.get()) eighth = intEighth;
			if(intSixteenth != sixteenth.get()) sixteenth = intSixteenth;
			if(newTempo != tempo.get()) tempo = newTempo;

			quarterBus->requestValues();
			eighthBus->requestValues();
			sixteenthBus->requestValues();
			tempoBus->requestValues();
		}
	}

	void activate() override {
		if(synth) synth->run(true);
	}

	void deactivate() override {
		if(synth) synth->run(false);
	}

private:
	void recreateSynth(){
		clearSynth();
		if(input->getNodeRef() != nullptr){
			string defName = "beatTracker" + ofToString(numChannels);
			synth = new ofxSCSynth(defName, servers[serverIndex]->getServer());

			quarterBus = new ofxSCBus(RATE_CONTROL, numChannels, servers[serverIndex]->getServer());
			eighthBus = new ofxSCBus(RATE_CONTROL, numChannels, servers[serverIndex]->getServer());
			sixteenthBus = new ofxSCBus(RATE_CONTROL, numChannels, servers[serverIndex]->getServer());
			tempoBus = new ofxSCBus(RATE_CONTROL, numChannels, servers[serverIndex]->getServer());

			const int inBus = input->getBusIndex(servers[serverIndex]->getServer());
			synth->set("in", inBus);
			binding.bind(servers[serverIndex], inBus);
			synth->set("quarter", quarterBus->index);
			synth->set("eighth", eighthBus->index);
			synth->set("sixteenth", sixteenthBus->index);
			synth->set("tempo", tempoBus->index);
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
		if(quarterBus != nullptr){
			quarterBus->free();
			delete quarterBus;
			quarterBus = nullptr;
		}
		if(eighthBus != nullptr){
			eighthBus->free();
			delete eighthBus;
			eighthBus = nullptr;
		}
		if(sixteenthBus != nullptr){
			sixteenthBus->free();
			delete sixteenthBus;
			sixteenthBus = nullptr;
		}
		if(tempoBus != nullptr){
			tempoBus->free();
			delete tempoBus;
			tempoBus = nullptr;
		}
	}

	ofEventListeners listeners;
	ofEventListener serverGraphListener;

	ofParameter<nodePort> input;
	ofParameter<int> serverIndex;
	ofParameter<int> numChannels;

	ofParameter<vector<int>> quarter;
	ofParameter<vector<int>> eighth;
	ofParameter<vector<int>> sixteenth;
	ofParameter<vector<float>> tempo;

	ofxSCBus* quarterBus;
	ofxSCBus* eighthBus;
	ofxSCBus* sixteenthBus;
	ofxSCBus* tempoBus;
	ofxSCSynth* synth;
	scAnalyzerBinding binding;
	scOutputDemand demand;
	bool wasPolling = false;
	vector<int> intQuarter, intEighth, intSixteenth;   // update()'s scratch
	vector<serverManager*> servers;
};

#endif /* scBeatTracker_h */
