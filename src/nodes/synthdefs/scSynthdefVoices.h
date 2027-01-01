//
//  scSynthdefVoices.h
//  ofxOceanodeSuperCollider
//
//  The node of a SynthDef that can also be played as voices: a ~synthCreator
//  SynthDef with a control of "voice" units (OceanodeVoice.mark in its source;
//  see synthdefs/README.md, "Voice SynthDefs"). The SynthDef has one build per
//  channel count and nothing of the voices in it.
//
//  Voice Mode (inspector) is off on a new node and in every preset saved
//  before it existed: then this is scSynthdef, one synth with N Chan fixed
//  slots. Switched on, the node plays the SynthDef's 1-channel build once for
//  every gate that rises:
//
//   - Gate is a vector of levels of any size. A lane that rises starts a
//     voice at that level (its velocity), one that falls to 0 releases it.
//     The voice keeps sounding through its release while the same lane plays
//     its next note.
//   - Every other parameter gives a lane its own entry, or its last one when
//     the vector is shorter: the vectors need not be N Chan long.
//   - Pan (0..1 across the N Chan speakers) and Width (how many speakers the
//     note spreads over) are read for the lane when its note starts, and stay
//     with that note. "Panner PanX" (inspector) chooses the panner: on (the
//     default) is PanX, a line where 1 is the last speaker, so Pan's default
//     0.5 is the centre; off is PanAz, a ring where 1 is the first speaker
//     again. "No Panner" (inspector) puts each note,
//     unpanned, on the output channel of its lane (lane modulo N Chan), for
//     whatever panner is patched after the node.
//   - Voices (inspector) is the most notes sounding at once; past it the
//     oldest goes, one that was already let go first.
//   - A note that was let go keeps its pitch, whatever its lane's Pitch does
//     next. "Tails Follow" (inspector, on by default): its other controls
//     still follow the lane while it rings out; off, it keeps them all.
//   - "Voice End dB" (inspector): a note is over once it has stayed that far
//     under its own loudest moment for half a second.
//
//  A note on the server is a group of its own inside the node's group: the
//  instrument, playing into a private audio bus, and after it one shared
//  OceanodeVoiceOut synth (synthdefs/Defaults/VoiceOut), which feeds the
//  instrument's gate through a control bus, places the note, and frees the
//  group when the note is over. Group, instrument and VoiceOut go out as ONE
//  bundle: the gate feed counts on their starting in the same control block.
//  The buses come from a pool the node keeps per server.
//
//  A SynthDef with no gate, a continuous sound (Analog), can ask for an
//  envelope with its mark (`envelope: true`). In Voice Mode the node then has
//  a Gate and Attack / Decay / Sustain / Release of its own, and a note is
//  the instrument, then OceanodeVoiceEnv (the envelope, which reads the gate
//  bus in the instrument's place), then VoiceOut. The gate's level is the
//  note's velocity. The SynthDef's audio inputs read the first channel of
//  what is patched to them, or silence.
//
//  Pan, Width and the voice settings only exist while Voice Mode is on. The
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

#include <cmath>
#include "scSynthdef.h"
#include "scVoiceEngine.h"
#include "ofxSCSynth.h"
#include "ofxSCGroup.h"
#include "ofxSCBus.h"
#include "ofxSCServer.h"
#include "ofxOceanodeShared.h"

class scSynthdefVoices : public scSynthdef {
public:
    // What a voice SynthDef says about itself: controls of "voice" units,
    // whose defaults are the answers (OceanodeVoice.mark)
    static constexpr const char* kVoiceUnits = "voice";

    // The control whose rises start the notes. Older SynthDefs call it a
    // trigger, and keep that name for the presets that hold it.
    static bool isGateName(const std::string& name){
        return name == "gate" || name == "trigger" || name == "trig" || name == "trigg";
    }

