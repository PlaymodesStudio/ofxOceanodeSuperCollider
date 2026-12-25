//
//  scPolycombBetaBoxWindow.inl
//  ofxOceanodeSuperCollider
//
//  scPolycombBetaBox's window (included by scPolycombBetaBox.h; header-only,
//  so the app projects need no new file): header row with the bank chooser,
//  snapshot bar, and the tabs
//      Sound       oscillator, filters, resonator, amp: one column each
//      Pitch       the pitch map: PolycombBox's two map columns, Harmony steps, Motion
//      Motion      the instrument's own LFO 1 / LFO 2 / Mono LFOs
//      Modulation  the Boxes' shared envelopes, LFOs and routing
//      Effects     scPolycombBetaBoxFx.inl
//      Legacy      what only the older ensembles' presets use, and any control
//                  the layout below does not place (a new SynthDef control
//                  shows there until it is given a place)
//  The layout is the tables in layoutOf(): columns of sections, each a title,
//  an optional display and the controls' keys. The displays only read the
//  controls (the two envelopes can be dragged): nothing here changes what the
//  synth is sent.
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
    keyboardPiano.beginContent(pitch, gate, playedNotes() != 0 ? (int)IncomingVoices : 1);   // incoming pitches: chords
    const float w = ImGui::GetContentRegionAvail().x;
    drawHeader();
    snaps.drawBar(w);
    ImGui::Spacing();
    if(ImGui::BeginTabBar("##pcbetaTabs")) {
        auto tab = [&](const char* name, const std::function<void(float)>& body, ImGuiTabItemFlags flags = 0) {
            if(!ImGui::BeginTabItem(name, nullptr, flags)) return;
            // (a horizontal scrollbar when content is wider than the window: nothing is ever clipped out of reach)
            ImGui::BeginChild((std::string("##pcbetaTab") + name).c_str(), ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
            ImGui::Spacing();
            const float tw = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
            ui.labelW = 70;
            body(tw);
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        const auto gap = []{ ImGui::Spacing(); ImGui::Spacing(); };
        tab("Sound", [this](float tw){ drawLayout(0, tw); });
        tab("Pitch", [this](float tw){ drawPitchTab(tw); });
        // everything that moves the sound: who moves what (the matrix), the instrument's own LFOs, the ones added
        tab("Modulation", [this, gap](float tw){
            ui.sectionHeader("Routing: who moves what", tw);
            mod.drawRouting(tw);
            gap();
            drawLayout(2, tw);
            gap();
            ui.sectionHeader("Added envelopes and LFOs", tw);
            mod.drawEnvelopeCards(tw, {}); gap(); mod.drawLfos(tw);
        }, mod.jumpFlags(scModulation::JumpBoth));
        tab("Effects", [this](float tw){ drawEffectsTab(tw); });
        tab("Legacy", [this](float tw){ drawLegacyTab(tw); });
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
    next(200 * z);
    drawEngineChip();
    next(ImGui::CalcTextSize("Drone").x + ImGui::GetFrameHeight());
    ui.toggle(drone, "Drone");
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("The gate held open: the instrument sounds without notes (the notes still move its pitch).\n"
                          "PolycombBox's drone presets use it.");
    ui.labelW = 70;
}

// The Engine chip: whose voice plays, the ensemble's (PolyComb) or PolycombBox's, set together; inside, each stage's
// switch on its own (they are what the synth gets and what a snapshot keeps)
inline void scPolycombBetaBox::drawEngineChip() {
    const float z = scBoxLayout::zoom();
    static const char* names[] = {"PolyComb", "PolycombBox"};
    const int e = std::clamp(engine.get(), 0, 1);
    const std::string label = std::string("Engine: ") + names[e] + "  v";
    if(ImGui::Button(label.c_str())) ImGui::OpenPopup("##pcbetaEngine");
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Whose voice plays: the Reaktor ensemble's (PolyComb) or PolycombBox's.\n"
                          "Choosing one sets the stage switches inside together; each can still be changed on its own.\n"
                          "Presets keep the switches they were saved with.");
    if(!ImGui::BeginPopup("##pcbetaEngine")) return;
    const float pw = 320 * z;
    ui.labelW = 110;
    {
        int v = e;
        ui.labelled("Engine", engine.getEscapedName(), pw);
        if(ImGui::Combo("##engine", &v, names, 2) && v != e) setEngine(v);
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Sets every switch below to that engine's choice (the amounts and the modulation stay)");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Stages");
    for(const char* key : {"Osc_Wave", "Pre_Type", "Comb_Type", "Comb_Post_Saturator", "Post_Type", "Shaper", "Trem_Law", "Pan_Law"})
        if(auto* c = soundControl(key)) drawControl(*c, pw);
    ImGui::Separator();
    ImGui::TextDisabled("Pitch and modulation");
    mapControl("Pitch_Vibrato_Law", "Vibrato law", pw);
    mapControl("Pitch_Detune_Once", "Detune once");
    ui.combo(modVoices, "Mod voices", pw);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("24 across the voices: the shared modulation's 24 voices spread over the voices that sound.\n"
                          "One per voice: it runs as many voices as sound, one each (PolycombBox: its LFO spreads and noise fields).");
    ImGui::EndPopup();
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

// ── The layout ───────────────────────────────────────────────────────────────

inline scPolycombBetaBox::SoundControl* scPolycombBetaBox::soundControl(const std::string& key) {
    if(soundByKey.empty()) for(auto& c : sound) soundByKey[c->key()] = c.get();
    const auto it = soundByKey.find(key);
    return it == soundByKey.end() ? nullptr : it->second;
}
inline float scPolycombBetaBox::soundValue(const std::string& key, float fallback) {
    const auto* c = soundControl(key);
    return c != nullptr ? c->value() : fallback;
}

// Tabs 0 Sound, 1 Pitch, 2 Motion: columns of sections
inline const std::vector<scPolycombBetaBox::LayoutColumn>& scPolycombBetaBox::layoutOf(int tab) {
    const ImU32 osc = IM_COL32(150, 165, 255, 255), flt = IM_COL32(96, 200, 176, 255), res = IM_COL32(236, 178, 96, 255),
                amp = IM_COL32(170, 208, 112, 255), lfo = IM_COL32(186, 146, 232, 255), mono = IM_COL32(228, 122, 146, 255),
                pit = IM_COL32(120, 200, 255, 255);
    static const std::vector<std::vector<LayoutColumn>> tabs = {
        {   // Sound
            {{"Oscillator", GOsc, osc, {"Osc_Wave", "Osc_Shaper", "Osc_PW", "Osc_Level", "Osc_Key"}},
             {"FM", GNone, osc, {"FM_Ratio", "FM_Depth", "FM_Index"}}},
            {{"Pre filter", GPre, flt, {"Pre_Type", "Pre_Cut", "Pre_Resonance"}},
             {"Tremolo", GNone, flt, {"Pre_Tremolo", "Pre_Tremolo_Rate", "Post_Tremolo", "Post_Tremolo_Rate", "Trem_Law", "Trem_Random", "Trem_Roundness"}}},
            {{"Resonator", GComb, res, {"Comb_Type", "Comb_Gain", "Comb_Feedback", "Comb_Saturation", "Comb_Shelf", "Comb_Color", "Comb_Key"}},
             {"Resonator mix", GNone, res, {"Comb_Mix", "Comb_Mix_Law"}}},
            {{"Post filter", GPost, flt, {"Cut", "Post_Type", "Post_Type_Random", "Post_Resonance"}},
             {"Cutoff envelope", GPostEnv, flt, {"Post_Env", "Post_Env_Attack", "Post_Env_Decay", "Post_Env_Sustain", "Post_Env_Release"}},
             {"Shaper", GNone, flt, {"Shaper", "Drive", "Shaper_Mix"}}},
            {{"Amp", GAmpEnv, amp, {"Attack", "Decay", "Sustain", "Release", "Amp_Curve", "Level", "Velocity"}},
             {"Voices", GVoices, amp, {"Voices", "Stereo", "Tempo"}}},
        },
        {   // Pitch: drawn by drawPitchTab(); listed so that the Legacy tab leaves these out
            {{"Pitch", GNone, pit, {"Transpose", "Glide", "Detune", "Vib_A", "Vib_F", "Fine", "Bend",
                                    "Osc_Pitch", "Osc_Octave", "Osc_Fine", "Osc_Detune", "Osc_Vibrato", "Osc_Vibrato_Rate",
                                    "Comb_Pitch", "Comb_Octave", "Comb_Fine", "Comb_Detune", "Comb_Vibrato", "Comb_Vibrato_Rate"}}},
        },
        {   // Motion
            {{"LFO 1", GLfo1, lfo, {"LFO_1_Wave", "LFO_1_Beats", "LFO_1_Random_Rate", "LFO_1_Phase", "LFO_1_Note_Sync", "LFO_1_Smooth"}},
             {"Shape", GNone, lfo, {"LFO_1_Pulse_Width", "LFO_1_Exp", "LFO_1_Steps", "LFO_1_Scale", "LFO_1_Offset"}},
             {"Across the voices", GNone, lfo, {"LFO_1_Spread", "LFO_1_Phase_Random", "LFO_1_Symmetry", "LFO_1_Invert"}},
             {"Gated (plucks)", GNone, lfo, {"LFO_1_Gated", "LFO_1_Gated_Threshold", "LFO_1_Gated_Decay", "LFO_1_Gated_Release"}}},
            {{"LFO 2", GLfo2, lfo, {"LFO_2_Wave", "LFO_2_Beats", "LFO_2_Random_Rate", "LFO_2_Phase", "LFO_2_Note_Sync", "LFO_2_Smooth"}},
             {"Shape", GNone, lfo, {"LFO_2_Pulse_Width", "LFO_2_Exp", "LFO_2_Steps", "LFO_2_Scale", "LFO_2_Offset"}},
             {"Across the voices", GNone, lfo, {"LFO_2_Spread", "LFO_2_Phase_Random", "LFO_2_Symmetry", "LFO_2_Wrap", "LFO_2_Invert"}}},
            {{"Mono LFO 1", GMono1, mono, {"Mono_LFO_1_Destination", "Mono_LFO_1_Amount", "Mono_LFO_1_Wave", "Mono_LFO_1_Beats", "Mono_LFO_1_Width", "Mono_LFO_1_Steps",
                                          "Mono_LFO_1_Easing", "Mono_LFO_1_Note_Restart"}}},
            {{"Mono LFO 2", GMono2, mono, {"Mono_LFO_2_Destination", "Mono_LFO_2_Amount", "Mono_LFO_2_Wave", "Mono_LFO_2_Beats", "Mono_LFO_2_Width", "Mono_LFO_2_Steps",
                                          "Mono_LFO_2_Easing", "Mono_LFO_2_Note_Restart"}}},
        },
    };
    return tabs[std::clamp(tab, 0, (int)tabs.size() - 1)];
}

inline void scPolycombBetaBox::drawLayout(int tab, float w) {
    const auto& columns = layoutOf(tab);
    const float z = scBoxLayout::zoom();
    // as many columns as fit side by side; the rest wrap below
    const int perRow = std::clamp(int(w / (190.0f * z)), 1, (int)columns.size());
    const float cw = scBoxLayout::colW(w, perRow);
    ui.labelW = 78;
    // Each column on a card tinted with its family's colour (neighbours of one family share a card): drawn behind,
    // once the columns' sizes are known
    ImDrawList* dl = ImGui::GetWindowDrawList();
    struct Card { ImVec2 a, b; ImU32 color; };
    std::vector<Card> cards;
    static const char* const pitchCaptions[] = {"GLOBAL", "OSCILLATORS", "", "RESONATORS", ""};
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    for(size_t first = 0; first < columns.size(); first += perRow) {
        if(first > 0) { ImGui::Spacing(); ImGui::Spacing(); ImGui::Spacing(); }
        for(size_t k = first; k < std::min(columns.size(), first + perRow); ++k) {
            if(k > first) ImGui::SameLine(0, scBoxLayout::gapW());
            const ImU32 family = columns[k].empty() ? scBoxPal::accent : columns[k][0].color;
            ImGui::BeginGroup();
            if(tab == 1) {   // which pitch this column is about
                const char* caption = k < 5 ? pitchCaptions[k] : "";
                ImGui::PushStyleColor(ImGuiCol_Text, family);
                ImGui::TextUnformatted(caption[0] ? caption : " ");
                ImGui::PopStyleColor();
            }
            bool firstSection = true;
            for(const auto& section : columns[k]) {
                if(!firstSection) ImGui::Spacing();
                firstSection = false;
                ui.sectionHeader(section.title, cw, nullptr, section.color);
                ImGui::PushID(section.title);
                drawGraphic(section.graphic, cw, section.color);
                for(const char* key : section.keys) if(pitchKeyUsed(key) && engineKeyShown(key)) if(auto* c = soundControl(key)) drawControl(*c, cw);
                ImGui::PopID();
            }
            ImGui::Dummy(ImVec2(cw, 0.0f));   // an empty column keeps its width
            ImGui::EndGroup();
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            if(k > first && !cards.empty() && cards.back().color == family) {
                cards.back().a.y = std::min(cards.back().a.y, a.y);
                cards.back().b = ImVec2(b.x, std::max(cards.back().b.y, b.y));
            } else cards.push_back({a, b, family});
        }
    }
    dl->ChannelsSetCurrent(0);
    for(const auto& card : cards) {
        const ImVec2 pad(5.0f * z, 5.0f * z);
        dl->AddRectFilled(ImVec2(card.a.x - pad.x, card.a.y - pad.y), ImVec2(card.b.x + pad.x, card.b.y + pad.y), (card.color & 0x00FFFFFF) | (16u << 24), 6.0f * z);
        dl->AddRect(ImVec2(card.a.x - pad.x, card.a.y - pad.y), ImVec2(card.b.x + pad.x, card.b.y + pad.y), (card.color & 0x00FFFFFF) | (60u << 24), 6.0f * z);
    }
    dl->ChannelsMerge();
    ImGui::Spacing();
    ImGui::Spacing();
    static const char* notes[] = {
        "One note plays all the voices. What the LFOs move, and how much, is in the Modulation tab's matrix.",
        "Read each set top to bottom: 1 picks the scale, chord or harmonic series; 2 gives every voice a step of it; 3 tunes the result; "
        "4 is the set's own step sequencer: every Tick it moves to the next slot (each slot its own scale) and draws the random octave, key and transpose again. "
        "The displays show the notes for a played C3, before detune and vibrato; controls the chosen Tonal Mode does not use are left out.",
        "The instrument's own LFOs: LFO 1 and LFO 2 run once per voice (the dots), the Mono LFOs once for all and reach one destination each.",
    };
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::TextColored(ImColor(scBoxPal::textDim), "%s", notes[std::clamp(tab, 0, 2)]);
    ImGui::PopTextWrapPos();
    ui.labelW = 70;
}

// (the Pitch tab is drawn by drawPitchTab: every key of the layouts is drawn)
inline bool scPolycombBetaBox::pitchKeyUsed(const std::string&) { return true; }

// PolycombBox's stages in the Sound tab: their switch when the Engine is PolycombBox or the switch is not at the
// ensemble's choice; their amounts only while their stage plays. An ordinary preset shows none of them.
inline bool scPolycombBetaBox::engineKeyShown(const std::string& key) {
    const bool box = engine.get() == 1;
    if(key == "Shaper") return box || soundValue("Shaper", 0) != 0;
    if(key == "Drive" || key == "Shaper_Mix") return int(soundValue("Shaper", 0)) == 1;
    if(key == "Trem_Law") return box || soundValue("Trem_Law", 0) != 0;
    if(key == "Trem_Random" || key == "Trem_Roundness") return int(soundValue("Trem_Law", 0)) == 1;
    if(key == "FM_Index") return box || soundValue("FM_Index", 0) != 0;
    return true;
}

// The pitch model (scPolycombBetaPitch.h) fed with the window's controls
inline const pcbPitch::Library& scPolycombBetaBox::pitchLibrary() {
    static const pcbPitch::Library lib = pcbPitch::makeLibrary(polycombBetaBoxData::scales);
    return lib;
}
inline float scPolycombBetaBox::scValue(const std::string& sc) {
    static std::map<std::string, float> defaults;
    if(soundBySc.empty()) for(auto& c : sound) soundBySc[c->sc] = c.get();
    if(const auto it = soundBySc.find(sc); it != soundBySc.end()) return it->second->value();
    if(defaults.empty()) {   // (a control the node does not have: the SynthDef's default)
        try { for(const auto& item : ofJson::parse(polycombBetaBoxData::controls)) defaults[item["sc"].get<std::string>()] = item["def"].get<float>(); } catch(...) {}
    }
    const auto it = defaults.find(sc);
    return it == defaults.end() ? 0.0f : it->second;
}
inline pcbPitch::Map scPolycombBetaBox::pitchMap() {
    return pcbPitch::fromParams([this](const std::string& key, float& v) {
        if(!mapByKey.count(key)) return false;
        v = mapValue(key); return true;
    }, mapDefaults, [this](const std::string& key, std::vector<float>& v) {
        if(!mapByKey.count(key)) return false;
        v = mapVector(key); return true;
    });
}
inline pcbPitch::Tuning scPolycombBetaBox::pitchTuning() {
    pcbPitch::Tuning tu;
    tu.played = 60.0f;
    tu.transpose = scValue("transpose"); tu.gpitch = scValue("gpitch"); tu.fine = scValue("fine"); tu.bend = scValue("bend");
    tu.pitch = {scValue("oscpitch"), scValue("combpitch")};
    tu.octave8 = {scValue("oscoct8"), scValue("comboct8")};
    tu.setFine = {scValue("oscfine"), scValue("combfine")};
    const auto ext = extValues();              // each voice's incoming note, as the synth gets it
    for(int v = 0; v < pcbPitch::NV; ++v) tu.incoming[v] = ext[pcbPitch::E_VOICES + v];
    return tu;
}

// The notes of a set's sounding voices for a played C3 (60), as the SynthDef's PITCH block makes them, every law
// (the pitch model of scPolycombBetaPitch.h): {lowest, highest} per voice, the two ends of its random index.
// Without detune, vibratos, LFO 2 and what the clocks draw later (their start values, or the most likely octave).
inline bool scPolycombBetaBox::voiceNotes(bool comb, std::vector<std::pair<float, float>>& notes) {
    const float voices = scValue("voices");
    const auto arrays = pcbPitch::pitchArrays(pitchMap(), voices, pitchLibrary());
    const auto tuning = pitchTuning();
    const auto lo = pcbPitch::notes(arrays, voices, pitchLibrary(), tuning, pcbPitch::staticDraws(arrays, 0.0f));
    const auto hi = pcbPitch::notes(arrays, voices, pitchLibrary(), tuning, pcbPitch::staticDraws(arrays, 1.0f));
    const int s = comb ? 1 : 0;
    notes.clear();
    for(size_t v = 0; v < lo[s].size(); ++v) notes.push_back({std::min(lo[s][v], hi[s][v]), std::max(lo[s][v], hi[s][v])});
    return true;
}

// ── The displays ─────────────────────────────────────────────────────────────

inline void scPolycombBetaBox::drawGraphic(int graphic, float w, ImU32 color) {
    if(graphic == GNone) return;
    const float z = scBoxLayout::zoom();
    const float h = (graphic == GVoices ? 34.0f : graphic == GOscNotes || graphic == GCombNotes ? 150.0f : graphic == GOscSeq || graphic == GCombSeq ? 46.0f : 84.0f) * z;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
    const float pad = 5.0f * z;
    const ImU32 soft = (color & 0x00FFFFFF) | (70u << 24);
    auto box = [&]{ dl->AddRectFilled(a, b, scBoxPal::canvas, 3.0f * z); dl->AddRect(a, b, scBoxPal::border, 3.0f * z); };
    auto place = [&]{ ImGui::Dummy(ImVec2(w, h)); ImGui::Spacing(); };
    auto label = [&](const char* text){ dl->AddText(ImVec2(a.x + 4 * z, b.y - ImGui::GetTextLineHeight() - 2 * z), scBoxPal::textDim, text); };
    // y(x): x 0..1 across the box, y 0..1 from its bottom
    auto plot = [&](const std::function<float(float)>& f, int steps, ImU32 col, float thick = 1.8f){
        std::vector<ImVec2> pts;
        pts.reserve(steps + 1);
        for(int i = 0; i <= steps; ++i) {
            const float x = float(i) / steps;
            pts.push_back(ImVec2(a.x + pad + x * (w - 2 * pad), b.y - pad - ofClamp(f(x), 0.0f, 1.0f) * (h - 2 * pad)));
        }
        dl->AddPolyline(pts.data(), (int)pts.size(), col, 0, thick * z);
    };
    auto hash = [](int i){ const float r = std::sin(i * 12.9898f + 4.1f) * 43758.547f; return r - std::floor(r); };
    auto frac = [](float x){ return x - std::floor(x); };
    auto envelope = [&](const char* id, const char* A, const char* D, const char* S, const char* R){
        auto *ca = soundControl(A), *cd = soundControl(D), *cs = soundControl(S), *cr = soundControl(R);
        if(!ca || !cd || !cs || !cr) return;
        // a straight attack, decay and release as time constants: drawn with the editor's curves fixed
        scEnvCurve::ADSR e{ca->f.get(), cd->f.get(), cs->f.get(), cr->f.get(), {0.0f, scEnvCurve::kDefault, scEnvCurve::kDefault}};
        if(scEnvCurve::editADSR(id, ImVec2(w, h), e, color, scBoxPal::canvas, false, cr->f.getMax())) {
            ca->f = ofClamp(e.a, ca->f.getMin(), ca->f.getMax());
            cd->f = ofClamp(e.d, cd->f.getMin(), cd->f.getMax());
            cs->f = ofClamp(e.s, cs->f.getMin(), cs->f.getMax());
            cr->f = ofClamp(e.r, cr->f.getMin(), cr->f.getMax());
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Drag the points: attack, decay and sustain, release");
        ImGui::Spacing();
    };
    // the filters' six types on one two-pole state-variable shape (a drawing of the type, not a measurement)
    auto response = [&](int type, float note, float resonance){
        box();
        const float fc = ofClamp(440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f), 10.0f, 22000.0f);
        const float damp = std::max(0.04f, 2.0f * (1.0f - ofClamp(resonance, 0.0f, 0.98f)));
        for(float f : {100.0f, 1000.0f, 10000.0f}) {
            const float x = a.x + w * std::log(f / 20.0f) / std::log(1000.0f);
            dl->AddLine(ImVec2(x, a.y + 1), ImVec2(x, b.y - 1), scBoxPal::grid);
        }
        const float zeroY = a.y + h * 0.38f;
        dl->AddLine(ImVec2(a.x, zeroY), ImVec2(b.x, zeroY), scBoxPal::gridStrong);
        std::vector<ImVec2> pts;
        for(int i = 0; i <= 96; ++i) {
            const float x = 20.0f * std::pow(1000.0f, i / 96.0f) / fc;
            const std::complex<float> den(1.0f - x * x, damp * x);
            const std::complex<float> lp = 1.0f / den, bp = std::complex<float>(0.0f, x) / den, hp = -(x * x) / den;
            const std::complex<float> shapes[6] = {hp, bp, lp, bp * bp, bp * lp, lp * lp};
            const float db = 20.0f * std::log10(std::max(1e-6f, std::abs(shapes[std::clamp(type, 0, 5)])));
            pts.push_back(ImVec2(a.x + w * i / 96.0f, ofClamp(zeroY - db * h / 66.0f, a.y + 2, b.y - 2)));
        }
        dl->AddPolyline(pts.data(), (int)pts.size(), color, 0, 2.0f * z);
        char text[32];
        if(fc >= 1000.0f) std::snprintf(text, sizeof(text), "%.2f kHz", fc / 1000.0f); else std::snprintf(text, sizeof(text), "%.0f Hz", fc);
        label(text);
        place();
    };
    // one cycle of an LFO wave, 0..1 (Random and Brown: eight draws of a fixed sequence)
    auto lfoWave = [&](int wave, float p, float width){
        p = frac(p);
        switch(wave) {
            case 0: return p;
            case 1: return 1.0f - p;
            case 2: return p < (1.0f + width) * 0.5f ? 1.0f : 0.0f;
            case 3: return 1.0f - std::abs(2.0f * p - 1.0f);
            case 4: return 0.5f - 0.5f * std::cos(TWO_PI * p);
            case 5: return hash(int(p * 8.0f));
            default: {
                const float t = p * 8.0f, k = std::floor(t), u = 0.5f - 0.5f * std::cos(PI * (t - k));
                return hash(int(k)) * (1.0f - u) + hash((int(k) + 1) % 8) * u;
            }
        }
    };
    auto polyLfo = [&](const std::string& n){
        box();
        const int wave = int(soundValue(n + "_Wave", 4));
        const float width = soundValue(n + "_Pulse_Width", 0), power = std::max(0.01f, soundValue(n + "_Exp", 1));
        const float steps = soundValue(n + "_Steps", 0), scale = soundValue(n + "_Scale", 1), offset = soundValue(n + "_Offset", 0);
        auto value = [&](float p){
            float v = std::pow(ofClamp(lfoWave(wave, p, width), 0.0f, 1.0f), power);
            if(steps >= 1.0f) v = std::round(v * steps) / steps;
            return ofClamp(v * scale + offset, 0.0f, 1.0f);
        };
        dl->AddLine(ImVec2(a.x + pad, b.y - pad), ImVec2(b.x - pad, b.y - pad), scBoxPal::grid);
        plot(value, 160, color);
        // where each sounding voice is on the cycle right after a restart (Phase and Spread; the random share is not drawn)
        const int voices = std::clamp(int(soundValue("Voices", 24)), 1, 24);
        const float phase = soundValue(n + "_Phase", 0), spread = soundValue(n + "_Spread", 0);
        for(int v = 0; v < voices; ++v) {
            const float p = frac(phase + spread * v / voices);
            dl->AddCircleFilled(ImVec2(a.x + pad + p * (w - 2 * pad), b.y - pad - value(p) * (h - 2 * pad)), 2.4f * z, IM_COL32(255, 255, 255, 200));
        }
        place();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("One cycle. The dots: the voices' places on it (Phase, Spread)");
    };
    auto monoLfo = [&](const std::string& n){
        box();
        const int wave = int(soundValue(n + "_Wave", 4));
        const float width = soundValue(n + "_Width", 0), steps = soundValue(n + "_Steps", 0), amount = soundValue(n + "_Amount", 0);
        const float power = std::max(0.01f, width < 0 ? 1.0f + width : 1.0f + 7.0f * width);
        auto value = [&](float p){
            float v = std::pow(ofClamp(lfoWave(wave, p, width), 0.0f, 1.0f), power);
            if(steps >= 1.0f) v = std::round(v * steps) / steps;
            return v;
        };
        dl->AddLine(ImVec2(a.x + pad, b.y - pad), ImVec2(b.x - pad, b.y - pad), scBoxPal::grid);
        plot(value, 160, soft, 1.4f);                                         // the wave
        plot([&](float p){ return value(p) * amount; }, 160, color);           // what reaches the destination
        place();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("One cycle: the wave (dim) and the wave times Amount");
    };
    // the index each voice plays in its scale or harmonic series, and how far Random can raise it
    auto mapping = [&](const std::string& n){
        box();
        const int voices = std::clamp(int(soundValue("Voices", 24)), 1, 24);
        const int wave = int(soundValue(n + "_Map_Wave", 0));
        const float step = soundValue(n + "_Map_Step", 0), length = soundValue(n + "_Map_Length", 1), random = soundValue(n + "_Map_Random", 0);
        const float q = soundValue(n + "_Map_Q", 0);
        const bool invert = soundValue(n + "_Map_Invert", 0) > 0.5f;
        std::vector<float> index(voices);
        float lo = 0.0f, hi = 1.0f;
        for(int v = 0; v < voices; ++v) {
            const float t = length * v / voices;
            const float u = wave == 0 ? (t < 1.0f ? t : frac(t)) : wave == 1 ? 1.0f - std::abs(2.0f * frac(t) - 1.0f) : 0.5f - 0.5f * std::cos(TWO_PI * t);
            float i = step * voices * u;
            if(invert) i = step * voices - i;
            if(q >= 1.0f) i = std::round(i / q) * q;
            index[v] = i;
            lo = std::min(lo, i); hi = std::max(hi, i + random);
        }
        const float bw = (w - 2 * pad) / voices, span = std::max(1.0f, hi - lo);
        auto y = [&](float i){ return b.y - pad - (i - lo) / span * (h - 2 * pad); };
        dl->AddLine(ImVec2(a.x + pad, y(0)), ImVec2(b.x - pad, y(0)), scBoxPal::gridStrong);
        for(int v = 0; v < voices; ++v) {
            const float x0 = a.x + pad + v * bw + 1, x1 = a.x + pad + (v + 1) * bw - 1;
            if(random > 0.0f) dl->AddRectFilled(ImVec2(x0, y(index[v] + random)), ImVec2(x1, y(index[v])), soft);
            dl->AddRectFilled(ImVec2(x0, std::min(y(index[v]), y(0))), ImVec2(x1, std::max(y(index[v]), y(0)) + 1), color);
        }
        place();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each voice's index (Wave, Step, Length, Invert, Q).\nThe lighter part: how far Random can raise it");
    };

    switch(graphic) {
        case GAmpEnv:  envelope("##ampEnv", "Attack", "Decay", "Sustain", "Release"); break;
        case GPostEnv: envelope("##postEnv", "Post_Env_Attack", "Post_Env_Decay", "Post_Env_Sustain", "Post_Env_Release"); break;
        case GPre:     response(int(soundValue("Pre_Type", 2)), soundValue("Pre_Cut", 107), soundValue("Pre_Resonance", 0)); break;
        case GPost:    response(int(soundValue("Post_Type", 2)), 20.0f + 100.0f * soundValue("Cut", 0.17f), soundValue("Post_Resonance", 0)); break;
        case GLfo1:    polyLfo("LFO_1"); break;
        case GLfo2:    polyLfo("LFO_2"); break;
        case GMono1:   monoLfo("Mono_LFO_1"); break;
        case GMono2:   monoLfo("Mono_LFO_2"); break;
        case GOscNotes: case GCombNotes: {
            // every sounding voice's note (this set bright, the other one dim), octave lines at each C
            box();
            const bool comb = graphic == GCombNotes;
            std::vector<std::pair<float, float>> own, other;
            const bool drawn = voiceNotes(comb, own);
            const bool otherDrawn = voiceNotes(!comb, other);
            if(!drawn) {
                const char* text = "Older pitch law (Tonal Mode): notes not drawn";
                dl->AddText(ImVec2(a.x + 6 * z, a.y + h * 0.5f - ImGui::GetTextLineHeight() * 0.5f), scBoxPal::textDim, text);
                place();
                break;
            }
            float lo = 1e9f, hi = -1e9f;
            for(const auto& p : own) { lo = std::min(lo, p.first); hi = std::max(hi, p.second); }
            if(otherDrawn) for(const auto& p : other) { lo = std::min(lo, p.first); hi = std::max(hi, p.second); }
            lo = std::floor((lo - 2.0f) / 12.0f) * 12.0f; hi = std::ceil((hi + 2.0f) / 12.0f) * 12.0f;
            if(hi - lo < 24.0f) hi = lo + 24.0f;
            const float left = a.x + 26.0f * z, right = b.x - pad;
            auto y = [&](float note){ return b.y - pad - (note - lo) / (hi - lo) * (h - 2 * pad); };
            const int every = hi - lo > 72.0f ? 24 : 12;
            for(int c = int(lo); c <= int(hi); c += every) {
                dl->AddLine(ImVec2(left, y(c)), ImVec2(right, y(c)), scBoxPal::gridStrong);
                char name[16];
                std::snprintf(name, sizeof(name), "C%d", c / 12 - 2);            // 60 = C3
                dl->AddText(ImVec2(a.x + 3 * z, y(c) - ImGui::GetTextLineHeight() * 0.5f), scBoxPal::textDim, name);
            }
            const ImU32 dim = IM_COL32(255, 255, 255, 60);
            auto marks = [&](const std::vector<std::pair<float, float>>& notes, ImU32 col, ImU32 range, float thick){
                const float bw = (right - left) / std::max<size_t>(1, notes.size());
                for(size_t v = 0; v < notes.size(); ++v) {
                    const float x0 = left + v * bw + 1, x1 = left + (v + 1) * bw - 1;
                    if(notes[v].second > notes[v].first)
                        dl->AddRectFilled(ImVec2((x0 + x1) * 0.5f - z, y(notes[v].second)), ImVec2((x0 + x1) * 0.5f + z, y(notes[v].first)), range);
                    dl->AddRectFilled(ImVec2(x0, y(notes[v].first) - thick * z), ImVec2(x1, y(notes[v].first) + thick * z), col, 1.5f * z);
                }
            };
            if(otherDrawn) marks(other, dim, 0, 1.0f);
            marks(own, color, soft, 2.0f);
            place();
            if(ImGui::IsItemHovered()) {
                const float mouseNote = lo + (b.y - pad - ImGui::GetMousePos().y) / (h - 2 * pad) * (hi - lo);
                static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
                const int nearest = int(std::round(mouseNote));
                ImGui::SetTooltip("%s%d\nOne mark per voice, left to right, for a played C3.\nThe thin line above a mark: how far Random can move it.\nDim marks: the %s.",
                                  names[((nearest % 12) + 12) % 12], int(std::floor(nearest / 12.0f)) - 2, comb ? "oscillators" : "resonators");
            }
            break;
        }
        case GOscSeq: case GCombSeq: {
            // the set's sequencer: four slots, the ones in use lit, each with the scale it plays
            box();
            const bool comb = graphic == GCombSeq;
            const int slots = std::clamp(int(soundValue(comb ? "Comb_Seq_Slots" : "Osc_Slots", 1)), 1, 4);
            const char* scaleKeys[4] = {comb ? "Comb_Scale" : "Osc_Scale", "Comb_Scale_2", "Seq_Scale_3", "Seq_Scale_4"};
            const float sw = (w - 2 * pad) / 4.0f;
            for(int k = 0; k < 4; ++k) {
                const ImVec2 s0(a.x + pad + k * sw + 1, a.y + pad), s1(a.x + pad + (k + 1) * sw - 1, b.y - pad);
                const bool used = k < slots;
                dl->AddRectFilled(s0, s1, used ? soft : scBoxPal::header, 3.0f * z);
                if(used) dl->AddRect(s0, s1, color, 3.0f * z);
                char number[8];
                std::snprintf(number, sizeof(number), "%d", k + 1);
                dl->AddText(ImVec2(s0.x + 4 * z, s0.y + 1 * z), used ? IM_COL32(255, 255, 255, 230) : scBoxPal::textDim, number);
                if(used) {
                    const auto names = dropdowns.names(scaleKeys[k]);
                    const int index = int(soundValue(scaleKeys[k], 0));
                    if(index >= 0 && index < (int)names.size()) {
                        dl->PushClipRect(s0, s1, true);
                        dl->AddText(ImVec2(s0.x + 4 * z, s1.y - ImGui::GetTextLineHeight() - 1 * z), IM_COL32(255, 255, 255, 200), names[index]);
                        dl->PopClipRect();
                    }
                }
            }
            place();
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("The %s' step sequencer: every Tick it moves to the next slot in use (Slots) and plays that slot's scale.\n"
                                  "Slot 1 is the set's own Scale; slots 2 to 4 are Scale 2, 3 and 4, shared by both sets.\n"
                                  "With one slot it stays on its Scale and only the random draws below happen on each step.", comb ? "resonators" : "oscillators");
            break;
        }
        case GOscMap:  mapping("Osc"); break;
        case GCombMap: mapping("Comb"); break;
        case GOsc: {
            // two cycles of the source (FM, noise colour and the random sources: a drawing of the kind of wave)
            box();
            const int wave = int(soundValue("Osc_Wave", 0));
            const float pw = soundValue("Osc_PW", 0);
            const bool shaped = soundValue("Osc_Shaper", 0) > 0.5f && wave != 5 && wave != 6 && wave != 7;
            const float power = std::max(0.05f, pw < 0 ? 1.0f + pw : 1.0f + 15.0f * pw);
            dl->AddLine(ImVec2(a.x + pad, a.y + h * 0.5f), ImVec2(b.x - pad, a.y + h * 0.5f), scBoxPal::grid);
            plot([&](float x){
                const float p = frac(x * 2.0f);
                float v;
                switch(wave) {
                    case 0: case 1: v = 2.0f * p - 1.0f; break;
                    case 2: v = p < (1.0f + pw) * 0.5f ? 1.0f : -1.0f; break;
                    case 3: v = 1.0f - 4.0f * std::abs(p - 0.5f); break;
                    case 4: v = std::sin(TWO_PI * p); break;
                    case 5: v = 2.0f * hash(int(x * 96.0f)) - 1.0f; break;
                    case 6: v = hash(int(x * 64.0f)) > 0.88f ? 1.0f : 0.0f; break;
                    case 7: v = p < 0.03f ? 1.0f : 0.0f; break;
                    default: v = 0.5f * ((2.0f * p - 1.0f) + (2.0f * frac(x * 2.0f * 1.5f) - 1.0f)); break;
                }
                if(shaped) v = (v < 0 ? -1.0f : 1.0f) * std::pow(std::abs(v), power);
                return 0.5f + 0.46f * v;
            }, 192, color);
            place();
            break;
        }
        case GComb: {
            // the resonator over eight harmonics of its pitch: 1 / (1 - g z^-T), mixed with the dry signal
            box();
            const int type = int(soundValue("Comb_Type", 0));
            const float g = ofClamp(type == 0 ? soundValue("Comb_Gain", 0.99f) : soundValue("Comb_Feedback", 0.99f), -0.999f, 0.999f);
            const float mix = soundValue("Comb_Mix", 0.68f);
            for(int k = 1; k < 8; ++k) {
                const float x = a.x + pad + (w - 2 * pad) * k / 8.0f;
                dl->AddLine(ImVec2(x, a.y + 1), ImVec2(x, b.y - 1), scBoxPal::grid);
            }
            plot([&](float x){
                const std::complex<float> comb = 1.0f / (1.0f - g * std::polar(1.0f, -float(TWO_PI) * (x * 8.0f + 0.5f)));
                const float db = 20.0f * std::log10(std::max(1e-4f, std::abs((1.0f - mix) + mix * comb)));
                return (db + 12.0f) / 60.0f;                                   // -12 .. +48 dB
            }, 320, color);
            label("harmonics of the resonator's pitch");
            place();
            break;
        }
        case GVoices: {
            // the sounding voices of the 24
            box();
            const int voices = std::clamp(int(soundValue("Voices", 24)), 1, 24);
            const float bw = (w - 2 * pad) / 24.0f;
            for(int v = 0; v < 24; ++v)
                dl->AddRectFilled(ImVec2(a.x + pad + v * bw + 1, a.y + pad), ImVec2(a.x + pad + (v + 1) * bw - 1, b.y - pad),
                                  v < voices ? color : scBoxPal::header, 2.0f * z);
            place();
            break;
        }
        default: break;
    }
}

// ── The Pitch tab: PolycombBox's map columns over the pitch map ──────────────
// What a PolycombBox user knows: per set a map in three columns (1 the scale, 2 which step each voice plays, 3 tuning
// and vibrato) and the notes it makes. One law for every sound (older presets come in as Custom shapes where their
// PolyComb version placed the voices its own way); the Harmony steps and the moving parts (Motion) are one line each
// until a sound uses them.

// a map setting (scPolycombBetaPitch.h fields()) with its own tooltip
inline void scPolycombBetaBox::mapControl(const std::string& key, const char* label, float w, const char* fmt, bool log) {
    const auto it = mapByKey.find(key);
    if(it == mapByKey.end()) return;
    auto& m = *it->second;
    if(m.kind == pcbPitch::KFloat) ui.slider(m.f, label, w, fmt, log);
    else if(m.kind == pcbPitch::KBool) ui.toggle(m.b, label);
    else if(!dropdowns.names(key).empty()) ui.combo(m.i, label, w);
    else ui.sliderInt(m.i, label, w);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        for(const auto& f : pcbPitch::fields()) if(f.key == key) { ImGui::SetTooltip("%s", f.tip.c_str()); break; }
}
// A table's Scale menu: User, the global bank's scales and chords (Supercollider/Pitchclass, read again when the menu
// opens and a file changed), then PolyComb's own tables under Legacy (older presets keep theirs). A search field on top.
inline void scPolycombBetaBox::tableCombo(const std::string& prefix, const char* label, float w) {
    const auto it = mapByKey.find(prefix + "Scale");
    if(it == mapByKey.end()) return;
    auto& param = it->second->i;
    const std::string key = param.getEscapedName();
    const int value = param.get();
    const int bits = int(std::lround(mapValue(prefix + "Bank")));
    const std::string current = tableLabel(prefix);
    auto lower = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); }); return s; };
    auto notesText = [](const std::vector<float>& notes) {
        std::string s;
        for(float n : notes) s += (s.empty() ? "" : " ") + ofToString(n);
        return s;
    };
    ImGui::PushID(key.c_str());
    ui.labelled(label, key, w);
    if(ImGui::BeginCombo("##v", current.c_str(), ImGuiComboFlags_HeightLarge)) {
        static char filter[64] = "";
        const bool appearing = ImGui::IsWindowAppearing();
        if(appearing) { loadPitchBank(); filter[0] = 0; ImGui::SetKeyboardFocusHere(); }
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##find", "Search: m9, dorian, 7#11 ...", filter, sizeof(filter));
        const std::string find = lower(filter);
        auto shown = [&](const std::string& name) { return find.empty() || lower(name).find(find) != std::string::npos; };
        int count = 0;
        if(shown("User")) {
            ++count;
            if(ImGui::Selectable("User", value == pcbPitch::USER_TABLE)) param = pcbPitch::USER_TABLE;
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Your own notes, drawn on the keyboard");
        }
        auto group = [&](const char* title, const std::vector<BankEntry>& list) {
            bool head = false;
            for(const auto& e : list) {
                const std::string name = e.name.substr(e.name.find(": ") + 2);
                if(!shown(name)) continue;
                if(!head) { ImGui::Separator(); ImGui::TextDisabled("%s", title); head = true; }
                ++count;
                const bool selected = value == pcbPitch::BANK_TABLE && e.bits == bits && current == e.name;
                ImGui::PushID(&e);
                if(!e.bits) ImGui::BeginDisabled();
                if(ImGui::Selectable(name.c_str(), selected)) pickBankEntry(prefix, e);
                if(!e.bits) ImGui::EndDisabled();
                if(selected && appearing) ImGui::SetScrollHereY();
                if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip(e.bits ? "%s" : "%s\n(a note past 23 or a fraction: the map cannot hold it)", notesText(e.notes).c_str());
                ImGui::PopID();
            }
        };
        group("Scales", scaleBank);
        group("Chords", chordBank);
        {   // PolyComb's own tables: kept, at their numbers, for the presets that use them
            bool head = false;
            const auto& legacy = legacyScaleNames();
            for(int r = 0; r < (int)legacy.size(); ++r) {
                if(!shown(legacy[r])) continue;
                if(!head) { ImGui::Separator(); ImGui::TextDisabled("Legacy (PolyComb's own tables)"); head = true; }
                ++count;
                ImGui::PushID(r);
                if(ImGui::Selectable(legacy[r].c_str(), value == r)) param = r;
                if(value == r && appearing) ImGui::SetScrollHereY();
                if(ImGui::IsItemHovered()) {
                    const auto& rows = pitchLibrary().rows;
                    ImGui::SetTooltip("%s", r < (int)rows.size() ? notesText(rows[r]).c_str() : "");
                }
                ImGui::PopID();
            }
        }
        if(!count) ImGui::TextDisabled("Nothing matches \"%s\"", filter);
        ImGui::EndCombo();
    }
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
        pcbPitch::Table t; pcbPitch::putScale(t, float(value)); t.mask = int(std::lround(mapValue(prefix + "User"))); t.bank = bits;
        const auto& rows = pitchLibrary().rows;
        const std::vector<float> notes = t.dynamic() ? t.notes() : (t.row < (int)rows.size() ? rows[t.row] : std::vector<float>{0});
        ImGui::SetTooltip("%s\nNotes: %s\n\nScales and chords come from the global bank (Supercollider/Pitchclass): add one there and it appears here.\nA preset keeps the notes it was saved with.",
                          current.c_str(), notesText(notes).c_str());
    }
    if(ui.menu) ui.menu(key);
    ImGui::PopID();
}
// a SynthDef control under the Pitch tab's name for it
inline void scPolycombBetaBox::soundSlider(const std::string& key, const char* label, float w, const char* fmt, const char* tip) {
    auto* c = soundControl(key);
    if(!c || c->discrete) return;
    ui.slider(c->f, label, w, fmt, c->log);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tip);
}
// one slider showing the sum of stored parts (Transpose = Pitch + 12 x Octave, Detune = Detune + Wide, ...): what is
// heard; moving it changes the parts through `set`
inline void scPolycombBetaBox::combined(const char* id, const char* label, float w, float value, float lo, float hi, const char* fmt,
                                        const char* tip, const std::function<void(float)>& set, const std::vector<std::string>& keys) {
    ImGui::PushID(id);
    ui.labelled(label, keys.empty() ? std::string(id) : keys.front(), w);
    float v = value;
    if(ImGui::SliderFloat("##v", &v, std::min(lo, value), std::max(hi, value), fmt)) set(v);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tip);
    if(!keys.empty() && ui.menu) ui.menu(keys.front());
    ImGui::PopID();
}

