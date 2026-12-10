//
//  scSynthdefVoices.h
//  ofxOceanodeSuperCollider
//
//  The node of a SynthDef that can also be played as voices: a ~synthCreator
//  SynthDef with a "Voice" variable (1 fixed slots, 2 voices with PanAz,
//  3 voices with PanX: each its own build) and a control
//  of "voice" units (see Source/PhysicalModelling/oteypiano.scd and
//  synthdefs/README.md, "Voice SynthDefs").
//
//  Voice Mode (inspector) is off on a new node and in every preset saved
//  before it existed: then this is scSynthdef, one synth with N Chan fixed
//  slots, running the SynthDef's build 1. Switched on, the node runs build 2
//  instead, one synth for every gate that rises, each freeing itself when its
//  note is over:
//
//   - Gate is a vector of levels of any size. A lane that rises starts a
//     voice at that level (its velocity), one that falls to 0 releases it.
//     The voice keeps sounding through its release while the same lane plays
//     its next note.
//   - Every other parameter gives a lane its own entry, or its last one when
//     the vector is shorter: the vectors need not be N Chan long.
//   - Pan (0..1 across the N Chan speakers) and Width (how many speakers the
//     note spreads over) are read for the lane when its note starts, and stay
//     with that note. "Panner PanX" (inspector) chooses the panner: off is
//     PanAz, a ring where 1 is the first speaker again; on is PanX, a line
//     where 1 is the last speaker.
//   - Voices (inspector) is the most notes sounding at once; past it the
//     oldest goes, one that was already let go first.
//
//  Pan, Width, Panner and Voices only exist while Voice Mode is on. The
//  switch is restored before a preset's connections, as N Chan is: it decides
//  which parameters there are.
//
//  The voices of a server live in one group, which takes the synth's place
//  in the graph (as SC Code's). Which note starts and stops is
//  scVoiceEngine's. In Voice Mode Gate and Pitch take Oceanode values and
//  timeline notes, not audio cables: a voice has to be started from here.
//
//  Header only: nothing to add to an app's project.
//

#ifndef scSynthdefVoices_h
#define scSynthdefVoices_h

#include "scSynthdef.h"
#include "scVoiceEngine.h"
#include "ofxSCSynth.h"
#include "ofxSCGroup.h"
#include "ofxSCServer.h"
#include "ofxOceanodeShared.h"

class scSynthdefVoices : public scSynthdef {
public:
    // The SynthDef's variable that chooses the build: 1 fixed slots,
    // 2 voices panned with PanAz, 3 voices panned with PanX
    static constexpr const char* kVoiceVariable = "Voice";

    // The control whose rises start the notes. Older SynthDefs call it a
    // trigger, and keep that name for the presets that hold it.
    static bool isGateName(const std::string& name){
        return name == "gate" || name == "trigger" || name == "trig" || name == "trigg";
    }

    // A SynthDef asks for this node with a control of "voice" units and that variable
    static bool isVoiceDef(const synthdefDesc& desc){
        bool variable = false;
        for(const auto& v : desc.variables) if(v.first == kVoiceVariable && v.second >= 3) variable = true;
        if(!variable) return false;
        for(const auto& spec : desc.params){
            const auto units = spec.second.find("units");
            if(units != spec.second.end() && units->second == "voice") return true;
        }
        return false;
    }

    scSynthdefVoices(synthdefDesc desc) : scSynthdef(desc) {}

    ~scSynthdefVoices(){
        for(auto& [server, st] : states) freeVoiceState(st, true);
        states.clear();
    }

