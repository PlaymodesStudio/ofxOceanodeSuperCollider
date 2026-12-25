//
//  scPolycombBetaBoxFx.inl
//  ofxOceanodeSuperCollider
//
//  scPolycombBetaBox's effect stages (included by scPolycombBetaBox.h;
//  header-only, so the app projects need no new file): after the synth,
//
//      Compressor -> EQ -> Echo -> Reverb
//      mixerProComp<C>, mixerProEQ<C>, mixerProEcho<C> (Echo Model 0) or
//      PCEchoR<C> (Echo Model 1, the PolyComb 1.7 ensemble's delay),
//      mixerProRvb<C>, at the node's Channels count
//
//  The controls are PolyCombBox's for these four stages (scPolyComb.cpp):
//  the same names, ranges, defaults and SynthDef control mapping, so a value
//  means the same in both nodes and a bank slot written for one reads the
//  same in the other. They are this node's own (C++), not SynthDef controls:
//  they are not in scPolycombBetaBoxData.h, and tools/polycombbeta/bank.py
//  mirrors this list in FX_CONTROLS (python3 tools/polycombbeta/bank.py
//  --check-node compares the two). All off by default.
//
//  The stages follow shared/scFxChain.h: a stage's synth is made the first
//  time it is on (configured in its /s_new), turned off it rings out and is
//  paused, and the synth writes into the first running stage.
//

// ── Controls ─────────────────────────────────────────────────────────────────

inline void scPolycombBetaBox::setupEffects() {
    auto toStages = [this]() { stagesDirty = true; };
    compOn.set("Comp On", false); reg(compOn, toStages);
    compThreshold.set("Comp Threshold", -18.0f, -60.0f, 0.0f);
    compRatio.set("Comp Ratio", 3.0f, 1.0f, 20.0f);
    compKnee.set("Comp Knee", 6.0f, 0.0f, 48.0f);
    compAttack.set("Comp Attack", 10.0f, 0.1f, 200.0f);
    compRelease.set("Comp Release", 150.0f, 5.0f, 2000.0f);
    compMakeup.set("Comp Makeup", 0.0f, -24.0f, 24.0f);
    compAuto.set("Comp Auto Makeup", false);
    compRms.set("Comp RMS", 0.0f, 0.0f, 1.0f);
    compHpf.set("Comp SC HPF", 20.0f, 20.0f, 1000.0f);
    compMix.set("Comp Mix", 1.0f, 0.0f, 1.0f);
    for(auto* p : {&compThreshold, &compRatio, &compKnee, &compAttack, &compRelease,
                   &compMakeup, &compRms, &compHpf, &compMix}) reg(*p, toStages);
    reg(compAuto, toStages);

    eqOn.set("EQ On", false); reg(eqOn, toStages);
    {
        const char* names[5] = {"Low", "Lo Mid", "Mid", "Hi Mid", "High"};
        const float freqs[5] = {80, 250, 1000, 4000, 12000};
        for(int b = 0; b < 5; b++) {
            const bool shelf = scEQEditor::isShelf(b);
            eqGain[b].set(std::string("EQ ") + names[b], 0.0f, -24.0f, 24.0f);
            eqFreq[b].set(std::string("EQ ") + names[b] + " Freq", freqs[b], 20.0f, 20000.0f);
            eqShape[b].set(std::string("EQ ") + names[b] + (shelf ? " Slope" : " Q"), 1.0f, 0.1f, shelf ? 4.0f : 20.0f);
            for(auto* p : {&eqGain[b], &eqFreq[b], &eqShape[b]}) reg(*p, toStages);
        }
    }

    echoOn.set("Echo On", false); reg(echoOn, toStages);
    echoDelay.set("Echo Delay", 0.375f, 0.005f, 4.0f);
    echoBeats.set("Echo Sync", true);
    echoBeatVal.set("Echo Beats", 0.75f, 0.0625f, 4.0f);
    echoFeed.set("Echo Feed", 0.45f, 0.0f, 0.98f);
    echoCutoff.set("Echo Cutoff", 84.0f, 12.0f, 130.0f);
    echoResonance.set("Echo Resonance", 0.2f, 0.0f, 0.9f);
    echoFilter.set("Echo Filter", 0, 0, 3);
    echoPingPong.set("Echo Ping-pong", 0.5f, 0.0f, 1.0f);
    echoMix.set("Echo Mix", 0.3f, 0.0f, 1.0f);
    for(auto* p : {&echoDelay, &echoBeatVal, &echoFeed, &echoCutoff, &echoResonance, &echoPingPong, &echoMix})
        reg(*p, toStages);
    reg(echoBeats, toStages);
    reg(echoFilter, toStages);
    // the PolyComb 1.7 ensemble's own delay as a second model (PCEchoR): its
    // lowpass (Hz) and resonance, its highpass (Hz), the L / R time offset
    echoModel.set("Echo Model", 0, 0, 1);
    reg(echoModel, toStages);   // another SynthDef: updateStages makes the stage again
    echoHi.set("Echo Hi", 6000.0f, 20.0f, 20000.0f);
    echoLo.set("Echo Lo", 40.0f, 1.0f, 4000.0f);
    echoRes.set("Echo Res", 0.0f, -1.0f, 0.98f);
    echoSpread.set("Echo Spread", 0.0f, -0.33f, 0.33f);
    for(auto* p : {&echoHi, &echoLo, &echoRes, &echoSpread}) reg(*p, toStages);
    dropdowns.set(echoModel.getEscapedName(), {"MixerPro", "PolyComb 1.7"});
    dropdowns.set(echoFilter.getEscapedName(), {"LowPass", "HighPass", "BandPass", "PeakEQ"});

    rvbOn.set("Reverb On", false); reg(rvbOn, toStages);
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
    for(auto* p : {&rvbMix, &rvbDecay, &rvbSize, &rvbPredelay, &rvbLate, &rvbSpread, &rvbLowpass,
                   &rvbHiDamp, &rvbLoDamp, &rvbModRate, &rvbSpin, &rvbWander}) reg(*p, toStages);

    // On switches whose DSP crossfades a fractional \on: in a snapshot morph
    // they fade instead of switching at the midpoint
    for(auto* on : {&compOn, &eqOn, &echoOn, &rvbOn}) snaps.morph.bypass(*on);
}

