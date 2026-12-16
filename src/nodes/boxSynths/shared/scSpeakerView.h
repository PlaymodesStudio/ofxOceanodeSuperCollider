#pragma once
//
//  scSpeakerView.h
//  ofxOceanodeSuperCollider
//
//  The Pan tab's speaker view: the speakers (a ring, or a line with L / R or
//  numbers), each voice's set position (a ring) and where it is now (a dot,
//  e.g. moved by an LFO routed to Pan), and dragging a voice to place it
//  (Shift: onto the nearest speaker). The Box draws its own Placement column
//  and hands in its numbers and what a drag writes:
//
//      scSpeakerView::Host h;
//      h.voices = n(); h.channels = outChannels.get(); h.ring = channels > 2 && layout == 0;
//      h.base = panPositions();
//      h.live = [&](int v){ ... };              // where voice v is now
//      h.beginManual = [&]{ ... };              // a drag starts: Manual, positions kept
//      h.setVoice = [&](int v, float p){ ... }; // the dragged voice's new place
//      h.canvas = [&](ImDrawList* dl, ImVec2 a, ImVec2 b){ canvas(dl, a, b); };
//      scSpeakerView::draw(width, h, panDragVoice);
//
//  Header-only, so the app projects need no new file.
//

#include "ofMain.h"
#include "imgui.h"
#include "scBoxWidgets.h"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace scSpeakerView {

struct Host {
    int voices = 1, channels = 2;
    bool ring = false;                                   // speakers around (else in a line)
    std::vector<float> base;                             // each voice's set position, 0..1
    std::function<float(int)> live;                      // where voice v is now
    std::function<void()> beginManual;                   // a drag starts
    std::function<void(int, float)> setVoice;            // voice v dragged to position p
    std::function<void(ImDrawList*, ImVec2, ImVec2)> canvas;   // the view's background
    ImU32 grid = scBoxPal::grid;                         // the speaker lines and voice rings
};

inline ImU32 voiceColor(int v, int alpha) {
    ImColor col = ImColor::HSV(std::fmod(v * 0.61803f, 1.0f), 0.5f, 0.98f);
    col.Value.w = alpha / 255.0f;
    return (ImU32)col;
}

