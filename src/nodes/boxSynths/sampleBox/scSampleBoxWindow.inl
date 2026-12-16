//
//  scSampleBoxWindow.inl
//  ofxOceanodeSuperCollider
//
//  scSampleBox: the editor window (pad list, waveform, sound, mixer, effects).
//  Part of scSampleBox.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scSampleBox::drawPublishMenu(const std::string& key) {
    if(!ImGui::BeginPopupContextItem(("##sampleBoxPublish" + key).c_str())) return;
    ImGui::TextDisabled("%s", key.c_str());
    ImGui::Separator();
    // the value, typed (vectors: a, b, c)
    if(Control* c = findControl(key); c && c->save && c->load)
        scTyped::field(key, c->save, [&](const std::string& t){ c->load(ofTrim(t)); }, false);
    if(getParameterGroup().contains(key) && !published.count(key)) ImGui::TextDisabled("Always on the node");
    else if(timeline.isHidden(key)) { if(ImGui::MenuItem("Publish to Node GUI")) timeline.reveal(key); }
    else if(published.count(key)) {
        if(isConnected(key)) ImGui::TextDisabled("Disconnect it to unpublish");
        else if(ImGui::MenuItem("Unpublish from Node")) timeline.unpublish(key);
    } else if(ImGui::MenuItem("Publish to Node GUI")) publish(key);
    timeline.menuItems(key);
    // Modulate with: the modulation of the pad the control belongs to (the
    // selected pad's for the node's own)
    if(Control* c = findControl(key); c && c->pad >= 0 && c->pad < (int)pads.size()) pads[c->pad]->mod.modulateMenu(key);
    else if(!pads.empty()) pads[std::clamp(selected, 0, (int)pads.size() - 1)]->mod.modulateMenu(key);
    ImGui::EndPopup();
}
void scSampleBox::drawPublishedUnderline(const std::string& key) const {
    timeline.mark(key);
    if(!published.count(key) || timeline.isHidden(key)) return;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y - 1.0f), ImVec2(b.x, b.y - 1.0f),
                                        ImGui::GetColorU32(ImGuiCol_Text), 1.0f);
}

// ════════════════════════════════════════════════════════════════════════════
// Window widgets (GrainBox's: label column | slider, filled section headers)
// ════════════════════════════════════════════════════════════════════════════

void scSampleBox::slider(ofParameter<float>& p, const char* label, float w, const char* fmt, bool logarithmic) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    drawPublishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(40.0f * z, w - labelW * z));
    float v = p.get();
    if(ImGui::SliderFloat("##v", &v, p.getMin(), p.getMax(), fmt,
                          logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None)) p.set(v);
    // The pad that owns the control, as in the control's menu.
    if(Control* c = findControl(key); c && c->pad >= 0 && c->pad < (int)pads.size())
        pads[c->pad]->mod.drawOverlay(key, v, p.getMin(), p.getMax(), logarithmic);
    else if(!pads.empty())
        pads[std::clamp(selected, 0, (int)pads.size() - 1)]->mod.drawOverlay(key, v, p.getMin(), p.getMax(), logarithmic);
    drawPublishMenu(key);
    ImGui::PopID();
}

void scSampleBox::sliderInt(ofParameter<int>& p, const char* label, float w, const char* fmt) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    drawPublishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(40.0f * z, w - labelW * z));
    int v = p.get();
    if(ImGui::SliderInt("##v", &v, p.getMin(), p.getMax(), fmt)) p.set(v);
    drawPublishMenu(key);
    ImGui::PopID();
}

void scSampleBox::combo(ofParameter<int>& p, const char* label, float w, const std::vector<std::string>& items) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    drawPublishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(40.0f * z, w - labelW * z));
    {   // the names as drawn (Channel: with its sources) to a published dropdown
        const auto it = published.find(key);
        dropdowns.set(key, items, it == published.end() ? nullptr : it->second);
    }
    if(items.empty()) { ImGui::PopID(); return; }
    const int v = std::max(0, std::min((int)items.size() - 1, p.get()));
    if(ImGui::BeginCombo("##v", items[v].c_str())) {
        for(int i = 0; i < (int)items.size(); i++) if(ImGui::Selectable(items[i].c_str(), i == v)) p.set(i);
        ImGui::EndCombo();
    }
    drawPublishMenu(key);
    ImGui::PopID();
}

void scSampleBox::toggle(ofParameter<bool>& p, const char* label) {
    bool v = p.get();
    ImGui::PushID(p.getEscapedName().c_str());
    if(ImGui::Checkbox(label, &v)) p.set(v);
    drawPublishedUnderline(p.getEscapedName());
    drawPublishMenu(p.getEscapedName());
    ImGui::PopID();
}

