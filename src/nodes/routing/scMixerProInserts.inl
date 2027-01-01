//
//  scMixerProInserts.inl
//  ofxOceanodeSuperCollider
//
//  scMixerPro: the strips' inserts (HP, Comp, Sat, Echo, Rvb, Width), their timers and
//  sends, the sidechain routing and keys, and running / pausing with the node.
//  Part of scMixerPro.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

// ── Strip inserts (HP, Comp, Sat, Echo, Rvb, Width) ───────────────────────────────

ofParameter<bool>& scMixerPro::fxSwitch(Track& tr, int k) {
    switch(k) {
        case FX_HP:   return tr.hp;
        case FX_COMP: return tr.comp;
        case FX_SAT:  return tr.sat;
        case FX_ECHO: return tr.echo;
        case FX_WIDE: return tr.wide;
        default:      return tr.rvb;
    }
}

void scMixerPro::sendFx(Track& tr, int k) {
    switch(k) {
        case FX_HP:   sendHP(tr); break;
        case FX_COMP: sendComp(tr); break;
        case FX_SAT:  sendSat(tr); break;
        case FX_ECHO: sendEcho(tr); break;
        case FX_WIDE: sendWide(tr); break;
        default:      sendRvb(tr); break;
    }
}

// Switched on: create (first time) or resume, and route through it.
// Switched off: \on 0 (HP / Comp / Sat fade to dry, Echo / Rvb stop feeding
// their loop), and update() pauses it and routes around it once faded or
// rung out.
void scMixerPro::updateFx(Track& tr, int k) {
    if(!tr.synth || !tr.liveServer) return;   // applied when the synth is created
    ofxSCServer* server = tr.liveServer;
    FxStage& f = tr.fx[k];

    if(!fxSwitch(tr, k).get()) {
        if(f.synth && f.running && f.offAt < 0.0f) {
            f.offAt = ofGetElapsedTimef() + fxOffDelay(tr, k);
            sendFx(tr, k);   // on 0
        }
        return;
    }

    f.offAt = -1.0f;
    if(!f.bus) f.bus = new ofxSCBus(RATE_AUDIO, currentChannels, server);
    if(!f.synth) {
        ofxSCSynth* before = chainSynthAfter(tr, fxPos(k));
        f.synth = new ofxSCSynth(fxDefBase(k) + ofToString(currentChannels), server);
        f.synth->set("in", stageInput(tr, fxPos(k)));
        f.synth->set("out", f.bus->index);
        sendFx(tr, k);   // stored as /s_new arguments
        f.synth->createAndRun(2, before->nodeID, getActive());   // addBefore
        f.madeAt = ofGetElapsedTimef();
        orderInsertBefore(server, f.synth, before);
    } else {
        sendFx(tr, k);   // on 1: fades back in from where it was paused
        if(!f.running && getActive()) f.synth->run(true);
    }
    f.running = true;
    applyInputRouting(tr);
}

// How long a switched-off insert keeps running before it is paused
float scMixerPro::fxOffDelay(const Track& tr, int k) const {
    if(k == FX_RVB) return rvbTail(tr);
    if(k == FX_ECHO) {
        // repeats down to -60 dB: 60 / (-20 log10 feed) of them
        const float fb = ofClamp(tr.echoFeed.get(), 0.0f, 0.98f);
        const float repeats = fb < 0.01f ? 1.0f : std::min(200.0f, 3.0f / -std::log10(fb));
        return std::min(30.0f, echoDelaySec(tr) * (repeats + 1.0f) + 0.2f);
    }
    return 0.15f;
}

// How long a switched-off reverb keeps running: its tail down to -60 dB
float scMixerPro::rvbTail(const Track& tr) const {
    return std::min(30.0f, tr.rvbDecay.get() + tr.rvbPredelay.get() * 0.001f + 0.3f);
}