inline void scPolycombBetaBox::drawPitchTab(float w) {
    const float z = scBoxLayout::zoom(), savedLabel = ui.labelW;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * z, 3 * z));
    // the instrument: what moves every voice at once
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    bool firstItem = true;
    auto next = [&](float width) {
        if(firstItem) { firstItem = false; return; }
        if(ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 12 * z + width <= right) ImGui::SameLine(0, 12 * z);
    };
    const float sw = 190 * z;
    ui.labelW = 62;
    auto global = [&](const char* key, const char* label, const char* fmt, const char* tip) {
        next(sw); ImGui::BeginGroup(); soundSlider(key, label, sw, fmt, tip); ImGui::EndGroup();
    };
    global("Transpose", "Transpose", "%+.2f st", "Semitones on every voice (a modulation target: Pitch)");
    global("Glide", "Glide", "%.4f s", "How long the played note takes to reach a new note");
    global("Detune", "Detune", "%.3f", "Added to both sets' detune (a modulation target)");
    global("Vib_A", "Vib Amp", "%.3f st", "One vibrato for every voice: its depth in semitones (a modulation target)");
    global("Vib_F", "Vib Rate", "%.3f", "Its rate: 0.06 .. 16 Hz");
    // Fine and Bend: the older Global Pitch knobs, kept for sounds and timelines that move them
    for(const char* key : {"Fine", "Bend"})
        if(std::abs(soundValue(key, 0.5f) - 0.5f) > 1e-6f || controls.published.count(key))
            global(key, key, "%.3f", key[0] == 'F' ? "Global Pitch Fine: 0.5 = none, 0 .. 1 = -1 .. +1 semitone" : "Global Pitch Bend: 0.5 = none, 0 .. 1 = -12 .. +12 semitones");
    next(220 * z);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Pitch %s / %.1f   |   %d voices", scPitchMapView::noteName(scGateVoices::at(pitch.get(), 0, 60.0f)).c_str(),
                        scGateVoices::at(pitch.get(), 0, 60.0f), pcbPitch::voicesOf(scValue("voices")));
    ImGui::Spacing();
    // the two maps always side by side (oscillators left, resonators right), each at least readable: a narrow
    // window scrolls sideways instead of stacking or clipping the resonators' map
    const float cw = std::max((w - scBoxLayout::gapW()) * 0.5f, 540 * z);
    ImGui::BeginGroup(); drawMapCard(0, cw); ImGui::EndGroup();
    ImGui::SameLine(0, scBoxLayout::gapW());
    ImGui::BeginGroup(); drawMapCard(1, cw); ImGui::EndGroup();
    ImGui::Spacing();
    drawHarmonySteps(w);
    drawMotion(w);
    ui.labelW = savedLabel;
    ImGui::PopStyleVar();
}

