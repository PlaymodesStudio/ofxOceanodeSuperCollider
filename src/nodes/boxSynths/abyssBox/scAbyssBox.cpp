#include "../shared/scDroneMode.h"
#include "scBoxWindow.h"
#include "../../../audio/scFxRouting.h"
#include "scAbyssBox.h"
#include "../shared/scGlobalPitch.h"
#include "scAbyssBoxData.h"
#include "../../../ui/scTypedValue.h"

#include "../../../audio/scSynthControlBatch.h"
#include "../shared/scSynthdefIndex.h"
#include "../../../ofxOceanodeSuperColliderConfig.h"
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace {
namespace pal {
const ImU32 canvas     = IM_COL32( 11,  12,  14, 255);
const ImU32 border     = IM_COL32( 46,  50,  58, 255);
const ImU32 header     = IM_COL32( 30,  32,  38, 255);
const ImU32 headerText = IM_COL32(205, 205, 215, 255);
const ImU32 textDim    = IM_COL32(150, 150, 160, 255);
const ImU32 accent     = IM_COL32(150, 165, 255, 255);   // periwinkle
}
float zoom() { return ofxOceanodeShared::getZoomLevel(); }
float gapW() { return 12.0f * zoom(); }
float colW(float w, int n) { return std::max(1.0f, (w - gapW() * (n - 1)) / n); }
void nextCol() { ImGui::EndGroup(); ImGui::SameLine(0, gapW()); ImGui::BeginGroup(); }
bool liveBus(ofxSCServer* s, ofxSCBus* b, bool audio) {
    if(!s || !b || b->index < 0) return false;
    auto& buses = audio ? s->audioBusses : s->controlBusses;
    return b->index < int(buses.size()) && buses[b->index] == b;
}
void dropBus(ofxSCServer* s, ofxSCBus*& b, bool audio) {
    if(liveBus(s, b, audio)) b->free();
    delete b; b = nullptr;
}
float first(const std::vector<float>& v, int i, float fallback) {
    return v.empty() ? fallback : v[i % v.size()];
}
ofJson blend(const ofJson& a, const ofJson& b, float t, bool sw, bool discrete) {
    if(!discrete && a.is_number() && b.is_number()) return ofLerp(a.get<float>(), b.get<float>(), t);
    if(!discrete && a.is_array() && b.is_array() && !a.empty() && !b.empty()) {
        ofJson out = ofJson::array();
        for(size_t i = 0; i < std::max(a.size(), b.size()); ++i) out.push_back(blend(a[i % a.size()], b[i % b.size()], t, sw, false));
        return out;
    }
    return sw ? b : a;
}
}

scAbyssBox::scAbyssBox(std::vector<serverManager*> s) : scNode("abyssBox"), servers(std::move(s)) {
    description = "ABYSS, the experimental noise synth for the M-VAVE FM-1: three cross-modulating "
                  "oscillators (FM, cross mod, ring, sync, chaos), a sub, six noises, a saturating "
                  "resonant filter, six drives and two feedback delays, with its 21 factory sounds. "
                  "LFOs, envelopes and routing are the Boxes' shared ones. Pulse plays the voices by itself. "
                  "Right-click controls to publish or automate.";
}
scAbyssBox::~scAbyssBox() {
    scGlobalPitch::unfollow(this);
    scheduled.disable();
    listeners.unsubscribeAll();
    for(auto& [s, st] : states) release(s, st);
}