// ── Stages ───────────────────────────────────────────────────────────────────

inline float scPolycombBetaBox::stageOn(int s) const {
    return snaps.morph.activation(s == StComp ? compOn : s == StEq ? eqOn : s == StEcho ? echoOn : rvbOn);
}

inline std::string scPolycombBetaBox::stageDef(int s, int channelCount) const {
    static const char* names[NumStages] = {"mixerProComp", "mixerProEQ", "mixerProEcho", "mixerProRvb"};
    if(s == StEcho && echoModel.get() == 1) return "PCEchoR" + ofToString(channelCount);
    return names[s] + ofToString(channelCount);
}

inline float scPolycombBetaBox::echoDelaySec() const {
    if(!echoBeats.get()) return ofClamp(echoDelay.get(), 0.005f, 4.0f);
    return ofClamp(echoBeatVal.get() * 60.0f / std::max(1.0f, bpm), 0.005f, 4.0f);
}

// seconds a stage rings after it is turned off
inline float scPolycombBetaBox::stageTail(int s) const {
    if(s == StEq) return 0.0f;
    if(s == StComp) return 0.04f;
    if(s == StEcho) {
        const float feed = ofClamp(echoFeed.get(), 0.0f, 0.98f);
        const float repeats = feed > 0.001f ? std::log(0.001f) / std::log(feed) : 0.0f;
        return std::min(30.0f, echoDelaySec() * (repeats + 1.0f) + 0.2f);
    }
    return std::min(30.0f, rvbDecay.get() + rvbPredelay.get() * 0.001f + 0.3f);
}

