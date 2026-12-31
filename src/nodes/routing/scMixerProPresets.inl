//
//  scMixerProPresets.inl
//  ofxOceanodeSuperCollider
//
//  scMixerPro: presets, snapshots and morph.
//  Part of scMixerPro.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

ofJson scMixerPro::saveStrip(Track& tr) {
    ofJson t;
    t["name"] = tr.name;
    t["color"] = {tr.color.r, tr.color.g, tr.color.b};
    t["server"] = tr.server;
    t["level"] = tr.level.get();
    t["balance"] = tr.balance.get();
    t["mute"] = tr.mute.get();
    t["solo"] = tr.solo.get();
    t["eq"] = tr.eq.get();
    t["dc"] = tr.dc.get();
    t["sidechain"] = {tr.scSource.get(), tr.scStrength.get(), tr.scAttack.get(), tr.scRelease.get(), tr.scThreshold.get(), tr.scKeyTap.get()};
    t["sidechainMore"] = tr.scMore;   // more sources (track numbers), beside sidechain[0]
    t["adapt"] = {tr.adaptMode.get(), tr.inChannels.get(), tr.rotate.get()};
    t["bands"] = ofJson::array();
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
        t["bands"].push_back({tr.eqFreq[b].get(), tr.eqGain[b].get(), tr.eqShape[b].get()});
    if(!tr.isBus) t["output"] = tr.output.get();
    if(tr.fxRole != 0) t["fxRole"] = tr.fxRole;   // an FX track's strip (setFxRole)
    t["comp"] = {
        {"on", tr.comp.get()}, {"threshold", tr.compThreshold.get()}, {"ratio", tr.compRatio.get()},
        {"knee", tr.compKnee.get()}, {"attack", tr.compAttack.get()}, {"release", tr.compRelease.get()},
        {"makeup", tr.compMakeup.get()}, {"auto", tr.compAuto.get()}, {"rms", tr.compRms.get()},
        {"hpf", tr.compHpf.get()}, {"mix", tr.compMix.get()}
    };
    t["rvb"] = {
        {"on", tr.rvb.get()}, {"mix", tr.rvbMix.get()}, {"decay", tr.rvbDecay.get()}, {"size", tr.rvbSize.get()},
        {"predelay", tr.rvbPredelay.get()}, {"late", tr.rvbPosition.get()}, {"spread", tr.rvbSpread.get()},
        {"lowpass", tr.rvbLowpass.get()}, {"hidamp", tr.rvbHighDamp.get()}, {"lodamp", tr.rvbLowDamp.get()},
        {"modrate", tr.rvbModFreq.get()}, {"spin", tr.rvbSpin.get()}, {"wander", tr.rvbWander.get()}
    };
    t["hp"] = {{"on", tr.hp.get()}, {"freq", tr.hpFreq.get()}, {"24dB", tr.hp24.get()}};
    t["sat"] = {
        {"on", tr.sat.get()}, {"drive", tr.satDrive.get()}, {"warmth", tr.satBias.get()}, {"tone", tr.satTone.get()},
        {"output", tr.satOutput.get()}, {"auto", tr.satAuto.get()}, {"mix", tr.satMix.get()}
    };
    t["echo"] = {
        {"on", tr.echo.get()}, {"delay", tr.echoTime.get()}, {"beats", tr.echoBeats.get()}, {"delayBeats", tr.echoBeatVal.get()},
        {"feed", tr.echoFeed.get()}, {"cutoff", tr.echoCutoff.get()}, {"resonance", tr.echoResonance.get()},
        {"filter", tr.echoFilter.get()}, {"pingpong", tr.echoPingPong.get()},
        {"pingpongMode", tr.echoPingPongMode.get()}, {"mix", tr.echoMix.get()}
    };
    t["wide"] = {
        {"on", tr.wide.get()}, {"width", tr.wideWidth.get()}, {"diffuse", tr.wideDiffuse.get()},
        {"bassMono", tr.wideBassMono.get()}, {"bassFreq", tr.wideBassFreq.get()}
    };
    if(!tr.isReturn) {
        t["sends"] = ofJson::array();
        for(int k = 0; k < MAX_RETURNS; k++) t["sends"].push_back({tr.sendLevel[k].get(), tr.sendPre[k].get()});
    }
    return t;
}