    // A SynthDef asks for this node with a control of "voice" units
    static bool isVoiceDef(const synthdefDesc& desc){
        for(const auto& spec : desc.params){
            const auto units = spec.second.find("units");
            if(units != spec.second.end() && units->second == kVoiceUnits) return true;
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
        // Centred by default: PanX's line puts 0.5 between the speakers.
        pan.set("Pan", {0.5f}, {0.0f}, {1.0f});
        width.set("Width", {2.0f}, {1.0f}, {(float)MAX_NODE_CHANNELS});
        panX.set("Panner PanX", true);
        maxVoices.set("Voices", 16, 1, kMaxVoices);
        noPanner.set("No Panner", false);
        tailsFollow.set("Tails Follow", true);

        // What the SynthDef says about itself (OceanodeVoice.mark): each answer
        // is the default of a control of "voice" units
        float markedFloor = 0.001f;
        bool markedEnvelope = false;
        for(const auto& spec : synthDescription.params){
            auto specMap = spec.second;
            if(specMap["units"] != kVoiceUnits) continue;
            const std::string name = ofToLower(spec.first);
            const float value = ofToFloat(specMap["default"]);
            if(name == "voicevelocity") gateIsVelocity = value > 0;
            else if(name == "voicefloor" && value > 0) markedFloor = value;
            else if(name.rfind("voicerest_", 0) == 0) restControl = name.substr(10);
            else if(name == "voiceenvelope") markedEnvelope = value > 0;
        }
        endDb.set("Voice End dB", ofClamp(20.0f * std::log10(markedFloor), -100.0f, -12.0f), -100.0f, -12.0f);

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
            c->paramName = paramName;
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

        // No gate in the SynthDef, and it asked for an envelope: the note's
        // gate and its envelope are the node's own
        if(markedEnvelope && !gateControl){
            envelopeVoices = true;
            gateIsVelocity = true;   // the envelope gets 0 / 1, VoiceOut applies the level
            ownControl(envGate, "Gate", "gate", 0.0f, 0.0f, 1.0f, VoiceOut, true);
            ownControl(envAttack, "Attack", "attack", 0.01f, 0.0f, 10.0f, Envelope, false);
            ownControl(envDecay, "Decay", "decay", 0.1f, 0.0f, 10.0f, Envelope, false);
            ownControl(envSustain, "Sustain", "sustain", 1.0f, 0.0f, 1.0f, Envelope, false);
            ownControl(envRelease, "Release", "release", 0.3f, 0.0f, 30.0f, Envelope, false);
        }

        // Pan and Width belong to the note's onset: a value that arrives just
        // after the gate that started the note is still that note's
        listeners.push(pan.newListener([this](std::vector<float>&){ placeNewVoices(); }));
        listeners.push(width.newListener([this](std::vector<float>&){ placeNewVoices(); }));

        // Voice Mode changes which build runs (getSynthdefFilename) and how
        listeners.push(voiceMode.newListener([this](bool&){
            syncVoiceParameters();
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
        const auto stateLock = ofxSCServer::lockState();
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
        const auto stateLock = ofxSCServer::lockState();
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

    // (what an unpatched audio input of a voice reads: serverManager's silence)
    void resetInputBusses(ofxSCServer* server, int targetBus = 0) override {
        silentBuses[server] = targetBus;
        scSynthdef::resetInputBusses(server, targetBus);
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
    // A SynthDef that can play as voices is an instrument for the timeline's
    // piano roll (the node menu's "Add to Timeline as Instrument..."), by the
    // control its notes start from: "gate", or the trigger of an older
    // SynthDef. Pitch only when it is in MIDI notes; a drum without one plays
    // the same sound on every key. In Voice Mode a note gets a lane of its
    // own among Voices; otherwise one of the N Chan slots.
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override {
        if(!gateControl) return scSynthdef::getTimelineInstrument(out);
        // (asked several times a frame: by name, since the parameters are
        // made again when the SynthDef is)
        auto find = [this](std::initializer_list<const char*> names) -> ofxOceanodeAbstractParameter* {
            for(const char* name : names){
                for(const auto& c : controls){
                    if(c->name != name) continue;
                    for(auto& entry : getParameterGroup()){
                        if(entry->getName() != c->paramName) continue;
                        auto parameter = std::dynamic_pointer_cast<ofxOceanodeAbstractParameter>(entry);
                        if(!parameter) continue;
                        const std::string type = parameter->valueType();
                        if(type == typeid(float).name() || type == typeid(std::vector<float>).name() ||
                           type == typeid(int).name() || type == typeid(std::vector<int>).name()) return parameter.get();
                    }
                }
            }
            return nullptr;
        };
        out.gate = find({gateControl->name.c_str()});
        if(out.gate == nullptr) return scSynthdef::getTimelineInstrument(out);
        out.pitch = find({"pitch", "note", "midinote"});
        out.velocity = find({"velocity", "vel"});
        out.voices = voiceMode.get() ? maxVoices.get() : numChannels.get();
        return true;
    }
#endif

protected:
    // In Voice Mode the SynthDef's 1-channel build plays every note, whatever
    // N Chan is: N Chan is then only how many outputs the notes are placed on
    // In Voice Mode the output is written by the notes' VoiceOut synths
    int getOutputWrittenChannels(int index) override {
        return voiceMode.get() ? -1 : scSynthdef::getOutputWrittenChannels(index);
    }
    string getSynthdefFilename() override {
        if(!voiceMode.get()) return scSynthdef::getSynthdefFilename();
        string name = synthdefName + "1";
        for(const auto& variable : synthDescription.variables) name += "_" + ofToString(variableValue(variable.first));
        return name;
    }
    // (a missing 1-channel build is compiled for 1 channel, not for N Chan)
    int synthdefBuildChannels() override { return voiceMode.get() ? 1 : scSynthdef::synthdefBuildChannels(); }

    // N Chan or Voice Mode changed and the build exists: run it in place of
    // what runs now, whichever of the two ways each is
    std::set<ofxSCServer*> liveServers() const override {
        auto servers = scSynthdef::liveServers();
        for(const auto& state : states) servers.insert(state.first);
        return servers;
    }

    void replaceSynths() override {
        const auto stateLock = ofxSCServer::lockState();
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
    // Which of a note's synths a control or a message is for
    enum Target { Instrument, Envelope, VoiceOut };

    struct Control {
        std::string name;                               // the SynthDef's control
        Target target = Instrument;                     // (Envelope, VoiceOut: the node's own, of an envelope SynthDef)
        std::string paramName;                          // the node's parameter of it
        int index = 0;
        bool isGate = false;
        bool isPitch = false;
        float lo = 0, hi = 1, fallback = 0;
        std::function<std::vector<float>()> read;       // the parameter, as numbers
        // What the control is worth now: the parameter's value, or a timeline
        // value that was handed over ahead of the parameter
        std::vector<float> known;
    };
    // A note on one server: a group holding the instrument and its VoiceOut
    struct VoiceNodes {
        ofxSCGroup* group = nullptr;   // the note's own group: its end is the note's
        int instrument = 0;            // node ids
        int envelope = 0;              // (0: the instrument has its own gate)
        int out = 0;
        int slot = -1;                 // its buses in the server's pool
        bool withLatency = false;      // its bundle went out timetagged by the server's latency
        float started = 0;
        float stolenAt = -1;
    };
    struct ServerState {
        ofxSCGroup* group = nullptr;
        bool groupCreated = false;
        float groupReadyTime = 0;
        std::map<uint64_t, VoiceNodes> voices;      // engine voice id -> its note here
        // One private audio bus (the instrument's output) and one control bus
        // (its gate) per sounding note
        ofxSCBus* audioPool = nullptr;
        ofxSCBus* controlPool = nullptr;
        std::vector<bool> slotTaken;
    };

    // The most notes at once, and the buses kept for them: the notes that
    // count, plus stolen ones still fading out
    static constexpr int kMaxVoices = 64;
    static constexpr int kPoolSlots = kMaxVoices + 32;
    // A voice whose /n_go never came (SynthDef not loaded) is forgotten after this
    static constexpr float kVoiceStartTimeout = 5.0f;
    // VoiceOut ends the note in 20 ms when its gate goes below 0
    static constexpr float kStealGate = -1.0f;
    // A stolen note's buses are free again after this, also when nothing
    // comes back from the server (a score being captured)
    static constexpr float kStolenGone = 0.25f;
    // How long after its gate a note still takes a Pan / Width that arrives (s)
    static constexpr double kOnsetWindow = 0.05;

    // The shared synths that follow every voice (synthdefs/Defaults/VoiceOut):
    // loaded with the rest of Defaults when the server starts. Once found a file
    // stays found; until then it is looked for again every 2 s, so a Sync with
    // SynthDefs Git that installs it turns Voice Mode on without a restart.
    struct InstallCheck { bool found = false, told = false; float checkedAt = -1e9f; };
    static bool voiceFileInstalled(InstallCheck& check, const char* file, const char* missing){
        if(check.found) return true;
        const float now = ofGetElapsedTimef();
        if(now - check.checkedAt < 2.0f) return false;
        check.checkedAt = now;
        check.found = ofFile::doesFileExist(
            ofFilePath::join(ofToDataPath(SYNTHDEF_DIRECTORY, true), std::string("Defaults/VoiceOut/") + file), false);
        if(!check.found && !check.told){
            check.told = true;
            ofLogError("scSynthdefVoices") << missing;
        }
        return check.found;
    }

    static bool voiceOutInstalled(){
        static InstallCheck check;
        return voiceFileInstalled(check, "OceanodeVoiceOutNone.scsyndef",
            "Voice Mode needs Synthdefs/Defaults/VoiceOut (run Sync with SynthDefs Git)");
    }

    static bool voiceEnvInstalled(){
        static InstallCheck check;
        return voiceFileInstalled(check, "OceanodeVoiceEnv.scsyndef",
            "Voice Mode of a SynthDef without a gate needs Synthdefs/Defaults/VoiceOut/OceanodeVoiceEnv (run Sync with SynthDefs Git)");
    }

    // Voices are what should run: asked for, and what plays them is there
    // isSynthdefCompiled, asked at every note: a build found on disk is not
    // looked for again for a second.
    std::string installedBuild;
    float installedUntil = 0.0f;
    bool buildInstalled(const std::string& build){
        const float now = ofGetElapsedTimef();
        if(build == installedBuild && now < installedUntil) return true;
        if(!isSynthdefCompiled(build)) return false;
        installedBuild = build;
        installedUntil = now + 1.0f;
        return true;
    }
    bool wantsVoices(){
        return voiceMode.get() && !waitingForSynthdef && buildInstalled(getSynthdefFilename()) && voiceOutInstalled()
            && (!envelopeVoices || voiceEnvInstalled());
    }

    // A control of the node's own (an envelope SynthDef's Gate and envelope):
    // a parameter that exists in Voice Mode only, as Pan and Width
    void ownControl(ofParameter<std::vector<float>>& parameter, const char* label, const char* control,
                    float value, float lo, float hi, Target target, bool isGate){
        std::string paramName = label;
        if(getParameterGroup().contains(paramName)) paramName = std::string("Env ") + label;   // the SynthDef has one of that name
        parameter.set(paramName, {value}, {lo}, {hi});
        auto c = std::make_shared<Control>();
        c->name = control;
        c->paramName = paramName;
        c->target = target;
        c->lo = lo;
        c->hi = hi;
        c->fallback = value;
        c->isGate = isGate;
        ofParameter<std::vector<float>>* p = &parameter;
        c->read = [p](){ return p->get(); };
        listeners.push(parameter.newListener([this, c](std::vector<float>&){ parameterChanged(c); }));
        c->index = (int)controls.size();
        c->known = c->read();
        controls.push_back(c);
        if(isGate) gateControl = c;
        ownParameters.push_back(p);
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
        allocatePool(server, st);
    }

    void allocatePool(ofxSCServer* server, ServerState& st){
        if(st.audioPool && st.controlPool) return;
        freePool(st);
        st.audioPool = new ofxSCBus(RATE_AUDIO, kPoolSlots, server);
        st.controlPool = new ofxSCBus(RATE_CONTROL, kPoolSlots, server);
        if(st.audioPool->index < 0 || st.controlPool->index < 0){
            ofLogError("scSynthdefVoices") << getParameterGroup().getName() << ": no buses left for voices";
            freePool(st);
        }
        st.slotTaken.assign(kPoolSlots, false);
    }

    // (free() before delete: the destructor gives nothing back)
    void freePool(ServerState& st){
        if(st.audioPool){ st.audioPool->free(); delete st.audioPool; st.audioPool = nullptr; }
        if(st.controlPool){ st.controlPool->free(); delete st.controlPool; st.controlPool = nullptr; }
        st.slotTaken.clear();
    }

    int takeSlot(ServerState& st){
        if(!st.audioPool || !st.controlPool) return -1;
        for(int i = 0; i < (int)st.slotTaken.size(); i++){
            if(st.slotTaken[i]) continue;
            st.slotTaken[i] = true;
            return i;
        }
        return -1;
    }

    void releaseSlot(ServerState& st, int slot){
        if(slot >= 0 && slot < (int)st.slotTaken.size()) st.slotTaken[slot] = false;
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
            for(auto* p : ownParameters) addParameter(*p);
            // An envelope SynthDef's Gate is the node's own: a timeline note
            // schedules it with its Pitch (as a SynthDef's own gate is), or the
            // scheduler sends Pitch ahead and Gate on the frame, one note split
            // in two paths.
            if(envelopeVoices && gateControl){
                auto* gateParameter = &getOceanodeParameter(envGate);
                scScheduling::registerParameterTarget(gateParameter, this,
                    [this](uint64_t dueSteadyTimeUs, const std::string& value) -> bool {
                        ofxSCServer::ScopedTimetag timetag(ofxSCServer::timetagForSteadyTimeUs(dueSteadyTimeUs));
                        return sendScheduledValue(gateControl->name, value);
                    });
            }
            addParameter(pan);
            addParameter(width);
            addInspectorParameter(panX);
            addInspectorParameter(noPanner);
            addInspectorParameter(tailsFollow);
            addInspectorParameter(maxVoices);
            addInspectorParameter(endDb);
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
            if(envelopeVoices && getParameterGroup().contains(envGate.getName()))
                scScheduling::unregisterParameterTarget(&getOceanodeParameter(envGate));
            for(auto* p : ownParameters) removeParameter(p->getName());
            removeParameter(pan.getName());
            removeParameter(width.getName());
            removeInspectorParameter(panX.getName());
            removeInspectorParameter(noPanner.getName());
            removeInspectorParameter(tailsFollow.getName());
            removeInspectorParameter(maxVoices.getName());
            removeInspectorParameter(endDb.getName());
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
                // the note's gate is VoiceOut's: it feeds the instrument's
                case scVoiceEngine::Action::Release: sendToVoice(a.id, VoiceOut, "gate", 0.0f); break;
                case scVoiceEngine::Action::Steal: stealVoice(a.id); break;
            }
        }
    }

    // The shared synth that follows the instrument of every note
    std::string voiceOutDef(){
        if(noPanner.get()) return "OceanodeVoiceOutNone";
        return std::string(panX.get() ? "OceanodeVoiceOutX" : "OceanodeVoiceOutAz") + ofToString(std::max(1, numChannels.get()));
    }
    float floorNow(){ return std::pow(10.0f, endDb.get() / 20.0f); }

    static ofxOscMessage message(const std::string& address){
        ofxOscMessage m;
        m.setAddress(address);
        return m;
    }

    void startVoice(const scVoiceEngine::Action& a){
        bool started = false;
        const float now = ofGetElapsedTimef();
        const std::string defName = getSynthdefFilename();
        const std::string outDef = voiceOutDef();
        const bool playable = wantsVoices();
        const int channels = std::max(1, numChannels.get());
        std::vector<float> sent(controls.size(), 0.0f);
        for(auto& [server, st] : states){
            const int bus = outputBus(server);
            // no bus: the SynthDef's own default would be the hardware output
            if(!playable || !st.groupCreated || bus < 0 || !shouldRun(server) || outputs.empty()) continue;
            const int slot = takeSlot(st);
            if(slot < 0){
                if(now - lastPoolWarning > 1.0f){
                    lastPoolWarning = now;
                    ofLogWarning("scSynthdefVoices") << getParameterGroup().getName() << ": no bus left for a new voice, the note is dropped";
                }
                continue;
            }
            const int audioBus = st.audioPool->index + slot;
            const int gateBus = st.controlPool->index + slot;
            VoiceNodes voice;
            voice.group = new ofxSCGroup(server);
            voice.group->ensureNodeID();
            voice.instrument = ofxSCNode::id_base++;
            if(envelopeVoices) voice.envelope = ofxSCNode::id_base++;
            voice.out = ofxSCNode::id_base++;
            voice.slot = slot;
            voice.started = now;

            // One bundle: the gate feed counts on the instrument and its
            // VoiceOut starting in the same control block.
            ofxOscBundle bundle;
            // (the bus still holds the gate of the note that had it before)
            ofxOscMessage reset = message("/c_set");
            reset.addIntArg(gateBus);
            reset.addFloatArg(0.0f);
            bundle.addMessage(reset);

            ofxOscMessage group = message("/g_new");
            group.addIntArg(voice.group->nodeID);
            group.addIntArg(1);                       // tail: notes sum in start order
            group.addIntArg(st.group->nodeID);
            bundle.addMessage(group);

            ofxOscMessage instrument = message("/s_new");
            instrument.addStringArg(defName);
            instrument.addIntArg(voice.instrument);
            instrument.addIntArg(0);
            instrument.addIntArg(voice.group->nodeID);
            float rest = 0.0f;
            for(auto& c : controls){
                if(c->isGate) continue;
                sent[c->index] = valueFor(*c, a.lane);
                if(c->target != Instrument) continue;
                instrument.addStringArg(c->name);
                instrument.addFloatArg(sent[c->index]);
                if(c->name == restControl) rest = sent[c->index];
            }
            // A time in Beats is turned into seconds at this tempo
            // (OceanodeTime): the def's own default would be 120.
            if(tempoAware){
                instrument.addStringArg("tbpm");
                instrument.addFloatArg(std::max(1.0f, getFrameTransportState().current.bpm));
            }
            // its gate comes from the control bus, a block after it is made
            if(!envelopeVoices){
                instrument.addStringArg(gateControl->name);
                instrument.addFloatArg(0.0f);
            }
            // an audio input: what is patched to it (its first channel), or
            // silence. Its own default would be bus 0, the hardware output.
            {
                auto silent = silentBuses.find(server);
                auto patched = inputBuses.find(server);
                for(int i = 0; i < (int)inputs.size(); i++){
                    auto& input = inputs[i];
                    int inputBus = silent == silentBuses.end() ? -1 : silent->second;
                    if(patched != inputBuses.end()){
                        auto from = patched->second.find(i);
                        if(from != patched->second.end()) inputBus = from->second;
                    }
                    if(inputBus < 0) continue;
                    instrument.addStringArg(ofToLower(input.getName()));
                    instrument.addIntArg(inputBus);
                }
            }
            instrument.addStringArg(ofToLower(outputs[0].getName()));
            instrument.addIntArg(audioBus);
            bundle.addMessage(instrument);

            // What reads the gate bus: the instrument, or the envelope of one
            // that has no gate
            ofxOscMessage map = message("/n_map");
            if(envelopeVoices){
                ofxOscMessage envelope = message("/s_new");
                envelope.addStringArg("OceanodeVoiceEnv");
                envelope.addIntArg(voice.envelope);
                envelope.addIntArg(3);                // after the instrument
                envelope.addIntArg(voice.instrument);
                envelope.addStringArg("bus"); envelope.addIntArg(audioBus);
                envelope.addStringArg("gate"); envelope.addFloatArg(0.0f);
                for(auto& c : controls){
                    if(c->target != Envelope) continue;
                    envelope.addStringArg(c->name);
                    envelope.addFloatArg(sent[c->index]);
                }
                bundle.addMessage(envelope);
                map.addIntArg(voice.envelope);
                map.addStringArg("gate");
            }else{
                map.addIntArg(voice.instrument);
                map.addStringArg(gateControl->name);
            }
            map.addIntArg(gateBus);
            bundle.addMessage(map);

            ofxOscMessage out = message("/s_new");
            out.addStringArg(outDef);
            out.addIntArg(voice.out);
            out.addIntArg(1);                         // after the instrument
            out.addIntArg(voice.group->nodeID);
            auto arg = [&out](const char* name, float value){ out.addStringArg(name); out.addFloatArg(value); };
            out.addStringArg("in"); out.addIntArg(audioBus);
            out.addStringArg("voiceout"); out.addIntArg(bus);
            out.addStringArg("gatebus"); out.addIntArg(gateBus);
            arg("gate", a.level);
            arg("velocity", gateIsVelocity ? 1.0f : 0.0f);
            arg("floor", floorNow());
            arg("rest", rest);
            // where the note sits, for as long as it sounds
            arg("pan", panFor(a.lane));
            arg("width", widthFor(a.lane));
            arg("chan", (float)(a.lane % channels));
            bundle.addMessage(out);

            const bool wasLatency = server->getBLatency();
            voice.withLatency = wasLatency || now < st.groupReadyTime;
            if(voice.withLatency) server->setBLatency(true);
            // Held back by the latency, it goes as a flat timed bundle: a
            // plain sendBundle nests an immediate one, which scsynth runs on
            // arrival, before the node's group (timetagged) is there. A
            // timeline note (a scoped timetag) is sent flat by sendBundle.
            if(voice.withLatency && ofxSCServer::getScopedTimetag() == 0) server->sendBundleAt(bundle, ofxSCServer::timetagNow());
            else server->sendBundle(bundle);
            server->setBLatency(wasLatency);
            voice.group->markPending();
            st.voices[a.id] = voice;
            started = true;
        }
        if(started) sentValues[a.id] = std::move(sent);
        else engine.ended(a.id);   // Off, unwired, not compiled or no bus: there is no such note
    }

    // Straight to the node id, behind the note's own bundle when that one was
    // held back by the latency (a release must not overtake its note)
    void sendToVoice(uint64_t id, Target target, const std::string& control, float value){
        for(auto& [server, st] : states){
            auto voice = st.voices.find(id);
            if(voice == st.voices.end() || voice->second.group->hasEnded()) continue;
            ofxOscMessage m = message("/n_set");
            const int node = target == Instrument ? voice->second.instrument : target == Envelope ? voice->second.envelope : voice->second.out;
            if(node == 0) continue;
            m.addIntArg(node);
            m.addStringArg(control);
            m.addFloatArg(value);
            const bool wasLatency = server->getBLatency();
            if(voice->second.withLatency && !voice->second.group->isCreated()) server->setBLatency(true);
            server->sendMsg(m);
            server->setBLatency(wasLatency);
        }
    }

    void stealVoice(uint64_t id){
        sendToVoice(id, VoiceOut, "gate", kStealGate);
        const float now = ofGetElapsedTimef();
        for(auto& [server, st] : states){
            auto voice = st.voices.find(id);
            if(voice != st.voices.end()) voice->second.stolenAt = now;
        }
    }

    // A parameter changed: the voices that are sounding take their lane's value.
    // A note that was let go keeps its pitch: the lane's next note sets the pitch
    // before it starts, and the tail still ringing would slide to it. With
    // "Tails Follow" off (inspector) it keeps every value it had, as it keeps its
    // Pan: for a sound whose other controls tune it too (a membrane's tension).
    void forward(const Control& c){
        for(const auto& v : engine.voices()){
            if(v.stolen) continue;
            if(v.released && (c.isPitch || !tailsFollow.get())) continue;
            auto sent = sentValues.find(v.id);
            if(sent == sentValues.end()) continue;
            const float value = valueFor(c, v.lane);
            if(sent->second[c.index] == value) continue;
            sent->second[c.index] = value;
            sendToVoice(v.id, c.target, c.name, value);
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
            sendToVoice(v.id, VoiceOut, "pan", panFor(v.lane));
            sendToVoice(v.id, VoiceOut, "width", widthFor(v.lane));
        }
    }

    // The node's output bus changed: every VoiceOut in the group takes it. Its
    // control has a name of its own, "voiceout": a group-wide "out" would
    // point the instruments at the node's output instead of their own bus.
    void sendBusesToGroup(ofxSCServer* server, ServerState& st){
        const int bus = outputBus(server);
        if(!st.groupCreated || !st.group || bus < 0) return;
        ofxOscMessage m = message("/n_set");
        m.addIntArg(st.group->nodeID);
        m.addStringArg("voiceout");
        m.addIntArg(bus);
        server->sendMsg(m);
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
                const VoiceNodes& n = voice->second;
                // While a score is captured nothing comes back from the
                // server: a voice is kept, so its release still reaches it.
                // A stolen one is gone 20 ms after it was told to go.
                const bool capturing = server->isNRTCapturing() && server->isNRTCaptureOnly();
                const bool neverStarted = !capturing && !n.group->isCreated() && now - n.started > kVoiceStartTimeout;
                const bool stolenGone = n.stolenAt >= 0 && now - n.stolenAt > kStolenGone;
                if(!n.group->hasEnded() && !neverStarted && !stolenGone) alive = true;
            }
            if(!alive) over.push_back(v.id);
        }
        for(uint64_t id : over){
            for(auto& [server, st] : states){
                auto voice = st.voices.find(id);
                if(voice == st.voices.end()) continue;
                releaseSlot(st, voice->second.slot);
                delete voice->second.group;
                st.voices.erase(voice);
            }
            sentValues.erase(id);
            engine.ended(id);
        }
    }

    // The server's voices are gone with their group: drop what stood for them
    void forgetVoices(ServerState& st){
        for(auto& [id, voice] : st.voices) delete voice.group;
        st.voices.clear();
        std::fill(st.slotTaken.begin(), st.slotTaken.end(), false);
    }

    void freeVoiceState(ServerState& st, bool sendFree){
        if(sendFree && st.group && st.groupCreated) st.group->free();   // frees its notes with it
        forgetVoices(st);
        freePool(st);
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
    ofParameter<bool> noPanner;
    ofParameter<bool> tailsFollow;
    ofParameter<int> maxVoices;
    ofParameter<float> endDb;
    // From the SynthDef (OceanodeVoice.mark)
    bool gateIsVelocity = false;        // the gate's level is applied by VoiceOut, the instrument gets 0 / 1
    std::string restControl;            // the control whose value the instrument puts out when idle
    // A SynthDef with no gate that asked for an envelope (`envelope: true`):
    // the note's gate and envelope are the node's own parameters
    bool envelopeVoices = false;
    ofParameter<std::vector<float>> envGate, envAttack, envDecay, envSustain, envRelease;
    std::vector<ofParameter<std::vector<float>>*> ownParameters;
    std::map<ofxSCServer*, int> silentBuses;
    float lastPoolWarning = -10.0f;
    bool voiceParametersShown = false;

    std::vector<std::shared_ptr<Control>> controls;
    std::shared_ptr<Control> gateControl;

    scVoiceEngine engine;
    std::map<ofxSCServer*, ServerState> states;
    std::map<uint64_t, std::vector<float>> sentValues;   // voice id -> what each control was last sent
    bool replayGate = false;
};

#endif /* scSynthdefVoices_h */