inline void scPolycombBetaBox::drawMapCard(int s, float w) {
    const float z = scBoxLayout::zoom();
    const ImU32 accent = s == 0 ? IM_COL32(150, 165, 255, 255) : IM_COL32(236, 178, 96, 255);
    const std::string P = s == 0 ? "Osc_Map_" : "Comb_Map_", S = s == 0 ? "Osc_" : "Comb_";
    const auto& lib = pitchLibrary();
    const pcbPitch::Map map = pitchMap();
    const auto arrays = pcbPitch::pitchArrays(map, scValue("voices"), lib);
    const pcbPitch::Set& set = map.set[s];
    const int notes = set.notes;
    const bool stepsLaw = notes == pcbPitch::ScaleSteps, keyMap = notes == pcbPitch::KeyMap, harmonic = notes == pcbPitch::Harmonics;
    const bool played = notes == pcbPitch::PlayedNotes;
    // a random octave / key that is never drawn again is a fixed offset: shown inside Octave / Shift
    const float* p = arrays.set.data() + pcbPitch::SET_STRIDE * s;
    const bool stepping = p[pcbPitch::S_STEPS] > 1.5f;
    const bool octDrawn = set.octOnClock || stepping || set.octOnNote;
    const float octExtra = octDrawn ? 0.0f : set.octStart;
    const float keyExtra = (s == 1 && stepsLaw && !(stepping || set.keyOnClock)) ? set.keyStart : 0.0f;
    ImGui::PushID(P.c_str());
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * z, 1 * z));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5 * z, 2 * z));
    ui.sectionHeader(s == 0 ? "Oscillators map" : "Resonators map", w, nullptr, accent);
    const float gap = 12 * z, col = (w - 2 * gap) / 3;
    // 1  the scale
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(accent), "%s", harmonic ? "1  HARMONIC SERIES" : keyMap ? "1  KEY MAP" : played ? "1  INCOMING PITCHES" : "1  SCALE");
    ui.labelW = 45;
    mapControl(P + "Notes", "Map", col);
    if(stepsLaw || keyMap) {
        tableCombo(P, "Scale", col);
        ui.labelW = 45;
        if(stepsLaw) mapControl(P + "Root", "Root", col, "%+.0f st");
        std::vector<float> table = set.table.dynamic() ? set.table.notes() : (set.table.row < (int)lib.rows.size() ? lib.rows[set.table.row] : std::vector<float>{0});
        const int mask = pcbPitch::maskOf(table);
        // (a bank scale or chord inside the octave shows on the keyboard too: drawing on it makes it a User scale)
        if(stepsLaw && mask) {
            if(scPitchMapView::scaleEditor(table, ((int)std::lround(set.root) % 12 + 12) % 12, col, 110 * z, z, accent)) {
                std::sort(table.begin(), table.end());
                const int edited = pcbPitch::maskOf(table);
                if(edited) { setMapValue(P + "User", float(edited)); setMapValue(P + "Scale", float(pcbPitch::USER_TABLE)); }
            }
        } else {
            // a key map (12 keys, each landing on a note) or a table with repeated or fractional notes: shown, not drawn
            std::string text;
            for(size_t k = 0; k < table.size(); ++k) {
                char one[24];
                if(keyMap) std::snprintf(one, sizeof(one), "%s>%g%s", scPitchMapView::pitchClass((int)k), table[k], k % 4 == 3 ? "\n" : "  ");
                else std::snprintf(one, sizeof(one), "%g%s", table[k], k + 1 < table.size() ? " " : "");
                text += one;
            }
            const bool bankChord = set.table.isBank() && !keyMap;
            if(bankChord) {   // a chord past the octave (m9: 0 3 7 10 14): its notes and their names
                text = "Notes " + text + "\n";
                for(size_t k = 0; k < table.size(); ++k) {
                    const int pc = (int(std::lround(table[k] + set.root)) % 12 + 12) % 12;
                    text += std::string(k ? " " : "") + scPitchMapView::pitchClass(pc) + (table[k] >= 12 ? "'" : "");
                }
            }
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + col);
            ImGui::TextDisabled("%s", text.c_str());
            ImGui::PopTextWrapPos();
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", keyMap ? "Each of the 12 keys (the voice's step, in semitones) lands on this note"
                                  : bankChord ? "The chord's notes, semitones above the root (' : the octave above).\nVoice after voice climbs them; after the last, they repeat an octave higher.\nPick User to draw your own notes on the keyboard."
                                  : "The table's notes, in semitones");
        }
    } else if(harmonic) {
        const auto a = ImGui::GetCursorScreenPos(); auto* dl = ImGui::GetWindowDrawList();
        const float h = 70 * z; scPitchMapView::frame(dl, a, ImVec2(a.x + col, a.y + h), z);
        for(int i = 1; i <= 8; ++i) {
            const float y = a.y + h - (std::log2(float(i)) / 3.0f) * (h - 16 * z) - 5 * z;
            const float x = a.x + (i - 1) * col / 8;
            dl->AddLine(ImVec2(x + 5 * z, a.y + h - 5 * z), ImVec2(x + 5 * z, y), accent, 3 * z);
            scPitchMapView::smallText(dl, ImVec2(x + 2 * z, y - 12 * z), scBoxPal::textDim, "x" + ofToString(i), z);
        }
        ImGui::Dummy(ImVec2(col, h));
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("A voice's step is a harmonic number: 1, 2, 3 ... = the base note x 1, 2, 3 (2x = +12 st, 4x = +24 st)");
        ImGui::TextDisabled("Base: 60 + Shift + Octave");
    } else {
        std::string held;
        for(float n : heldNotes) held += scPitchMapView::noteName(n) + " ";
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + col);
        ImGui::TextDisabled("Every voice plays one of the notes held on the Pitch input, in turn. Now: %s", held.empty() ? "(none yet)" : held.c_str());
        ImGui::PopTextWrapPos();
        ui.labelW = 78;
        mapControl("Pitch_Extra_Voices", "Extra voices", col);
    }
    if(!played) {
        ui.labelW = 78;
        const std::string shiftKey = P + "Shift";
        combined("shift", stepsLaw ? "Degree shift" : "Shift", col, set.shift + keyExtra, -24, 24, stepsLaw ? "%+.0f deg" : "%+.1f st",
                 stepsLaw ? "Moves every voice along the scale, in scale degrees" : "Moves every voice, in semitones (before the key map / on the harmonic base)",
                 [this, shiftKey, keyExtra](float v){ setMapValue(shiftKey, v - keyExtra); }, {shiftKey});
        {
            const std::string octKey = P + "Octave";
            combined("octave", "Octave", col, set.octave + octExtra, 0, 9, "%.0f",
                     harmonic ? "Octaves of the harmonic series' base" : "Octaves added after the scale or key map",
                     [this, octKey, octExtra](float v){ setMapValue(octKey, v - octExtra); }, {octKey});
        }
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, gap);
    // 2  which step each voice plays: a shape over the voices, or Custom (each voice's step and offset, drawn)
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(accent), "2  INDEX GEOMETRY");
    if(played) ImGui::BeginDisabled();
    const bool custom = set.shape == pcbPitch::Custom;
    const auto indices = pcbPitch::indexOf(arrays, scValue("voices"), s, 0.0f);
    if(custom) customBars(s, P + "Custom", col, 64 * z, false, accent);
    else scPitchMapView::indices(indices, col, 64 * z, z, accent);
    ui.labelW = 60;
    {
        const int before = set.shape;
        mapControl(P + "Shape", "Shape", col);
        if(before != pcbPitch::Custom && int(std::lround(mapValue(P + "Shape"))) == pcbPitch::Custom) {
            // Custom starts from what the shape played: each voice's step (Step 1, the reversal already in it), no offsets
            std::vector<float> steps(pcbPitch::NV, 0.0f);
            const auto all = pcbPitch::indexOf(arrays, float(pcbPitch::NV), s, 0.0f);
            for(int v = 0; v < pcbPitch::NV; ++v) steps[v] = v < (int)indices.size() ? indices[v] : all[v];
            setMapVector(P + "Custom", steps);
            setMapVector(P + "Offsets", std::vector<float>(pcbPitch::NV, 0.0f));
            setMapValue(P + "Step", 1.0f);
            setMapValue(P + "Reverse", 0.0f);
        }
    }
    mapControl(P + "Step", "Step", col, "%.2f");
    {   // the rest only when a sound uses it, or opened
        bool offsets = false;
        for(float o : set.offsets) offsets = offsets || o != 0.0f;
        const bool used = (!custom && (std::abs(set.waves - 1) > 1e-6f || set.reverse || set.group > 0)) || (custom && (offsets || set.reverse))
                       || set.lowest != 0.0f || set.keyFollow != 1.0f || set.wholeKeys || set.roundPitch > 0;
        ImGui::SetNextItemOpen(used, ImGuiCond_Once);
        if(ImGui::TreeNodeEx("More##geometry", ImGuiTreeNodeFlags_SpanAvailWidth)) {
            ui.labelW = 78;
            if(custom) {
                ImGui::TextDisabled("Each voice's offset (semitones)");
                customBars(s, P + "Offsets", col, 48 * z, true, accent);
                mapControl(P + "Reverse", "Reverse", col);
            } else {
                mapControl(P + "Waves", "Num waves", col - 10 * z, "%.2f");
                mapControl(P + "Reverse", "Reverse", col);
                mapControl(P + "Group", "Group size", col - 10 * z, set.group > 0 ? "%.0f" : "off");
            }
            if(stepsLaw || set.keyFollow != 1.0f) mapControl(P + "Key_Follow", "Key follow", col - 10 * z, "%.2f x");
            if(keyMap || set.wholeKeys) mapControl(P + "Whole_Keys", "Whole keys");
            mapControl(P + "Round", "Round pitch", col - 10 * z, set.roundPitch > 0 ? "%.1f st" : "off");
            mapControl(P + "Lowest", "Lowest note", col - 10 * z, "%.0f");
            ImGui::TreePop();
        }
    }
    if(played) ImGui::EndDisabled();
    ImGui::EndGroup();
    ImGui::SameLine(0, gap);
    // 3  tuning and vibrato (the SynthDef's controls of this set)
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(accent), "3  TUNING / VIBRATO");
    ui.labelW = 66;
    {
        const std::string pk = S + "Pitch", ok = S + "Octave";
        auto *pc = soundControl(pk), *oc = soundControl(ok);
        if(pc && oc)
            combined("transpose", "Transpose", col, pc->f.get() + 12.0f * oc->f.get(), -48, 48, "%+.0f st", "Semitones on this set's voices, after the map",
                     [pc, oc](float v) {
                         const float octaves = std::abs(v) > 12.0f ? std::trunc(v / 12.0f) : 0.0f;
                         oc->f = octaves; pc->f = v - 12.0f * octaves;
                     }, {pk});
    }
    soundSlider(S + "Fine", "Fine tune", col, "%+.3f st", "Fine tuning of this set, semitones");
    {
        const std::string dk = S + "Detune", wk = P + "Detune_Wide";
        auto* dc = soundControl(dk);
        const float wide = mapValue(wk);
        if(dc)
            combined("detune", "Detune", col, dc->f.get() + wide, 0, 2, "%.2f st", "A random offset per voice, up to this many semitones (drawn again on every note)",
                     [this, dc, wk, wide](float v) {
                         if(v >= wide) { dc->f = std::min(1.0f, v - wide); if(v - wide > 1.0f) setMapValue(wk, v - 1.0f); }
                         else { setMapValue(wk, v); dc->f = 0.0f; }
                     }, {dk});
    }
    soundSlider(S + "Vibrato_Rate", "Vib Rate", col, "%.2f Hz", "Each voice's own slow vibrato: a random rate up to this");
    soundSlider(S + "Vibrato", "Vib Amp", col, "%.2f st", "Its depth, semitones");
    ImGui::EndGroup();
    // the notes it makes
    std::vector<std::pair<float, float>> ranges;
    voiceNotes(s == 1, ranges);
    std::vector<float> noteValues;
    for(const auto& r : ranges) noteValues.push_back(r.first);
    ImGui::TextColored(ImColor(accent), "GENERATED NOTES  /  %d voices, for a played C3", (int)noteValues.size());
    scPitchMapView::result(noteValues, indices, w, 120 * z, z, accent);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