ofJson scMixerPro::mixerState() {
    ofJson state;
    state["inputNamesFollowTracks"] = true;
    state["faderNamesFollowTracks"] = true;
    state["numTracks"] = (int)tracks.size();
    state["numChannels"] = currentChannels;
    state["showFaders"] = showFaders.get();
    state["published"] = publishedKeys;
    pruneTimelineKeys();
    state["timeline"] = timelineKeys;
    state["tracks"] = ofJson::array();
    for(auto& tr : tracks) state["tracks"].push_back(saveStrip(*tr));
    state["numBuses"] = (int)buses.size();
    state["buses"] = ofJson::array();
    for(auto& bus : buses) state["buses"].push_back(saveStrip(*bus));
    state["numReturns"] = (int)returns.size();
    state["returns"] = ofJson::array();
    for(auto& r : returns) state["returns"].push_back(saveStrip(*r));
    ofJson master;
    master["hp"] = {{"on", mHp.get()}, {"freq", mHpFreq.get()}, {"24dB", mHp24.get()}};
    master["eq"] = {{"on", mEq.get()}, {"bands", ofJson::array()}};
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
        master["eq"]["bands"].push_back({mEqFreq[b].get(), mEqGain[b].get(), mEqShape[b].get()});
    master["max"] = {{"on", mMax.get()}, {"drive", mMaxDrive.get()}, {"ceiling", mMaxCeiling.get()},
                     {"character", mMaxCharacter.get()}, {"isp", mMaxIsp.get()}};
    master["lim"] = {{"on", mLim.get()}, {"ceiling", mLimCeiling.get()}};
    state["master"] = master;
    if(fxOutputs > 0) state["fxOutputs"] = fxOutputs;   // the FX tracks' outputs (their cables)
    return state;
}

void scMixerPro::presetSave(ofJson& json) {
    json["mixerPro"] = mixerState();
}

