//
//  scMixerProWindow.inl
//  ofxOceanodeSuperCollider
//
//  scMixerPro: the mixer window (strips, meters, faders, effect panels).
//  Part of scMixerPro.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scMixerPro::draw(ofEventArgs&) {
    // "Go to origin synth window": its Show is on; focus the window (a docked
    // one: its tab comes to the front) as soon as it has been drawn
    if(pendingWindowFocusFrames > 0) {
        if(ImGui::FindWindowByName(pendingWindowFocus.c_str())) {
            ImGui::SetWindowFocus(pendingWindowFocus.c_str());
            pendingWindowFocusFrames = 0;
        } else if(--pendingWindowFocusFrames == 0) pendingWindowFocus.clear();
    }
    if(showWindow.get()) drawWindow();
}

// ── A track's origin synth ──────────────────────────────────────────────────

scNode* scMixerPro::originOf(Track& tr) {
    if(tr.isBus || tr.isReturn || tr.index < 0 || tr.index >= (int)availableInputs.size()) return nullptr;
    scNode* node = availableInputs[tr.index]->getNodeRef();
    // up the effects: each one's "In" (a mixer, or a synth, has none: stop)
    std::vector<scNode*> seen;
    while(node && seen.size() < 64) {
        seen.push_back(node);
        scNode* up = node->getInputNode("In");
        if(!up || std::find(seen.begin(), seen.end(), up) != seen.end()) break;
        node = up;
    }
    return node;
}

// Select it and centre its canvas on it (a macro's canvas comes to the front)
void scMixerPro::viewInCanvas(scNode* node) {
    auto* root = ofxOceanodeShared::getRootContainer();
    if(auto* n = findOceanodeNode(root, node)) root->showNodeInCanvas(*n);
}

void scMixerPro::goToWindow(scNode* node) {
    if(auto* vst = dynamic_cast<scVST*>(node)) {
        vst->showEditor();
        return;
    }
    ofParameter<bool>* show = node ? node->getWindowToggle() : nullptr;
    const std::string title = node ? node->getWindowId() : "";
    if(!show || title.empty()) return;
    if(!show->get()) show->set(true);
    pendingWindowFocus = title;
    pendingWindowFocusFrames = 30;   // its first draw may be a frame or two away
}

void scMixerPro::drawWindow() {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const std::string title = getWindowId();
    bool open = true;
    ImGui::SetNextWindowSize(ImVec2(960.0f * zoom, 660.0f * zoom), ImGuiCond_FirstUseEver);
    if(!ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();
        if(!open) showWindow = false;
        return;
    }
    if(!open) { ImGui::End(); showWindow = false; return; }

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if(avail.x < 200.0f * zoom || avail.y < 180.0f * zoom) { ImGui::End(); return; }
    windowVisible = true;

    drawToolbar();

    const bool eqOpen = eqTarget() != nullptr || selectedEqTrack == MASTER_PANEL;
    const float remainingH = std::max(1.0f, ImGui::GetContentRegionAvail().y);
    const float panelGap = eqOpen ? 6.0f * zoom : 0.0f;
    // Keep the editor inside the window and let the strip viewport become
    // genuinely short. Its contents are clipped below instead of overlapping
    // the editor when the mixer window is reduced vertically.
    const float eqH = eqOpen
        ? std::min(190.0f * zoom, std::max(80.0f * zoom, remainingH - panelGap - 40.0f * zoom))
        : 0.0f;
    const float bodyH = std::max(1.0f, remainingH - eqH - panelGap);

    // Too little height for every control: the strips drop their EQ curve
    // preview first, then keep their least height and scroll (never overlap)
    const float masterW = 130.0f * zoom;
    {
        const float masterNeed = masterStripMinHeight();
        const bool masterScroll = bodyH < masterNeed;
        if(ImGui::BeginChild("##mixerProMaster", ImVec2(masterW + (masterScroll ? ImGui::GetStyle().ScrollbarSize : 0.0f), bodyH), false,
                          masterScroll ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))) {
        drawMasterStrip(masterW, std::max(bodyH, masterNeed));
        }
        ImGui::EndChild();
    }
    ImGui::SameLine(0, 8.0f * zoom);
    if(ImGui::BeginChild("##mixerProStrips", ImVec2(0, bodyH), false, ImGuiWindowFlags_HorizontalScrollbar)) {
    const float stripW = 92.0f * zoom;
    const float stripAvail = std::max(1.0f, ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize);
    stripCompact = stripAvail < trackStripMinHeight(stripW, false);
    const float stripH = std::max(stripAvail, trackStripMinHeight(stripW, stripCompact));
    // In the display order (the timeline's track order), then the rest.
    std::vector<size_t> shown;
    std::vector<bool> placed(tracks.size(), false);
    for(int t : displayOrder)
        if(t >= 0 && t < (int)tracks.size() && !placed[t]) { shown.push_back((size_t)t); placed[t] = true; }
    for(size_t t = 0; t < tracks.size(); t++) if(!placed[t]) shown.push_back(t);
    for(size_t k = 0; k < shown.size(); k++) {
        const size_t t = shown[k];
        ImGui::PushID((int)t);
        // Strips scrolled out of view only take their space
        if(ImGui::IsRectVisible(ImVec2(stripW, stripH))) drawTrackStrip(*tracks[t], stripW, stripH);
        else ImGui::Dummy(ImVec2(stripW, stripH));
        ImGui::PopID();
        if(k + 1 < shown.size()) ImGui::SameLine(0, 5.0f * zoom);
    }
    // Buses, after a gap
    for(size_t k = 0; k < buses.size(); k++) {
        ImGui::SameLine(0, k == 0 ? 16.0f * zoom : 5.0f * zoom);
        ImGui::PushID(1000 + (int)k);
        if(ImGui::IsRectVisible(ImVec2(stripW, stripH))) drawTrackStrip(*buses[k], stripW, stripH);
        else ImGui::Dummy(ImVec2(stripW, stripH));
        ImGui::PopID();
    }
    // Returns, after another gap
    for(size_t k = 0; k < returns.size(); k++) {
        ImGui::SameLine(0, k == 0 ? 16.0f * zoom : 5.0f * zoom);
        ImGui::PushID(1500 + (int)k);
        if(ImGui::IsRectVisible(ImVec2(stripW, stripH))) drawTrackStrip(*returns[k], stripW, stripH);
        else ImGui::Dummy(ImVec2(stripW, stripH));
        ImGui::PopID();
    }
    }
    ImGui::EndChild();

    // The strips can have closed (or switched) the EQ panel this frame:
    // check the selection again rather than trusting eqOpen
    if(eqOpen && selectedEqTrack == MASTER_PANEL)
        drawMasterPanel(ImGui::GetContentRegionAvail().x, eqH);
    else if(eqOpen && eqTarget())
        drawEqPanel(ImGui::GetContentRegionAvail().x, eqH);
    ImGui::End();
}

void scMixerPro::drawToolbar() {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    // InputInt does not support EnterReturnsTrue (ImGui asserts): typed
    // values apply when the field is left, the +/- buttons immediately.
    auto countField = [&](const char* label, int& edit, int current, int step, int fastStep,
                          const std::function<void(int)>& apply) {
        ImGui::SetNextItemWidth(90.0f * zoom);
        const bool changed = ImGui::InputInt(label, &edit, step, fastStep);
        const bool typing = ImGui::IsItemActive();
        if(ImGui::IsItemDeactivatedAfterEdit() || (changed && !typing)) apply(edit);
        if(!typing) edit = current;
    };
    countField("Inputs", editTracks, (int)tracks.size(), 1, 4,
               [this](int v) { numTracks.set(ofClamp(v, 1, MAX_TRACKS)); });
    ImGui::SameLine(0, 14.0f * zoom);
    countField("Buses", editBuses, (int)buses.size(), 1, 2,
               [this](int v) { pendingBusCount = ofClamp(v, 0, MAX_BUSES); });
    ImGui::SameLine(0, 14.0f * zoom);
    countField("Returns", editReturns, (int)returns.size(), 1, 1,
               [this](int v) { pendingReturnCount = ofClamp(v, 0, MAX_RETURNS); });
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Aux returns (max %d): every strip gets a send knob per return", MAX_RETURNS);
    ImGui::SameLine(0, 14.0f * zoom);
    countField("Channels", editChannels, currentChannels, 1, 2,
               [this](int v) { numChannels.set(ofClamp(v, 1, MAX_CHANNELS)); });
    ImGui::SameLine(0, 14.0f * zoom);
    bool faders = showFaders.get();
    if(ImGui::Checkbox("Show Faders", &faders)) showFaders.set(faders);
    ImGui::SameLine(0, 14.0f * zoom);
    if(ImGui::Button("Clear Peaks")) {
        for(Track* tr : allStrips()) std::fill(tr->peak.begin(), tr->peak.end(), 0.0f);
        std::fill(masterPeak.begin(), masterPeak.end(), 0.0f);
    }

    // Servers: which ones run this mixer (an Output on them is connected)
    for(int i = 0; i < (int)servers.size(); i++) {
        ImGui::SameLine(0, i == 0 ? 20.0f * zoom : 6.0f * zoom);
        const bool active = isServerActive(i);
        int count = 0;
        for(auto& tr : tracks) if(tr->server == i) count++;
        ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(0.55f, 0.9f, 0.55f, 1.0f)
                                                    : ImVec4(0.6f, 0.6f, 0.62f, 1.0f));
        ImGui::Text("S%d: %d", i + 1, count);
        ImGui::PopStyleColor();
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip(active ? "Server %d: %d tracks, mixed into Out S%d"
                                     : "Server %d: %d tracks -- Out S%d is not connected to an Output on this server",
                              i + 1, count, i + 1);
    }
}

void scMixerPro::drawMeters(const std::vector<float>& vu, const std::vector<float>& peak, ImVec2 pos, ImVec2 size, bool bus) {
    if(!ImGui::IsRectVisible(pos, ImVec2(pos.x + size.x, pos.y + size.y))) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int channels = std::max(1, (int)vu.size());
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(10, 10, 12, 255), 2.0f);
    const float gap = channels > 8 ? 0.0f : 1.0f;
    const float w = std::max(1.0f, (size.x - gap * (channels + 1)) / channels);
    const float y0dB = pos.y + size.y * (1.0f - gainToPos(1.0f));
    const float yGreen = pos.y + size.y * (1.0f - gainToPos(std::pow(10.0f, -12.0f / 20.0f)));
    const float yYellow = pos.y + size.y * (1.0f - gainToPos(std::pow(10.0f, -3.0f / 20.0f)));
    const float yBottom = pos.y + size.y;
    for(int c = 0; c < channels; c++) {
        const float x = pos.x + gap + c * (w + gap);
        const float v = c < (int)vu.size() ? vu[c] : 0.0f;
        const float p = gainToPos(v);
        const float yTop = pos.y + size.y * (1.0f - p);
        // green up to -12 dB, yellow up to -3 dB, red above
        if(yTop < yBottom) {
            dl->AddRectFilled(ImVec2(x, std::max(yTop, yGreen)), ImVec2(x + w, yBottom), bus ? IM_COL32(70, 140, 235, 255) : IM_COL32(70, 200, 90, 255));
            if(yTop < yGreen) dl->AddRectFilled(ImVec2(x, std::max(yTop, yYellow)), ImVec2(x + w, yGreen), IM_COL32(220, 200, 60, 255));
            if(yTop < yYellow) dl->AddRectFilled(ImVec2(x, yTop), ImVec2(x + w, yYellow), IM_COL32(230, 70, 60, 255));
        }
        if(c < (int)peak.size() && peak[c] > 1e-4f) {
            const float yp = pos.y + size.y * (1.0f - gainToPos(peak[c]));
            dl->AddLine(ImVec2(x, yp), ImVec2(x + w, yp),
                        peak[c] >= 1.0f ? IM_COL32(255, 80, 70, 255) : IM_COL32(230, 230, 230, 220), 1.5f);
        }
    }
    dl->AddLine(ImVec2(pos.x, y0dB), ImVec2(pos.x + size.x, y0dB), IM_COL32(255, 255, 255, 60), 1.0f);
}

