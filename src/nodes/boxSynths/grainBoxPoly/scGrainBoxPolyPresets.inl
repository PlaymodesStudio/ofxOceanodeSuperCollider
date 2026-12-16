//
//  scGrainBoxPolyPresets.inl
//  ofxOceanodeSuperCollider
//
//  scGrainBoxPoly: publishing, presets and snapshots / morph.
//  Part of scGrainBoxPoly.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scGrainBoxPoly::initializePublishableEditorParameters() {
    publishableEditorParameters.clear();

    auto base = [this](const std::string& key, int playhead, bool legacy, auto& parameter) {
        EditorPublishAction action;
        action.key = key;
        action.param = &parameter;
        action.playhead = playhead;
        action.legacyNodeParameter = legacy;
        action.publish = [this, key, &parameter]() { return publishEditorParameterToNode(key, parameter); };
        action.unpublish = [this, key]() { return unpublishEditorParameterFromNode(key); };
        action.isPublished = [this, key]() { return isEditorParameterPublished(key); };
        action.isAvailableInNode = [this, &parameter]() { return getParameterGroup().contains(parameter.getEscapedName()); };
        return action;
    };
    auto regVF = [this, base](Playhead& ph, ofParameter<vector<float>>& p, bool legacy) {
        auto a = base(p.getEscapedName(), ph.index, legacy && ph.index == 0, p);
        const std::string key = a.key;
        a.saveValue = [&p, key](ofJson& j) {
            const auto& v = p.get();
            if(v.size() == 1) j[key] = v[0]; else j[key] = v;
        };
        a.loadValue = [&p](const ofJson& v) {
            vector<float> f;
            if(gbpJsonToFloatVector(v, f)) p.set(f);
        };
        Playhead* pph = &ph;
        a.isVector  = true;
        a.valueText = [&p]() { return gbpVectorText(p); };
        a.applyText = [this, &p, pph](const std::string& t) { gbpApplyVectorText(p, t, phVoices(*pph)); };
        const bool isInterval = &p == &ph.autoTrigBeatDiv;
        const bool logK = gbpMorphLogKey(key);
        a.morph = [&p, pph, logK, isInterval](const ofJson& x, const ofJson& y, float t, bool sw, bool step) {
            // a Pitch interval glides in semitones
            gbpMorphVector(p, x, y, t, sw, step, logK && !(isInterval && pph->intervalUnitCur == 3));
        };
        if(&p == &ph.position || &p == &ph.duration || &p == &ph.posJit || &p == &ph.durJit) a.unitClass = 1;
        if(isInterval) { a.unitClass = 2; a.unitKey = ph.intervalUnit.getEscapedName(); }
        publishableEditorParameters.push_back(std::move(a));
    };
    auto regVI = [this, base](Playhead& ph, ofParameter<vector<int>>& p, bool legacy) {
        auto a = base(p.getEscapedName(), ph.index, legacy && ph.index == 0, p);
        const std::string key = a.key;
        a.saveValue = [&p, key](ofJson& j) {
            const auto& v = p.get();
            if(v.size() == 1) j[key] = v[0]; else j[key] = v;
        };
        a.loadValue = [&p](const ofJson& v) {
            vector<int> f;
            if(gbpJsonToIntVector(v, f)) p.set(f);
        };
        Playhead* pph = &ph;
        a.isVector  = true;
        a.valueText = [&p]() { return gbpVectorText(p); };
        a.applyText = [this, &p, pph](const std::string& t) { gbpApplyVectorText(p, t, phVoices(*pph)); };
        publishableEditorParameters.push_back(std::move(a));
    };
    auto regS = [this, base](Playhead& ph, auto& p, bool legacy) {
        auto a = base(p.getEscapedName(), ph.index, legacy && ph.index == 0, p);
        const std::string key = a.key;
        // Same format as the framework's ofSerialize (a string)
        a.saveValue = [&p, key](ofJson& j) { j[key] = p.toString(); };
        a.loadValue = [&p](const ofJson& v) { gbpLoadScalar(v, p); };
        a.valueText = [&p]() { return gbpScalarText(p); };
        a.applyText = [&p](const std::string& t) { gbpApplyScalarText(p, t); };
        {
            const bool logK = gbpMorphLogKey(key);
            a.morph = [&p, logK](const ofJson& x, const ofJson& y, float t, bool sw, bool step) {
                gbpMorphScalar(p, x, y, t, sw, step, logK);
            };
            if((const void*)&p == (const void*)&ph.inPoint || (const void*)&p == (const void*)&ph.outPoint)
                a.unitClass = 1;
            if((const void*)&p == (const void*)&ph.positionModSpan){a.unitClass=2;a.unitKey=ph.positionModUnit.getEscapedName();}
        }
        publishableEditorParameters.push_back(std::move(a));
    };

    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        // Controls panel — trigger
        regVI(ph, ph.trigger,          true);
        regS (ph, ph.autoTrig,         true);
        regVF(ph, ph.autoTrigBeatDiv,  true);
        regVF(ph, ph.trigPhase,        false);
        regS (ph, ph.phaseOff,         false);
        regS (ph, ph.maxGrains,        false);
        regS (ph, ph.intervalUnit,     false);
        regS (ph, ph.monoTrig,         false);
        regS (ph, ph.grainless,        false);
        regS (ph, ph.delayJump,        false);
        regS (ph, ph.delayGlide,       false);
        regS (ph, ph.overlap,          false);
        regS (ph, ph.grainTail,        false);
        regS (ph, ph.positionModSpan, false);
        regS (ph, ph.positionModUnit, false);
        regS (ph, ph.liveLenBeats,     false);
        regVF(ph, ph.chance,           true);
        regS (ph, ph.uniqueTrig,       true);
        regS (ph, ph.syncGate,         true);
        // Grain
        regVF(ph, ph.amp,              true);
        regVF(ph, ph.pitch,            true);
        regS (ph, ph.pitchMode,        false);
        regS (ph, ph.dynamicDur,       true);
        regS (ph, ph.trigDur,          true);
        regVF(ph, ph.duration,         true);
        regVF(ph, ph.position,         true);
        regVF(ph, ph.panAz,            true);
        // Jitter
        regS (ph, ph.uniqueJit,        true);
        regVF(ph, ph.posJit,           true);
        regVF(ph, ph.pitchJit,         true);
        regVF(ph, ph.durJit,           true);
        regVF(ph, ph.ampJit,           true);
        regVF(ph, ph.panAzJit,         true);
        // Region / envelope / levels
        regS (ph, ph.inPoint,          true);
        regS (ph, ph.outPoint,         true);
        regS (ph, ph.envAttack,        true);
        regS (ph, ph.envRelease,       true);
        regS (ph, ph.envTension,       true);
        regVF(ph, ph.levels,           true);
        // Output channels (new: never node parameters before)
        regS (ph, ph.channels,         false);
        regS (ph, ph.numPlayheads,     false);
        regS (ph, ph.chanOffset,       false);
        // Mixing / filter / latch (new)
        regS (ph, ph.mute,             false);
        regS (ph, ph.solo,             false);
        regS (ph, ph.sampleGain,       false);
        regS (ph, ph.filterType,       false);
        regS (ph, ph.cutoff,           false);
        regS (ph, ph.filterQ,          false);
        regS (ph, ph.latchAmp,         false);
        // Reverse, scale, envelope shape, live input (new)
        regVF(ph, ph.reverse,          false);
        regS (ph, ph.scaleType,        false);
        regS (ph, ph.scaleRoot,        false);
        regS (ph, ph.scaleMask,        false);
        regS (ph, ph.envShape,         false);
        regS (ph, ph.liveLength,       false);
        regS (ph, ph.freeze,           false);
        regS (ph, ph.feedback,         false);
        regS (ph, ph.fbTone,           false);
        regS(ph,ph.freezeOnGate,false);regS(ph,ph.followScanPitch,false);
        // Modulation: the gate, the placement, every LFO / envelope / ext control
        regVF(ph, ph.gate,             false);
        regS (ph, ph.drone,         false);
        for(auto* q : {&ph.ampA, &ph.ampD, &ph.ampS, &ph.ampR, &ph.ampCA, &ph.ampCD, &ph.ampCR}) regS(ph, *q, false);
        regS (ph, ph.placement,        false);
        regS (ph, ph.spreadWidth,      false);
        regS (ph, ph.stereoWidth,      false);
        for(auto* q : ph.modF) regS(ph, *q, false);
        for(auto* q : ph.modI) regS(ph, *q, false);
        for(auto* q : ph.modB) regS(ph, *q, false);
        for(auto* q : ph.modV) regVF(ph, *q, false);
    }

    // Global tab (node-wide; playhead -1: never removed with a playhead)
    auto regG = [this, base](auto& p) {
        auto a = base(p.getEscapedName(), -1, false, p);
        const std::string key = a.key;
        a.saveValue = [&p, key](ofJson& j) { j[key] = p.toString(); };
        a.loadValue = [&p](const ofJson& v) { gbpLoadScalar(v, p); };
        a.valueText = [&p]() { return gbpScalarText(p); };
        a.applyText = [&p](const std::string& t) { gbpApplyScalarText(p, t); };
        const bool logK = gbpMorphLogKey(key);
        a.morph = [&p, logK](const ofJson& x, const ofJson& y, float t, bool sw, bool step) {
            gbpMorphScalar(p, x, y, t, sw, step, logK);
        };
        if((const void*)&p == (const void*)&gPosP || (const void*)&p == (const void*)&gDurP) a.unitClass = 1;
        publishableEditorParameters.push_back(std::move(a));
    };
    if(fxMode) { regG(dryWetP); regG(wetModeP); }   // node parameters: in snapshots
    regG(transposeP);
    regG(volumeP);
    regG(speedP);
    regG(gPosP);
    regG(gDurP);
    regG(gChanceP);
    regG(timeUnitsP);
    regG(snaps.snapshotP);
    regG(snaps.morphP); regG(snaps.morphAP); regG(snaps.morphBP); regG(snaps.morphTimeP); regG(snaps.morphBeatsP);
    regG(snaps.morphCurveP); regG(snaps.morphSwitchP); regG(snaps.morphGlideP);
    for(int st = 0; st < FX_COUNT; st++) regG(fxOnP[st]);
    for(int b = 0; b < 5; b++) { regG(eqGainP[b]); regG(eqFreqP[b]); regG(eqShapeP[b]); }
    regG(eqMixP);
    regG(echoDelayP);  regG(echoBeatsP); regG(echoBeatValP); regG(echoFeedP);  regG(echoCutoffP); regG(echoMixP);
    regG(echoFilterP); regG(echoResonanceP); regG(echoPingPongP);
    regG(revSizeP);    regG(revDecayP);  regG(revPredelayP); regG(revLowpassP); regG(revMixP);
    regG(revPositionP); regG(revSpreadP);
    for(auto* q : {&revHiDampP, &revLoDampP, &revModRateP, &revSpinP, &revWanderP}) regG(*q);
    for(auto* q : {&compThresholdP, &compRatioP, &compKneeP, &compAttackP, &compReleaseP, &compMakeupP,
                   &compRmsP, &compHpfP, &compMixP}) regG(*q);
    regG(compAutoP);
    for(auto* q : {&blurTimeP, &blurAmountP, &blurDensityP, &blurSpreadP, &blurLowCutP, &blurHighCutP, &blurMixP}) regG(*q);
}