void scMixerPro::loadStrip(Track& tr, const ofJson& j) {
    // Its FX track part first: leaving one resets the level, which the state then sets.
    applyFxRole(tr, stripVal<int>(j, "fxRole", 0));
    tr.name = stripVal<std::string>(j, "name", tr.name);
    if(j.contains("color") && j["color"].is_array() && j["color"].size() == 3)
        tr.color = ofColor(stripInt(j["color"][0], tr.color.r), stripInt(j["color"][1], tr.color.g), stripInt(j["color"][2], tr.color.b));
    const int server = ofClamp(stripVal<int>(j, "server", 0), 0, std::max(0, (int)servers.size() - 1));
    if(server != tr.server) setStripServer(tr, server);
    tr.level.set(ofClamp(stripVal<float>(j, "level", tr.level.get()), 0.0f, kTrackMaxGain));
    tr.balance.set(ofClamp(stripVal<float>(j, "balance", tr.balance.get()), -1.0f, 1.0f));
    tr.mute.set(stripVal<bool>(j, "mute", false));
    tr.solo.set(stripVal<bool>(j, "solo", false));
    if(j.contains("bands") && j["bands"].is_array()) {
        for(int b = 0; b < scEQEditor::NUM_BANDS && b < (int)j["bands"].size(); b++) {
            const ofJson& band = j["bands"][b];
            if(!band.is_array() || band.size() < 3) continue;
            tr.eqFreq[b].set(stripNum(band[0], tr.eqFreq[b].get()));
            tr.eqGain[b].set(stripNum(band[1], tr.eqGain[b].get()));
            tr.eqShape[b].set(stripNum(band[2], tr.eqShape[b].get()));
        }
    }
    tr.eq.set(stripVal<bool>(j, "eq", false));
    tr.dc.set(stripVal<bool>(j, "dc", false));
    if(j.contains("adapt") && j["adapt"].is_array() && j["adapt"].size() >= 3) {
        tr.adaptMode.set(ofClamp(stripInt(j["adapt"][0], 0), 0, 3));
        tr.inChannels.set(ofClamp(stripInt(j["adapt"][1], 0), 0, MAX_CHANNELS));
        tr.rotate.set(ofClamp(stripInt(j["adapt"][2], 0), 0, MAX_CHANNELS - 1));
    } else {
        tr.adaptMode.set(0); tr.inChannels.set(0); tr.rotate.set(0);
    }
    if(j.contains("sidechain") && j["sidechain"].is_array() && j["sidechain"].size() >= 4) {
        const ofJson& sc = j["sidechain"];
        tr.scSource.set(ofClamp(stripInt(sc[0], 0), 0, MAX_TRACKS));
        tr.scStrength.set(stripNum(sc[1], 1.0f));
        tr.scAttack.set(stripNum(sc[2], 10.0f));
        tr.scRelease.set(stripNum(sc[3], 200.0f));
        if(sc.size() >= 5) tr.scThreshold.set(stripNum(sc[4], -18.0f));
        tr.scKeyTap.set(sc.size() >= 6 ? ofClamp(stripInt(sc[5], 0), 0, 1) : 0);
    } else {
        tr.scSource.set(0);
        tr.scKeyTap.set(0);
    }
    setSidechainMore(tr, j.contains("sidechainMore") ? j["sidechainMore"] : ofJson());
    // Comp / Rvb: values first, then the switches (a missing block: off,
    // defaults -- a preset from before the inserts existed)
    const ofJson none = ofJson::object();
    const ofJson& c = (j.contains("comp") && j["comp"].is_object()) ? j["comp"] : none;
    const ofJson& r = (j.contains("rvb") && j["rvb"].is_object()) ? j["rvb"] : none;
    auto num = [](const ofJson& o, const char* k, ofParameter<float>& p, float def) {
        p.set(ofClamp(stripVal<float>(o, k, def), p.getMin(), p.getMax()));
    };
    num(c, "threshold", tr.compThreshold, -18.0f); num(c, "ratio", tr.compRatio, 3.0f);
    num(c, "knee", tr.compKnee, 6.0f);            num(c, "attack", tr.compAttack, 10.0f);
    num(c, "release", tr.compRelease, 150.0f);    num(c, "makeup", tr.compMakeup, 0.0f);
    num(c, "rms", tr.compRms, 0.0f);              num(c, "hpf", tr.compHpf, 20.0f);
    num(c, "mix", tr.compMix, 1.0f);
    tr.compAuto.set(stripVal<bool>(c, "auto", false));
    num(r, "mix", tr.rvbMix, 0.25f);         num(r, "decay", tr.rvbDecay, 2.5f);
    num(r, "size", tr.rvbSize, 30.0f);       num(r, "predelay", tr.rvbPredelay, 20.0f);
    num(r, "late", tr.rvbPosition, 0.8f);    num(r, "spread", tr.rvbSpread, 0.15f);
    num(r, "lowpass", tr.rvbLowpass, 10000.0f); num(r, "hidamp", tr.rvbHighDamp, 6.0f);
    num(r, "lodamp", tr.rvbLowDamp, 0.0f);   num(r, "modrate", tr.rvbModFreq, 0.2f);
    num(r, "spin", tr.rvbSpin, 1.0f);        num(r, "wander", tr.rvbWander, 0.25f);
    if(!(j.contains("rvb") && j["rvb"].is_object())) tr.rvbMix.set(tr.isReturn ? 1.0f : 0.25f);
    const ofJson& hj = (j.contains("hp") && j["hp"].is_object()) ? j["hp"] : none;
    const ofJson& sj = (j.contains("sat") && j["sat"].is_object()) ? j["sat"] : none;
    const ofJson& ej = (j.contains("echo") && j["echo"].is_object()) ? j["echo"] : none;
    const ofJson& wj = (j.contains("wide") && j["wide"].is_object()) ? j["wide"] : none;
    num(hj, "freq", tr.hpFreq, 80.0f);
    tr.hp24.set(stripVal<bool>(hj, "24dB", false));
    num(sj, "drive", tr.satDrive, 6.0f);   num(sj, "warmth", tr.satBias, 0.0f);
    num(sj, "tone", tr.satTone, 20000.0f); num(sj, "output", tr.satOutput, 0.0f);
    num(sj, "mix", tr.satMix, 1.0f);
    tr.satAuto.set(stripVal<bool>(sj, "auto", true));
    num(ej, "delay", tr.echoTime, 0.375f); num(ej, "delayBeats", tr.echoBeatVal, 0.75f);
    num(ej, "feed", tr.echoFeed, 0.45f);   num(ej, "cutoff", tr.echoCutoff, 96.0f);
    num(ej, "resonance", tr.echoResonance, 0.1f); num(ej, "pingpong", tr.echoPingPong, 0.0f);
    num(ej, "mix", tr.echoMix, tr.isReturn ? 1.0f : 0.35f);
    tr.echoBeats.set(stripVal<bool>(ej, "beats", true));
    tr.echoFilter.set(ofClamp(stripVal<int>(ej, "filter", 0), 0, 3));
    tr.echoPingPongMode.set(ofClamp(stripVal<int>(ej, "pingpongMode", 0), 0, 5));
    num(wj, "width", tr.wideWidth, 1.0f);  num(wj, "diffuse", tr.wideDiffuse, 0.0f);
    num(wj, "bassFreq", tr.wideBassFreq, 150.0f);
    tr.wideBassMono.set(stripVal<bool>(wj, "bassMono", false));
    for(int k = 0; k < MAX_RETURNS; k++) {
        float level = 0.0f; bool pre = false;
        if(j.contains("sends") && j["sends"].is_array() && k < (int)j["sends"].size()) {
            const ofJson& sk = j["sends"][k];
            if(sk.is_array() && sk.size() >= 2) { level = stripNum(sk[0], 0.0f); pre = stripBool(sk[1], false); }
        }
        tr.sendLevel[k].set(ofClamp(level, 0.0f, 1.0f));
        tr.sendPre[k].set(pre);
    }
    tr.hp.set(stripVal<bool>(hj, "on", false));
    tr.comp.set(stripVal<bool>(c, "on", false));
    tr.sat.set(stripVal<bool>(sj, "on", false));
    tr.echo.set(stripVal<bool>(ej, "on", false));
    tr.rvb.set(stripVal<bool>(r, "on", false));
    tr.wide.set(stripVal<bool>(wj, "on", false));
    tr.eqCurveDirty = true;
    if(!tr.isBus) tr.output.set(ofClamp(stripVal<int>(j, "output", 0), 0, MAX_BUSES));
}