void scSampleBox::sectionHeader(const char* title, float w, ofParameter<bool>* on) {
    const float z = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 cur = ImGui::GetCursorScreenPos();
    const float padV = 3.0f * z, padH = 6.0f * z;
    const float bh = ImGui::GetFrameHeight() + 2.0f * padV;
    dl->AddRectFilled(cur, ImVec2(cur.x + w, cur.y + bh), pal::header, 3.0f * z);
    dl->AddLine(ImVec2(cur.x, cur.y + bh), ImVec2(cur.x + w, cur.y + bh), pal::accentCol(120), 1.0f * z);
    ImGui::SetCursorScreenPos(ImVec2(cur.x + padH, cur.y + padV));
    if(on) {
        bool v = on->get();
        ImGui::PushID(title);
        if(ImGui::Checkbox("##on", &v)) on->set(v);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s on / off (off: no CPU)", title);
        drawPublishMenu(on->getEscapedName());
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

void scSampleBox::beginColumn(const char* id) {
    ImGui::PushID(id);
    ImGui::BeginGroup();
}
void scSampleBox::endColumn(bool last) {
    ImGui::EndGroup();
    ImGui::PopID();
    if(!last) ImGui::SameLine(0, 12.0f * ofxOceanodeShared::getZoomLevel());
}

// ════════════════════════════════════════════════════════════════════════════
// Window
// ════════════════════════════════════════════════════════════════════════════

void scSampleBox::draw(ofEventArgs&) {
    if(showWindow.get()) drawWindow();
    else { browser.stopPreview(); windowHovered = false; }
    // structural changes once the frame is drawn
    if(pendingMoveFrom >= 0) { movePad(pendingMoveFrom, pendingMoveTo); pendingMoveFrom = pendingMoveTo = -1; }
    if(pendingDuplicate >= 0) { duplicatePad(pendingDuplicate); pendingDuplicate = -1; }
    if(pendingRemove >= 0) { removePad(pendingRemove); pendingRemove = -1; }
    if(!pendingDropFile.empty() && !pads.empty()) {
        const int k = hoveredPad >= 0 && hoveredPad < (int)pads.size() ? hoveredPad : selected;
        loadSample(*pads[std::clamp(k, 0, (int)pads.size() - 1)], pendingDropFile);
        pendingDropFile.clear();
    }
    keyboardPiano.finishFrame();
}

void scSampleBox::drawWindow() {
    const float z = ofxOceanodeShared::getZoomLevel();
    ImGui::SetNextWindowSize(ImVec2(1120 * z, 760 * z), ImGuiCond_FirstUseEver);
    bool open = showWindow.get();
    const std::string title = getWindowId();
    scBoxWindowOnTop();
    if(!ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        windowHovered = false;
        browser.stopPreview();
        ImGui::End();
        if(!open) showWindow = false;
        return;
    }
    if(!open) { showWindow = false; windowHovered = false; browser.stopPreview(); ImGui::End(); return; }
    if(pads.empty()) { browser.stopPreview(); ImGui::End(); return; }
    keyboardPiano.beginContent(pitch, trigger, 1, padChannel(*pads[std::clamp(selected, 0, (int)pads.size() - 1)]));
    windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows |
                                           ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    hoveredPad = -1;
    const float totalW = ImGui::GetContentRegionAvail().x;
    const float totalH = ImGui::GetContentRegionAvail().y;
    if(totalW < 200.0f * z || totalH < 80.0f * z || pads.empty()) { browser.stopPreview(); scKeyboardPiano::endContent(); ImGui::End(); return; }
    selected = std::clamp(selected, 0, (int)pads.size() - 1);
    // a source just made from another pad's control (the Mixer's strips): that pad, so its editor shows
    for(size_t i = 0; i < pads.size(); i++) if(pads[i]->mod.jumpPending()) { selected = (int)i; break; }
    Pad& p = *pads[selected];

    // ── Left: the pads, the browser below; the splitter ─────────────────────
    const float dragW = 5.0f * z;
    const float bw = std::min(browserWidth * z, totalW * 0.45f);
    ImGui::BeginChild("##sbLeft", ImVec2(bw, totalH), false);
    const float rowH = ImGui::GetFrameHeight() + 6.0f * z;
    const float listH = std::clamp(pads.size() * rowH + ImGui::GetFrameHeightWithSpacing() * 2.0f + 12.0f * z,
                                   120.0f * z, totalH * 0.6f);
    drawPadList(bw, listH);
    const float browserH = std::max(60.0f * z, ImGui::GetContentRegionAvail().y);
    ImGui::BeginChild("##sbBrowser", ImVec2(bw, browserH), false);
    browser.draw(bw, browserH);
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    scSampleBrowser::drawSplitter("##sbSplit", browserWidth, dragW, totalH,
        140.0f, std::max(140.0f, totalW * 0.45f / z), 1.0f / z);
    ImGui::SameLine(0, 0);

    // ── Right: the selected pad (header, waveform, transport), then the tabs ─
    ImGui::BeginChild("##sbRight", ImVec2(0, totalH), false);
    const float rightW = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize - 4.0f * z;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.0f * z);
    ImGui::BeginGroup();
    const float w = rightW - 6.0f * z;
    // snapshots, named presets, morph (scSnapshots), then the pad
    snaps.drawBar(w);
    drawHeader(p, w);
    drawWaveform(p, w);
    drawTransport(p, w);
    ImGui::Spacing();
    if(ImGui::BeginTabBar("##sbTabs")) {
        if(ImGui::BeginTabItem("Sound")) { ImGui::Spacing(); drawSoundTab(p, w); ImGui::EndTabItem(); }
        if(ImGui::BeginTabItem("Envelopes", nullptr, p.mod.jumpFlags(scModulation::JumpEnvelopes))) { ImGui::Spacing(); p.mod.drawEnvelopes(w); ImGui::EndTabItem(); }
        if(ImGui::BeginTabItem("LFOs", nullptr, p.mod.jumpFlags(scModulation::JumpLfos))) { ImGui::Spacing(); p.mod.drawLfos(w); ImGui::EndTabItem(); }
        if(ImGui::BeginTabItem("Routing")) { ImGui::Spacing(); p.mod.drawRouting(w); ImGui::EndTabItem(); }
        if(ImGui::BeginTabItem("Mixer")) { ImGui::Spacing(); drawMixerTab(w); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::EndGroup();
    ImGui::EndChild();
    scKeyboardPiano::endContent(); ImGui::End();
}

void scSampleBox::drawPadList(float w, float h) {
    const float z = ofxOceanodeShared::getZoomLevel();
    ImGui::BeginChild("##sbPads", ImVec2(w, h), true);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rowH = ImGui::GetFrameHeight() + 6.0f * z;
    const float innerW = ImGui::GetContentRegionAvail().x;
    for(int k = 0; k < (int)pads.size(); k++) {
        Pad& p = *pads[k];
        ImGui::PushID(k);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const bool isSel = k == selected;
        if(ImGui::Selectable("##row", isSel, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick,
                             ImVec2(innerW, rowH))) {
            selected = k;
            if(ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                renaming = k;
                std::snprintf(renameBuf, sizeof(renameBuf), "%s", p.name.c_str());
            }
        }
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) hoveredPad = k;
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::GetDragDropPayload())
            ImGui::SetTooltip("Click: edit   Double-click: rename   Drag: move it   Right-click: more\n"
                              "Drop a sample here (browser or Finder) to load it into this pad");
        if(ImGui::BeginDragDropSource()) {
            const PadDrag d{this, k};
            ImGui::SetDragDropPayload("SampleBoxPad", &d, sizeof(d));
            ImGui::Text("Move %s", padLabel(p).c_str());
            ImGui::EndDragDropSource();
        }
        if(ImGui::BeginDragDropTarget()) {
            if(const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("SampleBoxPad")) {
                const PadDrag d = *(const PadDrag*)pl->Data;
                if(d.node == this && d.pad != k) { pendingMoveFrom = d.pad; pendingMoveTo = k; }
            }
            ImGui::EndDragDropTarget();
        }
        std::string dropped;
        if(browser.acceptDropOnLastItem(dropped)) { loadSample(p, dropped); selected = k; }
        if(ImGui::BeginPopupContextItem("##padMenu")) {
            ImGui::TextDisabled("%s", padLabel(p).c_str());
            ImGui::Separator();
            if(ImGui::MenuItem("Rename")) { renaming = k; std::snprintf(renameBuf, sizeof(renameBuf), "%s", p.name.c_str()); }
            const std::string source = channelSource(padChannel(p));
            if(!source.empty() && ImGui::MenuItem(("Name it \"" + source + "\"").c_str())) p.name = source;
            if(ImGui::MenuItem("Duplicate", nullptr, false, (int)pads.size() < MaxPads)) pendingDuplicate = k;
            if(ImGui::MenuItem("Delete", nullptr, false, pads.size() > 1)) pendingRemove = k;
            ImGui::EndPopup();
        }

        // the row: colour, number and name, what plays it; Play, M, S on the right
        const float cy = a.y + rowH * 0.5f;
        dl->AddRectFilled(ImVec2(a.x + 2 * z, a.y + 4 * z), ImVec2(a.x + 6 * z, a.y + rowH - 4 * z),
                          pal::padCol(k, p.mute.get() ? 80 : 255));
        const float btn = ImGui::GetFrameHeight();
        const float buttonsW = 3 * btn + 6 * z;
        const float textX = a.x + 12 * z, textR = a.x + innerW - buttonsW - 6 * z;
        const int ch = padChannel(p);
        const std::string source = channelSource(ch);
        std::string chText = "ch " + ofToString(ch + 1) + (source.empty() ? "" : " " + source);
        if(renaming == k) {
            ImGui::SetCursorScreenPos(ImVec2(textX, cy - ImGui::GetFrameHeight() * 0.5f));
            ImGui::SetNextItemWidth(std::max(40.0f * z, textR - textX));
            if(ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
            const bool enter = ImGui::InputText("##rename", renameBuf, sizeof(renameBuf),
                                                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            if(enter || ImGui::IsItemDeactivated()) { if(renameBuf[0]) p.name = renameBuf; renaming = -1; }
        } else {
            dl->PushClipRect(ImVec2(textX, a.y), ImVec2(textR, a.y + rowH), true);
            const std::string label = padLabel(p);
            const float ty = cy - ImGui::GetTextLineHeight() * 0.5f;
            dl->AddText(ImVec2(textX, ty), p.mute.get() ? pal::textDim : pal::headerText, label.c_str());
            const float lw = ImGui::CalcTextSize(label.c_str()).x;
            const float cw = ImGui::CalcTextSize(chText.c_str()).x;
            dl->AddText(ImVec2(std::max(textX + lw + 8 * z, textR - cw), ty), pal::textDim, chText.c_str());
            dl->PopClipRect();
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x + innerW - buttonsW, cy - btn * 0.5f));
        ImGui::Button("##play", ImVec2(btn, btn));
        {
            const ImVec2 b0 = ImGui::GetItemRectMin(), b1 = ImGui::GetItemRectMax();
            const float s = (b1.y - b0.y) * 0.28f;
            const ImVec2 c((b0.x + b1.x) * 0.5f, (b0.y + b1.y) * 0.5f);
            dl->AddTriangleFilled(ImVec2(c.x - s * 0.7f, c.y - s), ImVec2(c.x - s * 0.7f, c.y + s), ImVec2(c.x + s, c.y),
                                  pal::headerText);
        }
        if(ImGui::IsItemActivated()) {
            fire(p);
            if(p.gateMode.get()) { p.auditionHeld = true; for(auto& [srv, sc] : p.sc) if(sc.engine) sc.engine->set("gate", 1.0f); }
        }
        if(ImGui::IsItemDeactivated() && p.auditionHeld) { p.auditionHeld = false; sendChannelInputs(p); }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Play this pad");
        ImGui::SameLine(0, 3 * z);
        auto flag = [&](ofParameter<bool>& f, const char* text, ImU32 on) {
            const bool lit = f.get();   // the colour pushed must be the one popped, whatever the click does
            if(lit) ImGui::PushStyleColor(ImGuiCol_Button, on);
            if(ImGui::Button(text, ImVec2(btn, btn))) f = !f.get();
            if(lit) ImGui::PopStyleColor();
            drawPublishMenu(f.getEscapedName());
        };
        flag(p.mute, "M", IM_COL32(190, 90, 70, 255));
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Mute");
        ImGui::SameLine(0, 3 * z);
        flag(p.solo, "S", IM_COL32(200, 170, 60, 255));
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Solo");
        ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + rowH));
        ImGui::Dummy(ImVec2(innerW, 0));
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled((int)pads.size() >= MaxPads);
    if(ImGui::Button("+ Add pad")) { if(Pad* np = addPad()) selected = np->index; }
    ImGui::EndDisabled();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("A new pad: its own sample, sound and mixer channel; it plays the next channel");
    // the input knows what plays each channel: name the pads after it
    bool anySource = false;
    for(auto& q : pads) if(!channelSource(padChannel(*q)).empty()) anySource = true;
    if(anySource) {
        ImGui::SameLine();
        if(ImGui::Button("Name from input"))
            for(auto& q : pads) { const std::string s = channelSource(padChannel(*q)); if(!s.empty()) q->name = s; }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each pad takes the name of what plays its channel (a MetroBox lane...)");
    }
    ImGui::EndChild();
}

// Name, file and format, Load...; the node's Gain on the right
void scSampleBox::drawHeader(Pad& p, float w) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const float x0 = ImGui::GetCursorPosX();
    ImGui::PushStyleColor(ImGuiCol_Text, pal::padCol(p.index, 255));
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%d", p.index + 1);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    char nameBuf[64];
    std::snprintf(nameBuf, sizeof(nameBuf), "%s", p.name.c_str());
    ImGui::SetNextItemWidth(130.0f * z);
    if(ImGui::InputText("##padName", nameBuf, sizeof(nameBuf))) p.name = nameBuf;
    ImGui::SameLine();
    if(ImGui::Button("Load...")) pendingLoadDialog = true;
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Open an audio file (WAV, AIFF, FLAC, MP3, M4A, CAF...) for this pad.\n"
                                                 "Or drop one from the browser or the Finder on the waveform or a pad.");
    ImGui::SameLine(0, 10.0f * z);
    ImGui::AlignTextToFramePadding();
    const Sample& s = *p.sample;
    if(!s.decodingPath.empty() || !s.pendingFile.empty()) {
        const std::string& f = s.decodingPath.empty() ? s.pendingFile : s.decodingPath;
        ImGui::TextColored(ImColor(pal::textDim), "Loading %s...", std::filesystem::path(f).filename().string().c_str());
    } else if(s.path.empty()) {
        ImGui::TextColored(ImColor(pal::textDim), "No sample loaded");
    } else {
        ImGui::TextUnformatted(std::filesystem::path(s.path).filename().string().c_str());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.path.c_str());
        ImGui::SameLine(0, 10.0f * z);
        ImGui::TextColored(ImColor(pal::textDim), "%s  |  %s  |  %.1f kHz", formatTime(s.seconds).c_str(),
                           s.channels == 1 ? "mono" : "stereo", s.rate / 1000.0f);
    }
    const float gainW = 210.0f * z;
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), x0 + w - gainW));
    const float keep = labelW;
    labelW = 38.0f;
    slider(gain, "Gain", gainW, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Every pad's level (the Out mix and the Pad outputs)");
    labelW = keep;
    if(!s.error.empty()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", s.error.c_str());
}

void scSampleBox::drawWaveform(Pad& p, float w) {
    const float z = ofxOceanodeShared::getZoomLevel();
    if(waveformHeight <= 0.0f) waveformHeight = 170.0f * z;
    const float h = waveformHeight;
    Sample& smp = *p.sample;
    const int bins = (int)smp.peaks.size();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    // Sample Gain's knob sits on the waveform's low right corner: the mouse is its there
    const float knobR = 9.0f * z, knobBox = 2.0f * knobR + 8.0f * z;
    const ImVec2 knobMin(a.x + w - knobBox - 2.0f * z, a.y + h - knobBox - 2.0f * z);
    const bool hasKnob = !smp.peaks.empty() && w > 4.0f * knobBox && h > 2.0f * knobBox;
    const bool overKnob = hasKnob && ImGui::IsMouseHoveringRect(knobMin, ImVec2(knobMin.x + knobBox, knobMin.y + knobBox));
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##sbWave", ImVec2(std::max(1.0f, w), std::max(1.0f, h)));
    const bool hovered = ImGui::IsItemHovered() && !overKnob, active = ImGui::IsItemActive();
    if(hovered && !smp.peaks.empty()) {      // the wheel zooms here, it does not scroll the window
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelX);
    }
    const ImVec2 b(a.x + w, a.y + h);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(a, b, true);
    dl->AddRectFilled(a, b, pal::canvas);
    const float midY = a.y + h * 0.5f;
    const float in = p.inPoint.get(), out = p.outPoint.get();
    // the part of the file shown (the zoom): everything is placed through toX
    const float vs = smp.viewStart, ve = std::max(smp.viewStart + 1e-7f, smp.viewEnd), span = ve - vs;
    const bool zoomed = span < 0.9999f;
    auto toX = [&](float u) { return a.x + w * (u - vs) / span; };
    const float xi = toX(in), xo = toX(out);
    const float seconds = smp.seconds;
    // the closest zoom: 4 pixels per bin of the fine table
    const float minSpan = smp.frames > 0
        ? ofClamp(w * 0.25f * smp.fineFrames / (float)smp.frames, 1e-6f, 1.0f) : 1.0f;
    auto setView = [&](float start, float newSpan) {
        newSpan = ofClamp(newSpan, minSpan, 1.0f);
        smp.viewStart = ofClamp(start, 0.0f, 1.0f - newSpan);
        smp.viewEnd = smp.viewStart + newSpan;
    };

    if(smp.peaks.empty()) {
        const char* msg = "Drop a sample here (browser or Finder), double-click one in the browser, or Load...";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(a.x + (w - ts.x) * 0.5f, midY - ts.y * 0.5f), pal::textDim, msg);
    } else {
        // time grid, a line at every step that leaves room for its label
        static const float steps[] = {0.001f, 0.002f, 0.005f, 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.5f,
                                      1, 2, 5, 10, 15, 30, 60, 120, 300};
        float step = steps[0];
        const float shown = seconds * span;
        for(float s : steps) { step = s; if(shown > 0 && w * s / shown >= 70.0f * z) break; }
        if(seconds > 0) {
            for(int64_t k = std::max<int64_t>(1, (int64_t)std::ceil(vs * seconds / step)); ; ++k) {
                const float t = (float)(k * (double)step);
                if(t >= seconds || t > ve * seconds) break;
                const float x = toX(t / seconds);
                dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), pal::grid);
                char label[24];
                const int dec = step < 0.01f ? 3 : 2;
                if(step < 1.0f && t >= 60.0f)
                    std::snprintf(label, sizeof(label), "%d:%0*.*f", (int)(t / 60.0f), dec + 3, dec, std::fmod(t, 60.0f));
                else if(step < 1.0f) std::snprintf(label, sizeof(label), "%.*f", dec, t);
                else if(t < 60.0f) std::snprintf(label, sizeof(label), "%.0f s", t);
                else std::snprintf(label, sizeof(label), "%d:%02d", (int)t / 60, (int)t % 60);
                dl->AddText(ImVec2(x + 3.0f * z, b.y - ImGui::GetTextLineHeight() - 2.0f * z), pal::textDim, label);
            }
        }
        dl->AddLine(ImVec2(a.x, midY), ImVec2(b.x, midY), pal::gridStrong);
        // the wave, bright inside the region: the peaks while a pixel covers
        // a few of their bins, the fine table (lowest / highest sample) closer
        const int pixels = std::max(1, (int)w);
        const int fineBins = (int)smp.fineMin.size();
        // drawn at Sample Gain: what the pad plays (held at the canvas' edges)
        const float waveGain = std::max(0.0f, p.sampleGain.get()), full = h * 0.46f, most = h * 0.5f;
        const bool fine = fineBins > 0 && smp.frames > 0 && span * bins < 2.0f * pixels;
        float prevLo = 0.0f, prevHi = 0.0f;
        bool havePrev = false;
        for(int i = 0; i < pixels; ++i) {
            const double u0 = vs + (double)span * i / pixels, u1 = vs + (double)span * (i + 1) / pixels;
            const float x = a.x + i + 0.5f;
            const bool inside = x >= xi && x <= xo;
            if(!fine) {
                const int b0 = std::max(0, (int)(u0 * bins));
                const int b1 = std::max(b0 + 1, (int)(u1 * bins));
                float peak = 0;
                for(int k = b0; k < b1 && k < bins; ++k) peak = std::max(peak, smp.peaks[k]);
                if(peak <= 0.0f) continue;
                const float dy = std::max(0.5f, std::min(most, peak * waveGain * full));
                dl->AddLine(ImVec2(x, midY - dy), ImVec2(x, midY + dy), pal::padCol(p.index, inside ? 190 : 50));
                continue;
            }
            const int k0 = std::max(0, std::min(fineBins - 1, (int)(u0 * smp.frames / smp.fineFrames)));
            const int k1 = std::min(fineBins, std::max(k0 + 1, (int)std::ceil(u1 * smp.frames / smp.fineFrames)));
            float lo = 1.0f, hi = -1.0f;
            for(int k = k0; k < k1; ++k) { lo = std::min(lo, smp.fineMin[k]); hi = std::max(hi, smp.fineMax[k]); }
            // joined to the pixel before, so the wave stays one line
            float dlo = lo, dhi = hi;
            if(havePrev) { dlo = std::min(dlo, prevHi); dhi = std::max(dhi, prevLo); }
            prevLo = lo; prevHi = hi; havePrev = true;
            float y0 = midY - ofClamp(dhi * waveGain * full, -most, most), y1 = midY - ofClamp(dlo * waveGain * full, -most, most);
            if(y1 - y0 < 1.0f) { const float c = (y0 + y1) * 0.5f; y0 = c - 0.5f; y1 = c + 0.5f; }
            dl->AddLine(ImVec2(x, y0), ImVec2(x, y1), pal::padCol(p.index, inside ? 210 : 60));
        }
        dl->AddRectFilled(a, ImVec2(xi, b.y), pal::outside);
        dl->AddRectFilled(ImVec2(xo, a.y), b, pal::outside);
        // Fit: the beats over the region (bars stronger)
        if(p.fitBeats.get() >= 1.0f && p.fitBeats.get() <= 128.0f) {
            const int beats = (int)std::lround(p.fitBeats.get());
            const int bpb = std::max(1, (int)std::lround(beatsPerBar()));
            for(int k = 1; k < beats; k++) {
                const float x = xi + (xo - xi) * k / p.fitBeats.get();
                dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), k % bpb == 0 ? pal::padCol(p.index, 150) : pal::padCol(p.index, 60), 1.0f * z);
            }
        }
        // the loop's crossfade (the seam's end of the region)
        if(p.loop.get() && p.loopCrossfade.get() > 0.0f) {
            const bool rev = p.reverse.get();
            const float xf = (xo - xi) * p.loopCrossfade.get() * 0.01f;
            const float x0 = rev ? xi : xo - xf, x1 = rev ? xi + xf : xo;
            const ImU32 c0 = rev ? pal::accentCol(60) : pal::accentCol(0), c1 = rev ? pal::accentCol(0) : pal::accentCol(60);
            dl->AddRectFilledMultiColor(ImVec2(x0, a.y), ImVec2(x1, b.y), c0, c1, c1, c0);
        }
        // In / Out: lines, flags and times (the times stay in sight when
        // their line is scrolled away)
        const float flag = 7.0f * z;
        dl->AddLine(ImVec2(xi, a.y), ImVec2(xi, b.y), pal::handle, 2.0f * z);
        dl->AddLine(ImVec2(xo, a.y), ImVec2(xo, b.y), pal::handle, 2.0f * z);
        dl->AddTriangleFilled(ImVec2(xi, a.y), ImVec2(xi + flag, a.y), ImVec2(xi, a.y + flag), pal::handle);
        dl->AddTriangleFilled(ImVec2(xo, a.y), ImVec2(xo - flag, a.y), ImVec2(xo, a.y + flag), pal::handle);
        const std::string ti = "In " + formatTime(in * seconds);
        const std::string to = "Out " + formatTime(out * seconds);
        const float tiw = ImGui::CalcTextSize(ti.c_str()).x, tow = ImGui::CalcTextSize(to.c_str()).x;
        const float pad = flag + 3.0f * z;
        const float tix = ofClamp(xi + pad, a.x + 3.0f * z, std::max(a.x + 3.0f * z, b.x - tiw - 3.0f * z));
        const float tox = ofClamp(xo - pad - tow, a.x + 3.0f * z, std::max(a.x + 3.0f * z, b.x - tow - 3.0f * z));
        const bool collide = tox < tix + tiw + 12.0f * z && tix < tox + tow + 12.0f * z;
        dl->AddText(ImVec2(tix, a.y + 2.0f * z), pal::headerText, ti.c_str());
        dl->AddText(ImVec2(tox, a.y + 2.0f * z + (collide ? ImGui::GetTextLineHeight() : 0.0f)), pal::headerText, to.c_str());
        // a playhead per sounding voice
        for(int v = 0; v < (int)p.playheads.size() && v < std::min(p.voices.get(), MaxVoices); ++v) {
            if(p.playheads[v] < 0.0f) continue;
            const float x = toX(ofClamp(p.playheads[v], 0.0f, 1.0f));
            dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), pal::voiceCol(v, 235), 1.5f * z);
            dl->AddCircleFilled(ImVec2(x, b.y - 4.0f * z), 3.0f * z, pal::voiceCol(v, 235));
        }
        if(zoomed) {
            char zl[24];
            std::snprintf(zl, sizeof(zl), "Zoom %.0fx", 1.0f / span);
            const ImVec2 ts = ImGui::CalcTextSize(zl);
            dl->AddText(ImVec2(b.x - ts.x - 5.0f * z, std::min(b.y - 2.0f * ImGui::GetTextLineHeight() - 4.0f * z, knobMin.y - ImGui::GetTextLineHeight() - 2.0f * z)), pal::textDim, zl);
        }
    }
    const bool dragging = browser.isDraggingFile() && hovered;
    dl->AddRect(a, b, dragging ? pal::accentCol(255) : pal::border, 0, 0, dragging ? 2.0f * z : 1.0f);
    dl->PopClipRect();
    if(hovered) hoveredPad = p.index;

    // ── Mouse: drag In / Out (near a line) or the whole region (inside it);
    //    a click outside moves the nearest edge there; the wheel zooms ──────
    bool openMenu = false;
    if(!smp.peaks.empty()) {
        const ImGuiIO& io = ImGui::GetIO();
        const float mouseX = ImGui::GetMousePos().x;
        // a drag past the side scrolls the view along
        if(active && regionDrag >= 0 && zoomed && (mouseX < a.x || mouseX > b.x)) {
            const float over = mouseX < a.x ? mouseX - a.x : mouseX - b.x;
            setView(vs + over / w * span * std::min(1.0f, io.DeltaTime * 8.0f), span);
        }
        const float mx = ofClamp(smp.viewStart + ofClamp((mouseX - a.x) / w, 0.0f, 1.0f) * span, 0.0f, 1.0f);
        const float grab = 7.0f * z;
        const bool nearIn = std::abs(mouseX - xi) <= grab, nearOut = std::abs(mouseX - xo) <= grab;
        if(hovered && !active) {
            if(nearIn || nearOut) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            else if(mx > in && mx < out) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("%s\nDrag In / Out, or the region to move it\n"
                              "Wheel: zoom  |  Shift + wheel: scroll  |  Right-click: zoom menu%s",
                              formatTime(mx * seconds).c_str(), zoomed ? "" : "\nDouble-click: the whole file");
        }
        if(ImGui::IsItemActivated() && !overKnob) {
            if(nearIn || nearOut) regionDrag = (nearIn && nearOut) ? (mx < in ? 0 : 1) : nearIn ? 0 : 1;
            else if(mx > in && mx < out) { regionDrag = 2; regionDragOffset = mx - in; }
            else regionDrag = std::abs(mx - in) < std::abs(mx - out) ? 0 : 1;
        }
        if(active && regionDrag >= 0) {
            // the shortest region: 5 ms of a long file
            const float eps = seconds > 0.0f ? std::min(0.0005f, 0.005f / seconds) : 0.0005f;
            if(regionDrag == 0) p.inPoint = std::min(mx, p.outPoint.get() - eps);
            else if(regionDrag == 1) p.outPoint = std::max(mx, p.inPoint.get() + eps);
            else {
                const float len = p.outPoint.get() - p.inPoint.get();
                const float start = ofClamp(mx - regionDragOffset, 0.0f, 1.0f - len);
                p.inPoint = start;
                p.outPoint = start + len;
            }
        }
        if(ImGui::IsItemDeactivated()) regionDrag = -1;
        // zoomed in, a double-click is too easy while lining an edge up: the menu has it
        if(hovered && !zoomed && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { p.inPoint = 0.0f; p.outPoint = 1.0f; }
        // Wheel: zoom around the mouse; horizontal wheel / shift: scroll (SlicerBox's)
        if(hovered) {
            float scroll = io.MouseWheelH;
            if(io.KeyShift) scroll += io.MouseWheel;
            else if(io.MouseWheel != 0.0f) {
                const float curSpan = smp.viewEnd - smp.viewStart;
                const float newSpan = ofClamp(curSpan * std::pow(0.85f, io.MouseWheel), minSpan, 1.0f);
                setView(mx - (mx - smp.viewStart) * newSpan / curSpan, newSpan);
            }
            if(scroll != 0.0f) {
                const float curSpan = smp.viewEnd - smp.viewStart;
                setView(smp.viewStart - scroll * curSpan * 0.05f, curSpan);
            }
            if(ImGui::IsMouseClicked(ImGuiMouseButton_Right)) openMenu = true;
        }
    }
    std::string dropped;
    if(browser.acceptDropOnLastItem(dropped)) loadSample(p, dropped);

    if(openMenu) ImGui::OpenPopup("##sbWaveMenu");
    if(ImGui::BeginPopup("##sbWaveMenu")) {
        // around a point: about a tenth of a second each side
        const float close = seconds > 0.0f ? std::min(1.0f, 0.2f / seconds) : 1.0f;
        if(ImGui::MenuItem("Zoom to fit", nullptr, false, zoomed)) setView(0.0f, 1.0f);
        if(ImGui::MenuItem("Zoom to region")) {
            const float len = std::max(minSpan, (out - in) * 1.1f);
            setView((in + out) * 0.5f - len * 0.5f, len);
        }
        if(ImGui::MenuItem("Zoom on In")) setView(in - close * 0.5f, close);
        if(ImGui::MenuItem("Zoom on Out")) setView(out - close * 0.5f, close);
        ImGui::Separator();
        if(ImGui::MenuItem("Region: the whole file")) { p.inPoint = 0.0f; p.outPoint = 1.0f; }
        ImGui::EndPopup();
    }

    // ── Sample Gain: the knob on the low right corner (after everything that
    //    asks about the waveform's own item) ─────────────────────────────────
    if(hasKnob) {
        const ImVec2 after = ImGui::GetCursorScreenPos();
        const std::string key = p.sampleGain.getEscapedName();
        const float maxGain = p.sampleGain.getMax(), floorDb = -60.0f;
        auto toDb = [&](float g) { return g > 0.001f ? 20.0f * std::log10(g) : floorDb; };
        ImGui::PushID(key.c_str());
        ImGui::SetCursorScreenPos(knobMin);
        ImGui::InvisibleButton("##sbGainKnob", ImVec2(knobBox, knobBox));
        const bool kh = ImGui::IsItemHovered(), ka = ImGui::IsItemActive();
        float gainNow = p.sampleGain.get();
        if(ka && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
            const ImGuiIO& io = ImGui::GetIO();
            const float move = io.MouseDelta.x - io.MouseDelta.y;
            if(move != 0.0f) {
                const float db = toDb(gainNow) + move * (io.KeyShift ? 0.02f : 0.15f) / z;
                gainNow = db <= floorDb ? 0.0f : ofClamp(std::pow(10.0f, db / 20.0f), 0.0f, maxGain);
                p.sampleGain = gainNow;
            }
        }
        if(kh && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { gainNow = 1.0f; p.sampleGain = 1.0f; }
        if(kh || ka) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        char value[24];
        if(gainNow <= 0.001f) std::snprintf(value, sizeof(value), "-inf dB");
        else std::snprintf(value, sizeof(value), "%+.1f dB", toDb(gainNow));
        if(kh && !ka) ImGui::SetTooltip("Sample Gain: %s\nThe sample's own gain, before the pad's effects; the waveform shows it.\n"
                                        "Drag up / down (Shift: fine)  |  Double-click: 0 dB  |  Right-click: publish, modulate", value);
        // the dial: -36 dB .. the most, 0 dB marked
        const ImVec2 c(knobMin.x + knobBox * 0.5f, knobMin.y + knobBox * 0.5f);
        const float a0 = 0.75f * (float)M_PI, a1 = 2.25f * (float)M_PI, maxDb = toDb(maxGain);
        auto angleOf = [&](float db) { return a0 + (a1 - a0) * ofClamp((db + 36.0f) / (maxDb + 36.0f), 0.0f, 1.0f); };
        const float av = angleOf(toDb(gainNow)), au = angleOf(0.0f);
        const ImU32 lit = pal::padCol(p.index, 255);
        dl->AddRectFilled(knobMin, ImVec2(knobMin.x + knobBox, knobMin.y + knobBox), IM_COL32(11, 12, 14, 215), 4.0f * z);
        dl->PathArcTo(c, knobR, a0, a1, 24);
        dl->PathStroke(pal::border, 0, 2.0f * z);
        if(std::abs(av - au) > 0.01f) {
            dl->PathArcTo(c, knobR, std::min(au, av), std::max(au, av), 16);
            dl->PathStroke(lit, 0, 2.0f * z);
        }
        dl->AddLine(ImVec2(c.x + std::cos(au) * (knobR - 1.5f * z), c.y + std::sin(au) * (knobR - 1.5f * z)),
                    ImVec2(c.x + std::cos(au) * (knobR + 2.0f * z), c.y + std::sin(au) * (knobR + 2.0f * z)), pal::textDim, 1.0f * z);
        dl->AddCircleFilled(c, knobR - 3.5f * z, kh || ka ? IM_COL32(70, 74, 84, 255) : IM_COL32(48, 51, 59, 255));
        dl->AddLine(ImVec2(c.x + std::cos(av) * 1.5f * z, c.y + std::sin(av) * 1.5f * z),
                    ImVec2(c.x + std::cos(av) * (knobR - 1.0f * z), c.y + std::sin(av) * (knobR - 1.0f * z)), pal::handle, 1.5f * z);
        // its value beside it while it is not 0 dB, or in hand
        if(ka || kh || std::abs(gainNow - 1.0f) > 0.0005f) {
            const ImVec2 ts = ImGui::CalcTextSize(value);
            const ImVec2 tp(knobMin.x - ts.x - 5.0f * z, c.y - ts.y * 0.5f);
            dl->AddRectFilled(ImVec2(tp.x - 3.0f * z, tp.y - 1.0f * z), ImVec2(tp.x + ts.x + 3.0f * z, tp.y + ts.y + 1.0f * z), IM_COL32(11, 12, 14, 215), 3.0f * z);
            dl->AddText(tp, ka || kh ? pal::headerText : pal::textDim, value);
        }
        drawPublishedUnderline(key);
        drawPublishMenu(key);
        ImGui::PopID();
        ImGui::SetCursorScreenPos(after);
    }

    // ── Overview: the whole file, the region and the part shown (drag it) ──
    if(!smp.peaks.empty()) {
        const float oh = 10.0f * z;
        const ImVec2 o = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##sbWaveOverview", ImVec2(std::max(1.0f, w), oh));
        const bool ov = ImGui::IsItemHovered(), oa = ImGui::IsItemActive();
        const float curSpan = smp.viewEnd - smp.viewStart;
        const float mu = ofClamp((ImGui::GetMousePos().x - o.x) / w, 0.0f, 1.0f);
        if(ImGui::IsItemActivated())    // inside the window: drag it; outside: centre it there
            viewDragOffset = mu >= smp.viewStart && mu <= smp.viewEnd ? mu - smp.viewStart : curSpan * 0.5f;
        if(oa) setView(mu - viewDragOffset, curSpan);
        if(ov && !oa) ImGui::SetTooltip("The whole file: drag to scroll the zoomed waveform");
        const ImVec2 o1(o.x + w, o.y + oh);
        dl->AddRectFilled(o, o1, pal::canvas);
        dl->AddRectFilled(ImVec2(o.x + w * in, o.y + 2.0f * z), ImVec2(o.x + w * out, o1.y - 2.0f * z), pal::padCol(p.index, 110));
        for(int v = 0; v < (int)p.playheads.size() && v < std::min(p.voices.get(), MaxVoices); ++v) {
            if(p.playheads[v] < 0.0f) continue;
            const float x = o.x + w * ofClamp(p.playheads[v], 0.0f, 1.0f);
            dl->AddLine(ImVec2(x, o.y), ImVec2(x, o1.y), pal::voiceCol(v, 235), 1.0f * z);
        }
        const float wx0 = o.x + w * smp.viewStart, wx1 = std::max(wx0 + 3.0f * z, o.x + w * smp.viewEnd);
        dl->AddRect(ImVec2(wx0, o.y), ImVec2(std::min(wx1, o1.x), o1.y), ov || oa ? pal::handle : pal::splitterHot, 0, 0, 1.5f * z);
        dl->AddRect(o, o1, pal::border);
    }

    // ── Resize grip (GrainBox's) ─────────────────────────────────────────────
    const float gripH = 8.0f * z;
    const ImVec2 g = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##sbWaveResize", ImVec2(std::max(1.0f, w), gripH));
    const bool gh = ImGui::IsItemHovered(), ga = ImGui::IsItemActive();
    const ImU32 col = gh || ga ? pal::splitterHot : pal::splitter;
    const float cy = g.y + gripH * 0.5f;
    dl->AddLine(ImVec2(g.x, cy), ImVec2(g.x + w, cy), col, (gh || ga ? 2.0f : 1.0f) * z);
    for(int k = -1; k <= 1; ++k) dl->AddCircleFilled(ImVec2(g.x + w * 0.5f + k * 7.0f * z, cy), 2.0f * z, col);
    if(gh || ga) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    if(gh && !ga) ImGui::SetTooltip("Drag to resize the waveform\n(double-click: default height)");
    if(ga && ImGui::IsMouseDragging(0, 0.0f))
        waveformHeight = std::max(60.0f * z, std::min(900.0f * z, waveformHeight + ImGui::GetIO().MouseDelta.y));
    if(gh && ImGui::IsMouseDoubleClicked(0)) waveformHeight = 0.0f;
}

// Play / Stop, how notes play, the engine; the voices' lights on the right
void scSampleBox::drawTransport(Pad& p, float w) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const float x0 = ImGui::GetCursorPosX();
    ImGui::Button("Play", ImVec2(64.0f * z, 0));
    if(ImGui::IsItemActivated()) {
        fire(p);
        if(p.gateMode.get()) { p.auditionHeld = true; for(auto& [srv, sc] : p.sc) if(sc.engine) sc.engine->set("gate", 1.0f); }
    }
    if(ImGui::IsItemDeactivated() && p.auditionHeld) { p.auditionHeld = false; sendChannelInputs(p); }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip(p.gateMode.get() ? "Hold to play (Gate Mode)" : "Play a note");
    ImGui::SameLine();
    if(ImGui::Button("Stop", ImVec2(64.0f * z, 0))) stop(p);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Release this pad's notes (and end loops)");

    ImGui::SameLine(0, 18.0f * z);
    toggle(p.loop, "Loop");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Repeat the region until Stop (or the gate falls in Gate Mode)");
    ImGui::SameLine(0, 10.0f * z);
    toggle(p.playAlways, "Play Always");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Loops from the moment the sample is loaded, transport or not:\n"
                                                 "no trigger needed (a drone, a baked texture)");
    ImGui::SameLine(0, 10.0f * z);
    toggle(p.reverse, "Reverse");
    ImGui::SameLine(0, 10.0f * z);
    toggle(p.gateMode, "Gate Mode");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Notes last while the gate is high\n(off: a trigger plays the whole region)");
    ImGui::SameLine(0, 10.0f * z);
    toggle(p.poly, "Polyphonic");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("On: notes overlap (up to Voices)\nOff: a new note fades the previous one out");
    if(p.poly.get()) {
        ImGui::SameLine(0, 6.0f * z);
        const float keep = labelW;
        labelW = 44.0f;
        sliderInt(p.voices, "Voices", 130.0f * z);
        labelW = keep;
    }
    ImGui::SameLine(0, 18.0f * z);
    {
        const float keep = labelW;
        labelW = 40.0f;
        combo(p.stretchMode, "Mode", 170.0f * z, {"Resample", "Stretch"});
        labelW = keep;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Resample: speed and pitch together (like tape)\n"
                                                     "Stretch: Warp1 granular, speed and pitch apart");
    }
    // voice lights
    const int n = p.poly.get() ? p.voices.get() : 2;
    const float r = 4.0f * z, gap = 4.0f * z;
    const float lightsW = n * (2 * r + gap);
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), x0 + w - lightsW));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float cy = pos.y + ImGui::GetFrameHeight() * 0.5f;
    for(int v = 0; v < n; ++v) {
        const bool on = v < (int)p.playheads.size() && p.playheads[v] >= 0.0f;
        const ImVec2 c(pos.x + r + v * (2 * r + gap), cy);
        if(on) ImGui::GetWindowDrawList()->AddCircleFilled(c, r, pal::voiceCol(v, 255));
        else ImGui::GetWindowDrawList()->AddCircle(c, r, pal::border, 0, 1.5f * z);
    }
    ImGui::Dummy(ImVec2(lightsW, ImGui::GetFrameHeight()));
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Voices sounding");
}