// A stage's controls, as PolyCombBox sends them (only what changed since this synth's last send)
inline void scPolycombBetaBox::sendStage(int s, ofxSCSynth* x, ofxSCServer* server, State& st) {
    if(!x) return;
    scSynthControlBatch c(x, server, st.fx[s].synth == x ? &st.fx[s].sent : nullptr);
    const float on = stageOn(s);
    if(s == StComp) {
        c.set("threshold", compThreshold.get()); c.set("ratio", compRatio.get());
        c.set("knee", compKnee.get()); c.set("attack", compAttack.get());
        c.set("release", compRelease.get()); c.set("makeup", compMakeup.get());
        c.set("automakeup", compAuto.get() ? 1.0f : 0.0f); c.set("rms", compRms.get());
        c.set("schpf", compHpf.get()); c.set("mix", compMix.get()); c.set("on", on);
        // its gain reduction, for the window's meter (-1: written nowhere)
        c.set("grBus", scLive::bus(server, st.meter) ? (float)st.meter->index : -1.0f);
    } else if(s == StEq) {
        // mixerProEQ: gains dB, freqs Hz, shelves bNslope (= 1/S), peaks bNrq (= 1/Q)
        for(int b = 0; b < 5; b++) {
            // the bands' gains fade with EQ On (0 dB: the exact dry signal)
            const std::string k = "b" + ofToString(b + 1);
            c.set(k + "gain", eqGain[b].get() * on);
            c.set(k + "freq", eqFreq[b].get());
            if(scEQEditor::isShelf(b)) c.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(eqShape[b].get(), eqGain[b].get() * on));
            else c.set(k + "rq", 1.0f / std::max(0.01f, eqShape[b].get()));
        }
    } else if(s == StEcho && echoModel.get() == 1) {
        c.set("delay", echoDelaySec());
        c.set("spread", echoSpread.get());
        c.set("feed", ofClamp(echoFeed.get(), 0.0f, 0.98f));
        c.set("hi", echoHi.get());
        c.set("lo", echoLo.get());
        c.set("res", echoRes.get());
        c.set("mix", ofClamp(echoMix.get(), 0.0f, 1.0f));
        c.set("on", on);
    } else if(s == StEcho) {
        c.set("delay", echoDelaySec());
        c.set("feed", ofClamp(echoFeed.get(), 0.0f, 0.98f));
        c.set("cutoff", ofClamp(echoCutoff.get(), 12.0f, 130.0f));
        c.set("resonance", ofClamp(echoResonance.get(), 0.0f, 0.9f));
        c.set("filtertype", (float)ofClamp(echoFilter.get(), 0, 3));
        c.set("pingpong", ofClamp(echoPingPong.get(), 0.0f, 1.0f));
        c.set("mix", ofClamp(echoMix.get(), 0.0f, 1.0f));
        c.set("on", on);
    } else {
        c.set("mix", ofClamp(rvbMix.get(), 0.0f, 1.0f));
        c.set("decay", std::max(0.05f, rvbDecay.get()));
        c.set("size", ofClamp(rvbSize.get(), 0.0f, 60.0f));
        c.set("predelay", ofClamp(rvbPredelay.get(), 0.0f, 500.0f));
        c.set("position", ofClamp(rvbLate.get(), 0.0f, 1.0f));
        c.set("spread", ofClamp(rvbSpread.get(), -1.0f, 1.0f));
        c.set("lowpass", ofClamp(rvbLowpass.get(), 20.0f, 20000.0f));
        c.set("highdamp", ofClamp(rvbHiDamp.get(), 0.0f, 60.0f));
        c.set("lowdamp", ofClamp(rvbLoDamp.get(), 0.0f, 60.0f));
        c.set("modfreq", ofClamp(rvbModRate.get(), 0.001f, 20.0f));
        c.set("spin", ofClamp(rvbSpin.get(), 0.0f, 20.0f));
        c.set("wander", ofClamp(rvbWander.get(), 0.0f, 20.0f));
        c.set("on", on);
    }
    c.send();
}

// Starts, updates and tails off the stages, then routes the chain (shared/scFxChain.h)
inline void scPolycombBetaBox::updateStages(ofxSCServer* server, State& st) {
    if(!st.created) return;
    // A stage whose SynthDef is another now (Echo Model): its synth goes,
    // and the chain below makes the new one. Until the server confirms it the
    // route skips the stage.
    for(int s = 0; s < NumStages; s++) {
        auto& f = st.fx[s];
        if(!f.synth || f.def == stageDef(s, st.builtChannels)) continue;
        f.synth->free(); delete f.synth; f.synth = nullptr;
        f.running = false; f.offAt = -1.0f; f.sent.clear(); f.def.clear();
    }
    scFxChain::Stages h;
    h.count = NumStages; h.channels = st.builtChannels; h.out = st.out; h.noOnControl = StEq;
    h.on = [this](int s){ return stageOn(s); };
    h.def = [this, &st](int s){ st.fx[s].def = stageDef(s, st.builtChannels); return st.fx[s].def; };
    h.send = [this, server, &st](int s, ofxSCSynth* x){ sendStage(s, x, server, st); };
    h.tail = [this](int s){ return stageTail(s); };
    h.group = [&st](int s){ return st.groups[SlFx + s]->nodeID; };
    h.ready = [this, server]{ return scFxDefinitionsReady(servers, server); };
    scFxChain::update(server, st.fx, h);
    routeChain(st);
}