bool scMixerPro::drawFader(const char* id, float& gain, ImVec2 pos, ImVec2 size, float maxGain) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float topDb = ampToDb(std::max(1.0f, maxGain));
    auto faderToPos = [topDb](float value) {
        if(value <= 1e-6f) return 0.0f;
        return ofClamp((ampToDb(value) + 60.0f) / (60.0f + topDb), 0.0f, 1.0f);
    };
    auto posToFader = [topDb, maxGain](float value) {
        if(value <= 0.002f) return 0.0f;
        return ofClamp(std::pow(10.0f, (value * (60.0f + topDb) - 60.0f) / 20.0f), 0.0f, maxGain);
    };
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton(id, size);
    bool changed = false;
    float p = faderToPos(gain);
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 0.0f)) {
        const float speed = ImGui::GetIO().KeyShift ? 0.1f : 1.0f;
        p = ofClamp(p - ImGui::GetIO().MouseDelta.y * speed / std::max(1.0f, size.y), 0.0f, 1.0f);
        gain = posToFader(p);
        changed = true;
    }
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { gain = 1.0f; changed = true; }
    // Alt + wheel nudges the fader. A plain wheel over a strip is the strips
    // area scrolling (a trackpad swipe with its inertia): it used to move
    // whichever fader sat under the pointer by tens of dB without a drag.
    if(ImGui::IsItemHovered() && ImGui::GetIO().KeyAlt) {
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);   // the wheel is ours, not the scroll's
        if(ImGui::GetIO().MouseWheel != 0.0f) {
            p = ofClamp(p + ImGui::GetIO().MouseWheel * 0.01f, 0.0f, 1.0f);
            gain = posToFader(p);
            changed = true;
        }
    }
    p = faderToPos(gain);
    const float cx = pos.x + size.x * 0.5f;
    dl->AddRectFilled(ImVec2(cx - 2.0f * zoom, pos.y), ImVec2(cx + 2.0f * zoom, pos.y + size.y), IM_COL32(8, 8, 10, 255), 2.0f);
    const float y0 = pos.y + size.y * (1.0f - faderToPos(1.0f));
    dl->AddLine(ImVec2(pos.x, y0), ImVec2(pos.x + size.x, y0), IM_COL32(255, 255, 255, 70), 1.0f);
    const float yc = pos.y + size.y * (1.0f - p);
    const float capH = 10.0f * zoom;
    const bool hot = ImGui::IsItemActive() || ImGui::IsItemHovered();
    dl->AddRectFilled(ImVec2(pos.x + 1.0f, yc - capH * 0.5f), ImVec2(pos.x + size.x - 1.0f, yc + capH * 0.5f),
                      hot ? IM_COL32(235, 235, 240, 255) : IM_COL32(190, 190, 198, 255), 2.0f);
    dl->AddLine(ImVec2(pos.x + 3.0f, yc), ImVec2(pos.x + size.x - 3.0f, yc), IM_COL32(30, 30, 34, 255), 1.0f);
    if(ImGui::IsItemActive() || ImGui::IsItemHovered())
        ImGui::SetTooltip("%s dB  (drag, Shift: fine, Opt/Alt+wheel, double-click: 0 dB)",
                          gain <= 1e-6f ? "-inf" : ofToString(ampToDb(gain), 1).c_str());
    return changed;
}

// A bipolar knob, -1..1 (centre 0). tooltip: shown instead of the balance one
bool scMixerPro::drawKnob(const char* id, float& value, float radius, const char* tooltip, ImU32 arc) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(radius * 2.0f, radius * 2.0f));
    bool changed = false;
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 0.0f)) {
        const float speed = ImGui::GetIO().KeyShift ? 0.001f : 0.01f;
        value = ofClamp(value - ImGui::GetIO().MouseDelta.y * speed, -1.0f, 1.0f);
        changed = true;
    }
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { value = 0.0f; changed = true; }
    const ImVec2 c(p.x + radius, p.y + radius);
    const float a0 = (float)M_PI * 0.75f, a1 = (float)M_PI * 2.25f;
    const float aMid = (a0 + a1) * 0.5f;
    const float a = aMid + value * (a1 - a0) * 0.5f;
    dl->AddCircleFilled(c, radius, IM_COL32(36, 36, 42, 255), 24);
    dl->PathArcTo(c, radius - 2.0f, a0, a1, 24);
    dl->PathStroke(IM_COL32(70, 70, 80, 255), 0, 2.5f);
    dl->PathArcTo(c, radius - 2.0f, std::min(aMid, a), std::max(aMid, a), 16);
    dl->PathStroke(arc, 0, 2.5f);
    dl->AddLine(c, ImVec2(c.x + std::cos(a) * (radius - 3.0f), c.y + std::sin(a) * (radius - 3.0f)),
                IM_COL32(230, 230, 235, 255), 2.0f);
    if(ImGui::IsItemActive() || ImGui::IsItemHovered()) {
        if(tooltip) ImGui::SetTooltip("%s", tooltip);
        else ImGui::SetTooltip("Balance %.2f  (drag, Shift: fine, double-click: centre)", value);
    }
    return changed;
}

void scMixerPro::recomputeEqCurve(Track& tr) {
    if(!tr.eqCurveDirty) return;
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
        tr.eqEditor.bands[b] = { tr.eqFreq[b].get(), tr.eqGain[b].get(), tr.eqShape[b].get() };
    float sr = 48000.0f;
    if(ofxSCServer* server = serverAt(tr.server)) {
        const float s = (float)serverManager::getSampleRateForServer(server);
        if(s > 0.0f) sr = s;
    }
    tr.eqEditor.dbRange = 24.0f;
    tr.eqEditor.recompute(sr);
    tr.miniCurveMesh.invalidate();
    tr.eqCurveDirty = false;
}

void scMixerPro::drawMiniCurve(Track& tr, ImVec2 pos, ImVec2 size) {
    if(!ImGui::IsRectVisible(pos, ImVec2(pos.x + size.x, pos.y + size.y))) return;
    recomputeEqCurve(tr);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(12, 14, 20, 255), 2.0f);
    const float midY = pos.y + size.y * 0.5f;
    dl->AddLine(ImVec2(pos.x, midY), ImVec2(pos.x + size.x, midY), IM_COL32(60, 60, 75, 255), 1.0f);
    const ImU32 col = tr.eq.get() ? IM_COL32(80, 210, 255, 255) : IM_COL32(90, 90, 100, 255);
    const auto& curve = tr.eqEditor.curveDb;
    const int N = (int)curve.size();
    const float range = 24.0f;
    tr.miniCurveMesh.draw(dl, std::array<double, 5>{pos.x, pos.y, size.x, size.y, (double)col}, 0, [&] {
        std::array<ImVec2, scEQEditor::NUM_FREQ_POINTS> points;
        for(int i = 0; i < N; i++) {
            points[i] = ImVec2(pos.x + size.x * (float)i / (N - 1),
                               midY - ofClamp(curve[i] / range, -1.0f, 1.0f) * size.y * 0.5f);
        }
        dl->AddPolyline(points.data(), N, col, 0, 1.0f);
    });
}

