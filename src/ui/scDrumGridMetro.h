//
//  scDrumGridMetro.h
//  ofxOceanodeSuperCollider
//
//  The timeline Drum Grid's "Metro" tab: the row in focus as a MetroBox lane
//  (ui/scDrumGridMetroRows.h holds what it does; this draws it). The controls
//  are MetroBox's own (scMetroBox::fields(): names, ranges, note values and
//  tooltips come from the node), so the tab and the Box never drift apart.
//

#pragma once

#include "scDrumGridMetroRows.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "imgui.h"
#include "../nodes/boxSynths/metroBox/scMetroBox.h"

namespace scDrumGridMetro {

inline void draw(ofxOceanodeTimelineDrumToolContext& context) {
    auto& lane = context.lane;
    if(context.row < 0 || context.row >= static_cast<int>(lane.drumRows.size())) { ImGui::TextDisabled("No row in focus"); return; }
    State st = load(lane);
    auto& drumRow = lane.drumRows[static_cast<size_t>(context.row)];
    ImGui::Text("Row: %s", drumRow.name.c_str());
    if(context.row >= metrobox::MAX_LAYERS) {
        ImGui::TextDisabled("Only the first %d rows can be generated.", metrobox::MAX_LAYERS);
        return;
    }
    auto found = st.rows.find(drumRow.slot);
    const bool on = found != st.rows.end() && found->second.on;
    if(!on) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("This row's hits become a MetroBox lane: a rhythm from a few settings, that goes on changing "
                            "from repeat to repeat. The controls change it live, while it plays.");
        ImGui::PopTextWrapPos();
        if(ImGui::Button("Generate this row", ImVec2(-FLT_MIN, 0.0f))) {
            auto& row = st.rows[drumRow.slot];
            row.on = true;
            if(row.layer.name == "Lane") row.layer.name = drumRow.name;
            render(st, lane, context.contentBeats);
            store(lane, st);
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Replaces the row's hits with the lane's (one undo step).\nFreeze keeps the hits as ordinary hits.");
        return;
    }
    auto& row = found->second;
    auto& layer = row.layer;
    bool changed = false;
    if(ImGui::Button("Freeze row")) {
        st.rows.erase(found);
        store(lane, st);
        return;
    }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the hits as ordinary hits (the first repeat's) and lets go of the lane's settings");
    ImGui::SameLine();
    if(hashRow(drumRow) != row.rendered) ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.3f, 1.0f), "Hits changed by hand: a control writes the lane over them");
    else ImGui::TextDisabled("%d hits in the first repeat", static_cast<int>(drumRow.steps.size()));