const scGrainBoxPoly::EditorPublishAction* scGrainBoxPoly::findPublishableEditorParameter(const std::string& key) const {
    auto it = std::find_if(publishableEditorParameters.begin(), publishableEditorParameters.end(),
                           [&](const EditorPublishAction& action) { return action.key == key; });
    return it == publishableEditorParameters.end() ? nullptr : &(*it);
}

bool scGrainBoxPoly::isEditorParameterPublished(const std::string& key) const {
    return publishedEditorParameterHandles.find(key) != publishedEditorParameterHandles.end();
}

bool scGrainBoxPoly::hasInputConnection(const std::string& name) {
    auto& g = getParameterGroup();
    if(!g.contains(name)) return false;
    try { return static_cast<ofxOceanodeAbstractParameter&>(g.get(name)).hasInConnection(); }
    catch(...) { return false; }
}

std::vector<ofParameter<vector<float>>*> scGrainBoxPoly::perPlayheadVectors(Playhead& ph) {
    return {&ph.amp, &ph.pitch, &ph.duration, &ph.position, &ph.panAz, &ph.reverse, &ph.chance,
            &ph.autoTrigBeatDiv, &ph.trigPhase, &ph.posJit, &ph.pitchJit, &ph.durJit,
            &ph.ampJit, &ph.panAzJit};
}

bool scGrainBoxPoly::parameterHasConnection(const std::string& key) const {
    auto it = publishedEditorParameterHandles.find(key);
    if(it == publishedEditorParameterHandles.end() || !it->second) return false;
    return it->second->hasInConnection() || it->second->hasOutConnections();
}

bool scGrainBoxPoly::publishEditorParameterToNode(const std::string& key) {
    const EditorPublishAction* action = findPublishableEditorParameter(key);
    if(action == nullptr) return false;
    bool changed = action->publish();
    if(changed) parameterGroupChanged.notify(this);
    return changed;
}

bool scGrainBoxPoly::unpublishEditorParameterFromNode(const std::string& key) {
    auto it = publishedEditorParameterHandles.find(key);
    if(it == publishedEditorParameterHandles.end()) return false;

    onEditorParameterUnpublished(key);
    const std::string parameterName = it->second->getEscapedName();
    removeParameter(parameterName);
    publishedEditorParameterHandles.erase(it);
    publishedEditorParameterKeys.erase(std::remove(publishedEditorParameterKeys.begin(),
                                                   publishedEditorParameterKeys.end(),
                                                   key),
                                       publishedEditorParameterKeys.end());
    if(publishedEditorParameterHandles.empty() && publishedEditorSeparatorAdded) {
        removeSeparator("Published");
        publishedEditorSeparatorAdded = false;
    }
    parameterGroupChanged.notify(this);
    return true;
}

// Like the arpeggiator's, but incremental: parameters already published and
// still wanted are left alone (removing and re-adding them would drop the
// connections the container restored just before presetRecall), and a
// published parameter that has a connection is never removed.
void scGrainBoxPoly::syncPublishedEditorParameters(const std::vector<std::string>& keys) {
    std::vector<std::string> wanted;
    for(const std::string& key : keys) {
        if(findPublishableEditorParameter(key) == nullptr) continue;
        if(std::find(wanted.begin(), wanted.end(), key) == wanted.end()) wanted.push_back(key);
    }
    bool changed = false;
    const std::vector<std::string> current = publishedEditorParameterKeys;
    for(const std::string& key : current) {
        if(std::find(wanted.begin(), wanted.end(), key) != wanted.end()) continue;
        if(parameterHasConnection(key)) continue;
        changed = unpublishEditorParameterFromNode(key) || changed;
    }
    for(const std::string& key : wanted) {
        if(isEditorParameterPublished(key)) continue;
        const EditorPublishAction* action = findPublishableEditorParameter(key);
        if(action != nullptr) changed = action->publish() || changed;
    }
    if(changed) parameterGroupChanged.notify(this);
}