// Before connections: the inputs and the published parameters must exist
// for their connections to be restored.
void scMixerPro::loadBeforeConnections(ofJson& json) {
    // The FX routes are not this preset's (never saved): the ones the preset
    // before it left go, and its own FX tracks set theirs (fxRouteEpoch).
    clearFxRoutes();
    if(!json.contains("mixerPro") || !json["mixerPro"].is_object()) return;
    const ofJson& state = json["mixerPro"];
    try {
        const int channels = ofClamp(stripVal<int>(state, "numChannels", currentChannels), 1, MAX_CHANNELS);
        if(numChannels.get() != channels) numChannels.set(channels);
        setTrackCount(stripVal<int>(state, "numTracks", (int)tracks.size()));
        // The FX tracks' outputs, before their cables come back.
        ensureFxOutputs(stripVal<int>(state, "fxOutputs", 0));

        // Returns and buses first: the tracks' sends and outputs refer to them
        setReturnCount(stripVal<int>(state, "numReturns", 0));
        // Each strip on its own: a value one of them cannot read is logged
        // and the strips after it still get their settings
        auto loadStrips = [this](const ofJson& state, const char* key, auto& strips) {
            if(!(state.contains(key) && state[key].is_array())) return;
            const ofJson& list = state[key];
            for(size_t k = 0; k < strips.size() && k < list.size(); k++) {
                try { loadStrip(*strips[k], list[k]); }
                catch(const std::exception& e) {
                    ofLogError("scMixerPro") << "Could not load " << key << " " << k + 1 << ": " << e.what();
                }
            }
        };
        loadStrips(state, "returns", returns);
        setBusCount(stripVal<int>(state, "numBuses", 0));
        loadStrips(state, "buses", buses);
        loadStrips(state, "tracks", tracks);
        {
            const ofJson none = ofJson::object();
            const ofJson& ms = (state.contains("master") && state["master"].is_object()) ? state["master"] : none;
            auto obj = [&](const char* k) -> const ofJson& { return (ms.contains(k) && ms[k].is_object()) ? ms[k] : none; };
            auto num = [](const ofJson& o, const char* k, ofParameter<float>& p, float def) {
                p.set(ofClamp(stripVal<float>(o, k, def), p.getMin(), p.getMax()));
            };
            const ofJson& hp = obj("hp"); const ofJson& eq = obj("eq"); const ofJson& mx = obj("max"); const ofJson& lm = obj("lim");
            num(hp, "freq", mHpFreq, 30.0f);
            mHp24.set(stripVal<bool>(hp, "24dB", true));
            for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
                float f = kBandFreq[b], g = 0.0f, q = 1.0f;
                if(eq.contains("bands") && eq["bands"].is_array() && b < (int)eq["bands"].size()) {
                    const ofJson& band = eq["bands"][b];
                    if(band.is_array() && band.size() >= 3) { f = stripNum(band[0], f); g = stripNum(band[1], g); q = stripNum(band[2], q); }
                }
                mEqFreq[b].set(f); mEqGain[b].set(g); mEqShape[b].set(q);
            }
            num(mx, "drive", mMaxDrive, 3.0f); num(mx, "ceiling", mMaxCeiling, -0.3f);
            num(mx, "character", mMaxCharacter, 4.0f);
            mMaxIsp.set(stripVal<bool>(mx, "isp", true));
            num(lm, "ceiling", mLimCeiling, -0.3f);
            mEqCurveDirty = true;
            mHp.set(stripVal<bool>(hp, "on", false));
            mEq.set(stripVal<bool>(eq, "on", false));
            mMax.set(stripVal<bool>(mx, "on", false));
            mLim.set(stripVal<bool>(lm, "on", false));
        }
        if(stripVal<bool>(state, "inputNamesFollowTracks", false)) syncTrackInputNames();
        else useLegacyInputNames();
        if(stripVal<bool>(state, "faderNamesFollowTracks", false)) syncFaderNames();
        else useLegacyFaderNames();
        const bool faders = stripVal<bool>(state, "showFaders", false);
        if(showFaders.get() != faders) showFaders.set(faders);
        // Connections are restored immediately after this hook, so fader
        // parameters must exist now rather than waiting for update().
        pendingFaderUpdate = false;
        updateFaders();
        if(state.contains("published") && state["published"].is_array())
            syncPublished(state["published"].get<std::vector<std::string>>());
        // The timeline binds parameters by their path: its controls must be
        // in the node (hidden) before it resolves them
        timelineKeys.clear();
        nextTimelinePrune = ofGetElapsedTimef() + 5.0f;   // the timeline loads its bindings after us
        if(state.contains("timeline") && state["timeline"].is_array())
            for(const auto& k : state["timeline"]) if(k.is_string()) timelineHandle(k.get<std::string>());
    } catch(const std::exception& e) {
        ofLogError("scMixerPro") << "Could not load the mixer state: " << e.what();
    }
}

