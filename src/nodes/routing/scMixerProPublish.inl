//
//  scMixerProPublish.inl
//  ofxOceanodeSuperCollider
//
//  scMixerPro: publishing strip controls to the node and the timeline.
//  Part of scMixerPro.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scMixerPro::registerTrackActions(Track& tr) {
    addAction(tr.levelKey, tr.level);
    addAction(tr.balance.getEscapedName(), tr.balance);
    addAction(tr.mute.getEscapedName(), tr.mute);
    addAction(tr.solo.getEscapedName(), tr.solo);
    addAction(tr.eq.getEscapedName(), tr.eq);
    addAction(tr.dc.getEscapedName(), tr.dc);
    addOutputAction(tr.vuOut.getEscapedName(), tr.vuOut);
    addAction(tr.scSource.getEscapedName(), tr.scSource);
    addAction(tr.scKeyTap.getEscapedName(), tr.scKeyTap);
    addAction(tr.scStrength.getEscapedName(), tr.scStrength);
    addAction(tr.scAttack.getEscapedName(), tr.scAttack);
    addAction(tr.scRelease.getEscapedName(), tr.scRelease);
    addAction(tr.scThreshold.getEscapedName(), tr.scThreshold);
    if(!tr.isBus) addAction(tr.output.getEscapedName(), tr.output);
    addAction(tr.adaptMode.getEscapedName(), tr.adaptMode);
    addAction(tr.inChannels.getEscapedName(), tr.inChannels);
    addAction(tr.rotate.getEscapedName(), tr.rotate);
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        addAction(tr.eqFreq[b].getEscapedName(), tr.eqFreq[b]);
        addAction(tr.eqGain[b].getEscapedName(), tr.eqGain[b]);
        addAction(tr.eqShape[b].getEscapedName(), tr.eqShape[b]);
    }
    for(auto* q : {&tr.comp, &tr.compAuto, &tr.rvb, &tr.hp, &tr.hp24, &tr.sat, &tr.satAuto, &tr.echo, &tr.echoBeats,
                   &tr.wide, &tr.wideBassMono})
        addAction(q->getEscapedName(), *q);
    addAction(tr.echoFilter.getEscapedName(), tr.echoFilter);
    addAction(tr.echoPingPongMode.getEscapedName(), tr.echoPingPongMode);
    // The combos' option names: published, these are dropdowns
    dropdowns.set(tr.echoFilter.getEscapedName(), {"LowPass", "HighPass", "BandPass", "PeakEQ"});
    dropdowns.set(tr.echoPingPongMode.getEscapedName(), {"Pairs", "Rotate", "Rotate Back", "Halves", "Mirror", "Spread"});
    dropdowns.set(tr.adaptMode.getEscapedName(), {"Direct", "Wrap", "Blocks", "Stretch"});
    dropdowns.set(tr.scKeyTap.getEscapedName(), {"Pre", "Post"});
    for(auto* q : {&tr.hpFreq, &tr.satDrive, &tr.satBias, &tr.satTone, &tr.satOutput, &tr.satMix,
                   &tr.echoTime, &tr.echoBeatVal, &tr.echoFeed, &tr.echoCutoff, &tr.echoResonance,
                   &tr.echoPingPong, &tr.echoMix, &tr.wideWidth, &tr.wideDiffuse, &tr.wideBassFreq})
        addAction(q->getEscapedName(), *q);
    if(!tr.isReturn) {
        for(int k = 0; k < MAX_RETURNS; k++) {
            addAction(tr.sendLevel[k].getEscapedName(), tr.sendLevel[k]);
            addAction(tr.sendPre[k].getEscapedName(), tr.sendPre[k]);
        }
    }
    for(auto* q : {&tr.compThreshold, &tr.compRatio, &tr.compKnee, &tr.compAttack, &tr.compRelease,
                   &tr.compMakeup, &tr.compRms, &tr.compHpf, &tr.compMix,
                   &tr.rvbMix, &tr.rvbDecay, &tr.rvbSize, &tr.rvbPredelay, &tr.rvbPosition, &tr.rvbSpread,
                   &tr.rvbLowpass, &tr.rvbHighDamp, &tr.rvbLowDamp, &tr.rvbModFreq, &tr.rvbSpin, &tr.rvbWander})
        addAction(q->getEscapedName(), *q);
}