void scGrainBoxPoly::drawPublishedLabelUnderline(const std::string& key,
                                             const char* label,
                                             float frameWidth,
                                             bool checkbox) const {
    timeline.mark(key);
    if(!isEditorParameterPublished(key) || timeline.isHidden(key) || label == nullptr || label[0] == '\0' || label[0] == '#') return;

    const ImVec2 itemMin = ImGui::GetItemRectMin();
    const ImVec2 itemMax = ImGui::GetItemRectMax();
    const ImGuiStyle &style = ImGui::GetStyle();
    const float labelStartX = checkbox
        ? itemMin.x + ImGui::GetFrameHeight() + style.ItemInnerSpacing.x
        : itemMin.x + std::max(0.0f, frameWidth) + style.ItemInnerSpacing.x;
    const ImVec2 textSize = ImGui::CalcTextSize(label, nullptr, true);
    const float labelEndX = std::min(labelStartX + textSize.x, itemMax.x);
    if(labelEndX <= labelStartX) return;

    const float lineY = itemMax.y - 2.0f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(labelStartX, lineY),
                                        ImVec2(labelEndX, lineY),
                                        ImGui::GetColorU32(ImGuiCol_Text),
                                        1.0f);
}

void scGrainBoxPoly::drawPublishedCurrentItemUnderline(const std::string& key) const {
    timeline.mark(key);
    if(!isEditorParameterPublished(key) || timeline.isHidden(key)) return;

    const ImVec2 itemMin = ImGui::GetItemRectMin();
    const ImVec2 itemMax = ImGui::GetItemRectMax();
    if(itemMax.x <= itemMin.x) return;

    const float lineY = itemMax.y - 2.0f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(itemMin.x, lineY),
                                        ImVec2(itemMax.x, lineY),
                                        ImGui::GetColorU32(ImGuiCol_Text),
                                        1.0f);
}

void scGrainBoxPoly::drawNodePublishContextMenu(const std::string& key,
                                            const char* label,
                                            float frameWidth,
                                            bool checkbox) {
    drawPublishedLabelUnderline(key, label, frameWidth, checkbox);
    if(!ImGui::BeginPopupContextItem(("##PublishToNode_" + key).c_str())) return;

    drawNodePublishMenuItems(key);

    ImGui::EndPopup();
}

// A modulation target of its engine, or any other control: its engine's
// sources (global ones: engine 1's), as the control's menu chooses.
scModulation* scGrainBoxPoly::modulationOf(const std::string& key) const {
    for(auto& ph : playheads) if(ph->mod && ph->mod->targetOfKey.count(key)) return ph->mod.get();
    const EditorPublishAction* action = findPublishableEditorParameter(key);
    if(action && action->playhead >= 0 && action->playhead < (int)playheads.size()) return playheads[action->playhead]->mod.get();
    return nullptr;
}

void scGrainBoxPoly::drawModulationOverlay(const std::string& key, float value, float low, float high, bool logarithmic) const {
    if(scModulation* m = modulationOf(key)) m->drawOverlay(key, value, low, high, logarithmic);
}

void scGrainBoxPoly::drawModulationBars(const std::string& key, const std::vector<float>& values, float low, float high) const {
    if(scModulation* m = modulationOf(key)) m->drawBarsOverlay(key, values, low, high);
}