    void setup() override {
        scSynthdef::setup();
        addInspectorParameter(voiceMode.set("Voice Mode", false));
        pan.set("Pan", {0.0f}, {0.0f}, {1.0f});
        width.set("Width", {2.0f}, {1.0f}, {(float)MAX_NODE_CHANNELS});
        panX.set("Panner PanX", false);
        maxVoices.set("Voices", 16, 1, 64);

        // The SynthDef's controls, as numbers per lane
        for(const auto& spec : synthDescription.params){
            auto specMap = spec.second;
            std::string units = specMap["units"];
            if(units.empty() || units == "input" || units == "output" || units == "voice" || units == "transport") continue;
            if(units[0] == 'a') units = units.substr(1);
            auto c = std::make_shared<Control>();
            c->name = ofToLower(spec.first);
            std::string paramName = spec.first;
            paramName[0] = toupper(paramName[0]);
            if(!getParameterGroup().contains(paramName)) continue;
            c->lo = ofToFloat(specMap["minval"]);
            c->hi = ofToFloat(specMap["maxval"]);
            c->fallback = ofToFloat(specMap["default"]);
            c->isGate = isGateName(c->name);
            c->isPitch = scGlobalPitch::isPitchControl(c->name) && (units == "vf" || units == "f");
            auto changed = [this, c](){ parameterChanged(c); };
            if(units == "vf" || units.substr(0, 3) == "df:"){
                auto p = getParameter<std::vector<float>>(paramName);
                c->read = [p](){ return p.get(); };
                listeners.push(p.newListener([changed](std::vector<float>&){ changed(); }));
            }else if(units == "vi" || units.substr(0, 2) == "d:" || units == "buffer"){
                // a buffer number is a value like any other: each voice takes its lane's
                // (scSynthdef gives the parameter -1, no buffer, until one is set)
                if(units == "buffer") c->fallback = -1.0f;
                auto p = getParameter<std::vector<int>>(paramName);
                c->read = [p](){ return std::vector<float>(p->begin(), p->end()); };
                listeners.push(p.newListener([changed](std::vector<int>&){ changed(); }));
            }else if(units == "f"){
                auto p = getParameter<float>(paramName);
                c->read = [p](){ return std::vector<float>(1, p.get()); };
                listeners.push(p.newListener([changed](float&){ changed(); }));
            }else if(units == "i"){
                auto p = getParameter<int>(paramName);
                c->read = [p](){ return std::vector<float>(1, (float)p.get()); };
                listeners.push(p.newListener([changed](int&){ changed(); }));
            }else if(units == "b"){
                auto p = getParameter<bool>(paramName);
                c->read = [p](){ return std::vector<float>(1, p.get() ? 1.0f : 0.0f); };
                listeners.push(p.newListener([changed](bool&){ changed(); }));
            }else{
                continue;   // bangs: nothing a voice takes
            }
            c->index = (int)controls.size();
            c->known = c->read();
            controls.push_back(c);
            if(c->isGate){
                // one gate: "gate" itself before a trigger of another name
                if(!gateControl) gateControl = c;
                else if(c->name == "gate"){ gateControl->isGate = false; gateControl = c; }
                else c->isGate = false;
            }
        }

        // Pan and Width belong to the note's onset: a value that arrives just
        // after the gate that started the note is still that note's
        listeners.push(pan.newListener([this](std::vector<float>&){ placeNewVoices(); }));
        listeners.push(width.newListener([this](std::vector<float>&){ placeNewVoices(); }));

        // The panner is a build of its own: the next notes use it (the ones
        // that sound keep theirs), once it is compiled
        listeners.push(panX.newListener([this](bool&){
            if(!voiceMode.get()) return;
            lastVariableValues[kVoiceVariable] = variableValue(kVoiceVariable);
            variableChanged = true;
            numChannels = numChannels;
        }));

        listeners.push(voiceMode.newListener([this](bool&){
            syncVoiceParameters();
            lastVariableValues[kVoiceVariable] = variableValue(kVoiceVariable);
            variableChanged = true;
            numChannels = numChannels;   // compiles the build if it is missing, then replaceSynths()
        }));
    }

