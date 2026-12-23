//
//  scPolycombBetaBoxWindow.inl
//  ofxOceanodeSuperCollider
//
//  scPolycombBetaBox's window (included by scPolycombBetaBox.h; header-only,
//  so the app projects need no new file): header row with the bank chooser,
//  snapshot bar, and the tabs
//      Sound       oscillator, filters, resonator, amp: one column each
//      Pitch       global pitch, then the oscillators' and the resonators' sets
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
    keyboardPiano.beginContent(pitch, gate, pitchSource.get() != 0 ? (int)IncomingVoices : 1);   // Incoming Pitches: chords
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
        const auto gap = []{ ImGui::Spacing(); ImGui::Spacing(); };
        tab("Sound", [this](float tw){ drawLayout(0, tw); });
        tab("Pitch", [this](float tw){ drawLayout(1, tw); });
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
             {"FM", GNone, osc, {"FM_Ratio", "FM_Depth"}}},
            {{"Pre filter", GPre, flt, {"Pre_Type", "Pre_Cut", "Pre_Resonance"}},
             {"Tremolo", GNone, flt, {"Pre_Tremolo", "Pre_Tremolo_Rate", "Post_Tremolo", "Post_Tremolo_Rate"}}},
            {{"Resonator", GComb, res, {"Comb_Type", "Comb_Gain", "Comb_Feedback", "Comb_Saturation", "Comb_Shelf", "Comb_Color", "Comb_Key"}},
             {"Resonator mix", GNone, res, {"Comb_Mix", "Comb_Mix_Law"}}},
            {{"Post filter", GPost, flt, {"Cut", "Post_Type", "Post_Type_Random", "Post_Resonance"}},
             {"Cutoff envelope", GPostEnv, flt, {"Post_Env", "Post_Env_Attack", "Post_Env_Decay", "Post_Env_Sustain", "Post_Env_Release"}}},
            {{"Amp", GAmpEnv, amp, {"Attack", "Decay", "Sustain", "Release", "Amp_Curve", "Level", "Velocity"}},
             {"Voices", GVoices, amp, {"Voices", "Stereo", "Tempo"}}},
        },
        {   // Pitch: the two sets side by side, each in the order the pitch is made
            {{"Global pitch", GNone, pit, {"Transpose", "Global_Pitch_Knob", "Global_Trans", "Gate_Trans", "Fine", "Bend", "Glide", "Detune", "Vib_A", "Vib_F"}},
             {"Incoming pitches", GIncoming, pit, {}},
             {"User scales and chords", GUserScales, pit, {}}},
            {{"Oscillators: notes", GOscNotes, osc, {}},
             {"1  Scale or harmonics", GNone, osc, {"Osc_Tonal_Mode", "Osc_Scale", "Osc_Scale_Key", "Osc_Scale_Trans", "Osc_Trans", "Osc_Seq_Octave", "Osc_Harmonic_Base"}},
             {"2  Which step each voice plays", GOscMap, osc, {"Osc_Map_Wave", "Osc_Map_Step", "Osc_Map_Length", "Osc_Map_Invert", "Osc_Map_Q", "Osc_Map_Random", "Osc_Map_Random_Tick", "Osc_Map_Bend"}}},
            {{"3  Tuning", GNone, osc, {"Osc_Pitch", "Osc_Octave", "Osc_Fine", "Osc_Pitch_Quantize", "Osc_Detune", "Osc_Detune_Wide", "Osc_Detune_Tick", "Osc_Vibrato", "Osc_Vibrato_Rate"}},
             {"4  Step sequencer", GOscSeq, osc, {"Osc_Seq_Tick", "Osc_Slots", "Osc_Scale_2_Trans", "Osc_Gliss"}},
             {"Drawn again on each step", GNone, osc, {"Osc_Seq_Octave_Random", "Osc_Seq_Octave_Step", "Osc_Seq_Octave_Poly", "Osc_Seq_Octave_Draw",
                                                      "Osc_Seq_Key_Random", "Osc_Seq_Key_Step", "Osc_Seq_Transpose_Random", "Osc_Seq_Transpose_Q", "Osc_Seq_Transpose_Step"}}},
            {{"Resonators: notes", GCombNotes, res, {}},
             {"1  Scale or harmonics", GNone, res, {"Comb_Tonal_Mode", "Comb_Scale", "Comb_Scale_Key", "Comb_Scale_Trans", "Comb_Trans", "Comb_Seq_Octave", "Comb_Harmonic_Base"}},
             {"2  Which step each voice plays", GCombMap, res, {"Comb_Map_Wave", "Comb_Map_Step", "Comb_Map_Length", "Comb_Map_Invert", "Comb_Map_Q", "Comb_Map_Random", "Comb_Map_Random_Tick", "Comb_Map_Bend"}}},
            {{"3  Tuning", GNone, res, {"Comb_Pitch", "Comb_Octave", "Comb_Fine", "Comb_Pitch_Quantize", "Comb_Detune", "Comb_Detune_Wide", "Comb_Detune_Tick", "Comb_Vibrato", "Comb_Vibrato_Rate"}},
             {"4  Step sequencer", GCombSeq, res, {"Comb_Seq_Tick", "Comb_Seq_Slots", "Comb_Gliss"}},
             {"Scales of steps 2 to 4 (both sets)", GNone, res, {"Comb_Scale_2", "Comb_Scale_2_Key", "Comb_Scale_2_Trans", "Seq_Scale_3", "Seq_Scale_3_Key", "Seq_Scale_3_Trans",
                                                                "Seq_Scale_4", "Seq_Scale_4_Key", "Seq_Scale_4_Trans"}},
             {"Drawn again on each step", GNone, res, {"Comb_Seq_Octave_Random", "Comb_Seq_Octave_Step", "Comb_Seq_Octave_Poly", "Comb_Seq_Octave_Draw", "Comb_Seq_Key_Random", "Comb_Seq_Key_Draw"}}},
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
                for(const char* key : section.keys) if(pitchKeyUsed(key)) if(auto* c = soundControl(key)) drawControl(*c, cw);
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

// Pitch tab: a control the chosen Tonal Mode does not read is not drawn (only
// what the PITCH block of the .scd makes certain; anything else stays)
inline bool scPolycombBetaBox::pitchKeyUsed(const std::string& key) {
    if(key.rfind("Seq_Scale_3", 0) == 0 || key.rfind("Seq_Scale_4", 0) == 0) {
        const int slots = std::max(int(soundValue("Osc_Slots", 1)), int(soundValue("Comb_Seq_Slots", 1)));
        return slots >= (key.rfind("Seq_Scale_3", 0) == 0 ? 3 : 4);
    }
    if(key.rfind("Osc_", 0) != 0 && key.rfind("Comb_", 0) != 0 && key != "Global_Trans") return true;
    const int om = int(soundValue("Osc_Tonal_Mode", 0)), cm = int(soundValue("Comb_Tonal_Mode", 0));
    if(key == "Global_Trans") return om != 1 || cm != 1;                 // scale degrees: no Harmonic set reads it
    {   // the scales of the sequencers' later steps: only once a set has that many slots
        const int slots = std::max(int(soundValue("Osc_Slots", 1)), int(soundValue("Comb_Seq_Slots", 1)));
        if(key.rfind("Comb_Scale_2", 0) == 0) return slots >= 2;
        if(key == "Osc_Scale_2_Trans") return int(soundValue("Osc_Slots", 1)) >= 2;
    }
    if(key == "Osc_Harmonic_Base") return om == 4;
    if(key == "Comb_Harmonic_Base") return cm == 4;
    if(key == "Osc_Map_Bend") return om >= 2;
    if(key == "Comb_Map_Bend") return cm >= 2;
    if(om == 1) {   // Harmonic: no table, no glide, and the octaves are the resonator's
        static const std::set<std::string> unused = {"Osc_Scale", "Osc_Scale_Key", "Osc_Scale_Trans", "Osc_Gliss", "Osc_Seq_Octave", "Osc_Seq_Octave_Random",
            "Osc_Seq_Octave_Step", "Osc_Seq_Octave_Poly", "Osc_Seq_Octave_Draw", "Osc_Seq_Key_Random", "Osc_Seq_Key_Step"};
        if(unused.count(key)) return false;
        // the oscillators' random transpose also moves the resonators' step
        if(cm == 1 && key.rfind("Osc_Seq_Transpose", 0) == 0) return false;
    }
    if(cm == 1) {
        static const std::set<std::string> unused = {"Comb_Scale", "Comb_Scale_Key", "Comb_Scale_Trans", "Comb_Gliss", "Comb_Seq_Key_Random", "Comb_Seq_Key_Draw"};
        if(unused.count(key)) return false;
    }
    return true;
}

// The notes of a set's sounding voices for a played C3 (60), as the PITCH block
// of the .scd makes them in the Tonal Modes Sequence and Harmonic: {lowest,
// highest} per voice (the two ends of its Random draw). Without detune,
// vibrato, LFO 2 and the clock's later draws. false: an older pitch law.
inline bool scPolycombBetaBox::voiceNotes(bool comb, std::vector<std::pair<float, float>>& notes) {
    static std::vector<std::vector<float>> tables;
    if(tables.empty()) {
        try { tables = ofJson::parse(polycombBetaBoxData::scales).get<std::vector<std::vector<float>>>(); } catch(...) {}
        if(tables.empty()) tables = {{0, 2, 3, 7, 8}};
    }
    const std::string n = comb ? "Comb" : "Osc";
    const int mode = int(soundValue(n + "_Tonal_Mode", 0));
    const int voices = std::clamp(int(soundValue("Voices", 24)), 1, 24);
    const int source = pitchSource.get();
    if(source == 3 || source == (comb ? 2 : 1)) {   // Incoming Pitches: the Pitch values in turn, then the tuning
        const float tuning = soundValue("Transpose", 0) + soundValue("Global_Pitch_Knob", 0) + (soundValue("Fine", 0.5f) - 0.5f) * 2.0f
                           + (soundValue("Bend", 0.5f) - 0.5f) * 24.0f + soundValue(n + "_Pitch", 0) + 12.0f * soundValue(n + "_Octave", 0) + soundValue(n + "_Fine", 0);
        const auto ext = extValues();              // [27..]: each voice's incoming note, as the synth gets it
        notes.clear();
        for(int v = 0; v < voices; ++v) {
            const float p = ext[27 + v] + tuning;
            notes.push_back({p, p});
        }
        return true;
    }
    if(mode > 1) return false;
    const int wave = std::clamp(int(soundValue(n + "_Map_Wave", 0)), 0, 2);
    const float step = std::max(0.0f, soundValue(n + "_Map_Step", 0)), length = std::max(0.1f, soundValue(n + "_Map_Length", 1));
    const float random = soundValue(n + "_Map_Random", 0), q = soundValue(n + "_Map_Q", 0);
    const bool invert = soundValue(n + "_Map_Invert", 0) > 0.5f;
    const float k = voices / (2.0f * length), half = voices * 0.5f;
    const float trans = soundValue(n + "_Trans", 0);
    const float combOctaves = 12.0f * (soundValue("Comb_Seq_Octave", 3) + soundValue("Comb_Seq_Octave_Draw", 1));
    const float octaves = comb ? combOctaves : 12.0f * (soundValue("Osc_Seq_Octave", 3) + soundValue("Osc_Seq_Octave_Draw", 1));
    const int row = std::clamp(int(soundValue(n + "_Scale", 0)), 0, (int)tables.size() - 1);
    std::vector<float> user;      // the last two rows are the user's tables
    if(row >= (int)tables.size() - 2) {
        const int mask = row == (int)tables.size() - 2 ? userScaleA.get() : userScaleB.get();
        for(int k = 0; k < 12; ++k) if((mask >> k) & 1) user.push_back(float(k));
        if(user.empty()) user.push_back(0.0f);
    }
    const auto& table = user.empty() ? tables[row] : user;
    const int size = std::max(1, (int)table.size());
    const float degrees = trans + soundValue("Global_Trans", 0) + soundValue(n + "_Scale_Key", 0) + (comb ? soundValue("Comb_Seq_Key_Draw", 0) : 0.0f);
    const float after = soundValue("Transpose", 0) + soundValue("Global_Pitch_Knob", 0) + (soundValue("Fine", 0.5f) - 0.5f) * 2.0f + (soundValue("Bend", 0.5f) - 0.5f) * 24.0f
                      + soundValue(n + "_Pitch", 0) + 12.0f * soundValue(n + "_Octave", 0) + soundValue(n + "_Fine", 0);
    auto note = [&](float m){
        if(mode == 1) return (m > 0 ? std::clamp(60.0f + trans + combOctaves + 12.0f * std::log2(std::max(1.0f, m)), -127.0f, 127.0f) : 60.0f + trans + combOctaves) + after;
        const float x = m + degrees, octave = std::floor(x / size);
        return 12.0f * octave + table[std::clamp(int(x - size * octave), 0, size - 1)] + octaves + soundValue(n + "_Scale_Trans", 0) + after;
    };
    notes.clear();
    for(int v = 1; v <= voices; ++v) {
        float p = (float(v - 1) / voices) * length; p -= std::floor(p);
        const float saw = 2.0f * p - 1.0f;
        const float sel = wave == 0 ? saw : wave == 1 ? std::abs(saw) : std::sin(TWO_PI * p) * 0.5f;
        const float w = comb ? std::round(sel * k + half) : std::round((sel + 1.0f) * k);
        auto index = [&](float u){
            float x = u * random + w * step;
            if(invert) x = step * voices - x;
            x = std::round(x - 128.0f * std::floor(x / 128.0f));
            return q > 0.0f ? std::round(x / q) * q : x;
        };
        const float lo = note(index(0.0f)), hi = note(index(1.0f));
        notes.push_back({std::min(lo, hi), std::max(lo, hi)});
    }
    return true;
}

// ── The displays ─────────────────────────────────────────────────────────────

inline void scPolycombBetaBox::drawGraphic(int graphic, float w, ImU32 color) {
    if(graphic == GNone) return;
    if(graphic == GIncoming) { drawIncoming(w); return; }
    if(graphic == GUserScales) { drawUserScales(w, color); return; }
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

// ── Incoming pitches and the user tables (the SynthDef's \ext) ────────────────

inline void scPolycombBetaBox::drawIncoming(float w) {
    ui.combo(pitchSource, "Voices play", w);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Off: the notes come from the scale and the mapping, moved by the played note.\n"
                          "Oscillators / Resonators / Both: every voice of that set plays one of the values on the Pitch input\n"
                          "(voice 1 the first, voice 2 the second ... starting again when they run out).\n"
                          "Tuning, detune and vibrato still apply.");
    size_t count = pitch.get().size();
    if(gate.get().size() > 1 && gate.get().size() == pitch.get().size()) { count = 0; for(float g : gate.get()) if(g > 0.0f) ++count; }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    if(pitchSource.get() == 0) ImGui::TextColored(ImColor(scBoxPal::textDim), "Off: one played note moves the whole set.");
    else ImGui::TextColored(ImColor(scBoxPal::textDim), "%d note%s now, shared out over the voices. Play chords on the keyboard below, a piano roll or a Pitch vector.", (int)count, count == 1 ? "" : "s");
    ImGui::PopTextWrapPos();
}

// Two rows of twelve keys: the notes of User A and User B (the last two entries of every Scale list)
inline void scPolycombBetaBox::drawUserScales(float w, ImU32 color) {
    const float z = scBoxLayout::zoom();
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const bool black[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    ofParameter<int>* tables[2] = {&userScaleA, &userScaleB};
    const char* labels[2] = {"User A", "User B"};
    const float labelW = 46.0f * z, gap = 2.0f * z;
    const float keyW = std::max(8.0f * z, (w - labelW - 11 * gap) / 12.0f);
    for(int t = 0; t < 2; ++t) {
        ImGui::PushID(t);
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(labels[t]);
        if(ui.mark) ui.mark(tables[t]->getEscapedName());
        if(ui.menu) ui.menu(tables[t]->getEscapedName());
        int mask = tables[t]->get();
        for(int k = 0; k < 12; ++k) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(x0 + labelW + k * (keyW + gap));
            const bool on = (mask >> k) & 1;
            ImGui::PushID(k);
            ImGui::PushStyleColor(ImGuiCol_Button, on ? color : (black[k] ? IM_COL32(24, 25, 30, 255) : IM_COL32(58, 61, 70, 255)));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? color : IM_COL32(86, 90, 102, 255));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, color);
            if(ImGui::Button("##key", ImVec2(keyW, ImGui::GetFrameHeight()))) {
                const int next = mask ^ (1 << k);
                if(next != 0) { mask = next; tables[t]->set(mask); }       // a table keeps one note at least
            }
            ImGui::PopStyleColor(3);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", names[k]);
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::TextColored(ImColor(scBoxPal::textDim), "Click the notes, from C. Choose User A or User B at the end of a Scale list.");
    ImGui::PopTextWrapPos();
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