// dragVoice: the voice being dragged (-1: none), kept by the Box between frames
inline void draw(float vw, const Host& h, int& dragVoice) {
    const float z = scBoxLayout::zoom();
    const int nv = h.voices, c = h.channels;
    const bool ring = h.ring;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float height = ring ? std::min(vw, 340.0f * z) : std::max(120.0f * z, nv * 18.0f * z + 40 * z);
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + vw, a.y + height);
    ImGui::InvisibleButton("##panView", ImVec2(vw, height));
    const bool hovered = ImGui::IsItemHovered();
    if(h.canvas) h.canvas(dl, a, b);
    const auto& base = h.base;
    auto live = [&](int v){ return h.live ? h.live(v) : base[v]; };
    const ImVec2 m = ImGui::GetMousePos();
    int hoverVoice = -1;
    // where position p (0..1) is drawn, for voice v
    std::function<ImVec2(float, int)> place;
    float pad = 30.0f * z;
    if(ring){
        const ImVec2 ctr((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
        const float R = height * 0.5f - pad;
        dl->AddCircle(ctr, R, scBoxPal::gridStrong, 64, 1.0f * z);
        for(int k = 0; k < c; k++){
            const float ang = -HALF_PI + TWO_PI * k / c;
            const ImVec2 sp(ctr.x + std::cos(ang) * (R + 14 * z), ctr.y + std::sin(ang) * (R + 14 * z));
            dl->AddRectFilled(ImVec2(sp.x - 7 * z, sp.y - 7 * z), ImVec2(sp.x + 7 * z, sp.y + 7 * z), scBoxPal::header, 2 * z);
            dl->AddRect(ImVec2(sp.x - 7 * z, sp.y - 7 * z), ImVec2(sp.x + 7 * z, sp.y + 7 * z), scBoxPal::headerText, 2 * z);
            const std::string t = ofToString(k + 1);
            const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
            dl->AddText(ImVec2(sp.x - ts.x * 0.5f, sp.y - ts.y * 0.5f), scBoxPal::headerText, t.c_str());
        }
        place = [=](float p, int v){
            const float r = R * (0.35f + 0.6f * (nv > 1 ? (float)v / (nv - 1) : 1.0f));
            const float ang = -HALF_PI + TWO_PI * p;
            return ImVec2(ctr.x + std::cos(ang) * r, ctr.y + std::sin(ang) * r);
        };
        for(int v = 0; v < nv; v++){
            const float r = R * (0.35f + 0.6f * (nv > 1 ? (float)v / (nv - 1) : 1.0f));
            dl->AddCircle(ctr, r, h.grid, 64);
        }
    }else{
        const float x0 = a.x + pad, x1 = b.x - pad;
        const int sp = std::max(1, c);
        for(int k = 0; k < sp; k++){
            const float x = c <= 1 ? (x0 + x1) * 0.5f : x0 + (x1 - x0) * k / (c - 1);
            dl->AddLine(ImVec2(x, a.y + 22 * z), ImVec2(x, b.y - 6 * z), h.grid);
            dl->AddRectFilled(ImVec2(x - 9 * z, a.y + 4 * z), ImVec2(x + 9 * z, a.y + 20 * z), scBoxPal::header, 2 * z);
            const std::string t = c == 2 ? (k == 0 ? "L" : "R") : ofToString(k + 1);
            const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
            dl->AddText(ImVec2(x - ts.x * 0.5f, a.y + 12 * z - ts.y * 0.5f), scBoxPal::headerText, t.c_str());
        }
        const float rowH = (height - 34 * z) / std::max(1, nv);
        place = [=](float p, int v){ return ImVec2(x0 + (x1 - x0) * ofClamp(p, 0.0f, 1.0f), a.y + 28 * z + (v + 0.5f) * rowH); };
    }
    for(int v = 0; v < nv; v++){
        const ImVec2 pb = place(base[v], v), pl = place(live(v), v);
        dl->AddLine(pb, pl, voiceColor(v, 90), 1.0f * z);
        dl->AddCircle(pb, 7 * z, voiceColor(v, 230), 0, 2 * z);
        dl->AddCircleFilled(pl, 4.5f * z, voiceColor(v, 255));
        const std::string t = ofToString(v + 1);
        dl->AddText(ImVec2(pb.x + 9 * z, pb.y - 7 * z), voiceColor(v, 200), t.c_str());
        if(hovered && std::hypot(m.x - pb.x, m.y - pb.y) < 9 * z) hoverVoice = v;
    }
    // dragging a voice: Manual from here on
    if(ImGui::IsItemActivated() && hoverVoice >= 0){
        dragVoice = hoverVoice;
        if(h.beginManual) h.beginManual();
    }
    if(ImGui::IsItemActive() && dragVoice >= 0 && dragVoice < nv){
        float p;
        if(ring){
            const ImVec2 ctr((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            p = std::fmod(std::atan2(m.y - ctr.y, m.x - ctr.x) + HALF_PI + TWO_PI, TWO_PI) / TWO_PI;
        }else{
            p = ofClamp((m.x - (a.x + pad)) / (vw - 2 * pad), 0.0f, 1.0f);
        }
        if(ImGui::GetIO().KeyShift && c > 1){       // onto the nearest speaker
            const float steps = ring ? (float)c : (float)(c - 1);
            p = std::round(p * steps) / steps;
            if(ring) p = std::fmod(p, 1.0f);
        }
        if(h.setVoice) h.setVoice(dragVoice, p);
    }
    if(ImGui::IsItemDeactivated()) dragVoice = -1;
    if(hovered && hoverVoice >= 0 && dragVoice < 0)
        ImGui::SetTooltip("Voice %d at %.2f (now %.2f)\nDrag to place it (Shift: onto a speaker)", hoverVoice + 1, base[hoverVoice], live(hoverVoice));
}

}