// Custom's lists drawn as bars, one per voice (the sounding ones lit): drag to draw. Steps snap to whole steps and
// offsets to octaves; Shift: fine (a tenth of a step / one semitone); right-click a bar to type its value.
inline void scPolycombBetaBox::customBars(int s, const std::string& key, float w, float h, bool offsets, ImU32 color) {
    const float z = scBoxLayout::zoom();
    std::vector<float> values = mapVector(key);
    const int voices = pcbPitch::voicesOf(scValue("voices"));
    ImGui::PushID(key.c_str());
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
    auto* dl = ImGui::GetWindowDrawList();
    scPitchMapView::frame(dl, a, b, z);
    // the range shown: what the bars hold, at least 0 .. 12 (steps) or -24 .. 24 (offsets)
    float lo = offsets ? -24.0f : 0.0f, hi = offsets ? 24.0f : 12.0f;
    for(int v = 0; v < voices; ++v) { lo = std::min(lo, values[v]); hi = std::max(hi, values[v]); }
    if(!offsets) { lo = std::floor(lo); hi = std::ceil(hi); }
    else { lo = 12.0f * std::floor(lo / 12.0f); hi = 12.0f * std::ceil(hi / 12.0f); }
    const float span = std::max(1.0f, hi - lo), cell = w / pcbPitch::NV, pad = 3 * z;
    auto y = [&](float x) { return b.y - pad - (x - lo) / span * (h - 2 * pad); };
    dl->AddLine(ImVec2(a.x, y(0)), ImVec2(b.x, y(0)), IM_COL32(102, 121, 142, 150));
    for(int v = 0; v < pcbPitch::NV; ++v) {
        const float x0 = a.x + v * cell + 1, x1 = a.x + (v + 1) * cell - 1;
        const ImU32 c = v < voices ? color : scBoxPal::header;
        dl->AddRectFilled(ImVec2(x0, std::min(y(values[v]), y(0))), ImVec2(x1, std::max(y(values[v]), y(0))), (c & 0x00FFFFFF) | 0x50000000);
        dl->AddLine(ImVec2(x0, y(values[v])), ImVec2(x1, y(values[v])), c, 2 * z);
    }
    ImGui::InvisibleButton("##bars", ImVec2(w, h));
    bool changed = false;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const int at = std::clamp(int((mouse.x - a.x) / cell), 0, pcbPitch::NV - 1);
    if(ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const bool fine = ImGui::GetIO().KeyShift;
        float x = lo + (b.y - pad - mouse.y) / (h - 2 * pad) * span;
        const float q = offsets ? (fine ? 1.0f : 12.0f) : (fine ? 0.1f : 1.0f);
        x = std::round(x / q) * q;
        if(values[at] != x) { values[at] = x; changed = true; }
    }
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip(offsets ? "Voice %d: %+g semitones after the law\nDrag: octaves; Shift: semitones; right-click: type"
                                  : "Voice %d: step %g (x Step)\nDrag: whole steps; Shift: tenths; right-click: type", at + 1, values[at]);
    static int typing = 0;
    if(ImGui::IsItemClicked(ImGuiMouseButton_Right)) { typing = at; ImGui::OpenPopup("##type"); }
    if(ImGui::BeginPopup("##type")) {
        ImGui::Text("Voice %d", typing + 1);
        float x = values[typing];
        ImGui::SetNextItemWidth(120 * z);
        if(ImGui::InputFloat("##value", &x, offsets ? 12.0f : 1.0f, offsets ? 1.0f : 0.1f, "%.4g")) { values[typing] = x; changed = true; }
        ImGui::EndPopup();
    }
    if(changed) setMapVector(key, values);
    ImGui::PopID();
}

