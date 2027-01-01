//
//  scMixerProTimeline.inl
//  ofxOceanodeSuperCollider
//
//  scMixerPro: the strips as the timeline, the assistant and other nodes ask for them
//  (claim, state, insert and remove, buses and returns by kind, FX tracks' outputs
//  and routes, mute gates, names and levels).
//  Part of scMixerPro.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

int scMixerPro::claimStrip(const std::string& name, const ofColor& color) {
    // A Num Inputs change still waiting for update() first: applied later, it
    // could remove the strip claimed here.
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    int index = -1;
    const int count = std::min((int)tracks.size(), (int)inputs.size());
    for(int i = 0; i < count && index < 0; i++)
        if(inputs[i].get().getNodeRef() == nullptr) index = i;
    if(index < 0) {
        if((int)tracks.size() >= MAX_TRACKS) return -1;
        // At once, as a preset sets the count (not through Num Inputs' listener,
        // which waits for the next update).
        setTrackCount((int)tracks.size() + 1);
        index = (int)tracks.size() - 1;
    }
    // (A strip an FX track left: an ordinary strip again, at unity.)
    applyFxRole(*tracks[index], 0);
    setStripLook(index, name, color);
    return index;
}

ofxOceanodeAbstractParameter* scMixerPro::stripInput(int index) {
    if(index < 0 || index >= (int)inputs.size() || index >= (int)tracks.size()) return nullptr;
    auto& group = getParameterGroup();
    const std::string name = inputs[index].getName();
    if(!group.contains(name)) return nullptr;
    return dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(name));
}

int scMixerPro::stripOfInput(ofxOceanodeAbstractParameter& input) const {
    if(input.getNodeModel() != this) return -1;
    const int count = std::min((int)tracks.size(), (int)inputs.size());
    for(int i = 0; i < count; i++)
        if(inputs[i].getName() == input.getName()) return i;
    return -1;
}

ofJson scMixerPro::stripState(int index) {
    if(index < 0 || index >= (int)tracks.size()) return ofJson();
    return saveStrip(*tracks[index]);
}

bool scMixerPro::setStripState(int index, const ofJson& state) {
    if(index < 0 || index >= (int)tracks.size() || !state.is_object()) return false;
    // A state of a few keys (the timeline's, the assistant's) leaves the strip
    // on its server; a whole one names it.
    if(state.contains("server")) loadStrip(*tracks[index], state);
    else {
        ofJson whole = state;
        whole["server"] = tracks[index]->server;
        loadStrip(*tracks[index], whole);
    }
    syncTrackInputNames();
    syncFaderNames();
    updateMutes();
    return true;
}

bool scMixerPro::removeStrip(int index) {
    if(index < 0 || index >= (int)tracks.size()) return false;
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    if(tracks.size() == 1) {
        if(auto* in = stripInput(0)) if(auto* cable = in->getInConnection()) cable->deleteSelf();
        setStripLook(0, "Track 1", kTrackPalette[0]);
        return true;
    }
    std::vector<int> order;
    for(int t = 0; t < (int)tracks.size(); t++) if(t != index) order.push_back(t);
    reorderTracks(order);
    return true;
}

bool scMixerPro::insertStrip(int index, const ofJson& state) {
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    const int count = (int)tracks.size();
    if(count >= MAX_TRACKS || index < 0 || index > count) return false;
    // A new last strip with these settings, then moved into its place.
    setTrackCount(count + 1);
    if(state.is_object()) loadStrip(*tracks[count], state);
    if(index < count) {
        std::vector<int> order;
        for(int t = 0; t < index; t++) order.push_back(t);
        order.push_back(count);
        for(int t = index; t < count; t++) order.push_back(t);
        reorderTracks(order);
    } else {
        syncTrackInputNames();
        syncFaderNames();
        updateMutes();
    }
    return true;
}

int scMixerPro::addBusStrip(const std::string& name, const ofColor& color) {
    if((int)buses.size() >= MAX_BUSES) return -1;
    setBusCount((int)buses.size() + 1);
    const int index = (int)buses.size() - 1;
    setStripLookOf(1, index, name, color);
    return index;
}

int scMixerPro::addReturnStrip(const std::string& name, const ofColor& color) {
    if((int)returns.size() >= MAX_RETURNS) return -1;
    setReturnCount((int)returns.size() + 1);
    const int index = (int)returns.size() - 1;
    Track& r = *returns[index];
    r.rvb.set(true);
    r.rvbMix.set(1.0f);
    setStripLookOf(2, index, name, color);
    return index;
}

bool scMixerPro::removeLastStrip(int kind) {
    if(kind == 1 && !buses.empty()) { setBusCount((int)buses.size() - 1); return true; }
    if(kind == 2 && !returns.empty()) { setReturnCount((int)returns.size() - 1); return true; }
    return false;
}