void scMixerPro::unregisterTrackActions(Track& tr) {
    // A Mute track's gate goes with its strip (the timeline finds the strips
    // again and asks for theirs).
    if(tr.muteGateHandle) {
        scScheduling::unregisterParameterTarget(tr.muteGateHandle.get());
        removeParameter(tr.muteGateHandle->getName());
        tr.muteGateHandle.reset();
    }
    std::vector<std::string> keys = {
        tr.levelKey, tr.balance.getEscapedName(), tr.mute.getEscapedName(),
        tr.solo.getEscapedName(), tr.eq.getEscapedName(), tr.dc.getEscapedName(),
        tr.vuOut.getEscapedName(), tr.scSource.getEscapedName(), tr.scKeyTap.getEscapedName(), tr.scStrength.getEscapedName(),
        tr.scAttack.getEscapedName(), tr.scRelease.getEscapedName(), tr.scThreshold.getEscapedName(),
        tr.adaptMode.getEscapedName(), tr.inChannels.getEscapedName(), tr.rotate.getEscapedName(),
        tr.output.getEscapedName()
    };
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        keys.push_back(tr.eqFreq[b].getEscapedName());
        keys.push_back(tr.eqGain[b].getEscapedName());
        keys.push_back(tr.eqShape[b].getEscapedName());
    }
    for(auto* q : fxParams(tr)) keys.push_back(q->getEscapedName());
    for(const auto& key : keys) {
        // The parameter is about to disappear: take it out of the node even
        // if connected (as removing a track input does)
        auto it = nodeHandles.find(key);
        if(it != nodeHandles.end()) {
            removeParameter(it->second->getName());
            nodeHandles.erase(it);
        }
        publishedKeys.erase(std::remove(publishedKeys.begin(), publishedKeys.end(), key), publishedKeys.end());
        faderKeys.erase(std::remove(faderKeys.begin(), faderKeys.end(), key), faderKeys.end());
        timelineKeys.erase(std::remove(timelineKeys.begin(), timelineKeys.end(), key), timelineKeys.end());
        publishActions.erase(key);
    }
    removeFaderBadge(tr);
    if(publishedKeys.empty() && publishedSeparatorAdded) { removeSeparator("Published"); publishedSeparatorAdded = false; }
    syncFaderSeparators();
    reorderNodeParameters();
}

bool scMixerPro::isPublished(const std::string& key) const {
    return std::find(publishedKeys.begin(), publishedKeys.end(), key) != publishedKeys.end();
}

bool scMixerPro::hasNodeConnection(const std::string& key) const {
    auto it = nodeHandles.find(key);
    return it != nodeHandles.end() && it->second
        && (it->second->hasInConnection() || it->second->hasOutConnections());
}

bool scMixerPro::publishKey(const std::string& key) {
    auto action = publishActions.find(key);
    if(action == publishActions.end() || isPublished(key)) return false;
    if(!publishedSeparatorAdded) { addSeparator("Published", ofColor(200)); publishedSeparatorAdded = true; }
    if(nodeHandles.count(key) == 0) {      // not already in the node as a fader
        nodeHandles[key] = action->second.add();
        dropdowns.apply(key, nodeHandles[key]);
    }
    if(Track* tr = stripForLevelKey(key)) ensureFaderBadge(*tr);
    publishedKeys.push_back(key);
    updateHandleVisibility(key);
    reorderNodeParameters();
    return true;
}

bool scMixerPro::unpublishKey(const std::string& key) {
    if(!isPublished(key)) return false;
    const bool fader = std::find(faderKeys.begin(), faderKeys.end(), key) != faderKeys.end();
    if(!fader && hasNodeConnection(key)) return false;
    publishedKeys.erase(std::remove(publishedKeys.begin(), publishedKeys.end(), key), publishedKeys.end());
    if(!fader) removeNodeHandleIfUnused(key);
    updateHandleVisibility(key);   // still on the timeline: hidden again
    if(publishedKeys.empty() && publishedSeparatorAdded) { removeSeparator("Published"); publishedSeparatorAdded = false; }
    reorderNodeParameters();
    return true;
}

