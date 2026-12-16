#ifndef scPitchTracker_h
#define scPitchTracker_h

#include "scAnalyzerNode.h"

class scPitchTracker : public scAnalyzerNode {
public:
	scPitchTracker(vector<serverManager*> outputServers) : scAnalyzerNode("SC PitchTracker", outputServers) {}

	~scPitchTracker() {
		clearSynth();
	}

	void setup(){
		addInputParameters();
		demand.watch(addOutputParameter(frequencies.set("Frequencies", {0}, {0}, {22000})));
		demand.watch(addOutputParameter(confidences.set("Confidence", {0}, {0}, {1})));
	}

	void update(ofEventArgs &args) override {
		// No output read anywhere: no poll or notify (resumes when read)
		if(synth != nullptr && demand.needed(*this)){
			frequencies = freqBus->readValues;
			confidences = confBus->readValues;
			freqBus->requestValues();
			confBus->requestValues();
		}
	}

private:
	bool buildSynth(ofxSCServer* server, int inBus) override {
		if(!newControlBus(freqBus, numChannels, server)) return false;
		if(!newControlBus(confBus, numChannels, server)) return false;
		synth = new ofxSCSynth("pitchTracker" + ofToString(numChannels), server);
		synth->set("in", inBus);
		synth->set("freq", freqBus->index);
		synth->set("hasFreq", confBus->index);
		synth->createAndRun(1, 1, getActive()); // addToTail, its buses already in the /s_new
		return true;
	}

	ofParameter<vector<float>> frequencies;
	ofParameter<vector<float>> confidences;

	ofxSCBus* freqBus = nullptr;
	ofxSCBus* confBus = nullptr;
};

#endif /* scPitchTracker_h */