void scMixerPro::presetRecallAfterSettingParameters(ofJson&) {
    // Legacy projects restored their connections against "In N" above. Now
    // that those objects are wired, adopting the track labels is connection-safe.
    syncTrackInputNames();
    syncFaderNames();
    // Values that arrived as node parameters are already applied by their
    // listeners; live synths (a paste into a running patch) get everything.
    for(Track* tr : allStrips()) if(tr->synth) sendAll(*tr);
}

scMixerPro::MorphHint scMixerPro::morphHint(const ofxOceanodeAbstractParameter& p) const {
    const std::string name = p.getName();
    if(name == numChannels.getName() || name == numTracks.getName()) return MorphHint::Structural;
    if(name == showFaders.getName() || name == showWindow.getName()) return MorphHint::Skip;
    // A Mute track's gate is the timeline's, never a sound to blend
    for(const auto* list : {&tracks, &buses, &returns})
        for(const auto& tr : *list) if(tr->muteGateHandle && name == tr->muteGate.getName()) return MorphHint::Skip;
    // A published strip or master control is blended with the rest of the mix
    if(isStripControl(name)) return MorphHint::Skip;
    return MorphHint::Interpolate;
}

bool scMixerPro::isStripControl(const std::string& name) const {
    for(const auto* list : {&tracks, &buses, &returns}) for(const auto& tr : *list) {
        for(const ofAbstractParameter* q : std::initializer_list<const ofAbstractParameter*>{&tr->level, &tr->balance, &tr->mute, &tr->solo, &tr->eq, &tr->dc,
                &tr->scSource, &tr->scKeyTap, &tr->scStrength, &tr->scAttack, &tr->scRelease, &tr->scThreshold,
                &tr->hp, &tr->hp24, &tr->hpFreq, &tr->sat, &tr->satAuto, &tr->satDrive, &tr->satBias, &tr->satTone, &tr->satOutput, &tr->satMix,
                &tr->echo, &tr->echoBeats, &tr->echoTime, &tr->echoBeatVal, &tr->echoFeed, &tr->echoCutoff, &tr->echoResonance, &tr->echoPingPong,
                &tr->echoMix, &tr->echoFilter, &tr->echoPingPongMode, &tr->wide, &tr->wideBassMono, &tr->wideWidth, &tr->wideDiffuse, &tr->wideBassFreq,
                &tr->comp, &tr->compAuto, &tr->compThreshold, &tr->compRatio, &tr->compKnee, &tr->compAttack, &tr->compRelease, &tr->compMakeup,
                &tr->compRms, &tr->compHpf, &tr->compMix, &tr->rvb, &tr->rvbMix, &tr->rvbDecay, &tr->rvbSize, &tr->rvbPredelay, &tr->rvbPosition,
                &tr->rvbSpread, &tr->rvbLowpass, &tr->rvbHighDamp, &tr->rvbLowDamp, &tr->rvbModFreq, &tr->rvbSpin, &tr->rvbWander})
            if(q->getName() == name) return true;
        for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
            if(tr->eqFreq[b].getName() == name || tr->eqGain[b].getName() == name || tr->eqShape[b].getName() == name) return true;
        for(int k = 0; k < MAX_RETURNS; k++)
            if(tr->sendLevel[k].getName() == name || tr->sendPre[k].getName() == name) return true;
    }
    for(const ofAbstractParameter* q : std::initializer_list<const ofAbstractParameter*>{&mHp, &mHp24, &mHpFreq, &mEq, &mMax, &mMaxDrive, &mMaxCeiling,
                                        &mMaxCharacter, &mMaxIsp, &mLim, &mLimCeiling})
        if(q->getName() == name) return true;
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
        if(mEqFreq[b].getName() == name || mEqGain[b].getName() == name || mEqShape[b].getName() == name) return true;
    return false;
}