bool scMixerPro::appendStrip(int kind, const ofJson& state) {
    std::vector<std::unique_ptr<Track>>* list = kind == 1 ? &buses : kind == 2 ? &returns : nullptr;
    if(list == nullptr || (int)list->size() >= (kind == 1 ? MAX_BUSES : MAX_RETURNS)) return false;
    if(kind == 1) setBusCount((int)buses.size() + 1);
    else setReturnCount((int)returns.size() + 1);
    if(state.is_object()) loadStrip(*list->back(), state);
    syncFaderNames();
    return true;
}

ofJson scMixerPro::stripStateOf(int kind, int index) {
    std::vector<std::unique_ptr<Track>>* list = kind == 0 ? &tracks : kind == 1 ? &buses : kind == 2 ? &returns : nullptr;
    if(list == nullptr || index < 0 || index >= (int)list->size()) return ofJson();
    return saveStrip(*(*list)[index]);
}

int scMixerPro::stripOutput(int index) const {
    if(index < 0 || index >= (int)tracks.size()) return 0;
    return tracks[index]->output.get();
}

bool scMixerPro::setStripOutput(int index, int output) {
    if(index < 0 || index >= (int)tracks.size() || output < 0 || output > (int)buses.size()) return false;
    if(tracks[index]->output.get() != output) tracks[index]->output.set(output);
    return true;
}

scMixerPro::Track* scMixerPro::stripByKind(int kind, int index) {
    auto* list = kind == 0 ? &tracks : kind == 1 ? &buses : kind == 2 ? &returns : nullptr;
    return list != nullptr && index >= 0 && index < (int)list->size() ? (*list)[index].get() : nullptr;
}

ofParameter<float>* scMixerPro::stripFloatControl(int kind, int index, const std::string& control) {
    if(kind == 3) return nullptr;
    Track* t = stripByKind(kind, index);
    if(t == nullptr) return nullptr;
    if(control == "Level") return &t->level;
    if(control == "Pan") return &t->balance;
    if(control == "Reverb Mix") return &t->rvbMix;
    if(control == "Decay") return &t->rvbDecay;
    if(control == "Size") return &t->rvbSize;
    if(control == "Predelay") return &t->rvbPredelay;
    if(control.rfind("Send ", 0) == 0 && !t->isReturn) {
        const int k = ofToInt(control.substr(5)) - 1;
        if(k >= 0 && k < MAX_RETURNS) return &t->sendLevel[k];
    }
    return nullptr;
}

ofParameter<bool>* scMixerPro::stripBoolControl(int kind, int index, const std::string& control) {
    if(kind == 3) return nullptr;
    Track* t = stripByKind(kind, index);
    if(t == nullptr) return nullptr;
    if(control == "Mute") return &t->mute;
    if(control == "Solo") return &t->solo;
    if(control == "Reverb") return &t->rvb;
    return nullptr;
}

std::shared_ptr<ofxOceanodeAbstractParameter> scMixerPro::timelineControl(int kind, int index, const std::string& control) {
    if(kind == 3) {
        // The master's level is a node parameter already.
        if(control != "Level") return nullptr;
        for(auto& entry : getParameterGroup())
            if(entry->getEscapedName() == masterLevel.getEscapedName())
                return std::dynamic_pointer_cast<ofxOceanodeAbstractParameter>(entry);
        return nullptr;
    }
    ofAbstractParameter* parameter = stripFloatControl(kind, index, control);
    if(parameter == nullptr) parameter = stripBoolControl(kind, index, control);
    if(parameter == nullptr) return nullptr;
    Track* t = stripByKind(kind, index);
    const std::string key = parameter == &t->level ? t->levelKey : parameter->getEscapedName();
    return timelineHandle(key);
}

std::shared_ptr<ofxOceanodeAbstractParameter> scMixerPro::muteGateParameter(int kind, int index) {
    Track* t = kind == 3 ? nullptr : stripByKind(kind, index);
    if(t == nullptr) return nullptr;
    if(!t->muteGateHandle) {
        t->muteGateHandle = addParameter(t->muteGate, ofxOceanodeParameterFlags_NoGuiWidget |
                                         ofxOceanodeParameterFlags_DisableSavePreset | ofxOceanodeParameterFlags_DisableSaveProject |
                                         ofxOceanodeParameterFlags_DisableInConnection | ofxOceanodeParameterFlags_DisableOutConnection);
        // The timeline hands each gate edge over ahead of its instant: sent
        // stamped, it lands on the grid like the Box notes. (The parameter
        // itself is set on the frame the playhead gets there, unsent.)
        Track* tp = t;
        scScheduling::registerParameterTarget(t->muteGateHandle.get(), this,
            [tp](uint64_t dueSteadyTimeUs, const std::string& value) -> bool {
                if(!tp->synth) return false;
                ofxSCServer::ScopedTimetag timetag(ofxSCServer::timetagForSteadyTimeUs(dueSteadyTimeUs));
                tp->synth->set("mgate", ofClamp(ofToFloat(value), 0.0f, 1.0f));
                return true;
            });
        reorderNodeParameters();
    }
    return t->muteGateHandle;
}

