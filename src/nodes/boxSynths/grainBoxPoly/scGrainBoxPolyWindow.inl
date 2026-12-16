//
//  scGrainBoxPolyWindow.inl
//  ofxOceanodeSuperCollider
//
//  scGrainBoxPoly: the editor window (tabs, waveform, playheads, panels).
//  Part of scGrainBoxPoly.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scGrainBoxPoly::drawGrainBoxWindow() {
    float zoom = ofxOceanodeShared::getZoomLevel();
    float m    = 6.0f * zoom;   // general margin / gap

    ImGui::SetNextWindowSize(ImVec2(1150 * zoom, 760 * zoom), ImGuiCond_FirstUseEver);
    std::string winTitle = getWindowId();
    bool open = showWindow.get();
    scBoxWindowOnTop();
    if(!ImGui::Begin(winTitle.c_str(), &open,
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if(!open) showWindow = false;
        browser.stopPreview();
        ImGui::End();
        return;
    }
    if(!open) { showWindow = false; browser.stopPreview(); ImGui::End(); return; }
    windowDrawn = true;    // shown and not collapsed: grain replies wanted (see update)

    activePlayhead = std::max(0, std::min((int)playheads.size() - 1, activePlayhead));
    if(playheads.empty()) { ImGui::End(); return; }
    Playhead& ph = *playheads[activePlayhead];
    ph.keyboardPiano.beginContent(ph.pitch, ph.gate, ph.numPlayheads.get(), 0, ph.pitchMode.get() == 1 ? 0 : -60);

    float totalW  = ImGui::GetContentRegionAvail().x;
    float totalH  = ImGui::GetContentRegionAvail().y;
    if(totalW < 40.0f || totalH < 20.0f) {   // squeezed to nothing: draw nothing (ImGui
        browser.stopPreview();               // asserts on zero-sized items)
        scKeyboardPiano::endContent();
        ImGui::End();
        return;
    }

    // ── Header (as PolyComb's): N Chan, Master, the selected engine's Drone,
    //    Reset LFOs and its playheads' Amp Envelopes ─────────────────────────
    drawHeader(ph, totalW);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    snaps.drawBar(totalW);   // presets / snapshots, Glide, Morph

    // ── Browser | waveform (resizable height; the zoom strip below it) ─────
    if(waveH <= 0.0f) waveH = totalH * 0.3f;
    waveH = std::max(40.0f * zoom, std::min(waveH, totalH * 0.6f));
    const float stripH = ImGui::GetFrameHeightWithSpacing();
    const float handleH = 8.0f * zoom;
    const float topH = waveH + handleH + stripH + ImGui::GetStyle().ItemSpacing.y * 2.0f;
    // (GrainFxBox: no samples, no browser: the recording takes the width)
    float bw    = fxMode ? 0.0f : browserW * zoom;
    float dragW = fxMode ? 0.0f : 5.0f * zoom;
    float rw    = totalW - bw - dragW;
    if(!fxMode) {
        if(ImGui::BeginChild("##gbpBrowser", ImVec2(bw, topH), false)) {
            drawBrowser(bw, topH);
        } else browser.stopPreview();
        ImGui::EndChild();
        ImGui::SameLine(0.0f, 0.0f);
        if(scSampleBrowser::drawSplitter("##gbpBrowserResize", browserW, dragW, topH,
                                         80.0f, totalW / zoom * 0.5f, 1.0f / zoom)) {
            bw = browserW * zoom;
            rw = totalW - bw - dragW;
        }
        ImGui::SameLine(0.0f, 0.0f);
    }
    const bool overlay = windowTab >= TAB_MIXER;   // Mixer / Effects: every engine overlaid
    if(ImGui::BeginChild("##gbpWaveArea", ImVec2(rw, topH), false,
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        const float waveW = std::max(1.0f, rw - m);
        // the waveform; drop a browser file on it to load it into the selected
        // engine's sample (Mixer / Effects: the shared sample)
        {
            ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::SetNextItemAllowOverlap();   // Sample Gain's knob sits on it
            ImGui::InvisibleButton("##gbpWave", ImVec2(waveW, std::max(1.0f, waveH)));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            if(overlay) drawGlobalWaveform(dl, pos, waveW, waveH);
            else        drawWaveformPanel(dl, pos, waveW, waveH);
            std::string dropped;
            if(!fxMode && browser.acceptDropOnLastItem(dropped)) {
                if(overlay) loadSample(dropped);
                else        loadSampleForPlayhead(ph, dropped);
            }
            // (after the drop target: it asks about the waveform's own item)
            if(!overlay) drawSampleGainKnob(ph, pos, waveW, waveH);
        }
        // resize handle: a grip bar; drag up / down (kept with the patch)
        {
            const ImVec2 hpos = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##gbpWaveResize", ImVec2(waveW, handleH));
            const bool hov = ImGui::IsItemHovered();
            const bool act = ImGui::IsItemActive();
            const ImU32 hcol = (hov || act) ? gbpPal::splitterHot : gbpPal::splitter;
            ImDrawList* hdl = ImGui::GetWindowDrawList();
            const float cy = hpos.y + handleH * 0.5f;
            hdl->AddLine(ImVec2(hpos.x, cy), ImVec2(hpos.x + waveW, cy), hcol, (hov || act ? 2.0f : 1.0f) * zoom);
            const float cx = hpos.x + waveW * 0.5f;
            for(int g = -1; g <= 1; g++) hdl->AddCircleFilled(ImVec2(cx + g * 7.0f * zoom, cy), 2.0f * zoom, hcol);
            if(hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
            if(hov && !act) ImGui::SetTooltip("Drag to resize the waveform\n(double-click: default height)");
            if(act && ImGui::IsMouseDragging(0, 0.0f))
                waveH = std::max(40.0f * zoom, std::min(totalH * 0.6f, waveH + ImGui::GetIO().MouseDelta.y));
            if(hov && ImGui::IsMouseDoubleClicked(0)) waveH = totalH * 0.3f;
        }
        // zoom + scroll strip
        {
            float vis = 1.0f / waveZoom;
            if(ImGui::Button("-##wz")) {
                waveZoom   = std::max(1.0f, waveZoom / 1.5f);
                vis        = 1.0f / waveZoom;
                waveScroll = std::min(waveScroll, 1.0f - vis);
            }
            ImGui::SameLine(0, m * 0.5f);
            ImGui::Text("x%.1f", waveZoom);
            ImGui::SameLine(0, m * 0.5f);
            if(ImGui::Button("+##wz")) {
                float pivot = waveScroll + vis * 0.5f;
                waveZoom    = std::min(64.0f, waveZoom * 1.5f);
                vis         = 1.0f / waveZoom;
                waveScroll  = std::max(0.0f, std::min(1.0f - vis, pivot - vis * 0.5f));
            }
            ImGui::SameLine(0, m * 0.5f);
            if(ImGui::Button("fit##wz")) { waveZoom = 1.0f; waveScroll = 0.0f; vis = 1.0f; }
            ImGui::SameLine(0, m);
            float scrollMax = std::max(0.0f, 1.0f - vis);
            ImGui::SetNextItemWidth(std::max(20.0f, waveW - ImGui::GetCursorPos().x));
            ImGui::SliderFloat("##wscr", &waveScroll, 0.0f, scrollMax);
        }
    }
    ImGui::EndChild();

    // ── Engines: the function tabs below act on the selected one ───────────
    drawEngineStrip(totalW);
    globalTab = overlay;

    // ── Function tabs (PolyComb's): the engine's, then the node-wide ones ──
    static const char* kTabs[TAB_COUNT] = {"Grains", "Envelopes", "Modulators", "Routing", "Panning", "Mixer", "Effects"};
    // a source just made from a control's menu (New modulation source): its
    // engine's Envelopes / Modulators tab
    scModulation* jumper = nullptr;
    for(size_t i = 0; i < playheads.size() && !jumper; i++)
        if(playheads[i]->mod && playheads[i]->mod->jumpPending()) { jumper = playheads[i]->mod.get(); activePlayhead = (int)i; }
    if(ImGui::BeginTabBar("##gbpTabs")) {
        for(int t = 0; t < TAB_COUNT; t++) {
            ImGuiTabItemFlags f = (!tabsInitialized && t == windowTab) ? ImGuiTabItemFlags_SetSelected : 0;
            if(jumper && t == TAB_ENVELOPES) f |= jumper->jumpFlags(scModulation::JumpEnvelopes);
            if(jumper && t == TAB_LFOS) f |= jumper->jumpFlags(scModulation::JumpLfos);
            if(!ImGui::BeginTabItem(kTabs[t], nullptr, f)) continue;
            windowTab = t;
            ImGui::BeginChild((std::string("##gbpTab") + kTabs[t]).c_str(), ImVec2(0, 0), false);
            ImGui::Spacing();
            const float tw = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
            ImGui::PushID(t < TAB_MIXER ? ph.index : -1);
            switch(t) {
                case TAB_GRAINS:   drawGrainsTab(ph, tw); break;
                case TAB_MIXER:    drawGlobalPanel(tw); break;
                case TAB_EFFECTS:  drawFxPanel(tw); break;
                default:           modTab = t - TAB_ENVELOPES; drawModRow(ph, tw, 0.0f); break;
            }
            ImGui::PopID();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        tabsInitialized = true;
        ImGui::EndTabBar();
    }
    scKeyboardPiano::endContent();
    ImGui::End();
}

// ── Header (PolyComb's row): N Chan, Master (Volume), the selected engine's
//    Drone and Reset LFOs, its playheads' Amp Envelope levels on the right ──
void scGrainBoxPoly::drawHeader(Playhead& ph, float w) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float x0 = ImGui::GetCursorPosX();
    auto label = [&](const char* text, const std::string& key) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine();
    };
    {
        const std::string key = numChannelsP.getEscapedName();
        label("N Chan", key);
        int v = numChannelsP.get();
        ImGui::SetNextItemWidth(120.0f * zoom);
        if(ImGui::SliderInt("##gbpNChan", &v, numChannelsP.getMin(), numChannelsP.getMax())) numChannelsP.set(v);
        drawNodePublishContextMenu(key);
    }
    ImGui::SameLine(0, 12.0f * zoom);
    {
        const std::string key = volumeP.getEscapedName();
        label("Master", key);
        float v = volumeP.get();
        ImGui::SetNextItemWidth(120.0f * zoom);
        if(gbpSliderFloat("##gbpMaster", &v, volumeP.getMin(), volumeP.getMax(), "%.2f")) volumeP.set(v);
        if(ImGui::IsItemHovered() && !ImGui::IsItemActive()) ImGui::SetTooltip("Every engine's gain (Volume)");
        drawNodePublishContextMenu(key);
    }
    if(fxMode) {
        ImGui::SameLine(0, 12.0f * zoom);
        {
            const std::string key = wetModeP.getEscapedName();
            label("Effect", key);
            int wm = wetModeP.get();
            const char* wms[] = {"Always on", "On Gate"};
            ImGui::SetNextItemWidth(90.0f * zoom);
            if(ImGui::Combo("##gbpWetMode", &wm, wms, 2)) wetModeP.set(wm);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Always on: the input and the engines mixed by Dry/Wet; Ramps run continuously.\n"
                                  "On Gate: only the input until the Gate (FX button) goes up. While it is up the\n"
                                  "engines fade in through their Amp Envelope, mixed by Dry/Wet, and the Ramps start.");
            drawNodePublishContextMenu(key);
        }
        ImGui::SameLine(0, 6.0f * zoom);
        {
            const std::string key = dryWetP.getEscapedName();
            label("Dry/Wet", key);
            float v = dryWetP.get();
            ImGui::SetNextItemWidth(100.0f * zoom);
            if(gbpSliderFloat("##gbpDryWet", &v, 0.0f, 1.0f, "%.2f")) dryWetP.set(v);
            if(ImGui::IsItemHovered() && !ImGui::IsItemActive() && wetGated())
                ImGui::SetTooltip("The mix while the effect is on (1: the effect replaces the input)");
            drawNodePublishContextMenu(key);
        }
        if(wetGated()) {
            // FX: engine 1's Gate (every engine follows it unless its own Gate is
            // published). A click latches it on / off; held longer than 250 ms it
            // is momentary (off on release).
            ImGui::SameLine(0, 12.0f * zoom);
            Playhead& g0 = ph0();
            const bool up = !g0.gate.get().empty() && g0.gate.get()[0] > 0.0f;
            const bool cabled = hasInputConnection(g0.gate.getName());
            if(up) ImGui::PushStyleColor(ImGuiCol_Button, gbpAccent(0, 200, 0.9f));
            ImGui::BeginDisabled(cabled);
            ImGui::Button("FX##gbpHdrGate", ImVec2(52.0f * zoom, 0));
            ImGui::EndDisabled();
            if(up) ImGui::PopStyleColor();
            if(!cabled) {
                if(ImGui::IsItemActivated()) {
                    fxPressTime = ofGetElapsedTimef();
                    fxPressTurnedOn = !up;
                    g0.gate.set(vector<float>{up ? 0.0f : 1.0f});
                }
                if(ImGui::IsItemDeactivated() && fxPressTurnedOn && ofGetElapsedTimef() - fxPressTime > 0.25f)
                    g0.gate.set(vector<float>{0.0f});
            }
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip(cabled ? "The Gate input drives the effect"
                                         : "Click: effect on / off. Hold: on while held.\n"
                                           "A Ramp ending on End effect switches it off when it finishes.");
            if(ph.liveInput) {
                ImGui::SameLine(0, 6.0f * zoom);
                bool freeze = ph.freezeOnGate.get();
                if(ImGui::Checkbox("Freeze##gbpHdrFreeze", &freeze)) ph.freezeOnGate = freeze;
                if(ImGui::IsItemHovered())
                    ImGui::SetTooltip("Engine %d: stop recording while the effect is on, so it plays\n"
                                      "the captured audio (route a Ramp to Pos to scan or loop it)", ph.index + 1);
                drawNodePublishContextMenu(ph.freezeOnGate.getEscapedName());
            }
        }
    }
    if(!fxMode) {   // GrainFxBox: the Effect mode decides (ampGated)
        ImGui::SameLine(0, 12.0f * zoom);
        bool drone = ph.drone.get();
        ImGui::PushStyleColor(ImGuiCol_Text, gbpAccent(ph.index, 255));
        if(ImGui::Checkbox(("Drone##gbpHdrDrone" + ofToString(ph.index)).c_str(), &drone)) ph.drone.set(drone);
        ImGui::PopStyleColor();
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Engine %d. Drone: its playheads play continuously. Unchecked: follow Gate\n"
                              "through the Amp Envelope.", ph.index + 1);
        drawNodePublishContextMenu(ph.drone.getEscapedName());
        ImGui::SameLine(0, 6.0f * zoom);
        const bool droning = ampGatedAmount(ph) < 0.5f;
        ImGui::TextColored(ImColor(droning ? gbpAccent(ph.index, 255) : IM_COL32(200, 200, 210, 255)),
                           droning ? "droning" : "gated");
    }
    ImGui::SameLine(0, 12.0f * zoom);
    if(ImGui::Button("Reset LFOs")) ph.mod->resetLfos();
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Engine %d's LFOs back to their start phases", ph.index + 1);
    // the playheads' Amp Envelopes (1..17), right-aligned
    const int nv = std::max(1, std::min(phVoices(ph), 17));
    const float mw = std::min(200.0f * zoom, nv * 14.0f * zoom);
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), x0 + w - mw));
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float mh = ImGui::GetFrameHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float bw = mw / nv;
    const bool droning = ampGatedAmount(ph) < 0.5f;
    for(int v = 0; v < nv; v++) {
        const float level = droning ? 1.0f : v < (int)ph.ampLive.size() ? ofClamp(ph.ampLive[v], 0.0f, 1.0f) : 0.0f;
        const ImVec2 b0(a.x + v * bw + 1, a.y), b1(a.x + (v + 1) * bw - 1, a.y + mh);
        dl->AddRectFilled(b0, b1, gbpPal::canvas, 2.0f * zoom);
        dl->AddRectFilled(ImVec2(b0.x, b1.y - level * mh), b1, gbpAccent(ph.index, 220), 2.0f * zoom);
    }
    ImGui::Dummy(ImVec2(mw, mh));
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Engine %d: each playhead's Amp Envelope", ph.index + 1);
}

