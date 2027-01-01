// scWaspBoxEngine.inl: WaspBox's shared modulation and effect stages around
// its scSynthdef synth (included by scWaspBox.h; header-only, so the app
// projects need no new file).

inline void scWaspBox::setup() {
    scSynthdef::setup();
    addParameter(show.set("Show", false));
    addParameter(pins.set("Pins", false));
    visibility = pins.newListener([this](bool &all) { compact(all); });
    compact(false);
    setupModulationAndEffects();
    // A new or replaced synth (N Chan, Channels, a rebuild) is told its
    // modulation buses before its /s_new; resendParams runs first there
    own.push(resendParams.newListener([this]() {
        for (auto &synth : synths)
            sendModControls(synth.first);
    }));
    // On: the modulation and the effects stop with the synth
    own.push(synthOn.newListener([this](bool &) {
        for (auto &[s, st] : states)
            if (st.created)
                st.root->run(shouldRun(s));
    }));
}

inline void scWaspBox::setupModulationAndEffects() {
    ui.mark = [this](const std::string &k) { controls.mark(k); };
    ui.menu = [this](const std::string &k) { controls.menu(k); };
    ui.overlay = [this](const std::string &k, float v, float lo, float hi, bool lg) { mod.drawOverlay(k, v, lo, hi, lg); };
    ui.items = [this](const std::string &k) { return dropdowns.names(k); };
    ui.accent = IM_COL32(192, 255, 94, 255);
    controls.setup(this, &timeline, &dropdowns, "##wasp", [this](const std::string &k) { mod.modulateMenu(k); });
    // Panel controls are node parameters already (never published through
    // this); the modulation and effect controls are published on demand
    timeline.setup(
        this, [this](const std::string &k) { controls.publish(k); },
        [this](const std::string &k) { controls.unpublish(k); }, [this]() { return controls.publishedKeys; });

    // ── Effects (MixerPro's, the Box standard) ──────────────────────────────
    auto toStages = [this]() { stagesDirty = true; };
    satOn.set("Saturation On", false);
    satDrive.set("Saturation Drive", 6.0f, 0.0f, 36.0f);
    satBias.set("Saturation Bias", 0.0f, 0.0f, 1.0f);
    satTone.set("Saturation Tone", 20000.0f, 500.0f, 20000.0f);
    satOutput.set("Saturation Output", 0.0f, -24.0f, 12.0f);
    satMix.set("Saturation Mix", 1.0f, 0.0f, 1.0f);
    reg(satOn, toStages);
    for (auto *p : {&satDrive, &satBias, &satTone, &satOutput, &satMix})
        reg(*p, toStages);
    eqOn.set("EQ On", false);
    reg(eqOn, toStages);
    {
        const char *names[5] = {"Low", "Lo Mid", "Mid", "Hi Mid", "High"};
        const float freqs[5] = {80, 250, 1000, 4000, 12000};
        for (int b = 0; b < 5; b++) {
            const bool shelf = scEQEditor::isShelf(b);
            eqGain[b].set(std::string("EQ ") + names[b], 0.0f, -24.0f, 24.0f);
            eqFreq[b].set(std::string("EQ ") + names[b] + " Freq", freqs[b], 20.0f, 20000.0f);
            eqShape[b].set(std::string("EQ ") + names[b] + (shelf ? " Slope" : " Q"), 1.0f, 0.1f, shelf ? 4.0f : 20.0f);
            for (auto *p : {&eqGain[b], &eqFreq[b], &eqShape[b]})
                reg(*p, toStages);
        }
    }
    echoOn.set("Echo On", false);
    echoDelay.set("Echo Delay", 0.375f, 0.005f, 4.0f);
    echoBeats.set("Echo Sync", true);
    echoBeatVal.set("Echo Beats", 0.75f, 0.0625f, 4.0f);
    echoFeed.set("Echo Feed", 0.45f, 0.0f, 0.98f);
    echoCutoff.set("Echo Cutoff", 84.0f, 12.0f, 130.0f);
    echoResonance.set("Echo Resonance", 0.2f, 0.0f, 0.9f);
    echoFilter.set("Echo Filter", 0, 0, 3);
    echoPingPong.set("Echo Ping-pong", 0.5f, 0.0f, 1.0f);
    echoMix.set("Echo Mix", 0.3f, 0.0f, 1.0f);
    reg(echoOn, toStages);
    reg(echoBeats, toStages);
    reg(echoFilter, toStages);
    for (auto *p : {&echoDelay, &echoBeatVal, &echoFeed, &echoCutoff, &echoResonance, &echoPingPong, &echoMix})
        reg(*p, toStages);
    dropdowns.set(echoFilter.getEscapedName(), {"LowPass", "HighPass", "BandPass", "PeakEQ"});
    rvbOn.set("Reverb On", false);
    rvbMix.set("Reverb Mix", 0.3f, 0.0f, 1.0f);
    rvbDecay.set("Reverb Decay", 3.0f, 0.05f, 30.0f);
    rvbSize.set("Reverb Size", 30.0f, 0.0f, 60.0f);
    rvbPredelay.set("Reverb Predelay", 20.0f, 0.0f, 500.0f);
    rvbLate.set("Reverb Late", 0.8f, 0.0f, 1.0f);
    rvbSpread.set("Reverb Spread", 0.15f, -1.0f, 1.0f);
    rvbLowpass.set("Reverb Lowpass", 10000.0f, 20.0f, 20000.0f);
    rvbHiDamp.set("Reverb Hi Damp", 6.0f, 0.0f, 60.0f);
    rvbLoDamp.set("Reverb Lo Damp", 0.0f, 0.0f, 60.0f);
    rvbModRate.set("Reverb Mod Rate", 0.2f, 0.001f, 20.0f);
    rvbSpin.set("Reverb Spin", 1.0f, 0.0f, 20.0f);
    rvbWander.set("Reverb Wander", 0.25f, 0.0f, 20.0f);
    reg(rvbOn, toStages);
    for (auto *p : {&rvbMix, &rvbDecay, &rvbSize, &rvbPredelay, &rvbLate, &rvbSpread, &rvbLowpass, &rvbHiDamp,
                    &rvbLoDamp, &rvbModRate, &rvbSpin, &rvbWander})
        reg(*p, toStages);

    // ── Modulation (the Boxes' shared LFOs, envelopes and matrix) ───────────
    scModulation::Host h;
    h.node = this;
    h.regF = [this](ofParameter<float> &p, std::function<void()> f) { reg(p, f); };
    h.regI = [this](ofParameter<int> &p, std::function<void()> f) { reg(p, f); };
    h.regB = [this](ofParameter<bool> &p, std::function<void()> f) { reg(p, f); };
    h.regV = [this](ofParameter<std::vector<float>> &p, std::function<void()> f) { reg(p, f); };
    // "Modulate" on any control: the registry's, and the panel's node parameters
    h.control = [this](const std::string &k) -> ofAbstractParameter * {
        for (auto &c : controls)
            if (c.key == k)
                return c.param;
        // the group holds Oceanode's wrappers: the modulation wants the ofParameter inside
        auto *p = isWaspControl(k) ? nodeParameter(k) : nullptr;
        if (!p)
            return nullptr;
        const std::string type = p->valueType();
        if (type == typeid(std::vector<float>).name())
            return &getParameter<std::vector<float>>(k);
        if (type == typeid(std::vector<int>).name())
            return &getParameter<std::vector<int>>(k);
        if (type == typeid(float).name())
            return &getParameter<float>(k);
        if (type == typeid(int).name())
            return &getParameter<int>(k);
        return nullptr;
    };
    h.publishMenu = [this](const std::string &k) { controls.menu(k); };
    h.publishedUnderline = [this](const std::string &k) { controls.mark(k); };
    h.unpublish = [this](const std::string &k) { controls.unpublish(k); };
    h.publishedKeys = [this]() -> const std::vector<std::string> & { return controls.publishedKeys; };
    h.voices = [this]() { return voiceCount(); };
    mod.unifiedLfoModels = true;   // the shared LFO models and editor, as PolyComb's
    mod.maxVoices = 128;
    mod.fitBusWidth = true;        // more than 16 voices: buses as wide as the voices
    // amount 1: the control's whole span (Pitch: 48 st), as in every Box
    mod.setup(h,
              {{"Pitch", 48, "st"},
               {"Cutoff", 512, ""},
               {"Resonance", 128, ""},
               {"Filter Env", 128, ""},
               {"Osc Mix", 128, ""},
               {"Pulse Width", 128, ""},
               {"FM", 128, ""},
               {"Sub", 128, ""},
               {"Osc 2 Fine", 128, ""},
               {"Drive", 128, ""},
               {"Tone", 128, ""},
               {"Level", 1, "x"}},   // waspBox.scd: gain x (1 + offset)
              true, true, true);
    for (int i = 1; i <= scModulation::MAX_LFOS; ++i)
        dropdowns.set("LFO" + ofToString(i) + "_Model", {"Off", "Classic", "Noise", "Random"});
    mod.lfoCount = mod.envCount = mod.extCount = 0;
    const std::map<std::string, int> targets = {{"Pitch", TPitch},         {"Cutoff", TCutoff},   {"Resonance", TRes},
                                                {"Filterenv", TFilterEnv}, {"Oscmix", TOscMix},   {"Pulsewidth", TPw},
                                                {"Fm", TFm},               {"Osc3amount", TSub},  {"Osc2fine", TFine2},
                                                {"Drive", TDrive},         {"Tone", TTone},       {"Gain", TLevel}};
    for (auto &[key, t] : targets)
        mod.targetOfKey[key] = t;
    mod.changed = [this]() {};
    initial = captureControls();
    requireSynthdefs();
}

