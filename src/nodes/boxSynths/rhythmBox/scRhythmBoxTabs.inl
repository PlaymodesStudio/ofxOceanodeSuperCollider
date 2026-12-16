//
//  scRhythmBoxTabs.inl
//  ofxOceanodeSuperCollider
//
//  scRhythmBox: the track card's tabs, one function each, called by drawTrack
//  with the card's context (TrackView). Each body is the tab's block as it
//  was in drawTrack, in its own scope. Part of scRhythmBox.cpp, included at
//  its end (one translation unit). Not compiled on its own.
//

// VOL / PROB / PAN: the per-step value rows
void scRhythmBox::drawStepParamTabs(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    int spb = v.spb;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4 playheadCol = v.playheadCol;
    const BeatColors* beatPalette = v.beatPalette;
    {
        struct SliderCfg { std::vector<float>* vec; float mn, mx, def; bool bipolar; };
        td.stepVol  .resize(ns, 1.0f);
        td.stepProb .resize(ns, 1.0f);
        td.stepPan  .resize(ns, 0.0f);

        SliderCfg cfgs[3] = {
            { &td.stepVol,  0.0f, 1.0f, 1.0f, false },
            { &td.stepProb, 0.0f, 1.0f, 1.0f, false },
            { &td.stepPan, -1.0f, 1.0f, 0.0f, true  },
        };
        auto& cfg = cfgs[td.activeTab];

        // ── Global control row (VOL tab = euclidean accents, PROB tab = track prob) ──
        if(td.activeTab == 0) {
            ImGui::Spacing();
            // ── Euclidean Accents ────────────────────────────────────────────
            ImGui::SameLine(0, 16);
            ImGui::TextUnformatted("Accents:");
            ImGui::SameLine(0, 4); ImGui::TextUnformatted("Steps:");
            ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(40.0f);
            if(windowControl(trackControlKey(ti, "accentSteps"), [&](){ return ImGui::DragInt("##as", &tc.accentSteps, 0.2f, 1, MAX_STEPS); }))
                tc.accentSteps = ofClamp(tc.accentSteps, 1, MAX_STEPS);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Pattern length. Cut or repeated to fill sequence steps.");
            ImGui::SameLine(0, 8); ImGui::TextUnformatted("Offset:");
            ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(40.0f);
            if(windowControl(trackControlKey(ti, "accentOffset"), [&](){ return ImGui::DragInt("##ao", &tc.accentOffset, 0.2f, 0, std::max(tc.accentSteps - 1, 0)); }))
                tc.accentOffset = ofClamp(tc.accentOffset, 0, std::max(tc.accentSteps - 1, 0));
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Rotation offset applied to the accent pattern before filling.");
            ImGui::SameLine(0, 8); ImGui::TextUnformatted("Accents:");
            ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(40.0f);
            if(windowControl(trackControlKey(ti, "accentPulses"), [&](){ return ImGui::DragInt("##ak", &tc.accentPulses, 0.2f, 0, std::max(tc.accentSteps, 1)); }))
                tc.accentPulses = ofClamp(tc.accentPulses, 0, std::max(tc.accentSteps, 1));
            ImGui::SameLine(0, 8); ImGui::TextUnformatted("Hi:");
            ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(50.0f);
            windowControl(trackControlKey(ti, "accentHi"), [&](){ return ImGui::DragFloat("##ahi", &tc.accentHi, 0.01f, 0.0f, 1.0f, "%.2f"); });
            ImGui::SameLine(0, 8); ImGui::TextUnformatted("Lo:");
            ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(50.0f);
            windowControl(trackControlKey(ti, "accentLo"), [&](){ return ImGui::DragFloat("##alo", &tc.accentLo, 0.01f, 0.0f, 1.0f, "%.2f"); });
            ImGui::SameLine(0, 8); ImGui::TextUnformatted("BeatVar:");
            ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(50.0f);
            windowControl(trackControlKey(ti, "accentBeatVar"), [&](){ return ImGui::DragFloat("##abv", &tc.accentBeatVar, 0.005f, 0.0f, 0.3f, "%.3f"); });
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("+BeatVar on downbeat, -BeatVar on last subdivision.");
            ImGui::SameLine(0, 8);
            if(ImGui::SmallButton("Fill Accents")) {
                int patLen = std::max(tc.accentSteps, 1);
                auto accented = euclideanRhythm(tc.accentPulses, patLen);
                td.stepVol.resize(ns, 1.0f);
                int spb = std::max(tc.stepsPerBeat, 1);
                for(int si = 0; si < ns; si++) {
                    int pi = ((si - tc.accentOffset) % patLen + patLen) % patLen;
                    float base = accented[pi] ? tc.accentHi : tc.accentLo;
                    float posInBeat = (float)(si % spb);
                    float beatMod = (spb > 1) ? tc.accentBeatVar * (1.0f - 2.0f * posInBeat / (float)(spb - 1)) : 0.0f;
                    td.stepVol[si] = ofClamp(base + beatMod, 0.0f, 1.0f);
                }
                sendStepDataToAll(ti);
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Fill VOL sliders with euclidean accent pattern + beat gradient.");
        }
        if(td.activeTab == 1) {
            // General probability slider moved to header next to seqProb
            ImGui::Spacing();
        }
        if(td.activeTab == 2) {
            ImGui::Spacing();
            ImGui::TextUnformatted("Global Pan:");
            ImGui::SameLine(0, 4);
            ImGui::SetNextItemWidth(140.0f);
            float gpo = tc.globalPanOffset;
            if(windowControl(trackControlKey(ti, "globalPanOffset"), [&](){ return ImGui::SliderFloat("##gpanoffset", &gpo, -1.0f, 1.0f, "%.2f"); })) {
                tc.globalPanOffset = gpo;
                auto v = globalPanOffsetP.get(); v.resize(numTracks, 0.0f);
                v[ti] = gpo; globalPanOffsetP.set(v);
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Global pan offset (-1..1)\nAdded to per-step pan, clipped to -1..1.");
        }
        if(td.activeTab == 3) {
            // FLT tab: show both Global Cut and Global Res
            ImGui::Spacing();
            ImGui::TextUnformatted("Global Cut:");
            ImGui::SameLine(0, 4);
            ImGui::SetNextItemWidth(140.0f);
            float gco = tc.globalCut;
            if(windowControl(trackControlKey(ti, "globalCut"), [&](){ return ImGui::SliderFloat("##gcutoffset", &gco, -1.0f, 1.0f, "%.2f"); })) {
                tc.globalCut = gco;
                auto v = globalCutP.get(); v.resize(numTracks, 0.0f);
                v[ti] = gco; globalCutP.set(v);
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Global cut offset (-1..1)\nAdded to per-step cut, clipped to -1..1.\n-1..0 = LP region, 0..1 = HP region.");
            
            ImGui::SameLine(0, 20);
            ImGui::TextUnformatted("Global Res:");
            ImGui::SameLine(0, 4);
            ImGui::SetNextItemWidth(140.0f);
            float gro = tc.globalRes;
            if(windowControl(trackControlKey(ti, "globalRes"), [&](){ return ImGui::SliderFloat("##gresoffset", &gro, 0.0f, 1.0f, "%.2f"); })) {
                tc.globalRes = gro;
                auto v = globalResP.get(); v.resize(numTracks, 0.0f);
                v[ti] = gro; globalResP.set(v);
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Global resonance offset (0..1)\nAdded to per-step resonance, clipped to 0..1.");
        }

        bool sliderChanged = false;
        ImGui::Spacing();

        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);
            int pai = ((si - td.shift) % ns + ns) % ns;
            float& val = (*cfg.vec)[pai];

            ImVec2 pos = ImGui::GetCursorScreenPos();
            std::string sid = "##sl" + std::to_string(si);
            ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, PARAM_H));
            stepMenu(ti, td.activeTab == 0 ? "stepVol" : td.activeTab == 1 ? "stepProb" : "stepPan", pai);

            // Click+drag to set value — paints any column the mouse X overlaps.
            // sliderPaintTrack ensures only the track that owns the gesture is painted.
            bool mouseDown = ImGui::IsMouseDown(0);
            if(ImGui::IsItemActive() && sliderPaintTrack == -1)
                sliderPaintTrack = ti;
            if(sliderPaintTrack == ti && mouseDown) {
                float mouseX = ImGui::GetIO().MousePos.x;
                float mouseY = ImGui::GetIO().MousePos.y;
                if(mouseX >= pos.x && mouseX < pos.x + sw) {
                    float t = 1.0f - ofClamp((mouseY - pos.y) / PARAM_H, 0.0f, 1.0f);
                    val = cfg.mn + t * (cfg.mx - cfg.mn);
                    sliderChanged = true;
                }
            }


            // ── Probability Group Color Logic (PROB tab only) ─────────────────────
            ImVec4 bgCol4, barCol4;
            int slBeatGroup = (si / tc.stepsPerBeat) % 2;
            bool slIsPlayhead = (si == visualPlayhead);
            
            if(td.activeTab == 1) { // PROB tab - use group colors
                // Ensure stepProbGroup is properly sized
                td.stepProbGroup.resize(ns, 0);
                int groupVal = (pai < (int)td.stepProbGroup.size()) ? td.stepProbGroup[pai] : 0;
                
                // Group color palette (different hues for each group)
                static constexpr ImVec4 groupColors[10] = {
                    {0.27f, 0.53f, 0.95f, 1.f},  // Blue (individual)
                    {0.95f, 0.28f, 0.30f, 1.f},  // Red (group 1)
                    {0.28f, 0.82f, 0.48f, 1.f},  // Green (group 2)
                    {0.95f, 0.60f, 0.18f, 1.f},  // Orange (group 3)
                    {0.72f, 0.38f, 0.92f, 1.f},  // Purple (group 4)
                    {0.20f, 0.84f, 0.90f, 1.f},  // Cyan (group 5)
                    {0.94f, 0.88f, 0.20f, 1.f},  // Yellow (group 6)
                    {0.80f, 0.32f, 0.70f, 1.f},  // Magenta (group 7)
                    {0.45f, 0.75f, 0.35f, 1.f},  // Lime (group 8)
                    {0.85f, 0.45f, 0.65f, 1.f},  // Pink (group 9)
                };
                
                // Determine if this step is a group leader
                bool isGroupLeader = true;
                if(groupVal > 0) {
                    for(int j = 0; j < ns; j++) {
                        int paj = ((j - td.shift) % ns + ns) % ns;
                        if(paj < (int)td.stepProbGroup.size() &&
                           td.stepProbGroup[paj] == groupVal && j < si) {
                            isGroupLeader = false;
                            break;
                        }
                    }
                }
                
                // Select base color for this group
                ImVec4 baseColor = groupColors[groupVal % 10];
                
                if(slIsPlayhead) {
                    bgCol4 = playheadCol;
                    barCol4 = {1.0f, 1.0f, 1.0f, 1.0f};
                } else if(isGroupLeader || groupVal == 0) {
                    // Group leader or individual: full saturation
                    bgCol4 = {baseColor.x * 0.15f, baseColor.y * 0.15f, baseColor.z * 0.15f, 1.0f};
                    barCol4 = baseColor;
                } else {
                    // Group member: desaturated version
                    float desatFactor = 0.3f;
                    ImVec4 desaturated = {
                        baseColor.x * desatFactor + 0.4f * (1.0f - desatFactor),
                        baseColor.y * desatFactor + 0.4f * (1.0f - desatFactor),
                        baseColor.z * desatFactor + 0.4f * (1.0f - desatFactor),
                        1.0f
                    };
                    bgCol4 = {desaturated.x * 0.15f, desaturated.y * 0.15f, desaturated.z * 0.15f, 1.0f};
                    barCol4 = desaturated;
                }
            } else {
                // Other tabs: use original beat-group colors
                bgCol4 = slIsPlayhead ? playheadCol : beatPalette[slBeatGroup].off;
                barCol4 = slIsPlayhead ? ImVec4{1.0f, 1.0f, 1.0f, 1.0f} : beatPalette[slBeatGroup].on;
            }
            
            ImU32 bgCol = ImGui::ColorConvertFloat4ToU32(bgCol4);
            ImVec2 bmax = ImVec2(pos.x + sw, pos.y + PARAM_H);
            dl->AddRectFilled(pos, bmax, bgCol, STEP_ROUND);
            
            // White top bar on playhead column (same as step buttons)
            if(slIsPlayhead)
                dl->AddRectFilled(pos, ImVec2(bmax.x, pos.y + 3.0f),
                                  IM_COL32(255, 255, 255, 220), STEP_ROUND);

            // Draw bar (no outline)
            float t = (val - cfg.mn) / (cfg.mx - cfg.mn);
            ImU32 barCol = ImGui::ColorConvertFloat4ToU32(barCol4);
            if(cfg.bipolar) {
                float midY  = pos.y + PARAM_H * 0.5f;
                float valY  = pos.y + PARAM_H * (1.0f - t);
                float top   = std::min(valY, midY);
                float bot   = std::max(valY, midY);
                if(bot > top + 0.5f)
                    dl->AddRectFilled(ImVec2(pos.x + 1, top),
                                      ImVec2(pos.x + sw - 1, bot), barCol);
                // Center line
                dl->AddLine(ImVec2(pos.x, midY), ImVec2(pos.x + sw, midY),
                            IM_COL32(100, 100, 100, 120));
            } else {
                float barH = PARAM_H * t;
                if(barH > 0.5f) {
                    // Check if we need to modify bar transparency for group visualization
                    ImU32 finalBarCol = barCol;
                    if(td.activeTab == 1 && cfg.vec == &td.stepProb) { // Only for probability sliders
                        td.stepProbGroup.resize(ns, 0);
                        int groupVal = (pai < (int)td.stepProbGroup.size()) ? td.stepProbGroup[pai] : 0;
                        if(groupVal > 0) {
                            // This step is in a group - make the individual bar semi-transparent
                            ImVec4 transparentColor = barCol4;
                            transparentColor.w = 0.7f; // 70% opacity for individual step probability
                            finalBarCol = ImGui::ColorConvertFloat4ToU32(transparentColor);
                        }
                    }
                    
                    dl->AddRectFilled(
                        ImVec2(pos.x + 1, pos.y + PARAM_H - barH),
                        ImVec2(pos.x + sw - 1, pos.y + PARAM_H),
                        finalBarCol);
                }
                
                // ── Dual Probability Visualization (PROB tab only) ──────────────────
                if(td.activeTab == 1 && cfg.vec == &td.stepProb) { // Only for probability sliders
                    td.stepProbGroup.resize(ns, 0);
                    int groupVal = (pai < (int)td.stepProbGroup.size()) ? td.stepProbGroup[pai] : 0;
                    
                    if(groupVal > 0) {
                        // Find the group leader (first step in this group) and get its probability
                        float groupProb = val; // Default to current step's probability
                        int groupLeaderIdx = -1;
                        
                        // Find the first step in the sequence that has this group value
                        for(int j = 0; j < ns; j++) {
                            int paj = ((j - td.shift) % ns + ns) % ns;
                            if(paj < (int)td.stepProbGroup.size() &&
                               td.stepProbGroup[paj] == groupVal) {
                                groupLeaderIdx = j;
                                if(paj < (int)td.stepProb.size()) {
                                    groupProb = td.stepProb[paj];
                                }
                                break;
                            }
                        }
                        
                        // Draw group probability as background for ALL group members
                        if(groupLeaderIdx >= 0) {
                            float groupT = (groupProb - cfg.mn) / (cfg.mx - cfg.mn);
                            float groupBarH = PARAM_H * groupT;
                            
                            // Draw the group probability as background with lower opacity
                            if(groupBarH > 0.5f) {
                                ImVec4 groupColor = barCol4;
                                groupColor.w = 0.4f; // 40% transparency for group probability background
                                ImU32 groupBarCol = ImGui::ColorConvertFloat4ToU32(groupColor);
                                
                                dl->AddRectFilled(
                                    ImVec2(pos.x + 1, pos.y + PARAM_H - groupBarH),
                                    ImVec2(pos.x + sw - 1, pos.y + PARAM_H),
                                    groupBarCol);
                            }
                        }
                    }
                }
           }
       }

       // ── Probability Groups (PROB tab only) ──────────────────────────────────
       if(td.activeTab == 1) {
           ImGui::Spacing();
           ImGui::TextDisabled("Probability Groups (0=individual, >0=group):");
           ImGui::Spacing();
           
           // Ensure stepProbGroup is properly sized
           td.stepProbGroup.resize(ns, 0);
           
           bool groupChanged = false;
           const float groupCellH = ImGui::GetFrameHeight() + 16.0f;
           const float groupInputPadX = 2.0f;
           const ImVec2 groupRowStart = ImGui::GetCursorScreenPos();
           static constexpr ImVec4 groupInputColors[10] = {
               {0.27f, 0.53f, 0.95f, 1.f},
               {0.95f, 0.28f, 0.30f, 1.f},
               {0.28f, 0.82f, 0.48f, 1.f},
               {0.95f, 0.60f, 0.18f, 1.f},
               {0.72f, 0.38f, 0.92f, 1.f},
               {0.20f, 0.84f, 0.90f, 1.f},
               {0.94f, 0.88f, 0.20f, 1.f},
               {0.80f, 0.32f, 0.70f, 1.f},
               {0.45f, 0.75f, 0.35f, 1.f},
               {0.85f, 0.45f, 0.65f, 1.f},
           };
           for(int si = 0; si < ns; si++) {
               int pai = ((si - td.shift) % ns + ns) % ns;
               int& groupVal = td.stepProbGroup[pai];
               ImVec2 pos(groupRowStart.x + si * (sw + STEP_GAP), groupRowStart.y);
               ImVec2 bmax(pos.x + sw, pos.y + groupCellH);
               
               // Determine if this step should be greyed out
               bool isGreyedOut = false;
               if(groupVal > 0) {
                   // Check if this is the first occurrence of this group
                   bool isFirstInGroup = true;
                   for(int j = 0; j < ns; j++) {
                       int paj = ((j - td.shift) % ns + ns) % ns;
                       if(td.stepProbGroup[paj] == groupVal && j < si) {
                           isFirstInGroup = false;
                           break;
                       }
                   }
                   isGreyedOut = !isFirstInGroup;
               }

               ImVec4 baseColor = groupInputColors[groupVal % 10];
               ImVec4 cellColor = groupVal == 0
                   ? beatPalette[(si / tc.stepsPerBeat) % 2].off
                   : ImVec4(baseColor.x * 0.18f, baseColor.y * 0.18f, baseColor.z * 0.18f, 1.0f);
               ImVec4 frameColor = groupVal == 0
                   ? ImVec4(0.10f, 0.11f, 0.13f, 1.0f)
                   : ImVec4(baseColor.x * 0.28f, baseColor.y * 0.28f, baseColor.z * 0.28f, 1.0f);
               ImVec4 textColor = isGreyedOut
                   ? ImVec4(0.55f, 0.55f, 0.55f, 1.0f)
                   : ImVec4(0.92f, 0.94f, 0.96f, 1.0f);
               if(si == visualPlayhead) {
                   cellColor = playheadCol;
                   frameColor = ImVec4(0.72f, 0.58f, 0.10f, 1.0f);
                   textColor = ImVec4(0.08f, 0.07f, 0.03f, 1.0f);
               } else if(isGreyedOut) {
                   cellColor = ImVec4(cellColor.x * 0.55f, cellColor.y * 0.55f, cellColor.z * 0.55f, 1.0f);
                   frameColor = ImVec4(frameColor.x * 0.55f, frameColor.y * 0.55f, frameColor.z * 0.55f, 1.0f);
               }

               dl->AddRectFilled(pos, bmax, ImGui::ColorConvertFloat4ToU32(cellColor), STEP_ROUND);
               dl->AddRect(pos, bmax, ImGui::ColorConvertFloat4ToU32(frameColor), STEP_ROUND);

               std::string stepLabel = ofToString(si + 1);
               ImVec2 labelSize = ImGui::CalcTextSize(stepLabel.c_str());
               dl->AddText(ImVec2(pos.x + std::max(0.0f, (sw - labelSize.x) * 0.5f), pos.y + 2.0f),
                           ImGui::ColorConvertFloat4ToU32(textColor),
                           stepLabel.c_str());
               
               ImGui::SetCursorScreenPos(ImVec2(pos.x + groupInputPadX, pos.y + 14.0f));
               ImGui::SetNextItemWidth(std::max(1.0f, sw - groupInputPadX * 2.0f));
               ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, 1.0f));
               ImGui::PushStyleColor(ImGuiCol_FrameBg, frameColor);
               ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(std::min(frameColor.x + 0.10f, 1.0f),
                                                                      std::min(frameColor.y + 0.10f, 1.0f),
                                                                      std::min(frameColor.z + 0.10f, 1.0f),
                                                                      1.0f));
               ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(std::min(frameColor.x + 0.18f, 1.0f),
                                                                     std::min(frameColor.y + 0.18f, 1.0f),
                                                                     std::min(frameColor.z + 0.18f, 1.0f),
                                                                     1.0f));
               ImGui::PushStyleColor(ImGuiCol_Text, textColor);
               
               std::string gid = "##grp" + std::to_string(si);
               if(ImGui::DragInt(gid.c_str(), &groupVal, 0.05f, 0, 99, "%d")) {
                   groupVal = ofClamp(groupVal, 0, 99); // Limit to reasonable range
                   groupChanged = true;
               }


               stepMenu(ti, "stepProbGroup", pai);
               ImGui::PopStyleColor(4);
               ImGui::PopStyleVar();
               
               // Tooltip
               if(ImGui::IsItemHovered()) {
                   if(groupVal == 0) {
                       ImGui::SetTooltip("Step %d: individual probability (independent coin flip).\nDrag to assign a group; right-click: value / publish / timeline.", si + 1);
                   } else if(isGreyedOut) {
                       ImGui::SetTooltip("Step %d: group %d member (follows first step in group).\nRight-click: value / publish / timeline.", si + 1, groupVal);
                   } else {
                       ImGui::SetTooltip("Step %d: group %d leader (determines group probability).\nRight-click: value / publish / timeline.", si + 1, groupVal);
                   }
               }
           }
           ImGui::SetCursorScreenPos(ImVec2(groupRowStart.x, groupRowStart.y + groupCellH));
           
           if(groupChanged) {
               // Update the probability logic when groups change
               sendStepDataToAll(ti);
           }
       }

       if(sliderChanged) sendStepDataToAll(ti);
    }
}