// ── Grains: the engine's sample / channels band, then its envelope and grain
//    controls (what the engine tabs showed) ─────────────────────────────────
void scGrainBoxPoly::drawGrainsTab(Playhead& ph, float rightW) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    const float m = 6.0f * zoom;
    // (a tinted band in the engine's colour with an accent rule below: the
    //  engine-wide settings read as one block, above the per-grain controls)
    {
        const float padX = 6.0f * zoom, padY = 5.0f * zoom;
        ImDrawList* hdl = ImGui::GetWindowDrawList();
        hdl->ChannelsSplit(2);
        hdl->ChannelsSetCurrent(1);
        const ImVec2 b0 = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(b0.x + padX, b0.y + padY));
        ImGui::BeginGroup();
        drawPlayheadHeader(ph, rightW - 2.0f * padX);
        ImGui::EndGroup();
        const float yEnd = ImGui::GetItemRectMax().y + padY;
        hdl->ChannelsSetCurrent(0);
        hdl->AddRectFilled(b0, ImVec2(b0.x + rightW, yEnd), gbpAccent(ph.index, 38, 0.55f), 4.0f * zoom);
        hdl->AddLine(ImVec2(b0.x, yEnd), ImVec2(b0.x + rightW, yEnd), gbpAccent(ph.index, 200), 2.0f * zoom);
        hdl->ChannelsMerge();
        ImGui::SetCursorScreenPos(ImVec2(b0.x, yEnd + 6.0f * zoom));
        ImGui::Dummy(ImVec2(rightW, 0.0f));
    }
    // 4 equal cells: the envelope | the grain controls (3 columns), as tall as
    // the tallest controls column (measured last frame), at least what the
    // envelope needs. Grainless (Live delay taps): no envelope.
    const float cellW = (rightW - 3.0f * m) / 4.0f;
    const bool glRow = ph.liveInput && ph.grainless.get();
    const float bottomH = ctrlContentH > 0.0f ? std::max(glRow ? 40.0f * zoom : 195.0f * zoom, ctrlContentH + 2.0f * zoom)
                                              : 345.0f * zoom;
    if(!glRow) {
        if(ImGui::BeginChild("##gbpEnvCell", ImVec2(cellW, bottomH), false,
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            drawEnvelopePanel(ph, cellW, bottomH);
        }
        ImGui::EndChild();
        ImGui::SameLine(0.0f, m);
    }
    drawControlsPanel(ph, glRow ? rightW : rightW - cellW - m, bottomH);
}

