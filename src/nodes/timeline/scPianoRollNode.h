//
//  scPianoRollNode.h
//  ofxOceanodeSuperCollider
//
//  Piano Roll: where a timeline channel's notes enter the patch
//  (ofxOceanodeTimeline's docs/daw-channels-plan.md). The channel's piano
//  roll plays this node (it is the timeline instrument) and the node's Pitch,
//  Gate and Velocity are cabled to the synth's. Its parameters are ordinary
//  ones: the place for what the roll's notes go through (the arpeggiator's
//  settings next), automatable, publishable and patchable.
//
//  Timing stays exact. The timeline sends each note ahead, timestamped, to
//  the parameter it binds (here, these outputs). This node registers for its
//  outputs and passes each such event on, untouched, to every parameter they
//  are cabled to: the synth schedules it as if the timeline had bound it
//  directly. On the frame the note is reached the timeline also sets these
//  outputs; the cables carry that on inside the same backend suppression, so
//  the synth does not send it a second time.
//
//  It asks the synth behind its Gate for its voices and whether it takes a
//  velocity, so the piano roll treats it as that synth. Header only.
//

#ifndef scPianoRollNode_h
#define scPianoRollNode_h

#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeScheduling.h"
#include "ofxOceanodeConnection.h"
#include <set>

class scPianoRollNode : public ofxOceanodeNodeModel {
public:
    scPianoRollNode() : ofxOceanodeNodeModel("Piano Roll") {
        description = "Where a timeline channel's notes enter the patch: cable Pitch, Gate and Velocity to a synth's. "
                      "Timestamped notes pass through to the synth exactly as if the timeline played it directly.";
        color = ofColor(120, 200, 235);
    }
    ~scPianoRollNode() override { ofxOceanodeScheduling::unregisterOwner(this); }

    void setup() override {
        pitchParameter = addOutputParameter(pitch.set("Pitch", {60.0f}, {0.0f}, {127.0f}));
        gateParameter = addOutputParameter(gate.set("Gate", {0.0f}, {0.0f}, {1.0f}));
        velocityParameter = addOutputParameter(velocity.set("Velocity", {0.8f}, {0.0f}, {1.0f}));
        for(auto* parameter : {static_cast<ofxOceanodeAbstractParameter*>(pitchParameter.get()),
                               static_cast<ofxOceanodeAbstractParameter*>(gateParameter.get()),
                               static_cast<ofxOceanodeAbstractParameter*>(velocityParameter.get())})
            ofxOceanodeScheduling::registerParameterTarget(parameter, this,
                [parameter](const ofxOceanodeScheduledParameterEvent& event) { return forward(*parameter, event); });
    }

#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override {
        ofxOceanodeTimelineInstrument behind;
        auto* synth = synthBehind();
        const bool known = synth != nullptr && synth->getTimelineInstrument(behind);
        out = {};
        out.pitch = pitchParameter.get();
        out.gate = gateParameter.get();
        // Velocity only when the synth takes one (else its gate is the velocity).
        out.velocity = known && behind.velocity != nullptr ? velocityParameter.get() : nullptr;
        out.voices = known ? behind.voices : 0;
        return true;
    }
#endif

    // The node whose parameter Gate is cabled to (the synth); nullptr when none.
    ofxOceanodeNodeModel* synthBehind() {
        if(gateParameter == nullptr) return nullptr;
        for(auto* cable : gateParameter->getOutConnections())
            if(auto* node = cable->getSinkParameter().getNodeModel()) return node;
        return nullptr;
    }
    ofxOceanodeAbstractParameter* pitchOutput() { return pitchParameter.get(); }
    ofxOceanodeAbstractParameter* gateOutput() { return gateParameter.get(); }
    ofxOceanodeAbstractParameter* velocityOutput() { return velocityParameter.get(); }

private:
    // A timestamped event for an output: to every parameter it is cabled to.
    // True when any of them scheduled it (false: the timeline sets the value
    // on its frame, and the cables carry it on, untimed).
    static bool forward(ofxOceanodeAbstractParameter& output, const ofxOceanodeScheduledParameterEvent& event) {
        bool scheduled = false;
        for(auto* cable : output.getOutConnections())
            scheduled |= ofxOceanodeScheduling::dispatch(&cable->getSinkParameter(), event);
        return scheduled;
    }

    ofParameter<std::vector<float>> pitch, gate, velocity;
    std::shared_ptr<ofxOceanodeParameter<std::vector<float>>> pitchParameter, gateParameter, velocityParameter;
};

#endif /* scPianoRollNode_h */
