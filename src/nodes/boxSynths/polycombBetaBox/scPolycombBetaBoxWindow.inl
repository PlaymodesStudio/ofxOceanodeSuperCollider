//
//  scPolycombBetaBoxWindow.inl
//  ofxOceanodeSuperCollider
//
//  scPolycombBetaBox's window (included by scPolycombBetaBox.h; header-only,
//  so the app projects need no new file): header row with the bank chooser,
//  snapshot bar, and the tabs
//      Sound       oscillator, filters, resonator, amp: one column each
//      Pitch       the pitch map: PolycombBox's two map columns, each with its notes and motion knobs; Harmony step cards
//      Modulation  the Boxes' shared LFOs, envelopes and routing (the ensemble's LFO 1 / LFO 2 / Mono LFOs are
//                  ordinary LFOs there since 2026-12-25: scPolycombBetaBox.h migrateLfos)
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
        tab("Sound", [this](float tw){ drawLayout(0, tw); drawCharacter(tw); });
        tab("Pitch", [this](float tw){ drawPitchTab(tw); });
        // everything that moves the sound: who moves what (the matrix), the LFOs (the ensemble's among them), the envelopes
        tab("Modulation", [this, gap](float tw){
            ui.sectionHeader("Routing: who moves what", tw);
            mod.drawRouting(tw);
            gap();
            ui.sectionHeader("LFOs", tw);
            mod.drawLfos(tw);
            gap();
            ui.sectionHeader("Envelopes", tw);
            mod.drawEnvelopeCards(tw, {});
        }, mod.jumpFlags(scModulation::JumpBoth));
        tab("Effects", [this](float tw){ drawEffectsTab(tw); });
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
        ImGui::SetTooltip("On: the sound's beat lengths (sequencer clocks) follow the patch's tempo (%.1f bpm now).\n"
                          "Off: they follow the sound's Tempo control (Amp section), as a snapshot stored it.", bpm);
    next(ImGui::CalcTextSize("Reset LFOs").x + ImGui::GetStyle().FramePadding.x * 2);
    if(ImGui::Button("Reset LFOs")) resetLFOs.trigger();
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Restart the modulation LFOs (Modulation tab) together");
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
                amp = IM_COL32(170, 208, 112, 255), pit = IM_COL32(120, 200, 255, 255);
    static const std::vector<std::vector<LayoutColumn>> tabs = {
        {   // Sound
            // (Source 2's keys: drawn by drawSource2() as its own row, listed here so the Legacy tab leaves them out)
            {{"Oscillator", GOsc, osc, {"Osc_Wave", "Osc_Shaper", "Osc_PW", "Osc_Level", "Osc_Key", "Source_2", "Source_2_Wave", "Source_Mix", "Source_2_Pitch"}},
             // Index (PolycombBox's model, the default for new sounds) first; Classic Hz is the ensemble's fixed depth
             {"FM", GNone, osc, {"FM_Index", "FM_Ratio", "FM_Depth"}}},
            {{"Pre filter", GPre, flt, {"Pre_Type", "Pre_Cut", "Pre_Resonance"}},
             {"Tremolo", GNone, flt, {"Pre_Tremolo", "Pre_Tremolo_Rate", "Post_Tremolo", "Post_Tremolo_Rate", "Trem_Law", "Trem_Random", "Trem_Roundness"}}},
            {{"Resonator", GComb, res, {"Comb_Type", "Comb_Gain", "Comb_Feedback", "Comb_Damp", "Comb_Own_Detune", "Comb_Saturation", "Comb_Shelf", "Comb_Color", "Comb_Key"}},
             {"Resonator mix", GNone, res, {"Comb_Mix", "Comb_Mix_Law"}}},
            {{"Post filter", GPost, flt, {"Cut", "Post_Type", "Post_Type_Random", "Post_Resonance"}},
             {"Cutoff envelope", GPostEnv, flt, {"Post_Env", "Post_Env_Attack", "Post_Env_Decay", "Post_Env_Sustain", "Post_Env_Release"}},
             // the end of the voice's chain (an effect on each voice): not the oscillator's Shape (curve)
             {"Fold (sine shaper)", GNone, flt, {"Shaper", "Drive", "Shaper_Mix"}}},
            {{"Amp", GAmpEnv, amp, {"Attack", "Decay", "Sustain", "Release", "Amp_Law", "Amp_Attack_Curve", "Amp_Decay_Curve", "Amp_Release_Curve",
                                    "Amp_Curve", "Level", "Velocity", "Gate_Level", "Voice_Gates"}},
             {"Voices", GVoices, amp, {"Voices", "Stereo", "Tempo"}}},
        },
        {   // Pitch: drawn by drawPitchTab(); listed so that the Legacy tab leaves these out
            {{"Pitch", GNone, pit, {"Transpose", "Glide", "Detune", "Vib_A", "Vib_F", "Fine", "Bend",
                                    "Osc_Pitch", "Osc_Octave", "Osc_Fine", "Osc_Detune", "Osc_Vibrato", "Osc_Vibrato_Rate",
                                    "Comb_Pitch", "Comb_Octave", "Comb_Fine", "Comb_Detune", "Comb_Vibrato", "Comb_Vibrato_Rate"}}},
        },
        {   // Motion: none since 2026-12-25 (the ensemble's LFOs are the Modulation tab's LFOs)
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
    ui.labelW = tab == 0 ? 94 : 78;      // (the Sound tab: room for "Shape (curve)")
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
                if(section.graphic == GOsc) drawSource2(cw);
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
        "",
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
    // (2026-12-26) the amp envelope's law beside its times, its curves only with PolycombBox's law; Gate Level / Voice Gates
    // beside Velocity; Comb Damp (Loop 1.7's loop) and Comb Own Detune beside Feedback; the Sub's law with the SubOSC (Legacy)
    if(key == "Amp_Law" || key == "Gate_Level" || key == "Voice_Gates" || key == "Comb_Own_Detune") return box || soundValue(key, 0) != 0;
    if(key == "Amp_Attack_Curve" || key == "Amp_Decay_Curve" || key == "Amp_Release_Curve") return int(soundValue("Amp_Law", 0)) == 1;
    if(key == "Comb_Damp") return int(soundValue("Comb_Type", 0)) == 2 && (box || soundValue(key, 0) != 0);
    if(key == "Sub_Octave" || key == "Sub_Semitones" || key == "Sub_Release") return int(soundValue("Sub_Law", 0)) == 0;
    if(key.rfind("Sub_", 0) == 0 && key != "Sub_Law" && key != "Sub_Level") return int(soundValue("Sub_Law", 0)) == 1;
    // (FM Index is shown always: PolycombBox's FM model is the default for new sounds; Source 2: drawSource2())
    if(key == "Source_2" || key == "Source_2_Wave" || key == "Source_Mix" || key == "Source_2_Pitch") return false;
    return true;
}

// Source 2 under the oscillator: a "+ Source 2" button while it is off; on, a compact row (its wave, the mix, its pitch)
// with a button that switches it off again. It shares PW, Shape (curve) and FM with the first source.
inline void scPolycombBetaBox::drawSource2(float w) {
    auto* on = soundControl("Source_2");
    if(on == nullptr) return;
    const float z = scBoxLayout::zoom();
    ImGui::PushID("##source2");
    if(on->i.get() == 0) {
        ImGui::Spacing();
        if(ImGui::SmallButton("+ Source 2")) on->i = 1;
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("A second source per voice, mixed with the first (e.g. SuperSaw + White, as PolycombBox mixes them).\n"
                              "It shares PW, Shape (curve) and FM with the first source. Off: it costs nothing.");
        ImGui::PopID();
        return;
    }
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, scBoxPal::textDim);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Source 2");
    ImGui::PopStyleColor();
    ImGui::SameLine(std::max(70.0f * z, w - 20.0f * z));      // (right-aligned in the column: a group, so relative to its left)
    if(ImGui::SmallButton("x")) on->i = 0;
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("Switch Source 2 off (its settings stay)");
    // its controls with short labels inside the row (their names, keys and menus are the controls' own)
    const auto row = [&](const char* key, const char* label) {
        auto* c = soundControl(key);
        if(c == nullptr) return;
        const std::string keep = c->label;
        c->label = label;
        drawControl(*c, w);
        c->label = keep;
    };
    row("Source_2_Wave", "Wave");
    row("Source_Mix", "Mix 1 / 2");
    row("Source_2_Pitch", "Pitch");
    ImGui::PopID();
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
// The same for the window, which asks many times while it draws the Pitch tab: read once a frame. (Only what is
// drawn: what is sent to the synths always reads the controls.)
inline const pcbPitch::Map& scPolycombBetaBox::drawnPitchMap() {
    const uint64_t frame = ofGetFrameNum();
    if(drawnMapFrame != frame + 1) { drawnMap = pitchMap(); drawnMapFrame = frame + 1; }
    return drawnMap;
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
    const auto arrays = pcbPitch::pitchArrays(drawnPitchMap(), voices, pitchLibrary());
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
// PolyComb version placed the voices its own way); under each map its notes with where they can move and the knobs that
// move them; then the Harmony steps as cards (the approved "Harmony and Motion, graphical", 2026-12-26).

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
    const pcbPitch::Map& map = drawnPitchMap();
    // Pitch input: what the notes on the Pitch input do. "Transposes the map": the played note moves both maps (the
    // ensemble's way). "Plays the notes": PolycombBox's Incoming pitches: every voice of BOTH maps plays one of the held
    // notes (each map's Map "Incoming pitches") with its own envelope (Voice Gates), the extra voices by the Extra voices
    // rule, or with Voice pool each new note on a free voice so the tails ring on. Older sounds on the incoming notes with
    // one envelope, or with only one map on them, show as such until a choice is made.
    {
        const int played = playedNotes();
        auto* vgates = soundControl("Voice_Gates");
        const bool ownEnv = vgates && vgates->value() > 0.5f;
        auto setVoiceGates = [vgates](bool on) { if(!vgates) return; if(vgates->discrete) vgates->i = on ? 1 : 0; else vgates->f = on ? 1.0f : 0.0f; };
        next(sw);
        ImGui::BeginGroup();
        ImGui::PushID("pitch-input");
        ui.labelled("Pitch input", "Osc_Map_Notes", sw);
        const char* names[] = {"Transposes the map", "Plays the notes", "Plays the notes, one envelope", "Mixed (one map plays them)"};
        const int now = played == 0 ? 0 : played == 3 ? (ownEnv ? 1 : 2) : 3;
        if(ImGui::BeginCombo("##v", names[now])) {
            if(ImGui::Selectable(names[0], now == 0))
                for(const char* k : {"Osc_Map_Notes", "Comb_Map_Notes"})
                    if(int(std::lround(mapValue(k))) == pcbPitch::PlayedNotes) setMapValue(k, float(pcbPitch::ScaleSteps));
            if(ImGui::Selectable(names[1], now == 1)) {
                setMapValue("Osc_Map_Notes", float(pcbPitch::PlayedNotes));
                setMapValue("Comb_Map_Notes", float(pcbPitch::PlayedNotes));
                setVoiceGates(true);
            }
            if(now == 2 && ImGui::Selectable(names[2], true)) {}
            ImGui::EndCombo();
        }
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Transposes the map: the played note moves every voice of both maps (their scales follow it).\n"
                              "Plays the notes: as PolycombBox's Incoming pitches: each voice, oscillators and resonators alike, plays one\n"
                              "of the notes on the Pitch input with its own envelope; the maps' scale and index columns then do nothing.%s",
                              now == 2 ? "\n\nThis sound plays the notes with one envelope for all voices (as it was saved): pick Plays the notes for one per voice."
                              : now == 3 ? "\n\nMixed: this sound has only one map on the incoming notes (each map's Map menu); the other still follows the scale." : "");
        ImGui::PopID();
        ImGui::EndGroup();
        if(played) {
            // PolycombBox's Extra (the pool) and Expand pitches (here the Extra voices rule)
            const bool pool = mapValue("Pitch_Voice_Pool") > 0.5f;
            next(120 * z); ImGui::BeginGroup();
            if(ownEnv) {
                mapControl("Pitch_Voice_Pool", "Voice pool");
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each new note takes the voice silent longest, and a releasing voice keeps its note until its tail ends\n(PolycombBox's Extra voices). Set Voices higher than the notes you hold to leave room for the tails.");
            }
            ImGui::EndGroup();
            if(!(ownEnv && pool)) { next(sw); ImGui::BeginGroup(); ui.labelW = 78; mapControl("Pitch_Extra_Voices", "Extra voices", sw); ui.labelW = 62; ImGui::EndGroup(); }
        }
    }
    global("Transpose", "Transpose", "%+.2f st", "Semitones on every voice (a modulation target: Pitch)");
    // Glide: how long each voice takes to reach a new note (PolycombBox's voice glide, both maps): heard on every note
    // change, incoming notes, Harmony steps and random redraws alike
    {
        next(sw);
        ImGui::BeginGroup();
        const float g = map.set[0].voiceGlide;
        combined("glide", "Glide", sw, g, 0.0f, 4.0f, g > 0 ? "%.2f s" : "off",
                 "How long each voice takes to glide to a new note: incoming notes, Harmony steps, random redraws (0: none; at least 0.02 s)",
                 [this](float v) { v = std::max(0.0f, v); setMapValue("Osc_Map_Voice_Glide", v); setMapValue("Comb_Map_Voice_Glide", v); },
                 {"Osc_Map_Voice_Glide"});
        ImGui::EndGroup();
    }
    global("Detune", "Detune", "%.3f", "Added to both sets' detune (a modulation target)");
    global("Vib_A", "Vib Amp", "%.3f st", "One vibrato for every voice: its depth in semitones (a modulation target)");
    global("Vib_F", "Vib Rate", "%.3f", "Its rate: 0.06 .. 16 Hz");
    // the rarer instrument settings: shown when a sound uses them or "..." is open
    {
        const float smooth = soundValue("Glide", 0.0017f);
        (void)smooth;   // (most sounds store their own: it stays heard, shown only behind "...")
        if(pitchMore || controls.published.count("Glide")) global("Glide", "Smoothing", "%.4f s", "PolyComb's note smoothing: how the played note itself slides (the ensemble's tiny Glide; no effect on incoming notes)");
        for(const char* key : {"Fine", "Bend"})
            if(pitchMore || std::abs(soundValue(key, 0.5f) - 0.5f) > 1e-6f || controls.published.count(key))
                global(key, key, "%.3f", key[0] == 'F' ? "Global Pitch Fine: 0.5 = none, 0 .. 1 = -1 .. +1 semitone" : "Global Pitch Bend: 0.5 = none, 0 .. 1 = -12 .. +12 semitones");
        if(pitchMore || map.gateTrans) { next(sw); ImGui::BeginGroup(); mapControl("Pitch_Gate_Trans", "Played note as scale steps"); ImGui::EndGroup(); }
        next(30 * z);
        if(ImGui::Button(pitchMore ? "less##pitchmore" : "...##pitchmore")) pitchMore = !pitchMore;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", pitchMore ? "Fold away the rarer settings" : "More: note smoothing, Fine, Bend, played note as scale steps, and every map option (Num waves, Reverse, Group, Key follow, Round pitch, offsets)");
    }
    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Pitch %s / %.1f   |   %d voices", scPitchMapView::noteName(scGateVoices::at(pitch.get(), 0, 60.0f)).c_str(),
                        scGateVoices::at(pitch.get(), 0, 60.0f), pcbPitch::voicesOf(scValue("voices")));
    // the two maps side by side (oscillators left, resonators right), as in PolycombBox: each takes half the window, so
    // both are always in view (below ~640 px the tab scrolls sideways rather than squeezing them unreadable)
    const float cw = std::max((w - scBoxLayout::gapW()) * 0.5f, 320 * z);
    ImGui::BeginGroup(); drawMapCard(0, cw); ImGui::EndGroup();
    ImGui::SameLine(0, scBoxLayout::gapW());
    ImGui::BeginGroup(); drawMapCard(1, cw); ImGui::EndGroup();
    ImGui::Spacing();
    drawHarmonySteps(w);
    ui.labelW = savedLabel;
    ImGui::PopStyleVar();
}