// ── Engines strip ─────────────────────────────────────────────────────────────
// One button per engine in its colour (the function tabs act on the selected
// one), "+" adds one (a full default set, same region as engine 1). Only the
// last engine can be removed (never engine 1): the others keep their names,
// values and connections.
void scGrainBoxPoly::drawEngineStrip(float w) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    bool addRequested = false, removeRequested = false;
    const int numPh = (int)playheads.size();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Engine");
    ImGui::SameLine(0, 8.0f * zoom);
    for(int i = 0; i < numPh; i++) {
        const bool sel = i == activePlayhead;
        ImGui::PushStyleColor(ImGuiCol_Button,        gbpAccent(i, sel ? 150 : 45, 0.6f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, gbpAccent(i, 110, 0.6f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  gbpAccent(i, 180, 0.6f));
        ImGui::PushStyleColor(ImGuiCol_Text,          sel ? IM_COL32(255, 255, 255, 255) : gbpAccent(i, 255));
        if(ImGui::Button((ofToString(i + 1) + "##gbpEng" + ofToString(i)).c_str(), ImVec2(34.0f * zoom, 0))) activePlayhead = i;
        ImGui::PopStyleColor(4);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip(i == 0 ? "Engine 1: the original parameters"
                                     : "Engine %d: parameters named \"... %d\" (publish them from their right-click menu)", i + 1, i + 1);
        if(i > 0 && i == numPh - 1 && ImGui::BeginPopupContextItem("##gbpEngMenu")) {
            if(ImGui::MenuItem(("Remove engine " + ofToString(i + 1)).c_str())) removeRequested = true;
            ImGui::EndPopup();
        }
        ImGui::SameLine(0, 3.0f * zoom);
    }
    if(numPh < MAX_PLAYHEADS) {
        if(ImGui::Button("+##gbpEngAdd", ImVec2(28.0f * zoom, 0))) addRequested = true;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Add an engine (right-click the last one to remove it)");
        ImGui::SameLine(0, 3.0f * zoom);
    }
    ImGui::NewLine();
    if(addRequested && addPlayhead()) activePlayhead = (int)playheads.size() - 1;
    if(removeRequested) removeLastPlayhead();
}

// ── File browser ─────────────────────────────────────────────────────────────

void scGrainBoxPoly::drawBrowser(float w, float h) {
    // Shared with scRhythmBox: click / Up / Down preview a file; double-click,
    // Enter, or drag onto the waveform loads it (browser.onActivate).
    browser.draw(w, h);
}

// ── Waveform panel ────────────────────────────────────────────────────────────
// Shows the selected playhead's sample: its region (in/out markers, dimmed
// outside), and the grains and position cursors of every playhead playing
// that sample, each in its playhead's accent colour.

void scGrainBoxPoly::drawWaveformPanel(ImDrawList* dl, ImVec2 pos, float w, float h) {
    if(!ImGui::IsRectVisible(pos, ImVec2(pos.x + w, pos.y + h)) &&
       !ImGui::IsItemActive() && wavDragMode == WavDrag::None) return;
    float zoom = ofxOceanodeShared::getZoomLevel();
    Playhead& ph = *playheads[std::max(0, std::min((int)playheads.size() - 1, activePlayhead))];
    const SampleData& sd = sampleOf(ph);   // the selected playhead's sample
    const ImVec2 end(pos.x + w, pos.y + h);

    // Background
    dl->AddRectFilled(pos, end, gbpPal::canvas, 3.0f * zoom);

    bool active  = ImGui::IsItemActive();
    ImVec2 mouse = ImGui::GetIO().MousePos;

    // ── Setup variables ───────────────────────────────────────────────────
    float visStart = waveScroll;
    float visEnd   = waveScroll + (1.0f / waveZoom);
    float visW     = std::max(0.0001f, visEnd - visStart);
    float midY     = pos.y + h * 0.5f;

    // In / Out as positions of the view (relative; Live: age)
    float inP  = relToDisplay(ph, inRelOf(ph));
    float outP = relToDisplay(ph, outRelOf(ph));
    float inNorm  = (inP  - visStart) / visW;
    float outNorm = (outP - visStart) / visW;
    float inX     = pos.x + inNorm  * w;
    float outX    = pos.x + outNorm * w;

    // Selected region: a subtle wash of the playhead's accent
    {
        float rx0 = std::max(pos.x, inX), rx1 = std::min(end.x, outX);
        if(rx1 > rx0) dl->AddRectFilled(ImVec2(rx0, pos.y), ImVec2(rx1, end.y), gbpAccent(ph.index, 14));
    }
    dl->AddLine(ImVec2(pos.x, midY), ImVec2(end.x, midY), gbpPal::grid);

    // ── Grain highlights (every playhead playing this sample), behind the
    //    waveform, in the playhead's accent ─────────────────────────────────
    const float bufDur = (sd.durationSecs > 0.0f) ? sd.durationSecs : 1.0f;
    std::vector<GbpGrainRect> grainRects;
    for(const auto& gh : grainHighlights) {
        if(gh.playhead < 0 || gh.playhead >= (int)playheads.size()) continue;
        if(&sampleOf(*playheads[gh.playhead]) != &sd) continue;
        if(playheads[gh.playhead]->liveInput && playheads[gh.playhead]->grainless.get()) continue;   // tap line (below)
        // gh.position is SC's usedPos (0..1 of the buffer; Live: of the delay range)
        float normPos = (relToDisplay(*playheads[gh.playhead], gh.position) - visStart) / visW;
        if(normPos < -0.1f || normPos > 1.1f) continue;

        // grain duration (seconds) → fraction of buffer → fraction of visible window → pixels
        float grainWidthPx = (gh.duration / bufDur / visW) * w;
        grainWidthPx = std::max(2.0f * zoom, std::min(w, grainWidthPx));

        float x     = pos.x + normPos * w;
        float x2    = std::min(end.x, x + grainWidthPx);
        if(x2 <= pos.x || x >= end.x) continue;
        float fade  = gh.lifeTime / gh.maxLife;
        float alpha = fade * (0.3f + 0.7f * gh.amp);   // quiet grains stay visible
        grainRects.push_back({std::max(pos.x, x), x2, alpha * 110.0f / 255.0f, gh.playhead, gh.channel});
    }
    {   // dense grains: a wash the waveform stays readable over
        const float k = gbpGrainDensityScale(grainRects, pos.x, w, 0.35f);
        for(const auto& r : grainRects)
            dl->AddRectFilled(ImVec2(r.x0, pos.y), ImVec2(r.x1, end.y),
                              gbpAccent(r.playhead, (int)(r.alpha * k * 255.0f), gbpVoiceBrightness(r.channel)));
    }

    // ── Waveform: light neutral grey inside the region, faint outside ─────
    if(!sd.peaks.empty()) {
        const ImU32 insideColor = gbpAccent(ph.index, gbpPal::waveAlpha);
        const ImU32 outsideColor = gbpAccent(ph.index, gbpPal::waveAlphaDim);
        // drawn at Sample Gain: what the engine plays (held at the canvas' edges)
        const float waveGain = std::max(0.0f, ph.sampleGain.get()), full = h * 0.45f, most = h * 0.5f;
        sd.waveformMesh.draw(dl, std::array<double, 12>{pos.x, pos.y, w, h, visStart, visW,
            inP, outP, (double)insideColor, (double)outsideColor, 0, (double)waveGain}, sd.waveformRevision, [&] {
            int bins = (int)sd.peaks.size();
            for(int i = 0; i < (int)w; i++) {
                float norm    = visStart + ((float)i / w) * visW;
                int   binIdx  = std::max(0, std::min((int)(norm * bins), bins - 1));
                float peak    = sd.peaks[binIdx];
                // Live: signed max / min (a real waveform shape); files: +-|peak|
                const bool  signedMM = !sd.lows.empty();
                float low     = signedMM ? sd.lows[std::min(binIdx, (int)sd.lows.size() - 1)] : -peak;
                if(!signedMM && peak <= 0.0f) continue;
                if(signedMM && peak <= low) { peak += 0.002f; low -= 0.002f; }   // silence: a hairline
                float px      = pos.x + (float)i;
                float py      = midY - std::max(-most, std::min(most, peak * waveGain * full));
                float py2     = midY - std::max(-most, std::min(most, low  * waveGain * full));
                if(py2 - py < 1.0f) { const float cy = (py + py2) * 0.5f; py = cy - 0.5f; py2 = cy + 0.5f; }
                const bool inside = norm >= inP && norm <= outP;
                // the selected playhead's accent (playhead 1: its blue, like its grains)
                dl->AddLine(ImVec2(px, py), ImVec2(px, py2),
                            inside ? insideColor : outsideColor);
            }
        });
    }

    // Out-of-region areas dimmed
    if(inNorm > 0.0f)
        dl->AddRectFilled(pos, ImVec2(std::min(end.x, inX), end.y), gbpPal::outside);
    if(outNorm < 1.0f)
        dl->AddRectFilled(ImVec2(std::max(pos.x, outX), pos.y), end, gbpPal::outside);

    // ── Grainless delay taps: a pink line at each tap's current place (over
    //    the waveform; reported 20 x / s, so it follows the Pos LFO / glide)
    for(const auto& gh : grainHighlights) {
        if(gh.playhead < 0 || gh.playhead >= (int)playheads.size()) continue;
        Playhead& gp = *playheads[gh.playhead];
        if(!(gp.liveInput && gp.grainless.get()) || &sampleOf(gp) != &sd) continue;
        const float nx = (relToDisplay(gp, gh.position) - visStart) / visW;
        if(nx < 0.0f || nx > 1.0f) continue;
        const float x = pos.x + nx * w;
        const float a = std::max(0.0f, std::min(1.0f, gh.lifeTime / gh.maxLife));
        dl->AddLine(ImVec2(x, pos.y), ImVec2(x, end.y), IM_COL32(255, 90, 190, (int)(70 + 185 * a)), 2.0f * zoom);
    }

    // ── Per-voice position cursors of every playhead on this sample
    //    (selected one on top) ──────────────────────────────────────────────
    auto drawCursors = [&](Playhead& p, bool selected) {
        const int   nv    = phVoices(p);
        const auto  positions = posSend(p, nv);        // as sent (any time unit, + global offset)
        const float pIn   = inRelOf(p);
        const float pSpan = std::max(0.001f, outRelOf(p) - pIn);
        for(int i = 0; i < nv; i++) {
            float pp    = positions.empty() ? 0.0f : positions[i % (int)positions.size()];
            pp          = std::max(0.0f, std::min(1.0f, pp));   // as the SynthDef clips it
            float absP  = relToDisplay(p, i<int(p.audiblePositions.size()) && p.audiblePositions[i]>=0?p.audiblePositions[i]:pIn + pp * pSpan);
            float normP = (absP - visStart) / visW;
            if(normP < 0.0f || normP > 1.0f) continue;
            float x = pos.x + normP * w;
            dl->AddLine(ImVec2(x, pos.y), ImVec2(x, end.y),
                        gbpAccent(p.index, selected ? 200 : 90, gbpVoiceBrightness(i)),
                        1.0f * zoom);
        }
    };
    for(auto& p : playheads)
        if(p.get() != &ph && &sampleOf(*p) == &sd) drawCursors(*p, false);
    drawCursors(ph, true);

    // ── InPoint / OutPoint markers (selected playhead): accent lines with
    //    small flags at the top (in: flag to the right, out: to the left) ───
    const ImU32 markCol = gbpAccent(ph.index, 220);
    const float flagW = 7.0f * zoom, flagH = 9.0f * zoom;
    if(inNorm >= 0.0f && inNorm <= 1.0f) {
        dl->AddLine(ImVec2(inX, pos.y), ImVec2(inX, end.y), markCol, 1.5f * zoom);
        dl->AddTriangleFilled(ImVec2(inX, pos.y), ImVec2(inX + flagW, pos.y), ImVec2(inX, pos.y + flagH), markCol);
    }
    if(outNorm >= 0.0f && outNorm <= 1.0f) {
        dl->AddLine(ImVec2(outX, pos.y), ImVec2(outX, end.y), markCol, 1.5f * zoom);
        dl->AddTriangleFilled(ImVec2(outX, pos.y), ImVec2(outX - flagW, pos.y), ImVec2(outX, pos.y + flagH), markCol);
    }

    // Hit-test for handle dragging
    constexpr float HANDLE_R = 12.0f;
    bool overKnob = false;
    {
        ImVec2 kMin; float kBox = 0.0f;
        overKnob = sampleGainKnobRect(pos, w, h, kMin, kBox) &&
                   mouse.x >= kMin.x && mouse.x < kMin.x + kBox && mouse.y >= kMin.y && mouse.y < kMin.y + kBox;
    }
    bool nearIn  = !overKnob && (std::abs(mouse.x - inX)  < HANDLE_R * zoom && mouse.y > pos.y && mouse.y < end.y);
    bool nearOut = !overKnob && (std::abs(mouse.x - outX) < HANDLE_R * zoom && mouse.y > pos.y && mouse.y < end.y);
    if((nearIn || nearOut) && ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

    if(active) {
        if(wavDragMode == WavDrag::None) {
            if(ImGui::IsMouseClicked(0)) {
                if(nearIn)  wavDragMode = WavDrag::InPoint;
                else if(nearOut) wavDragMode = WavDrag::OutPoint;
            }
        }
        if(ImGui::IsMouseDragging(0)) {
            // Relative drag (Shift: 10x slower): pressing / releasing Shift
            // never makes the handle jump
            // (in view coordinates, then back to the parameter's time unit)
            const float cur   = wavDragMode == WavDrag::InPoint ? inP : outP;
            const float speed = ImGui::GetIO().KeyShift ? 0.1f : 1.0f;
            float absVal = cur + ImGui::GetIO().MouseDelta.x / std::max(1.0f, w) * visW * speed;
            absVal = std::max(0.0f, std::min(1.0f, absVal));
            float rel = displayToRel(ph, absVal);
            auto toUnit = [&](float r) -> float {
                if(timeUnitsCur == 0) return r;
                const float L = lengthSec(ph);
                return (float)secToUnit(ph.liveInput ? liveGap(ph) + r * std::max(1e-6f, L - 2.0f * liveGap(ph)) : r * L);
            };
            if(wavDragMode == WavDrag::InPoint)
                ph.inPoint.set(toUnit(std::min(rel, outRelOf(ph) - 0.001f)));
            else if(wavDragMode == WavDrag::OutPoint)
                ph.outPoint.set(toUnit(std::max(rel, inRelOf(ph) + 0.001f)));
        }
    }
    if(!ImGui::IsMouseDown(0))
        wavDragMode = WavDrag::None;

    // Label: file name, and whose sample it is
    {
        std::string label = sd.path.empty() ? std::string("no file loaded")
                                            : std::filesystem::path(sd.path).filename().string();
        if(ph.liveInput)
            label = "Live input   (left: now, right: " + ofToString(sd.durationSecs, 1) + " s ago)"
                  + (ph.freeze.get() ? "   FROZEN" : "");
        else if(ph.index > 0)
            label += ph.ownSample ? "   (own sample of Engine " + ofToString(ph.index + 1) + ")"
                                  : "   (shared: Engine 1)";
        // Live: the write head is age 0, the left edge of the unzoomed view
        if(ph.liveInput) {
            const float hx = pos.x + (0.0f - visStart) / visW * w;
            if(hx >= pos.x && hx <= end.x)
                dl->AddLine(ImVec2(hx, pos.y), ImVec2(hx, end.y), gbpPal::handleLight, 2.0f * zoom);
        }
        dl->AddText(ImVec2(pos.x + 6 * zoom, pos.y + 4 * zoom), gbpPal::textDim, label.c_str());
    }

    // Drop target feedback while a browser file is dragged over the waveform
    const bool dropHover = browser.isDraggingFile() &&
                           ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    dl->AddRect(pos, end, dropHover ? gbpAccent(ph.index, 230) : gbpPal::border, 3.0f * zoom, 0,
                dropHover ? 2.0f * zoom : 1.0f);
    if(dropHover) {
        std::string msg = "Drop to load into " +
            std::string((ph.index > 0 && ph.ownSample) ? "Engine " + ofToString(ph.index + 1)
                                                       : std::string("the shared sample"));
        ImVec2 ts = ImGui::CalcTextSize(msg.c_str());
        dl->AddText(ImVec2(pos.x + (w - ts.x) * 0.5f, midY - ts.y * 0.5f), gbpPal::handleLight, msg.c_str());
    }
}

// ── Sample Gain: a knob on the waveform's low right corner ────────────────────
// Pumps the selected engine's sample (x its output, before the effects); the
// waveform above is drawn at it. Drag up / down in dB, double-click: 0 dB.

bool scGrainBoxPoly::sampleGainKnobRect(ImVec2 pos, float w, float h, ImVec2& min, float& box) const {
    const float z = ofxOceanodeShared::getZoomLevel();
    const float r = 9.0f * z;
    box = 2.0f * r + 8.0f * z;
    min = ImVec2(pos.x + w - box - 3.0f * z, pos.y + h - box - 3.0f * z);
    return w > 4.0f * box && h > 2.0f * box;
}

void scGrainBoxPoly::drawSampleGainKnob(Playhead& ph, ImVec2 pos, float w, float h) {
    ImVec2 knobMin; float knobBox = 0.0f;
    if(!sampleGainKnobRect(pos, w, h, knobMin, knobBox)) return;
    const float z = ofxOceanodeShared::getZoomLevel();
    const float knobR = 9.0f * z;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 after = ImGui::GetCursorScreenPos();
    const std::string key = ph.sampleGain.getEscapedName();
    const float maxGain = ph.sampleGain.getMax(), floorDb = -60.0f;
    auto toDb = [&](float g) { return g > 0.001f ? 20.0f * std::log10(g) : floorDb; };
    ImGui::PushID(key.c_str());
    ImGui::SetCursorScreenPos(knobMin);
    ImGui::InvisibleButton("##gbpGainKnob", ImVec2(knobBox, knobBox));
    const bool kh = ImGui::IsItemHovered(), ka = ImGui::IsItemActive();
    float gainNow = ph.sampleGain.get();
    if(ka && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        const ImGuiIO& io = ImGui::GetIO();
        const float move = io.MouseDelta.x - io.MouseDelta.y;
        if(move != 0.0f) {
            const float db = toDb(gainNow) + move * (io.KeyShift ? 0.02f : 0.15f) / z;
            gainNow = db <= floorDb ? 0.0f : ofClamp(std::pow(10.0f, db / 20.0f), 0.0f, maxGain);
            ph.sampleGain = gainNow;
        }
    }
    if(kh && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { gainNow = 1.0f; ph.sampleGain = 1.0f; }
    if(kh || ka) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    char value[24];
    if(gainNow <= 0.001f) std::snprintf(value, sizeof(value), "-inf dB");
    else std::snprintf(value, sizeof(value), "%+.1f dB", toDb(gainNow));
    if(kh && !ka) ImGui::SetTooltip("Sample Gain: %s\nThe engine's sample gain, before the effects; the waveform shows it.\n"
                                    "Drag up / down (Shift: fine)  |  Double-click: 0 dB  |  Right-click: publish, modulate", value);
    drawPublishedCurrentItemUnderline(key);
    if(ImGui::BeginPopupContextItem(("##PublishToNode_" + key).c_str())) {
        drawNodePublishMenuItems(key);
        ImGui::EndPopup();
    }
    // the dial: -36 dB .. the most, 0 dB marked
    const ImVec2 c(knobMin.x + knobBox * 0.5f, knobMin.y + knobBox * 0.5f);
    const float a0 = 0.75f * (float)M_PI, a1 = 2.25f * (float)M_PI, maxDb = toDb(maxGain);
    auto angleOf = [&](float db) { return a0 + (a1 - a0) * ofClamp((db + 36.0f) / (maxDb + 36.0f), 0.0f, 1.0f); };
    const float av = angleOf(toDb(gainNow)), au = angleOf(0.0f);
    const ImU32 lit = gbpAccent(ph.index, 255);
    dl->AddRectFilled(knobMin, ImVec2(knobMin.x + knobBox, knobMin.y + knobBox), IM_COL32(11, 12, 14, 215), 4.0f * z);
    dl->PathArcTo(c, knobR, a0, a1, 24);
    dl->PathStroke(gbpPal::border, 0, 2.0f * z);
    if(std::abs(av - au) > 0.01f) {
        dl->PathArcTo(c, knobR, std::min(au, av), std::max(au, av), 16);
        dl->PathStroke(lit, 0, 2.0f * z);
    }
    dl->AddLine(ImVec2(c.x + std::cos(au) * (knobR - 1.5f * z), c.y + std::sin(au) * (knobR - 1.5f * z)),
                ImVec2(c.x + std::cos(au) * (knobR + 2.0f * z), c.y + std::sin(au) * (knobR + 2.0f * z)), gbpPal::textDim, 1.0f * z);
    dl->AddCircleFilled(c, knobR - 3.5f * z, kh || ka ? IM_COL32(70, 74, 84, 255) : IM_COL32(48, 51, 59, 255));
    dl->AddLine(ImVec2(c.x + std::cos(av) * 1.5f * z, c.y + std::sin(av) * 1.5f * z),
                ImVec2(c.x + std::cos(av) * (knobR - 1.0f * z), c.y + std::sin(av) * (knobR - 1.0f * z)), gbpPal::handleLight, 1.5f * z);
    // its value beside it while it is not 0 dB, or in hand
    if(ka || kh || std::abs(gainNow - 1.0f) > 0.0005f) {
        const ImVec2 ts = ImGui::CalcTextSize(value);
        const ImVec2 tp(knobMin.x - ts.x - 5.0f * z, c.y - ts.y * 0.5f);
        dl->AddRectFilled(ImVec2(tp.x - 3.0f * z, tp.y - 1.0f * z), ImVec2(tp.x + ts.x + 3.0f * z, tp.y + ts.y + 1.0f * z), IM_COL32(11, 12, 14, 215), 3.0f * z);
        dl->AddText(tp, ka || kh ? gbpPal::handleLight : gbpPal::textDim, value);
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(after);
}

// ── Playhead header row ───────────────────────────────────────────────────────
// Sample source (playheads 2+: Shared = playhead 1's sample, Own = loaded from
// the browser while this tab is selected) and output channels: Channels (0 =
// follow N Chan) and Offset (first output channel), both publishable.

void scGrainBoxPoly::drawPlayheadHeader(Playhead& ph, float /*w*/) {
    float zoom = ofxOceanodeShared::getZoomLevel();
    const float gap = 14.0f * zoom;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Source");
    ImGui::SameLine();
    if(fxMode) {
        // GrainFxBox: every engine records the In port
        const int k = ph.liveSC.empty() ? liveChannels(ph) : (int)ph.liveSC.begin()->second.bufs.size();
        ImGui::TextColored(ImColor(gbpAccent(ph.index, 255)), k > 1 ? "Live input, %d ch" : "Live input", k);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("A rolling recording of the node's In port. Placement Source (Panning):\n"
                              "every input channel recorded and played on its own output;\n"
                              "otherwise the first channel, panned.\n"
                              "Position = delay behind the input: Relative 0..1 = 5 ms .. Len - 5 ms\n"
                              "(Grainless: 0 .. Len); ms / Beats Time Units = the delay itself.");
    } else if(ph.index == 0 && !ph.liveInput) {
        // GrainBox plays samples (the input: GrainFxBox)
        ImGui::TextColored(ImColor(gbpAccent(ph.index, 255)), "Sample (shared)");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("The loaded sample (Shared engines play it too).\nTo process an input: GrainFxBox.");
    } else if(!ph.liveInput) {
        int mode = ph.ownSample ? 1 : 0;
        const char* items[] = {"Shared (Engine 1)", "Own"};
        ImGui::SetNextItemWidth(150.0f * zoom);
        if(ImGui::Combo("##gbpSampleMode", &mode, items, 2)) setOwnSample(ph, mode == 1);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Shared: plays Engine 1's sample.\nOwn: its own sample; with this tab selected,\n"
                              "loading from the browser loads into this engine.");
    } else if(ph.index == 0) {
        // Playhead 1: its sample (shared by the others in Shared mode) or Live
        int mode = ph.liveInput ? 1 : 0;
        const char* items[] = {"Sample (shared)", "Live input"};
        ImGui::SetNextItemWidth(135.0f * zoom);
        if(ImGui::Combo("##gbpSampleMode", &mode, items, 2)) setLiveInput(ph, mode == 1);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Sample: the loaded sample (Shared engines play it too).\n"
                              "Live input: a rolling recording of the node's In port;\n"
                              "Position = delay behind the input: Relative 0..1 = 5 ms .. Len - 5 ms (Grainless: 0 .. Len),\n"
                              "ms / Beats (Time Units, Global tab) = the delay itself.");
    } else {
        int mode = ph.liveInput ? 2 : (ph.ownSample ? 1 : 0);
        const char* items[] = {"Shared (Engine 1)", "Own", "Live input"};
        ImGui::SetNextItemWidth(150.0f * zoom);
        // (a GrainBox from before GrainFxBox, still Live: it can go back to samples)
        if(ImGui::Combo("##gbpSampleMode", &mode, items, 3)) {
            if(mode == 2) setLiveInput(ph, true);
            else { setLiveInput(ph, false); setOwnSample(ph, mode == 1); }
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Shared: plays Engine 1's sample.\nOwn: its own sample; with this tab selected,\n"
                              "loading from the browser loads into this engine.\n"
                              "Live input: a rolling recording of the node's In port (first channel);\n"
                              "Position = delay behind the input: Relative 0..1 = 5 ms .. Len - 5 ms (Grainless: 0 .. Len),\n"
                              "ms / Beats (Time Units, Global tab) = the delay itself (e.g. 500 ms = a\n"
                              "grain delay of 500 ms at pitch 0).");
    }
    if(ph.liveInput) {
        // Live: buffer length + freeze
        ImGui::SameLine(0, 8.0f * zoom);
        const std::string lk = ph.liveLength.getEscapedName();
        ImGui::TextUnformatted("Len");
        drawPublishedCurrentItemUnderline(lk);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f * zoom);
        float len = ph.liveLength.get();
        const bool lb = ph.liveLenBeats.get();
        if(gbpSliderFloat("##gbpLiveLen", &len, 1.0f, lb ? 64.0f : 30.0f, lb ? "%.0f b" : "%.1f s"))
            ph.liveLength.set(lb ? std::round(len) : len);
        drawNodePublishContextMenu(lk);
        ImGui::SameLine(0, 2.0f * zoom);
        if(ImGui::SmallButton(lb ? "b##gbpLenU" : "s##gbpLenU")) ph.liveLenBeats.set(!lb);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Live Length in seconds (s) or beats (b, follows the tempo).\n"
                              "A new length starts an empty buffer.");
        drawNodePublishContextMenu(ph.liveLenBeats.getEscapedName());
        ImGui::SameLine(0, 6.0f * zoom);
        bool gl = ph.grainless.get();
        if(ImGui::Checkbox("Grainless##gbpGl", &gl)) ph.grainless.set(gl);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("A plain delay instead of grains: every playhead is a delay tap.\n"
                              "Position = delay (0 = now, 1 = the whole Live Length, within In / Out;\n"
                              "ms / Beats Time Units: the delay itself). Amp, Pan and their LFOs apply;\n"
                              "a moving Position glides like tape. Pitch, Duration and triggers do nothing.");
        drawNodePublishContextMenu(ph.grainless.getEscapedName(), "Grainless##gbpGl", 0.0f, true);
        if(gl) {
            // how a new delay is reached: Glide (tape slide) / Jump (crossfade)
            ImGui::SameLine(0, 4.0f * zoom);
            ImGui::SetNextItemWidth(62.0f * zoom);
            int dm = ph.delayJump.get() ? 1 : 0;
            const char* dms[] = {"Glide", "Jump"};
            if(ImGui::Combo("##gbpDlyMode", &dm, dms, 2)) ph.delayJump.set(dm == 1);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("How a tap reaches a new delay:\n"
                                  "Glide: slides there like tape (bends the pitch while moving;\n"
                                  "  0 ms = an instant jump, which clicks).\n"
                                  "Jump: a second read head starts at the new delay and the two\n"
                                  "  crossfade: no pitch bend or added gain. For stepped / sequenced\n"
                                  "  positions; a continuous LFO moves in fade-length steps.");
            drawNodePublishContextMenu(ph.delayJump.getEscapedName());
            ImGui::SameLine(0, 2.0f * zoom);
            ImGui::SetNextItemWidth(70.0f * zoom);
            float gt = ph.delayGlide.get();
            if(gbpSliderFloat("##gbpDlyGlide", &gt, 0.0f, 2000.0f, ph.delayJump.get() ? "fade %.0f ms" : "%.0f ms",
                              ImGuiSliderFlags_Logarithmic)) ph.delayGlide.set(gt);
            drawPublishedCurrentItemUnderline(ph.delayGlide.getEscapedName());
            drawNodePublishContextMenu(ph.delayGlide.getEscapedName());
        }
        ImGui::SameLine(0, 6.0f * zoom);
        bool fz = ph.freeze.get();
        if(ImGui::Checkbox("Freeze##gbpFrz", &fz)) ph.freeze.set(fz);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Stop recording: the buffer holds its content");
        drawNodePublishContextMenu(ph.freeze.getEscapedName(), "Freeze##gbpFrz", 0.0f, true);
        // Feedback: the engine's sound (before the node FX) back into its buffer
        ImGui::SameLine(0, 6.0f * zoom);
        ImGui::TextUnformatted("Fb");
        drawPublishedCurrentItemUnderline(ph.feedback.getEscapedName());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(60.0f * zoom);
        {
            float fbv = ph.feedback.get();
            if(gbpSliderFloat("##gbpFb", &fbv, 0.0f, 1.1f, "%.2f")) ph.feedback.set(fbv);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
                ImGui::SetTooltip("Feedback: this engine's sound (before the node FX) is recorded again\n"
                                  "with the input, so it comes back around: repeats (Grainless), pitch\n"
                                  "spirals (Pitch), smearing stutters. Soft-saturated: above 1 it builds\n"
                                  "and thickens instead of exploding. Freeze stops it (nothing recorded).");
            drawNodePublishContextMenu(ph.feedback.getEscapedName());
        }
        ImGui::SameLine(0, 2.0f * zoom);
        ImGui::SetNextItemWidth(56.0f * zoom);
        {
            float tv = ph.fbTone.get();
            const char* tl = tv < 0.45f ? "dark" : tv > 0.55f ? "thin" : "tone";
            if(gbpSliderFloat("##gbpFbT", &tv, 0.0f, 1.0f, tl)) ph.fbTone.set(tv);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
                ImGui::SetTooltip("Feedback tone: left = darker every pass (lowpass), middle = untouched,\n"
                                  "right = thinner every pass (highpass)");
            drawPublishedCurrentItemUnderline(ph.fbTone.getEscapedName());
            drawNodePublishContextMenu(ph.fbTone.getEscapedName());
        }
    }

    // Playheads (simultaneous grain streams of this engine)
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted("Playheads");
    drawPublishedCurrentItemUnderline(ph.numPlayheads.getEscapedName());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70.0f * zoom);
    {
        int np = ph.numPlayheads.get();
        if(ImGui::SliderInt("##gbpPhNum", &np, 1, MAX_VOICES)) ph.numPlayheads.set(np);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Simultaneous playheads of this engine (1..%d), each with its own grain stream.\n"
                              "Playhead i reads value i of every per-playhead parameter (Position, Pan,\n"
                              "Pitch, Duration, Amp, Chance, jitters...): connect a vector of that size\n"
                              "(e.g. an oscillator + indexer) to move them independently; a single value\n"
                              "applies to all. The engine's LFOs are added to every playhead.", MAX_VOICES);
        drawNodePublishContextMenu(ph.numPlayheads.getEscapedName());
    }

    // Channels / Offset
    const int N   = std::max(1, std::min(MAX_CHANNELS, numChannelsP.get()));
    const int off = phOffset(ph);
    const int nv  = phChannels(ph);
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted("Channels");
    drawPublishedCurrentItemUnderline(ph.channels.getEscapedName());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80.0f * zoom);
    int c = ph.channels.get();
    if(ImGui::SliderInt("##gbpPhCh", &c, 0, MAX_CHANNELS, c == 0 ? "Node" : "%d")) ph.channels.set(c);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Speakers of this engine (Node = follow N Chan).\nIts playheads are panned over them with Pan.");
    drawNodePublishContextMenu(ph.channels.getEscapedName());
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted("Offset");
    drawPublishedCurrentItemUnderline(ph.chanOffset.getEscapedName());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70.0f * zoom);
    int o = ph.chanOffset.get();
    if(ImGui::SliderInt("##gbpPhOff", &o, 0, MAX_CHANNELS - 1)) ph.chanOffset.set(o);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("First output channel of this engine");
    drawNodePublishContextMenu(ph.chanOffset.getEscapedName());
    ImGui::SameLine(0, gap);
    ImGui::PushStyleColor(ImGuiCol_Text, gbpPal::textDim);
    if(nv == 1) ImGui::Text("out %d of %d", off + 1, N);
    else        ImGui::Text("outs %d-%d of %d", off + 1, off + nv, N);
    ImGui::PopStyleColor();

    // Mute / Solo: the same parameters as the Global tab's M / S row
    ImGui::SameLine(0, gap);
    auto toggleBtn = [&](const char* lbl, ofParameter<bool>& b, ImU32 onCol, const char* tip) {
        const bool on = b.get();
        if(on) ImGui::PushStyleColor(ImGuiCol_Button, onCol);
        if(ImGui::Button(lbl, ImVec2(ImGui::GetFrameHeight() * 1.2f, 0))) b.set(!on);
        if(on) ImGui::PopStyleColor();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        drawPublishedCurrentItemUnderline(b.getEscapedName());
        drawNodePublishContextMenu(b.getEscapedName());
    };
    toggleBtn("M##phMute", ph.mute, gbpAccent(ph.index, 150, 0.6f), "Mute this engine");
    ImGui::SameLine(0, 2.0f * zoom);
    toggleBtn("S##phSolo", ph.solo, gbpAccent(ph.index, 200, 0.9f), "Solo: only soloed engines sound");

    if(ph.liveInput) {
        if(!fxMode) {   // GrainFxBox: next to the FX button (header)
            bool freeze=ph.freezeOnGate.get();
            if(ImGui::Checkbox("Freeze on Gate",&freeze))ph.freezeOnGate=freeze;
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Pause recording while Gate is active. Route a Ramp to Pos to scan or loop the captured audio.");
            drawNodePublishContextMenu(ph.freezeOnGate.getEscapedName());
            if(!ph.grainless.get())ImGui::SameLine();
        }
        if(!ph.grainless.get()) {
            bool follow=ph.followScanPitch.get();
            if(ImGui::Checkbox("Follow scan pitch",&follow))ph.followScanPitch=follow;
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Grain rate and direction follow movement of Pos, like tape. Off preserves independent grain Pitch.");
            drawNodePublishContextMenu(ph.followScanPitch.getEscapedName());
        }
    }
    ImGui::Spacing();
}