// The Modulation and MixerPro definitions, wherever the app keeps them
inline void scWaspBox::requireSynthdefs() {
    for (const auto &entry : std::vector<std::pair<std::string, std::string>>{{"ModLfo1.scsyndef", "Modulation"},
                                                                             {"mixerProEQ2.scsyndef", "MixerPro"}}) {
        try {
            std::filesystem::path folder = scSynthdefIndex::find(entry.first);
            if (folder.empty())
                folder = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() /
                         "synthdefs/Defaults" / entry.second / "CompiledSynthdefs" /
                         (entry.second == "MixerPro" ? "mixerpro" : entry.second);
            if (!std::filesystem::exists(folder / entry.first)) {
                ofLogError("waspBox") << "Compile synthdefs/Defaults/" << entry.second << " first";
                continue;
            }
            for (auto *sm : servers)
                if (sm)
                    sm->requireSynthdefFolder(folder.string());
        } catch (const std::exception &e) {
            ofLogError("waspBox") << e.what();
        }
    }
}

// ── Server side ─────────────────────────────────────────────────────────────

inline void scWaspBox::createSynth(ofxSCServer *server) {
    scSynthdef::createSynth(server);
    createExtras(server);
}

// The root group right after the synth, its parts, the modulation, the gates
// and the effects. Nothing while the synth has not been asked for (a missing
// build): update() tries again.
inline void scWaspBox::createExtras(ofxSCServer *server) {
    auto it = synths.find(server);
    if (it == synths.end() || !it->second || !it->second->isCreationRequested())
        return;
    auto &st = states[server];
    if (st.created)
        releaseExtras(server, st);
    const int n = voiceCount();
    // the synth may still be the old build while a new N Chan compiles: room for its gates too
    const int gateChannels = std::max(n, std::max(1, builtNumChannels));
    scLive::ensureBus(server, st.gateIn, RATE_AUDIO, gateChannels);
    scLive::ensureBus(server, st.gateOut, RATE_AUDIO, n);
    if (!st.gateIn || !st.gateOut) {
        scLive::dropBus(server, st.gateIn);
        scLive::dropBus(server, st.gateOut);
        return;
    }
    st.root = new ofxSCGroup(server);
    st.root->create(3, it->second->nodeID);   // after the synth
    st.root->run(shouldRun(server));   // with the synth: off with the node's On
    for (auto *&g : st.groups) {
        g = new ofxSCGroup(server);
        g->create(1, st.root->nodeID);
    }
    mod.create(server, st.groups[SlSrc]->nodeID, st.groups[SlRoute]->nodeID, st.gateOut->index);
    // ModGate: the synth's gates (levels) -> held gates, velocity, a random per note
    constexpr int chunk = scModulation::CHUNK;
    for (int c = 0; c * chunk < n; ++c) {
        const int cn = std::min(chunk, n - c * chunk);
        auto *g = new ofxSCSynth("ModGate" + ofToString(cn), server);
        scStartConfiguredSynth(g, server, 1, st.groups[SlGate]->nodeID, [&]() {
            g->set("gate_sel", 1.0f);
            g->mapan("gate_ar", st.gateIn->index + c * chunk, cn);
            g->set("out", st.gateOut->index + c * chunk);
            g->set("vel", mod.sourceBus(server, scModulation::SRC_VEL) + c * chunk);
            g->set("rnd", mod.sourceBus(server, scModulation::SRC_RND) + c * chunk);
        });
        st.gates.push_back(g);
    }
    st.voices = n;
    st.channels = outputChannels();
    st.created = true;
    sendModControls(server);
    updateStages(server, st);
}