    void loadBeforeConnections(ofJson& json) override {
        // Before the connections: Voice Mode decides which parameters exist
        const auto key = voiceMode.getEscapedName();
        if(json.contains(key) && !json[key].is_null()){
            const bool on = json[key].is_string() ? ofToBool(json[key].get<std::string>())
                          : json[key].is_boolean() ? json[key].get<bool>() : json[key].get<int>() != 0;
            voiceMode.setWithoutEventNotifications(on);
        }else{
            voiceMode.setWithoutEventNotifications(false);   // saved before voices: fixed slots
        }
        syncVoiceParameters();
        scSynthdef::loadBeforeConnections(json);
    }

    void update(ofEventArgs& e) override {
        scSynthdef::update(e);
        if(states.empty()) return;
        reapVoices();
        // Gates that were up while nothing could play them (a preset loading,
        // the group just made) start their notes now
        if(replayGate && !ofxOceanodeShared::isPresetLoading() && anyGroupReady()){
            replayGate = false;
            gateChanged();
        }
    }

    // ── the node's place in the server's graph ─────────────────────────────
    // A server either has this node's one synth (scSynthdef's `synths`) or
    // its group of voices (`states`), never both.
    void buildSynth(ofxSCServer* server) override {
        if(!server) return;
        if(!wantsVoices()){
            dropVoiceState(server, true);
            scSynthdef::buildSynth(server);
            return;
        }
        if(synths.count(server)) scSynthdef::free(server);
        auto& st = states[server];
        freeVoiceState(st, true);
        st.group = new ofxSCGroup(server);
        builtSynthdef = getSynthdefFilename();
    }

    void createSynth(ofxSCServer* server) override {
        auto it = states.find(server);
        if(it == states.end() || !it->second.group){
            scSynthdef::createSynth(server);
            return;
        }
        auto& st = it->second;
        st.group->create(0, 1);
        markGroupCreated(server, st);
        startOver();
    }

    void moveSynthBefore(ofxSCServer* server, int nodeID) override {
        auto it = states.find(server);
        if(it == states.end()){
            scSynthdef::moveSynthBefore(server, nodeID);
            return;
        }
        if(!it->second.groupCreated) return;
        sendBusesToGroup(server, it->second);
        it->second.group->moveBefore(nodeID);
    }

    void free(ofxSCServer* server) override {
        dropVoiceState(server, true);
        scSynthdef::free(server);
    }

    void setOutputBus(ofxSCServer* server, int index, int bus) override {
        scSynthdef::setOutputBus(server, index, bus);   // keeps the bus; sets it on the one synth, if any
        auto it = states.find(server);
        if(it != states.end()) sendBusesToGroup(server, it->second);
    }

    int getLastSynthID(ofxSCServer* server) override {
        auto it = states.find(server);
        if(it == states.end()) return scSynthdef::getLastSynthID(server);
        return it->second.groupCreated && it->second.group ? it->second.group->nodeID : -1;
    }

    void activate() override {
        scSynthdef::activate();
        for(auto& [server, st] : states) if(st.groupCreated) st.group->run(shouldRun(server));
    }

    void deactivate() override {
        scSynthdef::deactivate();
        for(auto& [server, st] : states) if(st.groupCreated) st.group->run(false);
    }

    void applyAudioEnabled(ofxSCServer* server) override {
        scSynthdef::applyAudioEnabled(server);
        auto it = states.find(server);
        if(it != states.end() && it->second.groupCreated) it->second.group->run(shouldRun(server));
    }

#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // In Voice Mode a piano roll's note gets a lane of its own among Voices
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override {
        if(!scSynthdef::getTimelineInstrument(out)) return false;
        if(voiceMode.get()) out.voices = maxVoices.get();
        return true;
    }
#endif

protected:
    // ── the "Voice" variable is the Voice Mode switch, not a parameter ─────
    bool hasVariableParameter(const std::string& name) const override {
        return name != kVoiceVariable;
    }
    int variableValue(const std::string& name) override {
        if(name == kVoiceVariable) return !voiceMode.get() ? 1 : panX.get() ? 3 : 2;
        return scSynthdef::variableValue(name);
    }
    void setVariableValueSilently(const std::string& name, int value) override {
        if(name != kVoiceVariable){
            scSynthdef::setVariableValueSilently(name, value);
            return;
        }
        // (a build that was declined or failed: back to the one that runs)
        voiceMode.setWithoutEventNotifications(value >= 2);
        if(value >= 2) panX.setWithoutEventNotifications(value == 3);
        syncVoiceParameters();
    }