void scMixerPro::drawMasterStrip(float w, float h) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 end(start.x + w, start.y + h);
    // Master primitives are drawn directly in the parent window, so they need
    // their own clip rectangle when the bottom editor reduces this area.
    ImGui::PushClipRect(start, end, true);
    dl->AddRectFilled(start, end, IM_COL32(24, 24, 28, 255), 4.0f * zoom);
    dl->AddRect(start, end, IM_COL32(70, 70, 78, 220), 4.0f * zoom);
    dl->AddRectFilled(start, ImVec2(end.x, start.y + 20.0f * zoom), IM_COL32(180, 180, 188, 255), 4.0f * zoom);
    dl->AddText(ImVec2(start.x + 6.0f * zoom, start.y + 3.0f * zoom), IM_COL32(20, 20, 24, 255), "MASTER");

    // Per server: its audible tracks, summed, as one small meter
    float y = start.y + 26.0f * zoom;
    for(int i = 0; i < (int)servers.size(); i++) {
        std::vector<float> sum(currentChannels, 0.0f);
        auto st = serverStates.find(serverAt(i));
        if(st != serverStates.end() && st->second.master.active) {
            sum = st->second.master.vu;   // after the master section
        } else {
            for(Track* tr : allStrips()) {
                if(tr->server != i || !tr->synth || isSilenced(*tr) || routedToBus(*tr)) continue;
                for(int c = 0; c < currentChannels && c < (int)tr->vu.size(); c++) sum[c] += tr->vu[c];
            }
        }
        float mx = 0.0f;
        for(float v : sum) mx = std::max(mx, v);
        char label[16];
        std::snprintf(label, sizeof(label), "S%d", i + 1);
        dl->AddText(ImVec2(start.x + 6.0f * zoom, y), isServerActive(i) ? IM_COL32(150, 230, 150, 255) : IM_COL32(130, 130, 136, 255), label);
        const ImVec2 bp(start.x + 28.0f * zoom, y + 3.0f * zoom);
        const ImVec2 bs(w - 34.0f * zoom, 8.0f * zoom);
        dl->AddRectFilled(bp, ImVec2(bp.x + bs.x, bp.y + bs.y), IM_COL32(10, 10, 12, 255), 2.0f);
        dl->AddRectFilled(bp, ImVec2(bp.x + bs.x * gainToPos(mx), bp.y + bs.y),
                          mx >= 1.0f ? IM_COL32(230, 70, 60, 255) : IM_COL32(70, 200, 90, 255), 2.0f);
        y += 16.0f * zoom;
    }

    // Master section: HP EQ / MAX LIM (click: on / off, right-click: edit / publish)
    {
        const float bw = (w - 16.0f * zoom - 3.0f * zoom) * 0.5f, bh = 18.0f * zoom;
        bool anyRunning = false;
        for(auto& [server, state] : serverStates) for(auto& f : state.master.st) anyRunning = anyRunning || f.running;
        auto masterToggle = [&](const char* label, ofParameter<bool>& p, ImVec4 on, int tab, const char* what) {
            const bool v = p.get();
            pushButtonColours(v ? on : ImVec4(0.22f, 0.22f, 0.25f, 1.0f));
            if(ImGui::Button(label, ImVec2(bw, bh))) p.set(!v);
            ImGui::PopStyleColor(3);
            const std::string key = p.getEscapedName();
            markPublished(key);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Master %s%s\nClick: on / off, right-click: edit / publish", what, v ? "" : ": off");
            if(ImGui::BeginPopupContextItem(("##masterMenu_" + key).c_str())) {
                if(ImGui::MenuItem((std::string("Edit master ") + what + "...").c_str())) {
                    selectedEqTrack = MASTER_PANEL;
                    masterTab = tab;
                }
                ImGui::Separator();
                drawPublishItems(key, nullptr, false);
                ImGui::EndPopup();
            }
        };
        y += 4.0f * zoom;
        ImGui::SetCursorScreenPos(ImVec2(start.x + 8.0f * zoom, y));
        masterToggle("HP##mhp", mHp, ImVec4(0.32f, 0.5f, 0.62f, 1.0f), MST_HP, "high-pass");
        ImGui::SameLine(0, 3.0f * zoom);
        masterToggle("EQ##meq", mEq, ImVec4(0.2f, 0.5f, 0.75f, 1.0f), MST_EQ, "EQ");
        y += bh + 3.0f * zoom;
        ImGui::SetCursorScreenPos(ImVec2(start.x + 8.0f * zoom, y));
        masterToggle("MAX##mmax", mMax, ImVec4(0.75f, 0.35f, 0.2f, 1.0f), MST_MAX, "maximizer");
        ImGui::SameLine(0, 3.0f * zoom);
        masterToggle("LIM##mlim", mLim, ImVec4(0.75f, 0.2f, 0.25f, 1.0f), MST_LIM, "limiter");
        y += bh + 3.0f * zoom;
        ImGui::SetCursorScreenPos(ImVec2(start.x + 8.0f * zoom, y));
        pushButtonColours(selectedEqTrack == MASTER_PANEL ? ImVec4(0.34f, 0.34f, 0.4f, 1.0f) : ImVec4(0.18f, 0.18f, 0.21f, 1.0f));
        if(ImGui::Button("MASTER FX##mpanel", ImVec2(bw * 2.0f + 3.0f * zoom, bh)))
            selectedEqTrack = selectedEqTrack == MASTER_PANEL ? -1 : MASTER_PANEL;
        ImGui::PopStyleColor(3);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip(anyRunning ? "Master section running (metered after it)" : "Master section off: no master synth");
        y += bh + 2.0f * zoom;
    }

    const float top = y + 6.0f * zoom;
    const float bottom = end.y - 24.0f * zoom;
    const float areaH = std::max(40.0f * zoom, bottom - top);
    const float faderW = 26.0f * zoom;
    const ImVec2 meterPos(start.x + 8.0f * zoom + faderW + 8.0f * zoom, top);
    const ImVec2 meterSize(w - (meterPos.x - start.x) - 8.0f * zoom, areaH);

    auto m = masterLevel.get();
    float g = m.empty() ? 1.0f : m[0];
    if(m.size() <= 1) {
        if(drawFader("##masterFader", g, ImVec2(start.x + 8.0f * zoom, top), ImVec2(faderW, areaH)))
            masterLevel.set(vector<float>(1, g));
    } else {
        ImGui::SetCursorScreenPos(ImVec2(start.x + 6.0f * zoom, top));
        ImGui::TextDisabled("vec");
    }
    ImGui::SetCursorScreenPos(meterPos);
    ImGui::InvisibleButton("##masterMeters", meterSize);
    if(ImGui::IsItemClicked()) std::fill(masterPeak.begin(), masterPeak.end(), 0.0f);
    drawVuPublishMenu(masterVuOut.getEscapedName());
    drawMeters(masterVU, masterPeak, meterPos, meterSize);

    float pk = 0.0f;
    for(float v : masterPeak) pk = std::max(pk, v);
    const std::string db = m.size() <= 1 ? (g <= 1e-6f ? "-inf" : ofToString(ampToDb(g), 1)) : "vec";
    const std::string text = db + " | " + (pk <= 1e-6f ? "-inf" : ofToString(ampToDb(pk), 1));
    dl->AddText(ImVec2(start.x + 6.0f * zoom, bottom + 4.0f * zoom),
                pk >= 1.0f ? IM_COL32(255, 90, 80, 255) : IM_COL32(210, 210, 215, 255), text.c_str());

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopClipRect();
}

// Mirrors drawTrackStrip's layout, top to bottom
float scMixerPro::trackStripMinHeight(float w, bool compact) const {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float btnH = 18.0f * zoom, innerW = w - 8.0f * zoom;
    float h = 24.0f * zoom                       // name
            + 24.0f * zoom                       // server / out
            + 22.0f * zoom                       // channel adapter
            + (compact ? 0.0f : 29.0f * zoom)    // EQ curve
            + 4.0f * (btnH + 3.0f * zoom);       // inserts
    if(!returns.empty()) {                       // aux sends (the tallest strip: one that has them)
        const float cellW = innerW / (float)returns.size();
        h += 2.0f * std::min(9.0f * zoom, cellW * 0.5f - 1.0f * zoom) + 4.0f * zoom;
    }
    h += btnH + 6.0f * zoom                      // sidechain
       + 2.0f * 13.0f * zoom + 4.0f * zoom       // balance / width
       + btnH + 6.0f * zoom                      // mute / solo
       + 40.0f * zoom                            // the fader, at its smallest
       + 20.0f * zoom;                           // level | peak
    return h;
}

float scMixerPro::masterStripMinHeight() const {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    return 26.0f * zoom + servers.size() * 16.0f * zoom   // servers' meters
         + 4.0f * zoom + 3.0f * 21.0f * zoom - 1.0f * zoom  // HP EQ / MAX LIM / MASTER FX
         + 6.0f * zoom + 40.0f * zoom                       // the fader, at its smallest
         + 24.0f * zoom;                                    // level | peak
}

void scMixerPro::drawTrackStrip(Track& tr, float w, float h) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 end(start.x + w, start.y + h);
    // Several controls (knobs, meters, peak text and curves) use raw draw-list
    // primitives. Clip those to the strip, intersected with the child viewport,
    // so they cannot paint over an open bottom editor.
    ImGui::PushClipRect(start, end, true);
    const float pad = 4.0f * zoom;
    const float innerW = w - 2.0f * pad;
    const bool silenced = isSilenced(tr);

    const ImU32 bg = tr.isReturn ? IM_COL32(22, 44, 46, 255) : (tr.isBus ? IM_COL32(36, 30, 62, 255) : IM_COL32(24, 24, 28, 255));
    const ImU32 edge = tr.isReturn ? IM_COL32(80, 170, 165, 230) : (tr.isBus ? IM_COL32(125, 105, 200, 230) : IM_COL32(70, 70, 78, 220));
    dl->AddRectFilled(start, end, bg, 4.0f * zoom);
    dl->AddRect(start, end, selectedEqTrack == eqId(tr) ? IM_COL32(110, 190, 255, 220) : edge, 4.0f * zoom);
    // The timeline's selected track: a bright outline. A click on a track
    // strip is noted for the timeline (it selects that strip's track).
    if(!tr.isBus && tr.index == highlightedStrip)
        dl->AddRect(ImVec2(start.x + 1.0f, start.y + 1.0f), ImVec2(end.x - 1.0f, end.y - 1.0f), IM_COL32(255, 220, 120, 235), 4.0f * zoom, 0, 2.0f * zoom);
    if(!tr.isBus && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(start, end) &&
       ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        clickedStrip = tr.index;

    // Name on the track colour (right-click: colour / delete). Tracks have a
    // grip on the left: drag it onto another strip to move the track there.
    dl->AddRectFilled(start, ImVec2(end.x, start.y + 20.0f * zoom), toU32(tr.color), 4.0f * zoom);
    auto deleteItem = [&]() {
        if(tr.isBus) return;
        ImGui::BeginDisabled(tracks.size() <= 1);
        if(ImGui::MenuItem(("Delete " + tr.name).c_str())) { pendingDelete = tr.index; ImGui::CloseCurrentPopup(); }
        ImGui::EndDisabled();
    };
    float nameX = start.x + pad;
    if(!tr.isBus) {
        const float gripW = 10.0f * zoom;
        const ImVec2 gp(start.x + 2.0f * zoom, start.y + 2.0f * zoom);
        ImGui::SetCursorScreenPos(gp);
        ImGui::InvisibleButton("##grip", ImVec2(gripW, 16.0f * zoom));
        const ImU32 dot = ImGui::IsItemHovered() || ImGui::IsItemActive() ? IM_COL32(255, 255, 255, 230) : IM_COL32(15, 15, 18, 200);
        for(int r = 0; r < 3; r++) for(int c = 0; c < 2; c++)
            dl->AddCircleFilled(ImVec2(gp.x + (3.0f + c * 4.0f) * zoom, gp.y + (4.0f + r * 4.0f) * zoom), 1.2f * zoom, dot);
        if(ImGui::IsItemHovered() && !ImGui::IsMouseDown(0)) ImGui::SetTooltip("Drag to move the track");
        if(ImGui::BeginDragDropSource()) {
            const int idx = tr.index;
            ImGui::SetDragDropPayload("MIXERPRO_TRACK", &idx, sizeof(int));
            ImGui::Text("Move %s", tr.name.c_str());
            ImGui::EndDragDropSource();
        }
        if(ImGui::BeginPopupContextItem("##gripMenu")) { deleteItem(); ImGui::EndPopup(); }
        nameX = gp.x + gripW + 2.0f * zoom;
    }
    ImGui::SetCursorScreenPos(ImVec2(nameX, start.y + 2.0f * zoom));
    char nameBuffer[64];
    std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", tr.name.c_str());
    ImGui::SetNextItemWidth(end.x - pad - nameX);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.06f, 0.06f, 0.07f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f * zoom, 1.0f * zoom));
    if(ImGui::InputText("##name", nameBuffer, sizeof(nameBuffer))) {
        tr.name = nameBuffer;
        // Both inlet and fader labels are node parameters. Defer renaming them
        // until update(), outside either GUI's parameter traversal.
        pendingTrackLabelsUpdate = true;
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    if(ImGui::BeginPopupContextItem("##colour")) {
        if(scNode* origin = originOf(tr)) {
            ImGui::TextDisabled("Origin: %s %d", origin->nodeName().c_str(), origin->getNumIdentifier());
            if(ImGui::MenuItem("View origin synth in canvas")) viewInCanvas(origin);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Select it and centre the canvas on it (through the effects that feed this track)");
            const bool isVST = dynamic_cast<scVST*>(origin) != nullptr;
            if(isVST || (origin->getWindowToggle() && !origin->getWindowTitle().empty())) {
                if(ImGui::MenuItem("Go to origin synth window")) goToWindow(origin);
                if(ImGui::IsItemHovered()) ImGui::SetTooltip(isVST ? "Open the VST plugin editor" : "Open its window, or bring it to the front of its docked tabs");
            }
            ImGui::Separator();
        }
        if(!tr.isBus) { deleteItem(); ImGui::Separator(); }
        float col[3] = { tr.color.r / 255.0f, tr.color.g / 255.0f, tr.color.b / 255.0f };
        if(ImGui::ColorPicker3("##trackColour", col, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview))
            tr.color = ofColor(col[0] * 255, col[1] * 255, col[2] * 255);
        ImGui::EndPopup();
    }

    // The rest in three parts, each on the same strip (StripDraw: what they share)
    StripDraw v{w, h, zoom, pad, innerW, dl, start, end, silenced, edge, start.y + 24.0f * zoom};
    drawStripRouting(tr, v);
    drawStripInserts(tr, v);
    drawStripFader(tr, v);
    ImGui::PopClipRect();
}