inline void scWaspBox::releaseExtras(ofxSCServer *server, State &st, bool sendFree) {
    if (st.created) {
        if (sendFree && st.root)
            st.root->free();   // its synths go with it
        mod.free(server, false);
    }
    for (auto &f : st.fx) {
        delete f.synth;
        f.synth = nullptr;
        scLive::dropBus(server, f.in);
        f.running = false;
        f.offAt = -1;
        f.outSent = -1;
        f.sent.clear();
    }
    for (auto *g : st.gates)
        delete g;
    st.gates.clear();
    for (auto *&g : st.groups) {
        delete g;
        g = nullptr;
    }
    delete st.root;
    st.root = nullptr;
    const bool was = st.created;
    st.created = false;
    scLive::dropBus(server, st.gateIn);
    scLive::dropBus(server, st.gateOut);
    // the synth (if it is still there) back on the node's bus, its modulation off
    auto it = synths.find(server);
    if (was && it != synths.end() && it->second) {
        it->second->set("modon", 0.0f);
        if (st.out >= 0) {
            st.head = st.out;
            scSynthdef::setOutputBus(server, st.outIndex, st.out);
        }
    }
}

inline void scWaspBox::sendModControls(ofxSCServer *server) {
    auto it = synths.find(server);
    if (it == synths.end() || !it->second)
        return;
    auto st = states.find(server);
    // nothing yet, or a new voice / output count update() has not rebuilt for
    // (a replaced synth asks before that): no modulation until it has
    if (st == states.end() || !st->second.created || !st->second.gateIn || st->second.voices != voiceCount() ||
        st->second.channels != outputChannels()) {
        it->second->set("modon", 0.0f);
        return;
    }
    const int base = mod.targetBus(server, 0);
    const int stride = mod.targetBus(server, 1) - base;
    it->second->set("modbus", base);
    it->second->set("modstride", stride);
    it->second->set("modgate", st->second.gateIn->index);
    it->second->set("modon", base >= 0 && stride > 0 ? 1.0f : 0.0f);
}