inline void scPolycombBetaBox::drawMapCard(int s, float w) {
    const float z = scBoxLayout::zoom();
    const ImU32 accent = s == 0 ? IM_COL32(150, 165, 255, 255) : IM_COL32(236, 178, 96, 255);
    const std::string P = s == 0 ? "Osc_Map_" : "Comb_Map_", S = s == 0 ? "Osc_" : "Comb_";
    const auto& lib = pitchLibrary();
    const pcbPitch::Map& map = drawnPitchMap();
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
    // Follow the oscillators (PolycombBox's "own map" off): the resonators play the oscillators' notes, so their columns 1
    // and 2 (and their motion) are not theirs any more; 3, their tuning, stays
    const bool follows = s == 1 && map.combFollowsOsc;
    if(s == 1) {
        mapControl("Comb_Map_Follow_Osc", "Follow the oscillators");
        ImGui::SameLine(0, 10 * z);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", follows ? "each voice plays its oscillator's note: only 3 is the resonators' own" : "(off: the resonators' own map)");
    } else {   // (the same height as the resonators' line, so the two cards' columns stay level)
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("1 the scale, 2 which step of it, 3 the voice's tuning");
    }
    if(follows) ImGui::BeginDisabled();
    // 1  the scale
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(accent), "%s", harmonic ? "1  HARMONIC SERIES" : keyMap ? "1  KEY MAP" : played ? "1  INCOMING PITCHES" : "1  SCALE");
    ui.labelW = 45;
    mapControl(P + "Notes", "Map", col);
    if(stepsLaw || keyMap) {
        tableCombo(P, "Scale", col);
        ui.labelW = 45;
        if(stepsLaw) mapControl(P + "Root", "Root", col, "%+.0f st");
        // PolycombBox's Follow Input: offered with the PolycombBox engine, or while on
        if(stepsLaw && (engine.get() == 1 || set.followInput)) mapControl(P + "Follow_Input", "Follow input");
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
        ImGui::TextDisabled("Every voice plays one of the notes held on the Pitch input, in turn (Pitch input, top). Now: %s", held.empty() ? "(none yet)" : held.c_str());
        ImGui::PopTextWrapPos();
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
    // 2  which step each voice plays: a shape over the voices, or Custom (each voice's step and offset, drawn).
    // (Incoming pitches: the voices play the held notes, no step: the column is left out)
    if(!played) {
    ImGui::SameLine(0, gap);
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(accent), "2  INDEX GEOMETRY");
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
    mapControl(P + "Lowest", "Lowest note", col, "%.0f");
    {   // the older index options: only those this sound uses (Custom draws any spread); all of them with the top row's "..."
        bool offsets = false;
        for(float o : set.offsets) offsets = offsets || o != 0.0f;
        const bool all = pitchMore;
        const bool waves = all || std::abs(set.waves - 1) > 1e-6f, reverse = all || set.reverse, group = all || set.group > 0;
        const bool keyFollow = all || set.keyFollow != 1.0f, whole = keyMap || set.wholeKeys, round = all || set.roundPitch > 0;
        ui.labelW = 78;
        if(custom) {
            if(offsets || all) { ImGui::TextDisabled("Each voice's offset (semitones)"); customBars(s, P + "Offsets", col, 48 * z, true, accent); }
            if(reverse) mapControl(P + "Reverse", "Reverse", col);
        } else {
            if(waves) mapControl(P + "Waves", "Num waves", col - 10 * z, "%.2f");
            if(reverse) mapControl(P + "Reverse", "Reverse", col);
            if(group) mapControl(P + "Group", "Group size", col - 10 * z, set.group > 0 ? "%.0f" : "off");
        }
        if(keyFollow && (stepsLaw || set.keyFollow != 1.0f)) mapControl(P + "Key_Follow", "Key follow", col - 10 * z, "%.2f x");
        if(whole) mapControl(P + "Whole_Keys", "Whole keys");
        if(round) mapControl(P + "Round", "Round pitch", col - 10 * z, set.roundPitch > 0 ? "%.1f st" : "off");
    }
    ImGui::EndGroup();
    }
    if(follows) ImGui::EndDisabled();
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
    // (Detune: the knob under the notes. Fine: only when a sound uses it or it is published)
    if(std::abs(soundValue(S + "Fine", 0.0f)) > 1e-6f || controls.published.count(S + "Fine"))
        soundSlider(S + "Fine", "Fine tune", col, "%+.3f st", "Fine tuning of this set, semitones");
    soundSlider(S + "Vibrato_Rate", "Vib Rate", col, "%.2f Hz", "Each voice's own slow vibrato: a random rate up to this");
    soundSlider(S + "Vibrato", "Vib Amp", col, "%.2f st", "Its depth, semitones");
    ImGui::EndGroup();
    // the notes it makes, with where the motion can take them, and the motion's knobs under them
    ImGui::TextColored(ImColor(accent), "GENERATED NOTES  /  %d voices, for a played C3, with their motion", pcbPitch::voicesOf(scValue("voices")));
    drawNotesView(s, w, 120 * z, accent);
    drawMotionKnobs(s, w, accent);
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

// ── Motion on the map cards, Harmony as step cards (2026-12-26: the approved "Harmony and Motion, graphical") ──────
// Under each map's generated notes: the notes with a shade where the motion can take each voice, and a row of small
// knobs, one per thing that moves the notes, lit while it does (a dim knob: set to nothing, or never drawn again). Each
// knob's "when" (once / every note / on the clock) is one choice that sets the map's switches; "..." holds its rarer
// options. Voice glide and vibrato random, and what this sound does not use, sit behind "+".

// each voice's lowest and highest note under the motion: the random index, the random octave (its direction), the
// random key and transpose where they are drawn again, every Harmony step the set walks (the pitch model's notes())
inline void scPolycombBetaBox::noteRange(int s, std::vector<std::pair<float, float>>& range) {
    const float voices = scValue("voices");
    const pcbPitch::Map& map = drawnPitchMap();
    const auto a = pcbPitch::pitchArrays(map, voices, pitchLibrary());
    const auto tu = pitchTuning();
    const int src = (s == 1 && map.combFollowsOsc) ? 0 : s;          // whose map (and motion) makes these notes
    const pcbPitch::Set& t = map.set[src];
    const pcbPitch::Set& o = map.set[0];
    const float* p = a.set.data() + pcbPitch::SET_STRIDE * src;
    const int len = std::clamp(int(std::lround(p[pcbPitch::S_STEPS])), 1, pcbPitch::MAX_STEPS);
    const bool stepping = len > 1;
    const bool octDrawn = t.octRandom > 0 && (t.octOnClock || stepping || t.octOnNote);
    const float R = std::round(t.octRandom);
    std::vector<float> octs = {0.0f};
    if(octDrawn) octs = t.octDir == pcbPitch::OctDown ? std::vector<float>{-R, 0.0f} : t.octDir == pcbPitch::OctBoth ? std::vector<float>{-R, 0.0f, R} : std::vector<float>{0.0f, R};
    const bool keyDrawn = t.keyRandom > 0 && (t.keyOnClock || stepping);
    const float K = std::round(t.keyRandom);
    const bool oscStepping = o.follows && map.steps > 1;
    const bool trDrawn = o.trRandom > 0 && (o.trOnClock || oscStepping || o.octOnNote);
    const float T = o.trRandom;
    const std::vector<float> trs = !trDrawn ? std::vector<float>{0.0f} : o.trDir == pcbPitch::TrUp ? std::vector<float>{0.0f, T}
                                 : o.trDir == pcbPitch::TrDown ? std::vector<float>{-T, 0.0f} : std::vector<float>{-T, T};
    range.assign(pcbPitch::voicesOf(voices), {1e9f, -1e9f});
    for(float u : {0.0f, 1.0f})
        for(float oc : octs)
            for(float k : keyDrawn ? std::vector<float>{-K, K} : std::vector<float>{0.0f})
                for(float tr : trs)
                    for(int st = 0; st < len; ++st) {
                        pcbPitch::Draws d = pcbPitch::staticDraws(a, u);
                        if(octDrawn) for(auto& x : d.octave[src]) x = oc;
                        if(keyDrawn) d.key[src] = k;
                        if(trDrawn) d.transpose = tr;
                        d.step[src] = st;
                        const auto n = pcbPitch::notes(a, voices, pitchLibrary(), tu, d)[s];
                        for(size_t v = 0; v < n.size() && v < range.size(); ++v) {
                            range[v].first = std::min(range[v].first, n[v]);
                            range[v].second = std::max(range[v].second, n[v]);
                        }
                    }
}

// the generated notes: one mark per sounding voice (at rest, for a played C3) and, shaded, where its motion can take it
inline void scPolycombBetaBox::drawNotesView(int s, float w, float h, ImU32 color) {
    const float z = scBoxLayout::zoom();
    std::vector<std::pair<float, float>> rest, range;
    voiceNotes(s == 1, rest);
    noteRange(s, range);
    ImGui::PushID("notes-view");
    if(rest.empty()) { ImGui::TextDisabled("No voices"); ImGui::PopID(); return; }
    float lo = 1e9f, hi = -1e9f;
    for(size_t v = 0; v < rest.size(); ++v) {
        lo = std::min({lo, rest[v].first, range[v].first}); hi = std::max({hi, rest[v].first, range[v].second});
    }
    lo = std::floor(lo / 12.0f) * 12.0f; hi = std::max(lo + 12.0f, std::ceil((hi + 0.01f) / 12.0f) * 12.0f);
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
    auto* dl = ImGui::GetWindowDrawList();
    scPitchMapView::frame(dl, a, b, z);
    const float keys = 34 * z, pad = 4 * z;
    auto y = [&](float note) { return b.y - pad - (note - lo) / (hi - lo) * (h - 2 * pad); };
    for(int c = int(lo); c <= int(hi); c += 12) {
        dl->AddLine(ImVec2(a.x + keys, y(float(c))), ImVec2(b.x - pad, y(float(c))), IM_COL32(122, 143, 170, 90));
        scPitchMapView::smallText(dl, ImVec2(a.x + 4 * z, y(float(c)) - 6 * z), IM_COL32(170, 182, 200, 255), scPitchMapView::noteName(float(c)), z);
    }
    const float cell = (w - keys - pad) / float(rest.size());
    const ImU32 ghost = (color & 0x00FFFFFF) | 0x30000000;
    bool moves = false;
    for(size_t v = 0; v < rest.size(); ++v) {
        const float x0 = a.x + keys + v * cell + 1, x1 = a.x + keys + (v + 1) * cell - 1;
        const float n = rest[v].first;
        if(range[v].second - range[v].first > 1e-3f) {
            moves = true;
            dl->AddRectFilled(ImVec2(x0, y(range[v].second) - 2 * z), ImVec2(x1, y(range[v].first) + 2 * z), ghost, 2 * z);
        }
        dl->AddRectFilled(ImVec2(x0, y(n) - 2.5f * z), ImVec2(x1, y(n) + 2.5f * z), color, 1.5f * z);
    }
    const char* legend = moves ? "shade: where the motion can take each voice" : "the notes stay where they are";
    scPitchMapView::smallText(dl, ImVec2(b.x - ImGui::CalcTextSize(legend).x * 0.8f - 8 * z, a.y + 3 * z), IM_COL32(154, 161, 176, 255), legend, z);
    ImGui::InvisibleButton("##notes", ImVec2(w, h));
    if(ImGui::IsItemHovered()) {
        const int v = std::clamp(int((ImGui::GetMousePos().x - a.x - keys) / cell), 0, int(rest.size()) - 1);
        ImGui::SetTooltip("Voice %d: %s (%.2f) at rest\nThe motion takes it from %.2f to %.2f\n(random index, random octave, key and transpose where they are drawn again, the Harmony steps;\nbefore detune and vibrato)",
                          v + 1, scPitchMapView::noteName(rest[v].first).c_str(), rest[v].first, range[v].first, range[v].second);
    }
    ImGui::PopID();
}

// a small knob: drag up / down (Shift: fine), right-click for the parameter's menu (publish, automate, modulate)
inline bool scPolycombBetaBox::knob(const char* id, const char* label, float value, float lo, float hi, const std::string& text, bool lit,
                                    ImU32 color, const std::function<void(float)>& set, const std::string& menuKey, const char* tip, bool log) {
    const float z = scBoxLayout::zoom(), cw = 84 * z, d = 40 * z, r = 15 * z;
    const bool lg = log && lo > 0.0f && hi > lo;
    auto toNorm = [&](float v) { v = std::clamp(v, lo, hi); return lg ? std::log(v / lo) / std::log(hi / lo) : (hi > lo ? (v - lo) / (hi - lo) : 0.0f); };
    auto fromNorm = [&](float n) { n = std::clamp(n, 0.0f, 1.0f); return lg ? lo * std::pow(hi / lo, n) : lo + n * (hi - lo); };
    ImGui::PushID(id);
    ImGui::BeginGroup();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(p0.x + (cw - d) * 0.5f, p0.y));
    ImGui::InvisibleButton("##knob", ImVec2(d, d));
    bool changed = false;
    float n = toNorm(value);
    if(ImGui::IsItemActive()) {
        const float dy = ImGui::GetIO().MouseDelta.y;
        if(dy != 0.0f) { n = std::clamp(n - dy * (ImGui::GetIO().KeyShift ? 0.1f : 1.0f) / (160.0f * z), 0.0f, 1.0f); set(fromNorm(n)); changed = true; }
    }
    const bool hovered = ImGui::IsItemHovered();
    if(!menuKey.empty()) { if(ui.mark) ui.mark(menuKey); if(ui.menu) ui.menu(menuKey); }
    if(hovered && tip) ImGui::SetTooltip("%s\n(drag up / down; Shift: fine; right-click: publish, automate, modulate)", tip);
    auto* dl = ImGui::GetWindowDrawList();
    const ImVec2 c(p0.x + cw * 0.5f, p0.y + d * 0.5f);
    const float a0 = IM_PI * 0.75f, span = IM_PI * 1.5f;
    dl->AddCircleFilled(c, r, IM_COL32(43, 48, 57, 255), 32);
    dl->PathArcTo(c, r, a0, a0 + span, 32); dl->PathStroke(IM_COL32(58, 64, 76, 255), 0, 3.5f * z);
    const ImU32 arc = lit ? color : (color & 0x00FFFFFF) | 0x60000000;
    if(n > 0.002f) { dl->PathArcTo(c, r, a0, a0 + span * n, 32); dl->PathStroke(arc, 0, 3.5f * z); }
    auto centered = [&](const char* t, float yy, ImU32 col) {
        const float tw = ImGui::CalcTextSize(t).x;
        dl->AddText(ImVec2(p0.x + std::max(0.0f, (cw - tw) * 0.5f), yy), col, t);
    };
    const float lh = ImGui::GetTextLineHeight();
    dl->PushClipRect(ImVec2(p0.x, p0.y), ImVec2(p0.x + cw, p0.y + d + 2 * lh + 4 * z), true);
    centered(label, p0.y + d + 1 * z, lit ? IM_COL32(230, 233, 239, 255) : IM_COL32(150, 156, 168, 255));
    centered(text.c_str(), p0.y + d + lh + 2 * z, IM_COL32(154, 161, 176, lit ? 255 : 170));
    dl->PopClipRect();
    ImGui::SetCursorScreenPos(p0);
    ImGui::Dummy(ImVec2(cw, d + 2 * lh + 4 * z));
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}
// a knob's "when": a small combo under it
inline bool scPolycombBetaBox::whenCombo(const char* id, int& when, const std::vector<const char*>& names, float w, const char* tip) {
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(w);
    when = std::clamp(when, 0, (int)names.size() - 1);
    const bool changed = ImGui::Combo("##when", &when, names.data(), (int)names.size());
    if(tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tip);
    ImGui::PopID();
    return changed;
}
// the scale glide is heard only when the scale note a voice plays can change while it sounds: the Harmony steps, a
// redrawn random index / octave / key / transpose, the played note through the scale (Key follow, Gate Trans), the LFOs
// that move the oscillators' map
inline bool scPolycombBetaBox::scaleGlideMatters(int s, const pcbPitch::Map& map) {
    const auto& t = map.set[s];
    if(t.notes != pcbPitch::ScaleSteps) return false;
    const bool stepping = t.follows && map.steps > 1;
    const auto& o = map.set[0];
    const bool trMoves = o.trRandom > 0 && (o.trOnClock || (o.follows && map.steps > 1) || o.octOnNote);
    bool lfo = false;
    if(s == 0 || map.combTranspose) {   // (the resonators: the Transpose target, when it moves them too)
        const int tn = (int)mod.targets().size();
        for(int k = 0; k < mod.lfoCount; ++k)
            for(int tt : {int(TTranspose), int(TInterval)})
                if((s == 0 || tt == int(TTranspose)) && size_t(k * tn + tt) < mod.matrix.size() && std::abs(mod.matrix[k * tn + tt]) > 1e-4f) lfo = true;
    }
    return stepping || t.randomIndex > 0 || (t.octRandom > 0 && (t.octOnClock || stepping || t.octOnNote))
        || (t.keyRandom > 0 && (t.keyOnClock || stepping)) || trMoves || t.keyFollow != 1.0f || map.gateTrans || lfo;
}