// Harmony steps: one line until a sound uses them
inline void scPolycombBetaBox::drawHarmonySteps(float w) {
    const float z = scBoxLayout::zoom();
    const ImU32 color = IM_COL32(120, 200, 255, 255);
    const int steps = std::clamp(int(mapValue("Pitch_Steps")), 1, pcbPitch::MAX_STEPS);
    const bool osc = mapValue("Osc_Map_Follows") > 0.5f, comb = mapValue("Comb_Map_Follows") > 0.5f;
    const bool on = steps > 1 && (osc || comb);
    const std::string beatsKey = comb || !osc ? "Pitch_Step_Beats" : "Pitch_Redraw_Beats";
    char title[160];
    if(on) std::snprintf(title, sizeof(title), "Harmony steps: %d steps, every %g beats (%s)###steps", steps, mapValue(beatsKey),
                         osc && comb ? "both maps" : osc ? "oscillators" : "resonators");
    else std::snprintf(title, sizeof(title), "Harmony steps: off###steps");
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    const bool open = ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_SpanAvailWidth);
    ImGui::PopStyleColor();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("A harmonic sequencer: every few beats the maps move to the next step's scale or chord.\nStep 1 is each map's own scale.");
    if(!open) return;
    ui.labelW = 70;
    const float cw = 190 * z;
    ImGui::BeginGroup(); mapControl("Pitch_Steps", "Steps", cw); ImGui::EndGroup();
    ImGui::SameLine(0, 12 * z);
    ImGui::BeginGroup(); mapControl(beatsKey, "Every", cw, "%.2f beats", true); ImGui::EndGroup();
    ImGui::SameLine(0, 12 * z); mapControl("Osc_Map_Follows", "Oscillators follow");
    ImGui::SameLine(0, 12 * z); mapControl("Comb_Map_Follows", "Resonators follow");
    if(steps > 1) {
        const float cellW = 170 * z;
        ImGui::BeginGroup();
        ImGui::TextColored(ImColor(color), "Step 1");
        ImGui::TextDisabled("each map's own scale");
        for(const char* p : {"Osc_Map_", "Comb_Map_"})
            if(mapValue(std::string(p) + "Inversion") != 0.0f) mapControl(std::string(p) + "Inversion", p[0] == 'O' ? "Osc inv" : "Res inv", cellW, "%+.0f deg");
        ImGui::EndGroup();
        for(int k = 2; k <= steps; ++k) {
            const std::string P = "Pitch_Step_" + ofToString(k) + "_";
            if(ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 12 * z + cellW <= ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0, 12 * z);
            ImGui::BeginGroup();
            ImGui::PushID(k);
            ImGui::TextColored(ImColor(color), "Step %d", k);
            ui.labelW = 62;
            tableCombo(P, "Scale", cellW);
            mapControl(P + "Inversion", "Inversion", cellW, "%+.0f deg");
            mapControl(P + "Root", "Root", cellW, "%+.0f st");
            if(mapValue(P + "Osc_Root") != 0.0f) mapControl(P + "Osc_Root", "Osc root", cellW, "%+.0f st");
            ImGui::PopID();
            ImGui::EndGroup();
        }
    }
    ImGui::TreePop();
}