// FLT: the filter mode and its per-step rows
void scRhythmBox::drawFilterTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    const BeatColors* beatPalette = v.beatPalette;
    {
       td.stepCut.resize(ns, 0.0f);
       td.stepRes.resize(ns, 0.0f);
       
       ImGui::Spacing();
       {
           const char* modes[] = { "CUT (LP/HP)", "LP", "HP", "BP", "LPHP 4P" };
           ImGui::TextUnformatted("Mode:"); ImGui::SameLine(0, 6);
           ImGui::SetNextItemWidth(132.0f);
           bool typedChanged = windowControl(trackControlKey(ti, "filterMode"), [&](){ return ImGui::Combo("##filtermode", &tc.filterMode, modes, 5); });
           if(tc.type == TrackType::Noise || tc.type == TrackType::Click) {
               ImGui::SameLine(0, 12);
               if(windowControl(trackControlKey(ti, "filterRandom"), [&](){ return ImGui::Button(tc.filterRandom ? "RANDOM ON" : "RANDOM"); })) {
                   tc.filterRandom = !tc.filterRandom; typedChanged = true;
               }
               ImGui::SameLine(0, 6); ImGui::TextUnformatted("Range:"); ImGui::SameLine(0, 4);
               ImGui::SetNextItemWidth(70.0f);
               if(windowControl(trackControlKey(ti, "filterRandomRange"), [&](){ return ImGui::DragFloat("##filterrandrange", &tc.filterRandomRange, 0.01f, 0.0f, 1.0f, "%.2f"); }))
                   typedChanged = true;
               if(ImGui::IsItemHovered())
                   ImGui::SetTooltip("At each loop restart, randomizes every non-zero CUT step within this range.");
           }
           if(typedChanged) sendTypedConfigToAll(ti);
           ImGui::Separator();
       }
       ImGui::TextDisabled("Filter: CUT (top row) + RES (bottom row)");
       ImGui::Spacing();
       
       // CUT sliders (top row)
       for(int si = 0; si < ns; si++) {
           if(si > 0) ImGui::SameLine(0, STEP_GAP);
           int pai = ((si - td.shift) % ns + ns) % ns;
           float& cutVal = td.stepCut[pai];
           
           ImVec2 pos = ImGui::GetCursorScreenPos();
           std::string sid = "##cut" + std::to_string(si);
           ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, PARAM_H));
            stepMenu(ti, "stepCut", pai);
           
           // Mouse interaction for CUT
           bool mouseDown = ImGui::IsMouseDown(0);
           if(ImGui::IsItemActive() && cutPaintTrack == -1)
               cutPaintTrack = ti;
           if(cutPaintTrack == ti && mouseDown) {
               float mouseX = ImGui::GetIO().MousePos.x;
               float mouseY = ImGui::GetIO().MousePos.y;
               if(mouseX >= pos.x && mouseX < pos.x + sw) {
                   float t = 1.0f - ofClamp((mouseY - pos.y) / PARAM_H, 0.0f, 1.0f);
                   cutVal = -1.0f + t * 2.0f; // -1 to 1 range
                   sendStepDataToAll(ti);
               }
           }

           
           // Render CUT slider
           ImU32 bgCol = ImGui::ColorConvertFloat4ToU32(beatPalette[(si / tc.stepsPerBeat) % 2].off);
           ImU32 barCol = ImGui::ColorConvertFloat4ToU32(beatPalette[(si / tc.stepsPerBeat) % 2].on);
           ImVec2 bmax = ImVec2(pos.x + sw, pos.y + PARAM_H);
           dl->AddRectFilled(pos, bmax, bgCol, STEP_ROUND);
           
           float t = (cutVal + 1.0f) / 2.0f; // normalize to 0-1
           float midY = pos.y + PARAM_H * 0.5f;
           float valY = pos.y + PARAM_H * (1.0f - t);
           float top = std::min(valY, midY);
           float bot = std::max(valY, midY);
           if(bot > top + 0.5f)
               dl->AddRectFilled(ImVec2(pos.x + 1, top), ImVec2(pos.x + sw - 1, bot), barCol);
           // Center line
           dl->AddLine(ImVec2(pos.x, midY), ImVec2(pos.x + sw, midY), IM_COL32(100, 100, 100, 120));
       }
       
       ImGui::Spacing();
       
       // RES sliders (bottom row)
       for(int si = 0; si < ns; si++) {
           if(si > 0) ImGui::SameLine(0, STEP_GAP);
           int pai = ((si - td.shift) % ns + ns) % ns;
           float& resVal = td.stepRes[pai];
           
           ImVec2 pos = ImGui::GetCursorScreenPos();
           std::string sid = "##res" + std::to_string(si);
           ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, PARAM_H));
            stepMenu(ti, "stepRes", pai);
           
           // Mouse interaction for RES
           bool mouseDown = ImGui::IsMouseDown(0);
           if(ImGui::IsItemActive() && resPaintTrack == -1)
               resPaintTrack = ti;
           if(resPaintTrack == ti && mouseDown) {
               float mouseX = ImGui::GetIO().MousePos.x;
               float mouseY = ImGui::GetIO().MousePos.y;
               if(mouseX >= pos.x && mouseX < pos.x + sw) {
                   float t = 1.0f - ofClamp((mouseY - pos.y) / PARAM_H, 0.0f, 1.0f);
                   resVal = t; // 0 to 1 range
                   sendStepDataToAll(ti);
               }
           }

           
           // Render RES slider
           ImU32 bgCol = ImGui::ColorConvertFloat4ToU32(beatPalette[(si / tc.stepsPerBeat) % 2].off);
           ImU32 barCol = ImGui::ColorConvertFloat4ToU32(beatPalette[(si / tc.stepsPerBeat) % 2].on);
           ImVec2 bmax = ImVec2(pos.x + sw, pos.y + PARAM_H);
           dl->AddRectFilled(pos, bmax, bgCol, STEP_ROUND);
           
           float barH = PARAM_H * resVal;
           if(barH > 0.5f)
               dl->AddRectFilled(
                   ImVec2(pos.x + 1, pos.y + PARAM_H - barH),
                   ImVec2(pos.x + sw - 1, pos.y + PARAM_H),
                   barCol);
       }
    }
}

// PITCH: per-step pitch
void scRhythmBox::drawPitchTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4 playheadCol = v.playheadCol;
    const BeatColors* beatPalette = v.beatPalette;
    {
        td.stepPitch.resize(ns, 0);

        ImGui::Spacing();

        ImGui::SameLine(0, 12);
        ImGui::TextDisabled("Per-step: right-click: value / publish / timeline");

        ImGui::Spacing();

        bool pitchChanged = false;

        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);
            int pai = ((si - td.shift) % ns + ns) % ns;
            int& val = td.stepPitch[pai];

            ImVec2 pos = ImGui::GetCursorScreenPos();
            std::string sid = "##sp" + std::to_string(si);
            ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, PARAM_H));
            stepMenu(ti, "stepPitch", pai);

            // Click+drag: map Y to semitone integer
            bool mouseDown = ImGui::IsMouseDown(0);
            if(ImGui::IsItemActive() && sliderPaintTrack == -1)
                sliderPaintTrack = ti;
            if(sliderPaintTrack == ti && mouseDown) {
                float mouseX = ImGui::GetIO().MousePos.x;
                float mouseY = ImGui::GetIO().MousePos.y;
                if(mouseX >= pos.x && mouseX < pos.x + sw) {
                    float t    = 1.0f - ofClamp((mouseY - pos.y) / PARAM_H, 0.0f, 1.0f);
                    int newVal = (int)std::round(-12.0f + t * 24.0f);
                    newVal     = ofClamp(newVal, -12, 12);
                    if(newVal != val) { val = newVal; pitchChanged = true; }
                }
            }


            // Background: beat-group off-color; playhead column = golden yellow
            int  ptBeatGroup = (si / tc.stepsPerBeat) % 2;
            bool ptIsPlayhead = (si == visualPlayhead);
            ImVec4 ptBgCol4 = ptIsPlayhead ? playheadCol : beatPalette[ptBeatGroup].off;
            ImU32  ptBgCol  = ImGui::ColorConvertFloat4ToU32(ptBgCol4);
            ImVec2 ptBmax   = ImVec2(pos.x + sw, pos.y + PARAM_H);
            dl->AddRectFilled(pos, ptBmax, ptBgCol, STEP_ROUND);
            if(ptIsPlayhead)
                dl->AddRectFilled(pos, ImVec2(ptBmax.x, pos.y + 3.0f),
                                  IM_COL32(255, 255, 255, 220), STEP_ROUND);

            // Center line (= semitone 0)
            float midY = pos.y + PARAM_H * 0.5f;
            dl->AddLine(ImVec2(pos.x, midY), ImVec2(pos.x + sw, midY),
                        IM_COL32(100, 100, 100, 120));

            // Bar from center to value (no outline)
            if(val != 0) {
                float t    = (float)(val + 12) / 24.0f;
                float valY = pos.y + PARAM_H * (1.0f - t);
                float top  = std::min(valY, midY);
                float bot  = std::max(valY, midY);
                ImU32 barCol = ptIsPlayhead
                               ? IM_COL32(255, 255, 255, 200)
                               : ImGui::ColorConvertFloat4ToU32(beatPalette[ptBeatGroup].on);
                if(bot > top + 0.5f)
                    dl->AddRectFilled(ImVec2(pos.x + 1, top),
                                      ImVec2(pos.x + sw - 1, bot), barCol);
            }

            // Value label centred in bar (only when wide enough)
            if(sw >= 14.0f && val != 0) {
                char lbl[8];
                snprintf(lbl, sizeof(lbl), "%+d", val);
                ImVec2 ts = ImGui::CalcTextSize(lbl);
                if(ts.x < sw - 2.0f) {
                    dl->AddText(ImVec2(pos.x + (sw - ts.x) * 0.5f,
                                       midY - ts.y * 0.5f),
                                IM_COL32(230, 230, 230, 220), lbl);
                }
            }
        }

        if(pitchChanged) sendStepDataToAll(ti);

        ImGui::Spacing();
    }
}

