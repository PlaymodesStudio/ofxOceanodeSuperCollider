
#ifndef scA2k_h
#define scA2k_h

#include "scAnalyzerNode.h"

class scA2k : public scAnalyzerNode {
public:
	scA2k(vector<serverManager*> outputServers) : scAnalyzerNode("SC A2k", outputServers) {}

	~scA2k() {
		clearSynth();
	}

	void setup(){
		addInputParameters();
		demand.watch(addOutputParameter(values.set("Values", {0}, {-FLT_MAX}, {FLT_MAX})));
	}

	void update(ofEventArgs &args) override {
		// Values not read anywhere: no poll or notify (resumes when read)
		if(synth != nullptr && demand.needed(*this)){
			values = valueBus->readValues;
			valueBus->requestValues();
		}
	}

private:
	bool buildSynth(ofxSCServer* server, int inBus) override {
		if(!newControlBus(valueBus, numChannels, server)) return false;
		synth = new ofxSCSynth("a2k" + ofToString(numChannels), server);
		synth->set("in", inBus);
		synth->set("value", valueBus->index);
		synth->createAndRun(1, 1, getActive()); // addToTail, its buses already in the /s_new
		return true;
	}

	ofParameter<vector<float>> values;
	ofxSCBus* valueBus = nullptr;
};

#endif /* scA2k_h */