void scMixerPro::removeNodeHandleIfUnused(const std::string& key) {
    auto it = nodeHandles.find(key);
    if(it == nodeHandles.end()) return;
    if(isPublished(key)) return;
    if(std::find(faderKeys.begin(), faderKeys.end(), key) != faderKeys.end()) return;
    if(hasNodeConnection(key)) return;
    if(isOnTimeline(key)) return;      // the timeline drives it through this parameter
    removeParameter(it->second->getName());
    nodeHandles.erase(it);
    if(Track* tr = stripForLevelKey(key)) removeFaderBadge(*tr);
}

scMixerPro::Track* scMixerPro::stripForLevelKey(const std::string& key) {
    for(Track* tr : allStrips()) if(tr->levelKey == key) return tr;
    return nullptr;
}

void scMixerPro::ensureFaderBadge(Track& tr) {
    if(getParameterGroup().contains(tr.faderBadge.getName())) return;
    Track* tp = &tr;
    addCustomRegion(tr.faderBadge, [tp]() {
        const float zoom = ofxOceanodeShared::getZoomLevel();
        const float rowH = ImGui::GetFrameHeight();
        const float side = std::max(6.0f * zoom, std::min(10.0f * zoom, rowH - 4.0f * zoom));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(side, rowH));
        const float y = p.y + (rowH - side) * 0.5f;
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(p.x, y), ImVec2(p.x + side, y + side), toU32(tp->color), 1.5f * zoom);
        ImGui::SameLine(0.0f, 3.0f * zoom);
    });
}

void scMixerPro::removeFaderBadge(Track& tr) {
    if(getParameterGroup().contains(tr.faderBadge.getName()))
        removeParameter(tr.faderBadge.getName());
}

void scMixerPro::syncFaderSeparators() {
    bool hasTrackFader = false;
    bool hasSubmasterFader = false;
    for(const auto& key : faderKeys) {
        if(Track* tr = stripForLevelKey(key)) {
            if(tr->isBus) hasSubmasterFader = true;
            else hasTrackFader = true;
        }
    }

    if(hasTrackFader && !faderSeparatorAdded) {
        addSeparator("Faders", ofColor(200));
        faderSeparatorAdded = true;
    } else if(!hasTrackFader && faderSeparatorAdded) {
        removeSeparator("Faders");
        faderSeparatorAdded = false;
    }
    if(hasSubmasterFader && !submasterFaderSeparatorAdded) {
        addSeparator("Submasters", ofColor(175, 190, 215));
        submasterFaderSeparatorAdded = true;
    } else if(!hasSubmasterFader && submasterFaderSeparatorAdded) {
        removeSeparator("Submasters");
        submasterFaderSeparatorAdded = false;
    }
}

void scMixerPro::syncPublished(const std::vector<std::string>& keys) {
    const auto current = publishedKeys;
    for(const auto& key : current)
        if(std::find(keys.begin(), keys.end(), key) == keys.end() && !hasNodeConnection(key)) unpublishKey(key);
    for(const auto& key : keys) if(!isPublished(key)) publishKey(key);
}

// "Show Faders": every track's Level in the node, under its own separator.
// A Level that is also published, or connected, stays when they are hidden.
void scMixerPro::updateFaders() {
    if(showFaders.get()) {
        for(Track* tr : allStrips()) {
            const std::string& key = tr->levelKey;
            if(std::find(faderKeys.begin(), faderKeys.end(), key) != faderKeys.end()) continue;
            if(nodeHandles.count(key) == 0) {
                nodeHandles[key] = publishActions[key].add();
            }
            ensureFaderBadge(*tr);
            faderKeys.push_back(key);
        }
    } else {
        const auto keys = faderKeys;
        faderKeys.clear();
        for(const auto& key : keys) removeNodeHandleIfUnused(key);
        // Connected faders stay, still counted as faders
        for(const auto& key : keys)
            if(nodeHandles.count(key) && !isPublished(key) && !isOnTimeline(key)) faderKeys.push_back(key);
    }
    for(Track* tr : allStrips()) updateHandleVisibility(tr->levelKey);
    syncFaderSeparators();
    reorderNodeParameters();
}