    const float labelWidth = ImGui::CalcTextSize("Relation amount").x + ImGui::GetStyle().ItemSpacing.x;
    auto label = [&](const std::string& text) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text.c_str());
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    static const std::map<std::string, const char*> sections = {{"Every", "Main"}, {"Pattern", "Pattern"}, {"Swing", "Feel"},
        {"Longer on strong", "Shape"}, {"Phrase", "Over time"}, {"Relation", "Other rows"}, {"Mutate", "Evolution"}};
    for(const auto& field : scMetroBox::fields()) {
        if(field.name == "Mute" || field.name == "Undo" || field.name == "Redo") continue;   // (the row's own mute; the timeline's undo)
        if(const auto section = sections.find(field.name); section != sections.end()) ImGui::SeparatorText(section->second);
        ImGui::PushID(field.name.c_str());
        switch(field.kind) {
            case scMetroBox::F_FLOAT: {
                label(field.name);
                if(ImGui::SliderFloat("##v", &(layer.*(field.f)), field.min, field.max, "%.2f")) changed = true;
                break;
            }
            case scMetroBox::F_INT: {
                label(field.name);
                if(ImGui::SliderInt("##v", &(layer.*(field.i)), static_cast<int>(field.min), static_cast<int>(field.max))) changed = true;
                break;
            }
            case scMetroBox::F_BOOL: {
                if(ImGui::Checkbox(field.name.c_str(), &(layer.*(field.b)))) changed = true;
                break;
            }
            case scMetroBox::F_ENUM: {
                label(field.name);
                int& value = layer.*(field.i);
                value = std::clamp(value, 0, static_cast<int>(field.options.size()) - 1);
                if(ImGui::BeginCombo("##v", field.options[static_cast<size_t>(value)].c_str())) {
                    for(int i = 0; i < static_cast<int>(field.options.size()); ++i)
                        if(ImGui::Selectable(field.options[static_cast<size_t>(i)].c_str(), i == value)) { value = i; changed = true; }
                    ImGui::EndCombo();
                }
                break;
            }
            case scMetroBox::F_NOTE: {
                label(field.name);
                int& ticks = layer.*(field.i);
                const auto& notes = *field.notes;
                int nearest = 0;
                for(int i = 0; i < static_cast<int>(notes.size()); ++i)
                    if(std::abs(notes[static_cast<size_t>(i)].first - ticks) < std::abs(notes[static_cast<size_t>(nearest)].first - ticks)) nearest = i;
                if(ImGui::BeginCombo("##v", notes[static_cast<size_t>(nearest)].second.c_str())) {
                    for(int i = 0; i < static_cast<int>(notes.size()); ++i)
                        if(ImGui::Selectable(notes[static_cast<size_t>(i)].second.c_str(), i == nearest)) { ticks = notes[static_cast<size_t>(i)].first; changed = true; }
                    ImGui::EndCombo();
                }
                break;
            }
            case scMetroBox::F_LANE: {
                // Another row (the engine's lane n is the grid's row n)
                label(field.name);
                int& value = layer.*(field.i);
                const int rows = std::min<int>(metrobox::MAX_LAYERS, static_cast<int>(lane.drumRows.size()));
                value = std::clamp(value, 0, rows);
                const std::string shown = value == 0 ? "None" : lane.drumRows[static_cast<size_t>(value - 1)].name;
                if(ImGui::BeginCombo("##v", shown.c_str())) {
                    if(ImGui::Selectable("None", value == 0)) { value = 0; changed = true; }
                    for(int i = 0; i < rows; ++i) {
                        if(i == context.row) continue;
                        if(ImGui::Selectable((lane.drumRows[static_cast<size_t>(i)].name + "##" + std::to_string(i)).c_str(), value == i + 1)) { value = i + 1; changed = true; }
                    }
                    ImGui::EndCombo();
                }
                break;
            }
            case scMetroBox::F_ACTION: {
                static std::mt19937 generator{std::random_device{}()};
                if(field.action == scMetroBox::ACT_REROLL) {
                    if(ImGui::Button("Re-roll")) { layer.seed = std::uniform_int_distribution<int>(1, 99999)(generator); layer.ops.clear(); changed = true; }
                } else if(field.action == scMetroBox::ACT_MUTATE) {
                    ImGui::BeginDisabled(metrobox::changeZone(layer.change) == metrobox::CHANGE_FIXED);
                    if(ImGui::Button("Mutate")) {
                        // (The engine's own mutation, on this lane: its genome grows by one operator.)
                        metrobox::Engine engine;
                        configure(engine, st, lane, engineSeed(st, st.take));
                        engine.mutate(context.row, 0, static_cast<uint32_t>(generator()));
                        layer.ops = engine.layers[static_cast<size_t>(context.row)].ops;
                        layer.seed = engine.layers[static_cast<size_t>(context.row)].seed;
                        changed = true;
                    }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                }
                break;
            }
        }
        if(!field.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", field.tooltip.c_str());
        ImGui::PopID();
    }

    ImGui::Separator();
    label("Seed (all rows)");
    if(ImGui::DragInt("##metroSeed", &st.seed, 1.0f, 0, 99999, st.seed == 0 ? "0 (new each time)" : "%d")) { st.seed = std::clamp(st.seed, 0, 99999); changed = true; }
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Above 0: every repeat plays what this seed gives at that place, so a render repeats.\n"
                          "0: no seed, new material each time the clip starts.\nThe grid shows the first repeat; the pattern goes on changing in the next ones.");
    if(changed) {
        render(st, lane, context.contentBeats);
        store(lane, st);
    }
}

// Once, when the addon registers its nodes
inline void registerTool() {
    auto tool = hooks();
    tool.draw = [](ofxOceanodeTimelineDrumToolContext& context) { draw(context); };
    ofxOceanodeTimelineRegisterDrumTool(std::move(tool));
}

}  // namespace scDrumGridMetro

#else

namespace scDrumGridMetro { inline void registerTool() {} }

#endif