// drawTrackStrip, continued: the server and output choosers and the channel adapter
void scMixerPro::drawStripRouting(Track& tr, StripDraw& v) {
    const float w = v.w, h = v.h, zoom = v.zoom, pad = v.pad, innerW = v.innerW;
    ImDrawList* dl = v.dl;
    const ImVec2 start = v.start, end = v.end;
    const bool silenced = v.silenced;
    const ImU32 edge = v.edge;
    float& y = v.y;   // where the next row goes: each part moves it down


    // Server (+ Out, for tracks)
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
    const float serverW = tr.isBus ? innerW : (innerW - 3.0f * zoom) * 0.45f;
    ImGui::SetNextItemWidth(serverW);
    const std::string preview = "S" + ofToString(tr.server + 1);
    const bool serverOk = isServerActive(tr.server);
    if(!serverOk) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.4f, 1.0f));
    // Following, the strips run where the node's graph runs: the server is
    // not chosen per strip.
    const bool following = followHome() >= 0;
    ImGui::BeginDisabled(following);
    if(ImGui::BeginCombo("##server", preview.c_str())) {
        for(int i = 0; i < (int)servers.size(); i++) {
            const std::string label = "Server " + ofToString(i + 1) + (isServerActive(i) ? "" : "  (no output)");
            if(ImGui::Selectable(label.c_str(), tr.server == i)) setStripServer(tr, i);
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if(following && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Follow Graph Server: every strip plays on the server that builds this mixer's graph%s",
                          followServer ? "" : " (none yet)");
    if(!serverOk) {
        ImGui::PopStyleColor();
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Out S%d is not connected to an Output on server %d: this track is silent", tr.server + 1, tr.server + 1);
    }
    if(!tr.isBus) {
        ImGui::SameLine(0, 3.0f * zoom);
        ImGui::SetNextItemWidth(innerW - serverW - 3.0f * zoom);
        const int out = tr.output.get();
        Track* bus = busFor(tr);
        const bool badBus = out > 0 && !bus;   // missing, or on another server
        std::string outPreview = out == 0 ? "Mst" : (out - 1 < (int)buses.size() ? std::string(1, char('A' + out - 1)) : "?");
        if(badBus) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.4f, 1.0f));
        if(ImGui::BeginCombo("##out", outPreview.c_str(), ImGuiComboFlags_NoArrowButton)) {
            if(ImGui::Selectable("Master", out == 0)) tr.output.set(0);
            for(auto& b : buses) {
                std::string l = b->name;
                if(b->server != tr.server) l += "  (S" + ofToString(b->server + 1) + ": other server)";
                ImGui::BeginDisabled(b->server != tr.server);
                if(ImGui::Selectable((l + "##bus" + ofToString(b->index)).c_str(), out == b->index + 1)) tr.output.set(b->index + 1);
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        if(badBus) ImGui::PopStyleColor();
        drawPublishPopup(tr.output.getEscapedName());
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip(badBus ? "Bus not available on this track's server: going to the master"
                                     : (out == 0 ? "Output: master" : "Output: %s"), bus ? bus->name.c_str() : "");
    }
    y += 24.0f * zoom;

    // Channel adapter: button (M -> N and mode) + popup. Buses: a label
    if(tr.isReturn) {
        int fed = 0;
        for(Track* t : allStrips()) if(!t->isReturn && tr.index < MAX_RETURNS && t->sendLevel[tr.index].get() > 0.0f) fed++;
        const std::string text = "AUX RETURN  " + ofToString(fed) + (fed == 1 ? " send" : " sends");
        dl->AddText(ImVec2(start.x + pad, y + 2.0f * zoom), IM_COL32(150, 210, 205, 255), text.c_str());
    } else if(tr.isBus) {
        int fed = 0;
        for(auto& t : tracks) if(busFor(*t) == &tr) fed++;
        const std::string text = "SUBMASTER  " + ofToString(fed) + (fed == 1 ? " track" : " tracks");
        dl->AddText(ImVec2(start.x + pad, y + 2.0f * zoom), IM_COL32(170, 160, 210, 255), text.c_str());
    } else {
        static const char* modeNames[] = {"Direct", "Wrap", "Blocks", "Stretch"};
        const int mode = ofClamp(tr.adaptMode.get(), 0, 3);
        const int M = tr.synth ? tr.detectedInputs : sourceChannels(tr);
        const bool adapting = tr.adapt && tr.adaptRunning;
        std::string label = ofToString(M) + " > " + ofToString(currentChannels);
        if(adapting) label += " " + std::string(modeNames[mode]);
        if(tr.rotate.get() != 0) label += " R" + ofToString(tr.rotate.get());
        label += "##adapt";
        ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
        pushButtonColours(adapting ? ImVec4(0.18f, 0.5f, 0.45f, 1.0f) : ImVec4(0.22f, 0.22f, 0.25f, 1.0f));
        if(ImGui::Button(label.c_str(), ImVec2(innerW, 18.0f * zoom))) ImGui::OpenPopup("##adaptPopup");
        ImGui::PopStyleColor(3);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Input channels: %d%s -> %d", M, tr.inChannels.get() > 0 ? "" : " (auto)", currentChannels);
        if(ImGui::BeginPopup("##adaptPopup")) {
            const float fieldW = 150.0f * zoom;
            ImGui::TextDisabled("Channels: %d in -> %d out", M, currentChannels);
            int m = mode;
            ImGui::SetNextItemWidth(fieldW);
            if(ImGui::Combo("Mode", &m, modeNames, 4)) tr.adaptMode.set(m);
            drawPublishPopup(tr.adaptMode.getEscapedName());
            int in = tr.inChannels.get();
            const std::string inFormat = in == 0 ? "Auto (" + ofToString(M) + ")" : std::string("%d");
            ImGui::SetNextItemWidth(fieldW);
            if(ImGui::SliderInt("In Ch", &in, 0, MAX_CHANNELS, inFormat.c_str())) tr.inChannels.set(in);
            drawPublishPopup(tr.inChannels.getEscapedName());
            int r = tr.rotate.get();
            ImGui::SetNextItemWidth(fieldW);
            if(ImGui::SliderInt("Rotate", &r, 0, std::max(0, currentChannels - 1))) tr.rotate.set(r);
            drawPublishPopup(tr.rotate.getEscapedName());
            const char* help[] = {
                "First channels as they are",
                M <= currentChannels ? "Repeat the inputs: 1 2 1 2 ..." : "Fold: input i to output i mod N",
                M <= currentChannels ? "Spread in blocks: 1 1 1 2 2 2" : "Fold contiguous groups",
                "Interpolate across the outputs (equal power)"
            };
            ImGui::TextDisabled("%s", help[m]);
            ImGui::EndPopup();
        }
    }
    y += 18.0f * zoom + 4.0f * zoom;
}

// drawTrackStrip, continued: the EQ curve, the inserts, the sends, the sidechain, balance, width, mute and solo
void scMixerPro::drawStripInserts(Track& tr, StripDraw& v) {
    const float w = v.w, h = v.h, zoom = v.zoom, pad = v.pad, innerW = v.innerW;
    ImDrawList* dl = v.dl;
    const ImVec2 start = v.start, end = v.end;
    const bool silenced = v.silenced;
    const ImU32 edge = v.edge;
    float& y = v.y;   // where the next row goes: each part moves it down

    // EQ curve (click: open the editor) + EQ / DC switches. Left out when the
    // strips are short (stripCompact): the FX button opens the same editor
    if(!stripCompact) {
        const ImVec2 curvePos(start.x + pad, y);
        const ImVec2 curveSize(innerW, 26.0f * zoom);
        ImGui::SetCursorScreenPos(curvePos);
        ImGui::InvisibleButton("##eqCurve", curveSize);
        if(ImGui::IsItemClicked()) {
            const bool closing = selectedEqTrack == eqId(tr) && panelTab == 0;
            selectedEqTrack = closing ? -1 : eqId(tr);
            panelTab = 0;
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Click: edit this track's EQ (Comp / Reverb: tabs in the panel)");
        drawMiniCurve(tr, curvePos, curveSize);
        y += curveSize.y + 3.0f * zoom;
    }

    const float halfW = (innerW - 3.0f * zoom) * 0.5f;
    const float btnH = 18.0f * zoom;
    auto toggle = [&](const char* label, ofParameter<bool>& p, ImVec4 on) {
        const bool v = p.get();
        pushButtonColours(v ? on : ImVec4(0.22f, 0.22f, 0.25f, 1.0f));
        if(ImGui::Button(label, ImVec2(halfW, btnH))) p.set(!v);
        ImGui::PopStyleColor(3);
        drawPublishPopup(p.getEscapedName());
    };
    // Inserts, two per row in chain order: HP EQ / DC COMP / SAT ECHO / RVB FX.
    // EQ / DC: click switches. The others: click switches, right-click edits
    // (the panel's tab) or publishes; a dim colour: off, still ringing out.
    auto fxToggle = [&](const char* label, ofParameter<bool>& p, ImVec4 on, int tab, const char* what, bool running) {
        const bool v = p.get();
        const bool tail = !v && running;
        pushButtonColours(v ? on : (tail ? ImVec4(on.x * 0.5f, on.y * 0.5f, on.z * 0.5f, 1.0f) : ImVec4(0.22f, 0.22f, 0.25f, 1.0f)));
        if(ImGui::Button(label, ImVec2(halfW, btnH))) p.set(!v);
        ImGui::PopStyleColor(3);
        const std::string key = p.getEscapedName();
        markPublished(key);
        if(ImGui::IsItemHovered()) {
            if(tab == 2 && v) ImGui::SetTooltip("Compressor: GR %.1f dB\nClick: on / off, right-click: edit / publish", tr.gr);
            else ImGui::SetTooltip("%s%s\nClick: on / off, right-click: edit / publish",
                                   what, tail ? " (ringing out)" : (v ? "" : ": off, costs nothing"));
        }
        if(ImGui::BeginPopupContextItem(("##fxMenu_" + key).c_str())) {
            if(ImGui::MenuItem((std::string("Edit ") + what + "...").c_str())) {
                selectedEqTrack = eqId(tr);
                panelTab = tab;
            }
            ImGui::Separator();
            drawPublishItems(key, nullptr, false);
            ImGui::EndPopup();
        }
    };
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
    fxToggle("HP##hp", tr.hp, ImVec4(0.32f, 0.5f, 0.62f, 1.0f), 1, "High-pass", tr.fx[FX_HP].running);
    ImGui::SameLine(0, 3.0f * zoom);
    toggle("EQ", tr.eq, ImVec4(0.2f, 0.5f, 0.75f, 1.0f));
    y += btnH + 3.0f * zoom;
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
    toggle("DC", tr.dc, ImVec4(0.45f, 0.35f, 0.7f, 1.0f));
    ImGui::SameLine(0, 3.0f * zoom);
    fxToggle("COMP##comp", tr.comp, ImVec4(0.78f, 0.45f, 0.14f, 1.0f), 2, "Compressor", tr.fx[FX_COMP].running);
    if(tr.fx[FX_COMP].running && tr.gr > 0.05f) {
        // gain reduction: a bar growing from the right edge (0..24 dB)
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const float frac = ofClamp(tr.gr / 24.0f, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(b.x - (b.x - a.x) * frac, b.y - 3.0f * zoom), b, IM_COL32(255, 200, 80, 255));
    }
    y += btnH + 3.0f * zoom;
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
    fxToggle("SAT##sat", tr.sat, ImVec4(0.72f, 0.3f, 0.26f, 1.0f), 3, "Saturation", tr.fx[FX_SAT].running);
    ImGui::SameLine(0, 3.0f * zoom);
    fxToggle("ECHO##echo", tr.echo, ImVec4(0.3f, 0.48f, 0.72f, 1.0f), 4, "Echo", tr.fx[FX_ECHO].running);
    y += btnH + 3.0f * zoom;
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
    fxToggle("RVB##rvb", tr.rvb, ImVec4(0.18f, 0.55f, 0.52f, 1.0f), 5, "Reverb", tr.fx[FX_RVB].running);
    ImGui::SameLine(0, 3.0f * zoom);
    pushButtonColours(selectedEqTrack == eqId(tr) ? ImVec4(0.34f, 0.34f, 0.4f, 1.0f) : ImVec4(0.18f, 0.18f, 0.21f, 1.0f));
    if(ImGui::Button("FX##fxPanel", ImVec2(halfW, btnH))) {
        const bool closing = selectedEqTrack == eqId(tr);
        selectedEqTrack = closing ? -1 : eqId(tr);
    }
    ImGui::PopStyleColor(3);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Open / close this strip's panel (EQ, HP, Comp, Sat, Echo, Reverb, Width)");
    y += btnH + 3.0f * zoom;

    // Aux sends: one knob per return (ring: pre-fader)
    if(!tr.isReturn && !returns.empty()) {
        const int R = (int)returns.size();
        const float cellW = innerW / R;
        const float knobR = std::min(9.0f * zoom, cellW * 0.5f - 1.0f * zoom);
        for(int k = 0; k < R; k++) {
            Track& r = *returns[k];
            const bool reachable = r.server == tr.server;
            ImGui::SetCursorScreenPos(ImVec2(start.x + pad + k * cellW + (cellW - 2.0f * knobR) * 0.5f, y));
            ImGui::PushID(100 + k);
            float v = tr.sendLevel[k].get();
            if(drawSendKnob("##send", v, knobR, tr.sendPre[k].get(), toU32(r.color), !reachable)) tr.sendLevel[k].set(v);
            const std::string key = tr.sendLevel[k].getEscapedName();
            markPublished(key);
            if(ImGui::IsItemHovered() && !ImGui::IsItemActive())
                ImGui::SetTooltip("Send to %s: %s%s%s\nDrag, double-click: off, right-click: pre / post, publish",
                                  r.name.c_str(), v <= 0.0f ? "off" : (ofToString(ampToDb(v), 1) + " dB").c_str(),
                                  tr.sendPre[k].get() ? " (pre-fader)" : " (post-fader)",
                                  reachable ? "" : "\nOn another server: not sent");
            if(ImGui::BeginPopupContextItem("##sendMenu")) {
                ImGui::TextDisabled("Send to %s", r.name.c_str());
                bool pre = tr.sendPre[k].get();
                if(ImGui::Checkbox("Pre-fader", &pre)) tr.sendPre[k].set(pre);
                ImGui::Separator();
                drawPublishItems(key, "Level (0..1)", false);
                ImGui::Separator();
                drawPublishItems(tr.sendPre[k].getEscapedName(), "Pre-fader (0 / 1)", false);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        y += 2.0f * knobR + 4.0f * zoom;
    }

    // Sidechain: button (shows the sources) + popup with the controls
    {
        std::array<int, MAX_SC_SOURCES> sources;
        const int sourceCount = sidechainSources(tr, sources);
        const bool valid = sourceCount > 0;
        const int s = valid ? sources[0] : -1;
        std::string label = "SC";
        if(valid) label = (tr.scMode == 2 ? "SC~ " : "SC < ") + ofToString(s + 1) + (sourceCount > 1 ? " +" + ofToString(sourceCount - 1) : "");
        label += "##sc";
        ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
        pushButtonColours(valid ? ImVec4(0.78f, 0.45f, 0.12f, 1.0f) : ImVec4(0.22f, 0.22f, 0.25f, 1.0f));
        if(ImGui::Button(label.c_str(), ImVec2(innerW, btnH))) ImGui::OpenPopup("##sidechain");
        ImGui::PopStyleColor(3);
        if(ImGui::IsItemHovered() && valid) {
            std::string tip = "Ducked by";
            for(int k = 0; k < sourceCount; k++)
                tip += (sourceCount > 1 ? "\n  " : " ") + ofToString(sources[k] + 1) + ": " + tracks[sources[k]]->name;
            if(sourceCount > 1) tip += "\n(the loudest one)";
            if(tr.scMode == 2) tip += "\nOther server: relayed via Oceanode (~20-40 ms)";
            ImGui::SetTooltip("%s", tip.c_str());
        }
        if(ImGui::BeginPopup("##sidechain")) {
            const float fieldW = 170.0f * zoom;
            ImGui::TextDisabled("Sidechain: duck \"%s\" by", tr.name.c_str());
            // The sources as the strip stores them: SC Source (publishable), then the added ones
            auto storeSources = [&](const std::vector<int>& list) {   // track indices
                tr.scMore.clear();
                for(size_t k = 1; k < list.size() && k < (size_t)MAX_SC_SOURCES; k++) tr.scMore.push_back(list[k] + 1);
                const int first = list.empty() ? 0 : list[0] + 1;
                if(tr.scSource.get() != first) tr.scSource.set(first);
            };
            std::vector<int> list(sources.begin(), sources.begin() + sourceCount);
            auto trackLabel = [&](const Track& other) {
                std::string l = ofToString(other.index + 1) + ": " + other.name;
                if(other.server != tr.server) l += "  (S" + ofToString(other.server + 1) + ", via Oceanode)";
                return l;
            };
            auto taken = [&](int index) { return std::find(list.begin(), list.end(), index) != list.end(); };
            bool changed = false;
            // One row a source (the first row is there with no source too: "Off")
            const int rows = std::max(1, (int)list.size());
            int removeRow = -1;
            for(int row = 0; row < rows; row++) {
                ImGui::PushID(row);
                const int current = row < (int)list.size() ? list[row] : -1;
                ImGui::SetNextItemWidth(fieldW);
                const std::string preview = current >= 0 ? ofToString(current + 1) + ": " + tracks[current]->name : std::string("Off");
                if(ImGui::BeginCombo(row == 0 ? "Source" : "##more", preview.c_str())) {
                    if(row == 0 && ImGui::Selectable("Off", current < 0)) { list.clear(); changed = true; }
                    for(auto& other : tracks) {
                        if(!tr.isBus && other->index == tr.index) continue;
                        if(other->index != current && taken(other->index)) continue;
                        if(ImGui::Selectable(trackLabel(*other).c_str(), other->index == current) && other->index != current) {
                            if(row < (int)list.size()) list[row] = other->index; else list.push_back(other->index);
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                if(row == 0) drawPublishPopup(tr.scSource.getEscapedName());
                if(list.size() > 1) {   // (removing the first one: the next becomes SC Source)
                    ImGui::SameLine();
                    if(ImGui::SmallButton("x")) removeRow = row;
                    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Remove this source");
                }
                ImGui::PopID();
            }
            if(removeRow >= 0 && removeRow < (int)list.size()) { list.erase(list.begin() + removeRow); changed = true; }
            // Add source: the tracks not chosen yet
            if(!list.empty()) {
                const bool full = (int)list.size() >= MAX_SC_SOURCES;
                ImGui::BeginDisabled(full);
                if(ImGui::Button("+ Add source", ImVec2(fieldW, 0))) ImGui::OpenPopup("##addSidechainSource");
                ImGui::EndDisabled();
                if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip(full ? "%d sources at most" : "The strip ducks to the loudest of its sources (%d at most)", MAX_SC_SOURCES);
                if(ImGui::BeginPopup("##addSidechainSource")) {
                    bool any = false;
                    for(auto& other : tracks) {
                        if((!tr.isBus && other->index == tr.index) || taken(other->index)) continue;
                        any = true;
                        if(ImGui::Selectable(trackLabel(*other).c_str())) { list.push_back(other->index); changed = true; }
                    }
                    if(!any) ImGui::TextDisabled("No other track");
                    ImGui::EndPopup();
                }
            }
            if(changed) storeSources(list);
            int keyTap = tr.scKeyTap.get();
            ImGui::SetNextItemWidth(fieldW);
            if(ImGui::Combo("Key tap", &keyTap, "Pre\0Post\0")) tr.scKeyTap.set(keyTap);
            drawPublishPopup(tr.scKeyTap.getEscapedName());
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Pre: source fader and mute do not affect ducking\nPost: follows the source fader, mute and solo");
            auto slider = [&](const char* name, ofParameter<float>& p, const char* format, ImGuiSliderFlags flags) {
                float v = p.get();
                ImGui::SetNextItemWidth(fieldW);
                if(ImGui::SliderFloat(name, &v, p.getMin(), p.getMax(), format, flags)) p.set(v);
                drawPublishPopup(p.getEscapedName());
            };
            slider("Strength", tr.scStrength, "%.2f", 0);
            slider("Threshold", tr.scThreshold, "%.1f dB", 0);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Source level at which the ducking is full");
            slider("Attack", tr.scAttack, "%.1f ms", ImGuiSliderFlags_Logarithmic);
            slider("Release", tr.scRelease, "%.0f ms", ImGuiSliderFlags_Logarithmic);
            if(valid) {
                if(tr.scMode == 1) ImGui::TextDisabled("Same server: sample-accurate (1 block)");
                else if(tr.scMode == 2) ImGui::TextDisabled(sourceCount > 1 ? "Sources on another server: relayed via Oceanode (~20-40 ms)"
                                                                            : "Other server: relayed via Oceanode (~20-40 ms)");
                else if(tr.scStrength.get() <= 0.0f) ImGui::TextDisabled("Strength 0: off");
            }
            ImGui::EndPopup();
        }
    }
    y += btnH + 6.0f * zoom;

    // Balance and Width
    const float radius = 13.0f * zoom;
    ImGui::SetCursorScreenPos(ImVec2(start.x + w * 0.3f - radius, y));
    float bal = tr.balance.get();
    if(drawKnob("##balance", bal, radius)) tr.balance.set(bal);
    drawPublishPopup(tr.balance.getEscapedName());
    {
        // Width 0..2 on the bipolar knob (centre 1). Turning it switches the
        // Width insert on; grey arc: off (bypassed)
        ImGui::SetCursorScreenPos(ImVec2(start.x + w * 0.7f - radius, y));
        const bool on = tr.wide.get();
        float v = tr.wideWidth.get() - 1.0f;
        std::string tip = "Width " + ofToString(tr.wideWidth.get(), 2) +
            (tr.wideWidth.get() <= 0.005f ? " (mono)" : "") +
            (on ? "" : "  -  off") +
            (on && tr.wideDiffuse.get() > 0.0f ? "\nDiffuse " + ofToString(tr.wideDiffuse.get(), 2) : "") +
            (currentChannels < 2 ? "\nOne channel: no effect" : "") +
            "\nDrag (switches it on), Shift: fine, double-click: 1\nRight-click: on / off, edit, publish";
        if(drawKnob("##width", v, radius, tip.c_str(), on ? IM_COL32(150, 220, 140, 255) : IM_COL32(110, 110, 118, 255))) {
            tr.wideWidth.set(ofClamp(v + 1.0f, 0.0f, 2.0f));
            if(!on && ImGui::IsItemActive()) tr.wide.set(true);
        }
        // the letter W under the pointer's hub: tells the two knobs apart
        const ImVec2 c(start.x + w * 0.7f, y + radius);
        const char* letter = "W";
        const ImVec2 ts = ImGui::CalcTextSize(letter);
        dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y + radius * 0.25f), on ? IM_COL32(150, 220, 140, 200) : IM_COL32(120, 120, 128, 200), letter);
        const std::string key = tr.wideWidth.getEscapedName();
        markPublished(key);
        if(ImGui::BeginPopupContextItem("##widthMenu")) {
            bool o = on;
            if(ImGui::Checkbox("Width on", &o)) tr.wide.set(o);
            if(ImGui::MenuItem("Edit Width...")) {
                selectedEqTrack = eqId(tr);
                panelTab = 6;
            }
            ImGui::Separator();
            drawPublishItems(key, "Width (0..2)", false);
            ImGui::Separator();
            drawPublishItems(tr.wide.getEscapedName(), "On (0 / 1)", false);
            ImGui::EndPopup();
        }
    }
    y += radius * 2.0f + 4.0f * zoom;

    // Mute / Solo
    ImGui::SetCursorScreenPos(ImVec2(start.x + pad, y));
    toggle("M", tr.mute, ImVec4(0.75f, 0.16f, 0.16f, 1.0f));
    if(!tr.isReturn) {   // returns are solo-safe
        ImGui::SameLine(0, 3.0f * zoom);
        toggle("S", tr.solo, ImVec4(0.82f, 0.72f, 0.18f, 1.0f));
    }
    y += btnH + 6.0f * zoom;
}

// drawTrackStrip, continued: the fader and meters, and the strip as a drop target
void scMixerPro::drawStripFader(Track& tr, StripDraw& v) {
    const float w = v.w, h = v.h, zoom = v.zoom, pad = v.pad, innerW = v.innerW;
    ImDrawList* dl = v.dl;
    const ImVec2 start = v.start, end = v.end;
    const bool silenced = v.silenced;
    const ImU32 edge = v.edge;
    float& y = v.y;   // where the next row goes: each part moves it down

    // Fader + meters
    const float bottom = end.y - 20.0f * zoom;
    const float areaH = std::max(30.0f * zoom, bottom - y);
    const float faderW = 22.0f * zoom;
    float g = tr.level.get();
    if(drawFader("##fader", g, ImVec2(start.x + pad, y), ImVec2(faderW, areaH), kTrackMaxGain)) tr.level.set(g);
    drawPublishPopup(tr.levelKey);
    const ImVec2 meterPos(start.x + pad + faderW + 5.0f * zoom, y);
    const ImVec2 meterSize(end.x - pad - meterPos.x, areaH);
    ImGui::SetCursorScreenPos(meterPos);
    ImGui::InvisibleButton("##meters", meterSize);
    if(ImGui::IsItemClicked()) std::fill(tr.peak.begin(), tr.peak.end(), 0.0f);
    drawVuPublishMenu(tr.vuOut.getEscapedName());
    drawMeters(tr.vu, tr.peak, meterPos, meterSize, tr.isBus);
    if(silenced) dl->AddRectFilled(meterPos, ImVec2(meterPos.x + meterSize.x, meterPos.y + meterSize.y), IM_COL32(0, 0, 0, 110));

    // Level | peak (dB)
    float pk = 0.0f;
    for(float v : tr.peak) pk = std::max(pk, v);
    const std::string text = (g <= 1e-6f ? std::string("-inf") : ofToString(ampToDb(g), 1)) + " | "
                           + (pk <= 1e-6f ? std::string("-inf") : ofToString(ampToDb(pk), 1));
    dl->AddText(ImVec2(start.x + pad, bottom + 3.0f * zoom),
                pk >= 1.0f ? IM_COL32(255, 90, 80, 255) : IM_COL32(200, 200, 206, 255), text.c_str());

    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(w, h));
    // Drop a dragged track here: it takes this position
    if(!tr.isBus && ImGui::BeginDragDropTarget()) {
        if(const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MIXERPRO_TRACK")) {
            const int from = *static_cast<const int*>(payload->Data);
            if(from != tr.index) { pendingMoveFrom = from; pendingMoveTo = tr.index; }
        }
        ImGui::EndDragDropTarget();
    }
}

void scMixerPro::drawEqPanel(float w, float h) {
    Track* target = eqTarget();
    if(!target) return;
    const float zoom = ofxOceanodeShared::getZoomLevel();
    Track& tr = *target;
    if(!ImGui::BeginChild("##mixerProEq", ImVec2(w, h), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::EndChild();
        return;
    }
    ImGui::TextColored(ImVec4(tr.color.r / 255.0f, tr.color.g / 255.0f, tr.color.b / 255.0f, 1.0f), "%s", tr.name.c_str());
    // Tabs (green text: that insert is on)
    const char* tabNames[] = {"EQ##tab", "HP##tab", "Comp##tab", "Sat##tab", "Echo##tab", "Reverb##tab", "Width##tab"};
    const bool tabOn[] = {tr.eq.get() || tr.dc.get(), tr.hp.get(), tr.comp.get(), tr.sat.get(), tr.echo.get(), tr.rvb.get(), tr.wide.get()};
    for(int i = 0; i < 7; i++) {
        ImGui::SameLine(0, i == 0 ? 12.0f * zoom : 2.0f * zoom);
        pushButtonColours(panelTab == i ? ImVec4(0.32f, 0.32f, 0.38f, 1.0f) : ImVec4(0.15f, 0.15f, 0.18f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, tabOn[i] ? ImVec4(0.55f, 0.92f, 0.6f, 1.0f) : ImVec4(0.75f, 0.75f, 0.78f, 1.0f));
        if(ImGui::SmallButton(tabNames[i])) panelTab = i;
        ImGui::PopStyleColor(4);
    }
    ImGui::SameLine(0, 14.0f * zoom);
    if(panelTab >= 1 && panelTab <= 6) {
        static const int kTabFx[7] = {-1, FX_HP, FX_COMP, FX_SAT, FX_ECHO, FX_RVB, FX_WIDE};
        static const char* kTabLabel[7] = {"", "High-pass", "Compressor", "Saturation", "Echo", "Reverb", "Width"};
        const int k = kTabFx[panelTab];
        ofParameter<bool>& sw = fxSwitch(tr, k);
        bool on = sw.get();
        if(ImGui::Checkbox(kTabLabel[panelTab], &on)) sw.set(on);
        drawPublishPopup(sw.getEscapedName());
        ImGui::SameLine(0, 12.0f * zoom);
        if(!on && tr.fx[k].running) ImGui::TextDisabled(k == FX_ECHO || k == FX_RVB ? "ringing out..." : "fading out...");
        else if(!on) ImGui::TextDisabled("off: costs nothing");
        else if(k == FX_COMP) ImGui::Text("GR %4.1f dB", tr.gr);
        else if(k == FX_RVB) ImGui::TextDisabled("SpaceMaster  -  Decay = RT60");
        else if(k == FX_ECHO) ImGui::TextDisabled("%.0f ms%s", echoDelaySec(tr) * 1000.0f, tr.echoBeats.get() ? " at the node tempo" : "");
        else if(k == FX_WIDE) ImGui::TextDisabled(currentChannels < 2 ? "one channel: no effect" : "the mono sum never changes");
        ImGui::SameLine(0, 12.0f * zoom);
        ImGui::TextDisabled("right-click a control: value / publish");
    } else {
        bool eq = tr.eq.get();
        if(ImGui::Checkbox("EQ", &eq)) tr.eq.set(eq);
        drawPublishPopup(tr.eq.getEscapedName());
        ImGui::SameLine();
        bool dc = tr.dc.get();
        if(ImGui::Checkbox("DC correction", &dc)) tr.dc.set(dc);
        drawPublishPopup(tr.dc.getEscapedName());
        ImGui::SameLine();
        if(ImGui::SmallButton("Flat")) {
            for(int b = 0; b < scEQEditor::NUM_BANDS; b++) tr.eqGain[b].set(0.0f);
        }
        ImGui::SameLine(0, 12.0f * zoom);
        ImGui::TextDisabled("drag: freq / gain, wheel: Q / slope, double-click: 0 dB, right-click: values / publish");
    }
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 22.0f * zoom);
    if(ImGui::SmallButton("x")) selectedEqTrack = -1;

    if(panelTab == 1) { drawHpPanel(tr); ImGui::EndChild(); return; }
    if(panelTab == 2) { drawCompPanel(tr); ImGui::EndChild(); return; }
    if(panelTab == 3) { drawSatPanel(tr); ImGui::EndChild(); return; }
    if(panelTab == 4) { drawEchoPanel(tr); ImGui::EndChild(); return; }
    if(panelTab == 5) { drawRvbPanel(tr); ImGui::EndChild(); return; }
    if(panelTab == 6) { drawWidePanel(tr); ImGui::EndChild(); return; }

    recomputeEqCurve(tr);
    tr.eqEditor.gainLimit = 24.0f;
    tr.eqEditor.qMin = 0.1f;  tr.eqEditor.qMax = 20.0f;
    tr.eqEditor.slopeMin = 0.1f; tr.eqEditor.slopeMax = 4.0f;
    Track* tp = &tr;
    tr.eqEditor.bandMenu = [this, tp](int b) {
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        drawPublishItems(tp->eqFreq[b].getEscapedName(), "Freq (Hz)", true);
        ImGui::Separator();
        drawPublishItems(tp->eqGain[b].getEscapedName(), "Gain (dB)", false);
        ImGui::Separator();
        drawPublishItems(tp->eqShape[b].getEscapedName(), scEQEditor::isShelf(b) ? "Slope" : "Q", false);
    };
    static scEQEditor::Colors colors = scEQEditor::defaultColors();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if(tr.eqEditor.draw(std::max(120.0f * zoom, avail.x - 6.0f * zoom), std::max(60.0f * zoom, avail.y - 10.0f * zoom),
                        colors, true, nullptr, 0, "##mixerProEqEditor")) {
        for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
            tr.eqFreq[b].set(tr.eqEditor.bands[b].freqHz);
            tr.eqGain[b].set(tr.eqEditor.bands[b].gainDb);
            tr.eqShape[b].set(tr.eqEditor.bands[b].shape);
        }
    }
    ImGui::EndChild();
}

// Compressor tab: transfer curve + GR meter, then the controls
void scMixerPro::drawCompPanel(Track& tr) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float side = std::max(60.0f * zoom, std::min(avail.y - 6.0f * zoom, 220.0f * zoom));
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + side, p0.y + side);
    dl->AddRectFilled(p0, p1, IM_COL32(20, 20, 24, 255), 3.0f * zoom);
    // -60..0 dB on both axes, grid every 12 dB
    auto px = [&](float db) { return p0.x + (db + 60.0f) / 60.0f * side; };
    auto py = [&](float db) { return p1.y - (ofClamp(db, -60.0f, 0.0f) + 60.0f) / 60.0f * side; };
    for(int g = -48; g < 0; g += 12) {
        dl->AddLine(ImVec2(px((float)g), p0.y), ImVec2(px((float)g), p1.y), IM_COL32(45, 45, 52, 255));
        dl->AddLine(ImVec2(p0.x, py((float)g)), ImVec2(p1.x, py((float)g)), IM_COL32(45, 45, 52, 255));
    }
    dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p0.y), IM_COL32(70, 70, 80, 255));
    const float thr = tr.compThreshold.get(), knee = std::max(0.01f, tr.compKnee.get());
    const float slope = 1.0f - 1.0f / std::max(1.0f, tr.compRatio.get());
    auto grAt = [&](float x) {   // as mixerProComp
        const float over = x - thr;
        const float xk = ofClamp(over + knee * 0.5f, 0.0f, knee);
        return std::min(40.0f, slope * (xk * xk / (2.0f * knee) + std::max(0.0f, over - knee * 0.5f)));
    };
    const float makeup = tr.compMakeup.get() + (tr.compAuto.get() ? 0.5f * grAt(0.0f) : 0.0f);
    ImVec2 prev;
    for(int i = 0; i <= 120; i++) {
        const float x = -60.0f + i * 0.5f;
        const ImVec2 pt(px(x), py(x - grAt(x) + makeup));
        if(i > 0) dl->AddLine(prev, pt, IM_COL32(255, 190, 90, 255), 2.0f * zoom);
        prev = pt;
    }
    dl->AddLine(ImVec2(px(thr), p0.y), ImVec2(px(thr), p1.y), IM_COL32(255, 190, 90, 70));
    dl->AddText(ImVec2(p0.x + 4.0f * zoom, p0.y + 2.0f * zoom), IM_COL32(150, 150, 160, 255), "out");
    dl->AddText(ImVec2(p1.x - 18.0f * zoom, p1.y - 16.0f * zoom), IM_COL32(150, 150, 160, 255), "in");
    ImGui::Dummy(ImVec2(side, side));
    ImGui::SameLine(0, 6.0f * zoom);

    // GR meter (0..24 dB, from the top)
    const ImVec2 m0 = ImGui::GetCursorScreenPos();
    const float mw = 10.0f * zoom;
    dl->AddRectFilled(m0, ImVec2(m0.x + mw, m0.y + side), IM_COL32(20, 20, 24, 255), 2.0f * zoom);
    if(tr.fx[FX_COMP].running)
        dl->AddRectFilled(m0, ImVec2(m0.x + mw, m0.y + side * ofClamp(tr.gr / 24.0f, 0.0f, 1.0f)), IM_COL32(255, 200, 80, 255), 2.0f * zoom);
    for(int g = 6; g < 24; g += 6) {
        const float yy = m0.y + side * g / 24.0f;
        dl->AddLine(ImVec2(m0.x, yy), ImVec2(m0.x + mw, yy), IM_COL32(60, 60, 68, 255));
    }
    ImGui::Dummy(ImVec2(mw, side));
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Gain reduction %.1f dB (scale 0..24 dB)", tr.gr);
    ImGui::SameLine(0, 14.0f * zoom);

    const float fieldW = 150.0f * zoom;
    auto slider = [&](const char* name, ofParameter<float>& p, const char* format, ImGuiSliderFlags flags = 0) {
        float v = p.get();
        ImGui::SetNextItemWidth(fieldW);
        if(ImGui::SliderFloat(name, &v, p.getMin(), p.getMax(), format, flags)) p.set(v);
        drawPublishPopup(p.getEscapedName());
    };
    ImGui::BeginGroup();
    slider("Threshold", tr.compThreshold, "%.1f dB");
    slider("Ratio", tr.compRatio, "%.1f : 1", ImGuiSliderFlags_Logarithmic);
    slider("Knee", tr.compKnee, "%.1f dB");
    slider("Makeup", tr.compMakeup, "%.1f dB");
    bool a = tr.compAuto.get();
    if(ImGui::Checkbox("Auto makeup", &a)) tr.compAuto.set(a);
    drawPublishPopup(tr.compAuto.getEscapedName());
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Adds back half the reduction a 0 dBFS signal gets");
    ImGui::EndGroup();
    ImGui::SameLine(0, 18.0f * zoom);
    ImGui::BeginGroup();
    slider("Attack", tr.compAttack, "%.1f ms", ImGuiSliderFlags_Logarithmic);
    slider("Release", tr.compRelease, "%.0f ms", ImGuiSliderFlags_Logarithmic);
    slider("Peak/RMS", tr.compRms, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Detector: 0 peak (tracks, drums), 1 RMS (buses, glue)");
    slider("SC HPF", tr.compHpf, "%.0f Hz", ImGuiSliderFlags_Logarithmic);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("High-pass on the detector only: less pumping from the low end");
    slider("Mix", tr.compMix, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Parallel compression: 1 fully compressed, 0 dry");
    ImGui::EndGroup();
}

// Reverb tab: the SpaceMaster controls
void scMixerPro::drawRvbPanel(Track& tr) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float fieldW = 150.0f * zoom;
    auto slider = [&](const char* name, ofParameter<float>& p, const char* format, ImGuiSliderFlags flags = 0, const char* tip = nullptr) {
        float v = p.get();
        ImGui::SetNextItemWidth(fieldW);
        if(ImGui::SliderFloat(name, &v, p.getMin(), p.getMax(), format, flags)) p.set(v);
        drawPublishPopup(p.getEscapedName());
        if(tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    };
    ImGui::Dummy(ImVec2(0, 2.0f * zoom));
    ImGui::BeginGroup();
    slider("Mix", tr.rvbMix, "%.2f", 0, "Equal-power dry / wet");
    slider("Decay", tr.rvbDecay, "%.2f s", ImGuiSliderFlags_Logarithmic, "Reverb time (RT60)");
    slider("Size", tr.rvbSize, "%.1f", 0, "Room size: diffuser and tank delay lengths");
    slider("Predelay", tr.rvbPredelay, "%.0f ms");
    ImGui::EndGroup();
    ImGui::SameLine(0, 18.0f * zoom);
    ImGui::BeginGroup();
    slider("Position", tr.rvbPosition, "%.2f", 0, "SpaceMaster Position: early reflections (0) to late tail (1)");
    slider("Spread", tr.rvbSpread, "%.2f", 0, "Left / right predelay offset");
    slider("Lowpass", tr.rvbLowpass, "%.0f Hz", ImGuiSliderFlags_Logarithmic, "Tone of the reverb input");
    slider("Hi Damp", tr.rvbHighDamp, "%.1f dB", 0, "High-shelf loss per pass in the tank: darker tail");
    ImGui::EndGroup();
    ImGui::SameLine(0, 18.0f * zoom);
    ImGui::BeginGroup();
    slider("Lo Damp", tr.rvbLowDamp, "%.1f dB", 0, "Low-shelf loss per pass in the tank: thinner tail");
    slider("Mod Rate", tr.rvbModFreq, "%.2f Hz", ImGuiSliderFlags_Logarithmic, "Tank delay modulation rate");
    slider("Spin", tr.rvbSpin, "%.2f", 0, "Sine modulation depth (ms / 5)");
    slider("Wander", tr.rvbWander, "%.2f", 0, "Random modulation depth (ms / 5)");
    ImGui::EndGroup();
}

// Aux send knob (0..1): the arc in the return's colour, a ring when pre-fader
bool scMixerPro::drawSendKnob(const char* id, float& value, float radius, bool pre, ImU32 colour, bool disabled) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(radius * 2.0f, radius * 2.0f));
    bool changed = false;
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 0.0f)) {
        const float speed = ImGui::GetIO().KeyShift ? 0.001f : 0.006f;
        value = ofClamp(value - ImGui::GetIO().MouseDelta.y * speed, 0.0f, 1.0f);
        changed = true;
    }
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { value = 0.0f; changed = true; }
    const ImVec2 c(p.x + radius, p.y + radius);
    const float a0 = (float)M_PI * 0.75f, a1 = (float)M_PI * 2.25f;
    dl->AddCircleFilled(c, radius, IM_COL32(36, 36, 42, 255), 20);
    dl->PathArcTo(c, radius - 1.5f, a0, a1, 20);
    dl->PathStroke(IM_COL32(64, 64, 72, 255), 0, 2.0f);
    if(value > 0.0f) {
        dl->PathArcTo(c, radius - 1.5f, a0, a0 + (a1 - a0) * value, 20);
        dl->PathStroke(disabled ? IM_COL32(110, 110, 115, 255) : colour, 0, 2.5f);
    }
    if(pre) dl->AddCircle(c, radius * 0.45f, IM_COL32(240, 210, 90, 255), 12, 1.5f);
    else dl->AddCircleFilled(c, radius * 0.22f, value > 0.0f ? colour : IM_COL32(80, 80, 88, 255), 8);
    return changed;
}