void scGrainBoxPoly::drawNodePublishMenuItems(const std::string& key, bool focusValue, const char* title) {
    const EditorPublishAction* action = findPublishableEditorParameter(key);
    ImGui::PushID(key.c_str());   // several parameters can share one menu (EQ bands)
    // Typed value: applied on Enter (closes the menu) or when the field loses focus
    if(action != nullptr && action->applyText && action->valueText) {
        static std::map<std::string, std::array<char, 512>> bufs;   // one per parameter
        auto& buf = bufs[key];
        const bool appearing = ImGui::IsWindowAppearing();
        if(appearing) std::snprintf(buf.data(), buf.size(), "%s", action->valueText().c_str());
        ImGui::TextDisabled("%s", title ? title
                                        : (action->isVector ? "Value (one for all voices, or a,b,c...)" : "Value"));
        ImGui::SetNextItemWidth(180.0f * ofxOceanodeShared::getZoomLevel());
        if(appearing && focusValue) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputText("##gbpTypedValue", buf.data(), buf.size(),
                                            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if(enter || ImGui::IsItemDeactivatedAfterEdit()) {
            action->applyText(std::string(buf.data()));
            if(enter) ImGui::CloseCurrentPopup();
        }
        ImGui::Separator();
    }
    if(action == nullptr) {
        ImGui::TextDisabled("Not publishable");
    } else if(timeline.isHidden(key)) {
        if(ImGui::MenuItem("Publish to Node GUI")) timeline.reveal(key);
    } else if(action->isPublished()) {
        ImGui::TextDisabled("Published in node");
        if(ImGui::MenuItem("Unpublish from Node")) {
            timeline.unpublish(key);
        }
    } else if(action->isAvailableInNode != nullptr && action->isAvailableInNode()) {
        ImGui::TextDisabled("Already in node");
    } else {
        if(ImGui::MenuItem("Publish to Node GUI")) {
            publishEditorParameterToNode(key);
        }
    }
    if(action != nullptr) timeline.menuItems(key, title);
    // a modulation target of its engine, or any other control: its engine's sources (global ones: engine 1's)
    {
        scModulation* m = nullptr;
        for(auto& ph : playheads) if(ph->mod && ph->mod->targetOfKey.count(key)) { m = ph->mod.get(); break; }
        if(!m && action && action->playhead >= 0 && action->playhead < (int)playheads.size()) m = playheads[action->playhead]->mod.get();
        if(m) m->modulateMenu(key);
    }
    ImGui::PopID();
}

// ════════════════════════════════════════════════════════════════════════════
// Preset
// ════════════════════════════════════════════════════════════════════════════
//
// Old presets/projects stored every GrainBox parameter as a node parameter,
// by name, and may connect to any of them. Now most are published on demand:
//   - values: every publishable parameter that is NOT currently in the node is
//     written by presetSave under its usual (escaped) name, and read back in
//     presetRecallAfterSettingParameters from that same name — so old presets'
//     values load whether or not the parameter is published.
//   - connections: the container restores connections right after
//     loadBeforeConnections. For a preset saved before publishing existed (no
//     "publishedEditorParameters" key), loadBeforeConnections publishes every
//     former node parameter present in the JSON, so any connection finds its
//     target; presetHasLoaded (after the connections) then unpublishes the
//     ones that ended up without a connection, leaving the minimal node.
//   - new presets: "publishedEditorParameters" lists the published keys; they
//     are published in loadBeforeConnections (before connections) and again
//     (incrementally) in presetRecallBeforeSettingParameters.

void scGrainBoxPoly::presetSave(ofJson& j) {
    for(auto& ph : playheads) ph->mod->saveLfoOutputs(j);
    Playhead& p0 = ph0();
    j["embedSamples"] = embedSamples.get();
    j["samplePath"] = mainSample.path;   // embedded in macroSave (it knows the folder)
    j["browseDir"]   = browser.getSavedDir();   // portable: relative inside the data folder
    // Playheads 2+: sample mode and own sample ("sampleOwn 2", "samplePath 2"...)
    for(auto& ph : playheads) {
        if(ph->index == 0) continue;
        j["sampleOwn"  + ph->sfx] = ph->ownSample;
        j["samplePath" + ph->sfx] = ph->own.path;
    }
    // Live input, any playhead ("sampleLive", "sampleLive 2"...)
    for(auto& ph : playheads) j["sampleLive" + ph->sfx] = ph->liveInput;
    j["inpoint"]     = p0.inPoint.get();
    j["outpoint"]    = p0.outPoint.get();
    j["envAttack"]   = p0.envAttack.get();
    j["envRelease"]  = p0.envRelease.get();
    j["envTension"]  = p0.envTension.get();
    j["waveZoom"]    = waveZoom;
    j["waveH"]       = waveH / std::max(0.01f, ofxOceanodeShared::getZoomLevel());
    j["waveScroll"]  = waveScroll;
    j["browserW"]    = browserW;
    j["numPlayheads"] = (int)playheads.size();
    j["activePlayhead"] = activePlayhead;
    j["globalTab"]      = globalTab;
    j["gbpTab"]         = windowTab;
    j["publishedEditorParameters"] = publishedEditorParameterKeys;
    timeline.save(j, "timelineHiddenEditorParameters");
    j["activeSnapshot"] = snaps.active;
    j["gbpSnapshots"]   = ofJson::array();   // (a copy: the library is in data/nodeSnapshots/GrainBox)
    {
        int last = -1;
        for(int k = 0; k < scSnapshots::SLOTS; k++) if(snaps.used[k]) last = k;
        for(int k = 0; k <= last; k++) j["gbpSnapshots"].push_back(snaps.used[k] ? snaps.slots[k] : ofJson(nullptr));
    }

    // Values of the parameters that are not in the node right now (the node
    // saves the others itself), under their usual names.
    for(const auto& action : publishableEditorParameters) {
        if(action.isAvailableInNode && action.isAvailableInNode()) continue;
        if(action.saveValue) action.saveValue(j);
    }

    // Playhead 1, legacy keys: audio vector params — framework auto-serialization
    // was unreliable for vector<float>; the first element is saved explicitly
    // (broadcast on restore).
    auto get0 = [](const ofParameter<vector<float>>& p) -> float {
        return p.get().empty() ? 0.0f : p.get()[0];
    };
    j["amp"]         = get0(p0.amp);
    j["pitch"]       = get0(p0.pitch);
    j["duration"]    = get0(p0.duration);
    j["position"]    = get0(p0.position);
    j["panaz"]       = get0(p0.panAz);
    j["chance"]      = get0(p0.chance);
    j["interval"]    = get0(p0.autoTrigBeatDiv);   // current Time Units
    j["trigphase"]   = get0(p0.trigPhase);
    j["posjit"]      = get0(p0.posJit);
    j["pitchjit"]    = get0(p0.pitchJit);
    j["durjit"]      = get0(p0.durJit);
    j["ampjit"]      = get0(p0.ampJit);
    j["panazjit"]    = get0(p0.panAzJit);
    j["levels"]      = get0(p0.levels);

    // Modulation: each engine's matrix and counts (its controls are saved above;
    // a modulated one: its own value)
    for(auto& ph : playheads) ph->mod->patchBases(j);
    for(auto& ph : playheads) ph->mod->save(j, "gbpMod" + ph->sfx);
}

// The legacy keys presetSave writes repeat a parameter of playhead 1 under a
// second name ("levels" for Levels). While a cable or a timeline track sets
// that parameter, the copy is what is playing and not an edit of the preset:
// the unsaved-changes check leaves it out. (Set by hand, it is still compared.)
bool scGrainBoxPoly::shouldReviewPresetSaveField(const std::string& field, const ofJson&) const {
    if(playheads.empty()) return true;
    const Playhead& p0 = *playheads[0];
    const std::pair<const char*, const ofAbstractParameter*> legacy[] = {
        {"amp", &p0.amp}, {"pitch", &p0.pitch}, {"duration", &p0.duration}, {"position", &p0.position},
        {"panaz", &p0.panAz}, {"chance", &p0.chance}, {"interval", &p0.autoTrigBeatDiv}, {"trigphase", &p0.trigPhase},
        {"posjit", &p0.posJit}, {"pitchjit", &p0.pitchJit}, {"durjit", &p0.durJit}, {"ampjit", &p0.ampJit},
        {"panazjit", &p0.panAzJit}, {"levels", &p0.levels}, {"inpoint", &p0.inPoint}, {"outpoint", &p0.outPoint},
        {"envAttack", &p0.envAttack}, {"envRelease", &p0.envRelease}, {"envTension", &p0.envTension}};
    for(const auto& [key, p] : legacy) {
        if(field != key) continue;
        // (Its node parameter, when the control is in the node at all.)
        auto& group = const_cast<scGrainBoxPoly*>(this)->getParameterGroup();
        const std::string name = p->getEscapedName();
        if(!group.contains(name)) return true;
        auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(name));
        return parameter == nullptr || !(parameter->hasInConnection() || parameter->isTimelined());
    }
    return true;
}

// Every node save calls presetSave and then macroSave with its folder: the
// samples are embedded here, and not for a copy/paste (see saveRoot).
void scGrainBoxPoly::macroSave(ofJson& j, std::string path) {
    if(!embedSamples.get()) return;
    const std::string root = scSampleEmbedding::saveRoot(path);
    if(root.empty()) return;
    for(auto& ph : playheads) {
        const std::string key = "samplePath" + ph->sfx;
        if(j.contains(key)) scSampleEmbedding::embedInto(j[key], root);
    }
}

void scGrainBoxPoly::loadBeforeConnections(ofJson& j) {
    scDroneMode::migrate(j);
    loadingPreset = true;    // cleared in presetRecallAfterSettingParameters / presetHasLoaded
    deserializeParameter(j, syncToTransportP);
    if(j.contains("browseDir") && j["browseDir"].is_string()) browser.loadSavedDir(j["browseDir"].get<std::string>());
    // Playheads first: their published parameters must exist before connections.
    int n = 1;
    if(j.contains("numPlayheads") && j["numPlayheads"].is_number()) n = j["numPlayheads"].get<int>();
    setNumPlayheads(n);
    for(auto& ph : playheads) ph->mod->loadLfoOutputs(j);

    legacyAutoPublishedKeys.clear();
    if(j.contains("publishedEditorParameters") && j["publishedEditorParameters"].is_array()) {
        std::vector<std::string> keys;
        try { keys = j["publishedEditorParameters"].get<std::vector<std::string>>(); } catch(...) {}
        syncPublishedEditorParameters(keys);
        timeline.load(j, "timelineHiddenEditorParameters");
    } else {
        // Saved before Publish to Node existed: every one of these was a node
        // parameter and may be the target of a saved connection.
        bool changed = false;
        for(const auto& action : publishableEditorParameters) {
            if(!action.legacyNodeParameter || !j.contains(action.key)) continue;
            if(action.isPublished() || (action.isAvailableInNode && action.isAvailableInNode())) continue;
            if(action.publish()) {
                legacyAutoPublishedKeys.push_back(action.key);
                changed = true;
            }
        }
        if(changed) parameterGroupChanged.notify(this);
    }
}