bool scMixerPro::setMuteGlide(int kind, int index, float milliseconds) {
    Track* t = kind == 3 ? nullptr : stripByKind(kind, index);
    if(t == nullptr) return false;
    milliseconds = ofClamp(milliseconds, 0.0f, 500.0f);
    if(std::abs(t->muteGlideMs - milliseconds) < 1e-4f) return true;
    t->muteGlideMs = milliseconds;
    if(t->synth) t->synth->set("mglide", milliseconds * 0.001f);
    return true;
}

bool scMixerPro::ensureFxOutputs(int count) {
    count = ofClamp(count, 0, MAX_FX_SENDS);
    if(count <= fxOutputs) return true;
    while(fxOutputs < count) {
        scNode::addOutput("FX " + ofToString(fxOutputs + 1));
        ++fxOutputs;
    }
    reorderNodeParameters();
    refreshGraph();
    return true;
}

ofxOceanodeAbstractParameter* scMixerPro::fxOutput(int slot) {
    if(slot < 0 || slot >= fxOutputs) return nullptr;
    const std::string name = "FX " + ofToString(slot + 1);
    for(auto& entry : getParameterGroup())
        if(entry->getName() == name)
            if(auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get())) return parameter;
    return nullptr;
}

bool scMixerPro::setFxRoutes(int slot, const std::vector<std::pair<int, int>>& strips) {
    if(slot < 0 || slot >= MAX_FX_SENDS) return false;
    std::set<Track*> wanted;
    for(const auto& [kind, index] : strips)
        if(kind >= 0 && kind <= 2)
            if(Track* t = stripByKind(kind, index); t != nullptr && t->fxRole == 0) wanted.insert(t);
    for(Track* tr : allStrips()) {
        const int next = wanted.count(tr) > 0 ? slot : (tr->fxRoute == slot ? -1 : tr->fxRoute);
        if(next == tr->fxRoute) continue;
        tr->fxRoute = next;
        if(tr->synth) {
            tr->synth->set("out", trackOutBus(*tr));
            sendMasterLevel(*tr);
        }
    }
    return true;
}

void scMixerPro::clearFxRoutes() {
    ++fxRouteResets;
    for(Track* tr : allStrips()) {
        if(tr->fxRoute < 0) continue;
        tr->fxRoute = -1;
        if(tr->synth) {
            tr->synth->set("out", trackOutBus(*tr));
            sendMasterLevel(*tr);
        }
    }
}

void scMixerPro::applyFxRole(Track& t, int role) {
    role = ofClamp(role, 0, 2);
    if(t.fxRole == role) return;
    const int was = t.fxRole;
    t.fxRole = role;
    // (An FX strip never feeds an FX output: that would loop.)
    if(role != 0 && t.fxRoute >= 0) {
        t.fxRoute = -1;
        if(t.synth) { t.synth->set("out", trackOutBus(t)); sendMasterLevel(t); }
    }
    // An effect's strip rests closed until the timeline opens it.
    if(role == 2) t.muteGate.set(1.0f);
    else if(was == 2) t.muteGate.set(0.0f);
    // Leaving the FX track: no longer +3 dB (scTimelineChannels::freshFxStrip).
    if(role == 0) t.level.set(1.0f);
    updateMutes();
}

bool scMixerPro::setFxRole(int kind, int index, int role) {
    Track* t = kind == 0 ? stripByKind(kind, index) : nullptr;
    if(t == nullptr) return false;
    applyFxRole(*t, role);
    return true;
}

bool scMixerPro::setStripLookOf(int kind, int index, const std::string& name, const ofColor& color) {
    if(kind == 0) return setStripLook(index, name, color);
    Track* t = kind == 1 || kind == 2 ? stripByKind(kind, index) : nullptr;
    if(t == nullptr) return false;
    t->name = name;
    t->color = color;
    syncFaderNames();
    return true;
}

float scMixerPro::stripLevelOf(int kind, int index) {
    metersWantedUntil = ofGetElapsedTimef() + 0.5f;
    float level = 0.0f;
    if(kind == 3) {
        // The mixer's own master meter: the sum of the strips, and of the
        // master stages where a server runs one.
        for(float v : masterVU) level = std::max(level, v);
        return level;
    }
    Track* t = stripByKind(kind, index);
    if(t == nullptr) return 0.0f;
    for(float v : t->vu) level = std::max(level, v);
    return level;
}

bool scMixerPro::setStripLook(int index, const std::string& name, const ofColor& color) {
    if(index < 0 || index >= (int)tracks.size()) return false;
    auto& tr = *tracks[index];
    tr.name = name.empty() ? "Track " + ofToString(index + 1) : name;
    tr.color = color;
    // Outside any GUI traversal (see the header): renamed now, not at update().
    syncTrackInputNames();
    syncFaderNames();
    return true;
}