inline void scWaspBox::free(ofxSCServer *server) {
    auto it = states.find(server);
    if (it != states.end())
        releaseExtras(server, it->second);
    scSynthdef::free(server);
}

inline void scWaspBox::moveSynthBefore(ofxSCServer *server, int nodeID) {
    scSynthdef::moveSynthBefore(server, nodeID);
    auto it = states.find(server);
    auto synth = synths.find(server);
    if (it != states.end() && it->second.created && synth != synths.end() && synth->second)
        it->second.root->moveAfter(synth->second->nodeID);
}

// The graph's bus is the node's output; the synth writes to the chain's head
inline void scWaspBox::setOutputBus(ofxSCServer *server, int index, int bus) {
    auto &st = states[server];
    st.out = bus;
    st.outIndex = index;
    st.head = st.created && bus >= 0 ? scFxChain::route(st.fx, bus) : bus;
    scSynthdef::setOutputBus(server, index, st.head);
}

// The node's bus, never the chain head the base class keeps for the synth
// (a node switched off: its bypass bus when the graph set one)
inline int scWaspBox::getOutputBusIndex(ofxSCServer *server, int index) {
    if (!synthOn) {
        auto bypass = bypassedOutputBuses.find(server);
        if (bypass != bypassedOutputBuses.end() && bypass->second.count(index))
            return bypass->second.at(index);
    }
    auto it = states.find(server);
    if (it != states.end() && it->second.out >= 0 && it->second.outIndex == index)
        return it->second.out;
    return scSynthdef::getOutputBusIndex(server, index);
}

inline void scWaspBox::activate() {
    scSynthdef::activate();
    for (auto &[s, st] : states)
        if (st.created)
            st.root->run(synthOn && !isGraphSuspended(s));
}