    // N Chan or Voice Mode changed and the build exists: run it in place of
    // what runs now, whichever of the two ways each is
    void replaceSynths() override {
        if(!wantsVoices()){
            if(states.empty()){
                scSynthdef::replaceSynths();   // one synth before and after
                return;
            }
            // voices -> one synth, where the group stands
            builtSynthdef = getSynthdefFilename();
            builtNumChannels = numChannels;
            builtVariables = lastVariableValues;
            for(auto& [server, st] : states) synths[server] = new ofxSCSynth(builtSynthdef, server);
            sendCacheEpoch++;
            resendParams.notify();
            for(auto& [server, st] : states){
                ofxSCSynth* synth = synths[server];
                for(auto& [name, state] : audioRateState[server]){
                    synth->set(name + "_sel", state.first);
                    synth->mapan(name + "_ar", state.second, MAX_NODE_CHANNELS);
                }
                const bool wasLatency = server->getBLatency();
                if(ofGetElapsedTimef() < st.groupReadyTime) server->setBLatency(true);
                if(st.groupCreated) synth->createAndRun(2, st.group->nodeID, shouldRun(server));   // before the group
                else synth->createAndRun(0, 1, shouldRun(server));
                server->setBLatency(wasLatency);
                freeVoiceState(st, true);
            }
            states.clear();
            sentValues.clear();
            engine.clear();
            return;
        }
        // -> voices
        builtSynthdef = getSynthdefFilename();
        builtNumChannels = numChannels;
        builtVariables = lastVariableValues;
        if(synths.empty()) return;   // voices already (N Chan changed): the next notes use the new build
        for(auto& [server, synth] : synths){
            auto& st = states[server];
            freeVoiceState(st, true);
            st.group = new ofxSCGroup(server);
            const bool wasLatency = server->getBLatency();
            if(!synth->isCreated()) server->setBLatency(true);
            const bool hasTarget = synth->isCreated() || synth->nodeID != 0;
            if(hasTarget) st.group->create(2, synth->nodeID);   // before the synth it replaces
            else st.group->create(0, 1);
            server->setBLatency(wasLatency);
            markGroupCreated(server, st);
            synth->free();
            delete synth;
        }
        synths.clear();
        sendCacheEpoch++;
        startOver();
    }

    // A timeline value handed over ahead of the playhead, already inside its
    // instant's ScopedTimetag. The parameter's own change on that frame is
    // not sent again (parameterChanged).
    bool sendScheduledValue(const std::string& control, const std::string& text) override {
        if(states.empty() || !anyGroupReady()) return false;
        for(auto& c : controls){
            if(c->name != control) continue;
            std::vector<float> values;
            for(const auto& token : ofSplitString(text, ",", true, true)){
                const std::string t = ofToLower(token);
                values.push_back(t == "true" ? 1.0f : t == "false" ? 0.0f : ofToFloat(token));
            }
            if(values.empty()) return false;
            c->known = values;
            if(c->isGate) gateChanged();
            else forward(*c);
            return true;
        }
        return false;
    }

private:
    struct Control {
        std::string name;                               // the SynthDef's control
        int index = 0;
        bool isGate = false;
        bool isPitch = false;
        float lo = 0, hi = 1, fallback = 0;
        std::function<std::vector<float>()> read;       // the parameter, as numbers
        // What the control is worth now: the parameter's value, or a timeline
        // value that was handed over ahead of the parameter
        std::vector<float> known;
    };
    struct VoiceSynth {
        ofxSCSynth* synth = nullptr;
        bool withLatency = false;   // its /s_new went out timetagged by the server's latency
        float started = 0;
    };
    struct ServerState {
        ofxSCGroup* group = nullptr;
        bool groupCreated = false;
        float groupReadyTime = 0;
        std::map<uint64_t, VoiceSynth> voices;      // engine voice id -> its synth here
    };