template<class T> void scAbyssBox::reg(ofParameter<T>& p, std::function<void()> send) {
    Control c;
    c.key = p.getEscapedName(); c.param = &p;
    c.discrete = std::is_same_v<T, bool> || std::is_same_v<T, int>;
    c.add = [this, &p]() { return addParameter(p); };
    c.save = [&p]() { return ofJson(p.get()); };
    c.load = [&p](const ofJson& j) { try { p.set(j.get<T>()); } catch(const std::exception&) {} };
    controls.push_back(std::move(c));
    listeners.push(p.newListener([this, &p, send](T&) { snaps.morph.edited(p); if(!restoring) send(); }));
}
void scAbyssBox::setup() {
    addOnToggle();   // On switch in the node bar (scNode.h)
    scGlobalPitch::follow(this, true, [this](){
        for(auto& [s, st] : states) for(int i = 0; i < st.builtVoices; ++i) if(auto* v = st.voices[i]) v->set("gtrbus", scGlobalPitch::bus(this, s));
    });
    timeline.setup(this, [this](const std::string& k){ publish(k); }, [this](const std::string& k){ unpublish(k); }, [this](){ return publishedKeys; });
    addParameter(show.set("Show", false));
    addParameter(voices.set("Voices", 4, 1, 16));
    addParameter(channels.set("Channels", 2, 1, 16));
    // Gate (levels: a gate rising to 0.2 plays at 0.2), Pitch: Oceanode values or audio cables
    gateIn.attach(addParameter(gate.set("Gate", {0.0f}, {0.0f}, {1.0f})), availableInputs, [this](){ refreshOutputs(); });
    pitchIn.attach(addParameter(pitch.set("Pitch", {60.0f}, {0.0f}, {127.0f})), availableInputs, [this](){ refreshOutputs(); });
    addParameter(master.set("Master", 1.0f, 0.0f, 1.0f));
    addParameter(resetLFOs.set("Reset"));
    addOutput("Out");

    // Pulse: the automatic gates
    drone.set("Drone", false);
    reg(drone,[this](){for(auto& [s,st]:states)sendNotes(s,st,NoteRouting);});
    pulseEnabled.set("Pulse", false);
    reg(pulseEnabled,[this](){sendAll();});

    {
        scPulseGate::Host ph;
        ph.regF=[this](ofParameter<float>& p,std::function<void()> f){reg(p,f);};
        ph.regI=[this](ofParameter<int>& p,std::function<void()> f){reg(p,f);};
        ph.regB=[this](ofParameter<bool>& p,std::function<void()> f){reg(p,f);};
        ph.sendAll=[this](){sendAll();};
        ph.bpm=[this](){return bpm;};
        ph.voices=[this](){return voices.get();};
        ph.section=[this](const char* t,float w,const char*){sectionHeader(t,w);};
        ph.slider=[this](ofParameter<float>& p,const char* l,float w,const char* f,bool log){slider(p,l,w,f,log);};
        ph.toggle=[this](ofParameter<bool>& p,const char* l){toggle(p,l);};
        ph.mark=[this](const std::string& k){mark(k);};
        ph.menu=[this](const std::string& k){menu(k);};
        ph.labelW=&labelW;
        pulse.setup(ph);
    }
    scheduled.add(gateIn.handle, gate); scheduled.add(pitchIn.handle, pitch);
    scheduled.enable(this, [this](){ for(auto& [s, st] : states) if(st.created) return true; return false; });
    for(auto* p : {&gate, &pitch}) {
        listeners.push(p->newListener([this,p](std::vector<float>& v) {
            // the timeline's frame set of a value it already sent timetagged: nothing to do
            if(scScheduling::isBackendSendSuppressed()) return;
            for(auto& [s, st] : states) sendNotes(s, st, p == &gate ? NoteGate : NotePitch);
        }));
    }
    listeners.push(voices.newListener([this](int&) { structureDirty = true; }));
    listeners.push(channels.newListener([this](int&) { structureDirty = true; }));
    listeners.push(master.newListener([this](float&) { if(!restoring) sendAll(); }));
    listeners.push(resetLFOs.newListener([this]() { mod.resetLfos(); pulse.restart=true; }));

    for(const auto& item : ofJson::parse(abyssBoxData::controls)) {
        auto c = std::make_unique<SoundControl>();
        c->p.set(item["name"].get<std::string>(), item["def"].get<float>(), item["min"].get<float>(), item["max"].get<float>());
        c->sc = item["sc"].get<std::string>(); c->group = item["group"].get<std::string>();
        c->help=item.value("description",std::string());
        c->discrete = item["mode"] == "switch";
        reg(c->p, [this](){ sendAll(); });
        controls.back().discrete = c->discrete;
        if(item.contains("options")) dropdowns.set(c->p.getEscapedName(), item["options"].get<std::vector<std::string>>());
        sound.push_back(std::move(c));
    }
        placement.set("Placement",1,0,3); reg(placement,[this](){sendAll();});
    speakerLayout.set("Speaker Layout",1,0,1); reg(speakerLayout,[this](){sendAll();});
    spreadWidth.set("Spread",1,0,1); reg(spreadWidth,[this](){sendAll();});
    spreadCenter.set("Spread Center",0,-1,1); reg(spreadCenter,[this](){sendAll();});
    panP.set("Pan",{0.5f},{0.0f},{1.0f}); reg(panP,[this](){sendAll();});
    dropdowns.set(placement.getEscapedName(),{"Random","Spread","Channels","Manual"});
    dropdowns.set(speakerLayout.getEscapedName(),{"Ring","Line"});
    // ── Effects (MixerPro's inserts) ─────────────────────────────────────────
    auto toStages = [this]() { sendAll(); };
    eqOn.set("EQ On", false);                 reg(eqOn, toStages);
    {
        const char* names[5] = {"Low", "Lo Mid", "Mid", "Hi Mid", "High"};
        const float freqs[5] = {80, 250, 1000, 4000, 12000};
        for(int b = 0; b < 5; b++){
            const bool shelf = scEQEditor::isShelf(b);
            eqGain[b].set(std::string("EQ ") + names[b], 0.0f, -24.0f, 24.0f);
            eqFreq[b].set(std::string("EQ ") + names[b] + " Freq", freqs[b], 20.0f, 20000.0f);
            eqShape[b].set(std::string("EQ ") + names[b] + (shelf ? " Slope" : " Q"), 1.0f, 0.1f, shelf ? 4.0f : 20.0f);
            for(auto* p : {&eqGain[b], &eqFreq[b], &eqShape[b]}) reg(*p, [this]() { sendStageAll(StEq); });
        }
    }
    // ABYSS's DRIVE (always in its path: on by default) runs in each voice; its two delays are a stage
    driveOn.set("Drive On", true);            reg(driveOn, toStages);
    driveType.set("Drive Type", 0, 0, 5);     reg(driveType, [this]() { sendAll(); });
    dropdowns.set(driveType.getEscapedName(), {"Soft", "Hard", "Fold", "Fuzz", "Crush", "Decimate"});
    driveAmount.set("Drive", 0.0f, 0.0f, 1.0f);
    driveTone.set("Drive Tone", 10200.0f, 400.0f, 18000.0f);
    driveMix.set("Drive Mix", 1.0f, 0.0f, 1.0f);
    for(auto* p : {&driveAmount, &driveTone, &driveMix}) reg(*p, [this]() { sendAll(); });
    delaysOn.set("Delays On", false);         reg(delaysOn, toStages);
    delaysMix.set("Delays Mix", 0.3f, 0.0f, 1.0f);
    delayRouting.set("Delay Routing", 0, 0, 1); reg(delayRouting, [this]() { sendStageAll(StDelays); });
    dropdowns.set(delayRouting.getEscapedName(), {"Series", "Parallel"});
    delayXfb.set("Delay Cross Feedback", 0.0f, 0.0f, 1.0f);
    delayTone.set("Delay Tone", 3900.0f, 400.0f, 18000.0f);
    for(int k = 0; k < 2; k++){
        const std::string L = "Delay " + ofToString(k + 1) + " ";
        delayTime[k].set(L + "Time", k ? 0.38f : 0.21f, 0.02f, 1.4f);
        delayFb[k].set(L + "Feedback", 0.35f, 0.0f, 1.1f);
        delayWobble[k].set(L + "Wobble", 0.1f, 0.0f, 1.0f);
        delayPan[k].set(L + "Pan", k ? 0.5f : -0.5f, -1.0f, 1.0f);
        for(auto* p : {&delayTime[k], &delayFb[k], &delayWobble[k], &delayPan[k]}) reg(*p, [this]() { sendStageAll(StDelays); });
    }
    for(auto* p : {&delaysMix, &delayXfb, &delayTone}) reg(*p, [this]() { sendStageAll(StDelays); });
    rvbOn.set("Reverb On", false);            reg(rvbOn, toStages);
    // ABYSS's reverb: Size is its decay (0.8 .. 60 s; all the way up it freezes)
    rvbMix.set("Reverb Mix", 0.3f, 0.0f, 1.0f);
    rvbSize.set("Reverb Size", 0.6f, 0.0f, 1.0f);
    rvbTone.set("Reverb Tone", 0.55f, 0.0f, 1.0f);
    rvbMod.set("Reverb Mod", 0.3f, 0.0f, 1.0f);
    rvbShimmer.set("Reverb Shimmer", 0.0f, 0.0f, 1.0f);
    for(auto* p : {&rvbMix, &rvbSize, &rvbTone, &rvbMod, &rvbShimmer}) reg(*p, [this]() { sendStageAll(StRvb); });

    snaps.setupParameters();
    for(auto* p : {&snaps.snapshotP, &snaps.morphAP, &snaps.morphBP, &snaps.morphCurveP, &snaps.morphSwitchP}) reg(*p, [](){});
    for(auto* p : {&snaps.morphP, &snaps.morphTimeP}) reg(*p, [](){});
    for(auto* p : {&snaps.morphBeatsP, &snaps.morphGlideP}) reg(*p, [](){});
    scModulation::Host h;
    h.node = this;
    h.voiceParamsChanged = [this](){ if(!restoring) sendAll(); };
    h.regF = [this](ofParameter<float>& p, std::function<void()> f){ reg(p, f); };
    h.regI = [this](ofParameter<int>& p, std::function<void()> f){ reg(p, f); };
    h.regB = [this](ofParameter<bool>& p, std::function<void()> f){ reg(p, f); };
    h.regV = [this](ofParameter<std::vector<float>>& p, std::function<void()> f){ reg(p, f); };
    h.control = [this](const std::string& k) -> ofAbstractParameter* { for(auto& c : controls) if(c.key == k && !scSnapshots::isOwnKey(k)) return c.param; return nullptr; };
    h.publishMenu = [this](const std::string& k){ menu(k); };
    h.publishedUnderline = [this](const std::string& k){ mark(k); };
    h.unpublish = [this](const std::string& k){ unpublish(k); };
    h.publishedKeys = [this]() -> const std::vector<std::string>& { return publishedKeys; };
    h.voices = [this](){ return voices.get(); };
    mod.unifiedLfoModels = true; // Same shared LFO models and editor as PolyComb.
    mod.defaultEnvSustain = 0.8f;
    // amount 1: the control's whole span (Pitch: 48 st); the last field, older saves' range
    // amount 1: the control's whole span (pitches: 48 st)
    mod.setup(h, {{"Pitch",48,"st"}, {"Osc 2 Pitch",48,"st"}, {"Cutoff",abyssBoxData::cutoffHigh-abyssBoxData::cutoffLow,"st"},
        {"Resonance",1,""}, {"FM",1,""}, {"Cross Mod",1,""}, {"Chaos",1,""}, {"Noise",1,""}, {"Level",1,""},
        {"Amp",1,""}, {"Pan",1,""}}, true, true, true);
    for(int i=1;i<=scModulation::MAX_LFOS;++i)
        dropdowns.set("LFO"+ofToString(i)+"_Model", {"Off", "Classic", "Noise", "Random"});
    // Env 1 -> Amp is the VCA, as ABYSS's envelope
    mod.lfoCount = mod.extCount = 0; mod.envCount = 1;
    mod.matrix[scModulation::SRC_ENV * NUM_TARGETS + Amp] = 1.0f;
    const std::map<std::string,int> targets={{"tune1",Pitch},{"tune2",Osc2},{"cutoff",Cutoff},{"res",Res},
        {"fm",Fm},{"xmod",XMod},{"chaos",Chaos},{"noise",Noise}};
    for(const auto& c:sound) {auto it=targets.find(c->sc);if(it!=targets.end()) mod.targetOfKey[c->p.getEscapedName()]=it->second;}
    mod.targetOfKey[panP.getEscapedName()]=Pan;
    mod.changed = [this](){ if(!restoring) sendAll(); };
    for(const auto& c : sound) if(!c->discrete) mod.addVoiceParam(c->p);
    initial = capture();
    scSnapshots::Host sh;
    sh.folder = "AbyssBox"; sh.title = "AbyssBox";
    sh.capture = [this](){ return capture(); };
    sh.apply = [this](const ofJson& a, const ofJson& b, float t, bool sw){ apply(a,b,t,sw); };
    sh.factory = [this](){ return factory(); };
    sh.bpm = [this](){ return bpm; };
    sh.paramMenu = [this](const std::string& k){ mark(k); menu(k); };
    for(auto* p : {&driveOn, &delaysOn, &eqOn, &rvbOn}) snaps.morph.bypass(*p);
    ampMorph.setupVca(snaps.morph,[this](const ofJson& j){return mod.envRoutes(j,"abyssMod",Amp);});
    sh.morphChanged = [this, toStages]() { sendAll(); toStages(); };
    sh.morphBlocked = [this](const std::string& k) {
        auto it = published.find(k); return it != published.end() && it->second->hasInConnection();
    };
    snaps.morph.mode(driveType, 6); snaps.morph.mode(delayRouting, 2);
    snaps.morph.mode(placement,4);snaps.morph.mode(speakerLayout,2);
    snaps.setup(sh);
    requireSynthdefs();
}