void scMixerPro::drawHpPanel(Track& tr) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    auto pub = [this](const std::string& k) { drawPublishPopup(k); };
    ImGui::Dummy(ImVec2(0, 2.0f * zoom));
    panelSlider("Frequency", tr.hpFreq, "%.0f Hz", ImGuiSliderFlags_Logarithmic, 220.0f * zoom, "Cutoff (-3 dB)", pub);
    bool steep = tr.hp24.get();
    if(ImGui::Checkbox("24 dB/oct", &steep)) tr.hp24.set(steep);
    drawPublishPopup(tr.hp24.getEscapedName());
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Butterworth, 12 or 24 dB per octave");
}

void scMixerPro::drawWidePanel(Track& tr) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float fieldW = 170.0f * zoom;
    auto pub = [this](const std::string& k) { drawPublishPopup(k); };
    ImGui::Dummy(ImVec2(0, 2.0f * zoom));
    ImGui::BeginGroup();
    panelSlider("Width", tr.wideWidth, "%.2f", 0, fieldW,
                "Each channel's difference from the mean of all channels:\n0 mono, 1 as it is, 2 twice as wide", pub);
    panelSlider("Diffuse", tr.wideDiffuse, "%.2f", 0, fieldW,
                "Adds a different decorrelated copy of the mono part to every channel:\nwidens mono sources, spreads them over all the outputs", pub);
    ImGui::EndGroup();
    ImGui::SameLine(0, 18.0f * zoom);
    ImGui::BeginGroup();
    bool bm = tr.wideBassMono.get();
    if(ImGui::Checkbox("Bass Mono", &bm)) tr.wideBassMono.set(bm);
    drawPublishPopup(tr.wideBassMono.getEscapedName());
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Below the frequency: mono, whatever Width and Diffuse do");
    ImGui::BeginDisabled(!bm);
    panelSlider("Below", tr.wideBassFreq, "%.0f Hz", ImGuiSliderFlags_Logarithmic, fieldW, "Crossover (Linkwitz-Riley, 24 dB/oct)", pub);
    ImGui::EndDisabled();
    if(ImGui::SmallButton("Reset##wide")) { tr.wideWidth.set(1.0f); tr.wideDiffuse.set(0.0f); }
    ImGui::EndGroup();
}