// the sound (its out synth) -> the running stages -> out
inline void scPolycombBetaBox::routeChain(State& st) {
    const int head = scFxChain::route(st.fx, std::max(0, st.out));
    if(st.outSynth) st.outSynth->set("out", head);
}

// Each frame: a stage waiting for its SynthDefs or for the server's answer
// enters the chain; one whose tail has rung out leaves it and is paused; the
// compressor's gain reduction is read for the window.
inline void scPolycombBetaBox::serviceStages() {
    const float now = ofGetElapsedTimef();
    for(auto& [server, st] : states) {
        if(!st.created) continue;
        if(scFxAwaitingRoute(st.fx, server, [this](int stage){ return stageOn(stage) > 0; },
                             scFxDefinitionsReady(servers, server)))
            updateStages(server, st);
        for(auto& f : st.fx) {
            if(f.offAt < 0.0f || now < f.offAt) continue;
            f.offAt = -1.0f; f.running = false; routeChain(st);
            if(f.synth) f.synth->run(false);
        }
    }
    reduction = 0.0f;
    if(!show.get()) return;
    for(auto& [server, st] : states) {
        if(!st.created || !st.fx[StComp].running || !scLive::bus(server, st.meter)) continue;
        if(!st.meter->readValues.empty()) reduction = st.meter->readValues[0];
        if(now >= nextMeterRead || now < nextMeterRead - 1.0f) {
            nextMeterRead = now + 1.0f / 30.0f;
            server->requestControlValues(st.meter->index, 1);
        }
        break;
    }
}

// ── The Effects tab ──────────────────────────────────────────────────────────
// Five columns in running order: Compressor, EQ, Echo, Reverb, Reverb Tone.

// MixerPro's transfer curve and reduction meter, then the compressor's controls
inline void scPolycombBetaBox::drawCompressor(float cw) {
    const float z = scBoxLayout::zoom();
    const ImU32 amber = IM_COL32(255, 190, 90, 255);
    ui.sectionHeader("Compressor", cw, &compOn, amber);
    const bool enabled = compOn.get();
    const float side = std::max(40.0f * z, std::min(cw - 18.0f * z, 150.0f * z));
    const ImVec2 p0 = ImGui::GetCursorScreenPos(), p1(p0.x + side, p0.y + side);
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(20, 20, 24, 255), 3 * z);
    auto px = [&](float db){ return p0.x + (db + 60) / 60 * side; };
    auto py = [&](float db){ return p1.y - (ofClamp(db, -60.0f, 0.0f) + 60) / 60 * side; };
    for(int g = -48; g < 0; g += 12) {
        dl->AddLine(ImVec2(px(g), p0.y), ImVec2(px(g), p1.y), IM_COL32(45, 45, 52, 255));
        dl->AddLine(ImVec2(p0.x, py(g)), ImVec2(p1.x, py(g)), IM_COL32(45, 45, 52, 255));
    }
    dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p0.y), IM_COL32(70, 70, 80, 255));
    const float thr = compThreshold.get(), knee = std::max(0.01f, compKnee.get());
    const float slope = 1 - 1 / std::max(1.0f, compRatio.get());
    auto grAt = [&](float x) {
        const float over = x - thr, xk = ofClamp(over + knee * 0.5f, 0.0f, knee);
        return std::min(40.0f, slope * (xk * xk / (2 * knee) + std::max(0.0f, over - knee * 0.5f)));
    };
    const float makeup = compMakeup.get() + (compAuto.get() ? 0.5f * grAt(0) : 0);
    ImVec2 prev;
    for(int i = 0; i <= 120; i++) {
        const float x = -60 + i * 0.5f;
        const ImVec2 pt(px(x), py(enabled ? x - grAt(x) + makeup : x));
        if(i) dl->AddLine(prev, pt, amber, 2 * z);
        prev = pt;
    }
    dl->AddLine(ImVec2(px(thr), p0.y), ImVec2(px(thr), p1.y), IM_COL32(255, 190, 90, 70));
    dl->AddText(ImVec2(p0.x + 4 * z, p0.y + 2 * z), scBoxPal::textDim, "out");
    dl->AddText(ImVec2(p1.x - 18 * z, p1.y - 16 * z), scBoxPal::textDim, "in");
    ImGui::Dummy(ImVec2(side, side)); ImGui::SameLine(0, 6 * z);
    const ImVec2 m = ImGui::GetCursorScreenPos();
    const float gr = enabled ? std::max(0.0f, reduction) : 0.0f;
    dl->AddRectFilled(m, ImVec2(m.x + 10 * z, m.y + side), IM_COL32(20, 20, 24, 255), 2 * z);
    dl->AddRectFilled(m, ImVec2(m.x + 10 * z, m.y + side * ofClamp(gr / 24, 0.0f, 1.0f)), IM_COL32(255, 200, 80, 255), 2 * z);
    for(int g = 6; g < 24; g += 6) dl->AddLine(ImVec2(m.x, m.y + side * g / 24), ImVec2(m.x + 10 * z, m.y + side * g / 24), IM_COL32(60, 60, 68, 255));
    ImGui::Dummy(ImVec2(10 * z, side));
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Gain reduction %.1f dB (scale 0..24 dB)", gr);
    if(!enabled) ImGui::BeginDisabled();
    ui.slider(compThreshold, "Threshold", cw, "%.1f dB");
    ui.slider(compRatio, "Ratio", cw, "%.1f : 1", true);
    ui.slider(compKnee, "Knee", cw, "%.1f dB");
    ui.slider(compMakeup, "Makeup", cw, "%.1f dB");
    ui.toggle(compAuto, "Auto makeup");
    ui.slider(compAttack, "Attack", cw, "%.1f ms", true);
    ui.slider(compRelease, "Release", cw, "%.0f ms", true);
    ui.slider(compRms, "Peak/RMS", cw, "%.2f");
    ui.slider(compHpf, "SC HPF", cw, "%.0f Hz", true);
    ui.slider(compMix, "Mix", cw, "%.2f");
    if(!enabled) ImGui::EndDisabled();
}