// SLICE: the slice editor of a Slice track
void scRhythmBox::drawSliceTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    float zoom = v.zoom;
    int ns = v.ns;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4* accentPalette = v.accentPalette;
    {
        // ── SLICE tab: zoomable waveform with draggable in/out and slice boundaries
        ImGui::Spacing();

        float wavW = ImGui::GetContentRegionAvail().x - 4.0f;
        wavW = std::max(wavW, 120.0f);
        const float wavH = 80.0f;
        const float sbH  = 7.0f;

        // Ensure slicePoints is initialised
        if((int)tc.slicePoints.size() != ns + 1) initSlicePoints(ti);

        float& zoom   = waveZoom[ti];
        float& scroll = waveScroll[ti];
        float viewW    = 1.0f / zoom;
        float visStart = scroll * (1.0f - viewW);
        float visEnd   = visStart + viewW;

        ImVec2 wavPos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##slicewav", ImVec2(wavW, wavH));
        if(ImGui::BeginPopupContextItem("##regionParameters")) {
            for(const char* field : {"inPoint", "outPoint", "slicePoints"}) {
                if(ImGui::BeginMenu(field)) {
                    controlMenuItems(trackControlKey(ti, field));
                    ImGui::EndMenu();
                }
            }
            ImGui::EndPopup();
        }
        bool wavActive  = ImGui::IsItemActive();
        bool wavHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

        // Helpers
        auto smpToX = [&](float s) {
            return wavPos.x + (s - visStart) / (visEnd - visStart) * wavW;
        };
        auto xToSmp = [&](float x) {
            return std::min(std::max(visStart + (x - wavPos.x) / wavW * (visEnd - visStart), 0.0f), 1.0f);
        };
        auto applyZoomS = [&](float factor, float centreNorm) {
            float sampleAt = visStart + centreNorm * viewW;
            zoom = std::max(1.0f, std::min(64.0f, zoom * factor));
            float newViewW = 1.0f / zoom;
            if(zoom > 1.0f) {
                float newStart = sampleAt - centreNorm * newViewW;
                scroll = newStart / (1.0f - newViewW);
            } else { scroll = 0.0f; }
            scroll   = std::max(0.0f, std::min(1.0f, scroll));
            viewW    = 1.0f / zoom;
            visStart = scroll * (1.0f - viewW);
            visEnd   = visStart + viewW;
        };

        // Determine active slices for highlighting (computed once, used twice below)
        int playheadSlice = -1;
        if(visualPlayhead >= 0 && visualPlayhead < ns) {
            int ai = ((visualPlayhead - td.shift) % ns + ns) % ns;
            if(ai < (int)td.stepSlice.size())
                playheadSlice = td.stepSlice[ai];
        }
        int previewSlice = slicePreviewIdx[ti];

        // Helper: clip a normalized sample range to visible range and convert to pixel x
        auto slicePixelRange = [&](int sliceIdx, float& hx0, float& hx1) -> bool {
            if(sliceIdx < 0 || sliceIdx >= ns) return false;
            if((int)tc.slicePoints.size() != ns + 1) return false;
            float sL = tc.slicePoints[sliceIdx];
            float sR = tc.slicePoints[sliceIdx + 1];
            float cL = std::max(sL, visStart);
            float cR = std::min(sR, visEnd);
            if(cR <= cL) return false;
            hx0 = smpToX(cL); hx1 = smpToX(cR);
            return true;
        };

        // Background
        dl->AddRectFilled(wavPos, {wavPos.x + wavW, wavPos.y + wavH}, IM_COL32(18, 18, 22, 255));

        // ── Playhead slice tint — drawn BEFORE waveform so waveform shows through ──
        {
            float hx0, hx1;
            if(slicePixelRange(playheadSlice, hx0, hx1))
                dl->AddRectFilled({hx0, wavPos.y}, {hx1, wavPos.y + wavH}, IM_COL32(240,190,30,80));
        }

        // Waveform
        if(!waveformPeaks[ti].empty()) {
            int   bins = (int)waveformPeaks[ti].size();
            float midY = wavPos.y + wavH * 0.5f;
            for(int px = 0; px < (int)wavW; px++) {
                float frac = visStart + (float)px / wavW * (visEnd - visStart);
                int bidx   = std::min(std::max((int)(frac * (float)bins), 0), bins - 1);
                float hh   = waveformPeaks[ti][bidx] * wavH * 0.5f;
                if(hh < 0.5f) continue;
                // Use light tone of track accent color for waveform
                const ImVec4& trackColor = accentPalette[ti % MAX_TRACKS];
                ImU32 waveformColor = IM_COL32(
                    (int)(trackColor.x * 255 * 0.7f),  // Light tone of track color
                    (int)(trackColor.y * 255 * 0.8f),
                    (int)(trackColor.z * 255 * 0.9f),
                    200
                );
                dl->AddLine({wavPos.x + px, midY - hh}, {wavPos.x + px, midY + hh}, waveformColor);
            }
        } else {
            float midY = wavPos.y + wavH * 0.5f;
            dl->AddLine({wavPos.x, midY}, {wavPos.x + wavW, midY}, IM_COL32(80, 80, 80, 180));
            dl->AddText({wavPos.x + wavW * 0.5f - 28, midY - 7},
                        IM_COL32(110, 110, 110, 255), "no sample");
        }

        // ── Active slice edge lines — drawn AFTER waveform so they're crisp on top ──
        {
            float hx0, hx1;
            // Playhead: bright gold edges
            if(slicePixelRange(playheadSlice, hx0, hx1)) {
                if(tc.slicePoints[playheadSlice]     >= visStart)
                    dl->AddLine({hx0, wavPos.y}, {hx0, wavPos.y + wavH}, IM_COL32(240,200,40,235), 2.0f);
                if(tc.slicePoints[playheadSlice + 1] <= visEnd)
                    dl->AddLine({hx1, wavPos.y}, {hx1, wavPos.y + wavH}, IM_COL32(240,200,40,235), 2.0f);
                // Top and bottom bars for clear framing
                dl->AddLine({hx0, wavPos.y + 1},       {hx1, wavPos.y + 1},       IM_COL32(240,200,40,180), 2.0f);
                dl->AddLine({hx0, wavPos.y + wavH - 2},{hx1, wavPos.y + wavH - 2},IM_COL32(240,200,40,180), 2.0f);
            }
            // Preview slice: cyan overlay + edges
            if(previewSlice != playheadSlice && slicePixelRange(previewSlice, hx0, hx1)) {
                dl->AddRectFilled({hx0, wavPos.y}, {hx1, wavPos.y + wavH}, IM_COL32(60,220,200,55));
                if(tc.slicePoints[previewSlice]     >= visStart)
                    dl->AddLine({hx0, wavPos.y}, {hx0, wavPos.y + wavH}, IM_COL32(60,220,200,220), 2.0f);
                if(tc.slicePoints[previewSlice + 1] <= visEnd)
                    dl->AddLine({hx1, wavPos.y}, {hx1, wavPos.y + wavH}, IM_COL32(60,220,200,220), 2.0f);
            } else if(previewSlice >= 0 && previewSlice == playheadSlice && slicePixelRange(previewSlice, hx0, hx1)) {
                // Same region: boost the edges to show both playhead + preview
                if(tc.slicePoints[previewSlice]     >= visStart)
                    dl->AddLine({hx0, wavPos.y}, {hx0, wavPos.y + wavH}, IM_COL32(100,240,180,255), 2.5f);
                if(tc.slicePoints[previewSlice + 1] <= visEnd)
                    dl->AddLine({hx1, wavPos.y}, {hx1, wavPos.y + wavH}, IM_COL32(100,240,180,255), 2.5f);
            }
        }

        // Grid lines (clipped to visible range)
        if(tc.sliceGrid > 0) {
            for(int g = 1; g < tc.sliceGrid; g++) {
                float gs = (float)g / (float)tc.sliceGrid;
                if(gs < visStart || gs > visEnd) continue;
                float gx = smpToX(gs);
                dl->AddLine({gx, wavPos.y}, {gx, wavPos.y + wavH}, IM_COL32(160,160,160,80));
            }
        }

        // Darken region outside in..out
        {
            if(tc.inPoint > visStart)
                dl->AddRectFilled(wavPos, {smpToX(tc.inPoint), wavPos.y + wavH}, IM_COL32(0,0,0,110));
            if(tc.outPoint < visEnd)
                dl->AddRectFilled({smpToX(tc.outPoint), wavPos.y}, {wavPos.x+wavW, wavPos.y+wavH}, IM_COL32(0,0,0,110));
        }

        // Interior slice boundary lines (clipped to visible range)
        for(int k = 1; k < ns; k++) {
            if(tc.slicePoints[k] < visStart || tc.slicePoints[k] > visEnd) continue;
            float bx = smpToX(tc.slicePoints[k]);
            bool isDragging = (sliceDragTrack == ti && sliceDragIdx == k);
            ImU32 lineCol = isDragging ? IM_COL32(255,220,60,255) : IM_COL32(180,180,255,200);
            dl->AddLine({bx, wavPos.y}, {bx, wavPos.y + wavH}, lineCol, isDragging ? 2.0f : 1.0f);
            dl->AddRectFilled({bx - 4, wavPos.y}, {bx + 4, wavPos.y + 8}, lineCol);
        }

        // In / Out markers
        float inX  = smpToX(tc.inPoint);
        float outX = smpToX(tc.outPoint);
        if(tc.inPoint >= visStart - 0.01f && tc.inPoint <= visEnd + 0.01f) {
            dl->AddLine({inX, wavPos.y}, {inX, wavPos.y+wavH}, IM_COL32(80,220,100,255), 2.0f);
            dl->AddTriangleFilled({inX-5,wavPos.y},{inX+5,wavPos.y},{inX,wavPos.y+10},
                                  IM_COL32(80,220,100,255));
        }
        if(tc.outPoint >= visStart - 0.01f && tc.outPoint <= visEnd + 0.01f) {
            dl->AddLine({outX, wavPos.y}, {outX, wavPos.y+wavH}, IM_COL32(220,140,60,255), 2.0f);
            dl->AddTriangleFilled({outX-5,wavPos.y},{outX+5,wavPos.y},{outX,wavPos.y+10},
                                  IM_COL32(220,140,60,255));
        }

        // ── Unified drag interaction ──────────────────────────────────────────
        // sliceDragIdx: ≥1 = slice boundary k, -2 = inPoint, -3 = outPoint
        const float snapPx = 8.0f;
        if(wavActive) {
            float norm = xToSmp(ImGui::GetIO().MousePos.x);

            // On first frame of drag: pick nearest target (in screen pixels)
            if(sliceDragTrack != ti || sliceDragIdx == 0) {
                float bestPx = snapPx;
                int   best   = 0;
                auto checkPx = [&](float sx, int idx) {
                    float d = std::abs(smpToX(sx) - ImGui::GetIO().MousePos.x);
                    if(d < bestPx) { bestPx = d; best = idx; }
                };
                checkPx(tc.inPoint,  -2);
                checkPx(tc.outPoint, -3);
                for(int k = 1; k < ns; k++) checkPx(tc.slicePoints[k], k);
                sliceDragTrack = ti;
                sliceDragIdx   = best;

                // First press not on any boundary: play the clicked slice region
                if(ImGui::IsItemActivated() && best == 0) {
                    for(int k = 0; k < ns; k++) {
                        if(norm >= tc.slicePoints[k] && norm < tc.slicePoints[k + 1]) {
                            triggerSlicePreview(ti, k);
                            break;
                        }
                    }
                }
            }

            // Grid snap in sample space
            auto snapToGrid = [&](float v) -> float {
                if(tc.sliceGrid <= 0) return v;
                float best = v, bd = 1e9f;
                for(int g = 0; g <= tc.sliceGrid; g++) {
                    float gn = (float)g / (float)tc.sliceGrid;
                    float d  = std::abs(v - gn);
                    if(d < bd) { bd = d; best = gn; }
                }
                return best;
            };

            bool wavChanged = false;
            if(sliceDragIdx == -2) {
                float newIn = std::min(snapToGrid(norm), tc.outPoint - 0.01f);
                newIn = std::max(newIn, 0.0f);
                if(newIn != tc.inPoint) {
                    tc.inPoint = newIn; initSlicePoints(ti); wavChanged = true;
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti])
                            synths[ti]->set("inPoint", tc.inPoint);
                }
            } else if(sliceDragIdx == -3) {
                float newOut = std::max(snapToGrid(norm), tc.inPoint + 0.01f);
                newOut = std::min(newOut, 1.0f);
                if(newOut != tc.outPoint) {
                    tc.outPoint = newOut; initSlicePoints(ti); wavChanged = true;
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti])
                            synths[ti]->set("outPoint", tc.outPoint);
                }
            } else if(sliceDragIdx >= 1 && sliceDragIdx < ns) {
                float lo     = tc.slicePoints[sliceDragIdx - 1] + 0.002f;
                float hi     = tc.slicePoints[sliceDragIdx + 1] - 0.002f;
                float newPos = std::min(std::max(snapToGrid(norm), lo), hi);
                if(newPos != tc.slicePoints[sliceDragIdx]) {
                    tc.slicePoints[sliceDragIdx] = newPos; wavChanged = true;
                }
            }
            if(wavChanged) {
                std::vector<float> starts, ends;
                computeSliceArrays(ti, starts, ends);
                pStepSliceStart[ti].set(starts);
                pStepSliceEnd  [ti].set(ends);
            }
        } else {
            if(sliceDragTrack == ti) { sliceDragTrack = -1; sliceDragIdx = 0; }
        }

        if(wavHovered)
            ImGui::SetTooltip("In: %.4f  Out: %.4f", tc.inPoint, tc.outPoint);

        // ── Zoom buttons + scrollbar ──────────────────────────────────────────
        {
            // – / + buttons
            if(windowControl(std::string(), [&](){ return ImGui::SmallButton("-##slicezm"); })) applyZoomS(0.5f, 0.5f);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Zoom out");
            ImGui::SameLine(0, 2);
            if(windowControl(std::string(), [&](){ return ImGui::SmallButton("+##slicezm"); })) applyZoomS(2.0f, 0.5f);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Zoom in");
            ImGui::SameLine(0, 4);
            // Zoom level label
            char zoomLbl[16]; snprintf(zoomLbl, sizeof(zoomLbl), "x%.0f", zoom);
            ImGui::TextDisabled("%s", zoomLbl);

            // Scrollbar (only when zoomed), fills remaining width
            if(zoom > 1.0f) {
                ImGui::SameLine(0, 6);
                float usedX  = ImGui::GetCursorScreenPos().x - (wavPos.x);
                float scrollW = std::max(20.0f, wavW - usedX);
                ImVec2 sbPos = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton("##slicescroll", {scrollW, sbH});
                if(ImGui::IsItemActive()) {
                    scroll += ImGui::GetIO().MouseDelta.x / scrollW;
                    scroll = std::max(0.0f, std::min(1.0f, scroll));
                }
                dl->AddRectFilled(sbPos, {sbPos.x + scrollW, sbPos.y + sbH},
                                  IM_COL32(22, 22, 28, 220), 3.0f);
                float thumbW = std::max(16.0f, scrollW / zoom);
                float thumbX = sbPos.x + scroll * (scrollW - thumbW);
                dl->AddRectFilled({thumbX, sbPos.y + 1}, {thumbX + thumbW, sbPos.y + sbH - 1},
                                  IM_COL32(90, 95, 120, 220), 3.0f);
            }
        }

        // ── Controls row ─────────────────────────────────────────────────────
        ImGui::Spacing();

        // sliceFit toggle
        {
            bool fit = tc.sliceFit;
            if(fit) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.18f, 0.65f, 1.0f));
            if(windowControl(trackControlKey(ti, "sliceFit"), [&](){ return ImGui::SmallButton(fit ? "SLICEFIT ON" : "SLICEFIT"); })) {
                tc.sliceFit = !tc.sliceFit;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("sliceFit", tc.sliceFit ? 1.0f : 0.0f);
            }
            if(fit) ImGui::PopStyleColor();
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Stretch each slice to exactly one step duration");
        }

        // Reset to uniform button
        ImGui::SameLine(0, 10);
        if(windowControl(std::string(), [&](){ return ImGui::SmallButton("Reset##slicereset"); })) {
            initSlicePoints(ti);
            std::vector<float> starts, ends;
            computeSliceArrays(ti, starts, ends);
            pStepSliceStart[ti].set(starts);
            pStepSliceEnd  [ti].set(ends);
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Reset to uniform slice spacing");

        // Grid snap DragInt
        ImGui::SameLine(0, 14);
        ImGui::TextUnformatted("Grid:");
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(48.0f);
        int sg = tc.sliceGrid;
        if(windowControl(trackControlKey(ti, "sliceGrid"), [&](){ return ImGui::DragInt("##slicegrid", &sg, 0.1f, 0, 128, sg == 0 ? "off" : "%d"); }))
            tc.sliceGrid = std::max(sg, 0);

        ImGui::Spacing();
    }
}