// Echo delay: seconds, or a note value (beats) at the node's tempo (max 4 s)
float scMixerPro::echoDelaySec(const Track& tr) const {
    if(!tr.echoBeats.get()) return ofClamp(tr.echoTime.get(), 0.005f, 4.0f);
    return ofClamp(tr.echoBeatVal.get() * 60.0f / std::max(1.0f, currentBpm), 0.005f, 4.0f);
}

void scMixerPro::setBpm(float bpm) {
    currentBpm = bpm;
    for(Track* tr : allStrips()) if(tr->echoBeats.get()) sendEcho(*tr);
}

void scMixerPro::processFxTimers() {
    const float now = ofGetElapsedTimef();
    for(Track* tr : allStrips()) {
        // An insert whose node the server does not have (its /s_new was lost
        // or refused, or the node was freed): routed through, it would silence
        // the strip, and its controls would go nowhere. Forget it; one that
        // is switched on is made again (twice at most, then switched off). Only
        // while the track synth itself is confirmed: then the server's node
        // notifications are reaching us.
        if(tr->synth && tr->liveServer && tr->synth->isCreated()) {
            for(int k = 0; k < FX_COUNT; k++) {
                FxStage& f = tr->fx[k];
                if(!f.synth) continue;
                if(f.synth->isCreated()) { f.revived = 0; continue; }
                const bool ended = f.synth->hasEnded();
                if(!ended && (f.madeAt < 0.0f || now - f.madeAt < 3.0f)) continue;
                const bool again = fxSwitch(*tr, k).get() && f.revived < 2;
                ofLogWarning("scMixerPro") << "\"" << tr->name << "\": the " << fxDefBase(k) << " insert (node "
                                           << f.synth->nodeID << ") " << (ended ? "ended on the server" : "was never created by the server")
                                           << (again ? "; making it again" : "; bypassed");
                orderRemove(tr->liveServer, f.synth);
                if(!ended) f.synth->free();   // in case it does exist: never two of them
                delete f.synth;
                f.synth = nullptr;
                f.running = false;
                f.offAt = -1.0f;
                f.madeAt = -1.0f;
                if(again) { f.revived++; updateFx(*tr, k); }
                else {
                    // given up: the switch shows it (not an insert that looks on and does nothing)
                    f.revived = 0;
                    applyInputRouting(*tr);
                    if(fxSwitch(*tr, k).get()) fxSwitch(*tr, k).set(false);
                }
            }
        }
        for(FxStage& f : tr->fx) {
            if(f.offAt < 0.0f || now < f.offAt) continue;
            f.offAt = -1.0f;
            if(!f.synth || !f.running || !tr->synth) continue;
            f.running = false;
            applyInputRouting(*tr);   // around it first, then pause: no gap
            f.synth->run(false);
        }
    }
    // Master stages: the same, then the master itself when nothing is left
    for(auto& [server, state] : serverStates) {
        MasterRuntime& m = state.master;
        bool changed = false;
        for(FxStage& f : m.st) {
            if(f.offAt < 0.0f || now < f.offAt) continue;
            f.offAt = -1.0f;
            if(!f.synth || !f.running) continue;
            f.running = false;
            changed = true;
        }
        if(!changed) continue;
        masterRouting(server);
        for(FxStage& f : m.st) if(f.synth && !f.running) f.synth->run(false);
        updateMaster(server);   // deactivates the master once every stage is off
    }
}

