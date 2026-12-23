//
//  scPolycombBetaBoxWindow.inl
//  ofxOceanodeSuperCollider
//
//  scPolycombBetaBox's window (included by scPolycombBetaBox.h; header-only,
//  so the app projects need no new file): header row with the bank chooser,
//  snapshot bar, the tabs Sound / Effects / Envelopes / LFOs / Routing, the
//  piano. The Sound tab is drawn from the generated control list: every group
//  a section, the sections packed into up to five columns. The Effects tab
//  is in scPolycombBetaBoxFx.inl.
//

inline void scPolycombBetaBox::draw(ofEventArgs&) {
    if(show.get()) drawWindow();
    keyboardPiano.finishFrame();
}

inline void scPolycombBetaBox::drawWindow() {
    const float z = ofxOceanodeShared::getZoomLevel();
    ImGui::SetNextWindowSize(ImVec2(1150 * z, 850 * z), ImGuiCond_FirstUseEver);
    bool open = show.get();
    scBoxWindowOnTop();
    if(!ImGui::Begin(getWindowId().c_str(), &open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End(); if(!open) show = false; return;
    }
    if(!open) { show = false; ImGui::End(); return; }
    keyboardPiano.beginContent(pitch, gate, 1);
    const float w = ImGui::GetContentRegionAvail().x;
    drawHeader();
    snaps.drawBar(w);
    ImGui::Spacing();
    if(ImGui::BeginTabBar("##pcbetaTabs")) {
        auto tab = [&](const char* name, const std::function<void(float)>& body, ImGuiTabItemFlags flags = 0) {
            if(!ImGui::BeginTabItem(name, nullptr, flags)) return;
            ImGui::BeginChild((std::string("##pcbetaTab") + name).c_str(), ImVec2(0, 0), false);
            ImGui::Spacing();
            const float tw = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
            ui.labelW = 70;
            body(tw);
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        tab("Sound", [this](float tw){ drawSoundTab(tw); });
        tab("Effects", [this](float tw){ drawEffectsTab(tw); });
        tab("Envelopes", [this](float tw){ mod.drawEnvelopeCards(tw, {}); }, mod.jumpFlags(scModulation::JumpEnvelopes));
        tab("LFOs", [this](float tw){ mod.drawLfos(tw); }, mod.jumpFlags(scModulation::JumpLfos));
        tab("Routing", [this](float tw){ mod.drawRouting(tw); });
        ImGui::EndTabBar();
    }
    scKeyboardPiano::endContent();
    ImGui::End();
}

inline void scPolycombBetaBox::drawHeader() {
    const float z = scBoxLayout::zoom();
    // Groups wrap on a narrow window instead of being clipped
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    auto next = [&](float width, float gap = 12.0f) {
        if(ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + gap * z + width <= right) ImGui::SameLine(0, gap * z);
    };
    ui.labelW = 60;
    ImGui::BeginGroup(); ui.sliderInt(channels, "Channels", 170 * z); ImGui::EndGroup();
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Outputs: each of the 24 voices takes a random place along them on every note");
    next(170 * z);
    ui.labelW = 54;
    ImGui::BeginGroup(); ui.slider(master, "Master", 170 * z, "%.2f"); ImGui::EndGroup();
    next(ImGui::CalcTextSize("Tempo Sync").x + ImGui::GetFrameHeight());
    ui.toggle(tempoSync, "Tempo Sync");
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("On: the instrument's own LFOs and beat lengths follow the patch's tempo (%.1f bpm now).\n"
                          "Off: they follow the sound's Tempo control (Amp section), as a snapshot stored it.", bpm);
    next(ImGui::CalcTextSize("Reset LFOs").x + ImGui::GetStyle().FramePadding.x * 2);
    if(ImGui::Button("Reset LFOs")) resetLFOs.trigger();
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Restart the added modulation LFOs (LFOs tab) together");
    next(260 * z);
    drawBankChooser(210 * z);
    ui.labelW = 70;
}

// The snapshot banks in nodeSnapshots/PolycombBetaBox/banks, one click away:
// choosing one makes it the snapshot bar's collection (as Banks > Load bank).
inline void scPolycombBetaBox::drawBankChooser(float w) {
    const float now = ofGetElapsedTimef();
    if(bankListAt < 0.0f || now - bankListAt >= 1.0f || now < bankListAt) {   // the folder read at most once a second
        bankListAt = now;
        bankFiles = snaps.storeBankNames();
        bankCurrent.clear();
        try {
            const auto library = snaps.dir() / "library.json";
            std::error_code error;
            if(std::filesystem::exists(library, error)) bankCurrent = ofLoadJson(library.string()).value("bank", std::string());
        } catch(...) {}
    }
    ImGui::BeginGroup();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Bank");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    const std::string shown = bankCurrent.empty() ? std::string("-") : std::filesystem::path(bankCurrent).stem().string();
    std::string chosen;
    bool factorySet = false;
    if(ImGui::BeginCombo("##pcbetaBank", shown.c_str(), ImGuiComboFlags_HeightLarge)) {
        for(const auto& file : bankFiles)
            if(ImGui::Selectable(std::filesystem::path(file).stem().string().c_str(), file == bankCurrent)) chosen = file;
        if(bankFiles.empty()) ImGui::TextDisabled("No banks in nodeSnapshots/PolycombBetaBox/banks");
        ImGui::Separator();
        if(ImGui::Selectable("Factory (Init)")) factorySet = true;
        ImGui::EndCombo();
    }
    ImGui::EndGroup();
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("The snapshot bank shown in the Snapshot list below.\n"
                          "Choosing a bank replaces the current snapshots with its own;\n"
                          "Store then writes into that bank's file.");
    if(!chosen.empty()) { snaps.loadBank((snaps.dir() / "banks" / chosen).string()); bankListAt = -1.0f; }
    if(factorySet) { snaps.loadFactory(); bankListAt = -1.0f; }
}

inline void scPolycombBetaBox::drawControl(SoundControl& c, float w) {
    // Tempo while Tempo Sync is on: the patch's tempo is what the synth gets
    const bool synced = c.sc == "bpm" && tempoSync.get();
    if(synced) ImGui::BeginDisabled();
    if(c.discrete) ui.combo(c.i, c.label.c_str(), w);
    else ui.slider(c.f, c.label.c_str(), w, c.fmt.c_str(), c.log);
    if(synced) ImGui::EndDisabled();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayNormal)) {
        const std::string& name = c.discrete ? c.i.getName() : c.f.getName();
        std::string tip = name + "   (\\" + c.sc + ")";
        if(!c.help.empty()) tip += "\n" + c.help;
        if(synced) tip += "\nTempo Sync is on: the patch's tempo is used.";
        ImGui::SetTooltip("%s", tip.c_str());
    }
}