inline void scWaspBox::deactivate() {
    scSynthdef::deactivate();
    for (auto &[s, st] : states)
        if (st.created)
            st.root->run(false);
}

inline void scWaspBox::applyGraphSuspended(ofxSCServer *server, bool suspended) {
    scSynthdef::applyGraphSuspended(server, suspended);
    auto it = states.find(server);
    if (it != states.end() && it->second.created)
        it->second.root->run(getActive() && synthOn && !suspended);
}

inline void scWaspBox::resendParametersForNRT() {
    scSynthdef::resendParametersForNRT();   // resendParams: the modulation buses too
    for (auto &[s, st] : states)
        for (auto &f : st.fx) {
            f.sent.clear();
            f.outSent = -1;
        }
    mod.resend();
    for (auto &[s, st] : states)
        if (st.created)
            updateStages(s, st);
}

inline void scWaspBox::setBpm(float b) {
    b = std::max(1.0f, b);
    if (b == bpm)
        return;
    bpm = b;
    mod.setBpm(bpm);
    if (echoBeats.get())
        stagesDirty = true;
}

inline void scWaspBox::update(ofEventArgs &e) {
    scSynthdef::update(e);
    timeline.update();
    updateEngine();
}

inline void scWaspBox::updateEngine() {
    // a new voice or output count: the modulation and effects again
    for (auto &[server, synth] : synths) {
        auto &st = states[server];
        if (st.created && (st.voices != voiceCount() || st.channels != outputChannels())) {
            releaseExtras(server, st);
            mod.voicesChanged();
        }
        if (!st.created)
            createExtras(server);
    }
    mod.showing = show.get();
    mod.update();
    if (stagesDirty) {
        stagesDirty = false;
        for (auto &[s, st] : states)
            if (st.created)
                updateStages(s, st);
    }
    const float now = ofGetElapsedTimef();
    for (auto &[server, st] : states) {
        if (!st.created)
            continue;
        if (scFxAwaitingRoute(st.fx, server, [this](int stage) { return stageOn(stage) > 0; },
                              scFxDefinitionsReady(servers, server)))
            updateStages(server, st);
        for (auto &f : st.fx) {
            if (f.offAt < 0 || now < f.offAt)
                continue;
            f.offAt = -1;
            f.running = false;
            routeChain(server, st);
            if (f.synth)
                f.synth->run(false);
        }
    }
}

// ── Effect stages ───────────────────────────────────────────────────────────

inline void scWaspBox::updateStages(ofxSCServer *server, State &st) {
    if (!st.created || st.out < 0)
        return;
    scFxChain::Stages h;   // shared/scFxChain.h
    h.count = NumStages;
    h.channels = st.channels;
    h.out = st.out;
    h.noOnControl = StEq;
    h.on = [this](int s) { return stageOn(s); };
    h.def = [this](int s) { return stageDef(s); };
    h.send = [this, server](int s, ofxSCSynth *x) { sendStage(s, x, server); };
    h.tail = [this](int s) { return stageTail(s); };
    h.group = [&st](int s) { return st.groups[SlFx + s]->nodeID; };
    h.ready = [this, server] { return scFxDefinitionsReady(servers, server); };
    scFxChain::update(server, st.fx, h);
    routeChain(server, st);
}

// the synth -> the running effects -> the node's bus
inline void scWaspBox::routeChain(ofxSCServer *server, State &st) {
    if (st.out < 0)
        return;
    const int head = scFxChain::route(st.fx, st.out);
    if (head != st.head) {
        st.head = head;
        scSynthdef::setOutputBus(server, st.outIndex, head);
    }
}

inline float scWaspBox::stageOn(int s) const {
    return (s == StSat ? satOn : s == StEq ? eqOn : s == StEcho ? echoOn : rvbOn).get() ? 1.0f : 0.0f;
}

inline std::string scWaspBox::stageDef(int s) {
    static const char *names[NumStages] = {"mixerProSat", "mixerProEQ", "mixerProEcho", "mixerProRvb"};
    return names[s] + ofToString(outputChannels());
}

inline float scWaspBox::echoDelaySec() const {
    if (!echoBeats.get())
        return ofClamp(echoDelay.get(), 0.005f, 4.0f);
    return ofClamp(echoBeatVal.get() * 60.0f / std::max(1.0f, bpm), 0.005f, 4.0f);
}