void scMixerPro::markPublished(const std::string& key) const {
    const ImVec2 a = ImGui::GetItemRectMin();
    const ImVec2 b = ImGui::GetItemRectMax();
    if(isPublished(key))
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y - 1.0f), ImVec2(b.x, b.y - 1.0f),
                                            ImGui::GetColorU32(ImGuiCol_Text), 1.0f);
#if OFXOCEANODESC_HAS_TIMELINE
    // on the timeline: a line in its track's colour along the top
    auto it = nodeHandles.find(key);
    auto* container = it != nodeHandles.end() && it->second ? getHostContainer() : nullptr;
    ofColor colour;
    if(container && container->getAutomationExtension() && container->getTimelineManager().getParameterTrackColor(*it->second, colour))
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, a.y + 1.0f), ImVec2(b.x, a.y + 1.0f),
                                            IM_COL32(colour.r, colour.g, colour.b, 255), 2.0f);
#endif
}

// ── Timeline ────────────────────────────────────────────────────────────────

std::string scMixerPro::getTimelineValueScale(ofxOceanodeAbstractParameter& parameter) const {
    const std::string name = parameter.getEscapedName();
    if(name == masterLevel.getEscapedName() || name == gainVec.getEscapedName()) return "dB";
    auto strips = const_cast<scMixerPro*>(this)->allStrips();
    for(Track* tr : strips) {
        if(name == tr->level.getEscapedName()) return "dB";
        for(int k = 0; k < MAX_RETURNS; k++) if(name == tr->sendLevel[k].getEscapedName()) return "dB";
    }
    return {};
}

bool scMixerPro::isOnTimeline(const std::string& key) const {
#if OFXOCEANODESC_HAS_TIMELINE
    auto it = nodeHandles.find(key);
    if(it == nodeHandles.end() || !it->second) return false;
    auto* container = getHostContainer();
    return container && container->getAutomationExtension() && container->getTimelineManager().isParameterBound(*it->second);
#else
    return false;
#endif
}

// Hidden while only the timeline needs it in the node
void scMixerPro::updateHandleVisibility(const std::string& key) {
    auto it = nodeHandles.find(key);
    if(it == nodeHandles.end() || !it->second) return;
    const bool timeline = std::find(timelineKeys.begin(), timelineKeys.end(), key) != timelineKeys.end();
    const bool fader = std::find(faderKeys.begin(), faderKeys.end(), key) != faderKeys.end();
    const bool hidden = timeline && !isPublished(key) && !fader;
    const auto flags = it->second->getFlags();
    const auto wanted = hidden ? (flags | ofxOceanodeParameterFlags_NoGuiWidget) : (flags & ~ofxOceanodeParameterFlags_NoGuiWidget);
    if(wanted != flags) it->second->setFlags(wanted);
}

// The control's node parameter, made (hidden) if it has none yet
std::shared_ptr<ofxOceanodeAbstractParameter> scMixerPro::timelineHandle(const std::string& key) {
    auto action = publishActions.find(key);
    if(action == publishActions.end() || action->second.output) return nullptr;
    if(std::find(timelineKeys.begin(), timelineKeys.end(), key) == timelineKeys.end()) timelineKeys.push_back(key);
    if(nodeHandles.count(key) == 0) {
        nodeHandles[key] = action->second.add();
        dropdowns.apply(key, nodeHandles[key]);
        updateHandleVisibility(key);
        reorderNodeParameters();
    } else {
        updateHandleVisibility(key);
    }
    return nodeHandles[key];
}

// A control no timeline track binds any more (removed here or in the
// timeline) gives its hidden parameter back
void scMixerPro::pruneTimelineKeys() {
    const auto keys = timelineKeys;
    bool changed = false;
    for(const auto& key : keys) {
        if(nodeHandles.count(key) && isOnTimeline(key)) continue;
        timelineKeys.erase(std::remove(timelineKeys.begin(), timelineKeys.end(), key), timelineKeys.end());
        removeNodeHandleIfUnused(key);
        updateHandleVisibility(key);
        changed = true;
    }
    if(changed) reorderNodeParameters();
}