// ── Global tab: waveform overlay ─────────────────────────────────────────────
// The shared sample in neutral grey; a playhead with its own sample adds its
// waveform lightly tinted in its accent. Every playhead's region (band + in/out
// lines, numbered), grains and position cursors in its accent. View only.

void scGrainBoxPoly::drawGlobalWaveform(ImDrawList* dl, ImVec2 pos, float w, float h) {
    if(!ImGui::IsRectVisible(pos, ImVec2(pos.x + w, pos.y + h)) && !ImGui::IsItemActive()) return;
    float zoom = ofxOceanodeShared::getZoomLevel();
    const ImVec2 end(pos.x + w, pos.y + h);
    const float visStart = waveScroll;
    const float visW     = std::max(0.0001f, 1.0f / waveZoom);
    const float midY     = pos.y + h * 0.5f;
    auto xOf = [&](float norm) { return pos.x + (norm - visStart) / visW * w; };

    dl->AddRectFilled(pos, end, gbpPal::canvas, 3.0f * zoom);
    dl->AddLine(ImVec2(pos.x, midY), ImVec2(end.x, midY), gbpPal::grid);

    // Regions (bands first, so everything else draws over them)
    for(auto& p : playheads) {
        float x0 = std::max(pos.x, xOf(relToDisplay(*p, inRelOf(*p))));
        float x1 = std::min(end.x, xOf(relToDisplay(*p, outRelOf(*p))));
        if(x1 > x0) dl->AddRectFilled(ImVec2(x0, pos.y), ImVec2(x1, end.y), gbpAccent(p->index, 10));
    }

    // Grains of every playhead
    std::vector<GbpGrainRect> grainRects;
    for(const auto& gh : grainHighlights) {
        if(gh.playhead < 0 || gh.playhead >= (int)playheads.size()) continue;
        if(playheads[gh.playhead]->liveInput && playheads[gh.playhead]->grainless.get()) continue;   // tap line (below)
        const SampleData& sd = sampleOf(*playheads[gh.playhead]);
        const float bufDur = sd.durationSecs > 0.0f ? sd.durationSecs : 1.0f;
        float x  = xOf(relToDisplay(*playheads[gh.playhead], gh.position));
        float wd = std::max(2.0f * zoom, std::min(w, gh.duration / bufDur / visW * w));
        float x2 = std::min(end.x, x + wd);
        if(x2 <= pos.x || x >= end.x) continue;
        float alpha = (gh.lifeTime / gh.maxLife) * (0.3f + 0.7f * gh.amp);
        grainRects.push_back({std::max(pos.x, x), x2, alpha * 100.0f / 255.0f, gh.playhead, gh.channel});
    }
    {   // dense grains: a wash the waveforms stay readable over
        const float k = gbpGrainDensityScale(grainRects, pos.x, w, 0.35f);
        for(const auto& r : grainRects)
            dl->AddRectFilled(ImVec2(r.x0, pos.y), ImVec2(r.x1, end.y),
                              gbpAccent(r.playhead, (int)(r.alpha * k * 255.0f), gbpVoiceBrightness(r.channel)));
    }

    // Waveforms: shared one neutral, own ones tinted
    auto drawPeaks = [&](const SampleData& sd, ImU32 col) {
        if(sd.peaks.empty()) return;
        sd.waveformMesh.draw(dl, std::array<double, 8>{pos.x, pos.y, w, h, visStart, visW,
            (double)col, 1}, sd.waveformRevision, [&] {
            const int bins = (int)sd.peaks.size();
            for(int i = 0; i < (int)w; i++) {
                float norm = visStart + ((float)i / w) * visW;
                const int b = std::max(0, std::min(bins - 1, (int)(norm * bins)));
                float peak = sd.peaks[b];
                float low  = sd.lows.empty() ? -peak : sd.lows[std::min(b, (int)sd.lows.size() - 1)];
                if(sd.lows.empty() && peak <= 0.0f) continue;
                if(peak <= low) { peak += 0.002f; low -= 0.002f; }
                dl->AddLine(ImVec2(pos.x + i, midY - peak * h * 0.45f), ImVec2(pos.x + i, midY - low * h * 0.45f), col);
            }
        });
    };
    // Every waveform at the same alpha, in its playhead's accent. The shared
    // sample is playhead 1's: drawn once in its blue accent, also when other
    // playheads share it (their regions, cursors and grains keep their colours).
    {
        bool mainUsed = false;
        for(auto& p : playheads) mainUsed = mainUsed || &sampleOf(*p) == &mainSample;
        if(mainUsed) drawPeaks(mainSample, gbpAccent(0, gbpPal::waveAlpha));
    }
    for(auto& p : playheads) {
        if(p->liveInput)                          drawPeaks(p->live, gbpAccent(p->index, gbpPal::waveAlpha));
        else if(p->index > 0 && p->ownSample)     drawPeaks(p->own,  gbpAccent(p->index, gbpPal::waveAlpha));
    }

    // Position cursors + in/out lines, numbered at the top
    for(auto& p : playheads) {
        const float pIn = inRelOf(*p), pSpan = std::max(0.001f, outRelOf(*p) - pIn);
        const int nv = phVoices(*p);
        const auto positions = posSend(*p, nv);       // as sent (any time unit, + global offset)
        for(int i = 0; i < nv; i++) {
            float pp = positions.empty() ? 0.0f : positions[i % (int)positions.size()];
            pp       = std::max(0.0f, std::min(1.0f, pp));
            float x  = xOf(relToDisplay(*p, i<int(p->audiblePositions.size()) && p->audiblePositions[i]>=0?p->audiblePositions[i]:pIn + pp * pSpan));
            if(x < pos.x || x > end.x) continue;
            dl->AddLine(ImVec2(x, pos.y), ImVec2(x, end.y), gbpAccent(p->index, 110, gbpVoiceBrightness(i)), 1.0f * zoom);
        }
        const ImU32 lc = gbpAccent(p->index, 170);
        for(float v : {inRelOf(*p), outRelOf(*p)}) {
            float x = xOf(relToDisplay(*p, v));
            if(x < pos.x || x > end.x) continue;
            dl->AddLine(ImVec2(x, pos.y), ImVec2(x, end.y), lc, 1.0f * zoom);
        }
        float xi = xOf(relToDisplay(*p, inRelOf(*p)));
        if(xi >= pos.x && xi <= end.x) {
            std::string num = ofToString(p->index + 1);
            dl->AddText(ImVec2(xi + 3.0f * zoom, pos.y + (4.0f + 14.0f * p->index) * zoom), lc, num.c_str());
        }
    }

    // Grainless delay taps: pink lines over everything (see drawWaveformPanel)
    for(const auto& gh : grainHighlights) {
        if(gh.playhead < 0 || gh.playhead >= (int)playheads.size()) continue;
        Playhead& gp = *playheads[gh.playhead];
        if(!(gp.liveInput && gp.grainless.get())) continue;
        const float x = xOf(relToDisplay(gp, gh.position));
        if(x < pos.x || x > end.x) continue;
        const float a = std::max(0.0f, std::min(1.0f, gh.lifeTime / gh.maxLife));
        dl->AddLine(ImVec2(x, pos.y), ImVec2(x, end.y), IM_COL32(255, 90, 190, (int)(70 + 185 * a)), 2.0f * zoom);
    }

    // Label + border (+ drop feedback: the shared sample)
    {
        std::string label = mainSample.path.empty() ? std::string("no file loaded")
                                                   : std::filesystem::path(mainSample.path).filename().string();
        label = "All engines   ·   " + label;
        ImVec2 ts = ImGui::CalcTextSize(label.c_str());
        dl->AddText(ImVec2(end.x - ts.x - 6.0f * zoom, pos.y + 4.0f * zoom), gbpPal::textDim, label.c_str());
    }
    const bool dropHover = browser.isDraggingFile() &&
                           ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    dl->AddRect(pos, end, dropHover ? gbpPal::handleLight : gbpPal::border, 3.0f * zoom, 0,
                dropHover ? 2.0f * zoom : 1.0f);
    if(dropHover) {
        const char* msg = "Drop to load the shared sample (Engine 1)";
        ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(pos.x + (w - ts.x) * 0.5f, midY - ts.y * 0.5f), gbpPal::handleLight, msg);
    }
}