inline float scWaspBox::stageTail(int s) const {
    if (s == StEq || s == StSat)
        return 0.02f;
    if (s == StEcho) {
        const float feed = ofClamp(echoFeed.get(), 0.0f, 0.98f);
        const float repeats = feed > 0.001f ? std::log(0.001f) / std::log(feed) : 0.0f;
        return std::min(30.0f, echoDelaySec() * (repeats + 1.0f) + 0.2f);
    }
    return std::min(30.0f, rvbDecay.get() + rvbPredelay.get() * 0.001f + 0.3f);
}

inline void scWaspBox::sendStage(int s, ofxSCSynth *x, ofxSCServer *server) {
    if (!x)
        return;
    scSynthControlBatch::Cache *cache = nullptr;
    const auto state = states.find(server);
    if (state != states.end() && state->second.fx[s].synth == x)
        cache = &state->second.fx[s].sent;
    scSynthControlBatch controls(x, server, cache);
    const float on = stageOn(s);
    if (s == StSat) {
        controls.set("drive", satDrive.get());
        controls.set("bias", satBias.get());
        controls.set("tone", satTone.get());
        controls.set("autogain", 1.0f);
        controls.set("output", satOutput.get());
        controls.set("mix", satMix.get());
        controls.set("on", on);
    } else if (s == StEq) {
        controls.set("on", on);
        // mixerProEQ: gains dB, freqs Hz, shelves bNslope (= 1/S), peaks bNrq (= 1/Q)
        for (int b = 0; b < 5; b++) {
            const std::string k = "b" + ofToString(b + 1);
            controls.set(k + "gain", eqGain[b].get());
            controls.set(k + "freq", eqFreq[b].get());
            if (scEQEditor::isShelf(b))
                controls.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(eqShape[b].get(), eqGain[b].get()));
            else
                controls.set(k + "rq", 1.0f / std::max(0.01f, eqShape[b].get()));
        }
    } else if (s == StEcho) {
        controls.set("delay", echoDelaySec());
        controls.set("feed", ofClamp(echoFeed.get(), 0.0f, 0.98f));
        controls.set("cutoff", ofClamp(echoCutoff.get(), 12.0f, 130.0f));
        controls.set("resonance", ofClamp(echoResonance.get(), 0.0f, 0.9f));
        controls.set("filtertype", (float)ofClamp(echoFilter.get(), 0, 3));
        controls.set("pingpong", ofClamp(echoPingPong.get(), 0.0f, 1.0f));
        controls.set("mix", ofClamp(echoMix.get(), 0.0f, 1.0f));
        controls.set("on", on);
    } else {
        controls.set("mix", ofClamp(rvbMix.get(), 0.0f, 1.0f));
        controls.set("decay", std::max(0.05f, rvbDecay.get()));
        controls.set("size", ofClamp(rvbSize.get(), 0.0f, 60.0f));
        controls.set("predelay", ofClamp(rvbPredelay.get(), 0.0f, 500.0f));
        controls.set("position", ofClamp(rvbLate.get(), 0.0f, 1.0f));
        controls.set("spread", ofClamp(rvbSpread.get(), -1.0f, 1.0f));
        controls.set("lowpass", ofClamp(rvbLowpass.get(), 20.0f, 20000.0f));
        controls.set("highdamp", ofClamp(rvbHiDamp.get(), 0.0f, 60.0f));
        controls.set("lowdamp", ofClamp(rvbLoDamp.get(), 0.0f, 60.0f));
        controls.set("modfreq", ofClamp(rvbModRate.get(), 0.001f, 20.0f));
        controls.set("spin", ofClamp(rvbSpin.get(), 0.0f, 20.0f));
        controls.set("wander", ofClamp(rvbWander.get(), 0.0f, 20.0f));
        controls.set("on", on);
    }
    controls.send();
}