// A voice silent with its gate down pauses itself (\pauser 1, abyssBox.scd),
// and the gate of its next note resumes it in the same packet. Not where a
// gate opens out of the node's sight (a gate cable, Pulse), nor droning.
bool scAbyssBox::canPause(ofxSCServer* server, State&) {
    return gateIn.bus(server) < 0 && pulse.bus(server) < 0 && !droning();
}
void scAbyssBox::syncPause(ofxSCServer* server, State& st) {
    const float p = canPause(server, st) ? 1.0f : 0.0f;
    if(p == st.pauser) return;
    st.pauser = p;
    for(int i=0;i<st.builtVoices;++i) if(auto* v=st.voices[i]) {
        v->set("pauser", p);
        if(p == 0 && v->isCreated()) v->run(true);
    }
}
void scAbyssBox::sendNotes(ofxSCServer* server, State& st, unsigned fields) {
    if(!st.gate) return;
    syncPause(server, st);
    auto now = scheduled.inEffectNow();   // not a scheduled send: the notes as they stand now
    const int n = st.builtVoices;
    // A pitch event must never resend Gate, nor a gate event resend Pitch.
    // Sound automation uses a separate path and cannot overwrite either one.
    // Bundle a polyphonic pitch update into one packet with one timetag.
    bool ready = st.gate->isCreated();
    for(int i=0;i<n;++i) ready = ready && st.voices[i] && st.voices[i]->isCreated();
    if(ready && !(fields & NoteRouting) && pulse.bus(server)<0) {
        ofxOscBundle bundle;
        if(fields & NotePitch) for(int i=0;i<n;++i) {
            ofxOscMessage message;
            message.setAddress("/n_set"); message.addIntArg(st.voices[i]->nodeID);
            message.addStringArg("pitch"); message.addFloatArg(first(pitch.get(),i,60));
            bundle.addMessage(message);
        }
        if(fields & NoteGate) {
            if(st.pauser > 0) for(int i=0;i<n;++i) if(first(gate.get(),i,0) > 0) {
                ofxOscMessage run;
                run.setAddress("/n_run"); run.addIntArg(st.voices[i]->nodeID); run.addIntArg(1);
                bundle.addMessage(run);
            }
            ofxOscMessage message;
            message.setAddress("/n_setn"); message.addIntArg(st.gate->nodeID);
            message.addStringArg("gate"); message.addIntArg(n);
            for(int i=0;i<n;++i) message.addFloatArg(first(gate.get(),i,0));
            bundle.addMessage(message);
        }
        server->sendBundle(bundle);
        return;
    }

    auto vec = [&](const char* name, const std::vector<float>& v, float fallback) {
        std::vector<float> out(n); for(int i=0;i<n;++i) out[i] = first(v,i,fallback);
        st.gate->set(name,out);
    };
    // Pulse: the gate synth takes the generator's gates, Gate (Follow Gate) holds its voices
    const int pbus=pulse.bus(server);
    if(fields & NoteGate) {
        vec("gate",pbus>=0 ? std::vector<float>{0.0f} : gate.get(),0);
        if(st.pauser > 0) for(int i=0;i<n;++i)
            if(first(gate.get(),i,0) > 0 && st.voices[i] && st.voices[i]->isCreated()) st.voices[i]->run(true);
    }
    if(fields & NoteRouting) {
        vec("velocity",{1.0f},1); // Gate carries note velocity.
        st.gate->set("out", st.gates->index);
        st.gate->set("vel", mod.sourceBus(server,scModulation::SRC_VEL));
        st.gate->set("rnd", mod.sourceBus(server,scModulation::SRC_RND));
        st.droneSent=droning() ? 1 : 0;
        st.gate->set("drone",float(st.droneSent));
        st.gate->set("vel_sel",0.0f);
        const int gateBus = pbus>=0 ? pbus : gateIn.bus(server);
        st.gate->set("gate_sel",gateBus >= 0 ? 1.0f : 0.0f);
        if(gateBus>=0) st.gate->mapan("gate_ar",gateBus,n);
    }
    if(fields & (NoteGate|NoteRouting)) pulse.enable(server,gate.get(),n,gateIn.bus(server));
    const int bus = pitchIn.bus(server);
    for(int i=0;i<n;++i) if(auto* v=st.voices[i]) {
        if(fields & NotePitch) v->set("pitch", first(pitch.get(),i,60));
        if(fields & NoteRouting) {
            v->set("pitch_sel",bus>=0 ? 1.0f : 0.0f);
            v->set("gtrbus", scGlobalPitch::bus(this, server));
            if(bus>=0) v->mapan("pitch_ar",bus+i,1);
        }
    }
}
void scAbyssBox::sendSound(ofxSCServer* server, State& st) {
    if(!st.created) return;
    static const char* names[NUM_TARGETS] = {"mpitch","mosc2","mcut","mres","mfm","mxmod","mchaos","mnoise","mlevel","mamp","mpan"};
    const float vcaW = ampMorph.vcaAmount(liveVca());
    const float clock=ofGetElapsedTimef();
    for(int i=0;i<st.builtVoices;++i) if(auto* v=st.voices[i]) {
        scSynthControlBatch updates(v,server);
        bool changed=false;
        auto set = [&](const std::string& name,float value) {
            auto& sent=st.sent[i];auto it=sent.find(name);
            if(it!=sent.end()&&it->second==value) return;
            sent[name]=value;updates.set(name,value);changed=true;
        };
        for(const auto& c : sound) set(c->sc, c->discrete ? c->p.get() : mod.voiceValue(c->p,i));
        set("gatebus",st.gates->index+i);
        set("out",st.audio->index+i);
        set("voice",i);
        set("master",master.get());
        set("drive_on",snaps.morph.activation(driveOn));
        set("dtype",(float)ofClamp(driveType.get(),0,5));
        set("drive",ofClamp(driveAmount.get(),0.0f,1.0f));
        set("dtone",ofClamp(driveTone.get(),400.0f,18000.0f));
        set("dmix",ofClamp(driveMix.get(),0.0f,1.0f));
        // ABYSS's output clipper sits after its drive, delays and reverb: in the voice unless one of those runs
        set("clip",stageOn(StDelays) > 0 || stageOn(StRvb) > 0 ? 0.0f : 1.0f);
        set("vca", vcaW);
        set("vis",st.vis->index);
        for(int t=0;t<NUM_TARGETS-1;++t) set(names[t],mod.targetBus(server,t)+i);
        // A control changed: a voice paused in silence runs until its lags
        // settle (\wake holds it 0.2 s), as if it had never paused
        bool resume=false;
        if(changed && st.pauser > 0 && v->isCreated()) {
            updates.set("wake",1.0f);
            resume=st.wokeAt[i] <= 0 || clock-st.wokeAt[i] > 0.15f;
            st.wokeAt[i]=clock;
        }
        updates.send();
        if(resume) v->run(true);
    }
    if(st.spread) {
        scSynthControlBatch spread(st.spread,server,&st.spreadSent);
        spread.set("in",st.audio->index);
        spread.set("voices",st.builtVoices);
        auto pans=panPositions();
        pans.resize(16,0.5f);
        spread.set("pan",pans); spread.set("mpan",mod.targetBus(server,Pan));
        spread.set("line",snaps.morph.weights(speakerLayout)[1]);
        spread.set("vispan",st.vis->index+VIS_PAN);
        // Spreader telemetry has its own space after the voice meters.
        spread.set("vis",st.vis->index+96);
        spread.send();
    }
    updateStages(server,st);
}
void scAbyssBox::sendAll() { soundDirty = true; }
void scAbyssBox::flushSound() {
    if(!soundDirty){
        if(!stagesDirty) return;
        stagesDirty = false;
        for(auto& [s,st] : states) if(st.created) updateStages(s,st);
        return;
    }
    soundDirty = stagesDirty = false;
    {
        auto now = scheduled.inEffectNow();
        for(auto& [s,st] : states) {
            sendSound(s,st);
            pulse.enable(s,gate.get(),st.builtVoices,gateIn.bus(s));
        }
    }
    pulse.sendAll();
}
void scAbyssBox::buildSynth(ofxSCServer* server) {
    if(!server) return;
    auto& st=states[server]; release(server,st); st.root=new ofxSCGroup(server);
}
void scAbyssBox::createSynth(ofxSCServer* server) {
    auto it=states.find(server); if(it==states.end() || !it->second.root) return;
    auto& st=it->second;
    if(placeBefore>=0) st.root->create(2,placeBefore); else st.root->create(0,1);
    for(auto*& g:st.groups) { g=new ofxSCGroup(server); g->create(1,st.root->nodeID); }
    st.gates=new ofxSCBus(RATE_AUDIO,16,server); st.audio=new ofxSCBus(RATE_AUDIO,16,server);
    st.vis=new ofxSCBus(RATE_CONTROL,VIS_SIZE,server);
    if(!liveBus(server,st.gates,true)||!liveBus(server,st.audio,true)||!liveBus(server,st.vis,false)) { release(server,st); return; }
    st.builtVoices=voices.get(); st.builtChannels=channels.get(); st.created=true;
    mod.create(server,st.groups[SlSrc]->nodeID,st.groups[SlRoute]->nodeID,st.gates->index);
    if(pulsing()) pulse.start(server,st.groups[SlGate]->nodeID,st.vis->index+VIS_PULSE,st.builtVoices);
    st.gate=new ofxSCSynth("ModGate"+ofToString(st.builtVoices),server);
    for(int i=0;i<st.builtVoices;++i) st.voices[i]=new ofxSCSynth("AbyssBoxVoice",server);
    st.spread=new ofxSCSynth("AbyssBoxSpread"+ofToString(st.builtChannels),server);
    sendNotes(server,st); sendSound(server,st);
    st.gate->createAndRun(1,st.groups[SlGate]->nodeID,true);
    for(int i=0;i<st.builtVoices;++i) st.voices[i]->createAndRun(1,st.groups[SlVoice]->nodeID,true);
    st.spread->createAndRun(1,st.groups[SlSpread]->nodeID,true);
    routeChain(st);
    if(!runsOn(server)) st.root->run(false);
}
void scAbyssBox::release(ofxSCServer* server, State& st) {
    if(st.created && st.root) st.root->free();
    if(st.created) mod.free(server,false);
    for(auto& f:st.fx) { delete f.synth; f.synth=nullptr; dropBus(server,f.in,true); f.running=false; f.offAt=-1; f.sent.clear(); }
    delete st.gate; st.gate=nullptr; delete st.spread; st.spread=nullptr; st.spreadSent.clear();
    pulse.release(server);
    for(auto*& v:st.voices) { delete v; v=nullptr; }
    for(auto& cache:st.sent) cache.clear();
    for(auto*& g:st.groups) { delete g; g=nullptr; }
    delete st.root; st.root=nullptr; st.created=false;st.droneSent=-1;
    st.pauser=-1; st.wokeAt.fill(0);
    dropBus(server,st.gates,true); dropBus(server,st.audio,true); dropBus(server,st.vis,false);
}
void scAbyssBox::free(ofxSCServer* s) { auto it=states.find(s); if(it!=states.end()) { release(s,it->second); it->second.out=-1; } }
// A new voice / speaker count: everything again, but in the old root's place.
// The graph is not recomputed (same topology), so a root at the head of the
// default group would run before the nodes feeding Gate/Pitch by
// cable, read silent buses and stay quiet until a reconnection.
void scAbyssBox::rebuild() {
    structureDirty=false; mod.voicesChanged();
    for(auto& [s,st]:states) if(st.created) {
        const bool wasLatency=s->getBLatency(); s->setBLatency(true);
        ofxSCGroup* old=st.root; st.root=nullptr;
        release(s,st);                  // the old synths go with their root below
        st.root=new ofxSCGroup(s);
        placeBefore=old->nodeID; createSynth(s); placeBefore=-1;
        old->free(); delete old;
        s->setBLatency(wasLatency);
    }
    refreshOutputs();
}
void scAbyssBox::moveSynthBefore(ofxSCServer* s,int id) { auto it=states.find(s); if(it!=states.end()&&it->second.created) it->second.root->moveBefore(id); }
int scAbyssBox::getLastSynthID(ofxSCServer* s) { auto it=states.find(s); return it!=states.end()&&it->second.created ? it->second.root->nodeID : -1; }
void scAbyssBox::setOutputBus(ofxSCServer* s,int,int bus) { auto& st=states[s]; st.out=bus; if(st.created) routeChain(st); }
int scAbyssBox::getOutputBusIndex(ofxSCServer* s,int) { auto it=states.find(s); return it==states.end() ? -1 : it->second.out; }
void scAbyssBox::setInputBus(ofxSCServer* s,scNode* node,int bus) { auto& st=states[s]; if(gateIn.take(s,node,bus)|pitchIn.take(s,node,bus)) sendNotes(s,st); }
void scAbyssBox::resetInputBusses(ofxSCServer* s,int) { gateIn.reset(s);pitchIn.reset(s);sendNotes(s,states[s]); }
void scAbyssBox::activate() { for(auto& [s,st]:states) if(st.created) st.root->run(runsOn(s)); }
void scAbyssBox::deactivate() { for(auto& [s,st]:states) if(st.created) st.root->run(false); }
// Tempo: only what follows it (the Pulse rate), not the whole sound frame
void scAbyssBox::setBpm(float v) {
    const float b=std::max(1.0f,v);
    if(b==bpm) return;
    bpm=b; mod.setBpm(bpm);
    if(pulse.sync.get()) pulse.sendAll();
}
void scAbyssBox::resendParametersForNRT() {
    for(auto& [s,st]:states) {
        for(auto& cache:st.sent)cache.clear();
        st.spreadSent.clear();
        for(auto& f:st.fx)f.sent.clear();
        st.pauser=-1;sendNotes(s,st);
    }
    mod.resend();sendAll();flushSound();
}
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
bool scAbyssBox::getTimelineInstrument(ofxOceanodeTimelineInstrument& out) {
    if(!gateIn.handle || !pitchIn.handle) return false;
    out.gate=gateIn.handle.get();out.pitch=pitchIn.handle.get();out.velocity=nullptr;out.voices=voices.get();
    return true;
}
#endif