inline void scPolycombBetaBox::drawMotionKnobs(int s, float w, ImU32 color) {
    const float z = scBoxLayout::zoom(), cw = 84 * z;
    const pcbPitch::Map& map = drawnPitchMap();
    const pcbPitch::Set& t = map.set[s];
    const std::string P = s == 0 ? "Osc_Map_" : "Comb_Map_", S = s == 0 ? "Osc_" : "Comb_";
    const bool follows = s == 1 && map.combFollowsOsc;
    const bool stepping = t.follows && map.steps > 1;
    const bool scale = t.notes == pcbPitch::ScaleSteps, played = t.notes == pcbPitch::PlayedNotes;
    const bool more = motionMore[s];
    ImGui::PushID("motion-knobs");
    ImGui::Spacing();
    const float left = ImGui::GetCursorScreenPos().x, right = left + w;
    bool first = true;
    auto place = [&]{
        if(!first && ImGui::GetItemRectMax().x + 6 * z + cw <= right) ImGui::SameLine(0, 6 * z);
        first = false;
    };
    auto fmt = [](const char* f, float v) { char b[48]; std::snprintf(b, sizeof(b), f, v); return std::string(b); };
    auto setter = [this](const std::string& key) { return [this, key](float v) { setMapValue(key, v); }; };
    auto field = [&](const std::string& key) -> const pcbPitch::Field* { for(const auto& f : pcbPitch::fields()) if(f.key == key) return &f; return nullptr; };
    // a knob for a map setting, with its "when" and its "..." options
    auto item = [&](const char* id, const char* label, const std::string& key, float lo, float hi, const std::string& text, bool lit, const char* tip,
                    const std::vector<const char*>& whenNames, int when, const std::function<void(int)>& setWhen,
                    const std::function<void()>& extras, bool log = false) {
        place();
        ImGui::BeginGroup();
        const auto* f = field(key);
        knob(id, label, mapValue(key), f ? std::max(lo, f->min) : lo, f ? std::min(hi, f->max) : hi, text, lit, color, setter(key), key, tip, log);
        if(!whenNames.empty()) {
            int wv = when;
            if(whenCombo(id, wv, whenNames, extras ? cw - 22 * z : cw, "When it is drawn again")) setWhen(wv);
        } else if(extras) ImGui::Dummy(ImVec2(cw - 22 * z, ImGui::GetFrameHeight()));
        if(extras) {
            ImGui::SameLine(0, 2 * z);
            const std::string popup = std::string("##more") + id;
            if(ImGui::Button((std::string("...##") + id).c_str(), ImVec2(20 * z, 0))) ImGui::OpenPopup(popup.c_str());
            if(ImGui::BeginPopup(popup.c_str())) { ui.labelW = 92; extras(); ImGui::EndPopup(); }
        }
        ImGui::EndGroup();
    };
    if(follows) {
        ImGui::TextDisabled("Their motion is the oscillators': each resonator voice moves with its oscillator voice (glides included).");
    }
    const bool octLit = t.octRandom > 0 && (t.octOnClock || stepping || t.octOnNote);
    const bool octWorks = !played && !follows;
    const std::vector<const char*> onceNoteClock = {"once", "every note", "on the clock", "note + clock"};
    auto octave = [&]{
        if(!octWorks) return;
        const char* arrow = t.octDir == pcbPitch::OctDown ? "-" : t.octDir == pcbPitch::OctBoth ? "+/-" : "+";
        item("oct", "Octave jump", P + "Oct_Random", 0, 4, t.octRandom > 0 ? fmt((std::string(arrow) + "%.0f oct").c_str(), std::round(t.octRandom)) : "off", octLit,
             "A random octave jump for the voices, up to this many octaves (each voice its own, or one for all)",
             onceNoteClock, (t.octOnNote ? 1 : 0) + (t.octOnClock ? 2 : 0),
             [this, P](int v) { setMapValue(P + "On_Note", (v & 1) ? 1.0f : 0.0f); setMapValue(P + "Oct_Clock", (v & 2) ? 1.0f : 0.0f); },
             [this, P, s, stepping]{
                 mapControl(P + "Oct_Dir", "Direction", 190 * scBoxLayout::zoom());
                 mapControl(P + "Oct_Each", "Each voice its own");
                 mapControl(P + "Oct_Start", "First value", 190 * scBoxLayout::zoom(), "%.0f oct");
                 ImGui::TextDisabled("%s", s == 0 ? "\"every note\" also redraws the random transpose" : "\"every note\": on every note played");
                 if(stepping) ImGui::TextDisabled("(walking the Harmony steps: drawn again each time they return to step 1)");
             });
        if(octLit || t.octChance < 1.0f || more)
            item("chance", "Chance", P + "Oct_Chance", 0, 1, fmt("%.0f %%", t.octChance * 100.0f), octLit && t.octChance < 1.0f,
                 "The chance that a voice takes the octave jump when it is drawn (PolyComb 8's Chance; 100 %: every voice)", {}, 0, nullptr, nullptr);
    };
    auto glide = [&]{
        if(follows || !scale) return;
        if(!more) return;   // (the top row's Glide is the one shown; the scale glide stays in each sound, heard as stored)
        item("glide", "Scale glide", P + "Glide", 0.0001f, 8.0f, fmt("%.3g s", t.glide), t.glide > 0.0011f && scaleGlideMatters(s, map),
             "How a voice glides to a new scale note (heard when something changes the scale: the steps, a redraw, the played note)",
             {}, 0, nullptr, nullptr, true);
    };
    auto scatter = [&]{
        if(follows || played) return;
        item("scatter", "Scatter", P + "Random", 0, 48, t.randomIndex > 0 ? fmt("%.0f steps", t.randomIndex) : "off", t.randomIndex > 0,
             "Each voice a random 0 .. this many steps higher (the random index), drawn again on every note",
             {"every note", "note + clock"}, t.randomOnClock ? 1 : 0, [this, P](int v) { setMapValue(P + "Random_Clock", float(v)); }, nullptr);
    };
    auto transpose = [&]{
        if(s != 0 || !scale) return;
        const bool lit = t.trRandom > 0 && (t.trOnClock || stepping || t.octOnNote);
        const char* arrow = t.trDir == pcbPitch::TrUp ? "+" : t.trDir == pcbPitch::TrDown ? "-" : "+/-";
        item("tr", "Transpose", P + "Tr_Random", 0, 12, t.trRandom > 0 ? fmt((std::string(arrow) + "%.0f st").c_str(), t.trRandom) : "off", lit,
             map.set[1].trSemitones ? "A random transpose of every voice, up to this many semitones (the resonators move by the same semitones)"
                                    : "A random transpose of every voice, up to this many semitones (it moves the resonators' steps too: by scale degrees)",
             onceNoteClock, (t.octOnNote ? 1 : 0) + (t.trOnClock ? 2 : 0),
             [this, P](int v) { setMapValue(P + "On_Note", (v & 1) ? 1.0f : 0.0f); setMapValue(P + "Tr_Clock", (v & 2) ? 1.0f : 0.0f); },
             [this, P]{
                 mapControl(P + "Tr_Q", "In steps of", 190 * scBoxLayout::zoom(), "%.0f st");
                 mapControl(P + "Tr_Dir", "Direction", 190 * scBoxLayout::zoom());
                 mapControl("Comb_Map_Tr_Semitones", "Resonators in semitones");
                 ImGui::TextDisabled("(off: the resonators move by as many scale degrees of their own map)");
                 mapControl("Comb_Map_Transpose_Target", "Transpose target: resonators too");
                 ImGui::TextDisabled("(an LFO routed to Transpose in the Modulation tab moves both maps' steps)");
                 ImGui::TextDisabled("\"every note\" also redraws the random octave; \"once\": no transpose");
             });
    };
    auto key = [&](bool core) {
        if(follows || !scale) return;
        const bool lit = t.keyRandom > 0 && (t.keyOnClock || stepping);
        if(!(lit || core || more)) return;
        item("key", "Key drift", P + "Key_Random", 0, 12, t.keyRandom > 0 ? fmt("+/-%.0f deg", t.keyRandom) : "off", lit,
             "A random key for all the voices, up to +/- this many scale degrees",
             {"once", s == 0 ? "on the clock" : "on each step"}, t.keyOnClock ? 1 : 0, [this, P](int v) { setMapValue(P + "Key_Clock", float(v)); },
             s == 1 ? std::function<void()>([this, P]{
                 mapControl(P + "Key_Start", "First value", 190 * scBoxLayout::zoom(), "%+.0f deg");
                 ImGui::TextDisabled("(\"once\": the first value for good, shown in Degree shift)");
             }) : std::function<void()>());
    };
    auto detune = [&]{
        auto* dc = soundControl(S + "Detune");
        if(!dc) return;
        const std::string wk = P + "Detune_Wide";
        const float wide = mapValue(wk), amount = dc->f.get() + wide;
        place();
        ImGui::BeginGroup();
        knob("detune", "Detune", amount, 0, 2, amount > 0 ? fmt("%.2f st", amount) : "off", amount > 0, color,
             [this, dc, wk, wide](float v) {
                 if(v >= wide) { dc->f = std::min(1.0f, v - wide); if(v - wide > 1.0f) setMapValue(wk, v - 1.0f); }
                 else { setMapValue(wk, v); dc->f = 0.0f; }
             }, S + "Detune", "A random offset per voice, up to this many semitones (the same as Detune in 3)");
        int when = map.detuneOnce ? 0 : t.detuneOnClock ? 2 : 1;
        if(whenCombo("detune", when, {"once", "every note", "note + clock"}, cw,
                     "When the detune is drawn again (\"once\": when the synth starts, for both maps)")) {
            setMapValue("Pitch_Detune_Once", when == 0 ? 1.0f : 0.0f);
            if(when > 0) setMapValue(P + "Detune_Clock", when == 2 ? 1.0f : 0.0f);
        }
        ImGui::EndGroup();
    };
    auto voiceGlide = [&]{
        // (the top row's Glide sets both maps: a map's own knob only for the resonators, when theirs differs)
        if(s == 0 || follows || std::abs(t.voiceGlide - map.set[0].voiceGlide) < 1e-6f) return;
        const bool used = t.voiceGlide > 0;
        item("vglide", "Voice glide", P + "Voice_Glide", 0, 10, used ? fmt("%.2f s", t.voiceGlide) : "off", used && !follows,
             follows ? "The resonators follow the oscillators' voice glide" : "PolycombBox: seconds each voice takes to glide to a new note", {}, 0, nullptr, nullptr);
    };
    auto vibRandom = [&]{
        const bool used = map.vibLaw == 1 && t.vibRandom > 0;
        if(!(used || (more && map.vibLaw == 1))) return;
        item("vibrnd", "Vib random", P + "Vib_Random", 0, 1, fmt("%.2f", t.vibRandom), used,
             "PolycombBox vibrato: each voice's rate Vib Rate x (1 +- a random part up to this)", {}, 0, nullptr, nullptr);
    };
    if(s == 0) { octave(); glide(); scatter(); transpose(); key(false); detune(); voiceGlide(); vibRandom(); }
    else { key(true); glide(); octave(); scatter(); detune(); voiceGlide(); vibRandom(); }
    // "+": what this sound does not use (and "-" to fold it away again)
    place();
    ImGui::BeginGroup();
    {
        const float d = 36 * z;
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(p0.x + (cw - d) * 0.5f, p0.y + 2 * z));
        if(ImGui::InvisibleButton("##plus", ImVec2(d, d))) motionMore[s] = !motionMore[s];
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", more ? "Fold away what this sound does not use" : "More: what this sound does not use (scale glide, octave chance, vibrato random, ...)");
        auto* dl = ImGui::GetWindowDrawList();
        const ImVec2 c(p0.x + cw * 0.5f, p0.y + 2 * z + d * 0.5f);
        dl->AddCircle(c, d * 0.5f, IM_COL32(74, 81, 96, 255), 32, 1.2f * z);
        const char* sign = more ? "-" : "+";
        dl->AddText(ImVec2(c.x - ImGui::CalcTextSize(sign).x * 0.5f, c.y - ImGui::GetTextLineHeight() * 0.5f), IM_COL32(154, 161, 176, 255), sign);
        const char* word = more ? "less" : "more";
        dl->AddText(ImVec2(p0.x + (cw - ImGui::CalcTextSize(word).x) * 0.5f, p0.y + d + 4 * z), IM_COL32(154, 161, 176, 255), word);
        ImGui::SetCursorScreenPos(p0);
        ImGui::Dummy(ImVec2(cw, d + ImGui::GetTextLineHeight() + 6 * z));
    }
    ImGui::EndGroup();
    // the oscillators: what else moves their map (the LFOs' routes, set in the Modulation tab), the played note through the scale
    if(s == 0) {
        std::string mono;
        const int tn = (int)mod.targets().size();
        for(int k = 0; k < mod.lfoCount; ++k)
            for(int tt : {int(TTranspose), int(TInterval)})
                if(size_t(k * tn + tt) < mod.matrix.size() && std::abs(mod.matrix[k * tn + tt]) > 1e-4f)
                    mono += (mono.empty() ? "" : ", ") + mod.sourceName(k) + " to " + (tt == TTranspose ? "Transpose" : "Interval");
        if(!mono.empty()) ImGui::TextDisabled("Also moving this map: %s (the Modulation tab)", mono.c_str());
        bool transposeRouted = false;
        for(int k = 0; k < mod.lfoCount; ++k)
            if(size_t(k * tn + int(TTranspose)) < mod.matrix.size() && std::abs(mod.matrix[k * tn + int(TTranspose)]) > 1e-4f) transposeRouted = true;
        if(transposeRouted || map.combTranspose || more) mapControl("Comb_Map_Transpose_Target", "Transpose target moves the resonators too");
    } else if(map.combTranspose && !follows) {
        std::string mono;
        const int tn = (int)mod.targets().size();
        for(int k = 0; k < mod.lfoCount; ++k)
            if(size_t(k * tn + int(TTranspose)) < mod.matrix.size() && std::abs(mod.matrix[k * tn + int(TTranspose)]) > 1e-4f)
                mono += (mono.empty() ? "" : ", ") + mod.sourceName(k) + " to Transpose";
        if(!mono.empty()) ImGui::TextDisabled("Also moving this map: %s (Transpose target: resonators too)", mono.c_str());
    }
    ImGui::PopID();
}