// Motion: what moves the notes over time, one line until a sound uses any of it
inline void scPolycombBetaBox::drawMotion(float w) {
    const float z = scBoxLayout::zoom();
    const ImU32 color = IM_COL32(228, 122, 146, 255);
    const pcbPitch::Map map = pitchMap();
    struct Item { std::string title; int set; int kind; bool active; };
    std::vector<Item> items;
    for(int s = 0; s < 2; ++s) {
        const auto& t = map.set[s];
        const bool stepping = t.follows && map.steps > 1;
        const std::string who = s == 0 ? " (osc)" : " (res)";
        items.push_back({"Voice glide" + who, s, 6, t.voiceGlide > 0 || (map.vibLaw == 1 && t.vibRandom > 0)});
        if(t.notes == pcbPitch::PlayedNotes) continue;
        items.push_back({"Random index" + who, s, 0, t.randomIndex > 0});
        if(t.notes == pcbPitch::ScaleSteps) {
            items.push_back({"Random octave" + who, s, 1, t.octRandom > 0 && (t.octOnClock || stepping || t.octOnNote)});
            items.push_back({"Random key" + who, s, 2, t.keyRandom > 0 && (t.keyOnClock || stepping)});
            if(s == 0) items.push_back({"Random transpose" + who, s, 3, t.trRandom > 0 && (t.trOnClock || stepping || t.octOnNote)});
            items.push_back({"Scale glide" + who, s, 4, t.glide > 0.0011f});
        }
        items.push_back({"Detune redraw" + who, s, 5, t.detuneOnClock && (soundValue(s == 0 ? "Osc_Detune" : "Comb_Detune", 0) + t.detuneWide) > 0});
    }
    std::string summary;
    for(const auto& it : items) if(it.active) summary += (summary.empty() ? "" : ", ") + it.title;
    // the Mono LFOs that move the pitch (edited in the Modulation tab)
    std::string mono;
    for(int k = 1; k <= 2; ++k) {
        const std::string n = "Mono_LFO_" + ofToString(k) + "_";
        const int dest = int(soundValue(n + "Destination", 0));
        if(soundValue(n + "Amount", 0) > 0 && dest >= 4 && dest <= 6)
            mono += (mono.empty() ? "" : ", ") + std::string("Mono LFO ") + ofToString(k) + " to " + (dest == 4 ? "Transpose" : dest == 5 ? "Interval" : "Pitch");
    }
    char title[400];
    std::snprintf(title, sizeof(title), "Motion: %s###motion", summary.empty() && mono.empty() ? "none" : (summary + (summary.empty() || mono.empty() ? "" : ", ") + mono).c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    const bool open = ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_SpanAvailWidth);
    ImGui::PopStyleColor();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("What changes the notes over time: random draws on notes and clock ticks, glides, the Mono LFOs");
    if(!open) return;
    ui.labelW = 92;
    const float cw = 210 * z;
    bool any = false;
    auto card = [&](const Item& it) {
        if(any && ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 12 * z + cw <= ImGui::GetWindowContentRegionMax().x) ImGui::SameLine(0, 12 * z);
        any = true;
        const std::string P = it.set == 0 ? "Osc_Map_" : "Comb_Map_";
        ImGui::BeginGroup();
        ImGui::PushID(it.title.c_str());
        ImGui::TextColored(ImColor(it.active ? color : scBoxPal::textDim), "%s", it.title.c_str());
        switch(it.kind) {
            case 0: mapControl(P + "Random", "Up to", cw, "%.1f steps"); mapControl(P + "Random_Clock", "Also on the clock"); break;
            case 1: mapControl(P + "Oct_Random", "Up to", cw, "%.0f oct"); mapControl(P + "Oct_Start", "First value", cw, "%.0f oct");
                    mapControl(P + "Oct_Clock", "On the clock"); mapControl(P + "On_Note", "On every note"); mapControl(P + "Oct_Each", "Each voice its own"); break;
            case 2: mapControl(P + "Key_Random", "Up to", cw, "%.0f deg");
                    mapControl(P + "Key_Clock", it.set == 0 ? "On the clock" : "On the steps' clock");
                    if(it.set == 1) mapControl(P + "Key_Start", "First value", cw, "%+.0f deg"); break;
            case 3: mapControl(P + "Tr_Random", "Up to", cw, "%.0f st"); mapControl(P + "Tr_Q", "In steps of", cw, "%.0f st"); mapControl(P + "Tr_Clock", "On the clock"); break;
            case 4: mapControl(P + "Glide", "Time", cw, "%.4f s", true); break;
            case 5: mapControl(P + "Detune_Clock", "On the clock"); break;
            case 6: mapControl(P + "Voice_Glide", "Time", cw, "%.3f s");
                    if(map.vibLaw == 1) mapControl(P + "Vib_Random", "Vib random", cw, "%.2f"); break;
        }
        ImGui::PopID();
        ImGui::EndGroup();
    };
    for(const auto& it : items) if(it.active || showAllMotion) card(it);
    // the redraw clock, when something draws on it
    bool clock = false;
    for(const auto& t : map.set) clock = clock || t.randomOnClock || t.octOnClock || t.keyOnClock || t.trOnClock || t.detuneOnClock;
    if(clock || showAllMotion) {
        if(any) ImGui::SameLine(0, 12 * z);
        ImGui::BeginGroup();
        ImGui::TextColored(ImColor(color), "Redraw clock");
        mapControl("Pitch_Redraw_Beats", "Every", cw, "%.2f beats", true);
        ImGui::EndGroup();
    }
    if(map.gateTrans || showAllMotion) {   // (no preset uses it: the played note through the scale)
        if(any) ImGui::SameLine(0, 12 * z);
        ImGui::BeginGroup();
        ImGui::TextColored(ImColor(map.gateTrans ? color : scBoxPal::textDim), "Played note");
        mapControl("Pitch_Gate_Trans", "As scale steps");
        ImGui::EndGroup();
    }
    if(!mono.empty()) ImGui::TextDisabled("%s (set in the Modulation tab; Transpose and Interval move the oscillators' map)", mono.c_str());
    ImGui::Checkbox("Show everything##motion", &showAllMotion);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Show the motion this sound does not use, to switch it on");
    ImGui::TreePop();
}

