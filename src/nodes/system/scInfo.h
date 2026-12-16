//
//  scInfo.h
//  Parallels
//
//  Created by Eduard Frigola Bagué on 03/01/2023.
//

#ifndef scInfo_h
#define scInfo_h

#include "../analysis/scAnalyzerNode.h"

class scInfo : public scAnalyzerNode {
public:
    scInfo(vector<serverManager*> outputServers) : scAnalyzerNode("SC Info", outputServers){}
    ~scInfo(){
        clearSynth();
    }
    
    void setup(){
        addParameter(showWindow.set("Show", false));
        
        addInputParameters();
        
        addParameter(lagTime.set("Lag Time", 0.2, 0, FLT_MAX));
        
        listeners.push(lagTime.newListener([this](float &f){
            if(synth != nullptr)
                synth->set("lagTime", f);
        }));
        
        addParameter(decay.set("Decay", 0.99, 0, 1));
        
        listeners.push(decay.newListener([this](float &f){
            if(synth != nullptr)
                synth->set("decay", f);
        }));
        
        demand.watch(addOutputParameter(amps.set("Amps", {0}, {0}, {1})));
        demand.watch(addOutputParameter(peaks.set("Peaks", {0}, {0}, {1})));
        demand.watch(addOutputParameter(values.set("Values", {0}, {-FLT_MAX}, {FLT_MAX})));
    }
    
    void update(ofEventArgs &args) override{
        // Window closed and no output read anywhere: no poll or notify (resumes when needed)
        if(synth != nullptr && demand.needed(*this)){
            amps = ampBus->readValues;
            peaks = peakBus->readValues;
            values = valueBus->readValues;
            ampBus->requestValues();
            peakBus->requestValues();
            valueBus->requestValues();
        }
    }
    
    void draw(ofEventArgs &args) override{
        if(showWindow){
            string modCanvasID = canvasID == "Canvas" ? "" : (canvasID + "/");
            if(ImGui::Begin((modCanvasID + "SC Info " +
                ofToString(getNumIdentifier())).c_str(), (bool *)&showWindow.get())){
                demand.markShown();   // the plots read the buses: keep polling
                auto size = ImGui::GetContentRegionAvail();
                size.x = std::max(1.0f, size.x);
                size.y = std::max(1.0f, size.y);
                if(synth != nullptr && ampBus != nullptr && peakBus != nullptr){
                    bool drewAmpPlot = false;
                    if(!ampBus->readValues.empty()){
                        ImGui::PlotHistogram("##scinfo_amp", ampBus->readValues.data(), (int)ampBus->readValues.size(), 0, NULL, 0, 1, size);
                        drewAmpPlot = true;
                    }
                    if(!peakBus->readValues.empty()){
                        if(drewAmpPlot) ImGui::SameLine(7);
                        vector<float> peakValues;
                        int eachChannelSize = std::max(1, (int)size.x / (int)peakBus->readValues.size());
                        peakValues.reserve(eachChannelSize * peakBus->readValues.size());
                        for(int i = 0; i < peakBus->readValues.size(); i++){
                            // Same run of repeated values, without building a
                            // temporary vector per channel to copy it from.
                            peakValues.insert(peakValues.end(), eachChannelSize, peakBus->readValues[i]);
                        }
                        if(!peakValues.empty()){
                            ImGui::PlotLines("##scinfo_peak", peakValues.data(), (int)peakValues.size(), 0, NULL, 0, 1, size);
                        }
                    }
                    // No request here: update() already asks for all three
                    // buses every frame, so asking again only doubled the
                    // OSC traffic in both directions while the window is open.
                }
            }
            ImGui::End();
        }
    }
    
private:
    bool buildSynth(ofxSCServer* server, int inBus) override {
        if(!newControlBus(ampBus, numChannels, server)) return false;
        if(!newControlBus(peakBus, numChannels, server)) return false;
        if(!newControlBus(valueBus, numChannels, server)) return false;
        synth = new ofxSCSynth("Info" + ofToString(numChannels), server);
        synth->set("in", inBus);
        synth->set("lagTime", lagTime);
        synth->set("decay", decay);
        synth->set("amp", ampBus->index);
        synth->set("peak", peakBus->index);
        synth->set("value", valueBus->index);
        synth->createAndRun(1, 1, getActive()); // addToTail, its buses already in the /s_new
        return true;
    }

    ofEventListeners listeners;
    
    ofParameter<float> lagTime;
    ofParameter<float> decay;
    ofParameter<bool> showWindow;
    
    ofParameter<vector<float>> amps;
    ofParameter<vector<float>> peaks;
    ofParameter<vector<float>> values;
    
    ofxSCBus* ampBus = nullptr;
    ofxSCBus* peakBus = nullptr;
    ofxSCBus* valueBus = nullptr;
};

#endif /* scInfo_h */