bool scAbyssBox::connected(const std::string& k) const {
    auto it=published.find(k);return it!=published.end() && (it->second->hasInConnection()||it->second->hasOutConnections());
}
void scAbyssBox::publish(const std::string& k) {
    if(published.count(k)||getParameterGroup().contains(k)) return;
    auto it=std::find_if(controls.begin(),controls.end(),[&](const Control& c){return c.key==k;});if(it==controls.end()) return;
    if(!separator){addSeparator("Published",ofColor(200));separator=true;}
    published[k]=it->add();dropdowns.apply(k,published[k]);publishedKeys.push_back(k);parameterGroupChanged.notify(this);
}
void scAbyssBox::unpublish(const std::string& k) {
    auto it=published.find(k);if(it==published.end()||connected(k)) return;
    removeParameter(it->second->getName());published.erase(it);
    publishedKeys.erase(std::remove(publishedKeys.begin(),publishedKeys.end(),k),publishedKeys.end());
    if(published.empty()&&separator){removeSeparator("Published");separator=false;}
    parameterGroupChanged.notify(this);
}
void scAbyssBox::mark(const std::string& k) {
    timeline.mark(k);
    if(published.count(k)&&!timeline.isHidden(k)) {
        auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x,b.y),b,IM_COL32(106,212,196,255),2);
    }
}
void scAbyssBox::menu(const std::string& k) {
    if(!ImGui::BeginPopupContextItem(("##abyss"+k).c_str())) return;
    auto it=std::find_if(controls.begin(),controls.end(),[&](const Control& c){return c.key==k;});
    if(it!=controls.end()) scTyped::jsonField(k,it->save,it->load);
    if(timeline.isHidden(k)){if(ImGui::MenuItem("Publish to Node GUI")) timeline.reveal(k);}
    else if(published.count(k)){
        if(connected(k)) ImGui::TextDisabled("Disconnect it to unpublish");
        else if(ImGui::MenuItem("Unpublish from Node")) timeline.unpublish(k);
    }else if(ImGui::MenuItem("Publish to Node GUI")) publish(k);
    timeline.menuItems(k);mod.modulateMenu(k);ImGui::EndPopup();
}
ofJson scAbyssBox::capture() const {
    ofJson j=ofJson::object();
    for(const auto& c:controls) if(!scSnapshots::isOwnKey(c.key)) j[c.key]=c.save();
    mod.patchBases(j);mod.save(j,"abyssMod");return j;
}
void scAbyssBox::apply(const ofJson& aSaved, const ofJson& bSaved,float t,bool sw) {
    const auto a = scDroneMode::migrated(aSaved, true), b = scDroneMode::migrated(bSaved, true);
    restoring=true;
    for(const auto& c:controls) if(!scSnapshots::isOwnKey(c.key)&&!(published.count(c.key)&&published.at(c.key)->hasInConnection())) {
        auto value = [&](const ofJson& state) -> ofJson {
            if(state.contains(c.key)) return state[c.key];
            return initial[c.key];
        };
        c.load(blend(value(a),value(b),t,sw,c.discrete));
    }
    mod.loadMorph(a,b,t,sw,"abyssMod",[this](const std::string& key){
        auto it=published.find(key);return it!=published.end() && it->second->hasInConnection();
    });
    mod.afterLoad();
    mod.refresh();
    restoring=false;ampMorph.markApplied(liveVca());sendAll();
}
std::vector<ofJson> scAbyssBox::factory() const {
    std::vector<ofJson> out;
    for(const auto& preset:ofJson::parse(abyssBoxData::factory)) {
        ofJson j=initial;j["name"]=preset["name"];
        for(const auto& c:sound) if(preset["values"].contains(c->p.getName())) j[c->p.getEscapedName()]=preset["values"][c->p.getName()];
        if(preset.contains("extras")) for(auto it=preset["extras"].begin();it!=preset["extras"].end();++it) j[it.key()]=it.value();
        out.push_back(j);
    }
    return out;
}
void scAbyssBox::presetSave(ofJson& j) {
    mod.saveLfoOutputs(j);
    j["abyssBox"]=capture();
    // Snapshot controls belong in a patch, but never inside a sound snapshot.
    for(const auto& c:controls) if(scSnapshots::isOwnKey(c.key)) j["abyssBox"][c.key]=c.save();
    j["abyssBoxPublished"]=publishedKeys;timeline.save(j,"abyssBoxTimeline");

}
void scAbyssBox::loadBeforeConnections(ofJson& j) {
    scDroneMode::migrate(j, true);
    mod.loadLfoOutputs(j);
    std::vector<std::string> wanted;
    if(j.contains("abyssBoxPublished")&&j["abyssBoxPublished"].is_array()) for(const auto& k:j["abyssBoxPublished"]) if(k.is_string()) wanted.push_back(k.get<std::string>());
    const auto old=publishedKeys;for(const auto& k:old) if(std::find(wanted.begin(),wanted.end(),k)==wanted.end()) unpublish(k);
    for(const auto& k:wanted) publish(k);timeline.load(j,"abyssBoxTimeline");
}
void scAbyssBox::presetRecallAfterSettingParameters(ofJson& j) {
    scDroneMode::migrate(j, true);
    if(!j.contains(drone.getEscapedName())) drone = false;
    if(!j.contains(pulseEnabled.getEscapedName())) pulseEnabled = false;
    if(!j.contains("abyssBox")) return;
    auto state=j["abyssBox"];
    apply(state,state,1,true);
    restoring=true;for(const auto& c:controls) if(scSnapshots::isOwnKey(c.key)&&state.contains(c.key)) c.load(state[c.key]);restoring=false;
}
// ── MacroMixer: a saved sound blends on the running voices ─────────────────
ofxOceanodeNodeModel::MorphKeys scAbyssBox::morphKeys() const { return {{"abyssBox"}, {}}; }