// WAV: the sample editor of a Sample track
void scRhythmBox::drawWavTab(const TrackView& v) {
    const int ti = v.ti;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    float zoom = v.zoom;
    const ImVec4* accentPalette = v.accentPalette;
    {
        // ── WAV tab: full-width zoomable waveform with in/out markers ────────
        float wavW = ImGui::GetContentRegionAvail().x - 4.0f;
        wavW = std::max(wavW, 120.0f);
        const float wavH  = 80.0f;
        const float sbH   = 7.0f;  // scrollbar height

        float& zoom   = waveZoom[ti];
        float& scroll = waveScroll[ti];
        // Visible sample range (normalized 0..1)
        float viewW    = 1.0f / zoom;
        float visStart = scroll * (1.0f - viewW);
        float visEnd   = visStart + viewW;

        ImGui::Spacing();
        ImVec2 wavPos = ImGui::GetCursorScreenPos();

        // ── InvisibleButton captures mouse ───────────────────────────────────
        ImGui::InvisibleButton("##wav", ImVec2(wavW, wavH));
        if(ImGui::BeginPopupContextItem("##regionParameters")) {
            for(const char* field : {"inPoint", "outPoint", "slicePoints"}) {
                if(ImGui::BeginMenu(field)) {
                    controlMenuItems(trackControlKey(ti, field));
                    ImGui::EndMenu();
                }
            }
            ImGui::EndPopup();
        }
        bool wavActive  = ImGui::IsItemActive();
        bool wavHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

        // Helper: sample fraction → screen X
        auto smpToX = [&](float s) {
            return wavPos.x + (s - visStart) / (visEnd - visStart) * wavW;
        };
        // Helper: screen X → sample fraction (clamped 0..1)
        auto xToSmp = [&](float x) {
            return std::min(std::max(visStart + (x - wavPos.x) / wavW * (visEnd - visStart), 0.0f), 1.0f);
        };
        // Zoom helper (centred on a normalised sample position)
        auto applyZoom = [&](float factor, float centreNorm) {
            float sampleAt = visStart + centreNorm * viewW;
            zoom = std::max(1.0f, std::min(64.0f, zoom * factor));
            float newViewW = 1.0f / zoom;
            if(zoom > 1.0f) {
                float newStart = sampleAt - centreNorm * newViewW;
                scroll = newStart / (1.0f - newViewW);
            } else { scroll = 0.0f; }
            scroll   = std::max(0.0f, std::min(1.0f, scroll));
            viewW    = 1.0f / zoom;
            visStart = scroll * (1.0f - viewW);
            visEnd   = visStart + viewW;
        };

        // Background
        dl->AddRectFilled(wavPos, ImVec2(wavPos.x + wavW, wavPos.y + wavH),
                          IM_COL32(18, 18, 22, 255));

        // Waveform bars — map each screen pixel to the correct peak bin
        if(!waveformPeaks[ti].empty()) {
            int   bins = (int)waveformPeaks[ti].size();
            float midY = wavPos.y + wavH * 0.5f;
            for(int px = 0; px < (int)wavW; px++) {
                float frac = visStart + (float)px / wavW * (visEnd - visStart);
                int bidx   = std::min(std::max((int)(frac * (float)bins), 0), bins - 1);
                float hh   = waveformPeaks[ti][bidx] * wavH * 0.5f;
                if(hh < 0.5f) continue;
                // Use light tone of track accent color for waveform
                const ImVec4& trackColor = accentPalette[ti % MAX_TRACKS];
                ImU32 waveformColor = IM_COL32(
                    (int)(trackColor.x * 255 * 0.7f),  // Light tone of track color
                    (int)(trackColor.y * 255 * 0.8f),
                    (int)(trackColor.z * 255 * 0.9f),
                    200
                );
                dl->AddLine({wavPos.x + px, midY - hh}, {wavPos.x + px, midY + hh}, waveformColor);
            }
        } else {
            float midY = wavPos.y + wavH * 0.5f;
            dl->AddLine({wavPos.x, midY}, {wavPos.x + wavW, midY}, IM_COL32(80, 80, 80, 180));
            dl->AddText({wavPos.x + wavW * 0.5f - 28, midY - 7},
                        IM_COL32(110, 110, 110, 255), "no sample");
        }

        // Grid lines (at 0..1 divisions in sample space, clipped to visible range)
        if(tc.wavGrid > 0) {
            for(int g = 1; g < tc.wavGrid; g++) {
                float gs = (float)g / (float)tc.wavGrid;
                if(gs < visStart || gs > visEnd) continue;
                float gx = smpToX(gs);
                dl->AddLine({gx, wavPos.y}, {gx, wavPos.y + wavH}, IM_COL32(160, 160, 160, 80));
            }
        }

        // Darken region outside in..out (clipped to visible range)
        {
            float inS  = std::max(tc.inPoint,  visStart);
            float outS = std::min(tc.outPoint, visEnd);
            if(tc.inPoint > visStart)
                dl->AddRectFilled(wavPos, {smpToX(inS), wavPos.y + wavH}, IM_COL32(0,0,0,110));
            if(tc.outPoint < visEnd)
                dl->AddRectFilled({smpToX(outS), wavPos.y}, {wavPos.x + wavW, wavPos.y + wavH}, IM_COL32(0,0,0,110));
        }

        float inX  = smpToX(tc.inPoint);
        float outX = smpToX(tc.outPoint);

        // In marker (green) — only draw if visible
        if(tc.inPoint >= visStart - 0.01f && tc.inPoint <= visEnd + 0.01f) {
            dl->AddLine({inX, wavPos.y}, {inX, wavPos.y + wavH}, IM_COL32(80, 220, 100, 255), 2.0f);
            dl->AddTriangleFilled({inX-5, wavPos.y}, {inX+5, wavPos.y}, {inX, wavPos.y+10},
                                  IM_COL32(80, 220, 100, 255));
        }
        // Out marker (orange) — only draw if visible
        if(tc.outPoint >= visStart - 0.01f && tc.outPoint <= visEnd + 0.01f) {
            dl->AddLine({outX, wavPos.y}, {outX, wavPos.y + wavH}, IM_COL32(220, 140, 60, 255), 2.0f);
            dl->AddTriangleFilled({outX-5, wavPos.y}, {outX+5, wavPos.y}, {outX, wavPos.y+10},
                                  IM_COL32(220, 140, 60, 255));
        }

        // ── Drag interaction ─────────────────────────────────────────────────
        if(wavActive) {
            float norm = xToSmp(ImGui::GetIO().MousePos.x);

            // Snap to grid (in sample space)
            if(tc.wavGrid > 0) {
                float bestDist = 1e9f;
                for(int g = 0; g <= tc.wavGrid; g++) {
                    float gn = (float)g / (float)tc.wavGrid;
                    float d  = std::abs(norm - gn);
                    if(d < bestDist) { bestDist = d; norm = gn; }
                }
            }

            if(wavDragMode == WavDrag::None) {
                float distIn  = std::abs(inX  - ImGui::GetIO().MousePos.x);
                float distOut = std::abs(outX - ImGui::GetIO().MousePos.x);
                wavDragMode   = (distIn <= distOut) ? WavDrag::In : WavDrag::Out;
            }

            bool changed = false;
            if(wavDragMode == WavDrag::In) {
                float newIn = std::min(norm, tc.outPoint - 0.01f);
                if(newIn != tc.inPoint) { tc.inPoint = newIn; changed = true; }
            } else {
                float newOut = std::max(norm, tc.inPoint + 0.01f);
                if(newOut != tc.outPoint) { tc.outPoint = newOut; changed = true; }
            }
            if(changed) {
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti]) {
                        synths[ti]->set("inPoint",  tc.inPoint);
                        synths[ti]->set("outPoint", tc.outPoint);
                    }
            }
        } else {
            wavDragMode = WavDrag::None;
        }

        if(wavHovered)
            ImGui::SetTooltip("In: %.4f  Out: %.4f", tc.inPoint, tc.outPoint);

        // ── Zoom buttons + scrollbar ──────────────────────────────────────────
        {
            if(ImGui::SmallButton("-##wavzm")) applyZoom(0.5f, 0.5f);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Zoom out");
            ImGui::SameLine(0, 2);
            if(ImGui::SmallButton("+##wavzm")) applyZoom(2.0f, 0.5f);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Zoom in");
            ImGui::SameLine(0, 4);
            char zoomLbl[16]; snprintf(zoomLbl, sizeof(zoomLbl), "x%.0f", zoom);
            ImGui::TextDisabled("%s", zoomLbl);

            if(zoom > 1.0f) {
                ImGui::SameLine(0, 6);
                float usedX  = ImGui::GetCursorScreenPos().x - wavPos.x;
                float scrollW = std::max(20.0f, wavW - usedX);
                ImVec2 sbPos = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton("##wavscroll", {scrollW, sbH});
                if(ImGui::IsItemActive()) {
                    scroll += ImGui::GetIO().MouseDelta.x / scrollW;
                    scroll = std::max(0.0f, std::min(1.0f, scroll));
                }
                dl->AddRectFilled(sbPos, {sbPos.x + scrollW, sbPos.y + sbH},
                                  IM_COL32(22, 22, 28, 220), 3.0f);
                float thumbW = std::max(16.0f, scrollW / zoom);
                float thumbX = sbPos.x + scroll * (scrollW - thumbW);
                dl->AddRectFilled({thumbX, sbPos.y + 1}, {thumbX + thumbW, sbPos.y + sbH - 1},
                                  IM_COL32(90, 95, 120, 220), 3.0f);
            }
        }

        // ── Controls row ─────────────────────────────────────────────────────
        ImGui::Spacing();

        // LOOP toggle
        {
            bool loop = tc.loopEnabled;
            if(loop) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.25f, 1.0f));
            if(windowControl(trackControlKey(ti, "loopEnabled"), [&](){ return ImGui::SmallButton(loop ? "LOOP ON" : "LOOP"); })) {
                tc.loopEnabled = !tc.loopEnabled;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("loopSample", tc.loopEnabled ? 1.0f : 0.0f);
            }
            if(loop) ImGui::PopStyleColor();
        }

        // FIXDUR toggle
        ImGui::SameLine(0, 8);
        {
            bool fix = tc.fixDuration;
            if(fix) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.50f, 0.30f, 0.55f, 1.0f));
            if(windowControl(trackControlKey(ti, "fixDuration"), [&](){ return ImGui::SmallButton(fix ? "FIXDUR ON" : "FIXDUR"); })) {
                tc.fixDuration = !tc.fixDuration;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("fixDuration", tc.fixDuration ? 1.0f : 0.0f);
            }
            if(fix) ImGui::PopStyleColor();
        }

        // Beats DragFloat
        ImGui::SameLine(0, 8);
        ImGui::TextUnformatted("Beats:");
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(64.0f);
        float beats = tc.durationBeats;
        if(windowControl(trackControlKey(ti, "durationBeats"), [&](){ return ImGui::DragFloat("##beats", &beats, 0.01f, 0.125f, 64.0f, "%.3f"); })) {
            tc.durationBeats = std::max(beats, 0.125f);
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("durationBeats", tc.durationBeats);
        }

        // Grid DragInt
        ImGui::SameLine(0, 8);
        ImGui::TextUnformatted("Grid:");
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(48.0f);
        int wg = tc.wavGrid;
        if(windowControl(trackControlKey(ti, "wavGrid"), [&](){ return ImGui::DragInt("##wavgrid", &wg, 0.1f, 0, 64, wg == 0 ? "off" : "%d"); }))
            tc.wavGrid = std::max(wg, 0);

        ImGui::Spacing();
    }
}