void scMixerPro::drawSatPanel(Track& tr) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float fieldW = 150.0f * zoom;
    auto pub = [this](const std::string& k) { drawPublishPopup(k); };
    ImGui::Dummy(ImVec2(0, 2.0f * zoom));
    ImGui::BeginGroup();
    panelSlider("Drive", tr.satDrive, "%.1f dB", 0, fieldW, "Gain into the soft clipper (anti-aliased tanh)", pub);
    panelSlider("Warmth", tr.satBias, "%.2f", 0, fieldW, "Asymmetry: adds even harmonics", pub);
    panelSlider("Tone", tr.satTone, "%.0f Hz", ImGuiSliderFlags_Logarithmic, fieldW, "Low-pass after the clipper", pub);
    ImGui::EndGroup();
    ImGui::SameLine(0, 18.0f * zoom);
    ImGui::BeginGroup();
    panelSlider("Output", tr.satOutput, "%.1f dB", 0, fieldW, nullptr, pub);
    panelSlider("Mix", tr.satMix, "%.2f", 0, fieldW, "Parallel saturation", pub);
    bool a = tr.satAuto.get();
    if(ImGui::Checkbox("Auto gain", &a)) tr.satAuto.set(a);
    drawPublishPopup(tr.satAuto.getEscapedName());
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Quiet signals stay at the same level whatever the drive");
    ImGui::EndGroup();
}