inline void scPolycombBetaBox::drawEffectsTab(float w) {
    const float z = scBoxLayout::zoom();
    const float cw = scBoxLayout::colW(w, 5);
    ui.labelW = 70;
    ImGui::BeginGroup();
    drawCompressor(cw);
    scBoxLayout::nextCol();

    // EQ: the shared editor
    ui.sectionHeader("EQ", cw, &eqOn);
    for(int b = 0; b < 5; b++) eqEditor.bands[b] = {eqFreq[b].get(), eqGain[b].get(), eqShape[b].get()};
    eqEditor.dbRange = 24.0f; eqEditor.gainLimit = 24.0f;
    eqEditor.qMin = 0.1f; eqEditor.qMax = 20.0f; eqEditor.slopeMin = 0.1f; eqEditor.slopeMax = 4.0f;
    float sr = 48000.0f;
    for(auto* sm : servers) if(sm && sm->getServer()) { sr = (float)serverManager::getSampleRateForServer(sm->getServer()); break; }
    eqEditor.recompute(sr > 0 ? sr : 48000.0f);
    eqEditor.bandMenu = [this](int b) {
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        auto value = [this](ofParameter<float>& p, const char* label) {
            float v = p.get();
            ImGui::SetNextItemWidth(160.0f * scBoxLayout::zoom());
            if(ImGui::InputFloat(label, &v, 0, 0, "%.3f")) p.set(ofClamp(v, p.getMin(), p.getMax()));
            const auto key = p.getEscapedName();
            const bool pub = controls.published.count(key) != 0;
            if(ImGui::MenuItem((std::string(pub ? "Unpublish " : "Publish ") + label).c_str(), nullptr, false, !controls.connected(key))) {
                if(pub) controls.unpublish(key); else controls.publish(key);
            }
        };
        value(eqFreq[b], "Freq (Hz)");
        value(eqGain[b], "Gain (dB)");
        value(eqShape[b], scEQEditor::isShelf(b) ? "Slope" : "Q");
    };
    if(!eqOn.get()) ImGui::BeginDisabled();
    if(eqEditor.draw(cw, 150.0f * z, scEQEditor::defaultColors(), eqOn.get(), nullptr, 0, "##pcbetaEq")) {
        for(int b = 0; b < 5; b++) {
            eqFreq[b] = eqEditor.bands[b].freqHz;
            eqGain[b] = eqEditor.bands[b].gainDb;
            eqShape[b] = eqEditor.bands[b].shape;
        }
    }
    if(!eqOn.get()) ImGui::EndDisabled();
    ImGui::TextColored(ImColor(scBoxPal::textDim), "Drag the bands;\nright-click one for values.");
    scBoxLayout::nextCol();

    ui.sectionHeader("Echo", cw, &echoOn);
    if(!echoOn.get()) ImGui::BeginDisabled();
    ui.combo(echoModel, "Model", cw);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("MixerPro: the shared echo. PolyComb 1.7: the ensemble's own delay\n"
                                                 "(a resonant lowpass and a highpass in the loop, L / R lines).");
    const bool original = echoModel.get() == 1;
    ui.toggle(echoBeats, "Sync to tempo");
    if(echoBeats.get()) {
        static const std::vector<std::pair<const char*, float>> notes = {
            {"1/32", 0.125f}, {"1/16T", 1.0f / 6.0f}, {"1/16", 0.25f}, {"1/8T", 1.0f / 3.0f}, {"1/16D", 0.375f},
            {"1/8", 0.5f}, {"1/4T", 2.0f / 3.0f}, {"1/8D", 0.75f}, {"1/4", 1.0f}, {"1/2T", 4.0f / 3.0f},
            {"1/4D", 1.5f}, {"1/2", 2.0f}, {"1/2D", 3.0f}, {"1 bar", 4.0f}};
        int k = 0;
        for(int i = 0; i < (int)notes.size(); i++)
            if(std::abs(notes[i].second - echoBeatVal.get()) < std::abs(notes[k].second - echoBeatVal.get())) k = i;
        const std::string key = echoBeatVal.getEscapedName();
        ui.labelled("Delay", key, cw);
        // (the stored value is in beats: a bank may hold any length, shown as the nearest note)
        if(ImGui::SliderInt("##pcbetaEchoNote", &k, 0, (int)notes.size() - 1, notes[k].first)) echoBeatVal = notes[k].second;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%.4f beats = %.3f s at %.1f bpm", echoBeatVal.get(), echoDelaySec(), bpm);
        controls.menu(key);
    } else {
        ui.slider(echoDelay, "Delay", cw, "%.3f s", true);
    }
    ui.slider(echoFeed, "Feedback", cw, "%.2f");
    if(original) {
        ui.slider(echoHi, "Hi", cw, "%.0f Hz", true);
        ui.slider(echoRes, "Res", cw, "%.2f");
        ui.slider(echoLo, "Lo", cw, "%.0f Hz", true);
        ui.slider(echoSpread, "L / R", cw, "%+.2f");
    } else {
        ui.slider(echoCutoff, "Cutoff", cw, "%.0f (note)");
        ui.slider(echoResonance, "Resonance", cw, "%.2f");
        ui.combo(echoFilter, "Filter", cw);
        ui.slider(echoPingPong, "Ping-pong", cw, "%.2f");
    }
    ui.slider(echoMix, "Mix", cw, "%.2f");
    if(!echoOn.get()) ImGui::EndDisabled();
    scBoxLayout::nextCol();

    ui.sectionHeader("Reverb", cw, &rvbOn);
    if(!rvbOn.get()) ImGui::BeginDisabled();
    ui.slider(rvbMix, "Mix", cw, "%.2f");
    ui.slider(rvbDecay, "Decay", cw, "%.2f s", true);
    ui.slider(rvbSize, "Size", cw, "%.1f");
    ui.slider(rvbPredelay, "Predelay", cw, "%.0f ms");
    ui.slider(rvbLate, "Late", cw, "%.2f");
    ui.slider(rvbSpread, "Spread", cw, "%+.2f");
    if(!rvbOn.get()) ImGui::EndDisabled();
    scBoxLayout::nextCol();

    ui.sectionHeader("Reverb Tone", cw);
    if(!rvbOn.get()) ImGui::BeginDisabled();
    ui.slider(rvbLowpass, "Lowpass", cw, "%.0f Hz", true);
    ui.slider(rvbHiDamp, "Hi Damp", cw, "%.1f dB");
    ui.slider(rvbLoDamp, "Lo Damp", cw, "%.1f dB");
    ui.slider(rvbModRate, "Mod Rate", cw, "%.3f Hz", true);
    ui.slider(rvbSpin, "Spin", cw, "%.2f");
    ui.slider(rvbWander, "Wander", cw, "%.2f");
    if(!rvbOn.get()) ImGui::EndDisabled();
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::TextColored(ImColor(scBoxPal::textDim),
                       "The instrument -> Compressor -> EQ -> Echo -> Reverb, at the node's Channels. The same controls as PolyCombBox's.");
}