// ── The built-in LFOs in the routing matrix ──────────────────────────────────
// LFO 1, LFO 2 and the two Mono LFOs stay inside the SynthDef; the matrix
// shows them as rows of its own (scModulation::hostRouting). A cell of LFO 1 /
// LFO 2 is the SynthDef control that holds that amount; a Mono LFO has one
// destination, so a cell of its row sets its Destination and Amount.

inline const std::set<std::string>& scPolycombBetaBox::routedKeys() {
    static const std::set<std::string> keys = {"Osc_LFO_1_Share", "FM_Depth_LFO_2", "Pre_Mod_LFO_1", "Pre_Mod_LFO_2", "Pre_Tremolo_LFO_1", "Post_Tremolo_LFO_1",
        "Comb_Mix_LFO_1", "Comb_Mix_Mod", "Post_Mod_LFO_1", "Post_Mod_LFO_2", "Osc_Pitch_LFO_2", "Comb_Pitch_LFO_2"};
    return keys;
}

inline void scPolycombBetaBox::setupBuiltInRouting() {
    enum { HOscLevel = NUM_TARGETS, HPreLevel, HOscPitch, HFm, HPwm, HTranspose, HInterval };
    auto& host = mod.hostRouting;
    host.rows = {"LFO 1", "LFO 2", "Mono LFO 1", "Mono LFO 2"};
    host.colors = {IM_COL32(186, 146, 232, 255), IM_COL32(186, 146, 232, 255), IM_COL32(228, 122, 146, 255), IM_COL32(228, 122, 146, 255)};
    host.extraColumns = {"Osc Level", "Pre Level", "Osc Pitch", "FM", "PWM", "Transpose", "Interval"};
    // LFO 1 / LFO 2: the control behind a cell
    auto amountKey = [](int row, int column) -> const char* {
        static const std::map<int, const char*> lfo1 = {{TCut, "Post_Mod_LFO_1"}, {TPreCut, "Pre_Mod_LFO_1"}, {TCombMix, "Comb_Mix_LFO_1"}, {TAmp, "Post_Tremolo_LFO_1"},
                                                        {HOscLevel, "Osc_LFO_1_Share"}, {HPreLevel, "Pre_Tremolo_LFO_1"}};
        static const std::map<int, const char*> lfo2 = {{TCut, "Post_Mod_LFO_2"}, {TPreCut, "Pre_Mod_LFO_2"}, {TCombMix, "Comb_Mix_Mod"}, {TCombPitch, "Comb_Pitch_LFO_2"},
                                                        {HOscPitch, "Osc_Pitch_LFO_2"}, {HFm, "FM_Depth_LFO_2"}};
        const auto& map = row == 0 ? lfo1 : lfo2;
        const auto it = map.find(column);
        return it == map.end() ? nullptr : it->second;
    };
    // Mono LFOs: the Destination option a column stands for (-1: none)
    auto destination = [this](int row, int column) -> int {
        static const std::map<int, const char*> names = {{TCut, "Post Cut"}, {TPreCut, "Pre Cut"}, {TCombMix, "Reso Mix"}, {TPitch, "Pitch"}, {TAmp, "Amp"},
                                                         {HFm, "FM"}, {HPwm, "PWM"}, {HTranspose, "Transpose"}, {HInterval, "Interval"}};
        const auto it = names.find(column);
        if(it == names.end()) return -1;
        const auto options = dropdowns.names(row == 2 ? "Mono_LFO_1_Destination" : "Mono_LFO_2_Destination");
        for(size_t k = 0; k < options.size(); ++k) if(std::string(options[k]) == it->second) return (int)k;
        return -1;
    };
    auto monoKey = [](int row, const char* what){ return std::string(row == 2 ? "Mono_LFO_1_" : "Mono_LFO_2_") + what; };
    host.cell = [this, amountKey, destination, monoKey](int row, int column) {
        scModulation::HostCell cell;
        if(row < 2) {
            const char* key = amountKey(row, column);
            auto* c = key ? soundControl(key) : nullptr;
            if(!c || c->discrete) return cell;
            const float lo = c->f.getMin(), hi = c->f.getMax(), v = c->f.get();
            cell.bound = true;
            cell.bipolar = lo < 0.0f;
            cell.value = cell.bipolar ? v / std::max(1e-6f, std::max(std::abs(lo), std::abs(hi))) : (v - lo) / std::max(1e-6f, hi - lo);
            char text[48];
            std::snprintf(text, sizeof(text), c->fmt.c_str(), v);
            cell.text = text;
            return cell;
        }
        const int option = destination(row, column);
        auto *dest = soundControl(monoKey(row, "Destination")), *amount = soundControl(monoKey(row, "Amount"));
        if(option < 0 || !dest || !amount) return cell;
        cell.bound = true;
        cell.value = dest->i.get() == option ? amount->f.get() : 0.0f;
        char text[24];
        std::snprintf(text, sizeof(text), "%.2f", cell.value);
        cell.text = text;
        return cell;
    };
    host.edit = [this, amountKey, destination, monoKey](int row, int column, float value) {
        if(row < 2) {
            const char* key = amountKey(row, column);
            auto* c = key ? soundControl(key) : nullptr;
            if(!c || c->discrete) return;
            const float lo = c->f.getMin(), hi = c->f.getMax();
            c->f = ofClamp(lo < 0.0f ? value * std::max(std::abs(lo), std::abs(hi)) : lo + value * (hi - lo), lo, hi);
            return;
        }
        const int option = destination(row, column);
        auto *dest = soundControl(monoKey(row, "Destination")), *amount = soundControl(monoKey(row, "Amount"));
        if(option < 0 || !dest || !amount) return;
        if(value > 0.0f) {                        // this is now where the Mono LFO goes
            if(dest->i.get() != option) dest->i = option;
            amount->f = ofClamp(value, amount->f.getMin(), amount->f.getMax());
        } else if(dest->i.get() == option) amount->f = 0.0f;
    };
    host.tip = [this, amountKey, monoKey](int row, int column) -> std::string {
        if(row < 2) {
            const char* key = amountKey(row, column);
            auto* c = key ? soundControl(key) : nullptr;
            if(!c) return "";
            return c->f.getName() + (c->help.empty() ? "" : "\n" + c->help);
        }
        std::string tip = "A Mono LFO reaches one destination: setting a cell moves it here.";
        auto* dest = soundControl(monoKey(row, "Destination"));
        if(dest) {
            const auto options = dropdowns.names(dest->key());
            const int now = dest->i.get();
            if(now >= 0 && now < (int)options.size()) tip += std::string("\nNow: ") + options[now];
        }
        return tip;
    };
    host.menu = [this, amountKey, monoKey](int row, int column) {
        if(row < 2) { if(const char* key = amountKey(row, column)) controls.menu(key); }
        else controls.menu(monoKey(row, "Amount"));
    };
}