inline void scWaspBox::drawFxTab(float w) {
    using namespace scBoxLayout;
    const float z = zoom();
    const float cw = colW(w, 4);
    ImGui::BeginGroup();
    ui.sectionHeader("EQ", cw, &eqOn);
    for (int b = 0; b < 5; b++)
        eqEditor.bands[b] = {eqFreq[b].get(), eqGain[b].get(), eqShape[b].get()};
    eqEditor.dbRange = 24.0f;
    eqEditor.gainLimit = 24.0f;
    eqEditor.qMin = 0.1f;
    eqEditor.qMax = 20.0f;
    eqEditor.slopeMin = 0.1f;
    eqEditor.slopeMax = 4.0f;
    float sr = 48000.0f;
    for (auto *sm : servers)
        if (sm && sm->getServer()) {
            sr = (float)serverManager::getSampleRateForServer(sm->getServer());
            break;
        }
    eqEditor.recompute(sr > 0 ? sr : 48000.0f);
    eqEditor.bandMenu = [this](int b) {
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        auto value = [this](ofParameter<float> &p, const char *label) {
            float v = p.get();
            ImGui::SetNextItemWidth(160.0f * scBoxLayout::zoom());
            if (ImGui::InputFloat(label, &v, 0, 0, "%.3f"))
                p.set(ofClamp(v, p.getMin(), p.getMax()));
            if (ImGui::BeginMenu((std::string(label) + " control").c_str())) {
                controls.menuItems(p.getEscapedName());
                ImGui::EndMenu();
            }
        };
        value(eqFreq[b], "Freq (Hz)");
        value(eqGain[b], "Gain (dB)");
        value(eqShape[b], scEQEditor::isShelf(b) ? "Slope" : "Q");
    };
    if (!eqOn.get())
        ImGui::BeginDisabled();
    if (eqEditor.draw(cw, 150.0f * z, scEQEditor::defaultColors(), eqOn.get(), nullptr, 0, "##waspEq")) {
        for (int b = 0; b < 5; b++) {
            eqFreq[b] = eqEditor.bands[b].freqHz;
            eqGain[b] = eqEditor.bands[b].gainDb;
            eqShape[b] = eqEditor.bands[b].shape;
        }
    }
    if (!eqOn.get())
        ImGui::EndDisabled();
    ImGui::TextColored(ImColor(scBoxPal::textDim), "Drag the bands;\nright-click one for values.");
    ImGui::Spacing();
    ui.sectionHeader("Saturation", cw, &satOn);
    if (!satOn.get())
        ImGui::BeginDisabled();
    ui.slider(satDrive, "Drive", cw, "%.1f dB");
    ui.slider(satBias, "Bias", cw, "%.2f");
    ui.slider(satTone, "Tone", cw, "%.0f Hz", true);
    ui.slider(satOutput, "Output", cw, "%+.1f dB");
    ui.slider(satMix, "Mix", cw, "%.2f");
    if (!satOn.get())
        ImGui::EndDisabled();
    nextCol();
    ui.sectionHeader("Echo", cw, &echoOn);
    if (!echoOn.get())
        ImGui::BeginDisabled();
    ui.toggle(echoBeats, "Sync to tempo");
    if (echoBeats.get()) {
        static const std::vector<std::pair<const char *, float>> notes = {
            {"1/32", 0.125f}, {"1/16T", 1.0f / 6.0f}, {"1/16", 0.25f}, {"1/8T", 1.0f / 3.0f}, {"1/16D", 0.375f},
            {"1/8", 0.5f},    {"1/4T", 2.0f / 3.0f},  {"1/8D", 0.75f}, {"1/4", 1.0f},        {"1/2T", 4.0f / 3.0f},
            {"1/4D", 1.5f},   {"1/2", 2.0f},          {"1/2D", 3.0f},  {"1 bar", 4.0f}};
        int k = 0;
        for (int i = 0; i < (int)notes.size(); i++)
            if (std::abs(notes[i].second - echoBeatVal.get()) < std::abs(notes[k].second - echoBeatVal.get()))
                k = i;
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Delay");
        controls.mark(echoBeatVal.getEscapedName());
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + ui.labelW * z);
        ImGui::SetNextItemWidth(cw - ui.labelW * z);
        if (ImGui::SliderInt("##echoNote", &k, 0, (int)notes.size() - 1, notes[k].first))
            echoBeatVal = notes[k].second;
        controls.menu(echoBeatVal.getEscapedName());
    } else {
        ui.slider(echoDelay, "Delay", cw, "%.3f s", true);
    }
    ui.slider(echoFeed, "Feedback", cw, "%.2f");
    ui.slider(echoCutoff, "Cutoff", cw, "%.0f (note)");
    ui.slider(echoResonance, "Resonance", cw, "%.2f");
    ui.combo(echoFilter, "Filter", cw);
    ui.slider(echoPingPong, "Ping-pong", cw, "%.2f");
    ui.slider(echoMix, "Mix", cw, "%.2f");
    if (!echoOn.get())
        ImGui::EndDisabled();
    nextCol();
    ui.sectionHeader("Reverb", cw, &rvbOn);
    if (!rvbOn.get())
        ImGui::BeginDisabled();
    ui.slider(rvbMix, "Mix", cw, "%.2f");
    ui.slider(rvbDecay, "Decay", cw, "%.2f s", true);
    ui.slider(rvbSize, "Size", cw, "%.1f");
    ui.slider(rvbPredelay, "Predelay", cw, "%.0f ms");
    ui.slider(rvbLate, "Late", cw, "%.2f");
    ui.slider(rvbSpread, "Spread", cw, "%+.2f");
    if (!rvbOn.get())
        ImGui::EndDisabled();
    nextCol();
    ui.sectionHeader("Reverb Tone", cw);
    if (!rvbOn.get())
        ImGui::BeginDisabled();
    ui.slider(rvbLowpass, "Lowpass", cw, "%.0f Hz", true);
    ui.slider(rvbHiDamp, "Hi Damp", cw, "%.1f dB");
    ui.slider(rvbLoDamp, "Lo Damp", cw, "%.1f dB");
    ui.slider(rvbModRate, "Mod Rate", cw, "%.3f Hz", true);
    ui.slider(rvbSpin, "Spin", cw, "%.2f");
    ui.slider(rvbWander, "Wander", cw, "%.2f");
    if (!rvbOn.get())
        ImGui::EndDisabled();
    ImGui::EndGroup();
    ImGui::TextColored(ImColor(scBoxPal::textDim),
                       "WaspBox -> Saturation -> EQ -> Echo -> Reverb (MixerPro's), at the Channels count.");
}

