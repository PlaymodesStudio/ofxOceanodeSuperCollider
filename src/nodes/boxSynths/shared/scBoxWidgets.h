#pragma once
//
//  scBoxWidgets.h
//  ofxOceanodeSuperCollider
//
//  The Box windows' common widgets: a section header (with an optional On
//  box), a labelled slider / int slider / combo, a toggle, and the column
//  layout. Every Box drew these with its own copy; the copies differed only
//  in what they call for the published underline, the right-click menu and
//  the modulation overlay, which the Box hands in here once:
//
//      ui.mark    = [this](const std::string& k){ mark(k); };
//      ui.menu    = [this](const std::string& k){ menu(k); };
//      ui.overlay = [this](const std::string& k, float v, float lo, float hi, bool log){ mod.drawOverlay(k, v, lo, hi, log); };
//      ui.items   = [this](const std::string& k){ return dropdowns.names(k); };
//      ui.slider(cutoff, "Cutoff", w, "%.0f Hz", true);
//
//  Header-only, so the app projects need no new file.
//

#include "ofMain.h"
#include "ofxOceanodeShared.h"
#include "imgui.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

// The colours every Box window shares (a Box adds its own accent)
namespace scBoxPal {
const ImU32 canvas     = IM_COL32( 11,  12,  14, 255);
const ImU32 border     = IM_COL32( 46,  50,  58, 255);
const ImU32 grid       = IM_COL32(255, 255, 255,  14);
const ImU32 gridStrong = IM_COL32(255, 255, 255,  34);
const ImU32 header     = IM_COL32( 30,  32,  38, 255);
const ImU32 headerText = IM_COL32(205, 205, 215, 255);
const ImU32 textDim    = IM_COL32(150, 150, 160, 255);
const ImU32 accent     = IM_COL32(150, 165, 255, 255);   // periwinkle
}

// Columns: equal widths with a fixed gap, each one an ImGui group
namespace scBoxLayout {
inline float zoom() { return ofxOceanodeShared::getZoomLevel(); }
inline float gapW() { return 12.0f * zoom(); }
inline float colW(float w, int n) { return std::max(1.0f, (w - gapW() * (n - 1)) / n); }
inline void nextCol() { ImGui::EndGroup(); ImGui::SameLine(0, gapW()); ImGui::BeginGroup(); }
}

// The Extra Voices toggle's tooltip (shared/scVoicePool.h): the same words in
// every Box that pools its voices. offWhen: what switches the pool off there
// ("Off while Drone or Pulse. "), now: the voices running.
namespace scBoxTips {
inline void extraVoices(int now, const char* offWhen = "") {
    ImGui::SetTooltip("Extra Voices: gated, the synth runs up to twice as many voices (16 at most)\n"
                      "and each new note takes a free one, so a note never cuts a release short.\n"
                      "%sVoices stays the number of Gate / Pitch inputs. Now: %d voices.", offWhen, now);
}
}

struct scBoxWidgets {
    // The Box's hooks: the published / timeline marks on the last item, its
    // right-click menu, and (sliders) the modulation overlay
    std::function<void(const std::string&)> mark;
    std::function<void(const std::string&)> menu;
    std::function<void(const std::string&, float, float, float, bool)> overlay;
    // a combo's names, by key (the Box's scDropdowns: its published dropdowns show the same)
    std::function<std::vector<const char*>(const std::string&)> items;

    float labelW = 70.0f;     // the label column, before zoom (scPulseGate narrows it while it draws)
    float minW = 30.0f;       // the narrowest a control gets, before zoom
    ImU32 accent = scBoxPal::accent;
    const char* onTooltip = "%s on / off";   // the header's On box

    void sectionHeader(const char* title, float w, ofParameter<bool>* on = nullptr, ImU32 lineColor = 0) const {
        const float z = scBoxLayout::zoom();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 cur = ImGui::GetCursorScreenPos();
        const float bh = ImGui::GetFrameHeight() + 6.0f * z;
        dl->AddRectFilled(cur, ImVec2(cur.x + w, cur.y + bh), scBoxPal::header, 3.0f * z);
        dl->AddLine(ImVec2(cur.x, cur.y + bh), ImVec2(cur.x + w, cur.y + bh), lineColor ? lineColor : accent, 1.5f * z);
        ImGui::SetCursorScreenPos(ImVec2(cur.x + 6.0f * z, cur.y + 3.0f * z));
        if(on){
            bool v = on->get();
            ImGui::PushID(title);
            if(ImGui::Checkbox("##on", &v)) *on = v;
            if(ImGui::IsItemHovered()) ImGui::SetTooltip(onTooltip, title);
            if(menu) menu(on->getEscapedName());
            ImGui::PopID();
            ImGui::SameLine(0, 4.0f * z);
        }
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, scBoxPal::headerText);
        ImGui::TextUnformatted(title);
        ImGui::PopStyleColor();
        ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + bh + 4.0f * z));
        ImGui::Dummy(ImVec2(w, 0.0f));
    }

    void slider(ofParameter<float>& p, const char* label, float w, const char* fmt = "%.2f", bool log = false) const {
        const std::string key = p.getEscapedName();
        ImGui::PushID(key.c_str());
        labelled(label, key, w);
        float v = p.get();
        if(ImGui::SliderFloat("##v", &v, p.getMin(), p.getMax(), fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) p.set(v);
        if(overlay) overlay(key, v, p.getMin(), p.getMax(), log);
        if(menu) menu(key);
        ImGui::PopID();
    }

    void sliderInt(ofParameter<int>& p, const char* label, float w, const char* fmt = "%d") const {
        const std::string key = p.getEscapedName();
        ImGui::PushID(key.c_str());
        labelled(label, key, w);
        int v = p.get();
        if(ImGui::SliderInt("##v", &v, p.getMin(), p.getMax(), fmt)) p.set(v);
        if(menu) menu(key);
        ImGui::PopID();
    }

    // A named choice (its names from `items`): nothing is drawn without names
    void combo(ofParameter<int>& p, const char* label, float w) const {
        if(!items) return;
        const std::vector<const char*> names = items(p.getEscapedName());
        if(names.empty()) return;
        const std::string key = p.getEscapedName();
        ImGui::PushID(key.c_str());
        labelled(label, key, w);
        int v = std::clamp(p.get(), 0, (int)names.size() - 1);
        if(ImGui::Combo("##v", &v, names.data(), (int)names.size())) p.set(v);
        if(menu) menu(key);
        ImGui::PopID();
    }

    void toggle(ofParameter<bool>& p, const char* label) const {
        bool v = p.get();
        if(ImGui::Checkbox(label, &v)) p.set(v);
        if(mark) mark(p.getEscapedName());
        if(menu) menu(p.getEscapedName());
    }

    // The label in its column, marked, and the next item's width set
    void labelled(const char* label, const std::string& key, float w) const {
        const float z = scBoxLayout::zoom();
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        if(mark) mark(key);
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        ImGui::SetNextItemWidth(std::max(minW * z, w - labelW * z));
    }
};
