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
//  Arp (on: "Arp"): the notes held become an arpeggio, computed as it plays.
//  The timeline's timestamped gates and pitches are kept as the chords they
//  make (not passed on), and the node schedules the arpeggio's steps itself,
//  timestamped, a little ahead (in update, and as each chord arrives): one
//  note per step of "Arp Rate" at the transport's tempo, in "Arp Pattern"
//  order over "Arp Octaves", open for "Arp Gate" of the step, on the synth's
//  first voice. The grid starts where a chord starts after silence; it
//  stops with the transport. It needs a synth input that takes timestamped
//  events (not a voice SynthDef's own Gate, which plays on the frame: there
//  the chord plays as written). Its
//  parameters are ordinary ones: automatable, and a macro control through a
//  macro pin cabled to them (docs/daw-channels-plan.md).
//

#ifndef scPianoRollNode_h
#define scPianoRollNode_h

#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeScheduling.h"
#include "ofxOceanodeConnection.h"
#include "scMacroPins.h"
#include <cmath>
#include <map>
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
        addParameter(arp.set("Arp", false));
        addParameterDropdown(arpRate, "Arp Rate", 3, {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"});
        addParameterDropdown(arpPattern, "Arp Pattern", 0, {"Up", "Down", "Up Down", "Played", "Random"});
        addParameter(arpOctaves.set("Arp Octaves", 1, 1, 4));
        addParameter(arpGate.set("Arp Gate", 0.5f, 0.05f, 0.95f));
        arpListener = arp.newListener([this](bool&) { stopArp(); });
        followTargets();
    }

    void update(ofEventArgs&) override {
        followTargets();
        if(!arp.get()) return;
        // The transport stopped with a chord held (and no correction came):
        // the arp stops, its voice closed.
        if(running && !getTransportState().isPlaying) { stopArp(true); return; }
        scheduleArp(ofxOceanodeScheduling::steadyNowUs() + kArpLookaheadUs);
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
                        // With the arp on, the notes become chords it plays itself.
                        if(arp.get()) return takeForArp(i, event);
                        return forward(*output, event);
                    });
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

    // ---- The arp ----
public:
    ofParameter<bool> arp;
    ofParameter<int> arpRate, arpPattern, arpOctaves;
    ofParameter<float> arpGate;
    // Steps scheduled up to now plus this (and as each chord arrives): less
    // than the timeline sends its notes ahead (50 ms at least), so a chord's
    // end is known before a step after it is sent.
    static constexpr uint64_t kArpLookaheadUs = 40000;
    // (Public for the tests, which run no update loop.)
    void scheduleArp(uint64_t horizonUs) {
        if(chords.empty()) return;
        const double stepUs = stepDurationUs();
        if(stepUs <= 0.0) return;
        for(int guard = 0; guard < 4096 && nextStepUs <= horizonUs; ++guard) {
            const auto held = chordAt(nextStepUs);
            if(held.empty()) {
                // Silence: the grid starts again with the next chord known.
                const auto next = chords.upper_bound(nextStepUs);
                auto later = next;
                while(later != chords.end() && later->second.empty()) ++later;
                if(later == chords.end()) { running = false; break; }
                nextStepUs = later->first;
                step = 0;
                continue;
            }
            running = true;
            const auto note = noteFor(held, step);
            const uint64_t at = nextStepUs;
            const uint64_t off = at + static_cast<uint64_t>(stepUs * ofClamp(arpGate.get(), 0.05f, 0.95f));
            const size_t voices = std::max<size_t>(1, lastGateSize);
            std::vector<float> pitches(voices, note.first), gates(voices, 0.0f);
            gates[0] = note.second;
            send(*pitchParameter, pitches, at);
            send(*gateParameter, gates, at);
            gates[0] = 0.0f;
            send(*gateParameter, gates, off);
            ++step;
            nextStepUs = at + static_cast<uint64_t>(stepUs);
        }
        // What lies well behind is forgotten (the chord held now stays).
        while(chords.size() > 1 && std::next(chords.begin())->first + 2000000 < nextStepUs) chords.erase(chords.begin());
    }