void scSampleBox::drawSoundTab(Pad& p, float w) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const float colW = (w - 3 * 12.0f * z) / 4.0f;
    labelW = 74.0f;
    const float seconds = p.sample->seconds;

    beginColumn("region");
    sectionHeader("Region", colW);
    {
        std::string fi = seconds > 0 ? formatTime(p.inPoint.get() * seconds) : "%.3f";
        std::string fo = seconds > 0 ? formatTime(p.outPoint.get() * seconds) : "%.3f";
        slider(p.inPoint, "In", colW, fi.c_str());
        slider(p.outPoint, "Out", colW, fo.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImColor(pal::textDim), "Length");
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + labelW * z - ImGui::CalcTextSize("Length").x - ImGui::GetStyle().ItemSpacing.x);
        const float len = (p.outPoint.get() - p.inPoint.get()) * seconds;
        ImGui::TextColored(ImColor(pal::textDim), "%s", seconds > 0 ? formatTime(len).c_str() : "-");
        if(!p.loop.get()) ImGui::BeginDisabled();
        slider(p.loopCrossfade, "Loop XFade", colW, "%.0f %%");
        if(!p.loop.get()) ImGui::EndDisabled();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Loop: fade the end of the region into its start\n(0 %% keeps rhythmic loops tight)");
    }
    // ── Tempo: fit the region to beats, follow the transport ──
    sectionHeader("Tempo", colW);
    {
        const double bpb = beatsPerBar();
        const float region = (p.outPoint.get() - p.inPoint.get()) * seconds;
        std::vector<std::pair<float, std::string>> fits = {{0.0f, "Off"}, {0.5f, "1/2 beat"}, {1.0f, "1 beat"}, {2.0f, "2 beats"}};
        for(int bars : {1, 2, 4, 8, 16})
            fits.push_back({(float)(bars * bpb), ofToString(bars) + (bars == 1 ? " bar" : " bars") + " (" + ofToString(bars * bpb) + ")"});
        const float fit = p.fitBeats.get();
        std::string preview = ofToString(fit, 2) + " beats";
        for(const auto& f : fits) if(std::abs(f.first - fit) < 1e-4f) preview = f.second;
        const std::string key = p.fitBeats.getEscapedName();
        ImGui::PushID(key.c_str());
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Fit");
        drawPublishedUnderline(key);
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        const float guessW = 52.0f * z;
        ImGui::SetNextItemWidth(std::max(40.0f * z, colW - labelW * z - guessW - 4.0f * z));
        if(ImGui::BeginCombo("##fit", preview.c_str())) {
            for(const auto& f : fits) if(ImGui::Selectable(f.second.c_str(), std::abs(f.first - fit) < 1e-4f)) p.fitBeats = f.first;
            ImGui::EndCombo();
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("The region lasts exactly this many beats at the current tempo, and keeps doing so when the tempo\n"
                              "changes. Resample: the pitch follows the tempo (tape). Stretch: the pitch stays.\n"
                              "Right-click: type any number of beats, publish.");
        drawPublishMenu(key);
        ImGui::SameLine(0, 4.0f * z);
        ImGui::BeginDisabled(region <= 0.0f);
        if(ImGui::Button("Guess", ImVec2(guessW, 0))) p.fitBeats = guessBeats(region, bpb);
        ImGui::EndDisabled();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("How many beats the region is (a power of two of bars or beats, its own tempo nearest 120 BPM)");
        ImGui::PopID();
        if(fit > 0.0f && region > 0.0f)
            ImGui::TextColored(ImColor(pal::textDim), "Its tempo %.1f BPM  ->  x%.3f", fit * 60.0f / region, fitRateOf(p));
        ImGui::BeginDisabled(fit <= 0.0f);
        toggle(p.sync, "Sync to transport");
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(fit <= 0.0f ? "Needs Fit" :
                              "While the transport plays, the region is read at the transport's position: it stays in\n"
                              "phase with the bars through seeks, loops and tempo changes. Triggers still start and\n"
                              "stop notes (gate a break: it always comes back in phase). Stopped: it plays freely.");
        ImGui::BeginDisabled(!p.sync.get());
        toggle(p.autoplay, "Play with transport");
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Plays (looping) whenever the transport plays: no trigger needed");
        ImGui::EndDisabled();
        ImGui::EndDisabled();
    }
    endColumn();

    beginColumn("speed");
    sectionHeader("Speed & Pitch", colW);
    slider(p.transpose, "Transpose", colW, "%+.2f st");
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip(p.stretchMode.get() == 1 ? "Live, on sounding notes too: the grains' pitch only (Stretch keeps the timing)"
                                                   : "Live, on sounding notes too: speed and pitch together (Resample)");
    slider(p.rate, "Rate", colW, "%.3fx", true);
    const bool stretchOn = p.stretchMode.get() == 1;
    if(!stretchOn) ImGui::BeginDisabled();
    slider(p.stretch, "Stretch", colW, "%.2fx", true);
    slider(p.warpWindow, "Grain", colW, "%.3f s", true);
    if(!stretchOn) ImGui::EndDisabled();
    if(!stretchOn && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Stretch and Grain act in Stretch mode");
    ImGui::TextColored(ImColor(pal::textDim), "Pitch: the node's (60 = as recorded)");
    endColumn();

    beginColumn("amp");
    sectionHeader("Amplitude", colW);
    slider(p.attack, "Attack", colW, "%.3f s", true);
    slider(p.release, "Release", colW, "%.3f s", true);
    sectionHeader("Filter", colW, &p.filterOn);
    if(!p.filterOn.get()) ImGui::BeginDisabled();
    combo(p.filterType, "Type", colW, {"Low pass", "High pass", "Band pass"});
    slider(p.cutoff, "Cutoff", colW, "%.0f Hz", true);
    slider(p.resonance, "Resonance", colW, "%.2f");
    if(!p.filterOn.get()) ImGui::EndDisabled();
    endColumn();

    beginColumn("play");
    sectionHeader("Played by", colW);
    {
        std::vector<std::string> chans = {"Auto: row " + ofToString(p.index + 1)};
        for(int c = 1; c <= MaxChannels; c++) {
            const std::string s = channelSource(c - 1);
            chans.push_back(ofToString(c) + (s.empty() ? "" : "  " + s));
        }
        combo(p.channel, "Channel", colW, chans);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("The channel of Trig/Gate Audio (and Trigger/Gate, Pitch) this pad plays.\n"
                              "Auto: its row, so a sequencer's lane n plays pad n.\n"
                              "Two pads on one channel play together (layers).");
        const std::string source = channelSource(padChannel(p));
        ImGui::TextColored(ImColor(pal::textDim), "%s", source.empty() ? "Nothing named on this channel" : ("Played by: " + source).c_str());
        std::vector<std::string> groups = {"None"};
        for(int g = 1; g <= ChokeGroups; g++) groups.push_back("Group " + ofToString(g));
        combo(p.choke, "Choke", colW, groups);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Pads in the same group cut each other (a closed hat stops the open hat).");
    }
    endColumn(true);
}

// ── The mixer ───────────────────────────────────────────────────────────────

void scSampleBox::drawMixerTab(float w) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const float stripW = 104.0f * z, stripH = 210.0f * z;
    ImGui::BeginChild("##sbStrips", ImVec2(w, stripH + ImGui::GetStyle().ScrollbarSize + 8.0f * z), false,
                      ImGuiWindowFlags_HorizontalScrollbar);
    for(auto& p : pads) { drawStrip(*p, stripW, stripH); ImGui::SameLine(0, 6.0f * z); }
    ImGui::EndChild();
    ImGui::Spacing();
    drawEffects(*pads[std::clamp(selected, 0, (int)pads.size() - 1)], w);
}

