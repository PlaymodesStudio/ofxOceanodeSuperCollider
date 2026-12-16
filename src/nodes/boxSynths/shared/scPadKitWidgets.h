#pragma once
//
//  scPadKitWidgets.h
//  ofxOceanodeSuperCollider
//
//  Pieces of the pad list and the mixer strips SampleBox and DrumKitBox both
//  draw: dragging a pad row onto another, the lit M / S buttons, the level
//  fader with its meter. The lists and strips themselves stay in each Box
//  (their rows, menus and buttons differ). Window code only (ImGui).
//
//  Header-only, so the app projects need no new file.
//

#include "scBoxWidgets.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

namespace scPadKit {

// A pad row (the last item) dragged onto another row of the same node:
// moveFrom / moveTo are set for the Box to move it after drawing
struct PadDrag { const void* node; int pad; };
inline void padRowDragDrop(const char* payload, const void* node, int k, const std::string& label, int& moveFrom, int& moveTo) {
    if(ImGui::BeginDragDropSource()) {
        const PadDrag d{node, k};
        ImGui::SetDragDropPayload(payload, &d, sizeof(d));
        ImGui::Text("Move %s", label.c_str());
        ImGui::EndDragDropSource();
    }
    if(ImGui::BeginDragDropTarget()) {
        if(const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(payload)) {
            const PadDrag d = *(const PadDrag*)pl->Data;
            if(d.node == node && d.pad != k) { moveFrom = d.pad; moveTo = k; }
        }
        ImGui::EndDragDropTarget();
    }
}

// A toggle button lit in col while on (Mute, Solo)
inline void flagButton(ofParameter<bool>& f, const char* text, ImU32 col, ImVec2 size) {
    const bool lit = f.get();   // the colour pushed must be the one popped, whatever the click does
    if(lit) ImGui::PushStyleColor(ImGuiCol_Button, col);
    if(ImGui::Button(text, size)) f = !f.get();
    if(lit) ImGui::PopStyleColor();
}

// The strip's level fader (0..2, shown in dB) at the cursor, its meter
// (-60..+6 dB, low part in meterCol) to its right; menu(key) right after the
// fader (the publish menu)
inline void levelFader(ofParameter<float>& level, float meter, ImU32 meterCol, float x, float iw, float faderTop, float faderH,
                       const std::function<void(const std::string&)>& menu) {
    const float z = ofxOceanodeShared::getZoomLevel();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float lv = level.get();
    const float db = lv > 0.0001f ? 20.0f * std::log10(lv) : -INFINITY;
    char fmt[16];
    if(std::isinf(db)) std::snprintf(fmt, sizeof(fmt), "-inf");
    else std::snprintf(fmt, sizeof(fmt), "%+.1f", db);
    if(ImGui::VSliderFloat("##level", ImVec2(iw * 0.55f, faderH), &lv, 0.0f, 2.0f, fmt)) level = lv;
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Level %.2f (%s dB)", level.get(), fmt);
    menu(level.getEscapedName());
    const float mx = x + iw * 0.62f, mw = iw * 0.3f;
    dl->AddRectFilled(ImVec2(mx, faderTop), ImVec2(mx + mw, faderTop + faderH), scBoxPal::canvas, 2.0f * z);
    const float mdb = meter > 0.00001f ? 20.0f * std::log10(meter) : -80.0f;
    const float k = ofClamp((mdb + 60.0f) / 66.0f, 0.0f, 1.0f);
    const ImU32 mc = mdb > 0.0f ? IM_COL32(230, 80, 60, 255) : mdb > -6.0f ? IM_COL32(230, 200, 80, 255) : meterCol;
    if(k > 0.0f) dl->AddRectFilled(ImVec2(mx, faderTop + faderH * (1 - k)), ImVec2(mx + mw, faderTop + faderH), mc, 2.0f * z);
    const float zero = faderTop + faderH * (1 - 60.0f / 66.0f);
    dl->AddLine(ImVec2(mx - 2 * z, zero), ImVec2(mx + mw + 2 * z, zero), scBoxPal::gridStrong);
}

}
