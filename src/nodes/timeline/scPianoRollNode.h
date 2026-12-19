//
//  scPianoRollNode.h
//  ofxOceanodeSuperCollider
//
//  Timeline Piano Roll: where a timeline channel's notes enter the patch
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
//  An output takes timestamped events only while something behind its cables
//  does (checked every frame: cables change). A synth input that can't (a
//  voice SynthDef's own Gate) then gets its values on the frame, as if bound
//  directly: were the output to take them anyway, the timeline would suppress
//  that frame write too, and the synth would never hear the gate.
//
//  Its cables may cross macro edges (a channel's synth in the track's macro,
//  this node outside it, cabled to the macro's Pitch / Gate / Velocity pins):
//  the events go through the pins and routers to the synth, as through any
//  cable (scMacroPins.h).
//
//  It asks the synth behind its Gate for its voices and whether it takes a
//  velocity, so the piano roll treats it as that synth. Header only.
//

#ifndef scPianoRollNode_h
#define scPianoRollNode_h

#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeScheduling.h"
#include "ofxOceanodeConnection.h"
#include "scMacroPins.h"
#include <set>

class scPianoRollNode : public ofxOceanodeNodeModel {
public:
    // (Not "Piano Roll": ofxSantiNodes has a node of that name, and the
    // registry keeps the first model of a name.)
    scPianoRollNode() : ofxOceanodeNodeModel("Timeline Piano Roll") {
        description = "Where a timeline channel's notes enter the patch: cable Pitch, Gate and Velocity to a synth's. "
                      "Timestamped notes pass through to the synth exactly as if the timeline played it directly.";
        color = ofColor(120, 200, 235);
    }
    ~scPianoRollNode() override { ofxOceanodeScheduling::unregisterOwner(this); }

    void setup() override {
        pitchParameter = addOutputParameter(pitch.set("Pitch", {60.0f}, {0.0f}, {127.0f}));
        gateParameter = addOutputParameter(gate.set("Gate", {0.0f}, {0.0f}, {1.0f}));
        velocityParameter = addOutputParameter(velocity.set("Velocity", {0.8f}, {0.0f}, {1.0f}));
        followTargets();
    }

    void update(ofEventArgs&) override { followTargets(); }

    // Each output takes timestamped events while something behind its cables
    // does (see the top). Public for the tests, which run no update loop.
    void followTargets() {
        ofxOceanodeAbstractParameter* outputs[3] = {pitchParameter.get(), gateParameter.get(), velocityParameter.get()};
        for(int i = 0; i < 3; ++i) {
            auto* output = outputs[i];
            if(output == nullptr) continue;
            bool wanted = false;
            for(auto* sink : scMacroPins::sinksThrough(*output))
                if(ofxOceanodeScheduling::hasParameterTarget(sink)) { wanted = true; break; }
            if(wanted == registered[i]) continue;
            registered[i] = wanted;
            if(wanted)
                ofxOceanodeScheduling::registerParameterTarget(output, this,
                    [output](const ofxOceanodeScheduledParameterEvent& event) { return forward(*output, event); });
            else ofxOceanodeScheduling::unregisterParameterTarget(output);
        }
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
        if(!known) {
            // No synth behind it (a macro from the library, whose Gate pin goes
            // on to anything): as many voices as that pin takes values, and
            // velocity when its Velocity output is cabled.
            for(auto* cable : gateParameter->getOutConnections()) {
                auto& pin = cable->getSinkParameter();
                if(pin.valueType() == typeid(std::vector<float>).name())
                    out.voices = std::max<int>(1, (int)pin.cast<std::vector<float>>().getParameter().get().size());
                else if(pin.valueType() == typeid(std::vector<int>).name())
                    out.voices = std::max<int>(1, (int)pin.cast<std::vector<int>>().getParameter().get().size());
                else out.voices = 1;
                break;
            }
            if(velocityParameter != nullptr && !velocityParameter->getOutConnections().empty()) out.velocity = velocityParameter.get();
        }
        return true;
    }
#endif

    // The node whose parameter Gate is cabled to (the synth, inside a macro
    // or not); nullptr when none.
    ofxOceanodeNodeModel* synthBehind() {
        if(gateParameter == nullptr) return nullptr;
        for(auto* sink : scMacroPins::sinksThrough(*gateParameter))
            if(auto* node = sink->getNodeModel()) return node;
        return nullptr;
    }
    ofxOceanodeAbstractParameter* pitchOutput() { return pitchParameter.get(); }
    ofxOceanodeAbstractParameter* gateOutput() { return gateParameter.get(); }
    ofxOceanodeAbstractParameter* velocityOutput() { return velocityParameter.get(); }

private:
    // A timestamped event for an output: to every parameter it is cabled to
    // (through macro pins and routers).
    // True when any of them scheduled it (false: the timeline sets the value
    // on its frame, and the cables carry it on, untimed).
    static bool forward(ofxOceanodeAbstractParameter& output, const ofxOceanodeScheduledParameterEvent& event) {
        bool scheduled = false;
        for(auto* sink : scMacroPins::sinksThrough(output))
            scheduled |= ofxOceanodeScheduling::dispatch(sink, event);
        return scheduled;
    }

    ofParameter<std::vector<float>> pitch, gate, velocity;
    bool registered[3] = {false, false, false};
    std::shared_ptr<ofxOceanodeParameter<std::vector<float>>> pitchParameter, gateParameter, velocityParameter;
};

#endif /* scPianoRollNode_h */