void scGrainBoxPoly::drawGlobalPanel(float w) {
    float zoom = ofxOceanodeShared::getZoomLevel();
    float m    = 6.0f * zoom;
    float lw   = 70.0f * zoom;

    // Label | slider with the Publish to Node menu (scalar float parameter)
    auto slider = [&](const char* label, const char* id, ofParameter<float>& p, float width,
                      const char* fmt = "%.2f", ImGuiSliderFlags flags = 0) {
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted(label);
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(lw);
        ImGui::SetNextItemWidth(std::max(40.0f * zoom, width - lw - m));
        float v = p.get();
        if(gbpSliderFloat(id, &v, p.getMin(), p.getMax(), fmt, flags, &p == &transposeP)) p.set(v);
        drawModulationOverlay(key, v, p.getMin(), p.getMax(), (flags & ImGuiSliderFlags_Logarithmic) != 0);
        drawNodePublishContextMenu(key);
    };

    // ── Global controls (left) | Engines mute / solo (right), one row ──────
    const float engW  = std::max(150.0f * zoom, w * 0.3f);   // Engines column
    const float gW    = w - engW - m;                        // Global column
    const float colW = (gW - 2.0f * m) / 3.0f;
    const float rowH = ImGui::GetFrameHeightWithSpacing() + 4.0f * zoom;
    ImGui::BeginGroup();
    gbpSectionHeader("Global", gW - m, zoom);
    auto cell = [&](const char* id, const char* label, const char* sid, ofParameter<float>& p,
                    const char* fmt, ImGuiSliderFlags flags, const char* tip, bool last) {
        ImGui::BeginChild(id, ImVec2(colW, rowH), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        slider(label, sid, p, colW, fmt, flags);
        if(ImGui::IsItemHovered() && !ImGui::IsItemActive())
            ImGui::SetTooltip("%s\nShift+drag: fine (10x slower)%s", tip,
                              &p == &transposeP ? "\nCtrl/Cmd+drag (after starting it): whole semitones" : "");
        ImGui::EndChild();
        if(!last) ImGui::SameLine(0, m);
    };
    cell("##gbpGc0", "Transpose", "##gbpTr",  transposeP, "%.1f st", 0,
         "Added to every engine's pitch (semitones)", false);
    cell("##gbpGc2", "Speed",     "##gbpSpd", speedP,     "x%.3f",   ImGuiSliderFlags_Logarithmic,
         "Multiplies every auto-trigger rate (1 = as set)", true);
    const char* offFmt = timeUnitsCur == 1 ? "%+.0f ms" : timeUnitsCur == 2 ? "%+.2f b" : "%+.3f";
    cell("##gbpGc3", "Position",  "##gbpGPos", gPosP,     offFmt,    0,
         "Added to every engine's Position (the result is clipped to its region in SC)", false);
    cell("##gbpGc4", "Duration",  "##gbpGDur", gDurP,     offFmt,    0,
         "Added to every engine's Duration (the result is clipped to its region in SC)", false);
    cell("##gbpGc5", "Chance",    "##gbpGChc", gChanceP,  "%+.3f",   0,
         "Added to every engine's Chance", true);
    {   // Time units of the time-dependent parameters
        static const char* units[3] = {"Relative (0..1)", "ms", "Beats"};
        const std::string key = timeUnitsP.getEscapedName();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Time Units");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.0f * zoom);
        int tu = std::max(0, std::min(2, timeUnitsP.get()));
        if(ImGui::Combo("##gbpTimeUnits", &tu, units, 3)) timeUnitsP.set(tu);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Units of Position, Duration, In / Out, Pos / Dur jitter, the Pos / Dur LFO\n"
                              "strength and the global Position / Duration offsets.\n"
                              "Relative: 0..1 of the sample (Position / Duration: of the region).\n"
                              "ms / Beats: file engines: In / Out from the file start, Position from In;\n"
                              "Live engines: Position (and In / Out) = delay behind the live input.\n"
                              "Switching converts the values (no jump). Beats follow the node / transport tempo.");
        drawNodePublishContextMenu(key);
    }
    ImGui::EndGroup();
    const float globalH = ImGui::GetItemRectSize().y;
    ImGui::SameLine(0, m);

    // ── Mute / Solo (wraps onto more lines when there are many engines) ──
    ImGui::BeginChild("##gbpEngines", ImVec2(engW - m, globalH), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    gbpSectionHeader("Engines", engW - m, zoom);
    const float engItemW = ImGui::CalcTextSize("8").x + 4.0f * zoom
                         + 2.0f * ImGui::GetFrameHeight() * 1.2f + 2.0f * zoom;
    for(auto& p : playheads) {
        ImGui::PushID(p->index);
        if(p->index > 0) {
            ImGui::SameLine(0, 14.0f * zoom);
            if(ImGui::GetContentRegionAvail().x < engItemW) ImGui::NewLine();
        }
        ImGui::PushStyleColor(ImGuiCol_Text, gbpAccent(p->index, 255));
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%d", p->index + 1);
        ImGui::PopStyleColor();
        ImGui::SameLine(0, 4.0f * zoom);
        auto toggleBtn = [&](const char* lbl, ofParameter<bool>& b, ImU32 onCol, const char* tip) {
            const bool on = b.get();
            if(on) ImGui::PushStyleColor(ImGuiCol_Button, onCol);
            if(ImGui::Button(lbl, ImVec2(ImGui::GetFrameHeight() * 1.2f, 0))) b.set(!on);
            if(on) ImGui::PopStyleColor();
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
            drawPublishedCurrentItemUnderline(b.getEscapedName());
            drawNodePublishContextMenu(b.getEscapedName());
        };
        toggleBtn("M", p->mute, gbpAccent(p->index, 150, 0.6f), "Mute this engine");
        ImGui::SameLine(0, 2.0f * zoom);
        toggleBtn("S", p->solo, gbpAccent(p->index, 200, 0.9f), "Solo: only soloed engines sound");
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::Spacing();
    // (Master: the header; Morph: the snapshot bar; the effects: their own tab)
}

void scGrainBoxPoly::drawEqSection(float w, float h) {
    float zoom = ofxOceanodeShared::getZoomLevel();

    // Parameters → editor
    for(int b = 0; b < 5; b++)
        eqEditor.bands[b] = { eqFreqP[b].get(), eqGainP[b].get(), eqShapeP[b].get() };
    eqEditor.dbRange   = 24.0f;
    eqEditor.gainLimit = eqGainP[0].getMax();
    eqEditor.qMin = 0.1f;  eqEditor.qMax = 20.0f;
    eqEditor.slopeMin = 0.1f; eqEditor.slopeMax = 4.0f;
    if(eqCurveDirty) {
        float sr = (float)scPreferences().hardwareSampleRate;
        for(auto* sm : allServers)
            if(sm && sm->getServer()) { sr = (float)serverManager::getSampleRateForServer(sm->getServer()); break; }
        eqEditor.recompute(sr > 0.0f ? sr : 48000.0f);
        eqCurveDirty = false;
    }

    // Palette colours
    static scEQEditor::Colors col = [] {
        scEQEditor::Colors c = scEQEditor::defaultColors();
        c.bg = gbpPal::canvas;  c.border = gbpPal::border;
        c.gridLine = gbpPal::grid;  c.dbGridLine = gbpPal::grid;
        c.gridText = gbpPal::textDim;  c.dbGridText = gbpPal::textDim;
        c.zeroGrid = gbpPal::gridStrong;  c.zeroLine = gbpPal::gridStrong;
        c.curve = gbpPal::wave;  c.fft = gbpPal::grid;
        for(auto& bm : c.bandMarker) bm = gbpPal::grid;
        c.handle = gbpPal::wave;  c.handleActive = gbpPal::handleLight;
        return c;
    }();

    // Right-click a band handle: its Freq / Gain / Q (Slope) values + publish items
    eqEditor.bandMenu = [this](int b) {
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        drawNodePublishMenuItems(eqFreqP[b].getEscapedName(),  true,  "Freq (Hz)");
        drawNodePublishMenuItems(eqGainP[b].getEscapedName(),  false, "Gain (dB)");
        drawNodePublishMenuItems(eqShapeP[b].getEscapedName(), false,
                                 scEQEditor::isShelf(b) ? "Slope" : "Q");
    };

    const bool off = !fxOnP[FX_EQ].get();
    if(off) ImGui::BeginDisabled();
    if(eqEditor.draw(std::max(120.0f * zoom, w), std::max(60.0f * zoom, h), col, !off,
                     nullptr, 0, "##gbpEqCurve")) {
        for(int b = 0; b < 5; b++) {
            eqFreqP[b].set (eqEditor.bands[b].freqHz);
            eqGainP[b].set (eqEditor.bands[b].gainDb);
            eqShapeP[b].set(eqEditor.bands[b].shape);
        }
    }
    if(off) ImGui::EndDisabled();
}

void scGrainBoxPoly::drawFxPanel(float w) {
    float zoom = ofxOceanodeShared::getZoomLevel();
    float m    = 6.0f * zoom;
    float lw   = 62.0f * zoom;
    // PolyComb's Effects tab: one row EQ | Blur | Echo | Reverb (a quarter
    // each), the Compressor below (transfer curve, reduction, controls)
    const float colW  = (w - 3.0f * m) / 4.0f;
    const float halfW = colW;
    // Narrow columns: label above the slider, so the slider keeps its width
    const bool  stacked = colW - lw - m < 70.0f * zoom;
    // Height from the actual row count (Reverb: header + 7 sliders), so no
    // row is ever clipped at any window size / zoom
    const int   revRows = 12;
    const float rowH    = ImGui::GetFrameHeightWithSpacing()
                        + (stacked ? ImGui::GetTextLineHeightWithSpacing() : 0.0f);
    const float colH    = ImGui::GetFrameHeightWithSpacing() + revRows * rowH
                        + ImGui::GetStyle().WindowPadding.y * 2.0f + 6.0f * zoom;

    auto slider = [&](const char* label, const char* id, ofParameter<float>& p,
                      const char* fmt = "%.2f", ImGuiSliderFlags flags = 0) {
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted(label);
        drawPublishedCurrentItemUnderline(key);
        if(stacked) ImGui::SetNextItemWidth(std::max(40.0f * zoom, colW - m));
        else {
            ImGui::SameLine(lw);
            ImGui::SetNextItemWidth(std::max(40.0f * zoom, colW - lw - m));
        }
        float v = p.get();
        if(gbpSliderFloat(id, &v, p.getMin(), p.getMax(), fmt, flags)) p.set(v);
        drawModulationOverlay(key, v, p.getMin(), p.getMax(), (flags & ImGuiSliderFlags_Logarithmic) != 0);
        drawNodePublishContextMenu(key);
    };
    // Status of a stage on the first server: active, waiting for its defs
    auto status = [&](int stage) -> std::string {
        if(!fxOnP[stage].get()) return "";
        for(auto& [srv, st] : fx)
            if(std::find(st.plan.begin(), st.plan.end(), stage) != st.plan.end()) return "";
        if(fx.empty()) return "";                  // graph not built (not connected)
        return "loading SynthDefs...";
    };
    auto header = [&](int stage, const char* title, const char* id) {
        bool on = fxOnP[stage].get();
        if(ImGui::Checkbox(id, &on)) fxOnP[stage].set(on);
        drawNodePublishContextMenu(fxOnP[stage].getEscapedName(), id, 0.0f, true);
        ImGui::SameLine();
        ImGui::TextUnformatted(title);
        const std::string st = status(stage);
        if(!st.empty()) {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, gbpPal::textDim);
            ImGui::TextUnformatted(st.c_str());
            ImGui::PopStyleColor();
        }
    };

    // EQ: On + Mix, then the curve editor (drag the band handles)
    if(ImGui::BeginChild("##gbpFxEq", ImVec2(halfW, colH), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    header(FX_EQ, "EQ", "On##fxeq");
    ImGui::SameLine(0, 2.0f * m);
    {
        if(!fxOnP[FX_EQ].get()) ImGui::BeginDisabled();
        const std::string key = eqMixP.getEscapedName();
        ImGui::TextUnformatted("Mix");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::max(50.0f * zoom, halfW * 0.25f));
        float v = eqMixP.get();
        if(gbpSliderFloat("##eqmix", &v, eqMixP.getMin(), eqMixP.getMax(), "%.2f")) eqMixP.set(v);
        drawNodePublishContextMenu(key);
        if(!fxOnP[FX_EQ].get()) ImGui::EndDisabled();
    }
    drawEqSection(halfW - 4.0f * zoom, colH - ImGui::GetCursorPosY() - 8.0f * zoom);
    }
    ImGui::EndChild();
    ImGui::SameLine(0, m);

    if(ImGui::BeginChild("##gbpFxBlur", ImVec2(colW, colH), false, ImGuiWindowFlags_NoScrollbar)) {
    header(FX_BLUR, "Blur", "On##fxblur");
    if(!fxOnP[FX_BLUR].get()) ImGui::BeginDisabled();
    slider("Amount",   "##blamt", blurAmountP);
    slider("Time",     "##bltim", blurTimeP,    "%.1f ms", ImGuiSliderFlags_Logarithmic);
    slider("Density",  "##blden", blurDensityP);
    slider("Spread",   "##blspr", blurSpreadP);
    slider("Low Cut",  "##bllc",  blurLowCutP,  "%.0f Hz", ImGuiSliderFlags_Logarithmic);
    slider("High Cut", "##blhc",  blurHighCutP, "%.0f Hz", ImGuiSliderFlags_Logarithmic);
    slider("Mix",      "##blmix", blurMixP);
    if(!fxOnP[FX_BLUR].get()) ImGui::EndDisabled();
    if(ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered())
        ImGui::SetTooltip("Smears attacks through eight allpasses: Amount = how many, Time = the shortest,\n"
                          "Density = their tails. No echo, no feedback.");
    }
    ImGui::EndChild();
    ImGui::SameLine(0, m);

    if(ImGui::BeginChild("##gbpFxEcho", ImVec2(colW, colH), false, ImGuiWindowFlags_NoScrollbar)) {
    header(FX_ECHO, "Echo", "On##fxecho");
    if(!fxOnP[FX_ECHO].get()) ImGui::BeginDisabled();
    {   // Delay: seconds, or a note value (b) that follows the tempo
        const bool beats = echoBeatsP.get();
        auto& p = beats ? echoBeatValP : echoDelayP;
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted("Delay");
        drawPublishedCurrentItemUnderline(key);
        const float bW = 18.0f * zoom;
        const float sw = stacked ? std::max(40.0f * zoom, colW - m - bW - 2.0f * zoom)
                                 : std::max(40.0f * zoom, colW - lw - m - bW - 2.0f * zoom);
        if(!stacked) ImGui::SameLine(lw);
        if(ImGui::Button(beats ? "b##ecu" : "s##ecu", ImVec2(bW, 0))) echoBeatsP.set(!beats);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Delay in seconds (s) or as a note value (b, follows the tempo; max 4 s)");
        drawNodePublishContextMenu(echoBeatsP.getEscapedName());
        ImGui::SameLine(0, 2.0f * zoom);
        ImGui::SetNextItemWidth(sw);
        if(beats) {
            int k = gbpNearestNote(echoBeatValP.get());
            if(ImGui::SliderInt("##ecdelb", &k, 0, kGbpNoteCount - 1, kGbpNotes[k].name, ImGuiSliderFlags_AlwaysClamp))
                echoBeatValP.set(kGbpNotes[k].beats);
        } else {
            float v = echoDelayP.get();
            if(gbpSliderFloat("##ecdel", &v, echoDelayP.getMin(), echoDelayP.getMax(), "%.3f s", ImGuiSliderFlags_Logarithmic))
                echoDelayP.set(v);
        }
        drawNodePublishContextMenu(key);
    }
    slider("Feed",   "##ecfb",  echoFeedP);
    slider("Cutoff", "##eccut", echoCutoffP, "%.0f (note)");
    {   // filter type (echo.scd's dropdown)
        static const char* echoFilters[4] = {"LowPass", "HighPass", "BandPass", "PeakEQ"};
        const std::string key = echoFilterP.getEscapedName();
        ImGui::TextUnformatted("Filter");
        drawPublishedCurrentItemUnderline(key);
        if(stacked) ImGui::SetNextItemWidth(std::max(40.0f * zoom, colW - m));
        else {
            ImGui::SameLine(lw);
            ImGui::SetNextItemWidth(std::max(40.0f * zoom, colW - lw - m));
        }
        int ft = std::max(0, std::min(3, echoFilterP.get()));
        if(ImGui::Combo("##ecflt", &ft, echoFilters, 4)) echoFilterP.set(ft);
        drawNodePublishContextMenu(key);
    }
    slider("Reso",   "##ecres", echoResonanceP);
    slider("Ping-pong", "##ecpp", echoPingPongP);
    slider("Mix",    "##ecmix", echoMixP);
    if(!fxOnP[FX_ECHO].get()) ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ImGui::SameLine(0, m);

    if(ImGui::BeginChild("##gbpFxRev", ImVec2(colW, colH), false, ImGuiWindowFlags_NoScrollbar)) {
    header(FX_REVERB, "Reverb", "On##fxrev");
    if(!fxOnP[FX_REVERB].get()) ImGui::BeginDisabled();
    slider("Size",     "##rvsize", revSizeP,     "%.1f");
    slider("Decay",    "##rvdec",  revDecayP,    "%.2f s", ImGuiSliderFlags_Logarithmic);
    slider("Predelay", "##rvpre",  revPredelayP, "%.0f ms");
    slider("Lowpass",  "##rvlp",   revLowpassP,  "%.0f Hz", ImGuiSliderFlags_Logarithmic);
    slider("Position", "##rvpos",  revPositionP, "%.2f");
    slider("Spread",   "##rvspr",  revSpreadP,   "%+.2f");
    slider("Hi Damp",  "##rvhd",   revHiDampP,   "%.1f dB");
    slider("Lo Damp",  "##rvld",   revLoDampP,   "%.1f dB");
    slider("Mod Rate", "##rvmr",   revModRateP,  "%.3f Hz", ImGuiSliderFlags_Logarithmic);
    slider("Spin",     "##rvspn",  revSpinP,     "%.2f");
    slider("Wander",   "##rvwan",  revWanderP,   "%.2f");
    slider("Mix",      "##rvmix",  revMixP);
    if(!fxOnP[FX_REVERB].get()) ImGui::EndDisabled();
    }
    ImGui::EndChild();

    // ── Compressor (MixerPro's): transfer curve + gain reduction | controls ──
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    header(FX_COMP, "Compressor", "On##fxcomp");
    const bool enabled = fxOnP[FX_COMP].get();
    {
        const float side = std::min(colW - 20.0f * zoom, 180.0f * zoom);
        const ImVec2 p0 = ImGui::GetCursorScreenPos(), p1(p0.x + side, p0.y + side);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, p1, gbpPal::canvas, 3.0f * zoom);
        auto px = [&](float db) { return p0.x + (db + 60.0f) / 60.0f * side; };
        auto py = [&](float db) { return p1.y - (ofClamp(db, -60.0f, 0.0f) + 60.0f) / 60.0f * side; };
        for(int g = -48; g < 0; g += 12) {
            dl->AddLine(ImVec2(px(g), p0.y), ImVec2(px(g), p1.y), IM_COL32(45, 45, 52, 255));
            dl->AddLine(ImVec2(p0.x, py(g)), ImVec2(p1.x, py(g)), IM_COL32(45, 45, 52, 255));
        }
        dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p0.y), IM_COL32(70, 70, 80, 255));
        const float thr = compThresholdP.get(), knee = std::max(0.01f, compKneeP.get());
        const float slope = 1.0f - 1.0f / std::max(1.0f, compRatioP.get());
        auto grAt = [&](float x) {
            const float over = x - thr, xk = ofClamp(over + knee * 0.5f, 0.0f, knee);
            return std::min(40.0f, slope * (xk * xk / (2.0f * knee) + std::max(0.0f, over - knee * 0.5f)));
        };
        const float makeup = compMakeupP.get() + (compAutoP.get() ? 0.5f * grAt(0.0f) : 0.0f);
        const ImU32 col = IM_COL32(255, 190, 90, 255);
        ImVec2 prev;
        for(int i = 0; i <= 120; i++) {
            const float x = -60.0f + i * 0.5f;
            const ImVec2 pt(px(x), py(enabled ? x - grAt(x) + makeup : x));
            if(i) dl->AddLine(prev, pt, col, 2.0f * zoom);
            prev = pt;
        }
        dl->AddLine(ImVec2(px(thr), p0.y), ImVec2(px(thr), p1.y), IM_COL32(255, 190, 90, 70));
        dl->AddText(ImVec2(p0.x + 4.0f * zoom, p0.y + 2.0f * zoom), gbpPal::textDim, "out");
        dl->AddText(ImVec2(p1.x - 18.0f * zoom, p1.y - 16.0f * zoom), gbpPal::textDim, "in");
        ImGui::Dummy(ImVec2(side, side));
        ImGui::SameLine(0, 6.0f * zoom);
        const ImVec2 g0 = ImGui::GetCursorScreenPos();
        const float gr = enabled ? compGr : 0.0f;
        dl->AddRectFilled(g0, ImVec2(g0.x + 10.0f * zoom, g0.y + side), gbpPal::canvas, 2.0f * zoom);
        dl->AddRectFilled(g0, ImVec2(g0.x + 10.0f * zoom, g0.y + side * ofClamp(gr / 24.0f, 0.0f, 1.0f)),
                          IM_COL32(255, 200, 80, 255), 2.0f * zoom);
        for(int g = 6; g < 24; g += 6)
            dl->AddLine(ImVec2(g0.x, g0.y + side * g / 24.0f), ImVec2(g0.x + 10.0f * zoom, g0.y + side * g / 24.0f),
                        IM_COL32(60, 60, 68, 255));
        ImGui::Dummy(ImVec2(10.0f * zoom, side));
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Gain reduction %.1f dB (scale 0..24 dB)", gr);
    }
    ImGui::SameLine(0, 2.0f * m);
    if(!enabled) ImGui::BeginDisabled();
    ImGui::BeginGroup();
    slider("Threshold", "##cpthr", compThresholdP, "%.1f dB");
    slider("Ratio",     "##cprat", compRatioP,     "%.1f : 1", ImGuiSliderFlags_Logarithmic);
    slider("Knee",      "##cpkn",  compKneeP,      "%.1f dB");
    slider("Makeup",    "##cpmk",  compMakeupP,    "%.1f dB");
    {
        bool v = compAutoP.get();
        if(ImGui::Checkbox("Auto makeup##cpauto", &v)) compAutoP.set(v);
        drawNodePublishContextMenu(compAutoP.getEscapedName());
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, 2.0f * m);
    ImGui::BeginGroup();
    slider("Attack",   "##cpatk", compAttackP,  "%.1f ms", ImGuiSliderFlags_Logarithmic);
    slider("Release",  "##cprel", compReleaseP, "%.0f ms", ImGuiSliderFlags_Logarithmic);
    slider("Peak/RMS", "##cprms", compRmsP);
    slider("SC HPF",   "##cphpf", compHpfP,     "%.0f Hz", ImGuiSliderFlags_Logarithmic);
    slider("Mix",      "##cpmix", compMixP);
    ImGui::EndGroup();
    if(!enabled) ImGui::EndDisabled();
    ImGui::PushStyleColor(ImGuiCol_Text, gbpPal::textDim);
    ImGui::TextUnformatted("Engines -> Compressor -> EQ -> Blur -> Echo -> Reverb");
    ImGui::PopStyleColor();
}