private:
    // Chords by due time: the notes held from then (pitch, velocity), in the
    // timeline's voice order. Pitches and velocities wait for their gate.
    std::map<uint64_t, std::vector<std::pair<float, float>>> chords;
    std::vector<float> pendingPitch, pendingVelocity;
    size_t lastGateSize = 1;
    uint64_t nextStepUs = 0, generation = 0;
    int64_t step = 0;
    bool running = false;
    ofEventListener arpListener;

    double stepDurationUs() const {
        static const double beats[] = {1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
        const int rate = ofClamp(arpRate.get(), 0, 5);
        const float bpm = std::max(1.0f, getTransportState().bpm);
        return beats[rate] * 60.0e6 / bpm;
    }
    static std::vector<float> parse(const std::string& text) {
        std::vector<float> values;
        for(const auto& token : ofSplitString(text, ",", true, true)) values.push_back(ofToFloat(token));
        return values;
    }
    std::vector<std::pair<float, float>> chordAt(uint64_t time) const {
        auto it = chords.upper_bound(time);
        if(it == chords.begin()) return {};
        return std::prev(it)->second;
    }
    // The note of step `n`: its pitch and its gate (the velocity).
    std::pair<float, float> noteFor(const std::vector<std::pair<float, float>>& held, int64_t n) const {
        std::vector<std::pair<float, float>> pool;
        const int octaves = std::max(1, arpOctaves.get());
        auto ordered = held;
        const int pattern = arpPattern.get();
        if(pattern != 3) std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for(int o = 0; o < octaves; ++o)
            for(const auto& note : ordered) pool.push_back({note.first + 12.0f * o, note.second});
        const int64_t count = static_cast<int64_t>(pool.size());
        if(count == 0) return {60.0f, 0.0f};
        int64_t index = n % count;
        if(pattern == 1) index = count - 1 - index;
        else if(pattern == 2 && count > 1) {
            const int64_t cycle = 2 * count - 2;
            const int64_t at = n % cycle;
            index = at < count ? at : cycle - at;
        } else if(pattern == 4) {
            uint64_t h = static_cast<uint64_t>(n) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
            h ^= h >> 31;
            index = static_cast<int64_t>(h % static_cast<uint64_t>(count));
        }
        return pool[static_cast<size_t>(index)];
    }
    // A timestamped event the timeline sent this node's output `which` (0
    // pitch, 1 gate, 2 velocity), kept as a chord. Taken: nothing else plays it.
    bool takeForArp(int which, const ofxOceanodeScheduledParameterEvent& event) {
        if(scMacroPins::sinksThrough(*gateParameter).empty()) return false;
        generation = event.generation;
        const auto values = parse(event.value);
        if(which == 0) { pendingPitch = values; return true; }
        if(which == 2) { pendingVelocity = values; return true; }
        if(event.isCorrection) {
            // A stop, seek or edit: what was ahead is void; silence now.
            stopArp(true);
            return true;
        }
        lastGateSize = std::max<size_t>(1, values.size());
        std::vector<std::pair<float, float>> held;
        for(size_t v = 0; v < values.size(); ++v) {
            if(values[v] <= 0.0f) continue;
            const float p = v < pendingPitch.size() ? pendingPitch[v] : 60.0f;
            const float g = velocityParameter != nullptr && !velocityParameter->getOutConnections().empty()
                ? 1.0f : values[v];
            held.push_back({p, g});
        }
        const bool wasSilent = !running && chordAt(event.dueSteadyTimeUs).empty();
        chords[event.dueSteadyTimeUs] = held;
        if(!held.empty() && (wasSilent || nextStepUs < event.dueSteadyTimeUs) && !running) {
            nextStepUs = event.dueSteadyTimeUs;
            step = 0;
        }
        scheduleArp(ofxOceanodeScheduling::steadyNowUs() + kArpLookaheadUs);
        return true;
    }
    void send(ofxOceanodeAbstractParameter& output, const std::vector<float>& values, uint64_t at, bool correction = false) {
        ofxOceanodeScheduledParameterEvent event;
        std::string text;
        for(size_t i = 0; i < values.size(); ++i) text += (i ? ", " : "") + ofToString(values[i]);
        event.value = text;
        event.dueSteadyTimeUs = at;
        event.generation = generation;
        event.isCorrection = correction;
        forward(output, event);
    }
    // The arp stops: nothing more is scheduled, and its voice closes (at once
    // when `now`, as a correction after whatever was queued).
    void stopArp(bool now = false) {
        chords.clear();
        pendingPitch.clear();
        pendingVelocity.clear();
        running = false;
        step = 0;
        if(now && gateParameter != nullptr)
            send(*gateParameter, std::vector<float>(std::max<size_t>(1, lastGateSize), 0.0f), ofxOceanodeScheduling::steadyNowUs(), true);
    }
public:
    std::shared_ptr<ofxOceanodeParameter<std::vector<float>>> pitchParameter, gateParameter, velocityParameter;
};

#endif /* scPianoRollNode_h */