ofxOceanodeNodeModel::MorphHint scAbyssBox::morphHint(const ofxOceanodeAbstractParameter& p) const {
    const std::string key = p.getEscapedName();
    if(key == channels.getEscapedName()) return MorphHint::Structural;
    if(key == voices.getEscapedName()) return MorphHint::Switch;   // other synths: rebuilt once, half way
    // the window; a published control blends with the rest of the sound
    if(key == show.getEscapedName() || published.count(key)) return MorphHint::Skip;
    return MorphHint::Interpolate;
}

bool scAbyssBox::morphCheck(const ofJson& target, std::string& reason) const {
    if(target.contains("abyssBox") && target["abyssBox"].is_object()) return true;
    reason = "no saved abyssBox sound";
    return false;
}

// capture()'s format: the saved state without the snapshot controls
ofJson scAbyssBox::snapshotOf(const ofJson& j) const {
    ofJson s = j.value("abyssBox", ofJson::object());
    for(const auto& c : controls) if(scSnapshots::isOwnKey(c.key)) s.erase(c.key);
    return s;
}

bool scAbyssBox::morphBegin(const ofJson& target, std::string& reason) {
    return morphCheck(target, reason) && macroMorph.begin(snaps, snapshotOf(target), reason);
}

void scAbyssBox::requireSynthdefs() {
    for(const auto& entry:std::vector<std::pair<std::string,std::string>>{
        {"AbyssBoxVoice.scsyndef","AbyssBox"},{"ModLfo1.scsyndef","Modulation"},{"AbyssBoxSpread2.scsyndef","AbyssBox"},{"PulseGate.scsyndef","Modulation"},{"mixerProEQ2.scsyndef","MixerPro"}}) {
        std::filesystem::path folder;
        try {
            folder=scSynthdefIndex::find(entry.first);   // one walk of the tree per process
            if(folder.empty()) folder=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path()/"synthdefs/Defaults"/entry.second/"CompiledSynthdefs"/(entry.second=="MixerPro" ? "mixerpro" : entry.second);
            if(!std::filesystem::exists(folder/entry.first)){ofLogError("abyssBox")<<"Compile synthdefs/Defaults/"<<entry.second<<" first";continue;}
            for(auto* sm:servers) if(sm) sm->requireSynthdefFolder(folder.string());
        } catch(const std::exception& e){ofLogError("abyssBox")<<e.what();}
    }
}
void scAbyssBox::update(ofEventArgs&) {
    timeline.update();snaps.update();
    {   // the snapshot names, to a published Snapshot / Morph A / B dropdown
        const auto& names=snaps.slotNames();
        for(const auto& k:snaps.slotKeys()) dropdowns.set(k,names,published.count(k)?published[k]:nullptr);
    }
    if(structureDirty) rebuild();
    for(auto& [server,st]:states) if(st.created && st.droneSent!=(droning()?1:0)) sendNotes(server,st);
    // Pulse on / off / again (a new Seed, Reset); AbyssBoxGate holds no level, so it stays
    for(auto& [server,st]:states) if(st.created && st.groups[SlGate] && liveBus(server,st.vis,false)) {
        if(pulsing() && (!pulse.running(server) || pulse.restart)) {
            if(pulse.start(server,st.groups[SlGate]->nodeID,st.vis->index+VIS_PULSE,st.builtVoices)) sendNotes(server,st);
        } else if(!pulsing() && pulse.running(server)) { pulse.stop(server); sendNotes(server,st); }
    }
    pulse.restart=false;
    mod.showing=show.get();mod.update();
    flushSound();
    const float now=ofGetElapsedTimef();
    for(auto& [server, st] : states) if(st.created &&
        scFxAwaitingRoute(st.fx, server, [this](int stage){ return stageOn(stage) > 0; },
                          scFxDefinitionsReady(servers, server)))
        updateStages(server, st);
    for(auto& [server,st]:states) if(st.created) {
        for(auto& f:st.fx) {
            if(f.offAt<0 || now<f.offAt) continue;
            f.offAt=-1;f.running=false;routeChain(st);if(f.synth) f.synth->run(false);
        }
    }
    if(!show.get()) return;
    for(auto& [s,st]:states) if(st.created&&liveBus(s,st.vis,false)) {
        live=st.vis->readValues;
        if(now>=nextRead){nextRead=now+1.0f/(pulsing()?60:25);s->requestControlValues(st.vis->index,VIS_SIZE);}
        break;
    }
    if(pulsing()) pulse.read(live,VIS_PULSE);
}
void scAbyssBox::drawWindow() {
    const float z=ofxOceanodeShared::getZoomLevel();
    ImGui::SetNextWindowSize(ImVec2(1150*z,850*z),ImGuiCond_FirstUseEver);
    bool open=show.get();
    scBoxWindowOnTop();
    if(!ImGui::Begin(getWindowId().c_str(),&open,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();if(!open) show=false;return;
    }
    if(!open){show=false;ImGui::End();return;}
    keyboardPiano.beginContent(pitch, gate, voices.get());
    const float w=ImGui::GetContentRegionAvail().x;
    drawHeader();
    snaps.drawBar(w);
    if(pulsing()) pulse.drawPanel(w);
    ImGui::Spacing();
    if(ImGui::BeginTabBar("##abyssTabs")) {
        auto tab=[&](const char* name,std::function<void(float)> body, ImGuiTabItemFlags flags = 0) {
            if(!ImGui::BeginTabItem(name, nullptr, flags)) return;
            ImGui::BeginChild((std::string("##abyssTab")+name).c_str(),ImVec2(0,0),false);
            ImGui::Spacing();
            const float tw=ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ScrollbarSize;
            labelW=70;
            body(tw);
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        tab("Sound",[this](float tw){drawSoundTab(tw);});
        tab("Envelopes",[this](float tw){
            mod.drawEnvelopeCards(tw,{});
        },mod.jumpFlags(scModulation::JumpEnvelopes));
        tab("LFOs",[this](float tw){mod.drawLfos(tw);},mod.jumpFlags(scModulation::JumpLfos));
        tab("Routing",[this](float tw){mod.drawRouting(tw);});
        tab("Panning",[this](float tw){drawPanTab(tw);});
        tab("Effects",[this](float tw){drawFxTab(tw);});
        ImGui::EndTabBar();
    }
    scKeyboardPiano::endContent();
    ImGui::End();
}
void scAbyssBox::draw(ofEventArgs&) {
    if(show.get()) drawWindow();
    keyboardPiano.finishFrame();
}

void scAbyssBox::sectionHeader(const char* title, float w, ofParameter<bool>* on, ImU32 accent) {
    const float z = zoom();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 cur = ImGui::GetCursorScreenPos();
    const float bh = ImGui::GetFrameHeight() + 6.0f * z;
    dl->AddRectFilled(cur, ImVec2(cur.x + w, cur.y + bh), pal::header, 3.0f * z);
    dl->AddLine(ImVec2(cur.x, cur.y + bh), ImVec2(cur.x + w, cur.y + bh), accent ? accent : pal::accent, 1.5f * z);
    ImGui::SetCursorScreenPos(ImVec2(cur.x + 6.0f * z, cur.y + 3.0f * z));
    if(on){
        bool v = on->get();
        ImGui::PushID(title);
        if(ImGui::Checkbox("##on", &v)) *on = v;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s on / off", title);
        menu(on->getEscapedName());
        ImGui::PopID();
        ImGui::SameLine(0, 4.0f * z);
    }
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, pal::headerText);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + bh + 4.0f * z));
    ImGui::Dummy(ImVec2(w, 0.0f));
}