// As the node GUI's parameter menu: add to a timeline track (new or
// existing), as a piano roll, remove
void scMixerPro::drawTimelineItems(const std::string& key) {
#if OFXOCEANODESC_HAS_TIMELINE
    auto action = publishActions.find(key);
    auto* container = getHostContainer();
    if(action == publishActions.end() || action->second.output || !action->second.parameter || !container || !container->getAutomationExtension()) return;
    const std::string type = action->second.parameter->valueType();
    if(type != typeid(float).name() && type != typeid(int).name() && type != typeid(bool).name()) return;
    auto& timeline = container->getTimelineManager();
    auto handle = nodeHandles.find(key);
    ofxOceanodeAbstractParameter* existing = handle != nodeHandles.end() && handle->second ? handle->second.get() : nullptr;
    // Every timeline it can go on (this canvas's and those around it), each
    // with its tracks; where it is bound already, in any of them.
    std::vector<std::string> canvases;
    const auto refs = eligibleTimelines(timeline, getParents(), &canvases);
    struct Bound { TimelineRef ref; std::string trackId, trackName, bindingId; };
    std::vector<Bound> bound;
    if(existing != nullptr)
        for(const auto& ref : refs) {
            const auto* sequence = timeline.findTimeline(ref);
            if(sequence == nullptr) continue;
            const std::string path = timeline.resolverFor(*sequence).pathOf(*existing);
            if(path.empty()) continue;
            for(const auto& track : sequence->tracks)
                for(const auto& binding : track.bindings)
                    if(binding.parameterPath == path) bound.push_back({ref, track.id, track.name, binding.id});
        }
    ImGui::Separator();
    if(ImGui::BeginMenu(("Add to Timeline Track##" + key).c_str())) {
        if(refs.empty()) {
            if(ImGui::Selectable("New Timeline...")) {
                if(auto h = timelineHandle(key)) {
                    ofxOceanodeTimelineManager::NewTimelineRequest request;
                    request.canvas = canvases.back();
                    request.parameter = h.get();
                    timeline.requestNewTimeline(request);
                }
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("No timeline on this canvas or around it: make one, with this parameter on its first track.");
        }
        for(const auto& ref : refs) {
            auto* sequence = timeline.findTimeline(ref);
            if(sequence == nullptr) continue;
            ImGui::PushID(ofxOceanodeTimelineManager::timeSourceId(ref).c_str());
            if(refs.size() > 1) ImGui::TextDisabled("%s", timelineLabel(timeline, ref).c_str());
            if(ImGui::Selectable("New Timeline Track")) {
                if(auto h = timelineHandle(key)) {
                    const std::string trackId = timeline.createTrack(*sequence, "Timeline Track");
                    if(!timeline.addBinding(*sequence, trackId, *h).empty()) timeline.requestTrackRename(ref, trackId, true);
                    else timeline.removeTrack(*sequence, trackId);
                }
            }
            for(const auto& track : sequence->tracks) {
                if(track.isWaveTrack || track.isFolder || track.isMacroTrack()) continue;
                const bool already = std::any_of(bound.begin(), bound.end(),
                                                 [&](const Bound& b) { return b.ref == ref && b.trackId == track.id; });
                if(ImGui::Selectable((track.name + "##" + track.id).c_str(), already))
                    if(auto h = timelineHandle(key)) timeline.requestParameterLane(ref, track.id, *h);
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Add a lane for this parameter and open its clip.");
            }
            ImGui::PopID();
        }
        ImGui::EndMenu();
    }
    if(refs.size() <= 1) {
        if(ImGui::Selectable(("Add to Timeline as Piano Roll...##" + key).c_str()) && !refs.empty())
            if(auto h = timelineHandle(key)) timeline.requestNoteGroupSetup(refs.front(), h.get());
    } else if(ImGui::BeginMenu(("Add to Timeline as Piano Roll...##" + key).c_str())) {
        for(const auto& ref : refs)
            if(ImGui::MenuItem((timelineLabel(timeline, ref) + "##pr" + ofxOceanodeTimelineManager::timeSourceId(ref)).c_str()))
                if(auto h = timelineHandle(key)) timeline.requestNoteGroupSetup(ref, h.get());
        ImGui::EndMenu();
    }
    auto remove = [&](const Bound& b) {
        if(auto* sequence = timeline.findTimeline(b.ref)) timeline.removeBinding(*sequence, b.trackId, b.bindingId);
        pruneTimelineKeys();
    };
    if(bound.size() == 1) {
        if(ImGui::Selectable(("Remove from Timeline##" + key).c_str())) remove(bound.front());
    } else if(bound.size() > 1 && ImGui::BeginMenu(("Remove from Timeline##" + key).c_str())) {
        for(const auto& b : bound)
            if(ImGui::MenuItem((timelineLabel(timeline, b.ref) + " / " + b.trackName + "##" + b.bindingId).c_str())) remove(b);
        ImGui::EndMenu();
    }
#endif
}

// Value field + publish / unpublish, inside an already open popup
void scMixerPro::drawPublishItems(const std::string& key, const char* title, bool focus) {
    auto action = publishActions.find(key);
    if(action == publishActions.end() || !action->second.parameter) return;
    ofAbstractParameter* parameter = action->second.parameter;
    if(action->second.output) {
        // An output: only publish / unpublish
        if(isPublished(key)) {
            if(hasNodeConnection(key)) ImGui::TextDisabled("Published (disconnect to unpublish)");
            else if(ImGui::MenuItem(("Unpublish VU output##" + key).c_str())) unpublishKey(key);
        } else if(ImGui::MenuItem(("Publish VU output to Node GUI##" + key).c_str())) {
            publishKey(key);
        }
        return;
    }
    static std::map<std::string, std::array<char, 128>> buffers;
    auto& buffer = buffers[key];
    if(ImGui::IsWindowAppearing()) std::snprintf(buffer.data(), buffer.size(), "%s", parameter->toString().c_str());
    ImGui::TextDisabled("%s", title ? title : "Value");
    ImGui::SetNextItemWidth(160.0f * ofxOceanodeShared::getZoomLevel());
    if(focus && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::PushID(key.c_str());
    const bool enter = ImGui::InputText("##value", buffer.data(), buffer.size(),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopID();
    if(enter || ImGui::IsItemDeactivatedAfterEdit()) {
        try { parameter->fromString(std::string(buffer.data())); } catch(...) {}
        if(enter) ImGui::CloseCurrentPopup();
    }
    if(isPublished(key)) {
        const bool fader = std::find(faderKeys.begin(), faderKeys.end(), key) != faderKeys.end();
        if(!fader && hasNodeConnection(key)) {
            ImGui::TextDisabled("Published (disconnect to unpublish)");
        } else if(ImGui::MenuItem(("Unpublish from Node##" + key).c_str())) {
            unpublishKey(key);
        }
    } else if(ImGui::MenuItem(("Publish to Node GUI##" + key).c_str())) {
        publishKey(key);
    }
    drawTimelineItems(key);
}

void scMixerPro::drawVuPublishMenu(const std::string& key) {
    markPublished(key);
    if(!ImGui::BeginPopupContextItem(("##mixerProVu_" + key).c_str())) return;
    ImGui::TextDisabled("Click: reset peaks");
    ImGui::Separator();
    drawPublishItems(key, nullptr, false);
    ImGui::EndPopup();
}

void scMixerPro::drawPublishPopup(const std::string& key) {
    markPublished(key);
    if(!ImGui::BeginPopupContextItem(("##mixerProPublish_" + key).c_str())) return;
    drawPublishItems(key, nullptr, true);
    ImGui::EndPopup();
}

// ════════════════════════════════════════════════════════════════════════════
// Update: meters
// ════════════════════════════════════════════════════════════════════════════

void scMixerPro::updatePeaks(std::vector<float>& vu, std::vector<float>& peak, std::vector<float>& age, float dt) {
    if(peak.size() != vu.size()) { peak.assign(vu.size(), 0.0f); age.assign(vu.size(), 0.0f); }
    // Peak hold: the maximum stays until the user clears it (click on the meter)
    for(size_t c = 0; c < vu.size(); c++) {
        if(vu[c] >= peak[c]) { peak[c] = vu[c]; age[c] = 0.0f; }
        else age[c] += dt;
    }
}