void scMixerPro::drawEchoPanel(Track& tr) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float fieldW = 150.0f * zoom;
    auto pub = [this](const std::string& k) { drawPublishPopup(k); };
    ImGui::Dummy(ImVec2(0, 2.0f * zoom));
    ImGui::BeginGroup();
    {   // Delay: a note value at the node tempo (b) or seconds (s)
        const bool beats = tr.echoBeats.get();
        if(ImGui::Button(beats ? "b##echoUnit" : "s##echoUnit", ImVec2(18.0f * zoom, 0))) tr.echoBeats.set(!beats);
        drawPublishPopup(tr.echoBeats.getEscapedName());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Delay as a note value (b, follows the tempo) or in seconds (s); max 4 s");
        ImGui::SameLine(0, 2.0f * zoom);
        ImGui::SetNextItemWidth(fieldW - 20.0f * zoom);
        if(beats) {
            int k = nearestNote(tr.echoBeatVal.get());
            if(ImGui::SliderInt("Delay", &k, 0, kNoteCount - 1, kNotes[k].name, ImGuiSliderFlags_AlwaysClamp))
                tr.echoBeatVal.set(kNotes[k].beats);
            drawPublishPopup(tr.echoBeatVal.getEscapedName());
        } else {
            float v = tr.echoTime.get();
            if(ImGui::SliderFloat("Delay", &v, tr.echoTime.getMin(), tr.echoTime.getMax(), "%.3f s", ImGuiSliderFlags_Logarithmic))
                tr.echoTime.set(v);
            drawPublishPopup(tr.echoTime.getEscapedName());
        }
    }
    panelSlider("Feed", tr.echoFeed, "%.2f", 0, fieldW, "Feedback: how many repeats", pub);
    panelSlider("Mix", tr.echoMix, "%.2f", 0, fieldW, "Equal-power dry / echoes (returns: 1)", pub);
    ImGui::EndGroup();
    ImGui::SameLine(0, 18.0f * zoom);
    ImGui::BeginGroup();
    {
        static const std::vector<const char*> filterNames = {"LowPass", "HighPass", "BandPass", "PeakEQ"};
        auto filters = dropdowns.names(tr.echoFilter.getEscapedName());
        if(filters.empty()) filters = filterNames;
        int f = ofClamp(tr.echoFilter.get(), 0, (int)filters.size() - 1);
        ImGui::SetNextItemWidth(fieldW);
        if(ImGui::Combo("Filter", &f, filters.data(), (int)filters.size())) tr.echoFilter.set(f);
        drawPublishPopup(tr.echoFilter.getEscapedName());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("In the feedback loop: every repeat goes through it again");
    }
    panelSlider("Cutoff", tr.echoCutoff, "%.0f (note)", 0, fieldW, "Filter frequency as a MIDI note", pub);
    panelSlider("Resonance", tr.echoResonance, "%.2f", 0, fieldW, nullptr, pub);
    panelSlider("Ping Pong", tr.echoPingPong, "%.2f", 0, fieldW,
                "How much of each repeat comes from a partner channel (Mode): 1 = repeats alternate", pub);
    {
        static const std::vector<const char*> modeNames = {"Pairs", "Rotate", "Rotate Back", "Halves", "Mirror", "Spread"};
        auto modes = dropdowns.names(tr.echoPingPongMode.getEscapedName());
        if(modes.empty()) modes = modeNames;
        int m = ofClamp(tr.echoPingPongMode.get(), 0, (int)modes.size() - 1);
        ImGui::SetNextItemWidth(fieldW);
        if(ImGui::Combo("Mode", &m, modes.data(), (int)modes.size())) tr.echoPingPongMode.set(m);
        drawPublishPopup(tr.echoPingPongMode.getEscapedName());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip(
            "Which channel feeds each repeat\n"
            "Pairs: 1-2, 3-4, ...   Rotate: 1 -> 2 -> 3 -> ... -> 1   Rotate Back: the other way\n"
            "Halves: first half <-> second half   Mirror: outer <-> outer, inner <-> inner\n"
            "Spread: the mean of all the other channels\n"
            "Stereo: every mode alternates left / right");
    }
    ImGui::EndGroup();
}