void scAbyssBox::slider(ofParameter<float>& p, const char* label, float w, const char* fmt, bool log) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    mark(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    float v = p.get();
    if(ImGui::SliderFloat("##v", &v, p.getMin(), p.getMax(), fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) p.set(v);
    mod.drawOverlay(key, v, p.getMin(), p.getMax(), log);
    menu(key);
    ImGui::PopID();
}

void scAbyssBox::toggle(ofParameter<bool>& p, const char* label) {
    bool v = p.get();
    if(ImGui::Checkbox(label, &v)) p.set(v);
    mark(p.getEscapedName());
    menu(p.getEscapedName());
}


void scAbyssBox::updateStages(ofxSCServer* server, State& st) {
    if(!st.created) return;
    for(int s = 0; s < NumStages; s++){
        auto& f = st.fx[s];
        if(stageOn(s)){
            if(!f.synth && !scFxDefinitionsReady(servers, server)) continue;
            if(!liveBus(server, f.in,true)){
                delete f.in;
                f.in = new ofxSCBus(RATE_AUDIO, channels.get(), server);
                if(!liveBus(server, f.in,true)){ f.in->free(); delete f.in; f.in = nullptr; continue; }
                if(f.synth) f.synth->set("in", f.in->index);
            }
            if(!f.synth){
                f.synth = new ofxSCSynth(stageDef(s), server);
                f.synth->set("in", f.in->index);
                f.synth->set("out", std::max(0,st.out));
                sendStage(s, f.synth, server);
                f.synth->createAndRun(1, st.groups[SlFx + s]->nodeID, true);
            }else{
                sendStage(s, f.synth, server);
                if(!f.running) f.synth->run(true);
            }
            f.running = scFxCanRoute(f.synth, server);
            f.offAt = -1.0f;
        }else if(f.synth && f.running && f.offAt < 0.0f){
            if(s != StEq) f.synth->set("on", 0.0f);
            f.sent.erase("on");   // re-enabling must send \on again
            f.offAt = ofGetElapsedTimef() + stageTail(s);
        }
    }
    routeChain(st);
}

// the spreader -> the running effects -> out
void scAbyssBox::routeChain(State& st) {
    int next = std::max(0,st.out);
    for(int s = NumStages - 1; s >= 0; s--){
        auto& f = st.fx[s];
        if(!f.synth || !f.running || !f.in) continue;
        f.synth->set("out", next);
        next = f.in->index;
    }
    if(st.spread) st.spread->set("out", next);
}

float scAbyssBox::stageOn(int s) const {
    return s == StDelays ? snaps.morph.activation(delaysOn) : s == StEq ? snaps.morph.activation(eqOn) : snaps.morph.activation(rvbOn);
}

std::string scAbyssBox::stageDef(int s) const {
    static const char* names[NumStages] = {"AbyssBoxDelays", "mixerProEQ", "AbyssBoxReverb"};
    return names[s] + ofToString(channels.get());
}

float scAbyssBox::stageTail(int s) const {
    if(s == StEq) return 0.05f;
    if(s == StDelays){
        // the longer line's repeats down to -60 dB (feedback of 1 and over never ends: 30 s)
        float tail = 0.3f;
        for(int k = 0; k < 2; k++){
            const float feed = std::min(0.98f, delayFb[k].get() + delayXfb.get() * 0.7f);
            const float repeats = feed > 0.001f ? std::log(0.001f) / std::log(feed) : 0.0f;
            tail = std::max(tail, delayTime[k].get() * (repeats + 1.0f) + 0.2f);
        }
        return std::min(30.0f, tail);
    }
    // the reverb's decay time (frozen: it never ends)
    return std::min(30.0f, 0.8f * std::pow(75.0f, std::min(rvbSize.get(), 0.99f) / 0.99f) + 0.5f);
}

void scAbyssBox::sendStage(int s, ofxSCSynth* x, ofxSCServer* server) {
    if(!x) return;
    // only what changed since this stage synth's last send (its cache goes with it)
    scSynthControlBatch::Cache* cache = nullptr;
    const auto state = states.find(server);
    if(state != states.end() && state->second.fx[s].synth == x) cache = &state->second.fx[s].sent;
    scSynthControlBatch controls(x, server, cache);
    const float on = stageOn(s);
    if(s == StDelays){
        for(int k = 0; k < 2; k++){
            const std::string n = ofToString(k + 1);
            controls.set("time" + n, ofClamp(delayTime[k].get(), 0.02f, 1.4f));
            controls.set("fb" + n, ofClamp(delayFb[k].get(), 0.0f, 1.1f));
            controls.set("wobble" + n, ofClamp(delayWobble[k].get(), 0.0f, 1.0f));
            controls.set("pan" + n, ofClamp(delayPan[k].get(), -1.0f, 1.0f));
        }
        controls.set("xfb", ofClamp(delayXfb.get(), 0.0f, 1.0f));
        controls.set("tone", ofClamp(delayTone.get(), 400.0f, 18000.0f));
        controls.set("mode", (float)ofClamp(delayRouting.get(), 0, 1));
        controls.set("mix", ofClamp(delaysMix.get(), 0.0f, 1.0f));
        // ABYSS's output clipper: on the last of the voice, the delays and the reverb that runs
        controls.set("clip", stageOn(StRvb) > 0 ? 0.0f : 1.0f);
        controls.set("on", on);
    }else if(s == StEq){
        controls.set("on", on);
        // mixerProEQ: gains dB, freqs Hz, shelves bNslope (= 1/S), peaks bNrq (= 1/Q)
        for(int b = 0; b < 5; b++){
            const std::string k = "b" + ofToString(b + 1);
            controls.set(k + "gain", eqGain[b].get());
            controls.set(k + "freq", eqFreq[b].get());
            if(scEQEditor::isShelf(b)) controls.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(eqShape[b].get(), eqGain[b].get()));
            else controls.set(k + "rq", 1.0f / std::max(0.01f, eqShape[b].get()));
        }
    }else{
        controls.set("mix", ofClamp(rvbMix.get(), 0.0f, 1.0f));
        controls.set("size", ofClamp(rvbSize.get(), 0.0f, 1.0f));
        controls.set("tone", ofClamp(rvbTone.get(), 0.0f, 1.0f));
        controls.set("mod", ofClamp(rvbMod.get(), 0.0f, 1.0f));
        controls.set("shimmer", ofClamp(rvbShimmer.get(), 0.0f, 1.0f));
        controls.set("clip", 1.0f);
        controls.set("on", on);
    }
    controls.send();
}

// An effect control: only the stages go out
void scAbyssBox::sendStageAll(int) { stagesDirty = true; }

void scAbyssBox::drawFxTab(float w) {
    const float z = zoom();
    const float cw = colW(w, 4);
    ImGui::BeginGroup();
    sectionHeader("Drive", cw, &driveOn);
    if(!driveOn.get()) ImGui::BeginDisabled();
    combo(driveType, "Type", cw);
    slider(driveAmount, "Drive", cw, "%.2f");
    slider(driveTone, "Tone", cw, "%.0f Hz", true);
    slider(driveMix, "Mix", cw, "%.2f");
    if(!driveOn.get()) ImGui::EndDisabled();
    ImGui::TextColored(ImColor(pal::textDim), "Crush: bits. Decimate: sample rate.");
    nextCol();
    sectionHeader("Delays", cw, &delaysOn);
    if(!delaysOn.get()) ImGui::BeginDisabled();
    slider(delaysMix, "Wet / Dry", cw, "%.2f");
    combo(delayRouting, "Routing", cw);
    slider(delayXfb, "X-Feedback", cw, "%.2f");
    slider(delayTone, "Tone", cw, "%.0f Hz", true);
    for(int k = 0; k < 2; k++){
        ImGui::Spacing();
        ImGui::TextColored(ImColor(pal::headerText), k ? "Delay 2" : "Delay 1");
        slider(delayTime[k], "Time", cw, "%.3f s", true);
        slider(delayFb[k], "Feedback", cw, "%.2f");
        slider(delayWobble[k], "Wobble", cw, "%.2f");
        slider(delayPan[k], "Pan", cw, "%+.2f");
    }
    if(!delaysOn.get()) ImGui::EndDisabled();
    ImGui::TextColored(ImColor(pal::textDim), "Feedback over 1 self-oscillates\n(bounded). Turning Time bends the pitch.");
    nextCol();
    // EQ: one column
    sectionHeader("EQ", cw, &eqOn);
    for(int b = 0; b < 5; b++) eqEditor.bands[b] = {eqFreq[b].get(), eqGain[b].get(), eqShape[b].get()};
    eqEditor.dbRange = 24.0f; eqEditor.gainLimit = 24.0f;
    eqEditor.qMin = 0.1f; eqEditor.qMax = 20.0f; eqEditor.slopeMin = 0.1f; eqEditor.slopeMax = 4.0f;
    float sr = 48000.0f;
    for(auto* sm : servers) if(sm && sm->getServer()){ sr = (float)serverManager::getSampleRateForServer(sm->getServer()); break; }
    eqEditor.recompute(sr > 0 ? sr : 48000.0f);
    eqEditor.bandMenu = [this](int b){
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        auto value = [this](ofParameter<float>& p, const char* label){
            float v = p.get();
            ImGui::SetNextItemWidth(160.0f * zoom());
            if(ImGui::InputFloat(label, &v, 0, 0, "%.3f")) p.set(ofClamp(v, p.getMin(), p.getMax()));
            const auto key = p.getEscapedName();
            const bool pub = published.count(key) != 0;
            if(ImGui::MenuItem((std::string(pub ? "Unpublish " : "Publish ") + label).c_str(), nullptr, false, !connected(key))){
                if(pub) unpublish(key); else publish(key);
            }
        };
        value(eqFreq[b], "Freq (Hz)");
        value(eqGain[b], "Gain (dB)");
        value(eqShape[b], scEQEditor::isShelf(b) ? "Slope" : "Q");
    };
    if(!eqOn.get()) ImGui::BeginDisabled();
    if(eqEditor.draw(cw, 150.0f * z, scEQEditor::defaultColors(), eqOn.get(), nullptr, 0, "##pcEq")){
        for(int b = 0; b < 5; b++){
            eqFreq[b] = eqEditor.bands[b].freqHz;
            eqGain[b] = eqEditor.bands[b].gainDb;
            eqShape[b] = eqEditor.bands[b].shape;
        }
    }
    if(!eqOn.get()) ImGui::EndDisabled();
    ImGui::TextColored(ImColor(pal::textDim), "Drag the bands;\nright-click one for values.");
    ImGui::Spacing();
    nextCol();
    sectionHeader("Reverb", cw, &rvbOn);
    if(!rvbOn.get()) ImGui::BeginDisabled();
    slider(rvbMix, "Mix", cw, "%.2f");
    {   // Size, shown as the decay it gives
        const float seconds = 0.8f * std::pow(75.0f, std::min(rvbSize.get(), 0.99f) / 0.99f);
        const std::string fmt = rvbSize.get() >= 0.995f ? "FREEZE" : seconds < 10.0f ? "%.2f  (" + ofToString(seconds, 1) + " s)" : "%.2f  (" + ofToString(seconds, 0) + " s)";
        slider(rvbSize, "Size", cw, fmt.c_str());
    }
    slider(rvbTone, "Tone", cw, "%.2f");
    slider(rvbMod, "Mod", cw, "%.2f");
    slider(rvbShimmer, "Shimmer", cw, "%.2f");
    if(!rvbOn.get()) ImGui::EndDisabled();
    ImGui::EndGroup();
    ImGui::TextColored(ImColor(pal::textDim), "Each voice -> its Drive -> speakers -> Delays -> EQ -> Reverb.\nReverb Size all the way up freezes it; Shimmer feeds its tail back an octave up.");
}