// SYNTH / COMB: the typed source of a synth track
void scRhythmBox::drawSourceTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    {
        ImGui::Spacing();
        if(tc.type == TrackType::Kick || tc.type == TrackType::Sub) {
            const bool isSub = tc.type == TrackType::Sub;
            const float plotW = std::max(180.0f, ImGui::GetContentRegionAvail().x);
            const float plotH = 82.0f;
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##kickenvplot", {plotW, plotH});
            dl->AddRectFilled(p, {p.x + plotW, p.y + plotH}, IM_COL32(20,22,28,255), 4.f);
            auto px = [&](float t) { return p.x + 8.f + t * (plotW - 16.f); };
            // A sub lives in a narrow low range: frame its two notes instead of the whole MIDI range.
            const float noteLo = isSub ? std::min(tc.kickStartNote, tc.kickEndNote) - 6.f : 12.f;
            const float noteHi = isSub ? std::max(tc.kickStartNote, tc.kickEndNote) + 6.f : 127.f;
            auto py = [&](float note) { return p.y + plotH - 8.f - ofClamp((note - noteLo) / (noteHi - noteLo), 0.f, 1.f) * (plotH - 16.f); };
            auto evalKickCurve = [](float t, float curve) {
                if(std::fabs(curve) < 0.001f) return t;
                return (float)(std::expm1((double)curve * t) / std::expm1((double)curve));
            };
            const float total = std::max(0.0002f, tc.kickPitchAttack + tc.kickPitchDecay);
            const float attackPart = tc.kickPitchAttack / total;
            constexpr int KICK_CURVE_POINTS = 48;
            std::vector<ImVec2> pitchCurve;
            pitchCurve.reserve(KICK_CURVE_POINTS * 2 - 1);
            for(int i = 0; i < KICK_CURVE_POINTS; ++i) {
                const float t = (float)i / (float)(KICK_CURVE_POINTS - 1);
                const float shaped = evalKickCurve(t, tc.kickPitchCurve * -1.0f);
                const float note = tc.kickEndNote
                                 + (tc.kickStartNote - tc.kickEndNote) * shaped;
                pitchCurve.push_back({px(t * attackPart), py(note)});
            }
            for(int i = 1; i < KICK_CURVE_POINTS; ++i) {
                const float t = (float)i / (float)(KICK_CURVE_POINTS - 1);
                const float shaped = evalKickCurve(t, tc.kickPitchCurve);
                const float note = tc.kickStartNote
                                 + (tc.kickEndNote - tc.kickStartNote) * shaped;
                pitchCurve.push_back({px(attackPart + t * (1.0f - attackPart)), py(note)});
            }
            dl->AddPolyline(pitchCurve.data(), (int)pitchCurve.size(),
                            IM_COL32(240,130,50,255), false, 2.f);
            const ImVec2 peakPoint = {px(attackPart), py(tc.kickStartNote)};
            dl->AddCircleFilled(peakPoint, 4.f, IM_COL32(255,220,150,255));
            dl->AddText({p.x + 6, p.y + 5}, IM_COL32(170,175,185,255),
                        isSub ? "Pitch slide From -> Note (From = Note: no slide). PITCH tab: notes per step"
                              : "Pitch AD (steep curves are allowed)");
            bool changed = false;
            ImGui::TextUnformatted(isSub ? "From" : "Peak"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(72);
            changed |= windowControl(trackControlKey(ti, "kickStartNote"), [&](){ return ImGui::DragFloat("##khi", &tc.kickStartNote, 1.f, 12.f, 127.f, "%.0f MIDI"); });
            if(isSub && ImGui::IsItemHovered()) ImGui::SetTooltip("Where each note's slide starts (MIDI). Set it equal to Note for a steady pitch.");
            ImGui::SameLine(0,10); ImGui::TextUnformatted(isSub ? "Note" : "End"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(72);
            changed |= windowControl(trackControlKey(ti, "kickEndNote"), [&](){ return ImGui::DragFloat("##klo", &tc.kickEndNote, 1.f, 12.f, 127.f, "%.0f MIDI"); });
            ImGui::SameLine(0,10); ImGui::TextUnformatted("A"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(70);
            changed |= windowControl(trackControlKey(ti, "kickPitchAttack"), [&](){ return ImGui::DragFloat("##kat", &tc.kickPitchAttack, 0.0001f, 0.0001f, 1.f, "%.4fs"); });
            ImGui::SameLine(0,10); ImGui::TextUnformatted("D"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(70);
            changed |= windowControl(trackControlKey(ti, "kickPitchDecay"), [&](){ return ImGui::DragFloat("##kdec", &tc.kickPitchDecay, 0.001f, 0.0001f, 4.f, "%.3fs"); });
            ImGui::SameLine(0,10); ImGui::TextUnformatted("Curve"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(70);
            changed |= windowControl(trackControlKey(ti, "kickPitchCurve"), [&](){ return ImGui::DragFloat("##kcurve", &tc.kickPitchCurve, 0.25f, -40.f, 40.f, "%.1f"); });
            if(isSub) {
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Shape of the slide: 0 = straight, negative = fast at first");
                ImGui::TextUnformatted("Harmonic"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(110);
                changed |= windowControl(trackControlKey(ti, "subHarm"), [&](){ return ImGui::SliderFloat("##subharm", &tc.subHarm, 0.f, 1.f, "%.2f"); });
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Adds the octave above, so the sub is heard on small speakers too");
                ImGui::SameLine(0,12); ImGui::TextUnformatted("FM  Ratio"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(70);
                changed |= windowControl(trackControlKey(ti, "subFMRatio"), [&](){ return ImGui::DragFloat("##subfmratio", &tc.subFMRatio, 0.01f, 0.125f, 16.f, "%.2f"); });
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Modulator frequency as a multiple of the note.\nWhole numbers (1, 2, 3) stay harmonic; others sound metallic.");
                ImGui::SameLine(0,8); ImGui::TextUnformatted("Index"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(70);
                changed |= windowControl(trackControlKey(ti, "subFMIndex"), [&](){ return ImGui::DragFloat("##subfmindex", &tc.subFMIndex, 0.02f, 0.f, 20.f, "%.2f"); });
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("How many harmonics the FM adds: 0 = pure sine");
                ImGui::SameLine(0,8); ImGui::TextUnformatted("Decay"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(70);
                changed |= windowControl(trackControlKey(ti, "subFMDecay"), [&](){ return ImGui::DragFloat("##subfmdecay", &tc.subFMDecay, 0.005f, 0.f, 4.f, tc.subFMDecay <= 0.0005f ? "steady" : "%.3fs"); });
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Time for the FM to fade after each hit, leaving the pure sine.\n0 = the harmonics stay for the whole note.");
                tc.subFMRatio = ofClamp(tc.subFMRatio, 0.125f, 16.f);
                tc.subFMIndex = ofClamp(tc.subFMIndex, 0.f, 20.f);
                tc.subFMDecay = ofClamp(tc.subFMDecay, 0.f, 4.f);
                ImGui::TextDisabled("%.1f Hz. AMP: attack / hold (steps) / decay. DUR: length per step.",
                                    440.0f * std::pow(2.0f, (tc.kickEndNote - 69.0f) / 12.0f));
            } else {
            const char* waveNames[] = { "PM sine", "Pulse" };
            changed |= windowControl(trackControlKey(ti, "kickWaveType"), [&](){ return ImGui::Combo("Wave##kwave", &tc.kickWaveType, waveNames, 2); });
            ImGui::SameLine(0,10); ImGui::TextUnformatted("PM index"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(80);
            changed |= windowControl(trackControlKey(ti, "kickPMIndex"), [&](){ return ImGui::DragFloat("##kpmi", &tc.kickPMIndex, 0.1f, 0.f, 64.f, "%.2f"); });
            }
            if(changed) sendTypedConfigToAll(ti);
        } else if(tc.type == TrackType::Noise) {
            const char* noiseNames[] = { "White", "Pink", "Crackle", "Dust" };
            bool changed = windowControl(trackControlKey(ti, "noiseType"), [&](){ return ImGui::Combo("Noise", &tc.noiseType, noiseNames, 4); });
            ImGui::SameLine(0, 12); ImGui::TextUnformatted("Density"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(130);
            changed |= windowControl(trackControlKey(ti, "noiseDensity"), [&](){ return ImGui::SliderFloat("##noisedensity", &tc.noiseDensity, 0.f, 1.f, "%.2f"); });
            ImGui::TextDisabled("Use AMP for the ADSR envelope and FLT for LP/HP/BP + loop randomization.");
            if(changed) sendTypedConfigToAll(ti);
        } else if(tc.type == TrackType::Snare) {
            bool changed = false;
            ImGui::TextUnformatted("Tone"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(80);
            changed |= windowControl(trackControlKey(ti, "snareToneNote"), [&](){ return ImGui::DragFloat("##sntone", &tc.snareToneNote, 1.f, 24.f, 96.f, "%.0f MIDI"); });
            ImGui::SameLine(0,10); ImGui::TextUnformatted("Tone rel"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(75);
            changed |= windowControl(trackControlKey(ti, "snareToneDecay"), [&](){ return ImGui::DragFloat("##sntrel", &tc.snareToneDecay, .005f, .01f, 2.f, "%.3fs"); });
            ImGui::SameLine(0,10); ImGui::TextUnformatted("Noise Hz"); ImGui::SameLine(0,4); ImGui::SetNextItemWidth(80);
            changed |= windowControl(trackControlKey(ti, "snareNoiseFreq"), [&](){ return ImGui::DragFloat("##snnfreq", &tc.snareNoiseFreq, 10.f, 100.f, 10000.f, "%.0f"); });
            // Keep both level controls inside the card even when the tracks
            // pane is narrow. Visible labels sit above full-cell sliders so
            // their text cannot extend the second slider past the panel edge.
            if(ImGui::BeginTable("##snarelevels", 2, ImGuiTableFlags_None)) {
                ImGui::TableSetupColumn("##snaretonelevelcol", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("##snarenoiselevelcol", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Tone level");
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                changed |= windowControl(trackControlKey(ti, "snareToneLevel"), [&](){ return ImGui::SliderFloat("##sntonelevel", &tc.snareToneLevel, 0.f, 1.f); });
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted("Noise level");
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                changed |= windowControl(trackControlKey(ti, "snareNoiseLevel"), [&](){ return ImGui::SliderFloat("##snnoiselevel", &tc.snareNoiseLevel, 0.f, 2.f); });
                ImGui::EndTable();
            }
            if(changed) sendTypedConfigToAll(ti);
            td.stepHiRel.resize(MAX_STEPS, .725f);
            ImGui::TextDisabled("HI REL per step");
            bool stepsChanged = false;
            for(int si = 0; si < ns; ++si) { if(si) ImGui::SameLine(0, STEP_GAP); int i = ((si - td.shift) % ns + ns) % ns;
                ImGui::PushID(si); stepsChanged |= ImGui::VSliderFloat("##hirel", {sw, PARAM_H}, &td.stepHiRel[i], .01f, 2.f, ""); stepMenu(ti, "stepHiRel", i); ImGui::PopID(); }
            if(stepsChanged) fireStepParams(ti);
        } else if(tc.type == TrackType::Click) {
            td.stepCombPitch.resize(MAX_STEPS, 0.f);
            td.stepCombDecay.resize(MAX_STEPS, 0.f);
            ImGui::TextDisabled("COMB is before the filter. Decay 0 bypasses it.");
            bool changed = false;
            bool configChanged = false;
            ImGui::TextUnformatted("Octave");
            ImGui::SameLine(0, 4);
            ImGui::SetNextItemWidth(64.0f);
            if(windowControl(trackControlKey(ti, "clickCombOctave"), [&](){ return ImGui::DragInt("##comboct", &tc.clickCombOctave, 0.1f, 0, 10, "%d"); })) {
                tc.clickCombOctave = ofClamp(tc.clickCombOctave, 0, 10);
                configChanged = true;
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Global comb register. Final pitch is octave * 12 + step semitone.");
            ImGui::Spacing();
            auto row = [&](const char* label, std::vector<float>& values, float lo, float hi, bool integer) {
                ImGui::TextUnformatted(label);
                for(int si = 0; si < ns; ++si) { if(si) ImGui::SameLine(0, STEP_GAP); int i = ((si - td.shift) % ns + ns) % ns;
                    ImGui::PushID((int)label[0] * 100 + si);
                    if(ImGui::VSliderFloat("##comb", {sw, PARAM_H}, &values[i], lo, hi, "")) { if(integer) values[i] = std::round(values[i]); changed = true; }
                    stepMenu(ti, integer ? "stepCombPitch" : "stepCombDecay", i);
                    if(integer) {
                        values[i] = ofClamp(std::round(values[i]), lo, hi);
                        char valueLabel[8];
                        snprintf(valueLabel, sizeof(valueLabel), "%.0f", values[i]);
                        ImVec2 rmin = ImGui::GetItemRectMin();
                        ImVec2 rmax = ImGui::GetItemRectMax();
                        ImVec2 ts = ImGui::CalcTextSize(valueLabel);
                        dl->AddText({rmin.x + (rmax.x - rmin.x - ts.x) * 0.5f,
                                     rmin.y + (rmax.y - rmin.y - ts.y) * 0.5f},
                                    IM_COL32(245, 245, 245, 230), valueLabel);
                    }
                    ImGui::PopID(); }
                ImGui::Spacing();
            };
            row("PITCH", td.stepCombPitch, 0.f, 12.f, true);
            row("DECAY", td.stepCombDecay, 0.f, 10.f, false);
            if(configChanged) sendTypedConfigToAll(ti);
            if(changed) fireStepParams(ti);
        }
        ImGui::Spacing();
    }
}

// AMP: envelope and LFO
void scRhythmBox::drawAmpTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4 playheadCol = v.playheadCol;
    const BeatColors* beatPalette = v.beatPalette;
    {
        ImGui::Spacing();

        const float colGap  = 10.0f;
        const float totalW  = ImGui::GetContentRegionAvail().x;
        const float halfW   = (totalW - colGap) * 0.5f;
        const float panelH  = 64.0f;
        const float drgW    = std::max((halfW - 3*(ImGui::CalcTextSize("A").x + 4.0f) - 2*8.0f) / 3.0f, 34.0f);

        // SC-compatible curve interpolation: (exp(c*t)-1)/(exp(c)-1), fallback linear
        auto evalCurve = [](float t, float c) -> float {
            if(std::fabs(c) < 0.001f) return t;
            return (std::exp(c * t) - 1.0f) / (std::exp(c) - 1.0f);
        };

        if(ImGui::BeginTable("##ampcols", 2, ImGuiTableFlags_None, ImVec2(totalW, 0))) {
            ImGui::TableSetupColumn("##envcol", ImGuiTableColumnFlags_WidthFixed, halfW);
            ImGui::TableSetupColumn("##lfocol",  ImGuiTableColumnFlags_WidthFixed, halfW);

            // ── Row 1: toggles ────────────────────────────────────────────────
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            {
                bool en = tc.envEnabled;
                if(en) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.45f, 0.15f, 1.0f));
                if(windowControl(trackControlKey(ti, "envEnabled"), [&](){ return ImGui::SmallButton(en ? "ENV ON##amp" : "ENV OFF##amp"); })) {
                    tc.envEnabled = !tc.envEnabled;
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti])
                            synths[ti]->set("envEnabled", tc.envEnabled ? 1.0f : 0.0f);
                }
                if(en) ImGui::PopStyleColor();
            }
            ImGui::TableSetColumnIndex(1);
            {
                bool le = tc.lfoEnabled;
                if(le) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.65f, 1.0f));
                if(windowControl(trackControlKey(ti, "lfoEnabled"), [&](){ return ImGui::SmallButton(le ? "LFO ON##amp" : "LFO OFF##amp"); })) {
                    tc.lfoEnabled = !tc.lfoEnabled;
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti])
                            synths[ti]->set("lfoEnabled", tc.lfoEnabled ? 1.0f : 0.0f);
                }
                if(le) ImGui::PopStyleColor();
            }

            // ── Row 2: canvases ───────────────────────────────────────────────
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            {
                ImVec2 ep = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(halfW, panelH));
                dl->AddRectFilled(ep, {ep.x + halfW, ep.y + panelH}, IM_COL32(28, 28, 28, 255));

                float tH = tc.envHoldSteps * (60.0f / std::max(effectiveBpm(), 0.001f)
                                              / std::max(tc.stepsPerBeat, 1));
                float yT = ep.y + 6.0f, yB = ep.y + panelH - 6.0f;

                ImU32 envFill = tc.envEnabled ? IM_COL32(180,130,50,55) : IM_COL32(80,80,80,35);
                ImU32 envLine = tc.envEnabled ? IM_COL32(220,170,70,230) : IM_COL32(110,110,110,160);
                constexpr int CN = 20;
                std::vector<ImVec2> outline;
                auto drawLbl = [&](float xa, float xb, const char* l) {
                    float cx = (xa+xb)*0.5f; ImVec2 ts = ImGui::CalcTextSize(l);
                    if(xb-xa > ts.x+4) dl->AddText({cx-ts.x*0.5f, ep.y+4}, IM_COL32(180,180,180,200), l);
                };

                if(tc.type == TrackType::Noise) {
                    const float totalEnv = std::max(tc.envAttack + tc.envDecay + tH
                                                    + tc.envRelease, 0.001f);
                    const float x0 = ep.x;
                    const float x1 = x0 + (tc.envAttack / totalEnv) * halfW;
                    const float x2 = x1 + (tc.envDecay / totalEnv) * halfW;
                    const float x3 = x2 + (tH / totalEnv) * halfW;
                    const float x4 = ep.x + halfW;
                    const float yS = yB + (yT - yB) * tc.envSustain;
                    for(int i = 0; i < CN; ++i) {
                        const float t = (float)i / (float)(CN - 1);
                        const float ct = evalCurve(t, tc.envCurveA);
                        outline.push_back({x0 + (x1 - x0) * t, yB + (yT - yB) * ct});
                    }
                    for(int i = 1; i < CN; ++i) {
                        const float t = (float)i / (float)(CN - 1);
                        const float ct = evalCurve(t, tc.envCurveD);
                        outline.push_back({x1 + (x2 - x1) * t, yT + (yS - yT) * ct});
                    }
                    outline.push_back({x3, yS});
                    for(int i = 1; i < CN; ++i) {
                        const float t = (float)i / (float)(CN - 1);
                        const float ct = evalCurve(t, tc.envCurveD);
                        outline.push_back({x3 + (x4 - x3) * t, yS + (yB - yS) * ct});
                    }
                    for(float marker : {x1, x2, x3})
                        dl->AddLine({marker, ep.y}, {marker, ep.y + panelH}, IM_COL32(90,90,90,100));
                    drawLbl(x0,x1,"A"); drawLbl(x1,x2,"D");
                    drawLbl(x2,x3,"H"); drawLbl(x3,x4,"R");
                } else {
                    const float totalEnv = std::max(tc.envAttack + tH + tc.envDecay, 0.001f);
                    const float x0 = ep.x;
                    const float x1 = x0 + (tc.envAttack / totalEnv) * halfW;
                    const float x2 = x1 + (tH / totalEnv) * halfW;
                    const float x3 = ep.x + halfW;
                    for(int i = 0; i < CN; ++i) {
                        const float t = (float)i / (float)(CN - 1);
                        const float ct = evalCurve(t, tc.envCurveA);
                        outline.push_back({x0 + (x1 - x0) * t, yB + (yT - yB) * ct});
                    }
                    outline.push_back({x2, yT});
                    for(int i = 1; i < CN; ++i) {
                        const float t = (float)i / (float)(CN - 1);
                        const float ct = evalCurve(t, tc.envCurveD);
                        outline.push_back({x2 + (x3 - x2) * t, yT + (yB - yT) * ct});
                    }
                    std::vector<ImVec2> fillPoints = outline;
                    fillPoints.push_back({x0, yB});
                    dl->AddConvexPolyFilled(fillPoints.data(), (int)fillPoints.size(), envFill);
                    for(float marker : {x1, x2})
                        dl->AddLine({marker, ep.y}, {marker, ep.y + panelH}, IM_COL32(90,90,90,100));
                    drawLbl(x0,x1,"A"); drawLbl(x1,x2,"H"); drawLbl(x2,x3,"D");
                }
                dl->AddPolyline(outline.data(), (int)outline.size(), envLine, false, 2.0f);
                dl->AddRect(ep, {ep.x+halfW, ep.y+panelH}, IM_COL32(70,70,70,200));
            }
            ImGui::TableSetColumnIndex(1);
            {
                ImVec2 lp = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(halfW, panelH));
                dl->AddRectFilled(lp, {lp.x+halfW, lp.y+panelH}, IM_COL32(22, 22, 22, 255));

                ImU32 lfoLine = tc.lfoEnabled ? IM_COL32(60,160,230,230) : IM_COL32(90,90,90,160);
                ImU32 lfoFill = tc.lfoEnabled ? IM_COL32(40,110,180,50)  : IM_COL32(60,60,60,30);

                constexpr int LFO_PTS = 128;
                std::vector<ImVec2> lfopts; lfopts.reserve(LFO_PTS);
                float yT = lp.y+4.0f, yB = lp.y+panelH-4.0f;
                for(int i = 0; i < LFO_PTS; i++) {
                    float t = float(i)/float(LFO_PTS-1), y01;
                    switch(tc.lfoShape) {
                        case 1:  y01 = (t < tc.lfoPulseWidth) ? 1.0f : 0.0f; break;
                        case 2:  y01 = t; break;
                        case 3:  y01 = 1.0f - t; break;
                        default: y01 = std::sin(t*2.0f*float(M_PI))*0.5f+0.5f; break;
                    }
                    lfopts.push_back({lp.x + t*halfW, yB+(yT-yB)*y01});
                }
                std::vector<ImVec2> lf = lfopts;
                lf.insert(lf.begin(), {lp.x, yB}); lf.push_back({lp.x+halfW, yB});
                dl->AddConvexPolyFilled(lf.data(), (int)lf.size(), lfoFill);
                dl->AddPolyline(lfopts.data(), (int)lfopts.size(), lfoLine, false, 1.5f);
                float phX = lp.x + tc.lfoPhase * halfW;
                dl->AddLine({phX, lp.y}, {phX, lp.y+panelH}, IM_COL32(255,220,60,180), 1.0f);
                dl->AddRect(lp, {lp.x+halfW, lp.y+panelH}, IM_COL32(60,60,60,200));
            }

            // ── Row 3: controls ───────────────────────────────────────────────
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            {
                // A / H (tempo-synced steps) / D
                bool envChanged = false;
                ImGui::TextUnformatted("A"); ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(drgW);
                envChanged |= windowControl(trackControlKey(ti, "envAttack"), [&](){ return ImGui::DragFloat("##envA", &tc.envAttack,
                                                0.001f, 0.0f, 8.0f, "%.3fs"); });
                ImGui::SameLine(0, 8);
                ImGui::TextUnformatted("H"); ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(drgW);
                envChanged |= windowControl(trackControlKey(ti, "envHoldSteps"), [&](){ return ImGui::DragInt("##envHsteps", &tc.envHoldSteps,
                                              0.25f, 0, MAX_STEPS, "%d st"); });
                ImGui::SameLine(0, 8);
                ImGui::TextUnformatted("D"); ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(drgW);
                envChanged |= windowControl(trackControlKey(ti, "envDecay"), [&](){ return ImGui::DragFloat("##envD", &tc.envDecay,
                                                0.001f, 0.001f, 8.0f, "%.2fs"); });
                if(envChanged) {
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti]) {
                            synths[ti]->set("envAttack", tc.envAttack);
                            synths[ti]->set("envHoldSteps", (float)tc.envHoldSteps);
                            synths[ti]->set("envDecay",  tc.envDecay);
                        }
                }
                ImGui::Spacing();
                // ~A / ~D curve tension
                bool curveChanged = false;
                ImGui::TextUnformatted("~A"); ImGui::SameLine(0,4);
                ImGui::SetNextItemWidth(drgW);
                if(windowControl(trackControlKey(ti, "envCurveA"), [&](){ return ImGui::DragFloat("##crvA", &tc.envCurveA, 0.05f, -8.0f, 8.0f, "%.2f"); })) curveChanged = true;
                ImGui::SameLine(0, 8);
                ImGui::TextUnformatted("~D"); ImGui::SameLine(0,4);
                ImGui::SetNextItemWidth(drgW);
                if(windowControl(trackControlKey(ti, "envCurveD"), [&](){ return ImGui::DragFloat("##crvD", &tc.envCurveD, 0.05f, -8.0f, 8.0f, "%.2f"); })) curveChanged = true;
                if(curveChanged) {
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti]) {
                            synths[ti]->set("envCurveA", tc.envCurveA);
                            synths[ti]->set("envCurveD", tc.envCurveD);
                        }
                }
            }
            ImGui::TableSetColumnIndex(1);
            {
                // Shape + optional PW
                {
                    const char* shapes[] = { "Sin", "Square", "Saw", "InvSaw" };
                    int sh = tc.lfoShape;
                    ImGui::SetNextItemWidth(halfW * 0.45f);
                    if(windowControl(trackControlKey(ti, "lfoShape"), [&](){ return ImGui::Combo("##lfoshape", &sh, shapes, 4); })) {
                        tc.lfoShape = sh;
                        for(auto& [srv, synths] : trackSynths)
                            if(ti < (int)synths.size() && synths[ti])
                                synths[ti]->set("lfoShape", (float)tc.lfoShape);
                    }
                }
                if(tc.lfoShape == 1) {
                    ImGui::SameLine(0, 6);
                    ImGui::TextUnformatted("PW"); ImGui::SameLine(0,4);
                    ImGui::SetNextItemWidth(drgW);
                    if(windowControl(trackControlKey(ti, "lfoPulseWidth"), [&](){ return ImGui::DragFloat("##lfopw", &tc.lfoPulseWidth, 0.01f, 0.01f, 0.99f, "%.2f"); })) {
                        for(auto& [srv, synths] : trackSynths)
                            if(ti < (int)synths.size() && synths[ti])
                                synths[ti]->set("lfoPulseWidth", tc.lfoPulseWidth);
                    }
                }
                ImGui::Spacing();
                // Rate / Depth / Phase
                bool lfoChanged = false;
                ImGui::TextUnformatted("Rt"); ImGui::SameLine(0,4);
                ImGui::SetNextItemWidth(drgW);
                if(windowControl(trackControlKey(ti, "lfoRate"), [&](){ return ImGui::DragFloat("##lforate",  &tc.lfoRate,  0.01f, 0.0625f, 64.0f, "%.2fbt"); })) lfoChanged = true;
                ImGui::SameLine(0,8);
                ImGui::TextUnformatted("Dp"); ImGui::SameLine(0,4);
                ImGui::SetNextItemWidth(drgW);
                if(windowControl(trackControlKey(ti, "lfoDepth"), [&](){ return ImGui::DragFloat("##lfodepth", &tc.lfoDepth, 0.01f, 0.0f,   1.0f,  "%.2f"); }))   lfoChanged = true;
                ImGui::SameLine(0,8);
                ImGui::TextUnformatted("Ph"); ImGui::SameLine(0,4);
                ImGui::SetNextItemWidth(drgW);
                if(windowControl(trackControlKey(ti, "lfoPhase"), [&](){ return ImGui::DragFloat("##lfophase", &tc.lfoPhase, 0.01f, 0.0f,   1.0f,  "%.2f"); }))   lfoChanged = true;
                if(lfoChanged) {
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti]) {
                            synths[ti]->set("lfoRate",  tc.lfoRate);
                            synths[ti]->set("lfoDepth", tc.lfoDepth);
                            synths[ti]->set("lfoPhase", tc.lfoPhase);
                        }
                }
            }

            ImGui::EndTable();
        }

        if(tc.type == TrackType::Noise) {
            bool adsrChanged = false;
            ImGui::TextUnformatted("ADSR:"); ImGui::SameLine(0, 6);
            ImGui::TextUnformatted("S"); ImGui::SameLine(0, 3); ImGui::SetNextItemWidth(72);
            adsrChanged |= windowControl(trackControlKey(ti, "envSustain"), [&](){ return ImGui::DragFloat("##noiseS", &tc.envSustain, .01f, 0.f, 1.f, "%.2f"); });
            ImGui::SameLine(0, 10); ImGui::TextUnformatted("R"); ImGui::SameLine(0, 3); ImGui::SetNextItemWidth(80);
            adsrChanged |= windowControl(trackControlKey(ti, "envRelease"), [&](){ return ImGui::DragFloat("##noiseR", &tc.envRelease, .005f, .0001f, 8.f, "%.3fs"); });
            if(adsrChanged) sendTypedConfigToAll(ti);
        }
        
        // ── Decay Time Slider Sequencer ──────────────────────────────────────────
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        
        // Ensure stepDecayOffset is properly sized
        td.stepDecayOffset.resize(ns, 0.0f);
        
        // Header with decayRange parameter
        ImGui::TextUnformatted("Decay Time Modulation");
        ImGui::SameLine(0, 16);
        ImGui::TextUnformatted("Range:");
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(80.0f);
        bool decayRangeChanged = false;
        if(windowControl(trackControlKey(ti, "decayRange"), [&](){ return ImGui::DragFloat("##decayRange", &tc.decayRange, 0.01f, 0.0f, 5.0f, "%.2fs"); })) {
            tc.decayRange = std::max(tc.decayRange, 0.0f);
            decayRangeChanged = true;
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Maximum decay time offset range (±%.2fs)\n-1 = decay - %.2fs, +1 = decay + %.2fs",
                              tc.decayRange, tc.decayRange, tc.decayRange);
        
        if(decayRangeChanged) {
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("decayRange", tc.decayRange);
        }
        
        ImGui::Spacing();
        
        // Per-step decay offset sliders (similar to CUT tab implementation)
        bool decaySliderChanged = false;
        
        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);
            int pai = ((si - td.shift) % ns + ns) % ns;
            float& val = td.stepDecayOffset[pai];
            
            ImVec2 pos = ImGui::GetCursorScreenPos();
            std::string sid = "##decay" + std::to_string(si);
            ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, PARAM_H));
            stepMenu(ti, "stepDecayOffset", pai);
            
            // Click+drag to set value — paints any column the mouse X overlaps.
            bool mouseDown = ImGui::IsMouseDown(0);
            if(ImGui::IsItemActive() && sliderPaintTrack == -1)
                sliderPaintTrack = ti;
            if(sliderPaintTrack == ti && mouseDown) {
                float mouseX = ImGui::GetIO().MousePos.x;
                float mouseY = ImGui::GetIO().MousePos.y;
                if(mouseX >= pos.x && mouseX < pos.x + sw) {
                    float t = 1.0f - ofClamp((mouseY - pos.y) / PARAM_H, 0.0f, 1.0f);
                    val = -1.0f + t * 2.0f; // Map to -1..1 range
                    decaySliderChanged = true;
                }
            }

            
            // Background: beat-group off-color; playhead column = golden yellow
            int  slBeatGroup = (si / tc.stepsPerBeat) % 2;
            bool slIsPlayhead = (si == visualPlayhead);
            ImVec4 bgCol4 = slIsPlayhead ? playheadCol : beatPalette[slBeatGroup].off;
            ImU32  bgCol  = ImGui::ColorConvertFloat4ToU32(bgCol4);
            ImVec2 bmax   = ImVec2(pos.x + sw, pos.y + PARAM_H);
            dl->AddRectFilled(pos, bmax, bgCol, STEP_ROUND);
            // White top bar on playhead column (same as step buttons)
            if(slIsPlayhead)
                dl->AddRectFilled(pos, ImVec2(bmax.x, pos.y + 3.0f),
                                  IM_COL32(255, 255, 255, 220), STEP_ROUND);
            
            // Draw bar (bipolar, centered at 0)
            float t = (val + 1.0f) * 0.5f; // Convert -1..1 to 0..1
            ImU32 barCol = slIsPlayhead
                           ? IM_COL32(255, 255, 255, 180)   // white bar on playhead
                           : ImGui::ColorConvertFloat4ToU32(beatPalette[slBeatGroup].on);
            
            // Bipolar bar drawing (centered at middle)
            float midY  = pos.y + PARAM_H * 0.5f;
            float valY  = pos.y + PARAM_H * (1.0f - t);
            float top   = std::min(valY, midY);
            float bot   = std::max(valY, midY);
            if(bot > top + 0.5f)
                dl->AddRectFilled(ImVec2(pos.x + 1, top),
                                  ImVec2(pos.x + sw - 1, bot), barCol);
            // Center line (= 0 offset)
            dl->AddLine(ImVec2(pos.x, midY), ImVec2(pos.x + sw, midY),
                        IM_COL32(100, 100, 100, 120));
        }
        
        if(decaySliderChanged) sendStepDataToAll(ti);
        
        ImGui::Spacing();
    }
}