// Harmony: a row of step cards. Each card: its number, its chord's name, a small keyboard of its notes, its root and
// inversion; "..." holds the rarer options (its table, the oscillators' own root: PolyComb 6 presets). The card of the
// step that plays fills with a pink bar (an estimate from the synth's start and the tempo); a click holds that step to be
// heard (\pseq slot 3), another click lets the steps run. "+" adds a step. The header: the step length, who follows.
// One clock: the oscillators' redraw clock moves with the step length while the two are equal (56 presets keep their own:
// then both are shown).
inline void scPolycombBetaBox::drawHarmonySteps(float w) {
    const float z = scBoxLayout::zoom();
    const ImU32 blue = IM_COL32(120, 200, 255, 255), pink = IM_COL32(255, 143, 168, 255);
    const pcbPitch::Map& map = drawnPitchMap();
    const int steps = std::clamp(map.steps, 1, pcbPitch::MAX_STEPS);
    const bool osc = map.set[0].follows, comb = map.set[1].follows;
    const bool on = steps > 1 && (osc || comb);
    const bool sameClock = map.stepBeats == map.redrawBeats;
    auto* dl = ImGui::GetWindowDrawList();
    ImGui::PushID("harmony");
    ImGui::Spacing();
    const ImVec2 top = ImGui::GetCursorScreenPos();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    ImGui::SetCursorScreenPos(ImVec2(top.x + 12 * z, top.y + 10 * z));
    ImGui::BeginGroup();
    // the header
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImColor(blue), "Harmony");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("A harmonic sequencer: every step length the maps that follow move to the next step's scale or chord.\nStep 1 is each map's own scale.");
    ImGui::SameLine(0, 14 * z);
    ui.labelW = 62;
    {
        const float before = map.stepBeats;
        ImGui::BeginGroup(); mapControl("Pitch_Step_Beats", "Each step", 190 * z, "%.2f beats", true); ImGui::EndGroup();
        const float after = mapValue("Pitch_Step_Beats");
        if(after != before && sameClock && !ownRedrawClock) setMapValue("Pitch_Redraw_Beats", after);   // (one clock)
    }
    ImGui::SameLine(0, 14 * z); mapControl("Osc_Map_Follows", "oscillators follow");
    ImGui::SameLine(0, 10 * z); mapControl("Comb_Map_Follows", "resonators follow");
    ImGui::SameLine(0, 14 * z);
    if(!sameClock || ownRedrawClock) {
        ImGui::BeginGroup(); mapControl("Pitch_Redraw_Beats", "Redraws", 190 * z, "%.2f beats", true); ImGui::EndGroup();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("The oscillators' own clock: their steps and their random draws (this sound keeps it apart from the step length)");
        if(sameClock) { ImGui::SameLine(); if(ImGui::SmallButton("one clock")) ownRedrawClock = false; }
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("random draws on the step change");
        ImGui::SameLine();
        if(ImGui::SmallButton("own redraw clock")) ownRedrawClock = true;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Give the oscillators' random draws (and their steps) a clock of their own");
    }
    // which step plays, and how far (the resonators' clock when they follow, else the oscillators')
    int playing = -1; float progress = 0.0f;
    if(auditionStep > 0) { playing = std::min(auditionStep, steps) - 1; progress = 1.0f; }
    else if(on && clockStart >= 0.0f) {
        const float tempo = tempoSync.get() ? bpm : scValue("bpm");
        const float beats = (ofGetElapsedTimef() - clockStart) * tempo / 60.0f;
        const float B = std::max(0.04f, comb ? map.stepBeats : map.redrawBeats);
        const float k = beats / B;
        playing = int(std::fmod(std::floor(k), float(steps))); progress = k - std::floor(k);
    }
    // the cards
    const float gap = 10 * z, plusW = 64 * z;
    const float cardW = std::clamp((w - 24 * z - plusW - gap * steps) / float(std::max(steps, 4)), 120 * z, 230 * z);
    const float lh = ImGui::GetTextLineHeight(), big = ImGui::GetFontSize() * 1.6f;
    const float cardH = 10 * z + lh + 4 * z + big + 6 * z + 26 * z + 6 * z + ImGui::GetFrameHeight() + 10 * z;
    const auto& lib = pitchLibrary();
    for(int k = 1; k <= steps; ++k) {
        const std::string P = "Pitch_Step_" + ofToString(k) + "_";
        // step 1: each map's own scale; its root and inversion on the card are the map that leads the steps
        const bool lead = !(osc && !comb);   // (the resonators, unless only the oscillators follow)
        const std::string mp = lead ? "Comb_Map_" : "Osc_Map_";
        const pcbPitch::Table table = k == 1 ? map.set[lead ? 1 : 0].table : map.step[k - 1].table;
        const float root = k == 1 ? map.set[lead ? 1 : 0].root : map.step[k - 1].root;
        const float inversion = k == 1 ? map.set[lead ? 1 : 0].inversion : map.step[k - 1].inversion;
        const std::string rootKey = k == 1 ? mp + "Root" : P + "Root", invKey = k == 1 ? mp + "Inversion" : P + "Inversion";
        std::string name = tableLabel(k == 1 ? mp : P);
        for(const char* cut : {"Chord: ", "Scale: "}) if(name.rfind(cut, 0) == 0) name = name.substr(std::strlen(cut));
        const std::vector<float> notes = table.dynamic() ? table.notes() : (table.row < (int)lib.rows.size() ? lib.rows[table.row] : std::vector<float>{0});
        if(k > 1) ImGui::SameLine(0, gap);
        ImGui::PushID(k);
        ImGui::BeginGroup();
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + cardW, a.y + cardH);
        const bool isPlaying = k - 1 == playing;
        dl->ChannelsSetCurrent(0);
        dl->AddRectFilled(a, b, isPlaying ? IM_COL32(31, 91, 126, 255) : k == 1 ? IM_COL32(29, 58, 77, 255) : IM_COL32(36, 57, 74, 255), 9 * z);
        dl->AddRect(a, b, isPlaying ? pink : IM_COL32(36, 57, 74, 255), 9 * z, 0, 2 * z);
        if(isPlaying) dl->AddRectFilled(ImVec2(a.x + 2 * z, b.y - 5 * z), ImVec2(a.x + 2 * z + (cardW - 4 * z) * std::clamp(progress, 0.0f, 1.0f), b.y - 2 * z), pink);
        dl->ChannelsSetCurrent(1);
        // the number and "..."
        const std::string number = k == 1 ? "Step 1 . home" : "Step " + ofToString(k);
        dl->AddText(ImVec2(a.x + 10 * z, a.y + 8 * z), IM_COL32(169, 214, 242, 255), number.c_str());
        ImGui::SetCursorScreenPos(ImVec2(b.x - 30 * z, a.y + 5 * z));
        if(ImGui::SmallButton("...")) ImGui::OpenPopup("##stepmore");
        if(ImGui::BeginPopup("##stepmore")) {
            ui.labelW = 92;
            const float pw = 260 * z;
            if(k == 1) {
                ImGui::TextDisabled("Step 1 is each map's own scale (the map cards)");
                mapControl("Osc_Map_Root", "Osc root", pw, "%+.0f st"); mapControl("Comb_Map_Root", "Res root", pw, "%+.0f st");
                mapControl("Osc_Map_Inversion", "Osc inversion", pw, "%+.0f deg"); mapControl("Comb_Map_Inversion", "Res inversion", pw, "%+.0f deg");
            } else {
                tableCombo(P, "Chord", pw);
                ui.labelW = 92;
                mapControl(P + "Osc_Root", "Osc root", pw, "%+.0f st");
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Semitones the oscillators add to this step's root (PolyComb 6's presets)");
                if(k == steps && ImGui::Button("Remove this step")) { setMapValue("Pitch_Steps", float(steps - 1)); if(auditionStep >= k) { auditionStep = 0; sendAll(); } }
            }
            ImGui::EndPopup();
        }
        // the chord's name and its notes (the clickable part: hold this step to hear it)
        const float y0 = a.y + 10 * z + lh + 4 * z;
        dl->AddText(ImGui::GetFont(), big, ImVec2(a.x + 10 * z, y0), IM_COL32(242, 249, 255, 255), name.c_str());
        const float ky = y0 + big + 6 * z, kw = (cardW - 20 * z) / 12.0f;
        std::array<bool, 12> lit{};
        for(float n : notes) lit[((int(std::lround(n + root)) % 12) + 12) % 12] = true;
        for(int pc = 0; pc < 12; ++pc) {
            const bool black = scPitchMapView::blackKey(pc);
            dl->AddRectFilled(ImVec2(a.x + 10 * z + pc * kw + 0.5f, ky), ImVec2(a.x + 10 * z + (pc + 1) * kw - 0.5f, ky + 26 * z),
                              lit[pc] ? blue : black ? IM_COL32(17, 20, 26, 255) : IM_COL32(58, 64, 76, 255), 2 * z);
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x + 6 * z, y0));
        if(ImGui::InvisibleButton("##play", ImVec2(cardW - 12 * z, ky + 26 * z - y0))) { auditionStep = auditionStep == k ? 0 : k; sendAll(); }
        if(ImGui::IsItemHovered()) {
            std::string list;
            for(float n : notes) list += (list.empty() ? "" : " ") + ofToString(n);
            ImGui::SetTooltip("%s\nNotes: %s, root %+.0f\nClick: hold this step to hear it; click again to let the steps run", name.c_str(), list.c_str(), root);
        }
        // root and inversion
        ImGui::SetCursorScreenPos(ImVec2(a.x + 10 * z, ky + 26 * z + 6 * z));
        {
            float r = root;
            ImGui::SetNextItemWidth(78 * z);
            if(ImGui::DragFloat("##root", &r, 0.1f, -12.0f, 12.0f, "root %+.0f")) setMapValue(rootKey, std::round(r));
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("Semitones added on this step (drag)");
            if(ui.menu) ui.menu(rootKey);
            ImGui::SameLine(0, 6 * z);
            if(ImGui::ArrowButton("##invdown", ImGuiDir_Down)) setMapValue(invKey, std::max(-12.0f, inversion - 1.0f));
            ImGui::SameLine(0, 2 * z);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%+.0f", inversion);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Inversion: scale degrees added on this step");
            ImGui::SameLine(0, 2 * z);
            if(ImGui::ArrowButton("##invup", ImGuiDir_Up)) setMapValue(invKey, std::min(12.0f, inversion + 1.0f));
        }
        ImGui::SetCursorScreenPos(a);
        ImGui::Dummy(ImVec2(cardW, cardH));
        ImGui::EndGroup();
        ImGui::PopID();
    }
    // "+": one more step (the maps follow from the second step on)
    if(steps < pcbPitch::MAX_STEPS) {
        ImGui::SameLine(0, gap);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        if(ImGui::InvisibleButton("##addstep", ImVec2(plusW, cardH))) {
            if(steps == 1 && !osc && !comb) { setMapValue("Osc_Map_Follows", 1.0f); setMapValue("Comb_Map_Follows", 1.0f); }
            setMapValue("Pitch_Steps", float(steps + 1));
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Add a step");
        const ImU32 dash = IM_COL32(74, 81, 96, 255);
        for(float x = a.x; x < a.x + plusW; x += 8 * z) { dl->AddLine(ImVec2(x, a.y), ImVec2(std::min(x + 4 * z, a.x + plusW), a.y), dash, 2 * z); dl->AddLine(ImVec2(x, a.y + cardH), ImVec2(std::min(x + 4 * z, a.x + plusW), a.y + cardH), dash, 2 * z); }
        for(float y = a.y; y < a.y + cardH; y += 8 * z) { dl->AddLine(ImVec2(a.x, y), ImVec2(a.x, std::min(y + 4 * z, a.y + cardH)), dash, 2 * z); dl->AddLine(ImVec2(a.x + plusW, y), ImVec2(a.x + plusW, std::min(y + 4 * z, a.y + cardH)), dash, 2 * z); }
        dl->AddText(ImGui::GetFont(), big, ImVec2(a.x + plusW * 0.5f - big * 0.3f, a.y + cardH * 0.5f - big * 0.5f), IM_COL32(154, 161, 176, 255), "+");
    }
    ImGui::TextDisabled("%s", !on ? (steps > 1 ? "No map follows the steps: tick a follow chip above" : "One step: the maps stay on their own scale. \"+\" adds a step")
                                  : "The pink bar fills while a step plays . click a step to hold it and hear it . \"...\" holds the rarer options");
    ImGui::EndGroup();
    // the panel behind
    const ImVec2 end = ImGui::GetItemRectMax();
    dl->ChannelsSetCurrent(0);
    dl->AddRectFilled(top, ImVec2(top.x + w, end.y + 10 * z), IM_COL32(31, 35, 42, 255), 8 * z);
    dl->ChannelsMerge();
    ImGui::SetCursorScreenPos(ImVec2(top.x, end.y + 12 * z));
    ImGui::Dummy(ImVec2(w, 0));
    ImGui::PopID();
}