void scAbyssBox::drawSoundTab(float w) {
    const char* groups[]={"Osc 1","Osc 2","Osc 3","Cross","Noise","Filter","Voice"};
    const float cw=colW(w,4);
    for(int i=0;i<7;++i) {
        if(i==0 || i==4) {ImGui::BeginGroup();ImGui::BeginGroup();} else nextCol();
        sectionHeader(groups[i],cw);labelW=100;
        for(auto& c:sound) if(c->group==groups[i]) {
            std::string label=c->p.getName();
            for(const auto& prefix:{std::string("Osc 1 "),std::string("Osc 2 "),std::string("Osc 3 "),std::string("Noise "),std::string("Filter ")})
                if(label.rfind(prefix,0)==0) {label.erase(0,prefix.size());break;}
            drawCompactControl(*c,cw,label);
            if(ImGui::IsItemHovered() && !c->help.empty()) ImGui::SetTooltip("%s",c->help.c_str());
        }
        if(i==3 || i==6) {ImGui::EndGroup();ImGui::EndGroup();ImGui::Spacing();}
    }
    labelW=70;
}
// Placement modes match the other box synths; Original keeps imported snapshots.
std::vector<float> scAbyssBox::panPositions() const {
    return snaps.morph.evaluateVector(speakerLayout,[&](int layoutMode){
        return snaps.morph.evaluateVector(placement,[&](int placementMode){
    const int nv=voices.get(), c=channels.get();
    const bool ring=c>2 && layoutMode==0;
    std::vector<float> out(nv,0.5f);
    const float width=1,randomAmount=1;
    for(int i=0;i<nv;++i){
        if(placementMode==0){
            const float random=std::sin((i+1)*127.1f)*43758.5453f;
            const float pan=random-std::floor(random);
            out[i]=ofClamp(.5f+(pan-.5f)*randomAmount*width,0.f,1.f);
        }else if(placementMode==3) out[i]=first(panP.get(),i,0.5f);
        else if(placementMode==2){
            const int ch=i%std::max(1,c);
            out[i]=c<=1?0.5f:ring?float(ch)/c:float(ch)/(c-1);
        }else if(ring) out[i]=float(i)/nv*spreadWidth.get()+spreadCenter.get()*0.5f;
        else {
            const float t=nv>1?float(i)/(nv-1):0.5f;
            out[i]=0.5f+(t-0.5f)*spreadWidth.get()+spreadCenter.get()*0.5f;
        }
    }
    return out;

        });
    });
}