void scSampleBox::drawStrip(Pad& p, float w, float h) {
    const float z = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushID(p.index);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool isSel = p.index == selected;
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), isSel ? IM_COL32(40, 44, 54, 255) : pal::header, 4.0f * z);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + 3.0f * z), pal::padCol(p.index, 255), 4.0f * z);
    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos(ImVec2(a.x + 4 * z, a.y + 6 * z));
    const float iw = w - 8 * z;
    if(ImGui::Selectable(padLabel(p).c_str(), isSel, 0, ImVec2(iw, 0))) selected = p.index;
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s: its effects below", padLabel(p).c_str());
    // which effects are on: lights only (each effect's header switches it, below)
    {
        const ImVec2 l0(a.x + 4 * z, ImGui::GetCursorScreenPos().y + 2 * z);
        const float gapL = 3.0f * z, lw = (iw - gapL * (FX_COUNT - 1)) / FX_COUNT, lh = 4.0f * z;
        std::string onNames;
        for(int fx = 0; fx < FX_COUNT; fx++) {
            const bool on = p.fxOn[fx].get() && (fx != FX_IMAGE || channels.get() > 1);
            const float x = l0.x + fx * (lw + gapL);
            dl->AddRectFilled(ImVec2(x, l0.y), ImVec2(x + lw, l0.y + lh), on ? pal::padCol(p.index, 255) : pal::canvas, 1.5f * z);
            if(on) onNames += (onNames.empty() ? "" : ", ") + std::string(fxNames[fx]);
        }
        ImGui::SetCursorScreenPos(ImVec2(l0.x, l0.y - 2 * z));
        ImGui::Dummy(ImVec2(iw, lh + 4 * z));
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Effects on: %s\nSelect the pad and switch them in their sections below", onNames.empty() ? "none" : onNames.c_str());
    }
    // pan
    ImGui::SetCursorScreenPos(ImVec2(a.x + 4 * z, ImGui::GetCursorScreenPos().y + 4 * z));
    ImGui::SetNextItemWidth(iw);
    float pan = p.pan.get();
    if(ImGui::SliderFloat("##pan", &pan, -1.0f, 1.0f, pan == 0.0f ? "C" : pan < 0 ? "L %.2f" : "R %.2f")) p.pan = pan;
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Pan (double-click to type; right-click: publish / modulate)");
    drawPublishMenu(p.pan.getEscapedName());
    // fader and meter
    const float btnH = ImGui::GetFrameHeight();
    const float faderTop = ImGui::GetCursorScreenPos().y + 4 * z;
    const float faderH = std::max(40.0f * z, a.y + h - faderTop - 2 * btnH - 14 * z);
    ImGui::SetCursorScreenPos(ImVec2(a.x + 4 * z, faderTop));
    float lv = p.level.get();
    const float db = lv > 0.0001f ? 20.0f * std::log10(lv) : -INFINITY;
    char fmt[16];
    if(std::isinf(db)) std::snprintf(fmt, sizeof(fmt), "-inf");
    else std::snprintf(fmt, sizeof(fmt), "%+.1f", db);
    if(ImGui::VSliderFloat("##level", ImVec2(iw * 0.55f, faderH), &lv, 0.0f, 2.0f, fmt)) p.level = lv;
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Level %.2f (%s dB)", p.level.get(), fmt);
    drawPublishMenu(p.level.getEscapedName());
    {
        const float mx = a.x + 4 * z + iw * 0.62f, mw = iw * 0.3f;
        dl->AddRectFilled(ImVec2(mx, faderTop), ImVec2(mx + mw, faderTop + faderH), pal::canvas, 2.0f * z);
        const float mdb = p.meter > 0.00001f ? 20.0f * std::log10(p.meter) : -80.0f;
        const float k = ofClamp((mdb + 60.0f) / 66.0f, 0.0f, 1.0f);   // -60 .. +6 dB
        const ImU32 mc = mdb > 0.0f ? IM_COL32(230, 80, 60, 255) : mdb > -6.0f ? IM_COL32(230, 200, 80, 255) : pal::padCol(p.index, 230);
        if(k > 0.0f) dl->AddRectFilled(ImVec2(mx, faderTop + faderH * (1 - k)), ImVec2(mx + mw, faderTop + faderH), mc, 2.0f * z);
        const float zero = faderTop + faderH * (1 - 60.0f / 66.0f);
        dl->AddLine(ImVec2(mx - 2 * z, zero), ImVec2(mx + mw + 2 * z, zero), pal::gridStrong);
    }
    // mute, solo
    ImGui::SetCursorScreenPos(ImVec2(a.x + 4 * z, faderTop + faderH + 6 * z));
    auto flag = [&](ofParameter<bool>& f, const char* text, ImU32 col, float bw) {
        const bool lit = f.get();   // the colour pushed must be the one popped, whatever the click does
        if(lit) ImGui::PushStyleColor(ImGuiCol_Button, col);
        if(ImGui::Button(text, ImVec2(bw, 0))) f = !f.get();
        if(lit) ImGui::PopStyleColor();
        drawPublishMenu(f.getEscapedName());
    };
    const float half = (iw - 4 * z) * 0.5f;
    flag(p.mute, "M", IM_COL32(190, 90, 70, 255), half);
    ImGui::SameLine(0, 4 * z);
    flag(p.solo, "S", IM_COL32(200, 170, 60, 255), half);
    ImGui::SetCursorScreenPos(ImVec2(a.x + 4 * z, ImGui::GetCursorScreenPos().y));
    ImGui::TextColored(ImColor(pal::textDim), "Pad %d out", p.index + 1);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("This pad also goes out alone on the node's \"Pad %d\" output", p.index + 1);
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(ImVec2(a.x + w, a.y));
    ImGui::Dummy(ImVec2(0, h));
    ImGui::PopID();
}

