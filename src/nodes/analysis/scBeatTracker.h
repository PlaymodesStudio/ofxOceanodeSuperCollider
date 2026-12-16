#ifndef scBeatTracker_h
#define scBeatTracker_h

#include "scAnalyzerNode.h"

class scBeatTracker : public scAnalyzerNode {
public:
	scBeatTracker(vector<serverManager*> outputServers) : scAnalyzerNode("SC BeatTracker", outputServers) {}

	~scBeatTracker() {
		clearSynth();
	}

	void setup(){
		addInputParameters(16);

		demand.watch(addOutputParameter(quarter.set("Quarter", {0}, {0}, {1})));
		demand.watch(addOutputParameter(eighth.set("Eighth", {0}, {0}, {1})));
		demand.watch(addOutputParameter(sixteenth.set("Sixteenth", {0}, {0}, {1})));
		demand.watch(addOutputParameter(tempo.set("Tempo", {0}, {0}, {300})));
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

private:
	bool buildSynth(ofxSCServer* server, int inBus) override {
		if(!newControlBus(quarterBus, numChannels, server)) return false;
		if(!newControlBus(eighthBus, numChannels, server)) return false;
		if(!newControlBus(sixteenthBus, numChannels, server)) return false;
		if(!newControlBus(tempoBus, numChannels, server)) return false;
		synth = new ofxSCSynth("beatTracker" + ofToString(numChannels), server);
		synth->set("in", inBus);
		synth->set("quarter", quarterBus->index);
		synth->set("eighth", eighthBus->index);
		synth->set("sixteenth", sixteenthBus->index);
		synth->set("tempo", tempoBus->index);
		synth->createAndRun(1, 1, getActive()); // addToTail, its buses already in the /s_new
		return true;
	}

	ofParameter<vector<int>> quarter;
	ofParameter<vector<int>> eighth;
	ofParameter<vector<int>> sixteenth;
	ofParameter<vector<float>> tempo;

	ofxSCBus* quarterBus = nullptr;
	ofxSCBus* eighthBus = nullptr;
	ofxSCBus* sixteenthBus = nullptr;
	ofxSCBus* tempoBus = nullptr;
	bool wasPolling = false;
	vector<int> intQuarter, intEighth, intSixteenth;   // update()'s scratch
};

#endif /* scBeatTracker_h */