void scGrainBoxPoly::presetRecallBeforeSettingParameters(ofJson& j) {
    scDroneMode::migrate(j);
    loadingPreset = true;    // values arrive in the preset's time unit (see timeUnitsP)
    int n = 1;
    if(j.contains("numPlayheads") && j["numPlayheads"].is_number()) n = j["numPlayheads"].get<int>();
    setNumPlayheads(n);
    for(const auto& ph:playheads)j=gbpRoutedStretch(j,ph->mod->sourceCount(),MOD_TARGETS,ph->sfx,effectiveBpm(),posScaleSec(*ph));
    // Pitch arrives in the preset's units: its mode first (none: from before
    // Pitch Mode, Semitones)
    for(auto& ph : playheads) {
        const std::string k = ph->pitchMode.getEscapedName();
        int mode = 0;
        if(j.contains(k)) {
            if(j[k].is_number()) mode = j[k].get<int>();
            else if(j[k].is_string()) mode = ofToInt(j[k].get<std::string>());
        }
        ph->pitchMode.set(std::clamp(mode, 0, 1));
    }
    if(j.contains("publishedEditorParameters") && j["publishedEditorParameters"].is_array()) {
        std::vector<std::string> keys;
        try { keys = j["publishedEditorParameters"].get<std::vector<std::string>>(); } catch(...) {}
        syncPublishedEditorParameters(keys);
        timeline.load(j, "timelineHiddenEditorParameters");
    }
    // Old preset: leave the published set as loadBeforeConnections made it.
}

void scGrainBoxPoly::presetHasLoaded() {
    loadingPreset = false;
    timeDirty = true;
    // Old project: the connections are restored now; hide what nobody uses.
    for(const auto& key : legacyAutoPublishedKeys)
        if(!parameterHasConnection(key)) unpublishEditorParameterFromNode(key);
    legacyAutoPublishedKeys.clear();
}