bool scMixerPro::morphCheck(const ofJson& target, std::string& reason) const {
    if(!target.contains("mixerPro") || !target["mixerPro"].is_object()) { reason = "saved mixer state is missing"; return false; }
    const ofJson& state = target["mixerPro"];
    auto count = [&](const char* key, size_t live, const char* what) {
        if(stripVal<int>(state, key, (int)live) != (int)live) { reason = std::string(what) + " count differs"; return false; }
        return true;
    };
    if(!count("numTracks", tracks.size(), "track") || !count("numBuses", buses.size(), "bus") || !count("numReturns", returns.size(), "return")) return false;
    if(stripVal<int>(state, "numChannels", currentChannels) != currentChannels) { reason = "channel count differs"; return false; }
    auto servers = [&](const char* key, const auto& strips) {
        if(!state.contains(key) || !state[key].is_array()) return true;
        for(size_t k = 0; k < strips.size() && k < state[key].size(); k++)
            if(stripVal<int>(state[key][k], "server", strips[k]->server) != strips[k]->server) {
                reason = strips[k]->name + " is on another server"; return false;
            }
        return true;
    };
    return servers("tracks", tracks) && servers("buses", buses) && servers("returns", returns);
}

bool scMixerPro::morphBegin(const ofJson& target, std::string& reason) {
    if(!morphCheck(target, reason)) return false;
    morphStart = mixerState();
    morphTarget = target["mixerPro"];
    return true;
}

void scMixerPro::morphApply(float t, bool switched) {
    if(morphStart.is_null() || morphTarget.is_null()) return;
    applyMorphState(blendMorphJson(morphStart, morphTarget, ofClamp(t, 0.0f, 1.0f), switched));
}

void scMixerPro::morphEnd(bool completed) {
    if(morphStart.is_null() || morphTarget.is_null()) return;
    applyMorphState(completed ? morphTarget : morphStart);
    morphStart = ofJson(); morphTarget = ofJson();
}