// ── Envelope panel ────────────────────────────────────────────────────────────
// Self-contained: curve display (top) + Attack/Release/Shape sliders (bottom).

void scGrainBoxPoly::drawEnvelopePanel(Playhead& ph, float w, float h) {
    float zoom = ofxOceanodeShared::getZoomLevel();
    float m    = 8.0f * zoom;   // inner margin
    // Clamp to actual available content width so drawing never overflows the right margin
    w = std::min(w, ImGui::GetContentRegionAvail().x);

    float curveH  = 100.0f * zoom;   // fixed, not derived from available h

    // ── Shape: Custom (attack / release / tension below) or a preset ──────
    {
        static const char* shapes[7] = {"Custom", "Hann", "Gaussian", "Percussive",
                                        "Reverse Perc", "Trapezoid", "Rectangular"};
        const std::string key = ph.envShape.getEscapedName();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + m);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Shape");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::max(60.0f * zoom, w - 2.0f * m - ImGui::CalcTextSize("Shape").x - 8.0f * zoom));
        int sh = std::max(0, std::min(6, ph.envShape.get()));
        if(ImGui::Combo("##gbpEnvShape", &sh, shapes, 7)) ph.envShape.set(sh);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Grain envelope. Custom: the attack / release / tension editor;\n"
                              "the others are fixed shapes (Rectangular: 3-point fades, no clicks).");
        drawNodePublishContextMenu(key);
    }
    const bool customEnv = ph.envShape.get() == 0;

    // ── Curve display ─────────────────────────────────────────────────────
    ImVec2 pos = ImGui::GetCursorScreenPos();
    // Inset the curve area by margin
    ImVec2 cPos = ImVec2(pos.x + m, pos.y + m);
    float  cW   = w - 2.0f * m;
    float  cH   = curveH - m;

    ImGui::InvisibleButton("##gbpEnv", ImVec2(std::max(1.0f, w), std::max(1.0f, curveH)));
    bool   active = ImGui::IsItemActive();
    ImVec2 mouse  = ImGui::GetIO().MousePos;

    ImDrawList* dl = ImGui::GetWindowDrawList();

    const ImU32 acc = gbpAccent(ph.index, 255);

    // Background (inset curve area)
    dl->AddRectFilled(cPos, ImVec2(cPos.x + cW, cPos.y + cH), gbpPal::canvas, 3.0f * zoom);

    // Curve (CPU: one segment per ~pixel instead of per table point, and one
    // polyline for the outline)
    const auto& envData = ph.envData;
    if(!envData.empty()) {
        int N = (int)envData.size();
        const int step = std::max(1, (int)std::floor((float)(N - 1) / std::max(1.0f, cW)));
        std::vector<ImVec2> pts;
        pts.reserve(N / step + 2);
        for(int i = 0; i < N; i += step) {
            const int j = std::min(i, N - 1);
            pts.push_back(ImVec2(cPos.x + ((float)j / (N - 1)) * cW,
                                 cPos.y + cH - envData[j] * (cH - 2.0f * zoom)));
        }
        if(pts.back().x < cPos.x + cW)
            pts.push_back(ImVec2(cPos.x + cW, cPos.y + cH - envData[N - 1] * (cH - 2.0f * zoom)));
        for(size_t k = 0; k + 1 < pts.size(); k++)
            dl->AddRectFilled(ImVec2(pts[k].x, std::min(pts[k].y, pts[k + 1].y)),
                              ImVec2(pts[k + 1].x, cPos.y + cH), gbpAccent(ph.index, 38));
        dl->AddPolyline(pts.data(), (int)pts.size(), gbpAccent(ph.index, 220), 0, 1.5f * zoom);
    }

    // Attack / Release guide lines
    float rawAtk = ph.envAttack.get();   // 0..1
    float rawRel = ph.envRelease.get();  // 0..1
    float total  = rawAtk + rawRel;
    float atk    = (total > 1.0f) ? rawAtk / total : rawAtk;
    float rel    = (total > 1.0f) ? rawRel / total : rawRel;
    float tensionNorm = (ph.envTension.get() + 1.0f) * 0.5f;  // -1..1 → 0..1
    float atkX = cPos.x + atk * cW;
    float relX = cPos.x + (1.0f - rel) * cW;
    float tenY = cPos.y + (1.0f - tensionNorm) * cH;
    dl->AddLine(ImVec2(atkX, cPos.y), ImVec2(atkX, cPos.y + cH), gbpPal::gridStrong, 1.0f * zoom);
    dl->AddLine(ImVec2(relX, cPos.y), ImVec2(relX, cPos.y + cH), gbpPal::gridStrong, 1.0f * zoom);
    dl->AddRect(cPos, ImVec2(cPos.x + cW, cPos.y + cH), gbpPal::border, 3.0f * zoom);

    // Drag handles
    constexpr float HR = 5.0f;
    auto drawHandle = [&](ImVec2 p, ImU32 col) {
        dl->AddCircleFilled(p, HR * zoom, col);
        dl->AddCircle(p, HR * zoom, acc, 16, 1.5f * zoom);
    };
    // Attack / release: light handles; tension: accent (Custom shape only)
    if(customEnv) {
        drawHandle(ImVec2(atkX, cPos.y + cH * 0.25f), gbpPal::handleLight);
        drawHandle(ImVec2(relX, cPos.y + cH * 0.25f), gbpPal::handleLight);
        drawHandle(ImVec2(cPos.x + cW * 0.5f, tenY),  acc);
    }

    // Handle dragging
    if(customEnv && active && ImGui::IsMouseClicked(0)) {
        auto dist2 = [](ImVec2 a, ImVec2 b) {
            return (a.x-b.x)*(a.x-b.x) + (a.y-b.y)*(a.y-b.y);
        };
        float thr = (HR * zoom + 5.0f) * (HR * zoom + 5.0f);
        if     (dist2(mouse, ImVec2(atkX, cPos.y + cH * 0.25f)) < thr) envDragHandle = 0;
        else if(dist2(mouse, ImVec2(relX, cPos.y + cH * 0.25f)) < thr) envDragHandle = 1;
        else if(dist2(mouse, ImVec2(cPos.x + cW * 0.5f, tenY))  < thr) envDragHandle = 2;
    }
    if(!ImGui::IsMouseDown(0)) envDragHandle = -1;
    if(envDragHandle >= 0 && ImGui::IsMouseDragging(0)) {
        // Relative drag (Shift: 10x slower): no jump when Shift changes
        const ImVec2 d     = ImGui::GetIO().MouseDelta;
        const float  speed = ImGui::GetIO().KeyShift ? 0.1f : 1.0f;
        const float  curX  = envDragHandle == 0 ? ph.envAttack.get() : 1.0f - ph.envRelease.get();
        float nx = std::max(0.f, std::min(1.f, curX + d.x / std::max(1.0f, cW) * speed));
        float ny = std::max(0.f, std::min(1.f, (ph.envTension.get() + 1.0f) * 0.5f - d.y / std::max(1.0f, cH) * speed));
        if(envDragHandle == 0)      ph.envAttack.set(nx);
        else if(envDragHandle == 1) ph.envRelease.set(1.0f - nx);
        else                        ph.envTension.set(ny * 2.0f - 1.0f);  // 0..1 → -1..1
    }

    // Label
    dl->AddText(ImVec2(cPos.x + 3*zoom, cPos.y + 2*zoom),
        gbpPal::textDim, "Envelope");

    // ── Sliders below the curve ───────────────────────────────────────────
    ImGui::SetCursorScreenPos(ImVec2(pos.x + m, pos.y + curveH + m * 0.5f));

    float sw      = w - 2.0f * m;
    float envLblW = 48.0f * zoom;   // fixed label column width within envelope panel
    auto envSlider = [&](const char* label, const char* id, ofParameter<float>& p,
                         float mn, float mx) {
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted(label);
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(envLblW);
        ImGui::SetNextItemWidth(sw - envLblW);
        float v = p.get();
        if(gbpSliderFloat(id, &v, mn, mx)) p.set(v);
        drawModulationOverlay(key, v, mn, mx);
        drawNodePublishContextMenu(key);
    };

    if(!customEnv) ImGui::BeginDisabled();
    envSlider("Atk",     "##envAtk", ph.envAttack,  0.0f, 1.0f);
    envSlider("Rel",     "##envRel", ph.envRelease, 0.0f, 1.0f);
    envSlider("Tension", "##envTen", ph.envTension, -1.0f, 1.0f);
    if(!customEnv) ImGui::EndDisabled();
}

// ── Controls panel ────────────────────────────────────────────────────────────
// Right-click any control: Publish to Node / Unpublish from Node (a published
// control's label is underlined).