// ── Saving ──────────────────────────────────────────────────────────────────

inline ofJson scWaspBox::captureControls() const {
    ofJson j = ofJson::object();
    for (const auto &c : controls)
        j[c.key] = c.save();
    return j;
}

inline void scWaspBox::presetSave(ofJson &json) {
    scSynthdef::presetSave(json);
    json["waspBoxPublished"] = std::vector<std::string>(published.begin(), published.end());
    // a panel control moved by "Modulate": its own value, not where the LFO had it
    mod.patchBases(json);
    ofJson c = captureControls();
    mod.patchBases(c);
    json["waspBoxControls"] = c;
    mod.save(json, "waspMod");
    mod.saveLfoOutputs(json);
    controls.savePublished(json, "waspBoxControlsPublished");
    timeline.save(json, "waspBoxTimeline");
}

inline void scWaspBox::loadBeforeConnections(ofJson &json) {
    scSynthdef::loadBeforeConnections(json);
    published.clear();
    if (json.contains("waspBoxPublished") && json["waspBoxPublished"].is_array())
        for (auto &k : json["waspBoxPublished"])
            if (k.is_string())
                published.insert(k.get<std::string>());
    compact(pins.get());
    mod.loadLfoOutputs(json);
    controls.loadPublished(json, "waspBoxControlsPublished");
    timeline.load(json, "waspBoxTimeline");
}

inline void scWaspBox::presetRecallAfterSettingParameters(ofJson &json) {
    restoring = true;
    // a preset from before modulation and effects: none of either
    const ofJson &saved = json.contains("waspBoxControls") && json["waspBoxControls"].is_object()
                              ? json["waspBoxControls"]
                              : initial;
    for (auto &c : controls) {
        if (saved.contains(c.key))
            c.load(saved[c.key]);
        else if (initial.contains(c.key))
            c.load(initial[c.key]);
    }
    if (json.contains("waspModMatrix")) {
        mod.load(json, "waspMod");
    } else {
        mod.lfoCount = mod.envCount = mod.extCount = 0;
        std::fill(mod.matrix.begin(), mod.matrix.end(), 0.0f);
        mod.loadParamsJson(ofJson::array());
    }
    restoring = false;
    mod.afterLoad();
    mod.refresh();
    mod.sendMatrix();
    stagesDirty = true;
}