    // A voice whose /n_go never came (SynthDef not loaded) is forgotten after this
    static constexpr float kVoiceStartTimeout = 5.0f;
    // EnvGen-style forced release; the SynthDefs end the note in 20 ms below 0
    static constexpr float kStealGate = -1.02f;
    // How long after its gate a note still takes a Pan / Width that arrives (s)
    static constexpr double kOnsetWindow = 0.05;

    // Voices are what should run: asked for, and their build is there
    bool wantsVoices(){
        return voiceMode.get() && !waitingForSynthdef && isSynthdefCompiled(getSynthdefFilename());
    }

    bool anyGroupReady() const {
        for(auto& [server, st] : states) if(st.groupCreated) return true;
        return false;
    }

    int outputBus(ofxSCServer* server){
        if(outputs.empty()) return -1;
        auto perServer = outputBuses.find(server);
        if(perServer == outputBuses.end()) return -1;
        auto bus = perServer->second.find(outputs[0]->getIndex());
        return bus == perServer->second.end() ? -1 : bus->second;
    }

    void markGroupCreated(ofxSCServer* server, ServerState& st){
        st.groupCreated = true;
        // its /g_new is timetagged until then: a voice sent before would not find it
        st.groupReadyTime = ofGetElapsedTimef() + (server->getBLatency() ? server->getLatency() + 0.05f : 0.0f);
        if(!shouldRun(server)) st.group->run(false);
    }

    // Nothing of before is left: forget it everywhere (a voice still sounding
    // on another server rings out and frees itself), and let the gates that
    // are up play: a gate already up when the node starts plays its note.
    void startOver(){
        for(auto& [server, st] : states) forgetVoices(st);
        sentValues.clear();
        engine.clear();
        replayGate = true;
    }

    // Pan, Width, Panner and Voices exist only in Voice Mode
    void syncVoiceParameters(){
        const bool on = voiceMode.get();
        if(on == voiceParametersShown) return;
        voiceParametersShown = on;
        if(on){
            addParameter(pan);
            addParameter(width);
            addInspectorParameter(panX);
            addInspectorParameter(maxVoices);
            // before the outputs, where the other parameters are
            std::vector<std::string> order, last;
            for(auto& entry : getParameterGroup()){
                bool isOutput = false;
                for(auto& output : outputs) if(output.getName() == entry->getName()) isOutput = true;
                (isOutput ? last : order).push_back(entry->getName());
            }
            order.insert(order.end(), last.begin(), last.end());
            getParameterGroup().reorder(order);
        }else{
            removeParameter(pan.getName());
            removeParameter(width.getName());
            removeInspectorParameter(panX.getName());
            removeInspectorParameter(maxVoices.getName());
        }
        parameterGroupChanged.notify(this);
    }

    // The value a lane's voice gets for a control
    float valueFor(const Control& c, int lane){
        const float v = scVoiceEngine::laneValue(c.known, lane, c.fallback);
        return c.isPitch ? scGlobalPitch::applyInRange(this, v, lane, c.lo, c.hi) : v;
    }

    void parameterChanged(const std::shared_ptr<Control>& c){
        // a timeline value already went out for this instant (sendScheduledValue)
        if(scScheduling::isBackendSendSuppressed()) return;
        c->known = c->read();
        if(states.empty()) return;   // fixed slots: scSynthdef sends it
        if(c->isGate) gateChanged();
        else forward(*c);
    }