// ── Legacy: what the layout does not place ───────────────────────────────────

// ── Character: the older ensembles' stages (PolyComb 1.7 / 6 / 7) as chips ──────────────────────────────────
// A sound that uses one shows its chip: its name, ONE amount, "..." (the stage's other settings, kept and heard) and x
// (off: the stage's controls back to their defaults). "+ character" adds one at the ensemble's typical setting.
// "All legacy controls" opens the full list (what the Legacy tab held), so nothing an older preset uses is out of reach.
inline void scPolycombBetaBox::drawCharacter(float w) {
    const float z = scBoxLayout::zoom();
    struct Chip { const char* name; const char* amount; float typical; std::vector<const char*> details; const char* tip; };
    static const std::vector<Chip> chips = {
        {"Ring mod", "Ring_Mod", 0.5f, {"Ring_Mod_Ratio", "Ring_Mod_Shape", "Ring_Mod_Detune"}, "The source times a sine (PolyComb 1.7)"},
        {"Sub", "Sub_Level", 0.5f, {"Sub_Law", "Sub_Octave", "Sub_Semitones", "Sub_Release", "Sub_Transpose", "Sub_Attack", "Sub_Decay", "Sub_Sustain",
                                    "Sub_Env_Release", "Sub_Attack_Curve", "Sub_Decay_Curve", "Sub_Release_Curve", "Sub_Vel_Sens"}, "A sine under the voices (1.7's level follower, or PolycombBox's Sub)"},
        {"Delta", "Delta_Gain", 1.0f, {"Delta_LFO_1", "Delta_LFO_2", "Delta_Time", "Delta_Power", "Delta_Low_Pass", "Post_Cutoff_Delta", "Osc_Pitch_Delta", "Comb_Pitch_Delta"},
         "A modulation source: how much two LFOs moved (route Delta in the Modulation tab)"},
        {"1.7 vibrato", "Osc_Sine_Vibrato", 0.1f, {"Osc_Sine_Vibrato_Rate"}, "The oscillators' own sine vibrato, one for all voices (PolyComb 1.7)"},
        {"1.7 comb", nullptr, 0.0f, {"Comb_Post_Saturator", "Comb_Extra_Samples", "Comb_Loop_DC_Block"}, "The older comb loops' details: saturator after the mix, extra loop samples, DC block"},
        {"Output gain", "Output_Gain", 0.0f, {}, "dB after everything (older presets' level matching)"},
    };
    auto changed = [this](const char* key) { auto* c = soundControl(key); return c && std::abs(c->value() - c->def) > 1e-6f; };
    auto active = [&](const Chip& c) {
        if(c.amount && changed(c.amount)) return true;
        if(!c.amount) for(const char* k : c.details) if(changed(k)) return true;
        return false;
    };
    auto setValue = [this](const char* key, float v) {
        auto* c = soundControl(key); if(!c) return;
        if(c->discrete) c->i = int(std::lround(v)); else c->f = v;
    };
    auto reset = [&](const Chip& c) {
        if(c.amount) if(auto* a = soundControl(c.amount)) setValue(c.amount, a->def);
        for(const char* k : c.details) if(auto* d = soundControl(k)) setValue(k, d->def);
    };
    ImGui::Spacing(); ImGui::Spacing();
    ui.sectionHeader("Character", w, nullptr, IM_COL32(190, 170, 220, 255));
    ImGui::PushID("character");
    const float right = ImGui::GetCursorPosX() + w;
    bool first = true, any = false;
    for(const auto& c : chips) {
        if(!active(c)) continue;
        any = true;
        const float cw = 300 * z;
        if(!first && ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 10 * z + cw <= right) ImGui::SameLine(0, 10 * z);
        first = false;
        ImGui::PushID(c.name);
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImColor(IM_COL32(200, 185, 230, 255)), "%s", c.name);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", c.tip);
        ImGui::SameLine(80 * z);
        if(c.amount) if(auto* a = soundControl(c.amount)) {
            ui.labelW = 0;
            ImGui::BeginGroup();
            if(a->discrete) ui.combo(a->i, "", 150 * z); else ui.slider(a->f, "", 150 * z, a->fmt.c_str(), a->log);
            ImGui::EndGroup();
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s\n%s", a->label.c_str(), a->help.c_str());
        }
        if(!c.amount) { ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("(on)"); }
        if(!c.details.empty()) {
            ImGui::SameLine(0, 4 * z);
            if(ImGui::Button("...")) ImGui::OpenPopup("##details");
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Its other settings");
            if(ImGui::BeginPopup("##details")) {
                ui.labelW = 110;
                ImGui::TextDisabled("%s", c.tip);
                for(const char* k : c.details) if(auto* d = soundControl(k)) if(engineKeyShown(k)) drawControl(*d, 300 * z);
                if(std::string(c.name) == "Delta") {
                    ImGui::BeginGroup(); ui.sliderInt(deltaA, "Delta LFO A", 300 * z); ImGui::EndGroup();
                    ImGui::BeginGroup(); ui.sliderInt(deltaB, "Delta LFO B", 300 * z); ImGui::EndGroup();
                }
                ImGui::EndPopup();
            }
        }
        ImGui::SameLine(0, 4 * z);
        if(ImGui::Button("x")) reset(c);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Switch it off (its settings back to their defaults)");
        ImGui::EndGroup();
        ImGui::PopID();
    }
    if(!any) { ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("None: the ensemble's voice as it is."); }
    // add one / every legacy control
    if(ImGui::Button("+ character")) ImGui::OpenPopup("##add");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Add a stage of the older ensembles");
    if(ImGui::BeginPopup("##add")) {
        for(const auto& c : chips) {
            if(active(c) || !c.amount || c.typical == 0.0f) continue;
            if(ImGui::Selectable(c.name)) setValue(c.amount, c.typical);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", c.tip);
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 10 * z);
    if(ImGui::Button("All legacy controls")) ImGui::OpenPopup("##legacy");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Every control only the older ensembles' presets use (PolyComb 1.7, 6 and 7)");
    ImGui::SetNextWindowSizeConstraints(ImVec2(600 * z, 200 * z), ImVec2(1200 * z, 700 * z));
    if(ImGui::BeginPopup("##legacy")) { drawLegacyTab(std::max(600 * z, std::min(w, 1100 * z))); ImGui::EndPopup(); }
    ImGui::PopID();
    ui.labelW = 70;
}