void scMixerPro::applyMorphState(const ofJson& state) {
    auto strips = [&](const char* key, auto& list) {
        if(!state.contains(key) || !state[key].is_array()) return;
        for(size_t k = 0; k < list.size() && k < state[key].size(); k++) applyStripMorph(*list[k], state[key][k]);
    };
    strips("tracks", tracks); strips("buses", buses); strips("returns", returns);
    if(state.contains("master") && state["master"].is_object()) applyMasterMorph(state["master"]);
}

void scMixerPro::applyStripMorph(Track& tr, const ofJson& j) {
    if(!j.is_object()) return;
    const ofJson none = ofJson::object();
    auto block = [&](const char* k) -> const ofJson& { return (j.contains(k) && j[k].is_object()) ? j[k] : none; };
    auto num = [](const ofJson& o, const char* k, ofParameter<float>& p) {
        if(o.contains(k) && o[k].is_number()) setIfChanged(p, ofClamp(o[k].get<float>(), p.getMin(), p.getMax()));
    };
    auto flag = [](const ofJson& o, const char* k, ofParameter<bool>& p) {
        if(o.contains(k)) setIfChanged(p, stripBool(o[k], p.get()));
    };
    auto ival = [](const ofJson& o, const char* k, ofParameter<int>& p) {
        if(o.contains(k) && o[k].is_number()) setIfChanged(p, ofClamp(stripInt(o[k], p.get()), p.getMin(), p.getMax()));
    };
    num(j, "level", tr.level); num(j, "balance", tr.balance);
    flag(j, "mute", tr.mute); flag(j, "solo", tr.solo);
    if(j.contains("bands") && j["bands"].is_array())
        for(int b = 0; b < scEQEditor::NUM_BANDS && b < (int)j["bands"].size(); b++) {
            const ofJson& band = j["bands"][b];
            if(!band.is_array() || band.size() < 3) continue;
            setIfChanged(tr.eqFreq[b], stripNum(band[0], tr.eqFreq[b].get()));
            setIfChanged(tr.eqGain[b], stripNum(band[1], tr.eqGain[b].get()));
            setIfChanged(tr.eqShape[b], stripNum(band[2], tr.eqShape[b].get()));
        }
    flag(j, "eq", tr.eq); flag(j, "dc", tr.dc);
    if(!tr.isBus) ival(j, "output", tr.output);
    if(j.contains("sidechain") && j["sidechain"].is_array() && j["sidechain"].size() >= 4) {
        const ofJson& sc = j["sidechain"];
        setIfChanged(tr.scSource, ofClamp(stripInt(sc[0], tr.scSource.get()), 0, MAX_TRACKS));
        setIfChanged(tr.scStrength, stripNum(sc[1], tr.scStrength.get()));
        setIfChanged(tr.scAttack, stripNum(sc[2], tr.scAttack.get()));
        setIfChanged(tr.scRelease, stripNum(sc[3], tr.scRelease.get()));
        if(sc.size() >= 5) setIfChanged(tr.scThreshold, stripNum(sc[4], tr.scThreshold.get()));
        if(sc.size() >= 6) setIfChanged(tr.scKeyTap, ofClamp(stripInt(sc[5], tr.scKeyTap.get()), 0, 1));
        // (a state from before the extra sources: one source)
        setSidechainMore(tr, j.contains("sidechainMore") ? j["sidechainMore"] : ofJson());
    }
    const ofJson& c = block("comp"); const ofJson& r = block("rvb"); const ofJson& hj = block("hp");
    const ofJson& sj = block("sat"); const ofJson& ej = block("echo"); const ofJson& wj = block("wide");
    num(c, "threshold", tr.compThreshold); num(c, "ratio", tr.compRatio); num(c, "knee", tr.compKnee);
    num(c, "attack", tr.compAttack); num(c, "release", tr.compRelease); num(c, "makeup", tr.compMakeup);
    num(c, "rms", tr.compRms); num(c, "hpf", tr.compHpf); num(c, "mix", tr.compMix); flag(c, "auto", tr.compAuto);
    num(r, "mix", tr.rvbMix); num(r, "decay", tr.rvbDecay); num(r, "size", tr.rvbSize); num(r, "predelay", tr.rvbPredelay);
    num(r, "late", tr.rvbPosition); num(r, "spread", tr.rvbSpread); num(r, "lowpass", tr.rvbLowpass); num(r, "hidamp", tr.rvbHighDamp);
    num(r, "lodamp", tr.rvbLowDamp); num(r, "modrate", tr.rvbModFreq); num(r, "spin", tr.rvbSpin); num(r, "wander", tr.rvbWander);
    num(hj, "freq", tr.hpFreq); flag(hj, "24dB", tr.hp24);
    num(sj, "drive", tr.satDrive); num(sj, "warmth", tr.satBias); num(sj, "tone", tr.satTone); num(sj, "output", tr.satOutput);
    num(sj, "mix", tr.satMix); flag(sj, "auto", tr.satAuto);
    num(ej, "delay", tr.echoTime); num(ej, "delayBeats", tr.echoBeatVal); num(ej, "feed", tr.echoFeed); num(ej, "cutoff", tr.echoCutoff);
    num(ej, "resonance", tr.echoResonance); num(ej, "pingpong", tr.echoPingPong); num(ej, "mix", tr.echoMix); flag(ej, "beats", tr.echoBeats);
    ival(ej, "filter", tr.echoFilter); ival(ej, "pingpongMode", tr.echoPingPongMode);
    num(wj, "width", tr.wideWidth); num(wj, "diffuse", tr.wideDiffuse); num(wj, "bassFreq", tr.wideBassFreq); flag(wj, "bassMono", tr.wideBassMono);
    if(!tr.isReturn && j.contains("sends") && j["sends"].is_array())
        for(int k = 0; k < MAX_RETURNS && k < (int)j["sends"].size(); k++) {
            const ofJson& sk = j["sends"][k];
            if(!sk.is_array() || sk.size() < 2) continue;
            setIfChanged(tr.sendLevel[k], ofClamp(stripNum(sk[0], tr.sendLevel[k].get()), 0.0f, 1.0f));
            setIfChanged(tr.sendPre[k], stripBool(sk[1], tr.sendPre[k].get()));
        }
    // The switches last, as loadStrip does: an insert switched on takes its blended settings
    flag(hj, "on", tr.hp); flag(c, "on", tr.comp); flag(sj, "on", tr.sat);
    flag(ej, "on", tr.echo); flag(r, "on", tr.rvb); flag(wj, "on", tr.wide);
}