void scGrainBoxPoly::presetRecallAfterSettingParameters(ofJson& j) {
    scDroneMode::migrate(j);
    embedSamples = j.value("embedSamples", true);
    Playhead& p0 = ph0();

    // Features newer than the preset: back to their defaults (= today's sound),
    // so recalling an old preset on a node that had them on behaves like a
    // fresh node.
    {
        auto rs = [this, &j](auto& p, auto def) {
            const std::string k = p.getEscapedName();
            if(!j.contains(k) && !getParameterGroup().contains(k)) p.set(def);
        };
        auto rv = [this, &j](ofParameter<vector<float>>& p, float def) {
            const std::string k = p.getEscapedName();
            if(!j.contains(k) && !getParameterGroup().contains(k)) p.set(vector<float>{def});
        };
        rs(transposeP, 0.0f); rs(volumeP, 1.0f); rs(speedP, 1.0f);
        rs(timeUnitsP, 0);   // before the values: old presets are Relative
        rs(snaps.morphP, 0.0f); rs(snaps.morphAP, 0); rs(snaps.morphBP, 0); rs(snaps.morphTimeP, 4.0f); rs(snaps.morphBeatsP, true);
        rs(snaps.morphCurveP, 1); rs(snaps.morphSwitchP, 1); rs(snaps.morphGlideP, false);
        rs(gPosP, 0.0f); rs(gDurP, 0.0f); rs(gChanceP, 0.0f);
        for(int st = 0; st < FX_COUNT; st++) rs(fxOnP[st], false);
        for(int b = 0; b < 5; b++) rs(eqGainP[b], 0.0f);
        {   // band frequencies / shapes (not in presets before the EQ editor)
            const float eqFreqDef[5] = {80.0f, 250.0f, 1000.0f, 4000.0f, 12000.0f};
            for(int b = 0; b < 5; b++) { rs(eqFreqP[b], eqFreqDef[b]); rs(eqShapeP[b], 1.0f); }
        }
        rs(eqMixP, 1.0f);
        rs(echoDelayP, 0.2f); rs(echoBeatsP, false); rs(echoBeatValP, 0.75f); rs(echoFeedP, 0.5f); rs(echoCutoffP, 60.0f); rs(echoMixP, 0.35f);
        rs(revSizeP, 30.0f); rs(revDecayP, 4.0f); rs(revPredelayP, 20.0f);
        rs(revLowpassP, 10000.0f); rs(revMixP, 0.33f);
        rs(revPositionP, 0.8f); rs(revSpreadP, 0.15f);
        // Compressor / Blur: newer than the older presets (off, PolyComb's defaults)
        rs(compThresholdP, -18.0f); rs(compRatioP, 3.0f); rs(compKneeP, 6.0f); rs(compAttackP, 10.0f);
        rs(compReleaseP, 150.0f); rs(compMakeupP, 0.0f); rs(compAutoP, false); rs(compRmsP, 0.0f);
        rs(compHpfP, 20.0f); rs(compMixP, 1.0f);
        rs(blurTimeP, 8.0f); rs(blurAmountP, 0.75f); rs(blurDensityP, 0.55f); rs(blurSpreadP, 1.0f);
        rs(blurLowCutP, 20.0f); rs(blurHighCutP, 20000.0f); rs(blurMixP, 0.5f);
        rs(echoFilterP, 0); rs(echoResonanceP, 0.2f);
        // The Boxes' echo (2026-10-27): older presets had no ping-pong; the
        // reverb's tank settings were fixed at these values
        rs(echoPingPongP, 0.0f);
        rs(revHiDampP, 6.0f); rs(revLoDampP, 0.0f); rs(revModRateP, 0.2f); rs(revSpinP, 1.0f); rs(revWanderP, 0.25f);
        for(auto& ph : playheads) {
            rs(ph->mute, false); rs(ph->solo, false); rs(ph->sampleGain, 1.0f);
            rs(ph->filterType, 0); rs(ph->cutoff, 1000.0f); rs(ph->filterQ, 0.707f);
            rs(ph->latchAmp, false); rs(ph->latchCut, false);
            rs(ph->scaleType, 0); rs(ph->scaleRoot, 0); rs(ph->scaleMask, 4095);
            rs(ph->envShape, 0); rs(ph->liveLength, 4.0f); rs(ph->freeze, false);
            rs(ph->feedback, 0.0f); rs(ph->fbTone, 0.5f);
            rv(ph->reverse, 0.0f);
            rs(ph->channels, 0); rs(ph->chanOffset, 0); rs(ph->numPlayheads, 1);
            rs(ph->intervalUnit, 2); rs(ph->monoTrig, false);
            if(!j.contains(ph->phaseOff.getEscapedName())) ph->phaseOff.set(0.0f);
            rs(ph->grainless, false); rs(ph->liveLenBeats, false);
            rs(ph->delayJump, false); rs(ph->delayGlide, 50.0f); rs(ph->overlap, 1.0f);
            rs(ph->grainTail, 0.0f); rs(ph->positionModSpan,1.0f); rs(ph->positionModUnit,0);
            rv(ph->autoTrigBeatDiv, defaultInterval(ph->intervalUnit.get()));
            rv(ph->trigPhase, 0.0f); rs(ph->maxGrains, 0);
            rv(ph->gate, 0.0f); rs(ph->placement, 0); rs(ph->spreadWidth, 1.0f); rs(ph->stereoWidth, 0.0f);
            rs(ph->drone, false);
            rs(ph->ampA, 0.01f); rs(ph->ampD, 0.3f); rs(ph->ampS, 1.0f); rs(ph->ampR, 0.5f);
            rs(ph->ampCA, -4.0f); rs(ph->ampCD, -4.0f); rs(ph->ampCR, -4.0f);
            rs(ph->freezeOnGate,false);rs(ph->followScanPitch,false);
        }
        if(fxMode) rs(wetModeP, 0);
    }

    // Parameters not in the node: values by their usual names (old presets
    // wrote all of them there as node parameters).
    for(const auto& action : publishableEditorParameters) {
        if(action.isAvailableInNode && action.isAvailableInNode()) continue;
        if(!action.loadValue || !j.contains(action.key)) continue;
        action.loadValue(j[action.key]);
    }
    // Modulation: each engine's matrix and counts; presets from before it:
    // nothing routed, their per-target LFOs turned into routed LFOs
    for(auto& ph : playheads) {
        auto& m = *ph->mod;
        const std::string pre = "gbpMod" + ph->sfx;
        if(j.contains(pre + "Matrix")) { m.load(j, pre); migrateAmpEnvelope(*ph, j); }
        else {
            std::fill(m.matrix.begin(), m.matrix.end(), 0.0f);
            m.lfoCount = m.envCount = m.extCount = 0;
            migrateOldLfos(*ph, j);
        }
        m.afterLoad();
        ph->modDirty = true;
    }

    if(j.contains("samplePath") && !j["samplePath"].get<std::string>().empty()){
        // The same file again (a preset recall): keep the buffers the synths
        // are reading rather than freeing and re-reading them
        const std::string path = scSampleEmbedding::resolve(j["samplePath"].get<std::string>());
        // buffers from before a server reboot are gone: read again then
        bool live = !mainSample.bufs.empty();
        for(const auto& [srv, bufs] : mainSample.bufs)
            for(auto* b : bufs)
                if(!srv || !b || b->index < 0 || b->index >= (int)srv->buffers.size() || srv->buffers[b->index] != b) live = false;
        if(path != mainSample.path || !live) loadSample(path);
    }
    if(j.contains("browseDir") && j["browseDir"].is_string()) browser.loadSavedDir(j["browseDir"].get<std::string>());
    // Live input (any playhead; "sampleLive", "sampleLive 2"...; old presets: off)
    for(auto& ph : playheads) {
        const std::string liveKey = "sampleLive" + ph->sfx;
        // (GrainFxBox: always; a GrainBox from before the split: tools/migrate_grainfxbox.py)
        setLiveInput(*ph, fxMode || (j.contains(liveKey) && j[liveKey].is_boolean() && j[liveKey].get<bool>()));
    }
    // Playheads 2+: own sample or shared (old presets: shared)
    for(auto& ph : playheads) {
        if(ph->index == 0) continue;
        const std::string ownKey = "sampleOwn" + ph->sfx, pathKey = "samplePath" + ph->sfx;
        bool own = false;
        if(j.contains(ownKey) && j[ownKey].is_boolean()) own = j[ownKey].get<bool>();
        std::string path;
        if(j.contains(pathKey) && j[pathKey].is_string()) path = scSampleEmbedding::resolve(j[pathKey].get<std::string>());
        if(own) {
            if(ph->ownSample) {
                if(!path.empty() && path != ph->own.path) loadSampleInto(ph->own, path);
            } else {
                ph->own.path = path;       // setOwnSample loads it (or the shared file if empty)
                setOwnSample(*ph, true);
            }
        } else {
            setOwnSample(*ph, false);
            ph->own.path = path;
        }
    }
    if(j.contains("inpoint"))    p0.inPoint.set(j["inpoint"].get<float>());
    if(j.contains("outpoint"))   p0.outPoint.set(j["outpoint"].get<float>());
    if(j.contains("envAttack"))  p0.envAttack.set(j["envAttack"].get<float>());
    if(j.contains("envRelease")) p0.envRelease.set(j["envRelease"].get<float>());
    if(j.contains("envTension")) p0.envTension.set(j["envTension"].get<float>());
    if(j.contains("waveZoom"))   waveZoom   = j["waveZoom"].get<float>();
    if(j.contains("waveH") && j["waveH"].is_number())
        waveH = std::max(40.0f, j["waveH"].get<float>()) * ofxOceanodeShared::getZoomLevel();
    if(j.contains("waveScroll")) waveScroll = j["waveScroll"].get<float>();
    if(j.contains("browserW"))   browserW   = j["browserW"].get<float>();
    if(j.contains("activePlayhead") && j["activePlayhead"].is_number())
        activePlayhead = std::max(0, std::min((int)playheads.size() - 1, j["activePlayhead"].get<int>()));
    globalTab = j.contains("globalTab") && j["globalTab"].is_boolean() && j["globalTab"].get<bool>();
    windowTab = j.contains("gbpTab") && j["gbpTab"].is_number_integer()
              ? std::clamp(j["gbpTab"].get<int>(), 0, TAB_COUNT - 1) : globalTab ? TAB_MIXER : TAB_GRAINS;
    tabsInitialized = false;   // select the restored tab on the next draw
    for(auto& ph : playheads) {
        computeEnvData(*ph);
        ph->envNeedsUpdate = true;
    }

    // Playhead 1, legacy keys: restored as uniform vectors of the current
    // channel count (as before).
    int nch = numChannelsP.get();
    auto setVf = [nch](ofParameter<vector<float>>& p, const ofJson& root,
                       const std::string& key) {
        if(!root.contains(key)) return;
        float v = root[key].get<float>();
        (void)nch;
        p.set(vector<float>{v});   // one value: applies to every playhead
    };

    setVf(p0.amp,             j, "amp");
    setVf(p0.pitch,           j, "pitch");
    setVf(p0.duration,        j, "duration");
    setVf(p0.position,        j, "position");
    setVf(p0.panAz,           j, "panaz");
    setVf(p0.chance,          j, "chance");
    setVf(p0.autoTrigBeatDiv, j, "interval");
    setVf(p0.trigPhase,       j, "trigphase");
    setVf(p0.posJit,          j, "posjit");
    setVf(p0.pitchJit,        j, "pitchjit");
    setVf(p0.durJit,          j, "durjit");
    setVf(p0.ampJit,          j, "ampjit");
    setVf(p0.panAzJit,        j, "panazjit");
    setVf(p0.levels,          j, "levels");
    // Snapshots: they live in the shared library, not in the preset. A preset
    // saved with snapshots before that fills the library only while it is empty.
    {
        if(snaps.empty() && j.contains("gbpSnapshots") && j["gbpSnapshots"].is_array()) {
            const auto& a = j["gbpSnapshots"];
            bool any = false;
            for(int k = 0; k < std::min(scSnapshots::SLOTS, (int)a.size()); k++)
                if(a[k].is_object()) { snaps.slots[k] = a[k]; snaps.used[k] = true; any = true; }
            if(any) snaps.saveLibrary();
        }
    }
    loadingPreset = false;
    timeDirty = true;        // ranges + one consistent send (update)
}

bool scGrainBoxPoly::snapshotExcluded(const std::string& key) const {
    return key.rfind("SyncGate", 0) == 0 || key.rfind("Trigger", 0) == 0
        || key.rfind("Gate", 0) == 0 || key.rfind("Ext_", 0) == 0          // played, not the sound
        || key.rfind("Live Length", 0) == 0 || key.rfind("LiveLenBeats", 0) == 0
        || key.rfind("Morph", 0) == 0
        || scSnapshots::isOwnKey(key);
}

