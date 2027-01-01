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
        addParameter(transpose.set("Transpose", 0, -24, 24));
        // The roll's notes moved later by Step Offset steps of Step Duration,
        // wrapping around inside each clip (the timeline reads it through
        // getTimelineInstrument: playOffsetBeats).
        addParameter(stepOffset.set("Step Offset", 0, -64, 64));
        addParameterDropdown(stepDuration, "Step Duration", 4, {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32"});
        // Transpose, on the frame path: this listener comes before any cable's
        // (cables are made after setup), and it changes the value being
        // notified in place, so the cables carry the transposed pitch. The
        // timestamped path transposes in forward().
        pitchListener = pitch.newListener([this](std::vector<float>& values) {
            raw = values;
            for(auto& v : values) v = transposed(v);
        }, OF_EVENT_ORDER_BEFORE_APP);
        // A new transpose moves the notes already playing.
        transposeListener = transpose.newListener([this](int&) {
            if(!raw.empty()) pitch.set(raw);
        });
        followTargets();
    }

    void update(ofEventArgs&) override {
        followTargets();
        followSongTranspose();
    }

    // The Song's Transpose (its macro's router of that name, a float in
    // semitones), when this node sits in the Song: added to its own, read
    // each update. A change moves the notes already playing, as its own does.
    void followSongTranspose() {
        float semitones = 0.0f;
        auto* canvas = getHostContainer();
        // The router is looked for when the canvas gains or loses a node, and
        // twice a second besides (a router or the macro renamed); between
        // those its Value is only read.
        const uint64_t revision = canvas == nullptr ? 0 : canvas->getNodesRevision();
        const uint64_t frame = ofGetFrameNum();
        if(canvas != songCanvas || revision != songRevision || frame >= songLookAt) {
            songCanvas = canvas;
            songRevision = revision;
            songLookAt = frame + 30;
            songRouter = nullptr;
            auto* macro = scMacroPins::macroHolding(canvas);
            if(macro != nullptr && macro->getInspectorParameterGroup().contains("Local Name") &&
               macro->getInspectorParameter<std::string>("Local Name").get() == "Song")
                for(auto* node : canvas->getAllModules())
                    if(auto* r = dynamic_cast<::router<float>*>(&node->getNodeModel()))
                        if(r->getNameParam().get() == "Transpose") { songRouter = r; break; }
        }
        if(songRouter != nullptr) semitones = songRouter->getValue().get();
        if(semitones == songTranspose) return;
        songTranspose = semitones;
        if(!raw.empty()) pitch.set(raw);
    }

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
                    [this, output, i](const ofxOceanodeScheduledParameterEvent& event) {
                        if(i != 0 || totalTranspose() == 0.0f) return forward(*output, event);
                        auto moved = event;
                        moved.value = transposedText(event.value);
                        return forward(*output, moved);
                    });
            else ofxOceanodeScheduling::unregisterParameterTarget(output);
        }
    }

#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override {
        ofxOceanodeTimelineInstrument behind;
        auto* synth = synthBehind();
        bool known = synth != nullptr && synth->getTimelineInstrument(behind);
        // Only when this Gate plays the synth's own gate. Cabled to another of its
        // parameters (FlutePro droning with its Gate held, the notes blown through
        // Noise), the synth's voices are not this roll's: a two-channel one would get
        // two voices, each note on one channel only (see below).
        if(known) {
            bool playsGate = false;
            for(auto* sink : scMacroPins::sinksThrough(*gateParameter)) if(sink == behind.gate) { playsGate = true; break; }
            known = playsGate;
        }
        out = {};
        out.pitch = pitchParameter.get();
        out.gate = gateParameter.get();
        // Velocity only when the synth takes one (else its gate is the velocity).
        out.velocity = known && behind.velocity != nullptr ? velocityParameter.get() : nullptr;
        out.voices = known ? behind.voices : 0;
#ifdef OFXOCEANODE_HAS_TIMELINE_PLAY_OFFSET
        out.playOffsetBeats = stepOffset.get() * stepBeats();
#endif
        if(!known) {
            // No synth behind it (a macro from the library, whose Gate pin goes
            // on to anything): as many voices as that pin takes values, and
            // velocity when its Velocity output is cabled.
            for(auto* cable : gateParameter->getOutConnections()) {
                auto& pin = cable->getSinkParameter();
                // A pin whose router holds one value (a drone's level, a plain
                // pitch): one voice, played by every channel of what is behind
                // it. A plain SynthDef reads a list's indexes as channels and
                // spreads a single value to all of them, so two voices would be
                // two channels (the second silent between notes). The pin's
                // value can hold a longer list it was once sent: not a count.
                if(auto* behind = scMacroPins::routerBehindPin(pin);
                   behind != nullptr && dynamic_cast<::router<float>*>(behind) != nullptr) { out.voices = 1; break; }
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
    // One step, in beats (a quarter note): 1/1 = 4 ... 1/32 = 0.125.
    double stepBeats() const { return 4.0 / std::pow(2.0, ofClamp(stepDuration.get(), 0, 5)); }
    float totalTranspose() const { return static_cast<float>(transpose.get()) + songTranspose; }
    float transposed(float note) const { return ofClamp(note + totalTranspose(), 0.0f, 127.0f); }
    // A timestamped pitch event's text (comma separated values), transposed.
    std::string transposedText(const std::string& text) const {
        // (The timeline's own codec: ofxOceanodeTimelineScheduler's withLiveVoices.)
        std::string out;
        for(const auto& token : ofSplitString(text, ",", true, true))
            out += (out.empty() ? "" : ", ") + ofToString(transposed(ofToFloat(token)), 6);
        return out;
    }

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
    ofParameter<int> transpose, stepOffset, stepDuration;
    std::vector<float> raw; // the last pitch as the roll sent it, untransposed
    float songTranspose = 0.0f; // the Song's Transpose (followSongTranspose)
    ::router<float>* songRouter = nullptr;              // that router, as last found
    const ofxOceanodeContainer* songCanvas = nullptr;   // where, and at which nodes revision
    uint64_t songRevision = 0, songLookAt = 0;
    ofEventListener pitchListener, transposeListener;
    bool registered[3] = {false, false, false};
    std::shared_ptr<ofxOceanodeParameter<std::vector<float>>> pitchParameter, gateParameter, velocityParameter;
};

#endif /* scPianoRollNode_h */