    // ── notes ──────────────────────────────────────────────────────────────
    void gateChanged(){
        if(!gateControl || states.empty()) return;
        // Nothing can play yet, or everything is about to be rebuilt: the
        // gates that are up start their notes once it can (update)
        if(ofxOceanodeShared::isPresetLoading() || !anyGroupReady()){
            replayGate = true;
            return;
        }
        const auto actions = engine.gate(gateControl->known, maxVoices.get(), ofGetElapsedTimef());
        for(const auto& a : actions){
            switch(a.kind){
                case scVoiceEngine::Action::Start: startVoice(a); break;
                case scVoiceEngine::Action::Release: sendToVoice(a.id, gateControl->name, 0.0f); break;
                case scVoiceEngine::Action::Steal: sendToVoice(a.id, gateControl->name, kStealGate); break;
            }
        }
    }

    void startVoice(const scVoiceEngine::Action& a){
        bool started = false;
        const float now = ofGetElapsedTimef();
        const std::string defName = getSynthdefFilename();
        const bool playable = wantsVoices();
        std::vector<float> sent(controls.size(), 0.0f);
        for(auto& [server, st] : states){
            const int bus = outputBus(server);
            // no bus: the SynthDef's own default would be the hardware output
            if(!playable || !st.groupCreated || bus < 0 || !shouldRun(server)) continue;
            VoiceSynth voice;
            voice.synth = new ofxSCSynth(defName, server);
            voice.started = now;
            for(auto& c : controls){
                if(c->isGate) continue;
                sent[c->index] = valueFor(*c, a.lane);
                voice.synth->set(c->name, (double)sent[c->index]);
            }
            voice.synth->set(gateControl->name, (double)a.level);
            // where the note sits, for as long as it sounds
            voice.synth->set("voicepan", (double)panFor(a.lane));
            voice.synth->set("voicewidth", (double)widthFor(a.lane));
            for(auto& output : outputs) voice.synth->set(ofToLower(output.getName()), bus);
            const bool wasLatency = server->getBLatency();
            voice.withLatency = wasLatency || now < st.groupReadyTime;
            if(voice.withLatency) server->setBLatency(true);
            voice.synth->createAndRun(1, st.group->nodeID, true);   // tail: voices sum in start order
            server->setBLatency(wasLatency);
            st.voices[a.id] = voice;
            started = true;
        }
        if(started) sentValues[a.id] = std::move(sent);
        else engine.ended(a.id);   // Off, unwired or not compiled: there is no such note
    }

    // Straight to the node id: ofxSCSynth::set keeps a value back until /n_go
    // and then sends it untimed, which would let go a timeline note the
    // moment it starts.
    void sendToVoice(uint64_t id, const std::string& control, float value){
        for(auto& [server, st] : states){
            auto voice = st.voices.find(id);
            if(voice == st.voices.end() || voice->second.synth->hasEnded()) continue;
            ofxOscMessage m;
            m.setAddress("/n_set");
            m.addIntArg(voice->second.synth->nodeID);
            m.addStringArg(control);
            m.addFloatArg(value);
            // behind its own /s_new, when that one was held back by the latency
            const bool wasLatency = server->getBLatency();
            if(voice->second.withLatency && !voice->second.synth->isCreated()) server->setBLatency(true);
            server->sendMsg(m);
            server->setBLatency(wasLatency);
        }
    }

    // A parameter changed: the voices that are sounding take their lane's value
    void forward(const Control& c){
        for(const auto& v : engine.voices()){
            if(v.stolen) continue;
            auto sent = sentValues.find(v.id);
            if(sent == sentValues.end()) continue;
            const float value = valueFor(c, v.lane);
            if(sent->second[c.index] == value) continue;
            sent->second[c.index] = value;
            sendToVoice(v.id, c.name, value);
        }
    }

    float panFor(int lane){ return ofClamp(scVoiceEngine::laneValue(pan.get(), lane, 0.0f), 0.0f, 1.0f); }
    float widthFor(int lane){ return std::max(1.0f, scVoiceEngine::laneValue(width.get(), lane, 2.0f)); }