ofJson scGrainBoxPoly::captureSnapshot() const {
    ofJson snap = ofJson::object();
    for(const auto& a : publishableEditorParameters)
        if(a.saveValue && !snapshotExcluded(a.key)) a.saveValue(snap);
    for(const auto& ph:playheads)if(!ph->voiceMorphWeights.empty() && !scVoiceCountMorph::single(ph->voiceMorphWeights))snap["_grainVoiceBlend"+ph->sfx]=ph->voiceMorphWeights;
    for(const auto& ph : playheads) ph->mod->patchBases(snap);
    for(const auto& ph : playheads) ph->mod->save(snap, "gbpMod" + ph->sfx);   // routing + counts
    return snap;
}

ofxOceanodeNodeModel::MorphKeys scGrainBoxPoly::morphKeys() const {
    MorphKeys k;
    for(const auto& a : publishableEditorParameters) {
        if(scSnapshots::isOwnKey(a.key)) k.ignored.push_back(a.key);
        else if(a.saveValue && !snapshotExcluded(a.key)) k.blended.push_back(a.key);
    }
    for(const char* legacy : {"amp", "pitch", "duration", "position", "panaz", "chance", "interval", "trigphase", "posjit",
                              "pitchjit", "durjit", "ampjit", "panazjit", "levels", "inpoint", "outpoint", "envAttack",
                              "envRelease", "envTension"}) k.blended.push_back(legacy);
    for(const auto& ph : playheads) for(const auto& m : gbpModKeys()) k.blended.push_back("gbpMod" + ph->sfx + m);
    for(const char* ui : {"embedSamples", "browseDir", "waveZoom", "waveH", "waveScroll", "browserW", "activePlayhead",
                          "globalTab", "gbpTab", "activeSnapshot", "gbpSnapshots"}) k.ignored.push_back(ui);
    return k;
}

ofxOceanodeNodeModel::MorphHint scGrainBoxPoly::morphHint(const ofxOceanodeAbstractParameter& p) const {
    const std::string key = p.getEscapedName();
    if(key == numChannelsP.getEscapedName()) return MorphHint::Structural;
    // the window; Snapshot / Morph... (a morph of their own)
    if(key == showWindow.getEscapedName() || scSnapshots::isOwnKey(key)) return MorphHint::Skip;
    return MorphHint::Interpolate;   // Playheads and the sound's controls: blended (morphKeys)
}

bool scGrainBoxPoly::morphCheck(const ofJson& target, std::string& reason) const {
    if(!target.is_object()) { reason = "no saved GrainBox sound"; return false; }
    // presets from before modulation: their old LFOs are migrated by a recall only
    for(const auto& ph : playheads)
        if(!target.contains("gbpMod" + ph->sfx + "Matrix")) { reason = "saved before GrainBox modulation"; return false; }
    return true;
}

ofJson scGrainBoxPoly::snapshotOf(const ofJson& saved) const {
    ofJson j=saved;
    for(const auto& ph:playheads)j=gbpRoutedStretch(j,ph->mod->sourceCount(),MOD_TARGETS,ph->sfx,effectiveBpm(),posScaleSec(*ph));
    ofJson s = ofJson::object();
    for(const auto& a : publishableEditorParameters)
        if(a.saveValue && !snapshotExcluded(a.key) && j.contains(a.key)) s[a.key] = j[a.key];
    // engine 1's legacy keys: one value (as presetRecallAfterSettingParameters)
    const Playhead& p0 = *playheads[0];
    const std::pair<const char*, const ofAbstractParameter*> legacy[] = {
        {"amp", &p0.amp}, {"pitch", &p0.pitch}, {"duration", &p0.duration}, {"position", &p0.position},
        {"panaz", &p0.panAz}, {"chance", &p0.chance}, {"interval", &p0.autoTrigBeatDiv}, {"trigphase", &p0.trigPhase},
        {"posjit", &p0.posJit}, {"pitchjit", &p0.pitchJit}, {"durjit", &p0.durJit}, {"ampjit", &p0.ampJit},
        {"panazjit", &p0.panAzJit}, {"levels", &p0.levels}, {"inpoint", &p0.inPoint}, {"outpoint", &p0.outPoint},
        {"envAttack", &p0.envAttack}, {"envRelease", &p0.envRelease}, {"envTension", &p0.envTension}};
    for(const auto& [key, p] : legacy) if(j.contains(key) && j[key].is_number()) s[p->getEscapedName()] = j[key];
    for(const auto& ph : playheads) {
        for(const auto& m : gbpModKeys()) if(j.contains("gbpMod" + ph->sfx + m)) s["gbpMod" + ph->sfx + m] = j["gbpMod" + ph->sfx + m];
        const std::string shared = "gbpMod" + ph->sfx + "RandomShared";
        if(j.contains(shared)) s[shared] = j[shared];
    }
    return s;
}

bool scGrainBoxPoly::morphBegin(const ofJson& target, std::string& reason) {
    return morphCheck(target, reason) && macroMorph.begin(snaps, snapshotOf(target), reason);
}

// Values arrive in the snapshot's units (as a preset: no conversion), then
// one consistent send (timeDirty -> update)
ofJson scGrainBoxPoly::pitchInCurrentUnits(const ofJson& snap) const {
    if(!snap.is_object()) return snap;
    ofJson out = snap;
    for(const auto& ph : playheads) {
        const std::string pitchKey = ph->pitch.getEscapedName(), modeKey = ph->pitchMode.getEscapedName();
        int mode = 0;
        if(out.contains(modeKey)) {
            if(out[modeKey].is_number()) mode = out[modeKey].get<int>();
            else if(out[modeKey].is_string()) mode = ofToInt(out[modeKey].get<std::string>());
            out.erase(modeKey);
        }
        const int current = ph->pitchMode.get();
        if(!out.contains(pitchKey) || mode == current) continue;
        const float shift = current == 1 ? 60.0f : -60.0f;
        auto& v = out[pitchKey];
        if(v.is_number()) v = v.get<float>() + shift;
        else if(v.is_array()) for(auto& x : v) if(x.is_number()) x = x.get<float>() + shift;
    }
    return out;
}

void scGrainBoxPoly::applySnapshot(const ofJson& snapInSaved) {
    const auto snapIn = scDroneMode::migrated(snapInSaved);
    if(!snapIn.is_object()) return;
    ofJson snap=pitchInCurrentUnits(snapIn);
    for(const auto& ph:playheads)snap=gbpRoutedStretch(snap,ph->mod->sourceCount(),MOD_TARGETS,ph->sfx,effectiveBpm(),posScaleSec(*ph));
    for(auto& ph : playheads) {
        if(!snap.contains(ph->drone.getEscapedName())) ph->drone = false;
        if(!snap.contains(ph->freezeOnGate.getEscapedName()))ph->freezeOnGate=false;
        if(!snap.contains(ph->followScanPitch.getEscapedName()))ph->followScanPitch=false;
        if(!snap.contains(ph->grainTail.getEscapedName())) ph->grainTail=0.0f;
        if(!snap.contains(ph->positionModSpan.getEscapedName())) ph->positionModSpan=1.0f;
        if(!snap.contains(ph->positionModUnit.getEscapedName())) ph->positionModUnit=0;
    }
    const bool wasLoading = loadingPreset;
    loadingPreset = true;
    std::vector<std::pair<std::function<void(const ofJson&)>, ofJson>> todo;
    for(const auto& a : publishableEditorParameters)
        if(a.loadValue && !snapshotExcluded(a.key) && snap.contains(a.key))
            todo.emplace_back(a.loadValue, snap[a.key]);
    for(auto& [load, v] : todo) {
        try { load(v); } catch(...) {}
    }
    // snapshots from before the Compressor / Blur: both off
    for(int st : {(int)FX_COMP, (int)FX_BLUR})
        if(!snap.contains(fxOnP[st].getEscapedName())) fxOnP[st].set(false);
    for(auto& ph : playheads) {
        prepareVoiceMorph(*ph,snap,snap,0);
        // values were loaded with the preset-loading guard on: send them all
        sendAllParams(*ph);
        const std::string pre = "gbpMod" + ph->sfx;
        if(!snap.contains(pre + "Matrix")) continue;
        ph->mod->load(snap, pre);
        migrateAmpEnvelope(*ph, snap);
        ph->mod->afterLoad();
    }
    loadingPreset = wasLoading;
    timeDirty = true;
}