inline void scPolycombBetaBox::drawLegacyTab(float w) {
    const float z = scBoxLayout::zoom();
    static std::set<std::string> placed;
    if(placed.empty())
        for(int tab = 0; tab < 3; ++tab) for(const auto& column : layoutOf(tab)) for(const auto& section : column)
            for(const char* key : section.keys) placed.insert(key);
    auto family = [](const SoundControl& c) -> std::string {
        if(c.group != "Legacy") return c.group;
        const std::string k = c.key();
        auto has = [&](const char* part){ return k.find(part) != std::string::npos; };
        if(has("Delta")) return "Delta (a modulation source: how much two LFOs moved)";
        if(has("Seq") || has("Slots") || has("Scale") || has("Map_Repeat") || has("Index_Law")) return "Sequencer (PolyComb 1.7 .. 7)";
        if(has("Ring_Mod")) return "Ring modulation";
        if(has("Sub_")) return "Sub oscillator";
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
    {   // Delta: a modulation source (route "Delta" in the matrix); which two LFOs it reads
        ui.labelW = 96;
        ImGui::BeginGroup(); ui.sliderInt(deltaA, "Delta LFO A", 200 * z); ImGui::EndGroup();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Delta (a source in the matrix) follows this LFO x Delta LFO 1 (0: none)");
        ImGui::SameLine(0, 12 * z);
        ImGui::BeginGroup(); ui.sliderInt(deltaB, "Delta LFO B", 200 * z); ImGui::EndGroup();
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("... plus this LFO x Delta LFO 2 (0: none)");
        ImGui::Spacing();
    }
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
        for(auto* c : members[names[s]]) if(engineKeyShown(c->key())) drawControl(*c, cw);   // (the Sub's law: its own controls)
    }
    ImGui::EndGroup();
    ui.labelW = 70;
}