void scMixerPro::sendHP(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_HP].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("freq", ofClamp(tr.hpFreq.get(), 10.0f, 20000.0f));
    controls.set("slope", tr.hp24.get() ? 1.0f : 0.0f);
    controls.set("on", (tr.hp.get() && tr.fx[FX_HP].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendComp(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_COMP].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("threshold", tr.compThreshold.get());
    controls.set("ratio", std::max(1.0f, tr.compRatio.get()));
    controls.set("knee", std::max(0.0f, tr.compKnee.get()));
    controls.set("attack", std::max(0.01f, tr.compAttack.get()));
    controls.set("release", std::max(1.0f, tr.compRelease.get()));
    controls.set("makeup", tr.compMakeup.get());
    controls.set("automakeup", tr.compAuto.get() ? 1.0f : 0.0f);
    controls.set("rms", ofClamp(tr.compRms.get(), 0.0f, 1.0f));
    controls.set("schpf", ofClamp(tr.compHpf.get(), 10.0f, 2000.0f));
    controls.set("mix", ofClamp(tr.compMix.get(), 0.0f, 1.0f));
    controls.set("grBus", tr.vuBus ? tr.vuBus->index + currentChannels + 4 : -1);
    controls.set("on", (tr.comp.get() && tr.fx[FX_COMP].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendSat(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_SAT].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("drive", ofClamp(tr.satDrive.get(), 0.0f, 36.0f));
    controls.set("bias", ofClamp(tr.satBias.get(), 0.0f, 1.0f));
    controls.set("tone", ofClamp(tr.satTone.get(), 500.0f, 20000.0f));
    controls.set("output", ofClamp(tr.satOutput.get(), -24.0f, 24.0f));
    controls.set("autogain", tr.satAuto.get() ? 1.0f : 0.0f);
    controls.set("mix", ofClamp(tr.satMix.get(), 0.0f, 1.0f));
    controls.set("on", (tr.sat.get() && tr.fx[FX_SAT].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendWide(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_WIDE].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("width", ofClamp(tr.wideWidth.get(), 0.0f, 2.0f));
    controls.set("diffuse", ofClamp(tr.wideDiffuse.get(), 0.0f, 1.0f));
    controls.set("bassMono", tr.wideBassMono.get() ? 1.0f : 0.0f);
    controls.set("bassFreq", ofClamp(tr.wideBassFreq.get(), 20.0f, 1000.0f));
    controls.set("on", (tr.wide.get() && tr.fx[FX_WIDE].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendEcho(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_ECHO].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("delay", echoDelaySec(tr));
    controls.set("feed", ofClamp(tr.echoFeed.get(), 0.0f, 0.98f));
    controls.set("cutoff", ofClamp(tr.echoCutoff.get(), 12.0f, 130.0f));
    controls.set("resonance", ofClamp(tr.echoResonance.get(), 0.0f, 0.9f));
    controls.set("filtertype", (float)ofClamp(tr.echoFilter.get(), 0, 3));
    controls.set("pingpong", ofClamp(tr.echoPingPong.get(), 0.0f, 1.0f));
    controls.set("pingmode", (float)ofClamp(tr.echoPingPongMode.get(), 0, 5));
    controls.set("mix", ofClamp(tr.echoMix.get(), 0.0f, 1.0f));
    controls.set("on", (tr.echo.get() && tr.fx[FX_ECHO].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendRvb(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_RVB].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("mix", ofClamp(tr.rvbMix.get(), 0.0f, 1.0f));
    controls.set("decay", std::max(0.05f, tr.rvbDecay.get()));
    controls.set("size", ofClamp(tr.rvbSize.get(), 0.0f, 60.0f));
    controls.set("predelay", ofClamp(tr.rvbPredelay.get(), 0.0f, 500.0f));
    controls.set("position", ofClamp(tr.rvbPosition.get(), 0.0f, 1.0f));
    controls.set("spread", ofClamp(tr.rvbSpread.get(), -1.0f, 1.0f));
    controls.set("lowpass", ofClamp(tr.rvbLowpass.get(), 20.0f, 20000.0f));
    controls.set("highdamp", ofClamp(tr.rvbHighDamp.get(), 0.0f, 60.0f));
    controls.set("lowdamp", ofClamp(tr.rvbLowDamp.get(), 0.0f, 60.0f));
    controls.set("modfreq", ofClamp(tr.rvbModFreq.get(), 0.001f, 20.0f));
    controls.set("spin", ofClamp(tr.rvbSpin.get(), 0.0f, 20.0f));
    controls.set("wander", ofClamp(tr.rvbWander.get(), 0.0f, 20.0f));
    controls.set("on", (tr.rvb.get() && tr.fx[FX_RVB].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

// Fader times Gain Vec (a missing entry counts as 1)
void scMixerPro::sendLevel(Track& tr) {
    if(!tr.synth) return;
    const auto& v = gainVec.get();
    const float g = (!tr.isBus && tr.index < (int)v.size()) ? v[tr.index] : 1.0f;
    tr.synth->setMultiple("level", ofClamp(tr.level.get(), 0.0f, kTrackMaxGain) * ofClamp(g, 0.0f, 2.0f), currentChannels);
}

void scMixerPro::sendMasterLevel(Track& tr) {
    if(!tr.synth) return;
    if(routedToBus(tr) || routedToFx(tr)) {   // the bus (or the FX strips) applies the master level
        tr.synth->setMultiple("masterLevel", 1.0f, currentChannels);
        return;
    }
    const auto& m = masterLevel.get();
    if(m.size() <= 1) {
        tr.synth->setMultiple("masterLevel", m.empty() ? 1.0f : ofClamp(m[0], 0.0f, 2.0f), currentChannels);
    } else {
        vector<float> v(currentChannels);
        for(int c = 0; c < currentChannels; c++) v[c] = ofClamp(m[std::min(c, (int)m.size() - 1)], 0.0f, 2.0f);
        tr.synth->set("masterLevel", v);
    }
}

void scMixerPro::sendEQ(Track& tr) {
    if(!tr.insert || !(tr.insertVariant & 1)) return;
    scSynthControlBatch controls(tr.insert, tr.liveServer);
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        const std::string k = "b" + ofToString(b + 1);
        controls.set(k + "gain", tr.eqGain[b].get());
        controls.set(k + "freq", tr.eqFreq[b].get());
        // As GrainBox / Graphic EQ: shelves take rs = 1/S, kept where the
        // shelf stays defined; peaks take rq = 1/Q
        if(scEQEditor::isShelf(b))
            controls.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(tr.eqShape[b].get(), tr.eqGain[b].get()));
        else
            controls.set(k + "rq", 1.0f / std::max(0.01f, tr.eqShape[b].get()));
    }
    controls.send();
}

void scMixerPro::sendAll(Track& tr) {
    if(!tr.synth) return;
    ofxSCServer* server = tr.liveServer;
    tr.synth->set("out", trackOutBus(tr));
    if(tr.vuBus) tr.synth->set("vuBus", tr.vuBus->index);
    tr.synth->set("vuAttackTime", vuAttack.get());
    tr.synth->set("vuReleaseTime", vuRelease.get());
    tr.synth->set("balance", ofClamp(tr.balance.get(), -1.0f, 1.0f));
    sendLevel(tr);
    sendMasterLevel(tr);
    tr.sentMute = isSilenced(tr) ? 1.0f : 0.0f;
    tr.synth->set("mute", tr.sentMute);
    tr.synth->set("mgate", ofClamp(tr.muteGate.get(), 0.0f, 1.0f));
    tr.synth->set("mglide", std::max(0.0f, tr.muteGlideMs) * 0.001f);
    applyInputRouting(tr);
    sendEQ(tr);
    for(int k = 0; k < FX_COUNT; k++) sendFx(tr, k);
    sendSidechainShape(tr);
    // The source bus / key are sent by update() (the source may not exist yet)
    tr.synth->set("scBus", -1);
    tr.synth->set("scKey", 0.0f);
    tr.sentScBus = -1;
    tr.sentScKey = 0.0f;
    tr.sentScGain = -1.0f;   // update() sends it
    tr.sentScBusMore.fill(-2);
    tr.sentScGainMore.fill(-1.0f);
    tr.sentScKeyMore = -1.0f;
}

// The strip's sources, the first one (SC Source) first: existing tracks, not
// the strip itself (a submaster or return may duck to any track), no repeats.
int scMixerPro::sidechainSources(const Track& tr, std::array<int, MAX_SC_SOURCES>& out) const {
    int count = 0;
    auto add = [&](int oneBased) {
        const int s = oneBased - 1;
        if(s < 0 || s >= (int)tracks.size() || count >= MAX_SC_SOURCES) return;
        if(!tr.isBus && s == tr.index) return;
        if(std::find(out.begin(), out.begin() + count, s) == out.begin() + count) out[count++] = s;
    };
    add(tr.scSource.get());
    for(int m : tr.scMore) add(m);
    return count;
}

void scMixerPro::setSidechainMore(Track& tr, const ofJson& list) {
    tr.scMore.clear();
    if(!list.is_array()) return;
    for(const auto& v : list) {
        if(!v.is_number()) continue;
        const int s = ofClamp(static_cast<int>(std::lround(v.get<double>())), 0, MAX_TRACKS);
        if(s > 0 && (int)tr.scMore.size() < MAX_SC_SOURCES - 1 &&
           std::find(tr.scMore.begin(), tr.scMore.end(), s) == tr.scMore.end()) tr.scMore.push_back(s);
    }
}

void scMixerPro::sendSidechainShape(Track& tr) {
    if(!tr.synth) return;
    scSynthControlBatch controls(tr.synth, tr.liveServer);
    controls.set("scStrength", ofClamp(tr.scStrength.get(), 0.0f, 1.0f));
    controls.set("scAttack", std::max(0.1f, tr.scAttack.get()));
    controls.set("scRelease", std::max(0.1f, tr.scRelease.get()));
    controls.set("scThresh", ofClamp(std::pow(10.0f, tr.scThreshold.get() / 20.0f), 0.0001f, 1.0f));
    controls.send();
}

// Each target chooses which source tap to read. On the same server both taps
// remain SC control-rate; across servers the chosen held key is relayed.
// The first source goes through scBus / scKey / scGain, the others through
// scBusMore / scGainMore / scKeyMore (mixerpro.scd: the loudest key ducks).
void scMixerPro::routeSidechains() {
    for(auto& tr : tracks) tr->keyNeededMask = 0;
    forEachStrip([&](Track* trp) {
        Track& tr = *trp;
        const int tap = tr.scKeyTap.get() == 1 ? 1 : 0;
        std::array<int, MAX_SC_SOURCES> sources;
        const int count = tr.scStrength.get() > 0.0f ? sidechainSources(tr, sources) : 0;
        tr.scMode = 0;
        // Post: the source as heard -- through its submaster too (muted or
        // silenced by solo: no ducking; its fader scales the key)
        auto gainOf = [&](Track& src) {
            if(tap != 1 || !routedToBus(src)) return 1.0f;
            const Track* b = busFor(src);
            return isSilenced(*b) ? 0.0f : ofClamp(b->level.get(), 0.0f, kTrackMaxGain);
        };
        // (returns the key's control bus, or -1 for a relayed source)
        auto busOf = [&](Track& src) {
            if(tr.synth && src.synth && src.vuBus && src.liveServer == tr.liveServer) {
                if(tr.scMode == 0) tr.scMode = 1;
                return src.vuBus->index + currentChannels + tap;
            }
            tr.scMode = 2;
            if(tr.synth) src.keyNeededMask |= 1 << tap;
            return -1;
        };
        Track* src = count > 0 ? tracks[sources[0]].get() : nullptr;
        const int bus = src ? busOf(*src) : -1;
        tr.scFirstRelay = src && bus < 0 ? src->index : -1;
        if(tr.synth && bus != tr.sentScBus) {
            tr.synth->set("scBus", bus);
            tr.sentScBus = bus;
        }
        const float gain = src ? gainOf(*src) : 1.0f;
        if(tr.synth && std::abs(gain - tr.sentScGain) > 1e-4f){
            tr.synth->set("scGain", gain);
            tr.sentScGain = gain;
        }
        // The other sources
        std::array<int, 3> moreBus{{-1, -1, -1}};
        std::array<float, 3> moreGain{{1.0f, 1.0f, 1.0f}};
        tr.scMoreRelay.fill(-1);
        for(int k = 1; k < count; k++) {
            Track& more = *tracks[sources[k]];
            moreBus[k - 1] = busOf(more);
            moreGain[k - 1] = gainOf(more);
            if(moreBus[k - 1] < 0) {
                tr.scMoreRelay[k - 1] = more.index;
                tr.scMoreRelayGain[k - 1] = moreGain[k - 1];
            }
        }
        if(!tr.synth) return;
        if(moreBus != tr.sentScBusMore) {
            tr.synth->set("scBusMore", std::vector<int>(moreBus.begin(), moreBus.end()));
            tr.sentScBusMore = moreBus;
        }
        bool gainChanged = false;
        for(int k = 0; k < 3; k++) if(std::abs(moreGain[k] - tr.sentScGainMore[k]) > 1e-4f) gainChanged = true;
        if(gainChanged) {
            tr.synth->set("scGainMore", std::vector<float>(moreGain.begin(), moreGain.end()));
            tr.sentScGainMore = moreGain;
        }
    });
}

void scMixerPro::sendSidechainKeys() {
    forEachStrip([&](Track* trp) {
        Track& tr = *trp;
        if(!tr.synth) return;
        const int tap = tr.scKeyTap.get() == 1 ? 1 : 0;
        auto heldKey = [&](int s) {
            return s >= 0 && s < (int)tracks.size() && tracks[s]->synth ? tracks[s]->key[tap] : 0.0f;
        };
        float key = 0.0f, keyMore = 0.0f;
        if(tr.scMode == 2) {
            key = heldKey(tr.scFirstRelay);
            // (their gains here: scGainMore belongs to the same-server ones)
            for(int k = 0; k < 3; k++) keyMore = std::max(keyMore, heldKey(tr.scMoreRelay[k]) * tr.scMoreRelayGain[k]);
        }
        if(std::abs(key - tr.sentScKey) > 1e-4f) {
            tr.synth->set("scKey", key);
            tr.sentScKey = key;
        }
        if(std::abs(keyMore - tr.sentScKeyMore) > 1e-4f) {
            tr.synth->set("scKeyMore", keyMore);
            tr.sentScKeyMore = keyMore;
        }
    });
}

void scMixerPro::resendParametersForNRT() {
    for(Track* tr : allStrips()) if(tr->synth) sendAll(*tr);
    for(auto& [server, state] : serverStates)
        for(int k = 0; k < MST_COUNT; k++) sendMasterStage(server, k);
}

void scMixerPro::activate() {
    for(Track* tr : allStrips()) {
        if(tr->synth) tr->synth->run(true);
        if(tr->insert && tr->insertRunning) tr->insert->run(true);
        for(auto& f : tr->fx) if(f.synth && f.running) f.synth->run(true);
        if(tr->sendSynth && tr->sendRunning) tr->sendSynth->run(true);
        if(tr->adapt && tr->adaptRunning) tr->adapt->run(true);
    }
    for(auto& [server, state] : serverStates) {
        for(auto& f : state.master.st) if(f.synth && f.running) f.synth->run(true);
        if(state.master.out && state.master.outRunning) state.master.out->run(true);
    }
}

void scMixerPro::deactivate() {
    for(Track* tr : allStrips()) {
        if(tr->synth) tr->synth->run(false);
        if(tr->insert) tr->insert->run(false);
        for(auto& f : tr->fx) if(f.synth) f.synth->run(false);
        if(tr->sendSynth) tr->sendSynth->run(false);
        if(tr->adapt) tr->adapt->run(false);
    }
    for(auto& [server, state] : serverStates) {
        for(auto& f : state.master.st) if(f.synth) f.synth->run(false);
        if(state.master.out) state.master.out->run(false);
    }
}