void scGrainBoxPoly::drawControlsPanel(Playhead& ph, float w, float h) {
    float zoom   = ofxOceanodeShared::getZoomLevel();
    int   n      = phVoices(ph);     // the engine's playhead count
    // Grainless (Live delay taps): only Position, Amp, Pan, Region, Levels and
    // the Filter act; the rest is greyed out
    const bool glUI = ph.liveInput && ph.grainless.get();
    ctrlMeasure = 0.0f;
    float gap    = 6.0f * zoom;
    float colW   = (w - 2.0f * gap) / 3.0f;
    float m      = 4.0f * zoom;  // inner margin
    // Fixed label column width — keeps sliders aligned within each column
    float labelW = 58.0f * zoom;

    // Scalar value → broadcast to all n channels
    // A single slider stores ONE value: it applies to every playhead
    // (expanded when sent), so the window keeps showing a single slider
    auto setAllF = [&](ofParameter<vector<float>>& p, float val) {
        (void)n;
        p.set(vector<float>(1, val));
    };
    auto getF = [](const ofParameter<vector<float>>& p) -> float {
        return p.get().empty() ? 0.f : p.get()[0];
    };

    // Label left | slider right — no overflow, respects margins
    auto sliderF = [&](const char* label, const char* id,
                       ofParameter<vector<float>>& p, float mn, float mx) {
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted(label);
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        float v = getF(p);
        // Pitch / pitch jitter: Ctrl (Cmd) + drag snaps to whole semitones
        const bool semi = std::strcmp(id, "##pit") == 0 || std::strcmp(id, "##ijit") == 0;
        // time parameters: the range and format of the current Time Units
        const bool timeP = &p == &ph.position || &p == &ph.duration || &p == &ph.posJit || &p == &ph.durJit;
        if(timeP) {
            mn = p.getMin().empty() ? mn : p.getMin()[0];
            mx = p.getMax().empty() ? mx : p.getMax()[0];
        }
        // Multislider only while a connection drives it (one bar per playhead
        // of this engine, as the playheads read it); otherwise one slider
        if(n > 1 && hasInputConnection(p.getName())) {
            std::vector<float> vv = expandF(p.get(), n);
            if(gbpMultiSlider(id, vv, mn, mx, timeP ? timeFmt() : "%.3f")) p.set(vv);
            drawModulationBars(key, vv, mn, mx);
        } else {
            if(gbpSliderFloat(id, &v, mn, mx, timeP ? timeFmt() : "%.3f", 0, semi)) setAllF(p, v);
            drawModulationOverlay(key, v, mn, mx);
        }
        drawNodePublishContextMenu(key);
    };
    auto sliderScalar = [&](const char* label, const char* id,
                             ofParameter<float>& p, float mn, float mx) {
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted(label);
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        float v = p.get();
        // In / Out: the range and format of the current Time Units
        const bool timeP = &p == &ph.inPoint || &p == &ph.outPoint;
        if(timeP) { mn = p.getMin(); mx = p.getMax(); }
        if(gbpSliderFloat(id, &v, mn, mx, timeP ? timeFmt() : "%.3f")) p.set(v);
        drawModulationOverlay(key, v, mn, mx);
        drawNodePublishContextMenu(key);
    };
    auto toggle = [&](const char* label, ofParameter<bool>& p) {
        bool v = p.get();
        if(ImGui::Checkbox(label, &v)) p.set(v);
        drawNodePublishContextMenu(p.getEscapedName(), label, 0.0f, true);
    };

    // Filled section header: draws a dark rounded rect with bold label text.
    // Must be called inside a child window so GetWindowDrawList() is scoped.
    auto secHdr = [&](const char* label) {
        ImDrawList* dl   = ImGui::GetWindowDrawList();
        ImVec2      cur  = ImGui::GetCursorScreenPos();
        float       lh   = ImGui::GetTextLineHeight();
        float       padV = 3.0f * zoom;
        float       padH = 6.0f * zoom;
        float       bh   = lh + padV * 2.0f;
        dl->AddRectFilled(
            ImVec2(cur.x, cur.y),
            ImVec2(cur.x + colW - m * 0.5f, cur.y + bh),
            gbpPal::header, 3.0f * zoom);
        dl->AddText(
            ImVec2(cur.x + padH, cur.y + padV),
            gbpPal::headerText, label);
        ImGui::Dummy(ImVec2(colW, bh));
        ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + bh + m * 0.5f));
    };

    // Fully clipped child panels keep their layout space without building widgets.
    // ── Column 0: Trigger + Region ───────────────────────────────────────────
    if(ImGui::BeginChild("##gbpCol0", ImVec2(colW, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(m, m));
    secHdr(glUI ? "Delay" : "Trigger");
    if(!glUI) {   // Grainless: only Reset (the LFOs) and the Region
    toggle("AutoTrig##c", ph.autoTrig);
    ImGui::SameLine(0, m);
    toggle("Link##ct", ph.uniqueTrig);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Link voices: every voice uses voice 1's chance roll,\n"
                          "so all voices fire (or skip) together.");
    ImGui::SameLine(0, m);
    toggle("Mono##ct", ph.monoTrig);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Mono: no overlap. Each playhead starts a grain only\n"
                          "once its previous grain has ended (triggers in between\n"
                          "are skipped). Duration = Interval + a hard envelope:\n"
                          "seamless loops / beat-repeat.");
    // Interval between auto triggers, in the engine's own unit: Relative (of
    // the region) / ms on a log slider, Beats on note values
    {
        auto& p = ph.autoTrigBeatDiv;
        const std::string key = p.getEscapedName();
        const int iu = ph.intervalUnitCur;
        ImGui::TextUnformatted("Interval");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(labelW);
        // the engine's own unit (independent of the global Time Units)
        const float unitW = 52.0f * zoom;
        ImGui::SetNextItemWidth(unitW);
        {
            int u = iu;
            const char* units[] = {"Rel", "ms", "Beats", "Pitch"};
            if(ImGui::Combo("##ivunit", &u, units, 4)) ph.intervalUnit.set(u);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                ImGui::SetTooltip("Interval unit (this engine only):\n"
                                  "Rel = fraction of the region, ms, Beats = note values,\n"
                                  "Pitch = a MIDI note: grains are triggered at its frequency\n"
                                  "(C2 = 65 Hz; audio-rate grain clouds / pulsar tones).");
            drawNodePublishContextMenu(ph.intervalUnit.getEscapedName());
        }
        ImGui::SameLine(0, m * 0.5f);
        ImGui::SetNextItemWidth(std::max(20.0f, colW - labelW - m - unitW - m * 0.5f));
        const float mn = p.getMin().empty() ? 0.001f : p.getMin()[0];
        const float mx = p.getMax().empty() ? 1.0f   : p.getMax()[0];
        const char* fmt = iu == 1 ? "%.0f ms" : iu == 2 ? "%.3f b" : iu == 3 ? "%.1f" : "%.3f";
        if(n > 1 && hasInputConnection(p.getName())) {
            std::vector<float> vv = expandF(p.get(), n);
            if(gbpMultiSlider("##ival", vv, mn, mx, fmt, true)) {
                if(iu == 2) for(auto& x : vv) x = kGbpNotes[gbpNearestNote(x)].beats;
                p.set(vv);
            }
        } else if(iu == 2) {
            int k = gbpNearestNote(getF(p));
            if(ImGui::SliderInt("##ival", &k, 0, kGbpNoteCount - 1, kGbpNotes[k].name, ImGuiSliderFlags_AlwaysClamp))
                setAllF(p, kGbpNotes[k].beats);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
                ImGui::SetTooltip("Time between grains as a note value\n(T = triplet, D = dotted)");
        } else if(iu == 3) {
            // MIDI note (Ctrl / Cmd + drag: whole semitones), shown as note + Hz
            float v = getF(p);
            static const char* nn[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            const int   ni  = (int)std::lround(v);
            const float hz  = 440.0f * std::pow(2.0f, (v - 69.0f) / 12.0f);
            char lbl[48];
            if(std::abs(v - ni) < 0.01f)
                std::snprintf(lbl, sizeof(lbl), "%s%d  %.1f Hz", nn[((ni % 12) + 12) % 12], ni / 12 - 1, hz);
            else
                std::snprintf(lbl, sizeof(lbl), "%.2f  %.1f Hz", v, hz);
            if(gbpSliderFloat("##ival", &v, mn, mx, lbl, 0, true)) setAllF(p, v);
        } else {
            float v = getF(p);
            if(gbpSliderFloat("##ival", &v, mn, mx, fmt, ImGuiSliderFlags_Logarithmic)) setAllF(p, v);
        }
        drawNodePublishContextMenu(key);
    }
    sliderF("Phase",  "##tphase",  ph.trigPhase,       0.0f,   1.0f);
    sliderScalar("Ph Off", "##phaseoff", ph.phaseOff, 0.0f, 1.0f);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Spread the playheads evenly across the trigger interval.\n"
                          "0 = together; 1 = one interval divided equally among all playheads.");
    sliderF("Chance", "##chance",  ph.chance,          0.0f,   1.0f);
    // Max Grains: overlap limit of the engine, with the grains sounding now
    {
        auto& p = ph.maxGrains;
        const std::string key = p.getEscapedName();
        ImGui::TextUnformatted("Max Gr");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        int mg = p.get();
        const int load = (int)std::round(ph.grainLoad);
        char fmt[64];
        if(mg <= 0) std::snprintf(fmt, sizeof(fmt), "Off  (%d now)", load);
        else        std::snprintf(fmt, sizeof(fmt), "%%d  (%d now%s)", load, ph.grainThin < 0.995f ? ", thin" : "");
        if(ImGui::SliderInt("##maxgr", &mg, 0, 512, fmt)) p.set(mg);
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
            ImGui::SetTooltip("Most grains this engine keeps sounding at once (0 = no limit).\n"
                              "Above it, every playhead skips grains evenly (like a lower Chance).\n"
                              "\"now\" = grains sounding (estimate from rate x chance x duration).");
        drawNodePublishContextMenu(key);
    }
    // Manual trigger (all voices): a one-frame pulse on the Trigger parameter
    if(ImGui::Button("Trig##c")) {
        ph.trigger.set(vector<int>(std::max(1, n), 1));
        ph.triggerReset = true;
    }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Fire one grain on every voice");
    drawPublishedCurrentItemUnderline(ph.trigger.getEscapedName());
    drawNodePublishContextMenu(ph.trigger.getEscapedName());
    ImGui::SameLine(0, m);
    }
    if(ImGui::Button("Reset##c")) ph.syncGate.set(1);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip(glUI ? (isSyncing() ? "Grainless: nothing to restart here; the LFOs follow the transport\n"
                                                "(Sync To Transport)."
                                              : "Restart the LFOs from their start phase (Pos / Amp / Pan / Cut\n"
                                                "move the delay taps).")
                        : isSyncing() ? "A grain at once on every playhead (also inside a long Mono grain).\n"
                                        "The clock and LFOs stay on the transport (Sync To Transport)."
                                      : "Restart: a grain at once on every playhead (also inside a long\n"
                                        "Mono grain), the trigger clock and the LFOs from their start phase.\n"
                                        "Tap it on the downbeat to line grains up with a loop.");
    drawPublishedCurrentItemUnderline(ph.syncGate.getEscapedName());
    drawNodePublishContextMenu(ph.syncGate.getEscapedName());
    ImGui::Spacing();
    secHdr("Region");
    ImGui::TextUnformatted("Units");ImGui::SameLine(labelW);
    ImGui::SetNextItemWidth(colW-labelW-m);
    {const char* units[]={"Relative (0..1)","ms","Beats"};int unit=timeUnitsP.get();
        if(ImGui::Combo("##regionTimeUnits",&unit,units,3))timeUnitsP=unit;
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Node-wide Time Units, also available in Global.\nConverts In/Out, Position, Duration and their jitter without changing their current timing.\nBeats keeps the region musical when the tempo changes.");
        drawNodePublishContextMenu(timeUnitsP.getEscapedName());}
    sliderScalar("In",   "##inp",  ph.inPoint,  0.f, 1.f);
    sliderScalar("Out",  "##outp", ph.outPoint, 0.f, 1.f);
    ctrlMeasure = std::max(ctrlMeasure, ImGui::GetCursorPosY());   // content height
    ImGui::PopStyleVar();
    }
    ImGui::EndChild();

    ImGui::SameLine(0.0f, gap);

    // ── Column 1: Grain ──────────────────────────────────────────────────────
    if(ImGui::BeginChild("##gbpCol1", ImVec2(colW, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(m, m));
    secHdr(glUI ? "Delay tap" : "Grain");
    if(!glUI) {
    toggle("DynDur##c", ph.dynamicDur);
    ImGui::SameLine(0, m);
    toggle("TrgDur##c", ph.trigDur);
    }
    sliderF ("Amp",    "##amp", ph.amp,       0.f,  1.f);
    if(!glUI) {
    const bool midiPitch = ph.pitchMode.get() == 1;
    sliderF ("Pitch",  "##pit", ph.pitch,   midiPitch ? 0.f : -48.f, midiPitch ? 127.f : 48.f);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
        ImGui::SetTooltip(midiPitch
                          ? "Pitch (MIDI note: 60 plays the sample as recorded). With a Scale\n"
                            "set, the total pitch snaps to the nearest scale note.\n"
                            "Shift+drag: fine (10x slower); Ctrl/Cmd+drag (after starting\n"
                            "it): whole semitones."
                          : "Pitch (semitones: 0 plays the sample as recorded). With a Scale\n"
                            "set, the total pitch (pitch + jitter + LFO + transpose) snaps\n"
                            "to the nearest scale note.\n"
                            "Shift+drag: fine (10x slower); Ctrl/Cmd+drag (after starting\n"
                            "it): whole semitones.");
    {
        bool midi = midiPitch;
        if(ImGui::Checkbox("MIDI Pitch##pm", &midi)) switchPitchMode(ph, midi ? 1 : 0);
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("On: Pitch is a MIDI note, 60 plays the sample as recorded\n"
                              "(what a keyboard or a timeline piano roll sends).\n"
                              "Off: semitones, 0 plays it as recorded.");
        drawNodePublishContextMenu(ph.pitchMode.getEscapedName(), "MIDI Pitch##pm", 0.0f, true);
    }
    if(ph.trigDur.get()) {
        // TrgDur: the grain length follows the trigger period; Overlap scales it
        // (x1: back to back, x2: each grain overlaps the next by half -> with a
        // smooth envelope a seamless, gap-free stream / stutter loop)
        const std::string key = ph.overlap.getEscapedName();
        ImGui::TextUnformatted("Overlap");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        float v = ph.overlap.get();
        if(gbpSliderFloat("##ovl", &v, 0.25f, 8.0f, "x%.2f", ImGuiSliderFlags_Logarithmic)) ph.overlap.set(v);
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
            ImGui::SetTooltip("TrgDur on: grain length = Overlap x the trigger interval.\n"
                              "x1: back to back (the envelope dips between grains), x2: each grain\n"
                              "overlaps the next by half (smooth envelope: no dips), <1: gaps.\n"
                              "Shift+drag: fine");
        drawNodePublishContextMenu(key);
        ImGui::TextUnformatted("Grain tail");
        drawPublishedCurrentItemUnderline(ph.grainTail.getEscapedName());
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        float tail=ph.grainTail.get();
        if(gbpSliderFloat("##grainTail", &tail, 0.0f, 2000.0f, "%.1f ms")) ph.grainTail.set(tail);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Adds this much time to each grain after Overlap x Interval.\nKeeps a fixed tail when the interval follows tempo, like Reaktor GrainStretch's D.");
        drawNodePublishContextMenu(ph.grainTail.getEscapedName());
    } else {
        sliderF ("Dur",    "##dur", ph.duration,  0.f,  1.f);
    }
    }
    sliderF ("Pos",    "##pos", ph.position,  0.f,  1.f);
    if(glUI && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
        ImGui::SetTooltip("Delay: 0 = now .. 1 = the whole Live Length (within In / Out)");
    sliderF ("PanAz",  "##pan", ph.panAz,     0.f,  2.f);
    if(!glUI) {
    sliderF ("Rev",    "##rev", ph.reverse,   0.f,  1.f);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
        ImGui::SetTooltip("Reverse: probability that a grain plays backwards (same material,\n"
                          "from its end). Linked voices (Trigger Link) reverse together.");
    {   // Scale + root (+ custom notes)
        static const char* scales[12] = {"Off", "Chromatic", "Major", "Minor", "Harm. minor", "Dorian",
                                         "Pent. major", "Pent. minor", "Whole tone", "Octaves",
                                         "Fifths+oct", "Custom"};
        static const char* notes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const std::string sk = ph.scaleType.getEscapedName(), rk = ph.scaleRoot.getEscapedName();
        ImGui::TextUnformatted("Scale");
        drawPublishedCurrentItemUnderline(sk);
        ImGui::SameLine(labelW);
        const float rootW = 44.0f * zoom;
        ImGui::SetNextItemWidth(std::max(50.0f * zoom, colW - labelW - m - rootW - m));
        int st = std::max(0, std::min(11, ph.scaleType.get()));
        if(ImGui::Combo("##gbpScale", &st, scales, 12)) ph.scaleType.set(st);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Pitch to scale: the total pitch snaps to the nearest note of the scale\n"
                              "(ties go down). Root: the scale's tonic.");
        drawNodePublishContextMenu(sk);
        ImGui::SameLine(0, m);
        ImGui::SetNextItemWidth(rootW);
        int rt = std::max(0, std::min(11, ph.scaleRoot.get()));
        if(ImGui::Combo("##gbpRoot", &rt, notes, 12)) ph.scaleRoot.set(rt);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Root");
        drawPublishedCurrentItemUnderline(rk);
        drawNodePublishContextMenu(rk);
        if(st == 11) {   // Custom: one toggle per semitone above the root
            const std::string mk = ph.scaleMask.getEscapedName();
            const float bw = std::max(8.0f * zoom, (colW - m - 11.0f * 2.0f * zoom) / 12.0f);
            int mask = ph.scaleMask.get();
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * zoom, m));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));
            for(int k = 0; k < 12; k++) {
                if(k > 0) ImGui::SameLine();
                const bool on = (mask >> k) & 1;
                ImGui::PushID(k);
                if(on) ImGui::PushStyleColor(ImGuiCol_Button, gbpAccent(ph.index, 150, 0.7f));
                if(ImGui::Button(notes[(k + rt) % 12], ImVec2(bw, 0))) ph.scaleMask.set(mask ^ (1 << k));
                if(on) ImGui::PopStyleColor();
                drawNodePublishContextMenu(mk);
                ImGui::PopID();
            }
            ImGui::PopStyleVar(2);
        }
    }
    }
    ImGui::Spacing();
    secHdr("Levels");
    sliderF ("Levels", "##lvl", ph.levels,    0.f,  1.f);
    ctrlMeasure = std::max(ctrlMeasure, ImGui::GetCursorPosY());   // content height
    ImGui::PopStyleVar();
    }
    ImGui::EndChild();

    ImGui::SameLine(0.0f, gap);

    // ── Column 2: Jitter ─────────────────────────────────────────────────────
    if(ImGui::BeginChild("##gbpCol2", ImVec2(colW, h), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(m, m));
    if(!glUI) {   // Grainless: no jitter (Filter only)
    secHdr("Jitter");
    toggle("Link##cj", ph.uniqueJit);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Link voices: every voice uses voice 1's random jitter values,\n"
                          "so all voices jitter together.");
    sliderF ("Pos",   "##pjit",  ph.posJit,   0.f,  1.f);
    sliderF ("Pitch", "##ijit",  ph.pitchJit, 0.f,  12.f);
    sliderF ("Dur",   "##djit",  ph.durJit,   0.f,  1.f);
    sliderF ("Amp",   "##ajit",  ph.ampJit,   0.f,  1.f);
    sliderF ("PanAz", "##pnjit", ph.panAzJit, 0.f,  2.f);
    ImGui::Spacing();
    }
    // Filter (per voice, before panning; the Cut LFO is in the LFO row)
    secHdr("Filter");
    {
        const std::string key = ph.filterType.getEscapedName();
        ImGui::TextUnformatted("Type");
        drawPublishedCurrentItemUnderline(key);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        int ft = std::max(0, std::min(5, ph.filterType.get()));
        if(ImGui::Combo("##gbpFilt", &ft, kFilterNames, 6)) ph.filterType.set(ft);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Engine filter: LPF2 / BPF / Notch / HPF2 (2-pole), or LP-HP (DJ):\n"
                              "Cutoff left of the middle = lowpass closing, middle = open,\n"
                              "right of the middle = highpass opening.\n"
                              "Cutoff changes / Cut LFO jumps are smoothed (50 Hz one-pole lowpass), no clicks.");
        drawNodePublishContextMenu(key);
    }
    {
        const bool off = ph.filterType.get() == 0;
        if(off) ImGui::BeginDisabled();
        const std::string ck = ph.cutoff.getEscapedName();
        ImGui::TextUnformatted("Cutoff");
        drawPublishedCurrentItemUnderline(ck);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        float c = ph.cutoff.get();
        // LP-HP: show which side of the middle the cutoff is on (as the SynthDef:
        // its place on the log slider, open between 0.45 and 0.55)
        char cfmt[48] = "%.0f Hz";
        if(ph.filterType.get() == 5) {
            const float xp = std::log(std::max(20.0f, c) / 20.0f) / std::log(1000.0f);
            if(xp < 0.45f)      std::snprintf(cfmt, sizeof(cfmt), "LP %.0f Hz", 40.0f * std::pow(500.0f, xp / 0.45f));
            else if(xp > 0.55f) std::snprintf(cfmt, sizeof(cfmt), "HP %.0f Hz", 20.0f * std::pow(600.0f, (xp - 0.55f) / 0.45f));
            else                std::snprintf(cfmt, sizeof(cfmt), "open");
        }
        if(gbpSliderFloat("##gbpCut", &c, 20.0f, 20000.0f, cfmt, ImGuiSliderFlags_Logarithmic))
            ph.cutoff.set(c);
        drawNodePublishContextMenu(ck);
        const std::string qk = ph.filterQ.getEscapedName();
        ImGui::TextUnformatted("Q");
        drawPublishedCurrentItemUnderline(qk);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(colW - labelW - m);
        float q = ph.filterQ.get();
        if(gbpSliderFloat("##gbpQ", &q, 0.5f, 20.0f, "%.2f", ImGuiSliderFlags_Logarithmic))
            ph.filterQ.set(q);
        drawNodePublishContextMenu(qk);
        if(off) ImGui::EndDisabled();
    }
    ctrlMeasure = std::max(ctrlMeasure, ImGui::GetCursorPosY());   // content height
    ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    // Clipped columns were not measured: keep the last height until visible.
    if(ctrlMeasure > 0.0f) ctrlContentH = ctrlMeasure;
}