// DUR: per-step duration and fade
void scRhythmBox::drawDurTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4 playheadCol = v.playheadCol;
    const BeatColors* beatPalette = v.beatPalette;
    {
        ImGui::Spacing();
        td.stepDur.resize(MAX_STEPS, 1.0f);
        ImGui::TextUnformatted("Duration");
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("How much of the sound each step plays.\nTop = the whole sound; lower = cut shorter, with the fade set here.");
        ImGui::SameLine(0, 16); ImGui::TextUnformatted("Fade:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(80.0f);
        bool fadeChanged = false;
        if(windowControl(trackControlKey(ti, "durFade"), [&](){ return ImGui::DragFloat("##durFade", &tc.durFade, 0.002f, 0.0005f, 4.0f, "%.3fs", ImGuiSliderFlags_Logarithmic); })) {
            tc.durFade = ofClamp(tc.durFade, 0.0005f, 4.0f);
            fadeChanged = true;
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Fade-out time of a shortened step");
        ImGui::SameLine(0, 10); ImGui::TextUnformatted("Curve:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(60.0f);
        if(windowControl(trackControlKey(ti, "durCurve"), [&](){ return ImGui::DragFloat("##durCurve", &tc.durCurve, 0.05f, -8.0f, 8.0f, "%.2f"); })) {
            tc.durCurve = ofClamp(tc.durCurve, -8.0f, 8.0f);
            fadeChanged = true;
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Shape of the fade: 0 = straight, negative = fast at first");
        if(fadeChanged) sendTrackConfigScalars(ti);
        bool durChanged = false;
        ImGui::SameLine(0, 16);
        if(ImGui::SmallButton("FULL##dur")) {
            std::fill(td.stepDur.begin(), td.stepDur.end(), 1.0f);
            durChanged = true;
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Every step plays the whole sound again");
        ImGui::Spacing();

        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);
            const int pai = ((si - td.shift) % ns + ns) % ns;
            float& val = td.stepDur[pai];
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const std::string sid = "##dur" + std::to_string(si);
            ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, PARAM_H));
            stepMenu(ti, "stepDur", pai);
            if(ImGui::IsItemHovered()) {
                if(val >= 0.999f) ImGui::SetTooltip("Whole sound");
                else              ImGui::SetTooltip("%.0f%% of the sound", val * 100.0f);
            }
            // Click+drag paints every column the mouse passes over.
            if(ImGui::IsItemActive() && durPaintTrack == -1) durPaintTrack = ti;
            if(durPaintTrack == ti && ImGui::IsMouseDown(0)) {
                const ImVec2 mouse = ImGui::GetIO().MousePos;
                if(mouse.x >= pos.x && mouse.x < pos.x + sw) {
                    // A few pixels at the top snap to the whole sound.
                    const float t = 1.0f - ofClamp((mouse.y - pos.y - 2.0f) / (PARAM_H - 2.0f), 0.0f, 1.0f);
                    if(val != t) { val = t; durChanged = true; }
                }
            }
            const int  beatGroup = (si / tc.stepsPerBeat) % 2;
            const bool isPlayhead = (si == visualPlayhead);
            const ImVec2 bmax(pos.x + sw, pos.y + PARAM_H);
            dl->AddRectFilled(pos, bmax, ImGui::ColorConvertFloat4ToU32(isPlayhead ? playheadCol : beatPalette[beatGroup].off), STEP_ROUND);
            if(isPlayhead)
                dl->AddRectFilled(pos, ImVec2(bmax.x, pos.y + 3.0f), IM_COL32(255, 255, 255, 220), STEP_ROUND);
            const float top = pos.y + PARAM_H * (1.0f - val);
            if(bmax.y > top + 0.5f)
                dl->AddRectFilled(ImVec2(pos.x + 1, top), ImVec2(bmax.x - 1, bmax.y),
                                  isPlayhead ? IM_COL32(255, 255, 255, 180)
                                             : ImGui::ColorConvertFloat4ToU32(beatPalette[beatGroup].on));
        }
        if(durChanged) fireStepParams(ti);
        ImGui::Spacing();
    }
}