// Master panel: HP / EQ / Maximizer / Limiter, the same on every server
void scMixerPro::drawMasterPanel(float w, float h) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float fieldW = 170.0f * zoom;
    auto pub = [this](const std::string& k) { drawPublishPopup(k); };
    if(!ImGui::BeginChild("##mixerProMaster", ImVec2(w, h), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::EndChild();
        return;
    }
    ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.9f, 1.0f), "MASTER");
    const char* tabNames[MST_COUNT] = {"HP##mtab", "EQ##mtab", "Maximizer##mtab", "Limiter##mtab"};
    ofParameter<bool>* sw[MST_COUNT] = {&mHp, &mEq, &mMax, &mLim};
    for(int i = 0; i < MST_COUNT; i++) {
        ImGui::SameLine(0, i == 0 ? 12.0f * zoom : 2.0f * zoom);
        pushButtonColours(masterTab == i ? ImVec4(0.32f, 0.32f, 0.38f, 1.0f) : ImVec4(0.15f, 0.15f, 0.18f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, sw[i]->get() ? ImVec4(0.55f, 0.92f, 0.6f, 1.0f) : ImVec4(0.75f, 0.75f, 0.78f, 1.0f));
        if(ImGui::SmallButton(tabNames[i])) masterTab = i;
        ImGui::PopStyleColor(4);
    }
    masterTab = ofClamp(masterTab, 0, MST_COUNT - 1);
    ImGui::SameLine(0, 14.0f * zoom);
    static const char* labels[MST_COUNT] = {"High-pass", "EQ", "Maximizer", "Limiter"};
    bool on = sw[masterTab]->get();
    if(ImGui::Checkbox(labels[masterTab], &on)) sw[masterTab]->set(on);
    drawPublishPopup(sw[masterTab]->getEscapedName());
    ImGui::SameLine(0, 12.0f * zoom);
    static const char* notes[MST_COUNT] = {
        "after the master level, on every server",
        "the same curve on every channel",
        "drive into a lookahead peak limiter (7 ms latency)",
        "brickwall safety limiter (6 ms latency)"
    };
    ImGui::TextDisabled("%s  -  right-click a control: value / publish", notes[masterTab]);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 22.0f * zoom);
    if(ImGui::SmallButton("x##mclose")) selectedEqTrack = -1;

    ImGui::Dummy(ImVec2(0, 2.0f * zoom));
    switch(masterTab) {
        case MST_HP: {
            panelSlider("Frequency", mHpFreq, "%.0f Hz", ImGuiSliderFlags_Logarithmic, fieldW, "Cutoff (-3 dB): rumble / DC protection", pub);
            bool steep = mHp24.get();
            if(ImGui::Checkbox("24 dB/oct", &steep)) mHp24.set(steep);
            drawPublishPopup(mHp24.getEscapedName());
            break;
        }
        case MST_EQ: {
            if(ImGui::SmallButton("Flat##meq")) for(int b = 0; b < scEQEditor::NUM_BANDS; b++) mEqGain[b].set(0.0f);
            ImGui::SameLine(0, 12.0f * zoom);
            ImGui::TextDisabled("drag: freq / gain, wheel: Q / slope, double-click: 0 dB, right-click: values / publish");
            if(mEqCurveDirty) {
                for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
                    mEqEditor.bands[b] = { mEqFreq[b].get(), mEqGain[b].get(), mEqShape[b].get() };
                float sr = 48000.0f;
                if(ofxSCServer* server = serverAt(0)) {
                    const float r = (float)serverManager::getSampleRateForServer(server);
                    if(r > 0.0f) sr = r;
                }
                mEqEditor.dbRange = 24.0f;
                mEqEditor.recompute(sr);
                mEqCurveDirty = false;
            }
            mEqEditor.gainLimit = 24.0f;
            mEqEditor.qMin = 0.1f;  mEqEditor.qMax = 20.0f;
            mEqEditor.slopeMin = 0.1f; mEqEditor.slopeMax = 4.0f;
            mEqEditor.bandMenu = [this](int b) {
                ImGui::TextUnformatted(scEQEditor::bandName(b));
                ImGui::Separator();
                drawPublishItems(mEqFreq[b].getEscapedName(), "Freq (Hz)", true);
                ImGui::Separator();
                drawPublishItems(mEqGain[b].getEscapedName(), "Gain (dB)", false);
                ImGui::Separator();
                drawPublishItems(mEqShape[b].getEscapedName(), scEQEditor::isShelf(b) ? "Slope" : "Q", false);
            };
            static scEQEditor::Colors colors = scEQEditor::defaultColors();
            const ImVec2 avail = ImGui::GetContentRegionAvail();
            if(mEqEditor.draw(std::max(120.0f * zoom, avail.x - 6.0f * zoom), std::max(60.0f * zoom, avail.y - 10.0f * zoom),
                              colors, true, nullptr, 0, "##mixerProMasterEqEditor")) {
                for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
                    mEqFreq[b].set(mEqEditor.bands[b].freqHz);
                    mEqGain[b].set(mEqEditor.bands[b].gainDb);
                    mEqShape[b].set(mEqEditor.bands[b].shape);
                }
            }
            break;
        }
        case MST_MAX: {
            ImGui::BeginGroup();
            panelSlider("Drive", mMaxDrive, "%.1f dB", 0, fieldW, "Gain into the limiter: louder, more limiting", pub);
            panelSlider("Ceiling", mMaxCeiling, "%.1f dB", 0, fieldW, "Output peak level", pub);
            ImGui::EndGroup();
            ImGui::SameLine(0, 18.0f * zoom);
            ImGui::BeginGroup();
            panelSlider("Character", mMaxCharacter, "%.1f", 0, fieldW, "Knee and release: 0 tight and fast, 10 soft and slow", pub);
            bool isp = mMaxIsp.get();
            if(ImGui::Checkbox("True peak (ISP)", &isp)) mMaxIsp.set(isp);
            drawPublishPopup(mMaxIsp.getEscapedName());
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Detects inter-sample peaks with 4x oversampling");
            ImGui::EndGroup();
            break;
        }
        default:
            panelSlider("Ceiling", mLimCeiling, "%.1f dB", 0, fieldW, "No peak above this level", pub);
            break;
    }
    ImGui::EndChild();
}