void scAbyssBox::sliderVec(ofParameter<std::vector<float>>& p, const char* label, float w, const char* fmt) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    mark(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    const float sw = std::max(30.0f * z, w - labelW * z);
    const auto& values = p.get();
    if(values.size() > 1) {
        const ImVec2 a = ImGui::GetCursorScreenPos(), size(sw, ImGui::GetFrameHeight());
        ImGui::InvisibleButton("##bars", size);
        auto* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + size.x, a.y + size.y), pal::canvas, 2 * z);
        const float bw = size.x / values.size();
        for(size_t i = 0; i < values.size(); ++i) {
            const float t = ofClamp(values[i], 0.0f, 1.0f);
            dl->AddRectFilled(ImVec2(a.x + i * bw + 1, a.y + size.y * (1 - t)), ImVec2(a.x + (i + 1) * bw - 1, a.y + size.y), pal::accent);
        }
        if(ImGui::IsItemActive()) p.set({ofClamp((ImGui::GetMousePos().x - a.x) / size.x, 0.0f, 1.0f)});
        mod.drawBarsOverlay(key, values, 0.0f, 1.0f);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%d values, one per voice\nDrag: one value for every voice", int(values.size()));
    } else {
        ImGui::SetNextItemWidth(sw);
        float v = first(values, 0, 0.5f);
        if(ImGui::SliderFloat("##v", &v, 0, 1, fmt)) p.set({v});
        mod.drawOverlay(key, v, 0.0f, 1.0f);
    }
    menu(key);
    ImGui::PopID();
}
void scAbyssBox::drawPanTab(float w) {
    const float z = zoom();
    const int nv = voices.get(), c = channels.get();
    const bool ring = c > 2 && speakerLayout.get() == 0;
    const float cw = colW(w, 3);
    auto voiceCol = [](int v, int alpha){
        ImColor col = ImColor::HSV(std::fmod(v * 0.61803f, 1.0f), 0.5f, 0.98f);
        col.Value.w = alpha / 255.0f;
        return (ImU32)col;
    };
    ImGui::BeginGroup();
    sectionHeader("Placement", cw);
    combo(placement, "Mode", cw);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Random: each voice at a fixed random position\nSpread: evenly across the speakers\nChannels: voice 1 on speaker 1, voice 2 on speaker 2...\n"
                                                 "Manual: each voice where you put it (drag it, or the Pan vector)");
    if(placement.get() == 1){
        slider(spreadWidth, "Spread", cw, "%.2f");
        slider(spreadCenter, "Center", cw, "%+.2f");
    }
    if(placement.get() == 3) sliderVec(panP, "Pan", cw, "%.2f");
    if(c > 2) combo(speakerLayout, "Speakers", cw);
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw);
    ImGui::TextColored(ImColor(pal::textDim), "%d voices on %d speaker%s. Drag a voice to place it (Shift: onto a speaker). "
                       "To move them, route an LFO (or anything) to Pan in Routing: the filled dots show where each voice is now.",
                       nv, c, c == 1 ? "" : "s");
    ImGui::PopTextWrapPos();
    if(c == 1) ImGui::TextColored(ImColor(pal::accent), "One channel: nothing to pan.");
    nextCol();
    const float vw = 2 * cw + gapW();
    sectionHeader("Speakers", vw);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float h = ring ? std::min(vw, 340.0f * z) : std::max(120.0f * z, nv * 18.0f * z + 40 * z);
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + vw, a.y + h);
        ImGui::InvisibleButton("##panView", ImVec2(vw, h));
        const bool hovered = ImGui::IsItemHovered();
        dl->AddRectFilled(a,b,pal::canvas,3*z);
        dl->AddRect(a,b,pal::border,3*z);
        const auto base = panPositions();
        auto live = [&](int v){ const int i = VIS_PAN + v; return i < (int)this->live.size() ? this->live[i] : base[v]; };
        const ImVec2 m = ImGui::GetMousePos();
        int hoverVoice = -1;
        // where position p (0..1) is drawn, for voice v
        std::function<ImVec2(float, int)> place;
        float pad = 30.0f * z;
        if(ring){
            const ImVec2 ctr((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            const float R = h * 0.5f - pad;
            dl->AddCircle(ctr, R, IM_COL32(255,255,255,34), 64, 1.0f * z);
            for(int k = 0; k < c; k++){
                const float ang = -HALF_PI + TWO_PI * k / c;
                const ImVec2 sp(ctr.x + std::cos(ang) * (R + 14 * z), ctr.y + std::sin(ang) * (R + 14 * z));
                dl->AddRectFilled(ImVec2(sp.x - 7 * z, sp.y - 7 * z), ImVec2(sp.x + 7 * z, sp.y + 7 * z), pal::header, 2 * z);
                dl->AddRect(ImVec2(sp.x - 7 * z, sp.y - 7 * z), ImVec2(sp.x + 7 * z, sp.y + 7 * z), pal::headerText, 2 * z);
                const std::string t = ofToString(k + 1);
                const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
                dl->AddText(ImVec2(sp.x - ts.x * 0.5f, sp.y - ts.y * 0.5f), pal::headerText, t.c_str());
            }
            place = [=](float p, int v){
                const float r = R * (0.35f + 0.6f * (nv > 1 ? (float)v / (nv - 1) : 1.0f));
                const float ang = -HALF_PI + TWO_PI * p;
                return ImVec2(ctr.x + std::cos(ang) * r, ctr.y + std::sin(ang) * r);
            };
            for(int v = 0; v < nv; v++){
                const float r = R * (0.35f + 0.6f * (nv > 1 ? (float)v / (nv - 1) : 1.0f));
                dl->AddCircle(ctr, r, IM_COL32(255,255,255,20), 64);
            }
        }else{
            const float x0 = a.x + pad, x1 = b.x - pad;
            const int sp = std::max(1, c);
            for(int k = 0; k < sp; k++){
                const float x = c <= 1 ? (x0 + x1) * 0.5f : x0 + (x1 - x0) * k / (c - 1);
                dl->AddLine(ImVec2(x, a.y + 22 * z), ImVec2(x, b.y - 6 * z), IM_COL32(255,255,255,20));
                dl->AddRectFilled(ImVec2(x - 9 * z, a.y + 4 * z), ImVec2(x + 9 * z, a.y + 20 * z), pal::header, 2 * z);
                const std::string t = c == 2 ? (k == 0 ? "L" : "R") : ofToString(k + 1);
                const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
                dl->AddText(ImVec2(x - ts.x * 0.5f, a.y + 12 * z - ts.y * 0.5f), pal::headerText, t.c_str());
            }
            const float rowH = (h - 34 * z) / std::max(1, nv);
            place = [=](float p, int v){ return ImVec2(x0 + (x1 - x0) * ofClamp(p, 0.0f, 1.0f), a.y + 28 * z + (v + 0.5f) * rowH); };
        }
        for(int v = 0; v < nv; v++){
            const ImVec2 pb = place(base[v], v), pl = place(live(v), v);
            dl->AddLine(pb, pl, voiceCol(v, 90), 1.0f * z);
            dl->AddCircle(pb, 7 * z, voiceCol(v, 230), 0, 2 * z);
            dl->AddCircleFilled(pl, 4.5f * z, voiceCol(v, 255));
            const std::string t = ofToString(v + 1);
            dl->AddText(ImVec2(pb.x + 9 * z, pb.y - 7 * z), voiceCol(v, 200), t.c_str());
            if(hovered && std::hypot(m.x - pb.x, m.y - pb.y) < 9 * z) hoverVoice = v;
        }
        // dragging a voice: Manual from here on
        if(ImGui::IsItemActivated() && hoverVoice >= 0){
            panDragVoice = hoverVoice;
            if(placement.get() != 3){ panP.set(panPositions()); placement = 3; }
        }
        if(ImGui::IsItemActive() && panDragVoice >= 0 && panDragVoice < nv){
            float p;
            if(ring){
                const ImVec2 ctr((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
                p = std::fmod(std::atan2(m.y - ctr.y, m.x - ctr.x) + HALF_PI + TWO_PI, TWO_PI) / TWO_PI;
            }else{
                p = ofClamp((m.x - (a.x + pad)) / (vw - 2 * pad), 0.0f, 1.0f);
            }
            if(ImGui::GetIO().KeyShift && c > 1){       // onto the nearest speaker
                const float steps = ring ? (float)c : (float)(c - 1);
                p = std::round(p * steps) / steps;
                if(ring) p = std::fmod(p, 1.0f);
            }
            std::vector<float> v(nv);
            for(int i=0;i<nv;++i) v[i]=first(panP.get(),i,0.5f);
            v[panDragVoice] = p;
            panP.set(v);
        }
        if(ImGui::IsItemDeactivated()) panDragVoice = -1;
        if(hovered && hoverVoice >= 0 && panDragVoice < 0)
            ImGui::SetTooltip("Voice %d at %.2f (now %.2f)\nDrag to place it (Shift: onto a speaker)", hoverVoice + 1, base[hoverVoice], live(hoverVoice));
    }
    ImGui::EndGroup();
}

void scAbyssBox::drawCompactControl(SoundControl& c,float w,const std::string& label) {
    if(!c.discrete) {slider(c.p,label.c_str(),w,"%.3f");return;}
    ImGui::PushID(c.sc.c_str());
    const float x=ImGui::GetCursorPosX();ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label.c_str());
    mark(c.p.getEscapedName());ImGui::SameLine();ImGui::SetCursorPosX(x+labelW*zoom());
    ImGui::SetNextItemWidth(std::max(30*zoom(),w-labelW*zoom()));
    int k=std::lround(c.p.get());
    if(dropdowns.has(c.p.getEscapedName())) {
        const auto items=dropdowns.names(c.p.getEscapedName());
        k=std::clamp(k,0,(int)items.size()-1);
        if(ImGui::Combo("##value",&k,items.data(),(int)items.size())) c.p=float(k);
    }else {bool on=c.p.get()>.5f;if(ImGui::Checkbox("##value",&on)) c.p=on?1:0;}
    menu(c.p.getEscapedName());ImGui::PopID();
}
void scAbyssBox::sliderInt(ofParameter<int>& p, const char* label, float w) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    mark(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    int v = p.get();
    if(ImGui::SliderInt("##v", &v, p.getMin(), p.getMax())) p.set(v);
    menu(key);
    ImGui::PopID();
}

void scAbyssBox::combo(ofParameter<int>& p, const char* label, float w) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    const auto items = dropdowns.names(key);
    if(items.empty()) return;
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    mark(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    int v = std::clamp(p.get(), 0, (int)items.size() - 1);
    if(ImGui::Combo("##v", &v, items.data(), (int)items.size())) p.set(v);
    menu(key);
    ImGui::PopID();
}


bool scAbyssBox::droning() const {
    return drone.get() && !pulsing();
}
void scAbyssBox::drawHeader() {
    const float z=zoom();
    // The same label widths and gutters as PolyComb/AnalogBox. Wrap groups
    // on narrow windows rather than clipping channels or gate mode.
    const float right=ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x;
    auto next=[&](float width,float gap=12.0f) {
        if(ImGui::GetItemRectMax().x-ImGui::GetWindowPos().x+gap*z+width<=right) ImGui::SameLine(0,gap*z);
    };
    labelW=54;
    ImGui::BeginGroup();sliderInt(voices,"Voices",170*z);ImGui::EndGroup();
    next(170*z);
    ImGui::BeginGroup();sliderInt(channels,"Channels",170*z);ImGui::EndGroup();
    next(170*z);
    ImGui::BeginGroup();slider(master,"Master",170*z,"%.2f");ImGui::EndGroup();
    next(190*z);labelW=64;
    toggle(drone,"Drone");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Drone: every voice plays continuously. Unchecked: follow Gate.");
    ImGui::SameLine(); toggle(pulseEnabled, "Pulse");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Generate note gates from the Pulse panel. Takes precedence over Drone.");
    next(ImGui::CalcTextSize("pulsing").x,6);
    ImGui::AlignTextToFramePadding();
    if(pulsing()) ImGui::TextColored(ImVec4(.42f,.83f,.77f,1),"pulsing");
    else ImGui::TextColored(droning()?ImVec4(.96f,.73f,.45f,1):ImVec4(.59f,.65f,1,1),droning()?"droning":"gated");
    next(ImGui::CalcTextSize("Reset LFOs").x+ImGui::GetStyle().FramePadding.x*2);
    if(ImGui::Button(pulsing()?"Reset":"Reset LFOs")) resetLFOs.trigger();
    if(ImGui::IsItemHovered()) ImGui::SetTooltip(pulsing()?"Reset the LFOs and restart the pulse pattern":"Reset the added modulation LFOs together");
    labelW=70;
}

bool scAbyssBox::liveVca() const {
    for(int e = 0; e < mod.envCount; ++e)
        if(std::abs(mod.matrix[(scModulation::SRC_ENV + e) * NUM_TARGETS + Amp]) > 0.0001f) return true;
    return false;
}

// Mixer Pro "Mute Pauses Sources" (scNode.h): the root group holds every
// synth of the node, and pausing a group keeps its children's own run flags.
void scAbyssBox::applyGraphSuspended(ofxSCServer* server, bool suspended) {
    setGraphSuspendedFlag(server, suspended);
    const auto it = states.find(server);
    if(it != states.end() && it->second.created && it->second.root) it->second.root->run(runsOn(server));
}