void scMixerPro::applyMasterMorph(const ofJson& ms) {
    const ofJson none = ofJson::object();
    auto obj = [&](const char* k) -> const ofJson& { return (ms.contains(k) && ms[k].is_object()) ? ms[k] : none; };
    auto num = [](const ofJson& o, const char* k, ofParameter<float>& p) {
        if(o.contains(k) && o[k].is_number()) setIfChanged(p, ofClamp(o[k].get<float>(), p.getMin(), p.getMax()));
    };
    auto flag = [](const ofJson& o, const char* k, ofParameter<bool>& p) { if(o.contains(k)) setIfChanged(p, stripBool(o[k], p.get())); };
    const ofJson& hp = obj("hp"); const ofJson& eq = obj("eq"); const ofJson& mx = obj("max"); const ofJson& lm = obj("lim");
    num(hp, "freq", mHpFreq); flag(hp, "24dB", mHp24);
    if(eq.contains("bands") && eq["bands"].is_array())
        for(int b = 0; b < scEQEditor::NUM_BANDS && b < (int)eq["bands"].size(); b++) {
            const ofJson& band = eq["bands"][b];
            if(!band.is_array() || band.size() < 3) continue;
            setIfChanged(mEqFreq[b], stripNum(band[0], mEqFreq[b].get()));
            setIfChanged(mEqGain[b], stripNum(band[1], mEqGain[b].get()));
            setIfChanged(mEqShape[b], stripNum(band[2], mEqShape[b].get()));
        }
    num(mx, "drive", mMaxDrive); num(mx, "ceiling", mMaxCeiling); num(mx, "character", mMaxCharacter); flag(mx, "isp", mMaxIsp);
    num(lm, "ceiling", mLimCeiling);
    flag(hp, "on", mHp); flag(eq, "on", mEq); flag(mx, "on", mMax); flag(lm, "on", mLim);
}