// EQ
void scRhythmBox::drawEqTab(const TrackView& v) {
    const int ti = v.ti;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    float sw = v.sw;
    {
        ImGui::Spacing();

        // Enable toggle
        {
            bool en = tc.eqEnabled;
            if(en) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.30f, 1.0f));
            if(windowControl(trackControlKey(ti, "eqEnabled"), [&](){ return ImGui::SmallButton(en ? "EQ ON" : "EQ OFF"); })) {
                tc.eqEnabled = !tc.eqEnabled;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("eqEnabled", tc.eqEnabled ? 1.0f : 0.0f);
            }
            if(en) ImGui::PopStyleColor();
        }

        // ── Frequency response curve ─────────────────────────────────────────
        ImGui::Spacing();
        float eqW = std::max(ImGui::GetContentRegionAvail().x, 180.0f);
        const float eqH = 64.0f;
        ImVec2 eqPos = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(eqW, eqH));

        dl->AddRectFilled(eqPos, ImVec2(eqPos.x + eqW, eqPos.y + eqH),
                          IM_COL32(22, 22, 22, 255));

        // Biquad helpers — all as lambdas
        struct Bq { float b0, b1, b2, a1, a2; };
        auto evalBq = [](const Bq& q, float f, float SR) -> float {
            float w  = 2.0f * (float)M_PI * f / SR;
            float cw = cosf(w), c2w = cosf(2*w);
            float sw = sinf(w), s2w = sinf(2*w);
            float nr = q.b0 + q.b1*cw + q.b2*c2w;
            float ni = q.b1*sw + q.b2*s2w;
            float dr = 1.0f + q.a1*cw + q.a2*c2w;
            float di = q.a1*sw + q.a2*s2w;
            return sqrtf(std::max((nr*nr + ni*ni) / std::max(dr*dr + di*di, 1e-20f), 1e-20f));
        };
        float eqSampleRate = (float)scPreferences().hardwareSampleRate;
        if(!allServers.empty() && allServers.front() != nullptr) {
            eqSampleRate = (float)allServers.front()->getSampleRate();
        }
        float hpFreq = std::max(tc.eqHPFreq, 20.0f);
        float hpQ    = std::max(tc.eqHPQ,    0.01f);
        {
            float w0 = 2.0f*(float)M_PI*hpFreq/eqSampleRate, cw = cosf(w0), sw_ = sinf(w0);
            float alpha = sw_ / (2.0f * hpQ), a0 = 1.0f + alpha;
            Bq hpBq = {(1+cw)*0.5f/a0, -(1+cw)/a0, (1+cw)*0.5f/a0, -2*cw/a0, (1-alpha)/a0};

            float pkFreq = std::max(tc.eqPeakFreq, 20.0f);
            float pkQ    = std::max(tc.eqPeakQ,    0.1f);
            float A = powf(10.0f, tc.eqPeakGain / 40.0f);
            float w0p = 2.0f*(float)M_PI*pkFreq/eqSampleRate, cwp = cosf(w0p), swp = sinf(w0p);
            float alphap = swp / (2.0f * pkQ), a0p = 1.0f + alphap / A;
            Bq pkBq = {(1+alphap*A)/a0p, -2*cwp/a0p, (1-alphap*A)/a0p, -2*cwp/a0p, (1-alphap/A)/a0p};

            float lpFreq = std::max(tc.eqLPFreq, 20.0f);
            float lpQ    = std::max(tc.eqLPQ,    0.01f);
            float w0l = 2.0f*(float)M_PI*lpFreq/eqSampleRate, cwl = cosf(w0l), swl = sinf(w0l);
            float alphal = swl / (2.0f * lpQ), a0l = 1.0f + alphal;
            Bq lpBq = {(1-cwl)*0.5f/a0l, (1-cwl)/a0l, (1-cwl)*0.5f/a0l, -2*cwl/a0l, (1-alphal)/a0l};

            constexpr int EQ_PTS  = 200;
            constexpr float FMIN  = 20.0f, FMAX = 20000.0f;
            constexpr float DB_RANGE = 18.0f;
            float midY = eqPos.y + eqH * 0.5f;

            // 0 dB grid line
            dl->AddLine(ImVec2(eqPos.x, midY), ImVec2(eqPos.x + eqW, midY),
                        IM_COL32(60, 60, 60, 150));

            // Frequency grid lines at 100, 1k, 10kHz
            for(float fg : {100.0f, 1000.0f, 10000.0f}) {
                float gx = eqPos.x + logf(fg/FMIN) / logf(FMAX/FMIN) * eqW;
                dl->AddLine(ImVec2(gx, eqPos.y), ImVec2(gx, eqPos.y + eqH),
                            IM_COL32(50, 50, 50, 120));
            }

            // Draw curve
            std::vector<ImVec2> pts;
            pts.reserve(EQ_PTS);
            for(int pi = 0; pi < EQ_PTS; pi++) {
                float t  = (float)pi / (EQ_PTS - 1);
                float f  = FMIN * powf(FMAX / FMIN, t);
                float db = 20.0f * log10f(
                    std::max(evalBq(hpBq, f, eqSampleRate) * evalBq(pkBq, f, eqSampleRate) * evalBq(lpBq, f, eqSampleRate),
                             1e-6f));
                db = ofClamp(db, -DB_RANGE, DB_RANGE);
                float x = eqPos.x + t * eqW;
                float y = midY - (db / DB_RANGE) * (eqH * 0.5f - 4.0f);
                pts.push_back({x, y});
            }
            ImU32 curveCol = tc.eqEnabled
                             ? IM_COL32(100, 210, 120, 230)
                             : IM_COL32(100, 100, 100, 150);
            dl->AddPolyline(pts.data(), (int)pts.size(), curveCol, false, 2.0f);
        }
        dl->AddRect(eqPos, ImVec2(eqPos.x + eqW, eqPos.y + eqH),
                    IM_COL32(70, 70, 70, 200));

        // ── Controls ─────────────────────────────────────────────────────────
        ImGui::Spacing();
        bool eqChanged = false;

        // HP band
        ImGui::TextUnformatted("HP:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(80.0f);
        if(windowControl(trackControlKey(ti, "eqHPFreq"), [&](){ return ImGui::DragFloat("##hpf", &tc.eqHPFreq, 5.0f, 20.0f, 18000.0f, "%.0f Hz"); })) eqChanged = true;
        ImGui::SameLine(0, 8); ImGui::TextUnformatted("Q:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(60.0f);
        if(windowControl(trackControlKey(ti, "eqHPQ"), [&](){ return ImGui::DragFloat("##hpq", &tc.eqHPQ, 0.01f, 0.1f, 4.0f, "%.2f"); })) eqChanged = true;

        // Peak band
        ImGui::SameLine(0, 16); ImGui::TextUnformatted("PK:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(80.0f);
        if(windowControl(trackControlKey(ti, "eqPeakFreq"), [&](){ return ImGui::DragFloat("##pkf", &tc.eqPeakFreq, 5.0f, 20.0f, 20000.0f, "%.0f Hz"); })) eqChanged = true;
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(60.0f);
        if(windowControl(trackControlKey(ti, "eqPeakGain"), [&](){ return ImGui::DragFloat("##pkg", &tc.eqPeakGain, 0.2f, -24.0f, 24.0f, "%.1f dB"); })) eqChanged = true;
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(60.0f);
        if(windowControl(trackControlKey(ti, "eqPeakQ"), [&](){ return ImGui::DragFloat("##pkq", &tc.eqPeakQ, 0.05f, 0.1f, 8.0f, "Q%.2f"); })) eqChanged = true;

        // LP band
        ImGui::SameLine(0, 16); ImGui::TextUnformatted("LP:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(80.0f);
        if(windowControl(trackControlKey(ti, "eqLPFreq"), [&](){ return ImGui::DragFloat("##lpf", &tc.eqLPFreq, 20.0f, 200.0f, 20000.0f, "%.0f Hz"); })) eqChanged = true;
        ImGui::SameLine(0, 8); ImGui::TextUnformatted("Q:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(60.0f);
        if(windowControl(trackControlKey(ti, "eqLPQ"), [&](){ return ImGui::DragFloat("##lpq", &tc.eqLPQ, 0.01f, 0.1f, 4.0f, "%.2f"); })) eqChanged = true;

        if(eqChanged) {
            for(auto& [srv, synths] : trackSynths) {
                if(ti < (int)synths.size() && synths[ti]) {
                    synths[ti]->set("eqEnabled",  tc.eqEnabled  ? 1.0f : 0.0f);
                    synths[ti]->set("eqHPFreq",   tc.eqHPFreq);
                    synths[ti]->set("eqHPRq",     1.0f / std::max(tc.eqHPQ,   0.01f));
                    synths[ti]->set("eqPeakFreq", tc.eqPeakFreq);
                    synths[ti]->set("eqPeakGain", tc.eqPeakGain);
                    synths[ti]->set("eqPeakRq",   1.0f / std::max(tc.eqPeakQ, 0.01f));
                    synths[ti]->set("eqLPFreq",   tc.eqLPFreq);
                    synths[ti]->set("eqLPRq",     1.0f / std::max(tc.eqLPQ,   0.01f));
                }
            }
        }

        ImGui::Spacing();
    }
}

// EUC: euclidean fills
void scRhythmBox::drawEuclidTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    int ns = v.ns;
    {
        ImGui::Spacing();

        // Clamp euclSteps to a sensible range
        if(tc.euclSteps < 1) tc.euclSteps = ns;

        ImGui::TextUnformatted("Fills:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(50.0f);
        if(windowControl(trackControlKey(ti, "euclPulses"), [&](){ return ImGui::DragInt("##ek", &tc.euclPulses, 0.2f, 0, std::max(tc.euclSteps, 1)); }))
            tc.euclPulses = ofClamp(tc.euclPulses, 0, std::max(tc.euclSteps, 1));

        ImGui::SameLine(0, 10); ImGui::TextUnformatted("Steps:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(50.0f);
        if(windowControl(trackControlKey(ti, "euclSteps"), [&](){ return ImGui::DragInt("##es", &tc.euclSteps, 0.2f, 1, MAX_STEPS); }))
            tc.euclSteps = ofClamp(tc.euclSteps, 1, MAX_STEPS);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Length of the euclidean pattern.\nIf different from sequence steps, the pattern is cut or repeated.");

        ImGui::SameLine(0, 10); ImGui::TextUnformatted("Offset:");
        ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(50.0f);
        if(windowControl(trackControlKey(ti, "euclOffset"), [&](){ return ImGui::DragInt("##eo", &tc.euclOffset, 0.2f, 0, std::max(tc.euclSteps - 1, 0)); }))
            tc.euclOffset = ofClamp(tc.euclOffset, 0, std::max(tc.euclSteps - 1, 0));

        ImGui::SameLine(0, 12);
        if(ImGui::SmallButton("Fill Steps")) {
            int patLen = std::max(tc.euclSteps, 1);
            auto pattern = euclideanRhythm(tc.euclPulses, patLen);
            td.stepOn.resize(ns, false);
            for(int si = 0; si < ns; si++) {
                // Apply offset rotation within the pattern, then cut/repeat to fill ns
                int pi = ((si - tc.euclOffset) % patLen + patLen) % patLen;
                td.stepOn[si] = pattern[pi];
            }
            sendStepDataToAll(ti);
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Distribute %d pulses in a %d-step euclidean pattern,\nthen cut/repeat to fill %d sequence steps.",
                              tc.euclPulses, std::max(tc.euclSteps, 1), ns);

        ImGui::Spacing();
    }
}

// REV: per-step reverse
void scRhythmBox::drawRevTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4 playheadCol = v.playheadCol;
    const BeatColors* beatPalette = v.beatPalette;
    {
        td.stepReverse.resize(ns, false);

        bool revChanged = false;
        ImGui::Spacing();

        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);  // same uniform gap as step buttons

            // Apply shift correction — same as all other tabs so that button at screen
            // position si controls the same data slot that SC reads when stepIdx == si.
            int  ri         = ((si - td.shift) % ns + ns) % ns;
            int  beatGroup  = (si / tc.stepsPerBeat) % 2;
            bool isPlayhead = (si == visualPlayhead);
            bool isRev      = (ri < (int)td.stepReverse.size()) && td.stepReverse[ri];

            ImVec2 pos  = ImGui::GetCursorScreenPos();
            std::string sid = "##rev" + std::to_string(si);
            ImGui::InvisibleButton(sid.c_str(), ImVec2(sw, STEP_H));
            stepMenu(ti, "stepReverse", ri);

            // Paint gesture: latch value on first press, then apply across any
            // column the mouse passes over (same IsItemActive drag pattern as step buttons).
            bool mouseDown = ImGui::IsMouseDown(0);
            if(ImGui::IsItemActivated() && revPaintTrack == -1) {
                revPaintTrack = ti;
                revPaintValue = !isRev;
            }
            if(revPaintTrack == ti && mouseDown) {
                float mx = ImGui::GetIO().MousePos.x;
                if(mx >= pos.x && mx < pos.x + sw) {
                    if(ri < (int)td.stepReverse.size() && (bool)td.stepReverse[ri] != revPaintValue) {
                        td.stepReverse[ri] = revPaintValue;
                        revChanged = true;
                    }
                }
            }


            // Draw button
            ImU32 bgCol, textCol;
            if(isRev) {
                bgCol   = IM_COL32(180, 50, 50, 255);   // red when reversed
                textCol = IM_COL32(255, 255, 255, 255);
            } else {
                ImVec4 bg4 = isPlayhead ? playheadCol : beatPalette[beatGroup].off;
                bgCol   = ImGui::ColorConvertFloat4ToU32(bg4);
                textCol = IM_COL32(100, 100, 100, 180);
            }
            ImVec2 bmax = ImVec2(pos.x + sw, pos.y + STEP_H);
            dl->AddRectFilled(pos, bmax, bgCol, STEP_ROUND);
            if(isPlayhead && !isRev)
                dl->AddRectFilled(pos, ImVec2(bmax.x, pos.y + 3.0f),
                                  IM_COL32(255, 255, 255, 220), STEP_ROUND);

            // "R" label in center
            ImVec2 tpos = ImVec2(pos.x + sw * 0.5f - 4.0f, pos.y + STEP_H * 0.5f - 7.0f);
            dl->AddText(tpos, textCol, "R");
        }

        if(!ImGui::IsMouseDown(0) && revPaintTrack == ti) revPaintTrack = -1;
        if(revChanged) sendStepDataToAll(ti);

        ImGui::Spacing();
    }
}

// ARP
void scRhythmBox::drawArpTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    TrackConfig& tc = v.tc;
    ImDrawList* dl = v.dl;
    int ns = v.ns;
    float sw = v.sw;
    int visualPlayhead = v.visualPlayhead;
    const ImVec4 playheadCol = v.playheadCol;
    const BeatColors* beatPalette = v.beatPalette;
    {
        td.stepArp     .resize(ns, false);
        td.stepArpSpeed.resize(ns, 4.0f);

        bool arpChanged = false;
        ImGui::Spacing();

        // ── Row 1: per-step arp enable toggles ────────────────────────────────
        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);
            int  ri         = ((si - td.shift) % ns + ns) % ns;
            int  beatGroup  = (si / tc.stepsPerBeat) % 2;
            bool isPlayhead = (si == visualPlayhead);
            bool isArp      = (ri < (int)td.stepArp.size()) && td.stepArp[ri];

            ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton(("##arpstep" + std::to_string(si)).c_str(), ImVec2(sw, STEP_H));
            stepMenu(ti, "stepArp", ri);

            bool mouseDown = ImGui::IsMouseDown(0);
            if(ImGui::IsItemActivated() && arpPaintTrack == -1) {
                arpPaintTrack = ti;
                arpPaintValue = !isArp;
            }
            if(arpPaintTrack == ti && mouseDown) {
                float mx = ImGui::GetIO().MousePos.x;
                if(mx >= pos.x && mx < pos.x + sw) {
                    if(ri < (int)td.stepArp.size() && td.stepArp[ri] != arpPaintValue) {
                        td.stepArp[ri] = arpPaintValue;
                        arpChanged = true;
                    }
                }
            }


            ImU32 bgCol = isArp ? IM_COL32(40, 160, 80, 255)
                                : ImGui::ColorConvertFloat4ToU32(isPlayhead ? playheadCol : beatPalette[beatGroup].off);
            ImU32 textCol = isArp ? IM_COL32(255,255,255,255) : IM_COL32(100,100,100,180);
            ImVec2 bmax = {pos.x + sw, pos.y + STEP_H};
            dl->AddRectFilled(pos, bmax, bgCol, STEP_ROUND);
            if(isPlayhead && !isArp)
                dl->AddRectFilled(pos, {bmax.x, pos.y + 3.f}, IM_COL32(255,255,255,220), STEP_ROUND);
            dl->AddText({pos.x + sw*0.5f - 4.f, pos.y + STEP_H*0.5f - 7.f}, textCol, "A");
        }
        if(!ImGui::IsMouseDown(0) && arpPaintTrack == ti) arpPaintTrack = -1;

        // ── Row 2: per-step arp speed (DragFloat, only interactive when arp on) ─
        ImGui::Spacing();
        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);
            int ri     = ((si - td.shift) % ns + ns) % ns;
            bool isArp = (ri < (int)td.stepArp.size()) && td.stepArp[ri];
            float& spd = (ri < (int)td.stepArpSpeed.size()) ? td.stepArpSpeed[ri]
                                                             : td.stepArpSpeed[0];
            ImGui::PushID(si + 1000);
            if(!isArp) ImGui::BeginDisabled();
            ImGui::SetNextItemWidth(sw);
            if(td.arpSpeedMode == 0) {
                // DIV mode: divisions per beat
                if(ImGui::DragFloat("##as", &spd, 0.25f, 0.25f, 64.0f, "%.2g")) {
                    spd = std::max(0.25f, spd);
                    arpChanged = true;
                }
                if(ImGui::IsItemHovered()) {
                    const char* n = (spd <= 0.26f) ? "whole" : (spd <= 0.51f) ? "half" :
                                    (spd <= 1.01f) ? "quarter" : (spd <= 2.01f) ? "8th" :
                                    (spd <= 4.01f) ? "16th"    : (spd <= 8.01f) ? "32nd" : "fast";
                    ImGui::SetTooltip("%.2f div/beat (%s)", spd, n);
                }
            } else {
                // MIDI mode: note number → Hz (tonal retriggering)
                if(ImGui::DragFloat("##as", &spd, 1.0f, 0.0f, 127.0f, "%.0f")) {
                    spd = ofClamp(std::round(spd), 0.0f, 127.0f);
                    arpChanged = true;
                }
                if(ImGui::IsItemHovered()) {
                    // MIDI note name helper
                    static const char* noteNames[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
                    int note = (int)spd;
                    float hz = 440.0f * std::pow(2.0f, (note - 69) / 12.0f);
                    ImGui::SetTooltip("MIDI %d (%s%d) = %.1f Hz", note,
                        noteNames[note % 12], note / 12 - 1, hz);
                }
            }
            if(!isArp) ImGui::EndDisabled();
            stepMenu(ti, "stepArpSpeed", ri);
            ImGui::PopID();
        }

        if(arpChanged) sendStepDataToAll(ti);

        // ── Fill all steps ────────────────────────────────────────────────────
        {
            static float arpFillDiv  = 4.0f;
            static int   arpFillMidi = 60;
            ImGui::Spacing();
            if(td.arpSpeedMode == 0) {
                ImGui::SetNextItemWidth(60.0f);
                ImGui::DragFloat("##arpfillval", &arpFillDiv, 0.25f, 0.25f, 64.0f, "%.2g");
            } else {
                ImGui::SetNextItemWidth(60.0f);
                ImGui::DragInt("##arpfillval", &arpFillMidi, 1, 0, 127);
            }
            ImGui::SameLine(0, 6);
            if(ImGui::Button("Fill All##arpfill")) {
                td.stepArpSpeed.resize(ns, 4.0f);
                float v = (td.arpSpeedMode == 0) ? arpFillDiv : (float)arpFillMidi;
                for(int si = 0; si < ns; si++) td.stepArpSpeed[si] = v;
                sendStepDataToAll(ti);
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Set all steps to this value");
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // ── Row 1: ARP ON (big) | DIV/MIDI | GLOB | Global speed ─────────────
        // ARP ON/OFF — large prominent button
        {
            bool arpEn = td.arpEnabled;
            ImVec4 enCol = arpEn ? ImVec4(0.18f, 0.65f, 0.32f, 1.f) : ImVec4(0.18f, 0.20f, 0.25f, 1.f);
            ImVec4 enHov = arpEn ? ImVec4(0.24f, 0.78f, 0.42f, 1.f) : ImVec4(0.26f, 0.30f, 0.38f, 1.f);
            ImVec4 enAct = arpEn ? ImVec4(0.14f, 0.55f, 0.26f, 1.f) : ImVec4(0.30f, 0.35f, 0.45f, 1.f);
            ImGui::PushStyleColor(ImGuiCol_Button,        enCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, enHov);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  enAct);
            if(windowControl(trackControlKey(ti, "arpEnabled"), [&](){ return ImGui::Button(arpEn ? "ARP  ON##arpon" : "ARP OFF##arpon", {88.f, 26.f}); })) {
                td.arpEnabled = !td.arpEnabled;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("arpEnabled", td.arpEnabled ? 1.0f : 0.0f);
            }
            ImGui::PopStyleColor(3);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Enable step arpeggiation.\nEach arp trigger restarts the sample\nat the next pitch step.");
        }
        ImGui::SameLine(0, 6);
        // DIV/MIDI speed mode toggle
        {
            bool isMidi = (td.arpSpeedMode == 1);
            ImVec4 mCol = isMidi ? ImVec4(0.44f, 0.30f, 0.68f, 1.f) : ImVec4(0.18f, 0.20f, 0.25f, 1.f);
            ImVec4 mHov = isMidi ? ImVec4(0.54f, 0.40f, 0.78f, 1.f) : ImVec4(0.26f, 0.30f, 0.38f, 1.f);
            ImGui::PushStyleColor(ImGuiCol_Button,        mCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mHov);
            if(windowControl(trackControlKey(ti, "arpSpeedMode"), [&](){ return ImGui::Button(isMidi ? "MIDI##arpmode" : " DIV##arpmode", {48.f, 26.f}); })) {
                td.arpSpeedMode = 1 - td.arpSpeedMode;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("arpSpeedMode", (float)td.arpSpeedMode);
            }
            ImGui::PopStyleColor(2);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("DIV: step speed = divisions/beat (BPM-synced)\nMIDI: step speed = MIDI note → Hz (free)");
        }
        ImGui::SameLine(0, 14);
        // GLOB ON/OFF
        {
            bool gArp = td.globalArpEnabled;
            ImVec4 gc = gArp ? ImVec4(0.64f, 0.44f, 0.08f, 1.f) : ImVec4(0.18f, 0.20f, 0.25f, 1.f);
            ImVec4 gh = gArp ? ImVec4(0.76f, 0.54f, 0.16f, 1.f) : ImVec4(0.26f, 0.30f, 0.38f, 1.f);
            ImGui::PushStyleColor(ImGuiCol_Button, gc);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, gh);
            if(windowControl(trackControlKey(ti, "globalArpEnabled"), [&](){ return ImGui::Button("GLOB##garp", {50.f, 26.f}); })) {
                td.globalArpEnabled = !td.globalArpEnabled;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("globalArpEnabled", td.globalArpEnabled ? 1.0f : 0.0f);
            }
            ImGui::PopStyleColor(2);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("GLOB: ignore per-step speed, use global speed for all steps.\nRequires ARP ON.");
        }
        ImGui::SameLine(0, 4);
        // Global speed field (disabled when GLOB OFF)
        {
            float gs = td.globalArpSpeed;
            bool inMidi = (td.arpSpeedMode == 1);
            if(!td.globalArpEnabled) ImGui::BeginDisabled();
            ImGui::SetNextItemWidth(54.0f);
            if(inMidi) {
                if(windowControl(trackControlKey(ti, "globalArpSpeed"), [&](){ return ImGui::DragFloat("##garpspd", &gs, 1.0f, 0.0f, 127.0f, "%.0f"); })) {
                    gs = ofClamp(std::round(gs), 0.0f, 127.0f);
                    td.globalArpSpeed = gs;
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti])
                            synths[ti]->set("globalArpSpeed", gs);
                }
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Global arp speed (MIDI note → Hz)");
            } else {
                if(windowControl(trackControlKey(ti, "globalArpSpeed"), [&](){ return ImGui::DragFloat("##garpspd", &gs, 0.25f, 0.25f, 64.0f, "%.2g"); })) {
                    gs = std::max(0.25f, gs);
                    td.globalArpSpeed = gs;
                    for(auto& [srv, synths] : trackSynths)
                        if(ti < (int)synths.size() && synths[ti])
                            synths[ti]->set("globalArpSpeed", gs);
                }
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("Global arp speed (div/beat)");
            }
            if(!td.globalArpEnabled) ImGui::EndDisabled();
        }

        ImGui::Spacing();
        // ── Row 2: Intv / Mod / Gate (dimmed when ARP OFF) ────────────────────
        if(!td.arpEnabled) ImGui::BeginDisabled();
        ImGui::TextUnformatted("Intv");
        ImGui::SameLine(0, 4);
        {
            float intv = td.arpInterval;
            ImGui::SetNextItemWidth(52.0f);
            if(windowControl(trackControlKey(ti, "arpInterval"), [&](){ return ImGui::DragFloat("##arpinterval", &intv, 1.0f, -24.0f, 24.0f, "%.0f"); })) {
                intv = std::round(ofClamp(intv, -24.0f, 24.0f));
                td.arpInterval = intv;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("arpInterval", td.arpInterval);
            }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Semitones per arp step.\nEach successive trigger transposes by this amount.");
        }
        ImGui::SameLine(0, 10);
        ImGui::TextUnformatted("Mod");
        ImGui::SameLine(0, 4);
        {
            int modulo = td.arpModulo;
            ImGui::SetNextItemWidth(44.0f);
            if(windowControl(trackControlKey(ti, "arpModulo"), [&](){ return ImGui::DragInt("##arpmodulo", &modulo, 1, 1, 16); })) {
                modulo = ofClamp(modulo, 1, 16);
                td.arpModulo = modulo;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("arpModulo", (float)td.arpModulo);
            }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Wrap arp counter after N steps\n(e.g. Mod=4 → 4 pitch steps then repeat)");
        }
        ImGui::SameLine(0, 10);
        ImGui::TextUnformatted("Gate");
        ImGui::SameLine(0, 4);
        {
            float gw = td.arpGateWidth;
            ImGui::SetNextItemWidth(52.0f);
            if(windowControl(trackControlKey(ti, "arpGateWidth"), [&](){ return ImGui::DragFloat("##arpgatewidth", &gw, 0.01f, 0.0f, 1.0f, "%.2f"); })) {
                gw = ofClamp(gw, 0.0f, 1.0f);
                td.arpGateWidth = gw;
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("arpGateWidth", td.arpGateWidth);
            }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Gate width fraction (0=short, 1=full)\nOnly active in mono+arp mode.");
        }
        if(!td.arpEnabled) ImGui::EndDisabled();
        ImGui::Spacing();
    }
}

// SHAPER: per-step tanh drive
void scRhythmBox::drawShaperTab(const TrackView& v) {
    const int ti = v.ti;
    TrackData& td = v.td;
    int ns = v.ns;
    float sw = v.sw;
    {
        td.stepShape.resize(MAX_STEPS, 0.0f);
        ImGui::TextDisabled("Tanh clipper drive per step: 0 = clean, higher values = more distortion.");
        bool changed = false;
        for(int si = 0; si < ns; ++si) {
            if(si) ImGui::SameLine(0, STEP_GAP);
            const int i = ((si - td.shift) % ns + ns) % ns;
            ImGui::PushID(si);
            changed |= ImGui::VSliderFloat("##shape", {sw, PARAM_H}, &td.stepShape[i], 0.f, 20.f, "");
            stepMenu(ti, "stepShape", i);

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Tanh clipper drive: %.2f\nRight-click: value / publish / timeline", td.stepShape[i]);
            ImGui::PopID();
        }
        if(changed) fireStepParams(ti);
        ImGui::Spacing();
    }
}