// A square 4 x 4 matrix of side w (left of the waveform)
// ── Snapshot library / banks ──────────────────────────────────────────────────
// {"gbpSnapshotBank": 1, "active": n, "slots": [16 x (object | null)]}
// As the other nodes (ChordSequence, PolyphonicArpeggiatorGUI...):
// data/nodeSnapshots/GrainBox/snapshot_<slot>.json, one file per slot,
// with its "name". Banks: data/nodeSnapshots/GrainBox/banks/<name>.json.
// (nodeSnapshots/GrainBoxPoly, from before the node's rename, is copied over
// once; the old folder stays.)
// What earlier builds saved (Supercollider/GrainBoxSnapshots, or a single
// _current.json) is taken over once, if there are no slot files yet.
// newest change among the slot files (another node / app wrote them?)
// ── Morph ─────────────────────────────────────────────────────────────────────
// Every parameter both states hold: continuous ones glide, switches jump at
// the switch point; a value in a time unit that differs between a and b jumps
// too (the two numbers are not comparable). As a preset: values arrive in
// their units (no conversion), one consistent send at the next update.
void scGrainBoxPoly::prepareVoiceMorph(Playhead& ph,const ofJson& a,const ofJson& b,float t){
    const auto key=ph.numPlayheads.getEscapedName(),metadata="_grainVoiceBlend"+ph.sfx;
    const auto pin=publishedEditorParameterHandles.find(key);
    if(pin!=publishedEditorParameterHandles.end() && pin->second->hasInConnection()){
        ph.voiceMorphWeights.clear();ph.voiceMorphCapacity=0;ph.voiceMorphRetireAt=-1;return;
    }
    auto endpoint=[&](const ofJson& sound){
        auto values=sound.contains(key)?scModulationMorph::numbers(sound[key]):std::vector<float>{};
        ofJson out={{"voices",values.empty()?ph.numPlayheads.get():int(values[0])}};
        if(sound.contains(metadata))out[scVoiceCountMorph::key]=sound[metadata];return out;
    };
    const int before=phVoices(ph);
    ph.voiceMorphWeights=scVoiceCountMorph::blend(endpoint(a),endpoint(b),t,ph.numPlayheads.get(),MAX_VOICES);
    const int wanted=scVoiceCountMorph::activeCount(ph.voiceMorphWeights);
    ph.voiceMorphCapacity=std::max(before,wanted);ph.voiceMorphRetireAt=ofGetElapsedTimef()+.35f;
    ph.numPlayheads=wanted;
    for(auto* sm:allServers)if(sm && sm->getServer()){
        replaceCtl(ph,sm->getServer());syncVoiceCount(ph,sm->getServer());
    }
    // Only a changed voice count rebuilt anything; the morph's own controls
    // are sent by applyMorph (every frame of a glide lands here)
    if(before!=phVoices(ph))sendAllParams(ph);
}

void scGrainBoxPoly::applyMorph(const ofJson& aInSaved, const ofJson& bInSaved, float t, bool sw) {
    const auto aIn = scDroneMode::migrated(aInSaved), bIn = scDroneMode::migrated(bInSaved);
    if(!aIn.is_object() || !bIn.is_object()) return;
    ofJson a = pitchInCurrentUnits(aIn), b = pitchInCurrentUnits(bIn);
    for(const auto& ph:playheads){a=gbpRoutedStretch(a,ph->mod->sourceCount(),MOD_TARGETS,ph->sfx,effectiveBpm(),posScaleSec(*ph));b=gbpRoutedStretch(b,ph->mod->sourceCount(),MOD_TARGETS,ph->sfx,effectiveBpm(),posScaleSec(*ph));}
    for(const auto& ph : playheads) {
        for(auto* endpoint : {&a,&b}) {
            if(!endpoint->contains(ph->positionModSpan.getEscapedName())) (*endpoint)[ph->positionModSpan.getEscapedName()]=1.0f;
            if(!endpoint->contains(ph->positionModUnit.getEscapedName())) (*endpoint)[ph->positionModUnit.getEscapedName()]=0;
            if(!endpoint->contains(ph->freezeOnGate.getEscapedName()))(*endpoint)[ph->freezeOnGate.getEscapedName()]=false;
            if(!endpoint->contains(ph->followScanPitch.getEscapedName()))(*endpoint)[ph->followScanPitch.getEscapedName()]=false;
            if(!endpoint->contains(ph->grainTail.getEscapedName())) (*endpoint)[ph->grainTail.getEscapedName()]=0.0f;
        }
        const auto key = ph->drone.getEscapedName();
        if(!a.contains(key)) a[key] = false;
        if(!b.contains(key)) b[key] = false;
    }
    auto differ = [&](const std::string& k) { return a.contains(k) && b.contains(k) && a[k] != b[k]; };
    const bool tuDiff = differ(timeUnitsP.getEscapedName());
    const bool wasLoading = loadingPreset;
    loadingPreset = true;
    for(auto& ph:playheads)prepareVoiceMorph(*ph,a,b,t);
    std::vector<std::function<void()>> todo;
    for(const auto& act : publishableEditorParameters) {
        bool count=false;for(const auto& ph:playheads)count|=act.key==ph->numPlayheads.getEscapedName();
        if(count)continue;
        if(!act.morph || snapshotExcluded(act.key) ||
           (publishedEditorParameterHandles.count(act.key) && publishedEditorParameterHandles.at(act.key)->hasInConnection()) ||
           !a.contains(act.key) || !b.contains(act.key)) continue;
        const bool step = (act.unitClass == 1 && tuDiff) || (act.unitClass == 2 && differ(act.unitKey));
        const auto& x = a[act.key];
        const auto& y = b[act.key];
        auto fn = act.morph;
        todo.push_back([fn, &x, &y, t, sw, step]() { fn(x, y, t, sw, step); });
    }
    for(auto& f : todo) { try { f(); } catch(...) {} }
    // Shared route/base interpolation; missing routes fade from/to zero.
    const ofJson& r = sw ? b : a;
    for(auto& ph : playheads) {
        const std::string pre = "gbpMod" + ph->sfx;
        auto& m = *ph->mod;
        const auto before = m.matrix;
        const int lc = m.lfoCount, ec = m.envCount, xc = m.extCount;
        m.loadMorph(a,b,t,sw,pre,[this](const std::string& key){
            auto it=publishedEditorParameterHandles.find(key);return it!=publishedEditorParameterHandles.end() && it->second->hasInConnection();
        });
        migrateAmpEnvelope(*ph,r);
        m.afterLoad();
        if(m.matrix != before || m.lfoCount != lc || m.envCount != ec || m.extCount != xc) m.refresh();
    }
    loadingPreset = wasLoading;
    timeDirty = true;
}