void scSampleBox::drawEffects(Pad& p, float w) {
    const float z = ofxOceanodeShared::getZoomLevel();
    const float gap = 12.0f * z;
    labelW = 66.0f;   // five columns: a little more for the sliders
    ImGui::PushStyleColor(ImGuiCol_Text, pal::padCol(p.index, 255));
    ImGui::TextUnformatted(("Effects of " + padLabel(p)).c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::TextColored(ImColor(pal::textDim), "  sound -> EQ -> Comp -> Sat -> Echo -> Reverb -> Stereo -> Level");
    // one row, in the chain's order: EQ (two columns) | Compressor, Saturator |
    // Echo | Reverb, Stereo Image. Each header's checkbox switches its effect.
    const float colW = (w - 4 * gap) / 5.0f;
    auto off = [&](int fx) { return !p.fxOn[fx].get(); };

    const float eqW = colW * 2 + gap;
    beginColumn("eq");
    sectionHeader("EQ", eqW, &p.fxOn[FX_EQ]);
    if(off(FX_EQ)) ImGui::BeginDisabled();
    slider(p.eqMix, "Mix", std::min(eqW, 260.0f * z), "%.2f");
    if(off(FX_EQ)) ImGui::EndDisabled();
    ImGui::TextColored(ImColor(pal::textDim), "Drag the bands; wheel = Q / slope; right-click a band for values");
    drawEqEditor(p, eqW, 180.0f * z);
    endColumn();

    beginColumn("dynamics");
    sectionHeader("Compressor", colW, &p.fxOn[FX_COMP]);
    if(off(FX_COMP)) ImGui::BeginDisabled();
    slider(p.compThreshold, "Threshold", colW, "%.1f dB");
    slider(p.compRatio, "Ratio", colW, "%.1f : 1", true);
    slider(p.compAttack, "Attack", colW, "%.1f ms", true);
    slider(p.compRelease, "Release", colW, "%.0f ms", true);
    slider(p.compMakeup, "Makeup", colW, "%+.1f dB");
    if(off(FX_COMP)) ImGui::EndDisabled();
    sectionHeader("Saturator", colW, &p.fxOn[FX_SAT]);
    if(off(FX_SAT)) ImGui::BeginDisabled();
    slider(p.satDrive, "Drive", colW, "%.1f dB");
    slider(p.satMix, "Mix", colW, "%.2f");
    if(off(FX_SAT)) ImGui::EndDisabled();
    endColumn();

    beginColumn("echo");
    sectionHeader("Echo", colW, &p.fxOn[FX_ECHO]);
    if(off(FX_ECHO)) ImGui::BeginDisabled();
    slider(p.echoTime, "Time", colW, "%.3f beats", true);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("In beats: 0.75 = a dotted 8th, 0.5 = an 8th, 0.333 = an 8th triplet");
    slider(p.echoFeedback, "Feedback", colW, "%.2f");
    slider(p.echoTone, "Tone", colW, "%.0f Hz", true);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each repeat darker (a lowpass in the loop)");
    slider(p.echoSpread, "Spread", colW, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Repeats move across the channels (ping-pong)");
    slider(p.echoAmount, "Amount", colW, "%.2f");
    if(off(FX_ECHO)) ImGui::EndDisabled();
    endColumn();

    beginColumn("space");
    sectionHeader("Reverb", colW, &p.fxOn[FX_REVERB]);
    if(off(FX_REVERB)) ImGui::BeginDisabled();
    slider(p.revSize, "Size", colW, "%.1f");
    slider(p.revDecay, "Decay", colW, "%.2f s", true);
    slider(p.revPredelay, "Predelay", colW, "%.0f ms");
    slider(p.revLowpass, "Lowpass", colW, "%.0f Hz", true);
    slider(p.revPosition, "Position", colW, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("0 = early reflections, 1 = the late tail");
    slider(p.revSpread, "Spread", colW, "%+.2f");
    slider(p.revMix, "Mix", colW, "%.2f");
    if(off(FX_REVERB)) ImGui::EndDisabled();
    sectionHeader("Stereo Image", colW, &p.fxOn[FX_IMAGE]);
    const bool multi = channels.get() > 1;
    if(off(FX_IMAGE) || !multi) ImGui::BeginDisabled();
    slider(p.width, "Width", colW, "%.2f");
    slider(p.diffuse, "Diffuse", colW, "%.2f");
    slider(p.bassMono, "Bass Mono", colW, "%.2f");
    slider(p.bassFreq, "Bass Freq", colW, "%.0f Hz", true);
    if(off(FX_IMAGE) || !multi) ImGui::EndDisabled();
    if(!multi) ImGui::TextColored(ImColor(pal::textDim), "Needs N Chan > 1");
    endColumn(true);
}

void scSampleBox::drawEqEditor(Pad& p, float w, float h) {
    for(int b = 0; b < 5; ++b)
        p.eqEditor.bands[b] = {p.eqFreq[b].get(), p.eqGain[b].get(), p.eqShape[b].get()};
    p.eqEditor.dbRange = 24.0f;
    p.eqEditor.gainLimit = 24.0f;
    p.eqEditor.qMin = 0.1f; p.eqEditor.qMax = 20.0f;
    p.eqEditor.slopeMin = 0.1f; p.eqEditor.slopeMax = 4.0f;
    float sr = 48000.0f;
    for(auto* sm : servers) if(sm && sm->getServer()) { sr = (float)serverManager::getSampleRateForServer(sm->getServer()); break; }
    p.eqEditor.recompute(sr > 0 ? sr : 48000.0f);
    static scEQEditor::Colors col = [] {
        auto c = scEQEditor::defaultColors();
        c.bg = pal::canvas;
        c.border = pal::border;
        c.gridLine = c.dbGridLine = c.fft = pal::grid;
        c.gridText = c.dbGridText = pal::textDim;
        c.zeroGrid = c.zeroLine = pal::gridStrong;
        c.curve = c.handle = IM_COL32(214, 216, 222, 215);
        c.handleActive = pal::handle;
        for(auto& marker : c.bandMarker) marker = pal::grid;
        return c;
    }();
    Pad* pp = &p;
    p.eqEditor.bandMenu = [this, pp](int b) {
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        auto value = [this](ofParameter<float>& q, const char* label) {
            float v = q.get();
            ImGui::SetNextItemWidth(180.0f * ofxOceanodeShared::getZoomLevel());
            if(ImGui::InputFloat(label, &v, 0, 0, "%.3f")) q.set(ofClamp(v, q.getMin(), q.getMax()));
            const auto key = q.getEscapedName();
            const bool isPublished = published.count(key) != 0;
            const std::string action = std::string(isPublished ? "Unpublish " : "Publish ") + label;
            if(ImGui::MenuItem(action.c_str(), nullptr, false, !isConnected(key))) {
                if(isPublished) unpublish(key); else publish(key);
            }
        };
        value(pp->eqFreq[b], "Freq (Hz)");
        value(pp->eqGain[b], "Gain (dB)");
        value(pp->eqShape[b], scEQEditor::isShelf(b) ? "Slope" : "Q");
    };
    const bool off = !p.fxOn[FX_EQ].get();
    if(off) ImGui::BeginDisabled();
    if(p.eqEditor.draw(std::max(120.0f, w), h, col, !off, nullptr, 0, ("##sampleBoxEqCurve" + ofToString(p.index)).c_str())) {
        for(int b = 0; b < 5; ++b) {
            p.eqFreq[b] = p.eqEditor.bands[b].freqHz;
            p.eqGain[b] = p.eqEditor.bands[b].gainDb;
            p.eqShape[b] = p.eqEditor.bands[b].shape;
        }
    }
    if(off) ImGui::EndDisabled();
}