// ── The modulation row: Envelopes | LFOs | Routing | Panning ────────────────
void scGrainBoxPoly::drawModRow(Playhead& ph, float w, float /*h*/) {
    const float zoom = ofxOceanodeShared::getZoomLevel();
    auto& m = *ph.mod;
    // (the window's Envelopes / LFOs / Routing / Panning tab: modTab)
    if(ph.liveInput && ph.grainless.get() && modTab != 3) {
        ImGui::TextDisabled("Grainless: Pos, Amp, Pan and Cut");
        ImGui::Spacing();
    }
    ImGui::PushID("gbpModRow");
    if(modTab==1 || modTab==2) {
        ImGui::TextUnformatted("Position modulation span"); ImGui::SameLine();
        ImGui::SetNextItemWidth(140*zoom);
        float span=ph.positionModSpan.get();
        if(gbpSliderFloat("##posModSpan",&span,0.0f,ph.positionModUnit.get()==0?1.0f:ph.positionModUnit.get()==1?30000.0f:64.0f,"%.3f")) ph.positionModSpan=span;
        drawNodePublishContextMenu(ph.positionModSpan.getEscapedName());
        ImGui::SameLine(); ImGui::SetNextItemWidth(100*zoom);
        int unit=ph.positionModUnit.get(); const char* units[]={"region","ms","beats"};
        if(ImGui::Combo("##posModUnit",&unit,units,3)) {
            const float seconds=positionModScale(ph)*posScaleSec(ph);
            ph.positionModUnit=unit;
            ph.positionModSpan=unit==0?seconds/posScaleSec(ph):unit==1?seconds*1000.0f:seconds*std::max(1.0f,effectiveBpm())/60.0f;
        }
        drawNodePublishContextMenu(ph.positionModUnit.getEscapedName());
        ImGui::TextDisabled(fxMode ? "LFO/Env -> Pos: amount 1 sweeps this span. Ramps start when the effect turns on." : "LFO/Env -> Pos: amount 1 sweeps this span. Gate triggers sources in Gate mode.");
        ImGui::Spacing();
    }
    switch(modTab) {
        case 0:
            // the lead card: the Gate, its mode, the Amp Envelope it opens
            m.drawEnvelopes(w, [this, &ph, zoom](float cw) {
                gbpSectionHeader("Amp Envelope", cw, zoom);
                if(!fxMode) {   // GrainFxBox: the Effect mode decides
                    bool enabled = ph.drone.get();
                    if(ImGui::Checkbox("Drone", &enabled)) ph.drone.set(enabled);
                    if(ImGui::IsItemHovered())
                        ImGui::SetTooltip("Play continuously instead of following Gate through the Amp Envelope");
                    drawNodePublishContextMenu(ph.drone.getEscapedName());
                }
                // the ADSR (drag points, Alt+drag a segment), each playhead's level on the right
                {
                    const float meterW = 14.0f * zoom, eh = 90.0f * zoom;
                    const ImVec2 o = ImGui::GetCursorScreenPos();
                    scEnvCurve::ADSR e{ph.ampA.get(), ph.ampD.get(), ph.ampS.get(), ph.ampR.get(),
                                       {ph.ampCA.get(), ph.ampCD.get(), ph.ampCR.get()}};
                    const ImU32 col = gbpAccent(ph.index, 230);
                    if(scEnvCurve::editADSR("##gbpAmpEnv", ImVec2(cw - meterW - 4.0f * zoom, eh), e, col, gbpPal::canvas,
                                            false, ph.ampR.getMax())) {
                        ph.ampA.set(ofClamp(e.a, ph.ampA.getMin(), ph.ampA.getMax()));
                        ph.ampD.set(ofClamp(e.d, ph.ampD.getMin(), ph.ampD.getMax()));
                        ph.ampS.set(ofClamp(e.s, 0.0f, 1.0f));
                        ph.ampR.set(ofClamp(e.r, ph.ampR.getMin(), ph.ampR.getMax()));
                        ph.ampCA.set(e.curve[0]); ph.ampCD.set(e.curve[1]); ph.ampCR.set(e.curve[2]);
                    }
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    const ImVec2 ma(o.x + cw - meterW, o.y), mb(o.x + cw, o.y + eh);
                    dl->AddRectFilled(ma, mb, gbpPal::canvas, 3.0f * zoom);
                    const int nv = std::min(phVoices(ph), 17);
                    for(int v = 0; v < nv; v++) {
                        const float level = v < (int)ph.ampLive.size() ? ofClamp(ph.ampLive[v], 0.0f, 1.0f) : 0.0f;
                        const float y = mb.y - 4.0f * zoom - level * (eh - 8.0f * zoom);
                        const float x = ma.x + meterW * (0.25f + 0.5f * (nv > 1 ? (float)v / (nv - 1) : 0.5f));
                        dl->AddCircleFilled(ImVec2(x, y), 2.2f * zoom, level > 0.001f ? col : IM_COL32(70, 70, 76, 255));
                    }
                    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + eh + ImGui::GetStyle().ItemSpacing.y));
                }
                auto slider = [&](ofParameter<float>& q, const char* label, const char* fmt) {
                    ImGui::TextUnformatted(label);
                    ImGui::SameLine(58.0f * zoom);
                    ImGui::SetNextItemWidth(cw - 58.0f * zoom);
                    float v = q.get();
                    if(gbpSliderFloat((std::string("##gbpAmp") + label).c_str(), &v, q.getMin(), q.getMax(), fmt)) q.set(v);
                    drawNodePublishContextMenu(q.getEscapedName());
                };
                slider(ph.ampA, "Attack", "%.3f s");
                slider(ph.ampD, "Decay", "%.3f s");
                slider(ph.ampS, "Sustain", "%.2f");
                slider(ph.ampR, "Release", "%.3f s");
                // the Gate (one value per playhead; engine 1's is on the node)
                const std::string key = ph.gate.getEscapedName();
                ImGui::TextUnformatted("Gate");
                ImGui::SameLine(58.0f * zoom);
                ImGui::SetNextItemWidth(cw - 58.0f * zoom);
                const auto& g = ph.gate.get();
                float v = g.empty() ? 0.0f : g[0];
                if(gbpSliderFloat("##gbpGate", &v, 0.0f, 1.0f, g.size() > 1 ? "%.2f (vector)" : "%.2f"))
                    ph.gate.set(vector<float>{v});
                drawNodePublishContextMenu(key);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw);
                ImGui::TextDisabled(fxMode ? (ampGated(ph)
                    ? "Effect On Gate: the engine fades in and out through this envelope as the effect turns on and off."
                    : "Effect Always on: the engine plays continuously. Set Effect to On Gate to fade it with this envelope.")
                  : ampGated(ph)
                    ? "Each playhead plays through its Amp Envelope: the Gate's level is its velocity; "
                      "a release fades the grains already sounding."
                    : "Droning: the playheads play continuously. Disable Drone to play notes with Gate.");
                ImGui::PopTextWrapPos();
            });
            break;
        case 1:
            m.drawLfos(w);
            ImGui::TextDisabled("Each LFO runs one oscillator per playhead (Spread / Rand... place them). "
                                "At most %d LFOs, %d envelopes, %d external sources.", MOD_LFOS, MOD_ENVS, MOD_EXTS);
            break;
        case 2:
            m.drawRouting(w);
            break;
        default: {
            gbpSectionHeader("Placement", std::min(w, 520.0f * zoom), zoom);
            static const char* modes[4] = {"Manual (PanAz)", "Spread", "Channels", "Source (1:1)"};
            int pm = std::max(0, std::min(3, ph.placement.get()));
            ImGui::SetNextItemWidth(220.0f * zoom);
            if(ImGui::Combo("##gbpPlacement", &pm, modes, 4)) ph.placement.set(pm);
            drawNodePublishContextMenu(ph.placement.getEscapedName());
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Manual: each playhead at its PanAz\n"
                                  "Spread: the playheads evenly round the speakers, from PanAz (first value)\n"
                                  "Channels: playhead 1 on speaker 1, 2 on 2... (round again past the last)\n"
                                  "Source: the source's channel 1 on speaker 1, 2 on 2... (a stereo sample\n"
                                  "L / R; Live: every input channel on its own output). Fewer channels\n"
                                  "than speakers: round again. A mono source pans as Manual.");
            if(pm == 3) {
                ImGui::TextDisabled(sourceRouted(ph) ? "1:1: %d source channels on %d speakers"
                                                     : "mono source or 1 speaker: panned as Manual",
                                    sourceChannels(ph), phChannels(ph));
            }
            if(pm == 1) {
                ImGui::SetNextItemWidth(220.0f * zoom);
                float sw = ph.spreadWidth.get();
                if(gbpSliderFloat("##gbpSpreadW", &sw, 0.0f, 1.0f, "Spread %.2f")) ph.spreadWidth.set(sw);
                drawNodePublishContextMenu(ph.spreadWidth.getEscapedName());
            }
            ImGui::SetNextItemWidth(220.0f * zoom);
            float stw = ph.stereoWidth.get();
            if(gbpSliderFloat("##gbpStereoW", &stw, 0.0f, 1.0f, "Stereo Width %.2f")) ph.stereoWidth.set(stw);
            drawNodePublishContextMenu(ph.stereoWidth.getEscapedName());
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Stereo samples: 0 plays L+R together at each grain's pan (mono),\n"
                                  "1 puts L and R either side of it, each at full level\n"
                                  "(2 speakers: hard left / right; more: one speaker apart).\n"
                                  "No effect on mono samples, Live input or 1 speaker.");
            // the playheads' places over the speakers
            const int n = phVoices(ph), C = phChannels(ph);
            const auto pos = panSend(ph, n);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float side = std::min(260.0f * zoom, w);
            const ImVec2 o = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##gbpPanView", ImVec2(side, side * (C > 2 ? 1.0f : 0.3f)));
            const ImVec2 c(o.x + side * 0.5f, o.y + side * (C > 2 ? 0.5f : 0.15f));
            const float r = side * 0.42f;
            dl->AddRectFilled(o, ImVec2(o.x + side, o.y + side * (C > 2 ? 1.0f : 0.3f)), gbpPal::canvas, 4.0f * zoom);
            auto at = [&](float pk) {
                if(C > 2) {   // GrainBuf: speaker k at (2k - 1) / C
                    const float a = ((pk + 1.0f / C) * 0.5f) * TWO_PI - HALF_PI;
                    return ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
                }
                const float q = (pk + 1.0f) - 2.0f * std::floor((pk + 1.0f) * 0.5f) - 1.0f;   // stereo: -1..1
                return ImVec2(c.x + q * r * 1.1f, c.y);
            };
            for(int k = 0; k < std::max(1, C); k++) {
                const ImVec2 sp = at(C > 2 ? (2.0f * k - 1.0f) / C : (k == 0 ? -1.0f : 0.999f));
                dl->AddRectFilled(ImVec2(sp.x - 4 * zoom, sp.y - 4 * zoom), ImVec2(sp.x + 4 * zoom, sp.y + 4 * zoom),
                                  IM_COL32(200, 200, 210, 160), 1.5f * zoom);
            }
            for(int i = 0; i < n && i < 128; i++)
                dl->AddCircleFilled(at(pos[i]), 3.0f * zoom, gbpAccent(ph.index, 220));
            ImGui::TextDisabled("Route LFOs or envelopes to Pan (Routing) to move them.");
        }
    }
    ImGui::PopID();
}