    // Pan or Width changed. A note keeps the place it started at, but its
    // start is not one instant here: the gate and the pan of one step reach
    // the node one after the other, in either order. A voice that began
    // within kOnsetWindow and is still held takes the new value; the
    // SynthDef has not sounded it yet, or barely.
    void placeNewVoices(){
        if(states.empty()) return;
        const double now = ofGetElapsedTimef();
        for(const auto& v : engine.voices()){
            if(v.stolen || v.released || now - v.started > kOnsetWindow) continue;
            sendToVoice(v.id, "voicepan", panFor(v.lane));
            sendToVoice(v.id, "voicewidth", widthFor(v.lane));
        }
    }

    void sendBusesToGroup(ofxSCServer* server, ServerState& st){
        const int bus = outputBus(server);
        if(!st.groupCreated || !st.group || bus < 0) return;
        for(auto& output : outputs){
            ofxOscMessage m;
            m.setAddress("/n_set");
            m.addIntArg(st.group->nodeID);   // every voice in the group
            m.addStringArg(ofToLower(output.getName()));
            m.addIntArg(bus);
            server->sendMsg(m);
        }
    }

    // ── voices that are over ───────────────────────────────────────────────
    void reapVoices(){
        const float now = ofGetElapsedTimef();
        std::vector<uint64_t> over;
        for(const auto& v : engine.voices()){
            bool alive = false;
            for(auto& [server, st] : states){
                auto voice = st.voices.find(v.id);
                if(voice == st.voices.end()) continue;
                const ofxSCSynth* synth = voice->second.synth;
                // While a score is captured nothing comes back from the
                // server: a voice is kept, so its release still reaches it
                const bool capturing = server->isNRTCapturing() && server->isNRTCaptureOnly();
                const bool neverStarted = !capturing && !synth->isCreated() && now - voice->second.started > kVoiceStartTimeout;
                if(!synth->hasEnded() && !neverStarted) alive = true;
            }
            if(!alive) over.push_back(v.id);
        }
        for(uint64_t id : over){
            for(auto& [server, st] : states){
                auto voice = st.voices.find(id);
                if(voice == st.voices.end()) continue;
                delete voice->second.synth;
                st.voices.erase(voice);
            }
            sentValues.erase(id);
            engine.ended(id);
        }
    }

    // The server's voices are gone with their group: drop what stood for them
    void forgetVoices(ServerState& st){
        for(auto& [id, voice] : st.voices) delete voice.synth;
        st.voices.clear();
    }

    void freeVoiceState(ServerState& st, bool sendFree){
        if(sendFree && st.group && st.groupCreated) st.group->free();   // frees its voices with it
        forgetVoices(st);
        delete st.group;
        st.group = nullptr;
        st.groupCreated = false;
    }

    void dropVoiceState(ofxSCServer* server, bool sendFree){
        auto it = states.find(server);
        if(it == states.end()) return;
        freeVoiceState(it->second, sendFree);
        states.erase(it);
        // notes that sounded only there are over
        std::vector<uint64_t> gone;
        for(const auto& v : engine.voices()){
            bool anywhere = false;
            for(auto& [other, st] : states) if(st.voices.count(v.id)) anywhere = true;
            if(!anywhere) gone.push_back(v.id);
        }
        for(uint64_t id : gone){
            sentValues.erase(id);
            engine.ended(id);
        }
    }

    ofParameter<bool> voiceMode;
    ofParameter<std::vector<float>> pan;
    ofParameter<std::vector<float>> width;
    ofParameter<bool> panX;
    ofParameter<int> maxVoices;
    bool voiceParametersShown = false;

    std::vector<std::shared_ptr<Control>> controls;
    std::shared_ptr<Control> gateControl;

    scVoiceEngine engine;
    std::map<ofxSCServer*, ServerState> states;
    std::map<uint64_t, std::vector<float>> sentValues;   // voice id -> what each control was last sent
    bool replayGate = false;
};

#endif /* scSynthdefVoices_h */