// ── Legacy: what the layout does not place ───────────────────────────────────

inline void scPolycombBetaBox::drawLegacyTab(float w) {
    const float z = scBoxLayout::zoom();
    static std::set<std::string> placed;
    if(placed.empty())
        for(int tab = 0; tab < 3; ++tab) for(const auto& column : layoutOf(tab)) for(const auto& section : column)
            for(const char* key : section.keys) placed.insert(key);
    if(!placed.count("Pre_Mod_LFO_1")) placed.insert(routedKeys().begin(), routedKeys().end());   // the matrix's cells
    auto family = [](const SoundControl& c) -> std::string {
        if(c.group != "Legacy") return c.group;
        const std::string k = c.key();
        auto has = [&](const char* part){ return k.find(part) != std::string::npos; };
        if(has("Delta")) return "Delta (the LFOs' changes)";
        if(has("Seq") || has("Slots") || has("Scale") || has("Map_Repeat") || has("Index_Law")) return "Sequencer (PolyComb 1.7 .. 7)";
        if(has("Ring_Mod")) return "Ring modulation";
        if(has("Sub_")) return "Sub oscillator";
        if(has("_AM")) return "LFO amplitude modulation";
        if(k.rfind("Comb_", 0) == 0) return "Resonator 1.7";
        return "Other";
    };
    std::vector<std::string> names;
    std::map<std::string, std::vector<SoundControl*>> members;
    for(auto& c : sound) {
        if(placed.count(c->key())) continue;
        const std::string name = family(*c);
        if(!members.count(name)) names.push_back(name);
        members[name].push_back(c.get());
    }
    const int n = (int)names.size();
    if(n == 0) { ImGui::TextDisabled("Nothing here."); return; }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::TextColored(ImColor(scBoxPal::textDim), "Controls that only the older ensembles' presets use (PolyComb 1.7, 6 and 7). At their defaults they do nothing.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    // Sections in order into the columns, the tallest column as short as it
    // can be: best[k][i] = the first i sections in k columns.
    const int cols = std::clamp(std::min(n, int(w / (205.0f * z))), 1, 5);
    std::vector<float> prefix(n + 1, 0.0f);
    for(int i = 0; i < n; ++i) prefix[i + 1] = prefix[i] + members[names[i]].size() + 1.8f;   // + its header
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
    ui.labelW = 96;
    ImGui::BeginGroup();
    for(int s = 0; s < n; ++s) {
        if(s > 0) { if(startsColumn[s]) scBoxLayout::nextCol(); else ImGui::Spacing(); }
        ui.sectionHeader(names[s].c_str(), cw, nullptr, IM_COL32(150, 150, 160, 255));
        for(auto* c : members[names[s]]) drawControl(*c, cw);
    }
    ImGui::EndGroup();
    ui.labelW = 70;
}