inline void scPolycombBetaBox::drawSoundTab(float w) {
    const float z = scBoxLayout::zoom();
    // the sections that hold controls, in order, and their heights in rows
    std::vector<std::string> names;
    std::vector<float> rows;
    for(const auto& g : groupOrder) {
        int count = 0;
        for(const auto& c : sound) if(c->group == g) ++count;
        if(count > 0) { names.push_back(g); rows.push_back(count + 1.8f); }   // + its header
    }
    const int n = (int)names.size();
    if(n == 0) { ImGui::TextDisabled("No controls: run tools/polycombbeta/gen_controls.py"); return; }
    const int cols = std::clamp(std::min(n, int(w / (205.0f * z))), 1, 5);
    // Sections in order into `cols` columns, the tallest column as short as
    // it can be: best[k][i] = the first i sections in k columns.
    std::vector<float> prefix(n + 1, 0.0f);
    for(int i = 0; i < n; ++i) prefix[i + 1] = prefix[i] + rows[i];
    std::vector<std::vector<float>> best(cols + 1, std::vector<float>(n + 1, 1e9f));
    std::vector<std::vector<int>> cut(cols + 1, std::vector<int>(n + 1, 0));
    best[0][0] = 0.0f;
    for(int k = 1; k <= cols; ++k) for(int i = k; i <= n; ++i) for(int j = k - 1; j < i; ++j) {
        const float tallest = std::max(best[k - 1][j], prefix[i] - prefix[j]);
        if(tallest < best[k][i]) { best[k][i] = tallest; cut[k][i] = j; }
    }
    std::vector<bool> startsColumn(n, false);
    for(int k = cols, i = n; k >= 1; --k) { i = cut[k][i]; startsColumn[i] = true; }

    const float cw = scBoxLayout::colW(w, cols);
    ui.labelW = 78;
    ImGui::BeginGroup();
    for(int s = 0; s < n; ++s) {
        if(s > 0) { if(startsColumn[s]) scBoxLayout::nextCol(); else ImGui::Spacing(); }
        ui.sectionHeader(names[s].c_str(), cw);
        for(auto& c : sound) if(c->group == names[s]) drawControl(*c, cw);
    }
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::TextColored(ImColor(scBoxPal::textDim),
                       "LFO 1, LFO 2 and Mono LFO are the instrument's own, per voice. The LFOs / Envelopes / Routing tabs add the Box's.\n"
                       "One note plays all 24 voices; velocity (the Gate level) reaches the sound through Routing (Velocity).");
    ui.labelW = 70;
}
