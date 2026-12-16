#include "../../../audio/scControlBusBatch.h"
#include "scBoxWindow.h"
#include "../shared/scDroneMode.h"
//
//  scGrainBoxPoly.cpp
//  ofxOceanodeSuperCollider
//

#include "scGrainBoxPoly.h"
#include "scGrainStretchRouting.h"
#include "../shared/scGlobalPitch.h"
#include "../../../samples/scSampleEmbedding.h"
#include "../../../audio/scSynthControlBatch.h"
#include "../../../ui/scEnvelopeCurve.h"
#include "ofxSuperCollider.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <cstring>
#include <cstdint>
#include <array>
#include "../../../audio/scLive.h"

namespace {
ofJson gbpRoutedStretch(ofJson sound,int sources,int targets,const std::string& suffix="",float bpm=120,float regionSeconds=15.99f) {
    auto result=scGrainStretchRouting(std::move(sound),sources,targets,suffix,bpm,regionSeconds);
    if(result.contains("rampMigrationError"))ofLogError("GrainFxBox") << result["rampMigrationError"].get<std::string>() << "; free a generator slot before converting this sound.";
    return result;
}
const char* kFilterNames[6] = {"Off", "LPF2", "BPF", "Notch", "HPF2", "LP-HP"};
const char* kEqBandNames[5] = {"Low", "LoMid", "Mid", "HiMid", "High"};

// ── Colour palette (the only place colours are defined) ─────────────────────
// Dark neutral panels like the Oceanode timeline toolbar and the RhythmBox
// window, a calm light-grey waveform, and one restrained accent per playhead
// (tab, grain highlights, position cursors, in/out markers, envelope and LFO
// curves). Voices of a playhead differ only by a slight brightness change.
namespace gbpPal {
const ImU32 canvas      = IM_COL32( 11,  12,  14, 255);  // waveform / curve / LFO background
const ImU32 border      = IM_COL32( 46,  50,  58, 255);
const ImU32 grid        = IM_COL32(255, 255, 255,  14);
const ImU32 gridStrong  = IM_COL32(255, 255, 255,  34);
const ImU32 header      = IM_COL32( 30,  32,  38, 255);  // section headers
const ImU32 headerText  = IM_COL32(205, 205, 215, 255);
const ImU32 textDim     = IM_COL32(150, 150, 160, 255);
const ImU32 wave        = IM_COL32(214, 216, 222, 215);  // EQ curve / handles
// Waveforms are drawn in their playhead's accent, all at the same alpha:
const int   waveAlpha   = 150;   // inside the region / Global view
const int   waveAlphaDim = 45;   // outside the region
const ImU32 outside     = IM_COL32(  0,   0,   0,  90);  // dims out-of-region areas
const ImU32 handleLight = IM_COL32(235, 235, 240, 230);
const ImU32 splitter    = IM_COL32( 90,  90,  90, 150);  // as RhythmBox's splitter
const ImU32 splitterHot = IM_COL32(180, 180, 180, 200);
// One accent per playhead (muted, similar lightness; the first is the
// timeline's periwinkle).
const unsigned char accentRGB[8][3] = {
    {150, 165, 255},   // periwinkle
    {236, 178,  96},   // amber
    { 96, 200, 176},   // teal
    {228, 122, 146},   // rose
    {170, 208, 112},   // lime
    {186, 146, 232},   // lavender
    {108, 180, 232},   // sky
    {232, 146, 104},   // coral
};
} // namespace gbpPal

ImU32 gbpAccent(int playhead, int alpha, float brightness = 1.0f) {
    const unsigned char* c = gbpPal::accentRGB[((playhead % 8) + 8) % 8];
    auto ch = [brightness](unsigned char v) { return (int)std::max(0.0f, std::min(255.0f, v * brightness)); };
    return IM_COL32(ch(c[0]), ch(c[1]), ch(c[2]), std::max(0, std::min(255, alpha)));
}
// Slight per-voice variation inside a playhead's accent
float gbpVoiceBrightness(int voice) { return 1.0f - 0.07f * (float)(((voice % 4) + 4) % 4); }

// Grain highlights pile up where they overlap: long grains (a long sample, a
// long Duration) live long, so dozens cover the same pixels and their accent
// buries the waveform (drawn in that same accent). Scale every highlight's
// alpha so the densest column stays a wash: at most `cap` (0..1) added up.
struct GbpGrainRect { float x0, x1, alpha; int playhead, channel; };
float gbpGrainDensityScale(const std::vector<GbpGrainRect>& rects, float left, float w, float cap) {
    constexpr int N = 256;
    std::array<float, N> sum{};
    if(w <= 0.0f) return 1.0f;
    for(const auto& r : rects) {
        const int c0 = std::max(0, std::min(N - 1, (int)std::floor((r.x0 - left) / w * N)));
        const int c1 = std::max(c0 + 1, std::min(N, (int)std::ceil((r.x1 - left) / w * N)));
        for(int c = c0; c < c1; ++c) sum[c] += r.alpha;
    }
    const float most = *std::max_element(sum.begin(), sum.end());
    return most > cap ? cap / most : 1.0f;
}

// ── Slider with fine / snap drag ─────────────────────────────────────────────
// ImGui::SliderFloat, plus: Shift while dragging = FINE (the value moves 10x
// slower than the mouse, from where it was, instead of jumping to the mouse);
// semitones: Ctrl (Cmd on macOS) while dragging snaps to whole semitones.
// Logarithmic sliders are fine-dragged in log space. The modifiers are listed
// in a (delayed) tooltip; a caller's own tooltip replaces it.
// Multislider for a vector parameter (one bar per value, e.g. per playhead):
// drawn instead of a single slider whenever the vector has more than one
// value (typically while a vector is connected). Click / drag paints the
// value under the mouse (sweeps fill every bar crossed); hovering shows
// index and value. Same height and colours as a slider frame.
// Trigger interval in Beats mode: note values (T = triplet, D = dotted), in beats
struct GbpNote { float beats; const char* name; };
const GbpNote kGbpNotes[] = {
    {1.0f / 16.0f, "64th"},  {1.0f / 12.0f, "32ndT"}, {1.0f / 8.0f, "32nd"},  {1.0f / 6.0f, "16thT"},
    {3.0f / 16.0f, "32ndD"}, {1.0f / 4.0f,  "16th"},  {1.0f / 3.0f, "8thT"},  {3.0f / 8.0f, "16thD"},
    {1.0f / 2.0f,  "8th"},   {2.0f / 3.0f,  "4thT"},  {3.0f / 4.0f, "8thD"},  {1.0f,        "4th"},
    {4.0f / 3.0f,  "halfT"}, {1.5f,         "4thD"},  {2.0f,        "half"},  {8.0f / 3.0f, "1 barT"},
    {3.0f,         "halfD"}, {4.0f,         "1 bar"}, {6.0f,        "1 barD"}, {8.0f,       "2 bars"},
    {16.0f,        "4 bars"}
};
constexpr int kGbpNoteCount = (int)(sizeof(kGbpNotes) / sizeof(kGbpNotes[0]));
int gbpNearestNote(float beats) {
    int best = 0; float bd = 1e9f;
    const float lb = std::log(std::max(1e-4f, beats));
    for(int i = 0; i < kGbpNoteCount; i++) {
        const float d = std::abs(std::log(kGbpNotes[i].beats) - lb);
        if(d < bd) { bd = d; best = i; }
    }
    return best;
}

bool gbpMultiSlider(const char* id, std::vector<float>& v, float mn, float mx, const char* fmt = "%.3f",
                    bool logScale = false) {
    logScale = logScale && mn > 0.0f && mx > mn;
    // value <-> 0..1 of the height (log: equal ratios get equal heights)
    auto toT = [&](float x) {
        if(logScale) return std::log(std::max(mn, x) / mn) / std::log(mx / mn);
        return (x - mn) / ((mx - mn) != 0.0f ? (mx - mn) : 1.0f);
    };
    auto fromT = [&](float t) {
        if(logScale) return mn * std::exp(t * std::log(mx / mn));
        return mn + t * ((mx - mn) != 0.0f ? (mx - mn) : 1.0f);
    };
    if(v.empty()) return false;
    const float w = ImGui::CalcItemWidth();
    const float h = ImGui::GetFrameHeight();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(std::max(w, 8.0f), std::max(1.0f, h)));
    const bool hovered = ImGui::IsItemHovered();
    const bool active  = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiStyle& st = ImGui::GetStyle();
    dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + h),
                      ImGui::GetColorU32(active ? ImGuiCol_FrameBgActive : hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg),
                      st.FrameRounding);
    const int   n    = (int)v.size();
    const float bw   = w / (float)n;
    const float span = (mx - mn) != 0.0f ? (mx - mn) : 1.0f;
    // bars grow from 0 when the range crosses it, else from the bottom
    const float zeroT = (!logScale && mn < 0.0f && mx > 0.0f) ? (0.0f - mn) / span : 0.0f;
    const ImU32 barCol = ImGui::GetColorU32(active ? ImGuiCol_SliderGrabActive : ImGuiCol_SliderGrab);
    for(int i = 0; i < n; i++) {
        const float t  = std::max(0.0f, std::min(1.0f, toT(v[i])));
        const float x0 = p0.x + i * bw + (bw > 4.0f ? 1.0f : 0.0f);
        const float x1 = p0.x + (i + 1) * bw - (bw > 4.0f ? 1.0f : 0.0f);
        const float yA = p0.y + h - zeroT * h;
        const float yB = p0.y + h - t * h;
        dl->AddRectFilled(ImVec2(x0, std::min(yA, yB)), ImVec2(std::max(x0 + 1.0f, x1), std::max(yA, yB) + (yA == yB ? 1.0f : 0.0f)), barCol);
    }
    bool changed = false;
    static ImGuiID dragId = 0;
    static int     lastIdx = -1;
    static float   lastVal = 0.0f;
    const ImVec2 mp = ImGui::GetIO().MousePos;
    const int   idx = std::max(0, std::min(n - 1, (int)((mp.x - p0.x) / bw)));
    const float val = fromT(std::max(0.0f, std::min(1.0f, 1.0f - (mp.y - p0.y) / h)));
    if(active) {
        const ImGuiID me = ImGui::GetItemID();
        if(ImGui::IsItemActivated() || dragId != me) { dragId = me; lastIdx = idx; lastVal = val; }
        // fill every bar between the previous and the current mouse position
        const int a = std::min(lastIdx, idx), b = std::max(lastIdx, idx);
        for(int i = a; i <= b; i++) {
            const float f  = (b == a) ? 1.0f : (float)(i - lastIdx) / (float)(idx - lastIdx);
            const float nv = lastVal + (val - lastVal) * f;
            if(v[i] != nv) { v[i] = nv; changed = true; }
        }
        lastIdx = idx; lastVal = val;
    }
    if(hovered || active) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), fmt, v[idx]);
        ImGui::SetTooltip("%d / %d:  %s", idx + 1, n, buf);
    }
    return changed;
}

bool gbpSliderFloat(const char* id, float* v, float mn, float mx, const char* fmt = "%.3f",
                   ImGuiSliderFlags flags = 0, bool semitones = false) {
    // After the click (which jumps to the mouse as usual, unless Shift is
    // held), the drag is RELATIVE: the value moves by the mouse delta (1x, or
    // 0.1x with Shift) from an unsnapped value, so pressing or releasing a
    // modifier never makes it jump; a change of the snap state re-anchors the
    // unsnapped value at the value shown.
    static ImGuiID dragId = 0;
    static float   rawValue = 0.0f;
    static bool    wasSnapping = false;
    const float before = *v;
    bool changed = ImGui::SliderFloat(id, v, mn, mx, fmt, flags);
    const ImGuiIO& io = ImGui::GetIO();
    const ImGuiID  itemId = ImGui::GetItemID();
    const float lo = std::min(mn, mx), hi = std::max(mn, mx);
    const bool logScale = (flags & ImGuiSliderFlags_Logarithmic) && lo > 0.0f;
    const bool snapping = semitones && (io.KeyCtrl || io.KeySuper);
    if(ImGui::IsItemActive() && ImGui::IsMouseDown(0)) {   // not while typing (Ctrl+click)
        if(ImGui::IsItemActivated() || dragId != itemId) {
            dragId = itemId;
            if(io.KeyShift) { *v = before; changed = false; }   // fine from the start: no click jump
            rawValue = *v;
            wasSnapping = snapping;
        } else {
            if(snapping != wasSnapping) { rawValue = before; wasSnapping = snapping; }
            const float w     = std::max(1.0f, ImGui::GetItemRectSize().x);
            const float speed = io.KeyShift ? 0.1f : 1.0f;
            const float dx    = io.MouseDelta.x;
            if(logScale) {
                const float lr = std::log(std::max(lo, rawValue)) + dx * (std::log(hi) - std::log(lo)) / w * speed;
                rawValue = std::exp(lr);
            } else {
                rawValue += dx * (hi - lo) / w * speed;
            }
            rawValue = std::max(lo, std::min(hi, rawValue));
            *v = snapping ? std::max(lo, std::min(hi, std::round(rawValue))) : rawValue;
            changed = (*v != before);
        }
    } else if(dragId == itemId && !ImGui::IsItemActive()) {
        dragId = 0;
    }
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
        ImGui::SetTooltip(semitones ? "Shift+drag: fine (10x slower)\n"
                                      "Ctrl/Cmd+drag: whole semitones (press it after starting the\n"
                                      "drag: Ctrl/Cmd+click types a value)"
                                    : "Shift+drag: fine (10x slower)");
    return changed;
}

// ── Minimal OSC encoder (ofxOsc has no public serializer) ───────────────────
// Encodes "/b_setn bufnum 0 n v0..v{n-1}" as a raw OSC message, used as the
// completion message of /b_alloc: scsynth runs it right after the buffer is
// installed, so the envelope data can never land before the buffer exists.
void gbpOscPad(std::string& o) { while(o.size() % 4) o.push_back('\0'); }
void gbpOscString(std::string& o, const std::string& str) { o += str; o.push_back('\0'); gbpOscPad(o); }
void gbpOscU32(std::string& o, uint32_t u) {
    o.push_back((char)((u >> 24) & 0xFF));
    o.push_back((char)((u >> 16) & 0xFF));
    o.push_back((char)((u >>  8) & 0xFF));
    o.push_back((char)( u        & 0xFF));
}
ofBuffer gbpEncodeBSetn(int bufnum, const std::vector<float>& data) {
    std::string o;
    gbpOscString(o, "/b_setn");
    gbpOscString(o, ",iii" + std::string(data.size(), 'f'));
    gbpOscU32(o, (uint32_t)(int32_t)bufnum);
    gbpOscU32(o, 0);
    gbpOscU32(o, (uint32_t)data.size());
    for(float f : data) { uint32_t u; std::memcpy(&u, &f, 4); gbpOscU32(o, u); }
    ofBuffer b;
    b.set(o.data(), o.size());
    return b;
}

// False for a bus object whose index the server no longer maps to it (server
// rebooted, allocators reset): it must not be freed.
} // namespace

// ════════════════════════════════════════════════════════════════════════════
// Constructor / Destructor
// ════════════════════════════════════════════════════════════════════════════

scGrainBoxPoly::scGrainBoxPoly(vector<serverManager*> servers, bool fx)
    // "GrainBoxPoly" until 2026-10-17 (tools/migrate_grainbox_name.py); GrainBox
    // patches that used Live input became GrainFxBox (tools/migrate_grainfxbox.py)
    : scNode(fx ? "GrainFxBox" : "GrainBox"), fxMode(fx), allServers(servers)
{
    color = fx ? ofColor(240, 110, 90) : ofColor(255, 140, 60);

    for(auto* sm : allServers) {
        if(sm && sm->getServer()) {
            browser.setPreviewServer(sm->getServer());
            break;
        }
    }

    mainSample.peaks.resize(WAVEFORM_BINS, 0.0f);

    std::string dir = ofToDataPath("Supercollider/Samples", true);
    if(!std::filesystem::exists(dir))
        dir = ofToDataPath("", true);
    browser.refresh(dir);
    // Double-click / Enter on a file: load it into the selected playhead's
    // sample (click and the arrow keys only preview; files can also be dragged
    // onto the waveform).
    browser.onActivate = [this](const std::string& path) {
        if(playheads.empty()) return;
        Playhead& ph = *playheads[std::max(0, std::min((int)playheads.size() - 1, activePlayhead))];
        if(globalTab) loadSample(path);   // Global tab: the shared sample
        else          loadSampleForPlayhead(ph, path);
        browser.stopPreview();
    };
}

scGrainBoxPoly::~scGrainBoxPoly() {
    scGlobalPitch::unfollow(this);
    try {
        nodeListeners.unsubscribeAll();
        browser.stopPreview();
        for(auto& [srv, d] : drySynths) if(d) { d->free(); delete d; }
        drySynths.clear();

        // every engine: control, voices, output, buses (engine + modulation),
        // envelope / own / live buffers (as when a playhead is removed)
        for(auto& ph : playheads) {
            if(!ph) continue;
            ph->listeners.unsubscribeAll();
            freePlayheadSC(*ph);
        }

        for(auto& [srv, bufs] : mainSample.bufs) {
            for(auto* b : bufs) { if(b) { if(scLive::buffer(srv, b)) b->free(); delete b; } }
        }
        mainSample.bufs.clear();

        for(auto& [srv, st] : fx) {
            for(auto* fs : st.synths) if(fs) { fs->free(); delete fs; }
            for(auto* b : st.buses) if(b) { if(scLive::bus(srv, b)) b->free(); delete b; }
        }
        fx.clear();

        for(auto& [srv, b] : privateBuses) {
            if(b) { b->free(); delete b; }
        }
        privateBuses.clear();
    } catch(const std::exception& e) {
        ofLogError("scGrainBoxPoly") << "Destructor: " << e.what();
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Setup
// ════════════════════════════════════════════════════════════════════════════

void scGrainBoxPoly::setup() {
    addOnToggle(fxMode);   // On switch in the node bar (scNode.h): Off, the effect passes its input through
    scGlobalPitch::follow(this, true, [this](){
        for(auto& ph : playheads) if(ph) for(auto& [srv, s] : ph->synths) if(s) sendPitchTo(*ph, srv, s);
    });
    addInspectorParameter(embedSamples.set("Embed Samples", true));
    timeline.setup(this, [this](const std::string& k){ publishEditorParameterToNode(k); },
                   [this](const std::string& k){ unpublishEditorParameterFromNode(k); },
                   [this](){ return publishedEditorParameterKeys; });
    // Playhead 1: its parameters keep their original names (presets, connections).
    playheads.push_back(std::make_unique<Playhead>());
    Playhead& p0 = ph0();
    p0.index = 0;
    p0.sfx   = "";
    createPlayheadParameters(p0);

    // Minimal node GUI: everything else is published on demand from the window.
    addSeparator(fxMode ? "GrainFxBox" : "GrainBox");
    addParameter(showWindow.set("Show", false));
    addParameter(numChannelsP.set("N Chan", fxMode ? 2 : 1, 1, MAX_CHANNELS));
    oldNumChannels = numChannelsP.get();
    dryWetP.set("Dry/Wet", fxMode ? 0.5f : 1.0f, 0.0f, 1.0f);   // 1 = only the engines
    wetModeP.set("Wet Mode", 0, 0, 1);
    dropdowns.set(wetModeP.getEscapedName(), {"Blend", "Gated"});
    if(fxMode) {
        addParameter(dryWetP);
        dropdowns.apply(wetModeP.getEscapedName(), addParameter(wetModeP));
    }

    addSeparator("Trigger");
    addParameter(p0.trigger);
    addParameter(p0.autoTrig);
    addParameter(p0.phaseOff);

    addSeparator("Grain");
    addParameter(p0.amp);
    p0PitchHandle = addParameter(p0.pitch);
    p0GateHandle = addParameter(p0.gate);   // the notes: each playhead's Amp Envelope (Envelopes)
    p0.gateIn.attach(p0GateHandle, availableInputs, [this](){ for(auto& o : outputs) o = o; });
    p0.pitchIn.attach(p0PitchHandle, availableInputs, [this](){ for(auto& o : outputs) o = o; });
    noteInputs.add(p0GateHandle, p0.gate);
    noteInputs.add(p0PitchHandle, p0.pitch);
    noteInputs.enable(this, [this](){ for(auto& [srv, s] : ph0().synths) if(s) return true; return false; });
    addParameter(p0.duration);
    addParameter(p0.position);
    addParameter(p0.panAz);      // GrainBoxPoly: per-playhead placement (a vector = one value per playhead)

    addSeparator("Levels");
    addParameter(p0.levels);
    addOutputParameter(sampleMsP.set("SampleMs", 0.0f, 0.0f, 3600000.0f));

    // Global tab (published on demand, like the other window controls).
    // Defaults leave the sound unchanged.
    transposeP.set ("Transpose", 0.0f, -48.0f, 48.0f);
    volumeP.set    ("Volume",    1.0f,   0.0f,  1.0f);
    speedP.set     ("Speed",     1.0f, 0.125f,  8.0f);
    // (distinct names: playhead 1 owns "Position" / "Duration" / "Chance")
    gPosP.set      ("Global Position", 0.0f, -1.0f, 1.0f);
    gDurP.set      ("Global Duration", 0.0f, -1.0f, 1.0f);
    gChanceP.set   ("Global Chance",   0.0f, -1.0f, 1.0f);
    timeUnitsP.set ("Time Units", 0, 0, 2);   // 0 Relative, 1 ms, 2 Beats
    dropdowns.set(timeUnitsP.getEscapedName(), {"Relative (0..1)", "ms", "Beats"});
    snaps.setupParameters();   // Snapshot, Morph... (scSnapshots, shared by the synths)
    fxOnP[FX_COMP].set   ("Comp On",   false);
    fxOnP[FX_EQ].set     ("EQ On",     false);
    fxOnP[FX_BLUR].set   ("Blur On",   false);
    fxOnP[FX_ECHO].set   ("Echo On",   false);
    fxOnP[FX_REVERB].set ("Reverb On", false);
    for(int b = 0; b < 5; b++) eqGainP[b].set(std::string("EQ ") + kEqBandNames[b], 0.0f, -24.0f, 24.0f);
    {
        const float eqFreqDef[5] = {80.0f, 250.0f, 1000.0f, 4000.0f, 12000.0f};
        for(int b = 0; b < 5; b++) {
            const bool shelf = scEQEditor::isShelf(b);
            eqFreqP[b].set (std::string("EQ ") + kEqBandNames[b] + " Freq", eqFreqDef[b], 20.0f, 20000.0f);
            eqShapeP[b].set(std::string("EQ ") + kEqBandNames[b] + (shelf ? " Slope" : " Q"), 1.0f,
                            0.1f, shelf ? 4.0f : 20.0f);
        }
    }
    eqMixP.set      ("EQ Mix",       1.0f,   0.0f,     1.0f);
    echoDelayP.set  ("Echo Delay",   0.2f,   0.005f,   4.0f);
    echoBeatsP.set  ("Echo Beats",   false);
    echoBeatValP.set("Echo Delay Beats", 0.75f, 1.0f / 16.0f, 4.0f);   // 8thD
    echoFeedP.set   ("Echo Feed",    0.5f,   0.0f,     1.0f);
    echoCutoffP.set ("Echo Cutoff", 60.0f,  12.0f,   120.0f);   // MIDI note, as the Echo SynthDef
    echoMixP.set    ("Echo Mix",     0.35f,  0.0f,     1.0f);
    echoFilterP.set ("Echo Filter",  0, 0, 3);
    dropdowns.set(echoFilterP.getEscapedName(), {"LowPass", "HighPass", "BandPass", "PeakEQ"});
    echoResonanceP.set("Echo Resonance", 0.2f, 0.0f,   0.9f);
    echoPingPongP.set("Echo Ping-pong", 0.5f, 0.0f,    1.0f);
    revSizeP.set    ("Rev Size",    30.0f,   0.0f,    60.0f);
    revDecayP.set   ("Rev Decay",    4.0f,   0.05f,   60.0f);
    revPredelayP.set("Rev Predelay",20.0f,   0.0f,   500.0f);   // ms
    revLowpassP.set ("Rev Lowpass", 10000.0f, 20.0f, 20000.0f);
    revMixP.set     ("Rev Mix",      0.33f,  0.0f,     1.0f);
    revPositionP.set("Rev Position", 0.8f,   0.0f,     1.0f);    // \position (early -> late)
    revSpreadP.set  ("Rev Spread",   0.15f, -1.0f,     1.0f);    // \spread
    revHiDampP.set  ("Rev Hi Damp",  6.0f,   0.0f,    60.0f);    // dB
    revLoDampP.set  ("Rev Lo Damp",  0.0f,   0.0f,    60.0f);    // dB
    revModRateP.set ("Rev Mod Rate", 0.2f,   0.001f,  20.0f);    // Hz
    revSpinP.set    ("Rev Spin",     1.0f,   0.0f,    20.0f);
    revWanderP.set  ("Rev Wander",   0.25f,  0.0f,    20.0f);
    // Compressor (MixerPro's) and Blur (PolyComb's): PolyComb's names and ranges
    compThresholdP.set("Comp Threshold", -18.0f, -60.0f, 0.0f);
    compRatioP.set    ("Comp Ratio",       3.0f,   1.0f, 20.0f);
    compKneeP.set     ("Comp Knee",        6.0f,   0.0f, 48.0f);
    compAttackP.set   ("Comp Attack",     10.0f,   0.1f, 200.0f);
    compReleaseP.set  ("Comp Release",   150.0f,   5.0f, 2000.0f);
    compMakeupP.set   ("Comp Makeup",      0.0f, -24.0f, 24.0f);
    compAutoP.set     ("Comp Auto Makeup", false);
    compRmsP.set      ("Comp RMS",         0.0f,   0.0f, 1.0f);
    compHpfP.set      ("Comp SC HPF",     20.0f,  20.0f, 1000.0f);
    compMixP.set      ("Comp Mix",         1.0f,   0.0f, 1.0f);
    blurTimeP.set     ("Blur Time",        8.0f,   0.1f, 100.0f);
    blurAmountP.set   ("Blur Amount",      0.75f,  0.0f, 1.0f);
    blurDensityP.set  ("Blur Density",     0.55f,  0.0f, 1.0f);
    blurSpreadP.set   ("Blur Spread",      1.0f,   0.0f, 1.0f);
    blurLowCutP.set   ("Blur Low Cut",    20.0f,  20.0f, 20000.0f);
    blurHighCutP.set  ("Blur High Cut", 20000.0f, 20.0f, 20000.0f);
    blurMixP.set      ("Blur Mix",         0.5f,   0.0f, 1.0f);

    // In Sync To Transport mode the auto-trigger grid, the LFOs and TrigDur
    // follow the global transport (all playheads); BPM input and SyncGate are
    // ignored by the synths.
    addInspectorParameter(syncToTransportP.set("Sync To Transport", false));
    addTimeSourceParameter(syncToTransportP); // which timeline it follows
    addInspectorParameter(beatOffsetP.set("Beat Offset", 0.0f, -64.0f, 64.0f));
    stepClock.setPatternLength(32.0);   // 32-beat grid block -> anchorPos period 2048 beats

    // Ports: GrainFxBox records its In port (every engine is Live)
    if(fxMode) scNode::addInput("In");
    scNode::addOutput("Out");
    requireFxSynthdefs();

    // ── Pre-allocate env buffers for all servers. The data travels as the
    //    /b_alloc completion message (see ensureEnvBuffer), so it is written
    //    right after the (asynchronous) allocation, never before it. ──────
    computeEnvData(p0);
    allocEnvBuffers(p0);

    setupPlayheadListeners(p0);

    // ── Global listeners ──────────────────────────────────────────────────

    // numChannels: recreate synths with new SynthDef variant (each playhead's
    // effective channel count / offset depends on it)
    nodeListeners.push(numChannelsP.newListener([this](int& n) {
        if(n < 1 || n > MAX_CHANNELS) return;
        if(n == oldNumChannels) return;
        oldNumChannels = n;
        for(auto& ph : playheads) syncLiveChannels(*ph);   // Source: one buffer per input channel
        for(auto* sm : allServers) {
            if(!sm || !sm->getServer()) continue;
            replaceSynths(sm->getServer());
            if(drySynths.count(sm->getServer())) createDry(sm->getServer());   // GrainBoxPolyDry_N
            // FX SynthDefs are per channel count too
            if(fx.count(sm->getServer())) rebuildFx(sm->getServer());
        }
    }));

    // Global mixing controls → every synth
    nodeListeners.push(transposeP.newListener([this](float&) { sendMixParams(); }));
    nodeListeners.push(volumeP.newListener([this](float&)    { sendMixParams(); }));
    nodeListeners.push(dryWetP.newListener([this](float&) {
        sendMixParams();
        for(auto& [srv, d] : drySynths) setDryArgs(srv);
    }));
    nodeListeners.push(wetModeP.newListener([this](int&) {
        sendMixParams();
        for(auto& [srv, d] : drySynths) setDryArgs(srv);
        for(auto& q : playheads) for(auto& [srv, s] : q->synths) if(s) setPositionModArgs(*q, s, srv);   // Freeze
    }));
    nodeListeners.push(speedP.newListener([this](float&)     { sendMixParams(); }));
    // Time units: convert the stored values (no jump), or, while a preset is
    // setting them (already in its unit), just adopt the unit
    nodeListeners.push(timeUnitsP.newListener([this](int& m) {
        const int to = std::max(0, std::min(2, m));
        if(to == timeUnitsCur) { updateTimeRanges(); return; }
        if(loadingPreset) { timeUnitsCur = to; updateTimeRanges(); timeDirty = true; return; }
        convertTimeUnits(timeUnitsCur, to);
    }));
    for(auto* gp : {&gPosP, &gDurP, &gChanceP})
        nodeListeners.push(gp->newListener([this](float&) {
            for(auto& ph : playheads) sendOffsetParams(*ph);
        }));

    // FX chain: an On toggle re-plans the chain; the other controls go to
    // their stage's synth
    for(int st = 0; st < FX_COUNT; st++)
        nodeListeners.push(fxOnP[st].newListener([this, st](bool&) { snaps.morph.edited(fxOnP[st]); if(!snaps.morph.applying()) rebuildFxAll(); }));
    auto fxParamListener = [this](ofParameter<float>& p, int stage) {
        nodeListeners.push(p.newListener([this, stage](float&) {
            for(auto& [srv, st] : fx)
                if(st.synths[stage]) sendFxParams(stage, st.synths[stage]);
        }));
    };
    for(int b = 0; b < 5; b++) {
        fxParamListener(eqGainP[b],  FX_EQ);
        fxParamListener(eqFreqP[b],  FX_EQ);
        fxParamListener(eqShapeP[b], FX_EQ);
        for(auto* ep : {&eqGainP[b], &eqFreqP[b], &eqShapeP[b]})
            nodeListeners.push(ep->newListener([this](float&) { eqCurveDirty = true; }));
    }
    fxParamListener(eqMixP,       FX_EQ);
    fxParamListener(echoDelayP,   FX_ECHO);
    nodeListeners.push(echoBeatsP.newListener([this](bool&) {
        for(auto& [srv, st] : fx) if(st.synths[FX_ECHO]) sendFxParams(FX_ECHO, st.synths[FX_ECHO]);
    }));
    fxParamListener(echoBeatValP, FX_ECHO);
    fxParamListener(echoFeedP,    FX_ECHO);
    fxParamListener(echoCutoffP,  FX_ECHO);
    fxParamListener(echoMixP,     FX_ECHO);
    fxParamListener(echoResonanceP, FX_ECHO);
    fxParamListener(echoPingPongP,  FX_ECHO);
    nodeListeners.push(echoFilterP.newListener([this](int&) {
        snaps.morph.edited(echoFilterP);
        for(auto& [srv, st] : fx)
            if(st.synths[FX_ECHO]) sendFxParams(FX_ECHO, st.synths[FX_ECHO]);
    }));
    fxParamListener(revSizeP,     FX_REVERB);
    fxParamListener(revDecayP,    FX_REVERB);
    fxParamListener(revPredelayP, FX_REVERB);
    fxParamListener(revLowpassP,  FX_REVERB);
    fxParamListener(revMixP,      FX_REVERB);
    fxParamListener(revPositionP, FX_REVERB);
    fxParamListener(revSpreadP,   FX_REVERB);
    for(auto* q : {&revHiDampP, &revLoDampP, &revModRateP, &revSpinP, &revWanderP}) fxParamListener(*q, FX_REVERB);
    for(auto* q : {&compThresholdP, &compRatioP, &compKneeP, &compAttackP, &compReleaseP, &compMakeupP,
                   &compRmsP, &compHpfP, &compMixP}) fxParamListener(*q, FX_COMP);
    nodeListeners.push(compAutoP.newListener([this](bool&) {
        for(auto& [srv, st] : fx) if(st.synths[FX_COMP]) sendFxParams(FX_COMP, st.synths[FX_COMP]);
    }));
    for(auto* q : {&blurTimeP, &blurAmountP, &blurDensityP, &blurSpreadP, &blurLowCutP, &blurHighCutP, &blurMixP})
        fxParamListener(*q, FX_BLUR);

    nodeListeners.push(syncToTransportP.newListener([this](bool& on) {
        handleSyncChanged(on);
    }));
    nodeListeners.push(beatOffsetP.newListener([this](float& /*v*/) {
        if(!syncToTransportP.get()) return;
        // The position jumps: re-anchor every playhead hard.
        for(auto& ph : playheads) ph->needHard = true;
        follower.requestAnchor();
    }));

    initializePublishableEditorParameters();
    {
        // the shared snapshots (scSnapshots); their older homes taken over once
        const std::filesystem::path home = ofToDataPath(fxMode ? "nodeSnapshots/GrainFxBox" : "nodeSnapshots/GrainBox", true);
        if(!fxMode) try {
            const std::filesystem::path old = ofToDataPath("nodeSnapshots/GrainBoxPoly", true);
            if(!std::filesystem::exists(home) && std::filesystem::exists(old))
                std::filesystem::copy(old, home, std::filesystem::copy_options::recursive);
            std::filesystem::create_directories(home / "banks");
            // banks once kept beside the slots, or in Supercollider/GrainBoxSnapshots
            for(const std::filesystem::path from : {std::filesystem::path(ofToDataPath("Supercollider/GrainBoxSnapshots", true)), home}) {
                if(!std::filesystem::exists(from)) continue;
                for(auto& e : std::filesystem::directory_iterator(from)) {
                    const std::string fn = e.path().filename().string();
                    if(!e.is_regular_file() || e.path().extension() != ".json") continue;
                    if(fn.rfind("snapshot_", 0) == 0 || fn == "_current.json" || fn == "library.json") continue;
                    const auto to = home / "banks" / fn;
                    if(!std::filesystem::exists(to)) std::filesystem::copy_file(e.path(), to);
                }
            }
        } catch(...) {}
        scSnapshots::Host h;
        h.folder = fxMode ? "GrainFxBox" : "GrainBox";
        h.title = fxMode ? "GrainFxBox" : "GrainBox";
        h.factory = [this](){ return factorySnapshots(); };
        h.capture = [this](){ return captureSnapshot(); };
        h.apply = [this](const ofJson& a, const ofJson& b, float t, bool sw){
            if(t >= 1.0f && &a == &b) applySnapshot(b);   // a recall: every value it holds
            else applyMorph(a, b, t, sw);
        };
        if(!fxMode) h.importLegacy = [this, home](){   // an earlier build's single file
            for(const std::filesystem::path old : {home / "_current.json",
                     std::filesystem::path(ofToDataPath("Supercollider/GrainBoxSnapshots/_current.json", true))}) {
                if(!std::filesystem::exists(old)) continue;
                ofJson j;
                try { j = ofLoadJson(old.string()); } catch(...) { continue; }
                const ofJson* arr = j.contains("slots") && j["slots"].is_array() ? &j["slots"]
                                  : j.contains("gbpSnapshots") && j["gbpSnapshots"].is_array() ? &j["gbpSnapshots"] : nullptr;
                if(!arr) continue;
                bool any = false;
                for(int k = 0; k < std::min(scSnapshots::SLOTS, (int)arr->size()); k++) {
                    if(!(*arr)[k].is_object()) continue;
                    ofJson s = (*arr)[k];
                    if(s.contains("__name")) { s["name"] = s["__name"]; s.erase("__name"); }
                    snaps.slots[k] = s; snaps.used[k] = true; any = true;
                }
                if(any) return true;
            }
            return false;
        };
        h.bpm = [this](){ return effectiveBpm(); };
        h.paramMenu = [this](const std::string& k){ drawPublishedCurrentItemUnderline(k); drawNodePublishContextMenu(k); };
        for(auto& p : fxOnP) snaps.morph.bypass(p);
        snaps.morph.mode(echoFilterP, 4);
        h.morphBlocked = [this](const std::string& k) {
            auto it=publishedEditorParameterHandles.find(k); return it!=publishedEditorParameterHandles.end() && it->second->hasInConnection();
        };
        h.morphChanged = [this]() {
            rebuildFxAll();sendFxParamsAll();
            for(auto& ph:playheads){
                // Upload the 512-point envelope only when the morph moved it
                const auto envBefore = ph->envKey;
                computeEnvData(*ph);
                if(ph->envKey != envBefore) ph->envNeedsUpdate = true;
                const auto pan = panSend(*ph, phVoices(*ph));
                for(auto& [server,synth]:ph->synths){ setFilterArgs(*ph,synth); setScaleArgs(*ph,synth); if(synth) synth->set("panaz", pan); }
            }
        };
        if(fxMode) {
            setLiveInput(p0,true);
            timeUnitsP.set(1);
            applyFxDefaults(p0);
        }
        initialSnapshot=captureSnapshot();
        snaps.setup(h);
    }
}

// GrainFxBox's starting sound: a granular delay on the input, playing on its
// own (Drone), every channel on its own speaker
void scGrainBoxPoly::applyFxDefaults(Playhead& ph) {
    ph.liveLength.set(16.0f);                  // room for the GrainStretch delay windows
    ph.drone.set(true);
    ph.pitchMode.set(0);                       // semitones: 0 = as played
    ph.pitch.set(vector<float>{0.0f});
    ph.autoTrig.set(true);
    ph.intervalUnit.set(1);                    // ms
    ph.autoTrigBeatDiv.set(vector<float>{40.0f});
    ph.trigDur.set(true);
    ph.overlap.set(2.0f);
    // 200 ms behind the input, +- 20 ms (in the current Time Units)
    ph.position.set(vector<float>{timeUnitsCur == 0 ? 0.05f : (float)secToUnit(0.2)});
    ph.posJit.set(vector<float>{timeUnitsCur == 0 ? 0.005f : (float)secToUnit(0.02)});
    ph.envShape.set(1);                        // Hann
    ph.ampA.set(0.005f); ph.ampR.set(0.05f);   // Wet Mode Gated: a quick switch
}

void scGrainBoxPoly::createPlayheadParameters(Playhead& ph) {
    const std::string x = ph.sfx;
    ph.trigger.set        ("Trigger"      + x, {0},      {0},      {1});
    ph.autoTrig.set       ("AutoTrig"     + x, false);
    // Interval: in the engine's own unit (default Beats; ranges: setIntervalRange)
    ph.intervalUnit.set   ("IntervalUnit" + x, 2, 0, 3);   // Rel, ms, Beats, Pitch
    ph.intervalUnitCur = 2;
    ph.autoTrigBeatDiv.set("Interval"     + x, {defaultInterval(2)}, {1.0f / 16.0f}, {16.0f});
    ph.monoTrig.set       ("MonoTrig"     + x, false);
    ph.trigPhase.set      ("TrigPhase"    + x, {0.0f},   {0.0f},   {1.0f});
    ph.phaseOff.set       ("PhaseOff"     + x, 0.0f,     0.0f,     1.0f);
    ph.maxGrains.set      ("MaxGrains"    + x, 0, 0, 512);
    ph.chance.set         ("Chance"       + x, {1.0f},   {0.0f},   {1.0f});
    ph.uniqueTrig.set     ("UniqueTrig"   + x, false);
    ph.syncGate.set       ("SyncGate"     + x, 0, 0, 1);

    ph.amp.set            ("Amp"          + x, {1.0f},   {0.0f},   {1.0f});
    // A new playhead plays MIDI notes (60: as recorded); presets from before
    // Pitch Mode load as Semitones (presetRecallBeforeSettingParameters).
    ph.pitchMode.set      ("PitchMode"    + x, 1, 0, 1);
    ph.pitch.set          ("Pitch"        + x, {60.0f},  {0.0f},   {127.0f});
    ph.dynamicDur.set     ("DynamicDur"   + x, false);
    ph.trigDur.set        ("TrigDur"      + x, false);
    ph.duration.set       ("Duration"     + x, {0.1f},   {0.0f},   {1.0f});
    ph.position.set       ("Position"     + x, {0.0f},   {0.0f},   {1.0f});
    ph.panAz.set          ("PanAz"        + x, {0.0f},   {0.0f},   {2.0f});
    ph.reverse.set        ("Reverse"      + x, {0.0f},   {0.0f},   {1.0f});
    ph.scaleType.set      ("Scale"        + x, 0, 0, 11);
    ph.scaleRoot.set      ("Root"         + x, 0, 0, 11);
    ph.scaleMask.set      ("ScaleMask"    + x, 4095, 0, 4095);   // Custom: bit k = root + k allowed

    ph.uniqueJit.set      ("UniqueJit"    + x, false);
    ph.posJit.set         ("PosJit"       + x, {0.0f},   {0.0f},   {1.0f});
    ph.pitchJit.set       ("PitchJit"     + x, {0.0f},   {0.0f},   {12.0f});
    ph.durJit.set         ("DurJit"       + x, {0.0f},   {0.0f},   {1.0f});
    ph.ampJit.set         ("AmpJit"       + x, {0.0f},   {0.0f},   {1.0f});
    ph.panAzJit.set       ("PanAzJit"     + x, {0.0f},   {0.0f},   {2.0f});

    ph.inPoint.set        ("InPoint"      + x, 0.0f, 0.0f, 1.0f);
    ph.outPoint.set       ("OutPoint"     + x, 1.0f, 0.0f, 1.0f);
    ph.envAttack.set      ("EnvAttack"    + x, 0.1f, 0.0f, 1.0f);
    ph.envRelease.set     ("EnvRelease"   + x, 0.1f, 0.0f, 1.0f);
    ph.envTension.set     ("EnvTension"   + x, 0.0f, -1.0f, 1.0f);
    ph.envShape.set       ("EnvShape"     + x, 0, 0, 6);
    snaps.morph.mode(ph.envShape, 7);
    ph.liveLength.set     ("Live Length"  + x, 4.0f, 1.0f, 30.0f);
    ph.liveLenBeats.set   ("LiveLenBeats" + x, false);
    ph.grainless.set      ("Grainless"    + x, false);
    ph.delayJump.set      ("DelayJump"    + x, false);
    ph.overlap.set        ("Overlap"      + x, 1.0f, 0.25f, 8.0f);
    ph.positionModSpan.set("Position Mod Span" + x, 1.0f, 0.0f, 30000.0f);
    ph.positionModUnit.set("Position Mod Units" + x, 0, 0, 2);
    ph.grainTail.set      ("Grain Tail"   + x, 0.0f, 0.0f, 2000.0f);
    ph.delayGlide.set     ("DelayGlide"   + x, 50.0f, 0.0f, 2000.0f);
    ph.freeze.set         ("Freeze"       + x, false);
    ph.feedback.set       ("Feedback"     + x, 0.0f, 0.0f, 1.1f);
    ph.fbTone.set         ("FbTone"       + x, 0.5f, 0.0f, 1.0f);
    ph.freezeOnGate.set("Freeze On Gate"+x,false);
    ph.followScanPitch.set("Follow Scan Pitch"+x,false);

    ph.levels.set         ("Levels"       + x, {1.0f},   {0.0f},   {1.0f});
    // 0 = follow N Chan (from the offset to the last channel)
    ph.channels.set       ("Channels"     + x, 0, 0, MAX_CHANNELS);
    ph.chanOffset.set     ("ChanOffset"   + x, 0, 0, MAX_CHANNELS - 1);
    ph.numPlayheads.set   ("Playheads"    + x, 1, 1, MAX_VOICES);
    ph.mute.set           ("Mute"         + x, false);
    ph.solo.set           ("Solo"         + x, false);
    ph.sampleGain.set     ("Sample Gain"  + x, 1.0f, 0.0f, 4.0f);
    ph.filterType.set     ("Filter"       + x, 0, 0, 5);
    snaps.morph.mode(ph.filterType,6);   // 5 LP-HP (DJ)
    ph.cutoff.set         ("Cutoff"       + x, 1000.0f, 20.0f, 20000.0f);
    ph.filterQ.set        ("FilterQ"      + x, 0.707f, 0.5f, 20.0f);
    ph.latchAmp.set       ("LatchAmp"     + x, false);
    ph.latchCut.set       ("LatchCut"     + x, false);

    // Modulation: the gate the envelopes follow, the voices' placement
    ph.gate.set           ("Gate"         + x, {0.0f},   {0.0f},   {1.0f});
    ph.drone.set("Drone" + x, false);
    ph.ampA.set           ("Amp Attack"   + x, 0.01f, 0.001f, 10.0f);
    ph.ampD.set           ("Amp Decay"    + x, 0.3f,  0.001f, 10.0f);
    ph.ampS.set           ("Amp Sustain"  + x, 1.0f,  0.0f,   1.0f);
    ph.ampR.set           ("Amp Release"  + x, 0.5f,  0.001f, 20.0f);
    ph.ampCA.set          ("Amp Attack Curve"  + x, -4.0f, -12.0f, 12.0f);
    ph.ampCD.set          ("Amp Decay Curve"   + x, -4.0f, -12.0f, 12.0f);
    ph.ampCR.set          ("Amp Release Curve" + x, -4.0f, -12.0f, 12.0f);
    ph.placement.set      ("Placement"    + x, 3, 0, 3);   // Source (1:1) unless a preset says otherwise
    snaps.morph.mode(ph.placement,4);
    snaps.morph.bypass(ph.drone);   // the Amp Envelope / drone paths crossfade across morphs
    snaps.morph.resolved(ph.scaleType,
        [this, p = &ph](const ofJson& saved) -> ofJson { return scaleMorphData(*p, saved); },
        [this, p = &ph]() {
            ofJson key=ofJson::array();
            for(const auto* control : {&p->scaleType,&p->scaleRoot,&p->scaleMask}){
                const auto pin=publishedEditorParameterHandles.find(control->getEscapedName());
                key.push_back(pin!=publishedEditorParameterHandles.end() && pin->second->hasInConnection());
                key.push_back(control->get());
            }
            return key;
        });
    // the window combos' names (published: dropdowns), as drawn there
    dropdowns.set(ph.intervalUnit.getEscapedName(), {"Rel", "ms", "Beats", "Pitch"});
    dropdowns.set(ph.scaleType.getEscapedName(), {"Off", "Chromatic", "Major", "Minor", "Harm. minor", "Dorian",
                                                  "Pent. major", "Pent. minor", "Whole tone", "Octaves", "Fifths+oct", "Custom"});
    dropdowns.set(ph.scaleRoot.getEscapedName(), {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
    dropdowns.set(ph.envShape.getEscapedName(), {"Custom", "Hann", "Gaussian", "Percussive", "Reverse Perc", "Trapezoid", "Rectangular"});
    dropdowns.set(ph.filterType.getEscapedName(), std::vector<const char*>(kFilterNames, kFilterNames + 6));

    dropdowns.set(ph.placement.getEscapedName(), {"Manual (PanAz)", "Spread", "Channels", "Source (1:1)"});
    ph.spreadWidth.set    ("Spread Width" + x, 1.0f, 0.0f, 1.0f);
    ph.stereoWidth.set    ("Stereo Width" + x, 0.0f, 0.0f, 1.0f);
    ph.envData.assign(ENV_BUFFER_SIZE, 0.0f);
    ph.envKey.clear();
    setupModulation(ph);
}

// Exactly n values (the playhead's voice count): a shorter vector repeats, a
// longer one is cut (a longer /n_setn would spill into the next controls).
std::vector<float> scGrainBoxPoly::expandF(const vector<float>& v, int n) const {
    n = std::max(1, n);
    if((int)v.size() == n || v.empty()) return v;
    vector<float> out(n);
    for(int i = 0; i < n; i++) out[i] = v[i % (int)v.size()];
    return out;
}


// Global offset added to every voice (no clipping here: the SynthDef clips
// pos / dur after adding jitter and LFO, and chance is a threshold)
std::vector<float> scGrainBoxPoly::withOffset(const vector<float>& v, int n, float off) const {
    std::vector<float> out = expandF(v, n);
    for(auto& x : out) x += off;
    return out;
}

void scGrainBoxPoly::sendOffsetParams(Playhead& ph) {
    const int nv = phVoices(ph);
    const auto pos = posSend(ph, nv);
    const auto dur = durSend(ph, nv);
    const auto chc = withOffset(ph.chance.get(), nv, gChanceP.get());
    const auto div = divSend(ph, nv);
    const bool rel = (timeUnitsCur == 0);
    for(auto& [srv, s] : ph.synths) {
        if(!s) continue;
        scSynthControlBatch controls(s,srv);
        controls.set("autotrigbeatdiv", div);
        controls.set("position", pos);
        controls.set("posmodscale",positionModScale(ph));
        controls.set("duration", dur);
        controls.set("chance",   chc);
        if(!rel) {
            // absolute units: every one of these depends on the region / length
            controls.set("inpoint",  inRelOf(ph));
            controls.set("outpoint", outRelOf(ph));
            controls.set("posjit",   posAmtSend(ph, ph.posJit.get(), nv));
            controls.set("durjit",   durAmtSend(ph, ph.durJit.get(), nv));
        }
        controls.send();
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Time units
// ════════════════════════════════════════════════════════════════════════════
//
// Relative (0): the values are sent exactly as stored (today's behaviour).
// ms (1) / Beats (2), converted when sent (at the effective bpm):
//   file:  In / Out = time from the file start;  Position = time from In;
//          Duration = grain length;  jitter / LFO amounts = time amounts.
//   Live:  Position = delay behind the write head (D; the SynthDef maps raw
//          position r to D = 5 ms + r * (Len - 10 ms));  In / Out = the
//          delay range (same mapping);  Duration = grain length.
// = the SynthDef's safety gap (5 ms: a grain never reads where the recorder
// is writing; it was 30 ms, which took a visible bite off short buffers)
namespace { constexpr float kLiveGap = 0.005f; }

// Grainless (a delay line): Position 0 = now, no grain safety gap
float scGrainBoxPoly::liveGap(const Playhead& ph) const {
    return (ph.liveInput && ph.grainless.get()) ? 0.0f : kLiveGap;
}

namespace { inline float ph0LiveConv(float v, bool toBeats, float bpm) {
    return toBeats ? v * bpm / 60.0f : v * 60.0f / bpm;
} }

float scGrainBoxPoly::liveLenSec(const Playhead& ph) const {
    const float v = ph.liveLength.get();
    return ph.liveLenBeats.get() ? v * 60.0f / std::max(1.0f, effectiveBpm()) : v;
}

double scGrainBoxPoly::unitToSec(double u) const {
    switch(timeUnitsCur) {
        case 1:  return u * 0.001;
        case 2:  return u * 60.0 / std::max(1.0, (double)effectiveBpm());
        default: return u;
    }
}

double scGrainBoxPoly::secToUnit(double sec) const {
    switch(timeUnitsCur) {
        case 1:  return sec * 1000.0;
        case 2:  return sec * std::max(1.0, (double)effectiveBpm()) / 60.0;
        default: return sec;
    }
}

float scGrainBoxPoly::lengthSec(const Playhead& ph) const {
    if(ph.liveInput) return std::max(0.1f, liveLenSec(ph));
    const float d = sampleOf(ph).durationSecs;
    return d > 0.0f ? d : 1.0f;
}

float scGrainBoxPoly::inRelOf(const Playhead& ph) const {
    if(timeUnitsCur == 0) return ph.inPoint.get();
    const float L = lengthSec(ph), sec = (float)unitToSec(ph.inPoint.get());
    const float r = ph.liveInput ? (sec - liveGap(ph)) / std::max(1e-6f, L - 2.0f * liveGap(ph)) : sec / L;
    return std::max(0.0f, std::min(1.0f, r));
}

float scGrainBoxPoly::outRelOf(const Playhead& ph) const {
    if(timeUnitsCur == 0) return ph.outPoint.get();
    const float L = lengthSec(ph), sec = (float)unitToSec(ph.outPoint.get());
    const float r = ph.liveInput ? (sec - liveGap(ph)) / std::max(1e-6f, L - 2.0f * liveGap(ph)) : sec / L;
    return std::max(0.0f, std::min(1.0f, r));
}

float scGrainBoxPoly::posScaleSec(const Playhead& ph) const {
    const float L = lengthSec(ph), span = std::max(1e-6f, outRelOf(ph) - inRelOf(ph));
    return std::max(1e-6f, span * (ph.liveInput ? std::max(1e-6f, L - 2.0f * liveGap(ph)) : L));
}

float scGrainBoxPoly::posOffsetSec(const Playhead& ph) const {
    if(!ph.liveInput) return 0.0f;
    return liveGap(ph) + inRelOf(ph) * std::max(1e-6f, lengthSec(ph) - 2.0f * liveGap(ph));
}

float scGrainBoxPoly::durScaleSec(const Playhead& ph) const {
    return std::max(1e-6f, std::max(1e-6f, outRelOf(ph) - inRelOf(ph)) * lengthSec(ph));
}

std::vector<float> scGrainBoxPoly::posSend(const Playhead& ph, int n) const {
    if(timeUnitsCur == 0) return withOffset(ph.position.get(), n, gPosP.get());
    std::vector<float> out = expandF(ph.position.get(), n);
    const float sc = posScaleSec(ph), off = posOffsetSec(ph);
    const float g  = (float)unitToSec(gPosP.get()) / sc;
    for(auto& x : out) x = ((float)unitToSec(x) - off) / sc + g;
    return out;
}

std::vector<float> scGrainBoxPoly::durSend(const Playhead& ph, int n) const {
    if(timeUnitsCur == 0) return withOffset(ph.duration.get(), n, gDurP.get());
    std::vector<float> out = expandF(ph.duration.get(), n);
    const float sc = durScaleSec(ph), g = (float)unitToSec(gDurP.get());
    for(auto& x : out) x = ((float)unitToSec(x) + g) / sc;
    return out;
}

std::vector<float> scGrainBoxPoly::posAmtSend(const Playhead& ph, const vector<float>& v, int n) const {
    std::vector<float> out = expandF(v, n);
    if(timeUnitsCur == 0) return out;
    const float sc = posScaleSec(ph);
    for(auto& x : out) x = (float)unitToSec(x) / sc;
    return out;
}

std::vector<float> scGrainBoxPoly::durAmtSend(const Playhead& ph, const vector<float>& v, int n) const {
    std::vector<float> out = expandF(v, n);
    if(timeUnitsCur == 0) return out;
    const float sc = durScaleSec(ph);
    for(auto& x : out) x = (float)unitToSec(x) / sc;
    return out;
}

double scGrainBoxPoly::intervalUnitToSec(const Playhead& ph, int unit, double v) const {
    const double beat = 60.0 / std::max(1.0, (double)effectiveBpm());
    if(unit == 3) return 1.0 / (440.0 * std::pow(2.0, (v - 69.0) / 12.0));
    return unit == 1 ? v * 0.001 : unit == 2 ? v * beat : v * durScaleSec(ph);
}

double scGrainBoxPoly::intervalSecToUnit(const Playhead& ph, int unit, double sec) const {
    const double beat = 60.0 / std::max(1.0, (double)effectiveBpm());
    if(unit == 3) return 69.0 + 12.0 * std::log2(1.0 / (std::max(1e-6, sec) * 440.0));
    return unit == 1 ? sec * 1000.0 : unit == 2 ? sec / beat : sec / std::max(1e-6, (double)durScaleSec(ph));
}

float scGrainBoxPoly::intervalSec(const Playhead& ph, float v) const {
    return (float)intervalUnitToSec(ph, ph.intervalUnitCur, v);
}

// 1/1000 .. all of the region, 10 ms .. 16 s, 1/128 beat .. 4 bars
void scGrainBoxPoly::setIntervalRange(Playhead& ph) {
    const int u = ph.intervalUnitCur;
    // Pitch: MIDI 0 (8 Hz) .. 96 (C7, 2093 Hz)
    ph.autoTrigBeatDiv.setMin(vector<float>{u == 1 ? 10.0f    : u == 2 ? 1.0f / 128.0f : u == 3 ? 0.0f  : 0.001f});
    ph.autoTrigBeatDiv.setMax(vector<float>{u == 1 ? 16000.0f : u == 2 ? 16.0f        : u == 3 ? 96.0f : 1.0f});
}

// The SynthDef's clock counts grains per beat: beat length / interval
// (Beats: 1 / interval, so the tempo never needs a re-send)
std::vector<float> scGrainBoxPoly::divSend(const Playhead& ph, int n) const {
    std::vector<float> out = expandF(ph.autoTrigBeatDiv.get(), n);
    const double beat = 60.0 / std::max(1.0, (double)effectiveBpm());
    for(auto& x : out)
        // up to 4096 grains per beat: audio-rate triggers (Pitch unit)
        x = (float)std::max(1.0 / 64.0, std::min(4096.0, beat / std::max(1e-5, (double)intervalSec(ph, x))));
    return out;
}

std::vector<float> scGrainBoxPoly::trigPhaseSend(const Playhead& ph, int n) const {
    n = std::max(1, n);
    std::vector<float> phases = expandF(ph.trigPhase.get(), n);
    if(phases.empty()) phases.assign(n, 0.0f);
    const float spread = ph.phaseOff.get();
    if(spread <= 0.0f || n == 1) return phases;
    for(int i = 0; i < n; ++i){
        phases[i] = std::fmod(phases[i] + spread * (float)i / (float)n, 1.0f);
    }
    return phases;
}

void scGrainBoxPoly::sendDiv(Playhead& ph) {
    const auto div = divSend(ph, phVoices(ph));
    for(auto& [srv, s] : ph.synths) if(s) s->set("autotrigbeatdiv", div);
}

float scGrainBoxPoly::defaultInterval(int unit) const {
    return unit == 1 ? 500.0f : unit == 2 ? 1.0f : unit == 3 ? 36.0f : 0.25f;   // Pitch: C2 (65 Hz)
}

const char* scGrainBoxPoly::timeFmt() const {
    return timeUnitsCur == 1 ? "%.0f ms" : timeUnitsCur == 2 ? "%.2f b" : "%.3f";
}

// Waveform x (0..1 of the view's full width) of a relative position: files as
// is; Live shows age (0 = now), raw r sits at D = gap + r * (Len - 2 gap)
float scGrainBoxPoly::relToDisplay(const Playhead& ph, float rel) const {
    if(!ph.liveInput) return rel;
    const float L = lengthSec(ph);
    return (liveGap(ph) + rel * std::max(1e-6f, L - 2.0f * liveGap(ph))) / L;
}

float scGrainBoxPoly::displayToRel(const Playhead& ph, float x) const {
    if(!ph.liveInput) return x;
    const float L = lengthSec(ph);
    return std::max(0.0f, std::min(1.0f, (x * L - liveGap(ph)) / std::max(1e-6f, L - 2.0f * liveGap(ph))));
}

// Parameter ranges of the current unit: 0 .. the playhead's length (file or
// Live Len), rounded UP to 1 / 2 / 5 x 10^k so they stay stable when the
// length changes a little; the global offsets: +- the largest of them.
// Values are never clamped by a range change (connections are not clipped).
void scGrainBoxPoly::updateTimeRanges() {
    auto nice = [](double x) {
        if(x <= 0.0) return 1.0;
        const double p = std::pow(10.0, std::floor(std::log10(x)));
        for(double m : {1.0, 2.0, 5.0, 10.0}) if(m * p >= x * (1.0 - 1e-9)) return m * p;
        return 10.0 * p;
    };
    float gMax = 1.0f;
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        float hi = 1.0f;
        if(timeUnitsCur != 0) hi = (float)nice(secToUnit(lengthSec(ph)));
        gMax = std::max(gMax, hi);
        ph.inPoint.setMin(0.0f);  ph.inPoint.setMax(hi);
        ph.outPoint.setMin(0.0f); ph.outPoint.setMax(hi);
        for(auto* v : {&ph.position, &ph.duration, &ph.posJit, &ph.durJit}) {
            v->setMin(vector<float>{0.0f});
            v->setMax(vector<float>{hi});
        }
        ph.intervalUnitCur = std::max(0, std::min(3, ph.intervalUnit.get()));
        setIntervalRange(ph);
    }
    gPosP.setMin(-gMax); gPosP.setMax(gMax);
    gDurP.setMin(-gMax); gDurP.setMax(gMax);
}

// Switch unit without a jump: every affected value -> relative (old unit) ->
// new unit. Relative in/out and the scales do not depend on the unit.
void scGrainBoxPoly::convertTimeUnits(int from, int to) {
    if(from == to) return;
    const double bpm = std::max(1.0, (double)effectiveBpm());
    auto secOf  = [bpm](int m, double v) { return m == 1 ? v * 0.001 : m == 2 ? v * 60.0 / bpm : v; };
    auto unitOf = [bpm](int m, double sec) { return m == 1 ? sec * 1000.0 : m == 2 ? sec * bpm / 60.0 : sec; };

    struct Conv {
        Playhead* ph; float inR, outR, L, ps, po, ds;
    };
    std::vector<Conv> cv;
    timeUnitsCur = from;
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        cv.push_back({&ph, inRelOf(ph), outRelOf(ph), lengthSec(ph),
                      posScaleSec(ph), posOffsetSec(ph), durScaleSec(ph)});
    }
    const Conv c0 = cv.empty() ? Conv{nullptr, 0, 1, 1, 1, 0, 1} : cv[0];
    const float gPosRel = from == 0 ? gPosP.get() : (float)(secOf(from, gPosP.get()) / c0.ps);
    const float gDurRel = from == 0 ? gDurP.get() : (float)(secOf(from, gDurP.get()) / c0.ds);

    struct NewVals {
        float in, out;
        vector<float> pos, dur, pj, dj;
    };
    std::vector<NewVals> nv;
    for(auto& c : cv) {
        Playhead& ph = *c.ph;
        auto regionUnit = [&](float rel) -> float {
            if(to == 0) return rel;
            const double sec = ph.liveInput ? liveGap(ph) + rel * std::max(1e-6f, c.L - 2.0f * liveGap(ph)) : rel * c.L;
            return (float)unitOf(to, sec);
        };
        auto convPos = [&](vector<float> v) {
            for(auto& x : v) {
                const double raw = from == 0 ? x : (secOf(from, x) - c.po) / c.ps;
                x = to == 0 ? (float)raw : (float)unitOf(to, c.po + raw * c.ps);
            }
            return v;
        };
        auto convAmt = [&](vector<float> v, float scale) {
            for(auto& x : v) {
                const double raw = from == 0 ? x : secOf(from, x) / scale;
                x = to == 0 ? (float)raw : (float)unitOf(to, raw * scale);
            }
            return v;
        };
        nv.push_back({regionUnit(c.inR), regionUnit(c.outR),
                      convPos(ph.position.get()), convAmt(ph.duration.get(), c.ds),
                      convAmt(ph.posJit.get(), c.ps), convAmt(ph.durJit.get(), c.ds)});
    }

    timeUnitsCur = to;
    updateTimeRanges();
    for(size_t k = 0; k < cv.size(); k++) {
        Playhead& ph = *cv[k].ph;
        ph.inPoint.set(nv[k].in);
        ph.outPoint.set(nv[k].out);
        ph.position.set(nv[k].pos);
        ph.duration.set(nv[k].dur);
        ph.posJit.set(nv[k].pj);
        ph.durJit.set(nv[k].dj);
    }
    gPosP.set(to == 0 ? gPosRel : (float)unitOf(to, gPosRel * c0.ps));
    gDurP.set(to == 0 ? gDurRel : (float)unitOf(to, gDurRel * c0.ds));
    for(auto& ph : playheads) sendOffsetParams(*ph);   // one consistent state
    lastTimeBpm = effectiveBpm();
}

// ── Per-playhead output channels ─────────────────────────────────────────────
// Offset: first output channel (0..N-1). Channels: 0 follows N Chan (all
// channels from the offset on), otherwise clamped so offset + channels <= N.
int scGrainBoxPoly::phOffset(const Playhead& ph) const {
    const int N = std::max(1, std::min(MAX_CHANNELS, numChannelsP.get()));
    return std::max(0, std::min(N - 1, ph.chanOffset.get()));
}

int scGrainBoxPoly::phChannels(const Playhead& ph) const {
    const int N   = std::max(1, std::min(MAX_CHANNELS, numChannelsP.get()));
    const int off = phOffset(ph);
    int c = ph.channels.get();
    if(c <= 0) c = N - off;
    return std::max(1, std::min(N - off, c));
}

// ════════════════════════════════════════════════════════════════════════════
// Engine = control synth + one voice synth per playhead + output synth
// ════════════════════════════════════════════════════════════════════════════

namespace {
bool gbpCtlBusIsLive(ofxSCServer* srv, ofxSCBus* b) {
    if(!srv || !b || b->index < 0 || b->index >= (int)srv->controlBusses.size()) return false;
    return srv->controlBusses[b->index] == b;
}
} // namespace

int scGrainBoxPoly::phVoices(const Playhead& ph) const {
    return std::clamp(std::max(ph.numPlayheads.get(),ph.voiceMorphCapacity),1,MAX_VOICES);
}

// The control synth handles every slot of its capacity, so it is sized to the
// playhead count (one playhead costs as little as before)
int scGrainBoxPoly::ctlCap(const Playhead& ph) const {
    const int n = phVoices(ph);
    for(int c : {8, 32, 128}) if(n <= c) return c;
    return MAX_VOICES;
}

int scGrainBoxPoly::ctlBusSize(const Playhead& ph) const {
    return 104 + 15 * ctlCap(ph);   // shared values (scGrainBoxPoly.scd) + 15 per playhead
}

// Playheads crossed a capacity (8 / 32 / 128 / 500): a control synth of the
// new size on a new bus, replacing the old one in place; the voices and the
// output synth read the new bus. (The engine LFOs and free clock restart.)
void scGrainBoxPoly::replaceCtl(Playhead& ph, ofxSCServer* srv) {
    if(!ph.synths.count(srv) || !ph.synths[srv]) return;
    ofxSCSynth* old = ph.synths[srv];
    if(old->getName() == defNameFor(ph)) return;
    const int oldID = old->nodeID;
    delete old;                              // no /n_free: the replace frees it
    ensureEngineBuses(ph, srv);              // re-sized ctl bus
    auto* s = new ofxSCSynth(defNameFor(ph), srv);
    ph.synths[srv] = s;
    configureSynth(ph, s, srv);              // every control, incl. ctl / clk
    s->set("active", runsOn(srv) ? 1.0f : 0.0f);
    s->createAndRun(4, oldID, runsOn(srv) && !ph.isPaused);
    const int bus = ph.ebus[srv].ctl->index;
    for(auto* v : ph.voices[srv]) if(v) v->set("ctl", bus);
    if(ph.outSynths.count(srv) && ph.outSynths[srv]) ph.outSynths[srv]->set("ctl", bus);
    if(ph.liveSC.count(srv) && ph.liveSC[srv].rec) ph.liveSC[srv].rec->set("gatefreeze", bus + 97);   // Freeze on Gate
    ph.needHard = true;                      // re-anchor the new clock
    if(syncToTransportP.get()) follower.requestAnchor();
}

// GrainBoxPolyV_K_N: K = channels of the engine's sample, N = its speakers;
// Source placement: GrainBoxPolyVC_K (K channels unpanned, the output synth
// puts them on their speakers)
std::string scGrainBoxPoly::voiceDefFor(const Playhead& ph) const {
    const bool src = sourceRouted(ph);
    const int k = src ? sourceChannels(ph) : std::max(1, std::min(MAX_SAMPLE_CHANNELS, sourceChannels(ph)));
    bool sync = false;
    sync = syncToTransportP.get();
    // Live, Grainless: a delay line per playhead
    if(ph.liveInput && ph.grainless.get())
        return std::string(ph.delayJump.get() ? "GrainBoxPolyDJ" : "GrainBoxPolyD") + (src ? "C" : "") + "_"
               + ofToString(src ? k : phChannels(ph));
    // transport grid / Mono trigger: their own variants, so the others don't pay for them
    const std::string pre = std::string(sync ? "S" : "") + (ph.monoTrig.get() ? "M" : "");
    if(src) return "GrainBoxPolyVC" + pre + "_" + ofToString(k);
    return "GrainBoxPolyV" + pre + "_" + ofToString(k) + "_" + ofToString(phChannels(ph));
}

int scGrainBoxPoly::sourceChannels(const Playhead& ph) const {
    return std::max(1, std::min(MAX_CHANNELS, sampleOf(ph).numChannels));
}

int scGrainBoxPoly::liveChannels(const Playhead& ph) const {
    return ph.placement.get() == 3 ? std::max(1, std::min(MAX_CHANNELS, numChannelsP.get())) : 1;
}

bool scGrainBoxPoly::sourceRouted(const Playhead& ph) const {
    return ph.placement.get() == 3 && sourceChannels(ph) >= 2 && phChannels(ph) >= 2;
}

// Live and recording another width than Placement / N Chan want: a new
// recording of the right width (the voices follow with refreshPlayheadSynths)
void scGrainBoxPoly::syncLiveChannels(Playhead& ph) {
    if(!ph.liveInput) return;
    const int want = liveChannels(ph);
    for(auto& [srv, l] : ph.liveSC)
        if((int)l.bufs.size() != want) { resizeLiveBuffers(ph); return; }
}

std::string scGrainBoxPoly::outDefFor(const Playhead& ph) const {
    return "GrainBoxPolyOut_" + ofToString(phChannels(ph));
}

// Buses are allocated client-side only (no server message), so they are kept
// across graph recomputes; stale ones (server reboot) are replaced.
void scGrainBoxPoly::ensureEngineBuses(Playhead& ph, ofxSCServer* srv) {
    if(!srv) return;
    auto& b = ph.ebus[srv];
    if(b.ctl && !gbpCtlBusIsLive(srv, b.ctl)) { delete b.ctl; b.ctl = nullptr; }
    if(b.ctl && b.ctl->channels != ctlBusSize(ph)) { b.ctl->free(); delete b.ctl; b.ctl = nullptr; }
    if(b.clk && !scLive::bus(srv, b.clk))    { delete b.clk; b.clk = nullptr; }
    if(b.mix && !scLive::bus(srv, b.mix))    { delete b.mix; b.mix = nullptr; }
    if(!b.ctl) {
        b.ctl = new ofxSCBus(RATE_CONTROL, ctlBusSize(ph), srv);
        if(b.ctl->index + b.ctl->channels > 16384)
            ofLogWarning("scGrainBoxPoly") << "engine " << (ph.index + 1) << " uses control buses up to "
                << (b.ctl->index + b.ctl->channels) << ": raise the server's Control Busses above that "
                << "(Supercollider server settings) if this engine is silent";
    }
    if(!b.clk) b.clk = new ofxSCBus(RATE_AUDIO, 7, srv);
    if(!b.mix) b.mix = new ofxSCBus(RATE_AUDIO, MAX_CHANNELS, srv);
}

void scGrainBoxPoly::freeEngineBuses(Playhead& ph, ofxSCServer* srv) {
    auto it = ph.ebus.find(srv);
    if(it == ph.ebus.end()) return;
    auto& b = it->second;
    if(b.ctl) { if(gbpCtlBusIsLive(srv, b.ctl)) b.ctl->free(); delete b.ctl; }
    if(b.clk) { if(scLive::bus(srv, b.clk))    b.clk->free(); delete b.clk; }
    if(b.mix) { if(scLive::bus(srv, b.mix))    b.mix->free(); delete b.mix; }
    ph.ebus.erase(it);
}

// One playhead's voice synth (not running yet), with its /grainTrig listener
ofxSCSynth* scGrainBoxPoly::newVoiceSynth(Playhead& ph, ofxSCServer* srv, int i) {
    ensureEngineBuses(ph, srv);
    auto& b = ph.ebus[srv];
    auto* v = new ofxSCSynth(voiceDefFor(ph), srv);
    v->set("out", b.mix->index);
    v->set("ctl", b.ctl->index);
    v->set("clk", b.clk->index);
    v->set("idx", i);
    v->set("morphgain",ph.voiceMorphWeights.empty()?1.0f:scVoiceCountMorph::presence(ph.voiceMorphWeights,i));
    ensureModResources(ph, srv);
    setModArgs(ph, v, srv);
    Playhead* p = &ph;
    ph.audiblePositions.clear();
    // Replies include the actual DSP read position, after modulation and safety limits.
    auto& ls = ph.voiceListeners[srv];
    if((int)ls.size() <= i) ls.resize(i + 1);
    ls[i] = std::make_unique<ofEventListener>(v->newFeedbackMessage.newListener(
        [this, p, v](ofxOscMessage& msg) {
            if(msg.getAddress()=="/grainHead" && msg.getNumArgs()>=3 && msg.getArgAsInt(0)==v->nodeID) {
                const int voice=msg.getArgAsInt(1);
                if(voice>=0 && voice<phVoices(*p)) {
                    p->audiblePositions.resize(phVoices(*p),-1.0f);
                    p->audiblePositions[voice]=msg.getArgAsFloat(2);
                }
                return;
            }
            if(msg.getAddress() != "/grainTrig" || msg.getNumArgs() < 5) return;
            if(msg.getArgAsInt(0) != v->nodeID) return;
            GrainHighlight gh;
            gh.channel  = msg.getArgAsInt(1);                 // playhead index
            gh.position = msg.getArgAsFloat(2);
            gh.duration = msg.getArgAsFloat(3);
            gh.amp      = std::max(0.0f, msg.getArgAsFloat(4));
            if(gh.channel>=0 && gh.channel<phVoices(*p)) {
                p->audiblePositions.resize(phVoices(*p),-1.0f);
                p->audiblePositions[gh.channel]=gh.position;
            }
            gh.playhead = p->index;
            gh.maxLife  = std::max(gh.duration, 0.033f);
            gh.lifeTime = gh.maxLife;
            grainHighlights.push_back(gh);
        }));
    return v;
}

// Voices + output synth objects (args queued; created by runEngineChain)
void scGrainBoxPoly::buildEngineObjects(Playhead& ph, ofxSCServer* srv) {
    freeEngineVoices(ph, srv);
    ensureEngineBuses(ph, srv);
    auto& b  = ph.ebus[srv];
    auto& vs = ph.voices[srv];
    for(int i = 0; i < phVoices(ph); i++) vs.push_back(newVoiceSynth(ph, srv, i));
    auto* o = new ofxSCSynth(outDefFor(ph), srv);
    o->set("in",  b.mix->index);
    o->set("ctl", b.ctl->index);
    o->set("out", outBusFor(ph, srv));
    o->set("fbbus", fbBusFor(ph, srv));
    o->set("srck", sourceRouted(ph) ? (float)sourceChannels(ph) : 0.0f);
    ph.outSynths[srv] = o;
}

// Voices right after the control synth, the output synth after the voices
void scGrainBoxPoly::runEngineChain(Playhead& ph, ofxSCServer* srv, bool run) {
    if(!ph.synths.count(srv) || !ph.synths[srv]) return;
    ofxSCSynth* prev = ph.synths[srv];
    for(auto* v : ph.voices[srv]) if(v) { v->createAndRun(3, prev->nodeID, run); prev = v; }
    auto o = ph.outSynths.find(srv);
    if(o != ph.outSynths.end() && o->second) o->second->createAndRun(3, prev->nodeID, run);
    if(ph.index == 0 && fxMode) createDry(srv);   // Dry/Wet's dry path, after engine 1
}

void scGrainBoxPoly::freeEngineVoices(Playhead& ph, ofxSCServer* srv) {
    if(ph.index == 0) freeDry(srv);
    ph.voiceListeners.erase(srv);
    auto it = ph.voices.find(srv);
    if(it != ph.voices.end()) {
        for(auto* v : it->second) if(v) { v->free(); delete v; }
        ph.voices.erase(it);
    }
    auto o = ph.outSynths.find(srv);
    if(o != ph.outSynths.end()) {
        if(o->second) { o->second->free(); delete o->second; }
        ph.outSynths.erase(o);
    }
}

// Playheads changed while the engine runs: new voices before the output
// synth, extra ones freed (the highest indices go first)
void scGrainBoxPoly::syncVoiceCount(Playhead& ph, ofxSCServer* srv) {
    if(!ph.synths.count(srv) || !ph.synths[srv]) return;
    auto& vs = ph.voices[srv];
    auto& ls = ph.voiceListeners[srv];
    const int want = phVoices(ph);
    while((int)vs.size() > want) {
        const int i = (int)vs.size() - 1;
        if(i < (int)ls.size()) ls[i].reset();
        if(vs[i]) { vs[i]->free(); delete vs[i]; }
        vs.pop_back();
    }
    const bool run = runsOn(srv) && !ph.isPaused;
    while((int)vs.size() < want) {
        const int i = (int)vs.size();
        auto* v = newVoiceSynth(ph, srv, i);
        auto o = ph.outSynths.find(srv);
        if(o != ph.outSynths.end() && o->second) v->createAndRun(2, o->second->nodeID, run);   // addBefore out
        else v->createAndRun(3, (vs.empty() ? ph.synths[srv] : vs.back())->nodeID, run);
        vs.push_back(v);
    }
    for(size_t i=0;i<vs.size();++i)if(vs[i])vs[i]->set("morphgain",ph.voiceMorphWeights.empty()?1.0f:scVoiceCountMorph::presence(ph.voiceMorphWeights,int(i)));
}

// The engine's latest synth in SC's order: output, else last voice, else control
ofxSCSynth* scGrainBoxPoly::engineLast(Playhead& ph, ofxSCServer* srv) {
    auto o = ph.outSynths.find(srv);
    if(o != ph.outSynths.end() && o->second) return o->second;
    auto v = ph.voices.find(srv);
    if(v != ph.voices.end() && !v->second.empty() && v->second.back()) return v->second.back();
    auto c = ph.synths.find(srv);
    return (c != ph.synths.end()) ? c->second : nullptr;
}

void scGrainBoxPoly::forEngineSynth(Playhead& ph, const std::function<void(ofxSCSynth*)>& f) {
    for(auto& [srv, s] : ph.synths) if(s) f(s);
    for(auto& [srv, vs] : ph.voices) for(auto* v : vs) if(v) f(v);
    for(auto& [srv, o] : ph.outSynths) if(o) f(o);
}

// The node's output bus, or the FX chain's input bus when a stage is planned.
int scGrainBoxPoly::outBusFor(const Playhead& ph, ofxSCServer* srv) const {
    auto f = fx.find(srv);
    if(f != fx.end() && !f->second.plan.empty() && !f->second.buses.empty() && f->second.buses[0])
        return f->second.buses[0]->index + phOffset(ph);
    auto it = outputBuses.find(srv);
    return (it != outputBuses.end() ? it->second : 0) + phOffset(ph);
}

scGrainBoxPoly::SampleData& scGrainBoxPoly::sampleOf(Playhead& ph) {
    if(ph.liveInput) return ph.live;
    return (ph.index > 0 && ph.ownSample) ? ph.own : mainSample;
}

const scGrainBoxPoly::SampleData& scGrainBoxPoly::sampleOf(const Playhead& ph) const {
    if(ph.liveInput) return ph.live;
    return (ph.index > 0 && ph.ownSample) ? ph.own : mainSample;
}

// False for a buffer object whose index the server no longer maps to it: the
// server rebooted (allocators reset) and the index may belong to someone else,
// so it must neither be used nor /b_free'd.

// Per-voice trigger counters: +1 on each rising edge of the Trigger input.
// SC fires on any increase, so a 1-then-0 pair landing in the same control
// block (which a plain 0/1 value would lose) still fires. Old SynthDefs, which
// fire on a rising value, behave the same with counters.
std::vector<int> scGrainBoxPoly::triggerCountsFor(Playhead& ph) {
    const int n = phVoices(ph);
    const auto& v = ph.trigger.get();
    const int sz = n;   // exactly one value per voice (the control is n wide)
    if((int)ph.triggerCounts.size() < sz) ph.triggerCounts.resize(sz, 0);
    if((int)ph.lastTrigger.size()   < sz) ph.lastTrigger.resize(sz, 0);
    for(int i = 0; i < sz; i++) {
        const int val = v.empty() ? 0 : v[i % (int)v.size()];
        if(val > 0 && ph.lastTrigger[i] <= 0) ph.triggerCounts[i]++;
        ph.lastTrigger[i] = val;
    }
    return std::vector<int>(ph.triggerCounts.begin(), ph.triggerCounts.begin() + sz);
}

void scGrainBoxPoly::setupPlayheadListeners(Playhead& ph) {
    Playhead* p = &ph;

    // Envelope params → recompute and upload
    auto envListener = [this, p](float&) {
        computeEnvData(*p);
        p->envNeedsUpdate = true;
    };
    ph.listeners.push(ph.envAttack.newListener(envListener));
    ph.listeners.push(ph.envRelease.newListener(envListener));
    ph.listeners.push(ph.envTension.newListener(envListener));

    // Scalar synth params
    // filteredOnly: filter / Cut-LFO controls (every GrainBox_K_N has them now)
    auto boolListener = [this, p](ofParameter<bool>& param, const std::string& name, bool filteredOnly = false) {
        p->listeners.push(param.newListener([p, name, filteredOnly](bool& v) {
            for(auto& [srv, s] : p->synths)
                if(s && (!filteredOnly || synthIsFiltered(s))) s->set(name, (int)v);
        }));
    };
    boolListener(ph.autoTrig,   "autotrig");
    boolListener(ph.dynamicDur, "dynamicdur");
    boolListener(ph.trigDur,    "trigdur");
    boolListener(ph.uniqueTrig, "uniquetrig");
    boolListener(ph.uniqueJit,  "uniquejit");
    boolListener(ph.latchAmp,   "latchamp");

    // Mute / solo: every playhead's gain can change (solo)
    ph.listeners.push(ph.mute.newListener([this](bool&) { sendMixParams(); }));
    ph.listeners.push(ph.solo.newListener([this](bool&) { sendMixParams(); }));
    ph.listeners.push(ph.sampleGain.newListener([this, p](float&) { for(auto& [srv, s] : p->synths) setMixArgs(*p, s); }));

    // Filter: an output filter inside the same synth, crossfaded on/off in
    // SC over 20 ms (no synth replacement, so no cut grains / clicks)
    ph.listeners.push(ph.filterType.newListener([this, p](int&) {
        snaps.morph.edited(p->filterType);
        for(auto& [srv, s] : p->synths) if(s && synthIsFiltered(s)) setFilterArgs(*p, s);
    }));
    ph.listeners.push(ph.cutoff.newListener([p](float& v) {
        for(auto& [srv, s] : p->synths) if(s && synthIsFiltered(s)) s->set("cutoff", v);
    }));
    ph.listeners.push(ph.filterQ.newListener([p](float& v) {
        for(auto& [srv, s] : p->synths) if(s && synthIsFiltered(s)) s->set("filterq", v);
    }));

    // In / Out: relative (as always) or, in ms / Beats, converted with every
    // other value that depends on the region (sendOffsetParams)
    auto regionListener = [this, p](float& v, const char* name) {
        if(timeUnitsCur == 0) { for(auto& [srv, s] : p->synths) if(s) s->set(name, v); sendDiv(*p); }
        else                  sendOffsetParams(*p);
        if(p->index == 0)
            sampleMsP.set(std::max(0.0f, (outRelOf(*p) - inRelOf(*p)) * mainSample.durationSecs * 1000.0f));
    };
    ph.listeners.push(ph.inPoint.newListener([regionListener](float& v)  { regionListener(v, "inpoint"); }));
    ph.listeners.push(ph.outPoint.newListener([regionListener](float& v) { regionListener(v, "outpoint"); }));

    // Output channels / offset → another SynthDef variant or output bus
    ph.listeners.push(ph.channels.newListener([this, p](int&) { refreshPlayheadSynths(*p); }));
    ph.listeners.push(ph.chanOffset.newListener([this, p](int&) { refreshPlayheadSynths(*p); }));
    // Playheads: start / free voice synths, then re-send every vector at the
    // new size (playhead i reads index i)
    ph.listeners.push(ph.numPlayheads.newListener([this, p](int&) {
        if(!loadingPreset && !snaps.morph.applying()){p->voiceMorphWeights.clear();p->voiceMorphCapacity=0;p->voiceMorphRetireAt=-1;}
        for(auto* sm : allServers)
            if(sm && sm->getServer()) {
                replaceCtl(*p, sm->getServer());       // only when the capacity changes
                syncVoiceCount(*p, sm->getServer());
            }
        sendAllParams(*p);
        if(p->trigger.get().size() > 1) p->trigger.set(vector<int>(phVoices(*p), 0));
    }));

    // Vector params — expand to the playhead's voice count so a scalar input reaches every voice
    auto vfListener = [this, p](const std::string& name, ofParameter<vector<float>>& param, bool filteredOnly = false) {
        p->listeners.push(param.newListener([this, p, name, filteredOnly](vector<float>& v) {
            auto ev = expandF(v, name == "levels" ? phChannels(*p) : name.rfind("lfo", 0) == 0 ? 1 : phVoices(*p));
            for(auto& [srv, s] : p->synths)
                if(s && (!filteredOnly || synthIsFiltered(s))) s->set(name, ev);
        }));
    };
    vfListener("amp",              ph.amp);
    ph.listeners.push(ph.pitch.newListener([this, p](vector<float>&) {
        if(scScheduling::isBackendSendSuppressed()) return;   // sent timetagged already
        for(auto& [srv, s] : p->synths) if(s) sendPitchTo(*p, srv, s);
    }));
    ph.listeners.push(ph.pitchMode.newListener([this, p](int&) {
        applyPitchModeRange(*p);
        for(auto& [srv, s] : p->synths) if(s) sendPitchTo(*p, srv, s);
    }));
    // position / duration / chance: + the global offsets (sendOffsetParams)
    ph.listeners.push(ph.duration.newListener([this, p](vector<float>&) { sendOffsetParams(*p); }));
    ph.listeners.push(ph.position.newListener([this, p](vector<float>&) { sendOffsetParams(*p); }));
    ph.listeners.push(ph.chance.newListener([this, p](vector<float>&)   { sendOffsetParams(*p); }));
    ph.listeners.push(ph.panAz.newListener([this, p](vector<float>&) {
        const auto ev = panSend(*p, phVoices(*p));
        for(auto& [srv, s] : p->synths) if(s) s->set("panaz", ev);
    }));
    vfListener("reverse",          ph.reverse);
    // Scale / root / custom mask → scaleon, scaleroot, scalemask
    auto scaleListener = [this, p](int&) { snaps.morph.edited(p->scaleType); for(auto& [srv, s] : p->synths) setScaleArgs(*p, s); };
    ph.listeners.push(ph.scaleType.newListener(scaleListener));
    ph.listeners.push(ph.scaleRoot.newListener(scaleListener));
    ph.listeners.push(ph.scaleMask.newListener(scaleListener));
    // Envelope shape → recompute + upload (like attack / release / tension)
    ph.listeners.push(ph.envShape.newListener([this, p](int&) {
        snaps.morph.edited(p->envShape);
        computeEnvData(*p);
        p->envNeedsUpdate = true;
    }));
    // Live input
    // (debounced: a drag would otherwise re-allocate every frame; see update)
    ph.listeners.push(ph.liveLength.newListener([p](float&) { p->liveResizeAt = ofGetElapsedTimef() + 0.3f; }));
    ph.listeners.push(ph.freeze.newListener([p](bool& v) {
        for(auto& [srv, l] : p->liveSC) if(l.rec) l.rec->set("freeze", v ? 1.0f : 0.0f);
    }));
    ph.listeners.push(ph.feedback.newListener([p](float& v) {
        for(auto& [srv, l] : p->liveSC) if(l.rec) l.rec->set("fbamt", std::max(0.0f, v));
    }));
    ph.listeners.push(ph.fbTone.newListener([p](float& v) {
        for(auto& [srv, l] : p->liveSC) if(l.rec) l.rec->set("fbtone", v);
    }));
    ph.listeners.push(ph.autoTrigBeatDiv.newListener([this, p](vector<float>&) { sendDiv(*p); }));
    auto sendTrigPhase = [this, p]() {
        const auto phases = trigPhaseSend(*p, phVoices(*p));
        for(auto& [srv, s] : p->synths) if(s) s->set("trigphase", phases);
    };
    ph.listeners.push(ph.trigPhase.newListener([sendTrigPhase](vector<float>&) { sendTrigPhase(); }));
    ph.listeners.push(ph.phaseOff.newListener([sendTrigPhase](float&) { sendTrigPhase(); }));
    // Interval unit: the values are converted (same time, new unit); a
    // preset's values already arrive in its unit
    ph.listeners.push(ph.intervalUnit.newListener([this, p](int& m) {
        const int to = std::max(0, std::min(3, m)), from = p->intervalUnitCur;
        if(to == from) return;
        p->intervalUnitCur = to;
        setIntervalRange(*p);
        if(loadingPreset) return;
        vector<float> v = p->autoTrigBeatDiv.get();
        for(auto& x : v) {
            x = (float)intervalSecToUnit(*p, to, intervalUnitToSec(*p, from, x));
            if(to == 3) x = std::max(0.0f, std::min(96.0f, x));   // a pitch outside 0..96 is no use
        }
        p->autoTrigBeatDiv.set(v);   // -> sendDiv
    }));
    ph.listeners.push(ph.monoTrig.newListener([this, p](bool& on) {
        for(auto& [srv, s] : p->synths) if(s) s->set("monotrig", on ? 1.0f : 0.0f);
        refreshPlayheadSynths(*p);   // GrainBoxPolyV(S)M_K_N
    }));
    // Grainless: Glide / Jump variant, glide or crossfade time
    ph.listeners.push(ph.delayJump.newListener([this, p](bool&) { refreshPlayheadSynths(*p); }));
    ph.listeners.push(ph.overlap.newListener([p](float& v) {
        for(auto& [srv, s] : p->synths) if(s) s->set("overlap", std::max(0.01f, v));
    }));
    ph.listeners.push(ph.grainTail.newListener([p](float& v) {
        for(auto& [srv, s] : p->synths) if(s) s->set("graintail", v * 0.001f);
    }));
    ph.listeners.push(ph.stereoWidth.newListener([p](float& v) {
        for(auto& [srv, s] : p->synths) if(s) s->set("width", std::max(0.0f, std::min(1.0f, v)));
    }));
    ph.listeners.push(ph.delayGlide.newListener([p](float& v) {
        for(auto& [srv, s] : p->synths) if(s) s->set("delayglide", std::max(0.0f, v) * 0.001f);
    }));
    // Grainless (Live): delay-line voices; Position loses the grain gap
    ph.listeners.push(ph.grainless.newListener([this, p](bool&) {
        refreshPlayheadSynths(*p);
        timeDirty = true;
        sendOffsetParams(*p);
    }));
    // Live Length unit: same length, other unit (seconds 1..30 / beats 1..64)
    ph.listeners.push(ph.liveLenBeats.newListener([this, p](bool& b) {
        const float bpm = std::max(1.0f, effectiveBpm());
        const float v = ph0LiveConv(p->liveLength.get(), b, bpm);
        p->liveLength.setMin(1.0f);
        p->liveLength.setMax(b ? 64.0f : 30.0f);
        if(!loadingPreset) p->liveLength.set(std::max(1.0f, std::min(b ? 64.0f : 30.0f, v)));
        p->liveResizeAt = ofGetElapsedTimef() + 0.3f;
    }));
    ph.listeners.push(ph.maxGrains.newListener([p](int& v) {
        for(auto& [srv, s] : p->synths) if(s) s->set("maxoverlap", (float)std::max(0, v));
    }));
    // posjit / durjit: time amounts in ms / Beats
    ph.listeners.push(ph.posJit.newListener([this, p](vector<float>& v) {
        const auto ev = posAmtSend(*p, v, phVoices(*p));
        for(auto& [srv, s] : p->synths) if(s) s->set("posjit", ev);
    }));
    vfListener("pitchjit",         ph.pitchJit);
    ph.listeners.push(ph.durJit.newListener([this, p](vector<float>& v) {
        const auto ev = durAmtSend(*p, v, phVoices(*p));
        for(auto& [srv, s] : p->synths) if(s) s->set("durjit", ev);
    }));
    vfListener("ampjit",           ph.ampJit);
    vfListener("panazjit",         ph.panAzJit);
    vfListener("levels",           ph.levels);
    // Modulation: the gate, the placement (PanAz per playhead)
    // The gate: straight onto the playheads' gate block (a scheduled one
    // inside its timetag)
    ph.listeners.push(ph.gate.newListener([this, p](vector<float>& v) {
        if(scScheduling::isBackendSendSuppressed()) return;
        for(auto& q : playheads)   // GrainFxBox: engine 1's gate leads the others
            if(q.get() == p || (fxMode && p->index == 0))
                for(auto& [srv, s] : q->synths) if(s) sendGates(*q, srv, true);
    }));
    for(auto* q : {&ph.ampA, &ph.ampD, &ph.ampS, &ph.ampR, &ph.ampCA, &ph.ampCD, &ph.ampCR})
        ph.listeners.push(q->newListener([p](float&) { p->modDirty = true; }));
    ph.listeners.push(ph.drone.newListener([this, p](bool&) { snaps.morph.edited(p->drone); p->modDirty = true; }));
    auto toPan = [this, p]() {
        const auto ev = panSend(*p, phVoices(*p));
        for(auto& [srv, s] : p->synths) if(s) s->set("panaz", ev);
    };
    ph.listeners.push(ph.placement.newListener([this, p, toPan](int&) {
        snaps.morph.edited(p->placement);
        toPan();
        syncLiveChannels(*p);       // Source records every input channel
        refreshPlayheadSynths(*p);  // Source: the 1:1 voices
        for(auto& [srv, s] : p->synths) if(s) setPositionModArgs(*p, s, srv);
    }));
    auto positionModChanged=[this,p](){for(auto& [srv,s]:p->synths)if(s)setPositionModArgs(*p,s,srv);};
    ph.listeners.push(ph.positionModSpan.newListener([positionModChanged](float&){positionModChanged();}));
    ph.listeners.push(ph.positionModUnit.newListener([positionModChanged](int&){positionModChanged();}));
    ph.listeners.push(ph.freezeOnGate.newListener([positionModChanged](bool&){positionModChanged();}));
    ph.listeners.push(ph.followScanPitch.newListener([positionModChanged](bool&){positionModChanged();}));
    ph.listeners.push(ph.spreadWidth.newListener([toPan](float&) { toPan(); }));

    // Manual trigger → per-voice counters (see triggerCountsFor)
    ph.listeners.push(ph.trigger.newListener([this, p](vector<int>&) {
        auto counts = triggerCountsFor(*p);
        for(auto& [srv, s] : p->synths) if(s) s->set("trigger", counts);
    }));

    // SyncGate pulse → counter (rising edge in SC resets the free-running
    // LFO / beat phasors). Ignored by the synths in Sync To Transport mode.
    ph.listeners.push(ph.syncGate.newListener([this, p](int& v) {
        if(v == 1) {
            p->syncGateCount++;
            for(auto& [srv, s] : p->synths) if(s) s->set("syncgate", p->syncGateCount);
            p->syncGateReset = true;
        }
    }));
}

void scGrainBoxPoly::allocEnvBuffers(Playhead& ph) {
    for(auto* sm : allServers) {
        if(!sm || !sm->getServer()) continue;
        ensureEnvBuffer(ph, sm->getServer());
    }
}

// Silent-playhead fix: /b_alloc is asynchronous in scsynth (the buffer is
// installed, zeroed, later) while /b_setn is synchronous, so a /b_setn sent
// shortly after the /b_alloc could be applied to a buffer that does not exist
// yet and be lost: the envelope stayed all zeros and GrainBuf's grains were
// silent (a newly added playhead; any env buffer allocated inside the
// b_latency window). Now the data is the /b_alloc completion message, run by
// scsynth right after the allocation. Later edits of an existing buffer still
// use a plain /b_setn (uploadEnvBuffers); one extra upload shortly after the
// allocation covers edits made while it was pending.
void scGrainBoxPoly::ensureEnvBuffer(Playhead& ph, ofxSCServer* srv) {
    if(!srv) return;
    auto it = ph.envBufs.find(srv);
    if(it != ph.envBufs.end() && it->second) {
        if(scLive::buffer(srv, it->second)) return;
        delete it->second;          // stale after a server reboot: not ours to free
        it->second = nullptr;
    }
    if((int)ph.envData.size() != ENV_BUFFER_SIZE) computeEnvData(ph);
    auto* b = new ofxSCBuffer(ENV_BUFFER_SIZE, 1, srv);
    ofxOscMessage m;
    m.setAddress("/b_alloc");
    m.addIntArg(b->index);
    m.addIntArg(ENV_BUFFER_SIZE);
    m.addIntArg(1);
    m.addBlobArg(gbpEncodeBSetn(b->index, ph.envData));
    srv->sendMsg(m);
    ph.envBufs[srv] = b;
    ph.envResendAt = ofGetElapsedTimef() + 0.5f;
}

void scGrainBoxPoly::resendParametersForNRT() {
    // An explicit offline-state resend must include unchanged FX controls.
    // Keep change-only batches for ordinary morph frames.
    fxSent.clear();
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        if((int)ph.envData.size() != ENV_BUFFER_SIZE) computeEnvData(ph);
        for(auto& [srv, b] : ph.envBufs) {
            if(!srv || !b || !srv->isNRTCapturing()) continue;
            // Same buffer number, allocated again with the data as the
            // completion message: lands right after the empty /b_alloc that
            // replayBuffersForNRT() put at time zero.
            ofxOscMessage m;
            m.setAddress("/b_alloc");
            m.addIntArg(b->index);
            m.addIntArg(ENV_BUFFER_SIZE);
            m.addIntArg(1);
            m.addBlobArg(gbpEncodeBSetn(b->index, ph.envData));
            srv->sendMsg(m);
        }
        sendAllParams(ph);
    }
    // FX chain synths are rebuilt with the graph (captured); push their values
    sendFxParamsAll();
    // Live recorders (their buffers are recreated empty at score time zero)
    for(auto& ph : playheads)
        for(auto& [srv, l] : ph->liveSC)
            if(l.rec && srv->isNRTCapturing()) setRecArgs(*ph, l.rec, srv);
}

void scGrainBoxPoly::freePlayheadSC(Playhead& ph) {
    ph.grainListeners.clear();
    {
        std::vector<ofxSCServer*> esrvs;
        for(auto& [srv, v] : ph.voices) esrvs.push_back(srv);
        for(auto& [srv, o] : ph.outSynths) esrvs.push_back(srv);
        for(auto& [srv, b] : ph.ebus) esrvs.push_back(srv);
        for(auto* srv : esrvs) { freeEngineVoices(ph, srv); freeEngineBuses(ph, srv); }
        std::vector<ofxSCServer*> msrvs;
        for(auto& [srv, M] : ph.modSC) msrvs.push_back(srv);
        for(auto* srv : msrvs) freeModResources(ph, srv);
    }
    for(auto& [srv, s] : ph.synths) {
        if(s) { s->free(); delete s; }
    }
    ph.synths.clear();
    for(auto& [srv, b] : ph.envBufs) {
        if(b) { if(scLive::buffer(srv, b)) b->free(); delete b; }
    }
    ph.envBufs.clear();
    std::vector<ofxSCServer*> srvs;
    for(auto& [srv, bufs] : ph.own.bufs) srvs.push_back(srv);
    for(auto* srv : srvs) releaseSampleBuffers(ph.own, srv);
    ph.own.bufs.clear();
    std::vector<ofxSCServer*> lsrvs;
    for(auto& [srv, l] : ph.liveSC) lsrvs.push_back(srv);
    for(auto* srv : lsrvs) freeLiveResources(ph, srv);
}

bool scGrainBoxPoly::addPlayhead() {
    if((int)playheads.size() >= MAX_PLAYHEADS) return false;
    playheads.push_back(std::make_unique<Playhead>());
    Playhead& ph = *playheads.back();
    ph.index = (int)playheads.size() - 1;
    ph.sfx   = " " + ofToString(ph.index + 1);
    createPlayheadParameters(ph);
    // Same region as playhead 1 by default (it is the same sample).
    ph.inPoint.set(ph0().inPoint.get());
    ph.outPoint.set(ph0().outPoint.get());
    if(timeUnitsCur != 0) {
        // the defaults are relative: Duration 0.1 of the region, in this unit
        ph.duration.set(vector<float>{(float)secToUnit(0.1f * durScaleSec(ph))});
        timeDirty = true;   // ranges of the new parameters
    }
    // New playheads share playhead 1's sample and follow N Chan (offset 0).
    computeEnvData(ph);
    allocEnvBuffers(ph);   // data goes with the allocation (see ensureEnvBuffer)
    setupPlayheadListeners(ph);
    if(fxMode) applyFxDefaults(ph);
    initializePublishableEditorParameters();

    // Graph already running: give it a synth on every server playhead 1 plays on.
    for(auto* sm : allServers) {
        if(!sm || !sm->getServer()) continue;
        auto* srv = sm->getServer();
        if(ph0().synths.count(srv) && ph0().synths[srv])
            createPlayheadSynth(ph, srv);
    }
    if(fxMode) setLiveInput(ph, true);   // GrainFxBox: every engine records the input
    return true;
}

bool scGrainBoxPoly::removeLastPlayhead() {
    if(playheads.size() <= 1) return false;
    Playhead& ph = *playheads.back();
    const bool hadLfoOutputs = ph.mod && ph.mod->hasLfoOutputs();

    // Unpublish its parameters (removes them from the node, with their connections).
    std::vector<std::string> keys;
    for(const auto& action : publishableEditorParameters)
        if(action.playhead == ph.index && isEditorParameterPublished(action.key)) keys.push_back(action.key);
    for(const auto& key : keys) unpublishEditorParameterFromNode(key);

    ph.listeners.unsubscribeAll();
    freePlayheadSC(ph);
    const int idx = ph.index;
    grainHighlights.erase(std::remove_if(grainHighlights.begin(), grainHighlights.end(),
                                         [idx](const GrainHighlight& g) { return g.playhead == idx; }),
                          grainHighlights.end());
    // Every policy registered for this engine in createPlayheadParameters:
    // the Playhead is about to be destroyed, and a stale entry would read it
    snaps.morph.erase(ph.envShape);
    snaps.morph.erase(ph.filterType);
    snaps.morph.erase(ph.placement);
    snaps.morph.erase(ph.drone);
    snaps.morph.erase(ph.scaleType);
    playheads.pop_back();
    if(hadLfoOutputs) parameterGroupChanged.notify(this);
    activePlayhead = std::min(activePlayhead, (int)playheads.size() - 1);
    initializePublishableEditorParameters();
    sendMixParams();   // a removed solo no longer silences the others
    return true;
}

void scGrainBoxPoly::setNumPlayheads(int n) {
    n = std::max(1, std::min(MAX_PLAYHEADS, n));
    while((int)playheads.size() < n) { if(!addPlayhead()) break; }
    while((int)playheads.size() > n) { if(!removeLastPlayhead()) break; }
}

// ════════════════════════════════════════════════════════════════════════════
// scNode lifecycle
// ════════════════════════════════════════════════════════════════════════════

// configureSynth: queue every init arg of one playhead's synth (all sets made
// before /s_new become its init args).
void scGrainBoxPoly::configureSynth(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv) {
    if(!s || !srv) return;
    Playhead* p = &ph;

    // Engine buses: the control block the voices read, and the clock
    // (/grainTrig replies come from the voice synths: newVoiceSynth)
    ensureEngineBuses(ph, srv);
    s->set("ctl", ph.ebus[srv].ctl->index);
    s->set("clk", ph.ebus[srv].clk->index);

    // Per-channel sample buffers (bufnum0..bufnum{K-1}) of the playhead's sample
    setBufnums(ph, s, srv);

    // Custom envelope buffer (per playhead)
    if(ph.envBufs.count(srv) && ph.envBufs[srv])
        s->set("envbuf", ph.envBufs[srv]->index);

    // Scalar params
    s->set("dynamicdur",   (int)ph.dynamicDur.get());
    s->set("trigdur",      (int)ph.trigDur.get());
    s->set("autotrig",     (int)ph.autoTrig.get());
    s->set("uniquetrig",   (int)ph.uniqueTrig.get());
    s->set("uniquejit",    (int)ph.uniqueJit.get());
    const bool filtered = synthIsFiltered(s);
    s->set("latchamp",     (int)ph.latchAmp.get());
    setMixArgs(ph, s);
    if(filtered) setFilterArgs(ph, s);
    s->set("bpm",          effectiveBpm());
    // Current counter values: a new synth must not see a change at start.
    s->set("syncgate",     ph.syncGateCount);
    s->set("trigger",      triggerCountsFor(ph));   // phChannels(ph) values
    s->set("inpoint",      inRelOf(ph));
    s->set("outpoint",     outRelOf(ph));

    // Vector params — expanded to the engine's playhead count so a scalar covers every playhead
    const int nv = phVoices(ph);
    s->set("amp",              expandF(ph.amp.get(), nv));
    sendPitchTo(ph, srv, s);
    s->set("duration",         durSend(ph, nv));
    s->set("position",         posSend(ph, nv));
    s->set("posmodscale",positionModScale(ph));
    s->set("panaz",            panSend(ph, nv));
    s->set("reverse",          expandF(ph.reverse.get(), nv));
    setScaleArgs(ph, s);
    setLiveArgs(ph, s);
    s->set("vis",              visOn ? 1.0f : 0.0f);
    s->set("autotrigbeatdiv",  divSend(ph, nv));
    s->set("trigphase",        trigPhaseSend(ph, nv));
    s->set("maxoverlap",       (float)std::max(0, ph.maxGrains.get()));
    s->set("monotrig",         ph.monoTrig.get() ? 1.0f : 0.0f);
    s->set("delayglide",       ph.delayGlide.get() * 0.001f);
    s->set("overlap",          ph.overlap.get());
    s->set("graintail",        ph.grainTail.get() * 0.001f);
    s->set("width",            ph.stereoWidth.get());
    // /grainLoad [nodeID, -1, grains sounding, thinning] from the control synth
    ph.grainListeners[srv] = s->newFeedbackMessage.newListener([p, s](ofxOscMessage& msg) {
        if(msg.getNumArgs() < 4 || msg.getArgAsInt(0) != s->nodeID) return;
        if(msg.getAddress() == "/grainLoad") {
            p->grainLoad = msg.getArgAsFloat(2);
            p->grainThin = msg.getArgAsFloat(3);
        }
    });
    s->set("chance",           withOffset(ph.chance.get(), nv, gChanceP.get()));
    s->set("posjit",           posAmtSend(ph, ph.posJit.get(), nv));
    s->set("pitchjit",         expandF(ph.pitchJit.get(), nv));
    s->set("durjit",           durAmtSend(ph, ph.durJit.get(), nv));
    s->set("ampjit",           expandF(ph.ampJit.get(), nv));
    s->set("panazjit",         expandF(ph.panAzJit.get(), nv));
    s->set("levels",           expandF(ph.levels.get(), phChannels(ph)));   // per speaker

    // the modulation: its header bus, its LFOs' rates and phases
    setCtlModArgs(ph, s, srv);

    setSyncHoldArgs(ph, s);
}

// buildSynth: create the ofxSCSynth objects and queue all init args.
// serverManager calls buildSynth → setOutputBus → createSynth, all within
// the same setBLatency bundle.  By creating the synth objects here (before
// setOutputBus fires), the "out" bus value gets stored as an init arg
// (created=false) and is baked into the /s_new message via createAndRun.
void scGrainBoxPoly::buildSynth(ofxSCServer* srv) {
    if(!srv) return;
    reloadSampleBuffersForServer(mainSample, srv);
    for(auto& phPtr : playheads)
        if(phPtr->index > 0 && phPtr->ownSample) reloadSampleBuffersForServer(phPtr->own, srv);
    bool hasSampleBufs = mainSample.bufs.count(srv) && !mainSample.bufs[srv].empty();
    ofLogVerbose("scGrainBoxPoly") << "buildSynth: sampleBufs=" << hasSampleBufs
        << " samplePath=" << (mainSample.path.empty() ? "<empty>" : mainSample.path)
        << " numSampleCh=" << mainSample.numChannels
        << " playheads=" << playheads.size();

    // If we have a sample path but no buffers loaded yet for this server, load them now
    if(!mainSample.path.empty() && (!mainSample.bufs.count(srv) || mainSample.bufs[srv].empty())) {
        ofLogWarning("scGrainBoxPoly") << "buildSynth: lazy-loading sample INSIDE b_latency window — "
            << "buffer and synth scheduled at same T+200ms (may cause silence)";
        for(int ch = 0; ch < mainSample.numChannels; ch++) {
            auto* buf = new ofxSCBuffer(0, 0, srv);
            // readChannel records path + channel on the buffer, so an NRT capture
            // can replay the load at score time zero (replayBuffersForNRT).
            buf->readChannel(mainSample.path, {ch});
            mainSample.bufs[srv].push_back(buf);
            ofLogNotice("scGrainBoxPoly") << "buildSynth: lazy-load ch=" << ch << " bufIdx=" << buf->index;
        }
    }

    // FX chain: plan (and private buses) before setOutputBus routes the
    // playheads; the FX synths are created in createSynth.
    freeFx(srv);
    planFx(srv);

    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        // Free any stale synth
        if(ph.synths.count(srv) && ph.synths[srv]) {
            ph.synths[srv]->free();
            delete ph.synths[srv];
            ph.synths[srv] = nullptr;
        }
        freeEngineVoices(ph, srv);
        // Ensure env buffer exists (pre-allocated at creation; late servers and
        // rebooted ones get it here — safe inside b_latency, the data is the
        // /b_alloc completion message)
        ensureEnvBuffer(ph, srv);
        if(ph.liveInput) ensureLiveResources(ph, srv);   // bufnum0 + phasebus
        ph.synths[srv] = new ofxSCSynth(defNameFor(ph), srv);
        configureSynth(ph, ph.synths[srv], srv);
        buildEngineObjects(ph, srv);      // voices + output synth (created in createSynth)
    }
}

// The synth of the highest playhead below `belowIndex` that has one on srv:
// the earliest of them in SC's node order (extra playheads sit before
// playhead 1, each before the previous one).
ofxSCSynth* scGrainBoxPoly::earliestSynth(ofxSCServer* srv, int belowIndex) {
    for(int i = std::min(belowIndex, (int)playheads.size()) - 1; i >= 0; i--) {
        auto& m = playheads[i]->synths;
        if(m.count(srv) && m[srv]) return m[srv];
    }
    return nullptr;
}

// createSynth: send /s_new.  All args (including "out") were already queued
// during buildSynth / setOutputBus while created=false.
void scGrainBoxPoly::createSynth(ofxSCServer* srv) {
    if(!srv) return;
    // If buildSynth wasn't called (edge case), fall back to building now
    if(!ph0().synths.count(srv) || !ph0().synths[srv])
        buildSynth(srv);
    if(!ph0().synths[srv]) return;
    ofLogVerbose("scGrainBoxPoly") << "createSynth: synthdefName=" << defNameFor(ph0())
        << " sampleBufs=" << (mainSample.bufs.count(srv) ? (int)mainSample.bufs[srv].size() : 0)
        << " outBus=" << (outputBuses.count(srv) ? outputBuses[srv] : -1)
        << " numCh=" << numChannelsP.get()
        << " playheads=" << playheads.size();
    // Created paused while the node is deactivated, switched Off or unheard
    const bool run = runsOn(srv);
    ph0().synths[srv]->createAndRun(0, 1, run);
    runEngineChain(ph0(), srv, run);
    for(int i = 1; i < (int)playheads.size(); i++) {
        auto& m = playheads[i]->synths;
        if(!m.count(srv) || !m[srv]) continue;
        ofxSCSynth* before = earliestSynth(srv, i);
        if(before) m[srv]->createAndRun(2, before->nodeID, run);   // addBefore
        else       m[srv]->createAndRun(0, 1, run);
        runEngineChain(*playheads[i], srv, run);
    }
    // FX stages right after playhead 1's synth (same bundle)
    createFxSynths(srv);
    // Live recorders right before the earliest grain synth (after the input
    // source, which the graph puts before this node's earliest synth)
    for(auto& ph : playheads) {
        ph->isPaused = false;          // created running; updatePausing re-pauses
        ph->pauseAt  = -1.0f;
        if(ph->liveInput) createLiveRecorder(*ph, srv);
    }
    ofLogNotice("scGrainBoxPoly") << "createSynth AFTER: nodeID=" << ph0().synths[srv]->nodeID;
    // Refresh the envelope data (the buffers already hold it: it is sent with
    // every allocation; this only covers edits made while one was pending).
    for(auto& ph : playheads) ph->envNeedsUpdate = true;
}

// A playhead added while the graph runs: its own synth, right before the
// earliest synth of this node, writing to the same output bus.
void scGrainBoxPoly::createPlayheadSynth(Playhead& ph, ofxSCServer* srv) {
    if(!srv) return;
    if(ph.synths.count(srv) && ph.synths[srv]) return;
    ofxSCSynth* before = earliestSynth(srv, ph.index);
    if(!before) return;
    ensureEnvBuffer(ph, srv);
    ph.synths[srv] = new ofxSCSynth(defNameFor(ph), srv);
    configureSynth(ph, ph.synths[srv], srv);
    buildEngineObjects(ph, srv);
    ph.synths[srv]->set("active", runsOn(srv) ? 1.0f : 0.0f);
    ph.synths[srv]->createAndRun(2, before->nodeID, runsOn(srv));
    runEngineChain(ph, srv, runsOn(srv));
}

// SynthDef variant (channel count, sample channels) or output offset changed:
// bring every playhead's synth up to date.
void scGrainBoxPoly::replaceSynths(ofxSCServer* srv) {
    for(auto& phPtr : playheads) refreshPlayheadSynth(*phPtr, srv);
}

void scGrainBoxPoly::refreshPlayheadSynths(Playhead& ph) {
    for(auto* sm : allServers) {
        if(!sm || !sm->getServer()) continue;
        refreshPlayheadSynth(ph, sm->getServer());
    }
}

// Same variant: only the sample buffers and the output bus are (re)sent.
// Another variant (voices, sample channels): the synth is replaced in place
// (action 4 keeps its position in the graph).
void scGrainBoxPoly::refreshPlayheadSynth(Playhead& ph, ofxSCServer* srv) {
    if(!ph.synths.count(srv) || !ph.synths[srv]) return;
    replaceCtl(ph, srv);                     // capacity changed (no-op otherwise)
    setBufnums(ph, ph.synths[srv], srv);
    const bool run = runsOn(srv) && !ph.isPaused;
    // Voices: another variant (sample channels K, speakers N) -> replaced in
    // place (action 4 keeps the position in the graph)
    const std::string vdef = voiceDefFor(ph);
    auto& vs = ph.voices[srv];
    for(int i = 0; i < (int)vs.size(); i++) {
        if(!vs[i] || vs[i]->getName() == vdef) continue;
        const int oldID = vs[i]->nodeID;
        auto& ls = ph.voiceListeners[srv];
        if(i < (int)ls.size()) ls[i].reset();
        delete vs[i];                          // no /n_free: the replace frees it
        vs[i] = newVoiceSynth(ph, srv, i);
        vs[i]->createAndRun(4, oldID, run);
    }
    // Output synth: another speaker count -> replaced; always the output bus
    auto o = ph.outSynths.find(srv);
    if(o != ph.outSynths.end() && o->second) {
        if(o->second->getName() != outDefFor(ph)) {
            const int oldID = o->second->nodeID;
            delete o->second;
            auto& b = ph.ebus[srv];
            auto* n = new ofxSCSynth(outDefFor(ph), srv);
            n->set("in",  b.mix->index);
            n->set("ctl", b.ctl->index);
            n->set("out", outBusFor(ph, srv));
            n->set("fbbus", fbBusFor(ph, srv));
            n->set("srck", sourceRouted(ph) ? (float)sourceChannels(ph) : 0.0f);
            n->createAndRun(4, oldID, run);
            o->second = n;
        } else {
            o->second->set("out", outBusFor(ph, srv));
            o->second->set("srck", sourceRouted(ph) ? (float)sourceChannels(ph) : 0.0f);
        }
    }
}

void scGrainBoxPoly::setBufnums(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv) {
    if(!s) return;
    const SampleData& sd = sampleOf(ph);
    auto it = sd.bufs.find(srv);
    if(it == sd.bufs.end()) return;
    std::vector<float> all;   // \bufs: every channel (Source placement reads up to 16)
    for(int ch = 0; ch < (int)it->second.size(); ch++) {
        all.push_back(it->second[ch] ? (float)it->second[ch]->index : 0.0f);
        if(ch < MAX_SAMPLE_CHANNELS && it->second[ch]) s->set("bufnum" + ofToString(ch), it->second[ch]->index);
    }
    if(!all.empty()) s->set("bufs", all);
}

void scGrainBoxPoly::free(ofxSCServer* srv) {
    if(!srv) return;
    ofLogVerbose("scGrainBoxPoly") << "free: called. synth="
        << (ph0().synths.count(srv) && ph0().synths[srv] ? ph0().synths[srv]->nodeID : -1)
        << " sampleBufs=" << (mainSample.bufs.count(srv) ? (int)mainSample.bufs[srv].size() : 0);
    for(auto& ph : playheads) {
        freeModResources(*ph, srv);      // the module's groups (made again once the control synth runs)
        if(ph->synths.count(srv) && ph->synths[srv]) {
            ph->synths[srv]->free();
            delete ph->synths[srv];
        }
        ph->synths.erase(srv);
        ph->grainListeners.erase(srv);
        freeEngineVoices(*ph, srv);       // engine buses kept (allocated client-side only)
        freeLiveRecorder(*ph, srv);      // buffer + bus kept (see Live input)
    }
    freeFx(srv);
    // Sample buffers (mainSample / own samples) intentionally NOT freed here —
    // disk-loaded buffers must persist
    // across recomputeGraph cycles so buildSynth can reference them without
    // re-issuing /b_allocReadChannel inside the b_latency window (which would
    // schedule both buffer load and /s_new at the same T+200ms, reading from an
    // unloaded buffer → silence).  Freed in loadSampleInto() on sample change,
    // setOwnSample(false), when a playhead is removed and in the destructor.
    //
    // envBufs likewise NOT freed here (cheap; avoids re-allocating in every
    // recompute). The allocation itself is now safe anywhere: its data is the
    // /b_alloc completion message (see ensureEnvBuffer), whereas a separate
    // /b_setn could arrive before the buffer exists → env reads zeros →
    // silent grains.  Env buffer is cheap per-server
    // state; keep it alive across recomputes.  Freed only in destructor (or
    // when its playhead is removed).
    if(privateBuses.count(srv) && privateBuses[srv]) {
        privateBuses[srv]->free();
        delete privateBuses[srv];
        privateBuses.erase(srv);
    }
    outputBuses.erase(srv);
}

void scGrainBoxPoly::setOutputBus(ofxSCServer* srv, int /*idx*/, int bus) {
    if(!srv) return;
    outputBuses[srv] = bus;
    ofLogVerbose("scGrainBoxPoly") << "setOutputBus: bus=" << bus;
    if(drySynths.count(srv) && drySynths[srv]) drySynths[srv]->set("out", bus);
    // synth objects exist (created in buildSynth, not yet /s_new'd) — set "out"
    // so it becomes an init arg baked into the /s_new call in createSynth.
    // All playheads write (Out.ar adds) to the same bus, from their offset on
    // (or to the FX chain's input bus; its last stage writes to `bus`).
    for(auto& ph : playheads)
        if(ph->outSynths.count(srv) && ph->outSynths[srv])
            ph->outSynths[srv]->set("out", outBusFor(*ph, srv));
    auto f = fx.find(srv);
    if(f != fx.end() && !f->second.plan.empty()) {
        const int last = f->second.plan.back();
        if(f->second.synths[last]) f->second.synths[last]->set("out", bus);
    }
}

int scGrainBoxPoly::getOutputBusIndex(ofxSCServer* srv, int idx) {
    int result = outputBuses.count(srv) ? outputBuses.at(srv) : -1;
    ofLogVerbose("scGrainBoxPoly") << "getOutputBusIndex: idx=" << idx << " return=" << result;
    return result;
}

void scGrainBoxPoly::moveSynthBefore(ofxSCServer* srv, int nodeID) {
    if(!ph0().synths.count(srv) || !ph0().synths[srv]) {
        ofLogWarning("scGrainBoxPoly") << "moveSynthBefore: no synth for server, skipping";
        return;
    }
    ofLogVerbose("scGrainBoxPoly") << "moveSynthBefore: myNodeID=" << ph0().synths[srv]->nodeID
        << " beforeNodeID=" << nodeID
        << " outBus=" << (outputBuses.count(srv) ? outputBuses[srv] : -1);
    // Resend all params then move — mirrors scFM7Drone/scRhythmBox pattern.
    // Do NOT rebuild the synth here; just refresh state and reposition.
    // Order: the FX stages (last one before nodeID), playhead 1 before the
    // first stage, each extra playhead before the previous.
    int target = nodeID;
    if(fx.count(srv)) {
        FxState& st = fx[srv];
        for(int i = (int)st.plan.size() - 1; i >= 0; i--) {
            ofxSCSynth* s = st.synths[st.plan[i]];
            if(!s) continue;
            sendFxParams(st.plan[i], s);
            s->set("in",  st.buses[i]->index);
            s->set("out", fxOutBus(srv, i));
            s->moveBefore(target);
            target = s->nodeID;
        }
    }
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        sendAllParams(ph);
        if(!ph.synths.count(srv) || !ph.synths[srv]) continue;
        // the engine's chain: control -> voices -> output (moved last to first)
        if(ph.outSynths.count(srv) && ph.outSynths[srv]) {
            if(outputBuses.count(srv)) ph.outSynths[srv]->set("out", outBusFor(ph, srv));
            ph.outSynths[srv]->moveBefore(target);
            target = ph.outSynths[srv]->nodeID;
        }
        auto& vs = ph.voices[srv];
        for(auto it = vs.rbegin(); it != vs.rend(); ++it)
            if(*it) { (*it)->moveBefore(target); target = (*it)->nodeID; }
        ph.synths[srv]->moveBefore(target);
        target = ph.synths[srv]->nodeID;
        // the modulation's groups (sources, routes) right before it
        auto mit = ph.modSC.find(srv);
        if(mit != ph.modSC.end() && mit->second.src && mit->second.route) {
            mit->second.route->moveBefore(target);
            mit->second.src->moveBefore(mit->second.route->nodeID);
            target = mit->second.src->nodeID;
        }
    }
    // Live recorders before every grain synth, keeping their order (the
    // front of recOrder ends up earliest)
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        if(ph.liveInput && ph.liveSC.count(srv) && ph.liveSC[srv].rec) setRecArgs(ph, ph.liveSC[srv].rec, srv);
    }
    if(recOrder.count(srv)) {
        auto& order = recOrder[srv];
        for(auto it = order.rbegin(); it != order.rend(); ++it) {
            (*it)->moveBefore(target);
            target = (*it)->nodeID;
        }
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Live input
// ════════════════════════════════════════════════════════════════════════════
//
// A Live playhead reads a mono rolling buffer (liveLength s) that its
// GrainBoxRec synth records from the node's "In" port (first channel), and
// whose write position is on a 1-channel audio bus. Buffer and bus are kept
// across graph recomputes (like the envelope buffers: re-allocating inside
// the b_latency window would drop the recording); the recorder synth follows
// the graph. NRT: the buffer has no file, so the capture recreates it empty
// at time zero (replayBuffersForNRT) and the recorder is part of the score.

void scGrainBoxPoly::setInputBus(ofxSCServer* srv, scNode* node, int bus) {
    if(!srv) return;
    // a Gate / Pitch cable (told apart by its source's bus), else the audio input
    bool param = false;
    for(auto& ph : playheads){
        if(ph->gateIn.take(srv, node, bus)){ param = true; for(auto& q : playheads) sendGates(*q, srv); }
        if(ph->pitchIn.take(srv, node, bus)){ param = true; if(ph->synths.count(srv) && ph->synths[srv]) sendPitchTo(*ph, srv, ph->synths[srv]); }
    }
    if(param) return;
    inputBuses[srv] = bus;
    setDryArgs(srv);
    for(auto& ph : playheads) {
        auto it = ph->liveSC.find(srv);
        if(it != ph->liveSC.end() && it->second.rec) it->second.rec->set("in", bus);
    }
}

void scGrainBoxPoly::resetInputBusses(ofxSCServer* srv, int targetBus) {
    for(auto& ph : playheads){
        const bool hadPitch = ph->pitchIn.bus(srv) >= 0;
        ph->gateIn.reset(srv); ph->pitchIn.reset(srv);
        sendGates(*ph, srv);
        if(hadPitch && ph->synths.count(srv) && ph->synths[srv]) sendPitchTo(*ph, srv, ph->synths[srv]);
        ph->modDirty = true;   // the gate values again
    }
    setInputBus(srv, nullptr, targetBus);
}

// ── Gate / Pitch cables ─────────────────────────────────────────────────────
void scGrainBoxPoly::onEditorParameterPublished(const std::string& key) {
    auto it = publishedEditorParameterHandles.find(key);
    if(it == publishedEditorParameterHandles.end()) return;
    for(auto& ph : playheads){
        if(key == ph->gate.getEscapedName()) ph->gateIn.attach(it->second, availableInputs, [this](){ for(auto& o : outputs) o = o; });
        if(key == ph->pitch.getEscapedName()) ph->pitchIn.attach(it->second, availableInputs, [this](){ for(auto& o : outputs) o = o; });
    }
}
void scGrainBoxPoly::onEditorParameterUnpublished(const std::string& key) {
    for(auto& ph : playheads){
        if(key == ph->gate.getEscapedName()){
            ph->gateIn.detach(availableInputs);
            for(auto& [srv, s] : ph->synths) if(s) sendGates(*ph, srv);
        }
        if(key == ph->pitch.getEscapedName()){
            ph->pitchIn.detach(availableInputs);
            for(auto& [srv, s] : ph->synths) if(s) sendPitchTo(*ph, srv, s);
        }
    }
}
void scGrainBoxPoly::sendPitchTo(Playhead& ph, ofxSCServer* srv, ofxSCSynth* s) {
    if(!s) return;
    scSynthControlBatch controls(s,srv);
    auto inEffect = noteInputs.inEffectNow();   // not a scheduled send: the notes as they stand now
    const int nv = phVoices(ph);
    const int pb = ph.pitchIn.bus(srv);
    controls.set("gtrbus", (float)scGlobalPitch::bus(this, srv));
    if(pb >= 0){
        controls.set("pitchoff", -60.0f);                          // MIDI 60: the sample as recorded
        s->mapan("pitch", pb, std::min(nv, 128));
    }else{
        controls.set("pitchoff", ph.pitchMode.get() == 1 ? -60.0f : 0.0f);   // MIDI mode: 60 as recorded
        controls.set("pitch", expandF(ph.pitch.get(), nv));        // (a set also unmaps)
    }
    controls.send();
}
void scGrainBoxPoly::applyPitchModeRange(Playhead& ph) {
    const bool midi = ph.pitchMode.get() == 1;
    const std::vector<float> mn{midi ? 0.0f : -48.0f}, mx{midi ? 127.0f : 48.0f};
    if(ph.pitch.getMin() == mn && ph.pitch.getMax() == mx) return;
    ph.pitch.setMin(mn);
    ph.pitch.setMax(mx);
    std::string name = ph.pitch.getName();
    parameterChangedMinMax.notify(name);
}
void scGrainBoxPoly::switchPitchMode(Playhead& ph, int mode) {
    mode = std::clamp(mode, 0, 1);
    if(mode == ph.pitchMode.get()) return;
    // The same sound in the other units: MIDI = semitones + 60
    auto v = ph.pitch.get();
    for(float& x : v) x = mode == 1 ? std::clamp(x + 60.0f, 0.0f, 127.0f) : std::clamp(x - 60.0f, -48.0f, 48.0f);
    ph.pitchMode.set(mode);
    ph.pitch.set(v);
}
// Display: the ring (buffer order) re-read in age order, 0 = the write head
void scGrainBoxPoly::updateLivePeaks(Playhead& ph) {
    const int bins = WAVEFORM_BINS;
    if(!ph.livePeaksDirty && (int)ph.live.peaks.size() == bins &&
       (int)ph.live.lows.size() == bins) return;
    if((int)ph.liveRing.size()    != bins) ph.liveRing.assign(bins, 0.0f);
    if((int)ph.liveRingMin.size() != bins) ph.liveRingMin.assign(bins, 0.0f);
    if((int)ph.live.peaks.size()  != bins) ph.live.peaks.assign(bins, 0.0f);
    if((int)ph.live.lows.size()   != bins) ph.live.lows.assign(bins, 0.0f);
    const int head = (int)(ph.liveHead * bins);
    for(int b = 0; b < bins; b++) {
        const int r = ((head - b) % bins + bins) % bins;
        ph.live.peaks[b] = ph.liveRing[r];
        ph.live.lows[b]  = ph.liveRingMin[r];
    }
    ph.livePeaksDirty = false;
    ++ph.live.waveformRevision;
}

// ════════════════════════════════════════════════════════════════════════════
// Scale
// ════════════════════════════════════════════════════════════════════════════

// 12-bit masks relative to the root (bit k: root + k semitones allowed)
static int gbpScaleMask(int type, int custom) {
    auto bits = [](std::initializer_list<int> steps) { int m = 0; for(int k : steps) m |= 1 << k; return m; };
    switch(type) {
        case 1:  return 4095;                                  // Chromatic
        case 2:  return bits({0, 2, 4, 5, 7, 9, 11});          // Major
        case 3:  return bits({0, 2, 3, 5, 7, 8, 10});          // Minor
        case 4:  return bits({0, 2, 3, 5, 7, 8, 11});          // Harmonic minor
        case 5:  return bits({0, 2, 3, 5, 7, 9, 10});          // Dorian
        case 6:  return bits({0, 2, 4, 7, 9});                 // Pentatonic major
        case 7:  return bits({0, 3, 5, 7, 10});                // Pentatonic minor
        case 8:  return bits({0, 2, 4, 6, 8, 10});             // Whole tone
        case 9:  return bits({0});                             // Octaves
        case 10: return bits({0, 7});                          // Fifths + octaves
        case 11: return custom & 4095;             // Custom
        default: return 4095;
    }
}

int scGrainBoxPoly::scaleMaskFor(const Playhead& ph) const { return gbpScaleMask(ph.scaleType.get(), ph.scaleMask.get()); }

std::vector<float> scGrainBoxPoly::scaleMorphData(const Playhead& ph, const ofJson& saved) const {
    auto read = [&](const ofParameter<int>& p){
        const auto key = p.getEscapedName();
        const auto pin = publishedEditorParameterHandles.find(key);
        if(pin != publishedEditorParameterHandles.end() && pin->second->hasInConnection()) return p.get();
        const auto values = saved.contains(key) ? scModulationMorph::numbers(saved[key]) : std::vector<float>{};
        return values.empty() ? p.get() : int(values[0]);
    };
    const int type = read(ph.scaleType), root = std::clamp(read(ph.scaleRoot), 0, 11), mask = gbpScaleMask(type, read(ph.scaleMask));
    const bool on = type > 0 && mask != 0;
    std::vector<float> result(25, 0.f); result[0] = on ? 1.f : 0.f;
    if(!on) return result;
    // Resolve all roots into the same C-relative bins before interpolation.
    // Keep the activation separate so Off retains fractional, unsnapped pitch.
    for(int j = 0; j < 24; ++j){
        const int note = (j+1)/2;
        for(int off : {0,-1,1,-2,2,-3,3,-4,4,-5,5,-6,6}){
            const int candidate = note+off;
            if((mask >> (((candidate-root)%12+12)%12)) & 1){ result[j+1] = float(candidate); break; }
        }
    }
    return result;
}

// The synth snaps with ONE lookup per voice: x = (pitch - root) wrapped to
// 0..12, bin j = floor(2x) (half-semitone bins). Within a bin round(x) is
// constant (n0 = (j + 1) / 2, .5 rounding up), and the nearest allowed note
// is the first allowed of n0, n0 - 1, n0 + 1, ... n0 +- 6 (ties go down):
// table[j] = that note, relative to the octave start (may be -6..18).
void scGrainBoxPoly::setScaleArgs(Playhead& ph, ofxSCSynth* s) {
    if(!s) return;
    if(snaps.morph.hasEffective(ph.scaleType)){
        const auto values = snaps.morph.resolvedValue(ph.scaleType);
        if(values.is_array() && values.size() == 25){
            const float active = std::clamp(values[0].get<float>(),0.f,1.f);
            std::vector<float> table(24, 0.f);
            if(active > 0) for(int j=0;j<24;++j) table[j] = values[j+1].get<float>() / active;
            s->set("scaleon",active); s->set("scaleroot",0.f); s->set("scaletable",table);
            return;
        }
    }
    const int mask = scaleMaskFor(ph);
    static const int offs[13] = {0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6, 6};
    std::vector<float> table(24);
    for(int j = 0; j < 24; j++) {
        const int n0 = (j + 1) / 2;
        int note = n0;
        for(int off : offs) {
            const int cand = n0 + off;
            if((mask >> (((cand % 12) + 12) % 12)) & 1) { note = cand; break; }
        }
        table[j] = (float)note;
    }
    // an empty custom mask would allow nothing: leave the pitch alone then
    const bool on = ph.scaleType.get() > 0 && mask != 0;
    s->set("scaleon",    on ? 1.0f : 0.0f);
    s->set("scaleroot",  (float)std::max(0, std::min(11, ph.scaleRoot.get())));
    s->set("scaletable", table);
}

// ════════════════════════════════════════════════════════════════════════════
// CPU: pausing muted playheads, /grainTrig only while the window is shown
// ════════════════════════════════════════════════════════════════════════════

void scGrainBoxPoly::sendVis() {
    const float v = visOn ? 1.0f : 0.0f;
    for(auto& ph : playheads) {
        for(auto& [srv, s] : ph->synths) if(s) s->set("vis", v);
        for(auto& [srv, l] : ph->liveSC) if(l.rec) l.rec->set("vis", v);
    }
}

// A muted (or solo-excluded) playhead's synth is paused (n_run 0) once its
// 20 ms fade (phgain lag) is over, ~70 ms after the mute; unmuting resumes it
// at once. Every n_run is a plain timed message, so an NRT capture records
// the same pauses. Never touches a deactivated node (deactivate pauses all).
void scGrainBoxPoly::updatePausing() {
    if(!getActive()) return;
    const float now = ofGetElapsedTimef();
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        const bool silent = phGainFor(ph) <= 0.0f;
        if(silent) {
            if(ph.isPaused) continue;
            if(ph.pauseAt < 0.0f) { ph.pauseAt = now + 0.07f; continue; }
            if(now < ph.pauseAt) continue;
            forEngineSynth(ph, [](ofxSCSynth* s) { s->run(false); });
            ph.isPaused = true;
        } else {
            ph.pauseAt = -1.0f;
            if(!ph.isPaused) continue;
            ph.isPaused = false;
            // only where the node itself runs (switched On, heard)
            for(auto& [srv, s] : ph.synths) if(s) s->run(runsOn(srv));
            for(auto& [srv, vs] : ph.voices) { const bool run = runsOn(srv); for(auto* v : vs) if(v) v->run(run); }
            for(auto& [srv, o] : ph.outSynths) if(o) o->run(runsOn(srv));
        }
    }
}

int scGrainBoxPoly::getLastSynthID(ofxSCServer* srv) {
    // The earliest of this node's synths in SC's order (see moveSynthBefore):
    // a live recorder if there is one, else the highest playhead's synth.
    if(ofxSCSynth* r = earliestRecorder(srv)) return r->nodeID;
    ofxSCSynth* s = earliestSynth(srv, (int)playheads.size());
    return s ? s->nodeID : -1;
}

// Recorders are chained before the earliest grain synth, each before the
// previous one: the earliest is the one of the highest live playhead.
ofxSCSynth* scGrainBoxPoly::earliestRecorder(ofxSCServer* srv) {
    auto it = recOrder.find(srv);
    return (it != recOrder.end() && !it->second.empty()) ? it->second.front() : nullptr;
}

// Every top-level synth of the node on `only` (nullptr: on every server):
// running only while the node is activated, switched On and heard
// (scNode::runsOn), and its playhead is not paused by a mute.
void scGrainBoxPoly::applyRunState(ofxSCServer* only) {
    auto wanted = [only](ofxSCServer* srv) { return !only || srv == only; };
    for(auto& ph : playheads) {
        for(auto& [srv, s] : ph->synths) if(s && wanted(srv)) {
            const bool on = runsOn(srv);
            s->set("active", on ? 1.0f : 0.0f);
            s->run(on && !ph->isPaused);
        }
        for(auto& [srv, vs] : ph->voices) if(wanted(srv)) {
            const bool run = runsOn(srv) && !ph->isPaused;
            for(auto* v : vs) if(v) v->run(run);
        }
        for(auto& [srv, o] : ph->outSynths) if(o && wanted(srv)) o->run(runsOn(srv) && !ph->isPaused);
        for(auto& [srv, l] : ph->liveSC) if(l.rec && wanted(srv)) l.rec->run(runsOn(srv));
        // the modulation's groups: its gates, envelopes, LFOs and routes
        for(auto& [srv, M] : ph->modSC) if(wanted(srv)) {
            const bool on = runsOn(srv);
            if(M.src) M.src->run(on);
            if(M.route) M.route->run(on);
        }
    }
    for(auto& [srv, st] : fx) if(wanted(srv)) {
        const bool on = runsOn(srv);
        for(int stage : st.plan) if(st.synths[stage]) st.synths[stage]->run(on);
    }
    for(auto& [srv, d] : drySynths) if(d && wanted(srv)) d->run(runsOn(srv));
}

void scGrainBoxPoly::activate() {
    for(auto& ph : playheads) {
        ph->isPaused = false;   // updatePausing re-pauses muted playheads
        ph->pauseAt  = -1.0f;
    }
    applyRunState(nullptr);
}

void scGrainBoxPoly::deactivate() {
    applyRunState(nullptr);
}

// The On switch and Mixer Pro "Mute Pauses Sources" (scNode.h)
void scGrainBoxPoly::applyGraphSuspended(ofxSCServer* srv, bool suspended) {
    setGraphSuspendedFlag(srv, suspended);
    applyRunState(srv);
}

// A published LFO output is read back from the server: keep running
bool scGrainBoxPoly::keepsGraphAlive() const {
    for(const auto& ph : playheads) if(ph && ph->mod && ph->mod->hasLfoOutputs()) return true;
    return false;
}

// ════════════════════════════════════════════════════════════════════════════
// Global mixing (transpose / volume / speed / mute / solo) and filter args
// ════════════════════════════════════════════════════════════════════════════

// Every GrainBox_K_N synth has the output filter (\filteron 0 = bypassed), so
// every synth takes the filter and Cut-LFO controls.
bool scGrainBoxPoly::synthIsFiltered(ofxSCSynth* s) {
    return s != nullptr;
}

// 0 when muted, or when some other playhead is soloed and this one is not
float scGrainBoxPoly::phGainFor(const Playhead& ph) const {
    bool anySolo = false;
    for(const auto& p : playheads) anySolo = anySolo || p->solo.get();
    if(anySolo) return ph.solo.get() ? 1.0f : 0.0f;
    return ph.mute.get() ? 0.0f : 1.0f;
}

void scGrainBoxPoly::setMixArgs(Playhead& ph, ofxSCSynth* s) {
    if(!s) return;
    s->set("transpose", transposeP.get());
    s->set("mastervol", volumeP.get() * wetGain());
    s->set("speed",     speedP.get());
    s->set("phgain",    phGainFor(ph) * std::max(0.0f, ph.sampleGain.get()));
}

void scGrainBoxPoly::setFilterArgs(Playhead& ph, ofxSCSynth* s) {
    if(!s) return;
    // Filter parameter: 0 Off, 1 LPF2, 2 BPF, 3 Notch, 4 HPF2. Off keeps the
    // last type so the 20 ms fade-out still filters with it.
    const auto effective=scMorphPolicies::neutralMode(snaps.morph.weights(ph.filterType));
    s->set("filteron",effective.second);
    if(effective.first>0)s->set("filtertype",std::clamp(effective.first-1,0,4));
    s->set("cutoff",     ph.cutoff.get());
    s->set("filterq",    ph.filterQ.get());
}

// Effect On Gate: the dry at unity while the gate is down; while it is up
// the dry synth ducks it to Dry/Wet's dry level (\dryup) and the engines
// (through their Amp Envelope) play at its wet level
float scGrainBoxPoly::dryGain() const {
    if(!fxMode) return 0.0f;
    if(wetGated()) return 1.0f;
    return std::cos(std::max(0.0f, std::min(1.0f, dryWetP.get())) * (float)HALF_PI);
}
float scGrainBoxPoly::wetGain() const {
    if(!fxMode) return 1.0f;
    return std::sin(std::max(0.0f, std::min(1.0f, dryWetP.get())) * (float)HALF_PI);
}

// The dry synth's input, level and Wet Mode (engine 1's gate bus: the gate it ducks on)
void scGrainBoxPoly::setDryArgs(ofxSCServer* srv) {
    auto it = drySynths.find(srv);
    if(it == drySynths.end() || !it->second) return;
    auto in = inputBuses.find(srv);
    it->second->set("in",  in != inputBuses.end() ? in->second : 0);
    it->second->set("dry", in != inputBuses.end() ? dryGain() : 0.0f);
    it->second->set("gated", wetGated() ? 1.0f : 0.0f);
    it->second->set("dryup", std::cos(std::max(0.0f, std::min(1.0f, dryWetP.get())) * (float)HALF_PI));
    auto m = ph0().modSC.find(srv);
    it->second->set("gatebus", m != ph0().modSC.end() && m->second.gateBus ? (float)m->second.gateBus->index : -1.0f);
}

// Dry: the node's input -> its output, right after engine 1's chain (so after
// whatever feeds the input). Not paused with engine 1 (mute / solo).
void scGrainBoxPoly::createDry(ofxSCServer* srv) {
    freeDry(srv);
    if(!srv) return;
    ofxSCSynth* after = engineLast(ph0(), srv);
    if(!after) return;
    const int N = std::max(1, std::min(MAX_CHANNELS, numChannelsP.get()));
    auto* d = new ofxSCSynth("GrainBoxPolyDry_" + ofToString(N), srv);
    drySynths[srv] = d;
    setDryArgs(srv);
    auto out = outputBuses.find(srv);
    d->set("out", out != outputBuses.end() ? out->second : 0);
    d->createAndRun(3, after->nodeID, runsOn(srv));
}

void scGrainBoxPoly::freeDry(ofxSCServer* srv) {
    auto it = drySynths.find(srv);
    if(it == drySynths.end()) return;
    if(it->second) { it->second->free(); delete it->second; }
    drySynths.erase(it);
}

void scGrainBoxPoly::sendMixParams() {
    for(auto& ph : playheads)
        for(auto& [srv, s] : ph->synths) setMixArgs(*ph, s);
}

// ════════════════════════════════════════════════════════════════════════════
// Global FX chain: PolyComb's stages (Defaults/MixerPro + PCBlur)
// ════════════════════════════════════════════════════════════════════════════
//
// mixerProComp -> mixerProEQ -> PCBlur -> mixerProEcho -> mixerProRvb, the
// Box family's SynthDefs (PolyComb's). Each effect folder is required before creating
// its stage.

namespace {
// Folder that holds "<name>1.scsyndef" under Supercollider/Synthdefs ("" if none).
std::string gbpFindSynthdefFolder(const std::string& name) {
    static std::map<std::string, std::string> cache;
    auto it = cache.find(name);
    if(it != cache.end()) return it->second;
    std::string found;
    try {
        const std::filesystem::path root = ofToDataPath(SYNTHDEF_DIRECTORY, true);
        if(std::filesystem::exists(root)) {
            const std::string file = name + "1.scsyndef";
            for(auto& e : std::filesystem::recursive_directory_iterator(
                    root, std::filesystem::directory_options::skip_permission_denied)) {
                if(e.is_regular_file() && e.path().filename().string() == file) {
                    found = e.path().parent_path().string();
                    break;
                }
            }
        }
    } catch(const std::exception& e) {
        ofLogWarning("scGrainBoxPoly") << "FX SynthDef search: " << e.what();
    }
    if(found.empty()) ofLogWarning("scGrainBoxPoly") << "FX: no folder with " << name << "1.scsyndef under " << SYNTHDEF_DIRECTORY;
    cache[name] = found;
    return found;
}
const char* kFxDefBase[5] = {"mixerProComp", "mixerProEQ", "PCBlur", "mixerProEcho", "mixerProRvb"};

} // namespace

std::string scGrainBoxPoly::fxDefName(int stage) const {
    const int n = std::max(1, std::min(MAX_CHANNELS, numChannelsP.get()));
    return std::string(kFxDefBase[std::max(0, std::min(FX_COUNT - 1, stage))]) + ofToString(n);
}

// Loaded: serverManager loads the folders registered by requireFxSynthdefs()
// with every other SynthDef (boot, before its initialization /sync; NRT
// capture start, at score time 0) and, when registered on a running server,
// right away followed by a /sync; a stage waits only until scsynth answers it
// (areRequiredSynthdefsLoading) — no timer.
bool scGrainBoxPoly::fxStageReady(int /*stage*/, ofxSCServer* srv) const {
    if(!srv) return false;
    if(srv->isNRTCapturing()) return true;   // the score has the loads at time 0
    for(auto* sm : allServers)
        if(sm && sm->getServer() == srv) return !sm->areRequiredSynthdefsLoading();
    return true;
}

// mixerProComp / EQ / Echo, PCBlur and mixerProRvb:
// ask every serverManager to load their folders (idempotent).
void scGrainBoxPoly::requireFxSynthdefs() {
    // GrainBoxPoly's own folder (CompiledSynthdefs/GrainBoxPoly), wherever it
    // was copied under Supercollider/Synthdefs
    {
        const std::string own = gbpFindSynthdefFolder("GrainBoxPolyOut_");
        if(!own.empty()) for(auto* sm : allServers) if(sm) sm->requireSynthdefFolder(own);
    }
    for(int st = 0; st < FX_COUNT; st++) {
        const std::string folder = gbpFindSynthdefFolder(kFxDefBase[st]);
        if(folder.empty()) continue;
        for(auto* sm : allServers) if(sm) sm->requireSynthdefFolder(folder);
    }
}

std::vector<int> scGrainBoxPoly::computeFxPlan(ofxSCServer* srv) const {
    std::vector<int> plan;
    for(int st = 0; st < FX_COUNT; st++)
        if(snaps.morph.activation(fxOnP[st]) > 0 && fxStageReady(st, srv)) plan.push_back(st);
    return plan;
}

// Plan + private buses (MAX_CHANNELS wide, so N Chan changes need no new bus)
void scGrainBoxPoly::planFx(ofxSCServer* srv) {
    FxState& st = fx[srv];
    st.plan = computeFxPlan(srv);
    st.channels = numChannelsP.get();
    fxPending = false;
    for(int s = 0; s < FX_COUNT; s++) if(snaps.morph.activation(fxOnP[s]) > 0 && !fxStageReady(s, srv)) fxPending = true;
    // stale buses (server reboot): not ours any more
    for(auto*& b : st.buses) if(b && !scLive::bus(srv, b)) { delete b; b = nullptr; }
    st.buses.erase(std::remove(st.buses.begin(), st.buses.end(), nullptr), st.buses.end());
    while(st.buses.size() < st.plan.size())
        st.buses.push_back(new ofxSCBus(RATE_AUDIO, MAX_CHANNELS, srv));
    if(st.grBus && !gbpCtlBusIsLive(srv, st.grBus)) { delete st.grBus; st.grBus = nullptr; }
    if(!st.grBus) {
        st.grBus = new ofxSCBus(RATE_CONTROL, 1, srv);
        if(!gbpCtlBusIsLive(srv, st.grBus)) { st.grBus->free(); delete st.grBus; st.grBus = nullptr; }
    }
}

int scGrainBoxPoly::fxOutBus(ofxSCServer* srv, int planPos) const {
    auto f = fx.find(srv);
    if(f != fx.end() && planPos + 1 < (int)f->second.plan.size() && planPos + 1 < (int)f->second.buses.size())
        return f->second.buses[planPos + 1]->index;
    auto it = outputBuses.find(srv);
    return it != outputBuses.end() ? it->second : 0;
}

float scGrainBoxPoly::echoDelaySec() const {
    if(!echoBeatsP.get()) return echoDelayP.get();
    return std::max(0.005f, std::min(4.0f, echoBeatValP.get() * 60.0f / std::max(1.0f, effectiveBpm())));
}

void scGrainBoxPoly::sendFxParams(int stage, ofxSCSynth* s) {
    if(!s) return;
    // Snapshot morphs resend every stage each frame: only changed controls go
    // out, in one message. Node IDs are never reused, so a new synth starts clean.
    ofxSCServer* srv = nullptr;   // the stage's server (its synth doesn't expose it)
    for(auto& [server, st] : fx) for(auto* x : st.synths) if(x == s) srv = server;
    scSynthControlBatch c(s, srv, srv && s->nodeID > 0 ? &fxSent[s->nodeID] : nullptr);
    const int n = std::max(1, std::min(MAX_CHANNELS, numChannelsP.get()));
    auto vec = [n](float v) { return std::vector<float>(n, v); };
    switch(stage) {
        case FX_COMP:
            c.set("threshold", compThresholdP.get()); c.set("ratio", compRatioP.get());
            c.set("knee", compKneeP.get()); c.set("attack", compAttackP.get());
            c.set("release", compReleaseP.get()); c.set("makeup", compMakeupP.get());
            c.set("automakeup", compAutoP.get() ? 1.0f : 0.0f); c.set("rms", compRmsP.get());
            c.set("schpf", compHpfP.get()); c.set("mix", compMixP.get());
            c.set("on", snaps.morph.activation(fxOnP[stage]));
            break;
        case FX_BLUR:
            c.set("time", blurTimeP.get()); c.set("blur", blurAmountP.get());
            c.set("density", blurDensityP.get()); c.set("spread", blurSpreadP.get());
            c.set("hipass", blurLowCutP.get()); c.set("lowpass", blurHighCutP.get());
            c.set("mix", blurMixP.get());
            c.set("on", snaps.morph.activation(fxOnP[stage]));
            break;
        case FX_EQ:
            // mixerProEQ: bNgain dB, bNfreq Hz, shelves bNslope, peaks bNrq = 1/Q;
            // \on crossfades dry / EQ (= the EQ Mix)
            for(int b = 0; b < 5; b++) {
                const std::string k = "b" + ofToString(b + 1);
                c.set(k + "gain", eqGainP[b].get());
                c.set(k + "freq", eqFreqP[b].get());
                // shelves: SC's argument is rs = 1/S (the editor's "slope" is S),
                // kept where the filter stays defined (no NaN at high gain)
                if(scEQEditor::isShelf(b))
                    c.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(eqShapeP[b].get(), eqGainP[b].get()));
                else                       c.set(k + "rq",    1.0f / std::max(0.01f, eqShapeP[b].get()));
            }
            c.set("on", eqMixP.get() * snaps.morph.activation(fxOnP[stage]));
            break;
        case FX_ECHO:
            // mixerProEcho: \on gates the input (the repeats ring out)
            c.set("filterweights", snaps.morph.weights(echoFilterP));
            c.set("delay",      echoDelaySec());
            c.set("feed",       ofClamp(echoFeedP.get(), 0.0f, 0.98f));
            c.set("cutoff",     ofClamp(echoCutoffP.get(), 12.0f, 130.0f));
            c.set("resonance",  ofClamp(echoResonanceP.get(), 0.0f, 0.9f));
            c.set("filtertype", (float)std::max(0, std::min(3, echoFilterP.get())));
            c.set("pingpong",   echoPingPongP.get());
            c.set("mix",        echoMixP.get());
            c.set("on",         snaps.morph.activation(fxOnP[stage]));
            break;
        case FX_REVERB:
            // mixerProRvb (the Boxes' reverb): \on gates the input
            c.set("size",     revSizeP.get());
            c.set("decay",    std::max(0.05f, revDecayP.get()));
            c.set("predelay", ofClamp(revPredelayP.get(), 0.0f, 500.0f));
            c.set("lowpass",  revLowpassP.get());
            c.set("mix",      revMixP.get());
            c.set("position", revPositionP.get());
            c.set("spread",   revSpreadP.get());
            c.set("highdamp", revHiDampP.get());
            c.set("lowdamp",  revLoDampP.get());
            c.set("modfreq",  revModRateP.get());
            c.set("spin",     revSpinP.get());
            c.set("wander",   revWanderP.get());
            c.set("on",       snaps.morph.activation(fxOnP[stage]));
            break;
        default: break;
    }
    c.send();
}

void scGrainBoxPoly::sendFxParamsAll() {
    std::set<int> live;
    for(auto& [srv, st] : fx)
        for(int stage : st.plan) if(st.synths[stage]){ sendFxParams(stage, st.synths[stage]); live.insert(st.synths[stage]->nodeID); }
    for(auto it = fxSent.begin(); it != fxSent.end(); ) it = live.count(it->first) ? std::next(it) : fxSent.erase(it);
}

// Stage i reads bus i and writes bus i+1 (the last one: the output bus); each
// is added right after the previous one, the first right after playhead 1.
void scGrainBoxPoly::createFxSynths(ofxSCServer* srv, bool reuse) {
    if(!ph0().synths.count(srv) || !ph0().synths[srv]) return;
    FxState& st = fx[srv];
    ofxSCSynth* prev = engineLast(ph0(), srv);   // after engine 1's output synth
    if(!prev) return;
    for(int i = 0; i < (int)st.plan.size() && i < (int)st.buses.size(); i++) {
        const int stage = st.plan[i];
        if(st.synths[stage] && !reuse) {
            st.synths[stage]->free(); delete st.synths[stage]; st.synths[stage] = nullptr;
        }
        auto* s = st.synths[stage];
        const bool fresh = !s;
        if(fresh) s = new ofxSCSynth(fxDefName(stage), srv);
        s->set("in",  st.buses[i]->index);
        s->set("out", fxOutBus(srv, i));
        if(stage == FX_COMP) s->set("grBus", st.grBus ? st.grBus->index : -1);
        sendFxParams(stage, s);
        if(fresh) s->createAndRun(3, prev->nodeID, runsOn(srv));   // addAfter
        else s->moveAfter(prev->nodeID);
        st.synths[stage] = s;
        prev = s;
    }
}

void scGrainBoxPoly::freeFxSynths(ofxSCServer* srv) {
    auto f = fx.find(srv);
    if(f == fx.end()) return;
    for(auto*& s : f->second.synths) if(s) { s->free(); delete s; s = nullptr; }
}

void scGrainBoxPoly::freeFx(ofxSCServer* srv) {
    freeFxSynths(srv);
    auto f = fx.find(srv);
    if(f == fx.end()) return;
    for(auto* b : f->second.buses) if(b) { if(scLive::bus(srv, b)) b->free(); delete b; }
    if(f->second.grBus) { if(gbpCtlBusIsLive(srv, f->second.grBus)) f->second.grBus->free(); delete f->second.grBus; }
    fx.erase(f);
}

// Runtime change (On toggles, N Chan, defs now loaded): re-route the playheads
// to the new chain input; stages still in the plan retain their DSP state.
void scGrainBoxPoly::rebuildFx(ofxSCServer* srv) {
    if(!srv) return;
    const bool running = ph0().synths.count(srv) && ph0().synths[srv];
    if(!running) return;                 // planned in buildSynth when the graph is built
    const auto desired = computeFxPlan(srv);
    for(int k=0; k<FX_COUNT; ++k)
        if(snaps.morph.activation(fxOnP[k]) > 0 && !fxStageReady(k, srv)) fxPending = true;
    if(fx.count(srv) && desired == fx[srv].plan && fx[srv].channels == numChannelsP.get()) return;
    const bool sameChannels = fx.count(srv) && fx[srv].channels == numChannelsP.get();
    planFx(srv);                         // reuses the existing buses
    if(!sameChannels) freeFxSynths(srv);
    else for(int k=0; k<FX_COUNT; ++k) {
        auto*& s = fx[srv].synths[k];
        if(s && std::find(desired.begin(), desired.end(), k) == desired.end()) {
            s->free(); delete s; s = nullptr;
        }
    }
    for(auto& ph : playheads)
        if(ph->outSynths.count(srv) && ph->outSynths[srv]) ph->outSynths[srv]->set("out", outBusFor(*ph, srv));
    createFxSynths(srv, true);
    if(fx.count(srv) && fx[srv].plan.empty()) {
        // no stage: release the private buses (playheads write to the output again)
        for(auto* b : fx[srv].buses) if(b) { if(scLive::bus(srv, b)) b->free(); delete b; }
        fx[srv].buses.clear();
    }
}

void scGrainBoxPoly::rebuildFxAll() {
    for(auto* sm : allServers)
        if(sm && sm->getServer()) rebuildFx(sm->getServer());
}

// ════════════════════════════════════════════════════════════════════════════
// Update
// ════════════════════════════════════════════════════════════════════════════

void scGrainBoxPoly::update(ofEventArgs& /*args*/) {
    for(auto& ph:playheads)if(ph->voiceMorphRetireAt>=0 && ofGetElapsedTimef()>=ph->voiceMorphRetireAt){
        ph->voiceMorphRetireAt=-1;
        ph->voiceMorphCapacity=ph->voiceMorphWeights.empty()?0:scVoiceCountMorph::activeCount(ph->voiceMorphWeights);
        for(auto* sm:allServers)if(sm && sm->getServer()){replaceCtl(*ph,sm->getServer());syncVoiceCount(*ph,sm->getServer());}
        sendAllParams(*ph);
        if(scVoiceCountMorph::single(ph->voiceMorphWeights))ph->voiceMorphWeights.clear();
    }
    timeline.update();
    pumpWaveformPeaks(mainSample);
    for(auto& ph : playheads) pumpWaveformPeaks(ph->own);
    {   // the snapshot names, to a published Snapshot / Morph A / B dropdown
        const auto& names = snaps.slotNames();
        for(const auto& key : snaps.slotKeys()) {
            const auto it = publishedEditorParameterHandles.find(key);
            dropdowns.set(key, names, it == publishedEditorParameterHandles.end() ? nullptr : it->second);
        }
    }
    float dt = (float)ofGetLastFrameTime();
    const Playhead* visibleModPlayhead = windowDrawn && !playheads.empty()
        ? playheads[std::clamp(activePlayhead, 0, (int)playheads.size() - 1)].get() : nullptr;

    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        // ── Reset syncGate to 0 one frame after it was pulsed to 1 ──────────
        if(ph.syncGateReset) {
            ph.syncGateReset = false;
            ph.syncGate.set(0);
        }
        // ── Same for the window's Trig button ────────────────────────────────
        if(ph.triggerReset) {
            ph.triggerReset = false;
            ph.trigger.set(vector<int>(phVoices(ph), 0));
        }
        // ── Upload envelope buffer if dirty ──────────────────────────────────
        // (once more shortly after an allocation: an edit sent while the
        // /b_alloc was still pending would have been lost)
        if(ph.envResendAt > 0.0f && ofGetElapsedTimef() >= ph.envResendAt) {
            ph.envResendAt = -1.0f;
            ph.envNeedsUpdate = true;
        }
        if(ph.envNeedsUpdate) {
            uploadEnvBuffers(ph);
            ph.envNeedsUpdate = false;
        }
        if(ph.mod){
            ph.mod->showing = &ph == visibleModPlayhead;
            ph.mod->update();   // the controls its sources move ("Modulate")
        }
        updateModulation(ph);
    }

    if(syncToTransportP.get()) updateTransportSync();

    // ── CPU: /grainTrig (and live peak) replies only while the window is
    //    shown (drawn last frame, not collapsed); pause muted playheads ───
    {
        const bool vis = windowDrawn;
        windowDrawn = false;
        if(vis != visOn) {
            visOn = vis;
            sendVis();
            if(!visOn) grainHighlights.clear();
        }
    }
    updatePausing();
    // the compressor's gain reduction (the Effects tab's meter), while shown
    compGr = 0.0f;
    if(visOn && fxOnP[FX_COMP].get())
        for(auto& [srv, st] : fx) {
            if(!st.grBus || !st.synths[FX_COMP] || !gbpCtlBusIsLive(srv, st.grBus)) continue;
            if(!st.grBus->readValues.empty()) compGr = std::max(0.0f, st.grBus->readValues[0]);
            if(ofGetFrameNum() % 2 == 0) srv->requestControlValues(st.grBus->index, 1);
            break;
        }
    snaps.update();   // bank dialog, another node's library change, a glide
    // A per-playhead vector whose connection was removed: back to one value
    // (its first), so no hidden per-playhead values remain. Checked every few
    // frames: 14 parameter lookups by name per playhead per frame for an
    // event that only matters within a fraction of a second.
    if(ofGetFrameNum() % 6 == 0)
    for(auto& phPtr : playheads)
        for(auto* vp : perPlayheadVectors(*phPtr)) {
            const std::string nm = vp->getName();
            const bool con = hasInputConnection(nm);
            auto it = vecWasConnected.find(nm);
            if(it != vecWasConnected.end() && it->second && !con && vp->get().size() > 1)
                vp->set(vector<float>{vp->get()[0]});
            vecWasConnected[nm] = con;
        }
    // Time units: Beats follow the tempo; lengths changed -> ranges + re-send
    if(std::abs(effectiveBpm() - lastTimeBpm) > 1e-3f) {
        lastTimeBpm = effectiveBpm();
        if(timeUnitsCur == 2) timeDirty = true;
        if(echoBeatsP.get()) sendFxParamsAll();   // Echo delay in beats follows the tempo
        for(auto& ph : playheads) {
            if(ph->positionModUnit.get()==2) for(auto& [srv, s] : ph->synths) if(s) setPositionModArgs(*ph, s, srv);
            sendDiv(*ph);   // Relative / ms interval -> grains per beat
            if(ph->liveInput && ph->liveLenBeats.get())   // Live Length in beats: new buffer
                ph->liveResizeAt = ofGetElapsedTimef() + 0.3f;
        }
    }
    if(timeDirty && !loadingPreset) {
        timeDirty = false;
        updateTimeRanges();
        if(timeUnitsCur != 0) for(auto& ph : playheads) sendOffsetParams(*ph);
        else                  for(auto& ph : playheads) sendDiv(*ph);   // region length
        sampleMsP.set(std::max(0.0f, (outRelOf(ph0()) - inRelOf(ph0())) * mainSample.durationSecs * 1000.0f));
    }
    for(auto& ph : playheads) {
        // Grow only when a stretch-loop window needs it; snapshots never shrink
        // a recording. This also handles a slower tempo or an older 4 s patch.
        if(fxMode && ph->positionModUnit.get()!=0) {
            const float span=ph->positionModUnit.get()==1?ph->positionModSpan.get()*0.001f:ph->positionModUnit.get()==2?ph->positionModSpan.get()*60.0f/std::max(1.0f,effectiveBpm()):0;
            const float required=span+2.0f;
            if(liveLenSec(*ph)+0.01f < required) {
                const float units=ph->liveLenBeats.get()?required*std::max(1.0f,effectiveBpm())/60.0f:required;
                const float length=std::min(ph->liveLength.getMax(),units);
                if(length>ph->liveLength.get()+0.01f) ph->liveLength.set(length);
            }
        }
        if(ph->liveResizeAt > 0.0f && ofGetElapsedTimef() >= ph->liveResizeAt) {
            ph->liveResizeAt = -1.0f;
            if(ph->liveInput) resizeLiveBuffers(*ph);
        }
    }
    if(visOn)
        for(auto& ph : playheads) if(ph->liveInput) updateLivePeaks(*ph);

    // FX stage waiting for its SynthDefs (/d_loadDir + /sync): add it once loaded
    if(fxPending) {
        bool changed = false;
        for(auto& [srv, st] : fx)
            if(computeFxPlan(srv) != st.plan) changed = true;
        if(changed) rebuildFxAll();
    }

    // ── Update grain highlight lifetimes (none arrive while hidden) ─────────
    for(auto it = grainHighlights.begin(); it != grainHighlights.end();) {
        it->lifeTime -= dt;
        if(it->lifeTime <= 0.0f)
            it = grainHighlights.erase(it);
        else
            ++it;
    }

    // Grain highlights are spawned by the /grainTrig OSC callback in configureSynth
    // (SendReply.ar fires at the exact trigger sample in SC — no C++ approximation needed)

    // Limit highlight buffer size to avoid accumulation at very high trigger rates
    while(grainHighlights.size() > 2048)
        grainHighlights.pop_front();
}

// ════════════════════════════════════════════════════════════════════════════
// Draw
// ════════════════════════════════════════════════════════════════════════════

void scGrainBoxPoly::draw(ofEventArgs& /*args*/) {
    if(showWindow.get())
        drawGrainBoxWindow();
    else
        browser.stopPreview();
    for(auto& ph : playheads) ph->keyboardPiano.finishFrame();
}

// ════════════════════════════════════════════════════════════════════════════
// Envelope buffer
// ════════════════════════════════════════════════════════════════════════════

// Values are in 0..1 by construction (clamped), read by GrainBuf with linear
// interpolation across the grain: the envelope never adds gain.
void scGrainBoxPoly::computeEnvData(Playhead& ph) {
    float rawAtk = ph.envAttack.get();   // 0..1
    float rawRel = ph.envRelease.get();  // 0..1
    float tension = ph.envTension.get(); // -1..1
    // Snapshot morphs call this every frame: rebuild only when an input moved
    const bool morphed = snaps.morph.hasEffective(ph.envShape);
    const auto weights = snaps.morph.weights(ph.envShape);
    std::vector<float> key{rawAtk, rawRel, tension, float(ph.envShape.get()), morphed ? 1.0f : 0.0f};
    if(morphed) key.insert(key.end(), weights.begin(), weights.end());
    if((int)ph.envData.size() == ENV_BUFFER_SIZE && key == ph.envKey) return;
    ph.envKey = std::move(key);
    if((int)ph.envData.size() != ENV_BUFFER_SIZE)
        ph.envData.resize(ENV_BUFFER_SIZE, 0.0f);

    // Normalise so attack + release never exceed 1.0
    float total = rawAtk + rawRel;
    float atk = (total > 1.0f) ? rawAtk / total : rawAtk;
    float rel = (total > 1.0f) ? rawRel / total : rawRel;

    // Preset shapes (Custom = the attack / release / tension editor below)
    // The selector stays integer in the editor; evaluate each contributing envelope.
    auto build = [&](int shape) {
    if(shape > 0) {
        const int N = ENV_BUFFER_SIZE;
        const float pi = 3.14159265358979f;
        const float gSigma = 0.15f, gEdge = std::exp(-0.5f * (0.5f / gSigma) * (0.5f / gSigma));
        const float pk = 6.0f, pEdge = std::exp(-pk);
        for(int i = 0; i < N; i++) {
            const float t = (float)i / (float)(N - 1);
            float v = 1.0f;
            switch(shape) {
                case 1: v = 0.5f - 0.5f * std::cos(2.0f * pi * t); break;                        // Hann
                case 2: {                                                                         // Gaussian (0 at the ends)
                    const float z = (t - 0.5f) / gSigma;
                    v = (std::exp(-0.5f * z * z) - gEdge) / (1.0f - gEdge);
                } break;
                case 3: case 4: {                                                                 // Percussive / reversed
                    const float u = (shape == 3) ? t : 1.0f - t;
                    const float a = 0.02f;                                                        // 2 % linear attack
                    v = (u < a) ? u / a : (std::exp(-pk * (u - a) / (1.0f - a)) - pEdge) / (1.0f - pEdge);
                } break;
                case 5: {                                                                         // Trapezoid, 10 % fades
                    const float f = 0.1f;
                    v = std::min(1.0f, std::min(t / f, (1.0f - t) / f));
                } break;
                case 6: {                                                                         // Rectangular, 3-point fades
                    const int f = 3;
                    v = std::min(1.0f, (float)std::min(i, N - 1 - i) / (float)f);
                } break;
                default: break;
            }
            ph.envData[i] = std::max(0.0f, std::min(1.0f, v));
        }
        return;
    }

    // Tension → exponent: <0 = fast start/concave, 0 = linear, >0 = slow start/convex
    float exponent = std::pow(4.0f, tension);

    auto applyTension = [&](float seg) -> float {
        return std::pow(std::max(0.0f, seg), exponent);
    };

    for(int i = 0; i < ENV_BUFFER_SIZE; i++) {
        float t = (float)i / (float)(ENV_BUFFER_SIZE - 1);
        float val;
        if(atk > 0.0f && t < atk) {
            val = applyTension(t / atk);
        } else if(rel > 0.0f && t > (1.0f - rel)) {
            val = applyTension((1.0f - t) / rel);
        } else {
            val = 1.0f;
        }
        ph.envData[i] = std::max(0.0f, std::min(1.0f, val));
    }
    };
    if(!morphed){ build(ph.envShape.get()); return; }
    std::vector<float> blended(ENV_BUFFER_SIZE, 0.f);
    for(size_t shape = 0; shape < weights.size(); ++shape) if(weights[shape] > 0){
        build(int(shape));
        for(size_t i = 0; i < blended.size(); ++i) blended[i] += weights[shape] * ph.envData[i];
    }
    ph.envData = std::move(blended);
}

void scGrainBoxPoly::uploadEnvBuffers(Playhead& ph) {
    for(auto& [srv, buf] : ph.envBufs) {
        if(!buf || !srv || !scLive::buffer(srv, buf)) continue;
        ofLogVerbose("scGrainBoxPoly") << "uploadEnvBuffers: playhead=" << (ph.index + 1)
            << " bufIdx=" << buf->index << " samples=" << (int)ph.envData.size();
        ofxOscMessage m;
        m.setAddress("/b_setn");
        m.addIntArg(buf->index);
        m.addIntArg(0);
        m.addIntArg((int)ph.envData.size());
        for(float v : ph.envData) m.addFloatArg(v);
        srv->sendMsg(m);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Sample loading
// ════════════════════════════════════════════════════════════════════════════


// The WAV header (channels, duration) and, withPeaks, the first channel's
// peak per bin. Touches nothing but its arguments: it also runs on a worker.
struct gbpWavScan {
    int numChannels = 0;        // 0: the header never got that far
    float durationSecs = 0.0f;
    std::vector<float> peaks;   // bins values when withPeaks, else empty
};
static gbpWavScan gbpScanWav(const std::string& path, bool withPeaks, int bins, int maxChannels) {
    gbpWavScan sd;
    if(withPeaks) sd.peaks.assign(bins, 0.0f);
    const int WAVEFORM_BINS = bins;

    std::ifstream f(path, std::ios::binary);
    if(!f.is_open()) return sd;

    f.seekg(0, std::ios::end);
    const std::streamoff fileSize = (std::streamoff)f.tellg();
    f.seekg(0, std::ios::beg);
    if(fileSize < 12) return sd;

    // RIFF / WAVE: walk the chunks for "fmt " and "data" (they need not come
    // first: broadcast WAVs open with "bext", others with "JUNK" / "LIST")
    char riff[12]; f.read(riff, 12);
    if(std::string(riff, 4) != "RIFF" || std::string(riff + 8, 4) != "WAVE") return sd;
    uint16_t fmtTag = 0, numCh = 0, bitDepth = 0;
    uint32_t sampleRate = 0;
    std::streamoff dataOffset = -1, dataSize = 0;
    std::streamoff at = 12;
    while(at + 8 <= fileSize) {
        f.seekg(at, std::ios::beg);
        char id[4]; uint32_t sz = 0;
        f.read(id, 4); f.read((char*)&sz, 4);
        if(!f) break;
        const std::string cid(id, 4);
        const std::streamoff body = at + 8;
        if(cid == "fmt " && sz >= 16) {
            uint32_t byteRate = 0; uint16_t blockAlign = 0;
            f.read((char*)&fmtTag, 2); f.read((char*)&numCh, 2); f.read((char*)&sampleRate, 4);
            f.read((char*)&byteRate, 4); f.read((char*)&blockAlign, 2); f.read((char*)&bitDepth, 2);
            if(fmtTag == 0xFFFE && sz >= 26) {   // WAVE_FORMAT_EXTENSIBLE: the real tag opens SubFormat
                f.seekg(body + 24, std::ios::beg);
                f.read((char*)&fmtTag, 2);
            }
        } else if(cid == "data") {
            dataOffset = body;
            // a size past the end (streamed / > 4 GB writers): what is there
            dataSize = std::min<std::streamoff>(sz, fileSize - body);
            if(numCh > 0) break;              // fmt already read
        }
        at = body + (std::streamoff)sz + (sz & 1);   // chunks are word aligned
    }
    if(dataOffset < 0 || dataSize <= 0 || numCh == 0 || bitDepth == 0) return sd;
    const bool isFloat = fmtTag == 3;
    // Only GrainBox_1_N and GrainBox_2_N exist: files with more channels use
    // their first two (averaged in the SynthDef, like any stereo file).
    sd.numChannels = std::max(1, std::min((int)numCh, maxChannels));

    const int bytesPerSample = std::max(1, (int)bitDepth / 8);
    const int frameBytes     = bytesPerSample * (int)numCh;
    const int totalFrames    = (int)(dataSize / frameBytes);
    if(totalFrames <= 0) return sd;

    sd.durationSecs = (sampleRate > 0) ? (float)totalFrames / (float)sampleRate : 0.0f;
    if(!withPeaks) return sd;

    int framesPerBin = std::max(1, totalFrames / WAVEFORM_BINS);
    std::vector<char> buf((size_t)framesPerBin * frameBytes);

    for(int bin = 0; bin < WAVEFORM_BINS; bin++) {
        int framePos = bin * framesPerBin;
        if(framePos >= totalFrames) { sd.peaks[bin] = 0.0f; continue; }
        f.clear();
        f.seekg(dataOffset + (std::streamoff)framePos * frameBytes, std::ios::beg);
        int frames = std::min(framesPerBin, totalFrames - framePos);
        f.read(buf.data(), (std::streamsize)frames * frameBytes);
        float peak = 0.0f;
        for(int s = 0; s < frames; s++) {
            const char* q = buf.data() + (size_t)s * frameBytes;   // the first channel
            float sample = 0.0f;
            if(isFloat && bitDepth == 32) {
                float v; memcpy(&v, q, 4); sample = std::abs(v);
            } else if(isFloat && bitDepth == 64) {
                double v; memcpy(&v, q, 8); sample = (float)std::abs(v);
            } else if(bitDepth == 8) {
                sample = std::abs(((int)(unsigned char)q[0] - 128) / 128.0f);
            } else if(bitDepth == 16) {
                int16_t v; memcpy(&v, q, 2); sample = std::abs(v / 32768.0f);
            } else if(bitDepth == 24) {
                int32_t v = 0;
                memcpy(&v, q, 3);
                if(v & 0x800000) v |= 0xFF000000;
                sample = std::abs(v / 8388608.0f);
            } else if(bitDepth == 32) {
                int32_t v; memcpy(&v, q, 4); sample = std::abs(v / 2147483648.0f);
            }
            if(std::isfinite(sample)) peak = std::max(peak, sample);
        }
        sd.peaks[bin] = std::min(1.0f, peak);
    }
    return sd;
}

// ════════════════════════════════════════════════════════════════════════════
// Preview
// ════════════════════════════════════════════════════════════════════════════

// (preview and folder listing: scSampleBrowser, shared with scRhythmBox)

// ════════════════════════════════════════════════════════════════════════════
// Helpers
// ════════════════════════════════════════════════════════════════════════════

// GrainBox_K_N: K = channels of the playhead's sample, N = its voice count
std::string scGrainBoxPoly::defNameFor(const Playhead& ph) const {
    const int k = std::max(1, std::min(MAX_SAMPLE_CHANNELS, sampleOf(ph).numChannels));
    // One family: the filter is an output stage inside every GrainBox_K_N
    (void)k;
    return "GrainBoxPolyCtl_" + ofToString(ctlCap(ph));   // sized to the playhead count
}

float scGrainBoxPoly::effectiveBpm() const {
    if(syncToTransportP.get()) return syncBpm;
    return currentBpm;
}

void scGrainBoxPoly::sendAllParams(Playhead& ph) {
    const int nv = phVoices(ph);
    for(auto& [srv, s] : ph.synths) {
        if(!s) continue;
        scSynthControlBatch controls(s,srv);
        setBufnums(ph, s, srv);

        controls.set("dynamicdur",    (int)ph.dynamicDur.get());
        controls.set("trigdur",       (int)ph.trigDur.get());
        controls.set("autotrig",      (int)ph.autoTrig.get());
        controls.set("uniquetrig",    (int)ph.uniqueTrig.get());
        controls.set("uniquejit",     (int)ph.uniqueJit.get());
        controls.set("bpm",           effectiveBpm());
        controls.set("inpoint",       inRelOf(ph));
        controls.set("outpoint",      outRelOf(ph));

        controls.set("amp",              expandF(ph.amp.get(), nv));
        sendPitchTo(ph, srv, s);
        controls.set("duration",         durSend(ph, nv));
        controls.set("position",         posSend(ph, nv));
        controls.set("panaz",            panSend(ph, nv));
        controls.set("reverse",          expandF(ph.reverse.get(), nv));
        setScaleArgs(ph, s);
        setLiveArgs(ph, s);
        controls.set("vis",              visOn ? 1.0f : 0.0f);
        controls.set("autotrigbeatdiv",  divSend(ph, nv));
        controls.set("trigphase",        trigPhaseSend(ph, nv));
        controls.set("maxoverlap",       (float)std::max(0, ph.maxGrains.get()));
        controls.set("monotrig",         ph.monoTrig.get() ? 1.0f : 0.0f);
        controls.set("delayglide",       ph.delayGlide.get() * 0.001f);
        controls.set("overlap",          ph.overlap.get());
        controls.set("posmodscale",positionModScale(ph));
        controls.set("graintail",        ph.grainTail.get() * 0.001f);
        controls.set("width",            ph.stereoWidth.get());
        controls.set("chance",           withOffset(ph.chance.get(), nv, gChanceP.get()));
        controls.set("posjit",           posAmtSend(ph, ph.posJit.get(), nv));
        controls.set("pitchjit",         expandF(ph.pitchJit.get(), nv));
        controls.set("durjit",           durAmtSend(ph, ph.durJit.get(), nv));
        controls.set("ampjit",           expandF(ph.ampJit.get(), nv));
        controls.set("panazjit",         expandF(ph.panAzJit.get(), nv));
        controls.set("levels",           expandF(ph.levels.get(), phChannels(ph)));   // per speaker

        const bool filtered = synthIsFiltered(s);
        controls.set("latchamp",      (int)ph.latchAmp.get());
        setMixArgs(ph, s);
        if(filtered) setFilterArgs(ph, s);
        setCtlModArgs(ph, s, srv);
        controls.send();
        ph.modDirty = true;   // the Amp Envelope block
        sendGates(ph, srv);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// BPM
// ════════════════════════════════════════════════════════════════════════════

void scGrainBoxPoly::setBpm(float bpm) {
    // Out of sync mode every synth already holds currentBpm (created with it,
    // sendAllParams, sync off): the same tempo again sends nothing.
    const bool unchanged = bpm == currentBpm;
    currentBpm = bpm;
    // In Sync To Transport mode the tempo arrives with the anchors instead.
    if(isSyncing() || unchanged) return;
    for(auto& ph : playheads)
        for(auto& [srv, s] : ph->synths) if(s) s->set("bpm", bpm);
}


// ════════════════════════════════════════════════════════════════════════════
// Publish to Node (pattern of polyphonicArpeggiatorGUI / chordSequence)
// ════════════════════════════════════════════════════════════════════════════

namespace {
// Tolerant JSON readers for values saved by presetSave or, in old presets, by
// the framework (vector<float>/<int> as number or array; scalars through
// ofSerialize, i.e. as strings).
bool gbpJsonToFloatVector(const ofJson& v, vector<float>& out) {
    if(v.is_array()) {
        out.clear();
        for(const auto& e : v) out.push_back(e.is_number() ? e.get<float>() : (e.is_boolean() ? (e.get<bool>() ? 1.0f : 0.0f) : 0.0f));
        return !out.empty();
    }
    if(v.is_number()) { out = {v.get<float>()}; return true; }
    return false;
}
bool gbpJsonToIntVector(const ofJson& v, vector<int>& out) {
    vector<float> f;
    if(!gbpJsonToFloatVector(v, f)) return false;
    out.clear();
    for(float x : f) out.push_back((int)std::lround(x));
    return true;
}
template<typename T>
void gbpLoadScalar(const ofJson& v, ofParameter<T>& p) {
    try {
        if(v.is_string())                         p.fromString(v.get<std::string>());
        else if(v.is_boolean())                   p.set((T)(v.get<bool>() ? 1 : 0));
        else if(v.is_number())                    p.set((T)v.get<double>());
    } catch(...) {}
}

// ── Morph helpers: a value between two stored ones (only set when it changes)
bool gbpJsonToDouble(const ofJson& v, double& out) {
    try {
        if(v.is_number())  { out = v.get<double>(); return true; }
        if(v.is_boolean()) { out = v.get<bool>() ? 1.0 : 0.0; return true; }
        if(v.is_string()) {
            const std::string s = v.get<std::string>();
            if(s == "true")  { out = 1.0; return true; }
            if(s == "false") { out = 0.0; return true; }
            out = std::stod(s); return true;
        }
    } catch(...) {}
    return false;
}
template<typename T>
void gbpMorphScalar(ofParameter<T>& p, const ofJson& a, const ofJson& b, float t, bool sw, bool step, bool logScale) {
    double va, vb;
    if(!gbpJsonToDouble(a, va) || !gbpJsonToDouble(b, vb)) return;
    if constexpr(std::is_floating_point<T>::value) {
        double nv;
        if(step)                                   nv = sw ? vb : va;
        else if(logScale && va > 0.0 && vb > 0.0)  nv = std::exp(std::log(va) + (std::log(vb) - std::log(va)) * t);
        else                                       nv = va + (vb - va) * t;
        if(std::abs((double)p.get() - nv) > 1e-7) p.set((T)nv);
    } else {
        const T nv = (T)std::lround(sw ? vb : va);
        if(p.get() != nv) p.set(nv);
    }
}
void gbpMorphVector(ofParameter<vector<float>>& p, const ofJson& a, const ofJson& b, float t, bool sw, bool step, bool logScale) {
    vector<float> fa, fb;
    if(!gbpJsonToFloatVector(a, fa) || !gbpJsonToFloatVector(b, fb)) return;
    const size_t n = std::max(fa.size(), fb.size());
    vector<float> out(n);
    for(size_t i = 0; i < n; i++) {
        const double x = fa[i % fa.size()], y = fb[i % fb.size()];
        if(step)                               out[i] = (float)(sw ? y : x);
        else if(logScale && x > 0.0 && y > 0.0) out[i] = (float)std::exp(std::log(x) + (std::log(y) - std::log(x)) * t);
        else                                   out[i] = (float)(x + (y - x) * t);
    }
    const auto& cur = p.get();
    bool same = cur.size() == out.size();
    for(size_t i = 0; same && i < n; i++) same = std::abs(cur[i] - out[i]) < 1e-7f;
    if(!same) p.set(out);
}
// Glide in log: frequencies, speeds, trigger intervals (not a pitch)
bool gbpMorphLogKey(const std::string& k) {
    return k.find("Freq") != std::string::npos || k.find("Cutoff") != std::string::npos
        || k.find("LFOSpeed") == 0 || k == "Speed" || k.find("Interval") == 0;
}

// ── Typed value entry (right-click menu) ─────────────────────────────────────
// Numbers separated by commas, semicolons or spaces.
std::vector<double> gbpParseNumbers(const std::string& text) {
    std::vector<double> out;
    const char* c = text.c_str();
    while(*c) {
        while(*c && (*c == ',' || *c == ';' || std::isspace((unsigned char)*c))) c++;
        if(!*c) break;
        char* e = nullptr;
        double v = std::strtod(c, &e);
        if(e == c) { c++; continue; }   // skip anything that is not a number
        out.push_back(v);
        c = e;
    }
    return out;
}
std::string gbpNumText(double v) {
    char b[48]; std::snprintf(b, sizeof(b), "%.6g", v); return b;
}
template<typename T>
std::string gbpScalarText(ofParameter<T>& p) {
    if constexpr(std::is_same<T, bool>::value) return p.get() ? "1" : "0";
    else return gbpNumText((double)p.get());
}
template<typename T>
void gbpApplyScalarText(ofParameter<T>& p, const std::string& text) {
    auto v = gbpParseNumbers(text);
    if(v.empty()) return;
    double x = v[0];
    if constexpr(std::is_same<T, bool>::value) p.set(x != 0.0);
    else {
        x = std::max((double)p.getMin(), std::min((double)p.getMax(), x));
        if constexpr(std::is_integral<T>::value) p.set((T)std::lround(x));
        else p.set((T)x);
    }
}
template<typename T>
std::string gbpVectorText(ofParameter<vector<T>>& p) {
    std::string s;
    for(const auto& x : p.get()) { if(!s.empty()) s += ", "; s += gbpNumText((double)x); }
    return s;
}
// One value: all n voices; several: as typed. Clamped to the (first) min/max.
template<typename T>
void gbpApplyVectorText(ofParameter<vector<T>>& p, const std::string& text, int n) {
    auto v = gbpParseNumbers(text);
    if(v.empty()) return;
    const double mn = p.getMin().empty() ? -1e30 : (double)p.getMin()[0];
    const double mx = p.getMax().empty() ?  1e30 : (double)p.getMax()[0];
    vector<T> out;
    for(double x : v) {
        x = std::max(mn, std::min(mx, x));
        if constexpr(std::is_integral<T>::value) out.push_back((T)std::lround(x));
        else out.push_back((T)x);
    }
    (void)n;   // a single value stays single: it applies to every playhead
    p.set(out);
}
} // namespace

// ════════════════════════════════════════════════════════════════════════════
// Sync To Transport
// ════════════════════════════════════════════════════════════════════════════

// A synth created while syncing holds (run=0) until the next anchor, which
// positions it at the current transport beat (hard for its playhead).
void scGrainBoxPoly::setSyncHoldArgs(Playhead& ph, ofxSCSynth* s) {
    if(!s || !syncToTransportP.get()) return;
    s->set("sync",       1.0f);
    s->set("run",        0.0f);
    s->set("anchorId",   anchorIdCounter);
    s->set("anchorHard", ph.hardCounter);
    s->set("anchorPos",  0.0f);
    s->set("anchorFire", 0.0f);
    ph.needHard = true;
    follower.requestAnchor();
}

void scGrainBoxPoly::handleSyncChanged(bool on) {
    // playhead synths: GrainBoxPolyV_ (free) <-> GrainBoxPolyVS_ (transport grid)
    for(auto& ph : playheads) refreshPlayheadSynths(*ph);
    if(on) {
        // Start from scratch: the first poll anchors every playhead (hard) at
        // the current transport position. "sync"=1 goes out with that anchor
        // (same timetag), so the synths switch clocks at the anchor instant.
        follower.reset();
        stepClock.reset();
        for(auto& ph : playheads) ph->needHard = true;
        syncBpm = getFrameTransportState().current.bpm;
    } else {
        // Back to the free clocks. They kept running in the background, so
        // they simply resume from wherever they are, at the node's BPM.
        // Timetagged no earlier than the last anchor sent (anchors go out
        // ahead of time), so a late anchor cannot override sync=0.
        scTransportSync::Anchor off;
        off.steadyTimeUs = std::max(getFrameTransportState().current.steadyTimeUs, lastAnchorUs);
        if(off.steadyTimeUs == lastAnchorUs) off.oscTimetag = lastAnchorTimetag;
        scTransportSync::AnchorScope scope(off);
        for(auto& ph : playheads)
            for(auto& [srv, s] : ph->synths)
                if(s) {
                    scSynthControlBatch controls(s, srv);
                    controls.set("sync", 0.0f);
                    controls.set("run",  0.0f);
                    controls.set("bpm",  currentBpm);
                    controls.send();
                }
    }
}

void scGrainBoxPoly::updateTransportSync() {
    const auto frame = getFrameTransportState();
    for(const auto& a : follower.poll(frame))
        sendAnchor(a);
}

void scGrainBoxPoly::sendAnchor(const scTransportSync::Anchor& a) {
    const double beat = a.beat + (double)beatOffsetP.get();
    syncBpm = a.bpm;
    if(a.steadyTimeUs >= lastAnchorUs) {
        lastAnchorUs = a.steadyTimeUs;
        lastAnchorTimetag = a.oscTimetag;
    }
    anchorIdCounter += 1.0;

    // One clock (beats) for every playhead; anchorPos wraps at 2048 beats, a
    // multiple of the 32-beat grid block the SynthDef works in.
    const scTransportSync::StepAnchor sa = stepClock.make(beat, a.discontinuity, a.playing);

    bool anyPending = false;
    for(auto& phPtr : playheads) {
        Playhead& ph = *phPtr;
        // A synth not confirmed by /n_go yet would store these sets and flush
        // them later WITHOUT the timetag: skip it, anchor it (hard) next frame.
        bool pending = false;
        for(auto& [srv, s] : ph.synths) if(s && !s->isCreated()) pending = true;

        const bool hard = sa.hard || ph.needHard;
        if(hard) ph.hardCounter += 1.0;
        const bool fire = hard && sa.fire;
        ph.needHard = pending;
        anyPending = anyPending || pending;

        // The modulation LFOs' phases at this beat, exact in double: phase =
        // beat * cycles per beat, before their start phase.
        float lfoAnchor[MOD_LFOS];
        for(int k = 0; k < MOD_LFOS; k++) {
            const double cpb = ph.mod->lfoRate(k, 0) * 60.0 / std::max(1.0, (double)a.bpm);
            lfoAnchor[k] = (float)scTransportSync::positiveMod(beat * cpb, 1.0);
        }

        scTransportSync::AnchorScope scope(a);
        for(auto& [srv, s] : ph.synths) {
            if(!s || !s->isCreated()) continue;
            scSynthControlBatch controls(s, srv);
            controls.set("sync",       1.0f);
            controls.set("bpm",        a.bpm);
            controls.set("run",        a.playing ? 1.0f : 0.0f);
            controls.set("anchorPos",  sa.pos);
            controls.set("anchorFire", fire ? 1.0f : 0.0f);
            controls.set("anchorHard", ph.hardCounter);
            for(int k = 0; k < MOD_LFOS; k++) controls.set("lfoanchor" + ofToString(k), lfoAnchor[k]);
            controls.set("anchorId",   anchorIdCounter);   // last: starts the new anchor
            controls.send();
        }
    }
    if(anyPending) follower.requestAnchor();
}


// ════════════════════════════════════════════════════════════════════════════
// GUI — main window
// ════════════════════════════════════════════════════════════════════════════

// ── Global tab: controls, mute / solo, FX ────────────────────────────────────

namespace {
// Section header strip in the palette (inside a child window)
void gbpSectionHeader(const char* label, float w, float zoom) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 cur = ImGui::GetCursorScreenPos();
    float  bh  = ImGui::GetTextLineHeight() + 6.0f * zoom;
    dl->AddRectFilled(cur, ImVec2(cur.x + w, cur.y + bh), gbpPal::header, 3.0f * zoom);
    dl->AddText(ImVec2(cur.x + 6.0f * zoom, cur.y + 3.0f * zoom), gbpPal::headerText, label);
    ImGui::Dummy(ImVec2(w, bh));
}
} // namespace

// ════════════════════════════════════════════════════════════════════════════
// Snapshots (as scBeatRepeatPro): every editor parameter of every engine and
// the Global tab, in its stored unit. Not stored: the samples, Live Length
// (a new length drops the live buffer), the trigger pulses, Snapshot itself.
// ════════════════════════════════════════════════════════════════════════════

// ── MacroMixer: a saved patch blends on the running engines ────────────────
// Its snapshot keys, plus engine 1's legacy keys (a preset recall sets them
// last: they win). Engines, samples, Live input / length, N Chan: not
// blended, a difference replaces the node (MacroMixer's split).
namespace {
const std::vector<std::string>& gbpModKeys() {
    static const std::vector<std::string> k = {"Matrix", "Lfos", "Envs", "Exts", "Params", "Generators"};
    return k;
}
}

// ── Factory sounds (Banks > Factory collection): the defaults + a few values.
//    Engine 1 only; GrainBox: any sample, Relative Time Units. GrainFxBox: ms
//    (Position = the delay); the tape effects play the Grainless delay line
//    (the pitch follows the tape's speed exactly), stutters / repeats play
//    grains (each restart is enveloped: no click). The Gated ones: hold Gate.
std::vector<ofJson> scGrainBoxPoly::factorySnapshots() const {
    if(!fxMode) return scSnapshots::presetsFrom(initialSnapshot, R"JSON([
 {"name": "Init"},
 {"name": "Cloud", "set": {"Drone": true, "AutoTrig": true, "IntervalUnit": 1, "Interval": 30.0, "Playheads": 16,
   "Duration": 0.08, "Position": 0.4, "PosJit": 0.2, "PitchJit": 0.15, "AmpJit": 0.3, "EnvShape": 1,
   "Reverb On": true, "Rev Mix": 0.35, "Rev Decay": 5.0}},
 {"name": "Scrub Freeze", "set": {"Drone": true, "AutoTrig": true, "IntervalUnit": 1, "Interval": 20.0, "Playheads": 4,
   "TrigDur": true, "Overlap": 4.0, "Position": 0.3, "PosJit": 0.01, "EnvShape": 1}},
 {"name": "Pitched Rain", "set": {"Drone": true, "AutoTrig": true, "IntervalUnit": 1, "Interval": 70.0, "Playheads": 4,
   "Duration": 0.02, "Position": 0.2, "PosJit": 0.3, "PitchJit": 12.0, "Scale": 6, "EnvShape": 3, "Chance": 0.7,
   "Echo On": true, "Echo Mix": 0.3, "Echo Feed": 0.45}},
 {"name": "Reverse Swells", "set": {"Drone": true, "AutoTrig": true, "IntervalUnit": 1, "Interval": 220.0, "Playheads": 2,
   "Duration": 0.25, "Position": 0.3, "PosJit": 0.15, "Reverse": 1.0, "EnvShape": 4,
   "Reverb On": true, "Rev Mix": 0.45, "Rev Decay": 7.0}},
 {"name": "Octave Shimmer", "set": {"Drone": true, "AutoTrig": true, "IntervalUnit": 1, "Interval": 45.0, "Playheads": 3,
   "Pitch": [60.0, 72.0, 79.0], "TrigDur": true, "Overlap": 3.0, "Position": 0.25, "PosJit": 0.05, "EnvShape": 1,
   "Reverb On": true, "Rev Mix": 0.4, "Rev Decay": 6.0}},
 {"name": "Keys", "set": {"Drone": false, "AutoTrig": true, "IntervalUnit": 1, "Interval": 25.0,
   "TrigDur": true, "Overlap": 2.0, "Position": 0.2, "PosJit": 0.02, "EnvShape": 1,
   "Amp Attack": 0.01, "Amp Release": 0.8}}
])JSON");
    auto factory=scSnapshots::presetsFrom(initialSnapshot, R"JSON([
 {"name": "Init"},
 {"name": "Grain Cloud", "set": {"Playheads": 8, "Interval": 25.0, "Overlap": 4.0, "Position": 350.0, "PosJit": 300.0,
   "PitchJit": 0.3, "AmpJit": 0.3, "Reverb On": true, "Rev Mix": 0.4, "Rev Decay": 5.0}},
 {"name": "Shimmer", "set": {"Playheads": 4, "Pitch": 12.0, "Interval": 35.0, "Overlap": 3.0, "Position": 250.0,
   "PosJit": 200.0, "Feedback": 0.45, "FbTone": 0.62, "Reverb On": true, "Rev Mix": 0.5, "Rev Decay": 8.0}},
 {"name": "Reverse Echo", "set": {"Interval": 150.0, "Overlap": 2.0, "Position": 450.0, "PosJit": 0.0, "Reverse": 1.0,
   "Feedback": 0.4, "FbTone": 0.35}},
 {"name": "Octave Down", "set": {"Playheads": 2, "Pitch": -12.0, "Interval": 30.0, "Overlap": 2.0, "Position": 60.0,
   "PosJit": 10.0, "Dry/Wet": 0.6}},
 {"name": "Tape Stop", "set": {"Wet Mode": 1, "Drone": false, "Grainless": true, "Position": 0.0,
   "Motion": true, "Motion Start": 1.0, "Motion End": 0.0, "Motion Time": 0.8, "Motion Curve": 0.0}},
 {"name": "Spin Up", "set": {"Wet Mode": 1, "Drone": false, "Grainless": true, "Position": 0.0,
   "Motion": true, "Motion Start": 0.0, "Motion End": 1.0, "Motion Time": 0.5, "Motion Curve": -2.0}},
 {"name": "Rewind", "set": {"Wet Mode": 1, "Drone": false, "Grainless": true, "Position": 0.0,
   "Motion": true, "Motion Start": -0.5, "Motion End": -2.5, "Motion Time": 0.4, "Motion Curve": -2.0}},
 {"name": "Brake & Reverse", "set": {"Wet Mode": 1, "Drone": false, "Grainless": true, "Position": 0.0,
   "Motion": true, "Motion Start": 1.0, "Motion End": -1.0, "Motion Time": 1.2, "Motion Curve": 0.0}},
 {"name": "Octave Drop", "set": {"Wet Mode": 1, "Drone": false, "Grainless": true, "Position": 0.0,
   "Motion": true, "Motion Start": 1.0, "Motion End": 0.5, "Motion Time": 0.25, "Motion Curve": -3.0}},
 {"name": "Stutter 1/16", "set": {"Wet Mode": 1, "Drone": false, "Position": 0.0, "PosJit": 0.0, "Interval": 8.0,
   "Overlap": 2.0, "Motion": true, "Motion Start": 1.0, "Motion End": 1.0, "Motion Time": 0.25, "Motion Beats": true,
   "Motion Repeat": true, "Motion Freeze": true}},
 {"name": "Stutter Slowdown", "set": {"Wet Mode": 1, "Drone": false, "Position": 0.0, "PosJit": 0.0, "Interval": 8.0,
   "Overlap": 2.0, "Motion": true, "Motion Start": 1.0, "Motion End": 0.3, "Motion Time": 0.5, "Motion Beats": true,
   "Motion Repeat": true, "Motion Freeze": true}},
 {"name": "Repeated Tape Stops", "set": {"Wet Mode": 1, "Drone": false, "Position": 0.0, "PosJit": 0.0, "Interval": 8.0,
   "Overlap": 2.0, "Motion": true, "Motion Start": 1.0, "Motion End": 0.0, "Motion Time": 0.5, "Motion Beats": true,
   "Motion Repeat": true}},
 {"name": "Stretch Slowdown", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 1,
   "Interval": 10.0, "Overlap": 4.0, "EnvShape": 1, "Amp Attack": 0.005, "Amp Release": 0.05, "Motion Start": 1,
   "Motion End": 0, "Motion Time": 2}},
 {"name": "Stretch Half Speed", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 10.0, "Overlap": 4.0, "EnvShape": 1, "Amp Attack": 0.005, "Amp Release": 0.05, "Motion Start": 0.5,
   "Motion End": 0.5, "Motion Time": 4}},
 {"name": "Stretch Reverse Scan", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 10.0, "Overlap": 4.0, "EnvShape": 1, "Amp Attack": 0.005, "Amp Release": 0.05, "Motion Start": -1,
   "Motion End": -1, "Motion Time": 4}},
 {"name": "GrainStretch 01 - SlowDown3", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.11000000685453415, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05,
   "Motion Start": 1, "Motion End": 1, "Motion Time": 16, "Motion Beats": true, "Motion Repeat": true, "IntervalUnit": 2,
   "TrigDur": true, "Pitch": 0.9120011329650879, "EnvAttack": 0.05000000074505806, "EnvRelease": 0.009009008452679676,
   "PanAzJit": 0, "Grain Tail": 0.5}},
 {"name": "GrainStretch 02 - SlowDown2", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.19500000774860382, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05,
   "Motion Start": 0.5, "Motion End": 0.5, "Motion Time": 8, "Motion Beats": true, "Motion Repeat": true, "IntervalUnit": 2,
   "TrigDur": true, "Pitch": 0, "EnvAttack": 1, "EnvRelease": 0.8917566329994299, "PanAzJit": 0.4330708682537079,
   "Grain Tail": 803.248066}},
 {"name": "GrainStretch 03 - SlowDown3", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.06000000238418579, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05,
   "Motion Start": 0.25, "Motion End": 0.25, "Motion Time": 16, "Motion Beats": true, "Motion Repeat": true,
   "IntervalUnit": 2, "TrigDur": true, "Pitch": 0.24000120162963867, "EnvAttack": 1, "EnvRelease": 0.9708737852841051,
   "PanAzJit": 0.04724409803748131, "Grain Tail": 1000}},
 {"name": "GrainStretch 04 - canica1", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.25, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05, "Motion Start": 2,
   "Motion End": 2, "Motion Time": 16, "Motion Beats": true, "Motion Repeat": true, "IntervalUnit": 2, "TrigDur": true,
   "Pitch": 0.8640003204345703, "EnvAttack": 1, "EnvRelease": 0.8173250719670162, "PanAzJit": 0, "Grain Tail": 559.275622}},
 {"name": "GrainStretch 05 - SlowDown4", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.07500000298023224, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05,
   "Motion Start": 0.125, "Motion End": 0.125, "Motion Time": 16, "Motion Beats": true, "Motion Repeat": true,
   "IntervalUnit": 2, "TrigDur": true, "Pitch": 0.14400100708007812, "EnvAttack": 1, "EnvRelease": 0.8223941822781421,
   "PanAzJit": 0.18110236525535583, "Grain Tail": 173.641739}},
 {"name": "GrainStretch 06 - raro1", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.125, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05, "Motion Start": 0,
   "Motion End": 0, "Motion Time": 8, "Motion Beats": true, "Motion Repeat": true, "IntervalUnit": 2, "TrigDur": true,
   "Pitch": 0.48000097274780273, "EnvAttack": 1, "EnvRelease": 0.9411764705882353, "PanAzJit": 1, "Grain Tail": 1000}},
 {"name": "GrainStretch 07 - raro2", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.030000001192092896, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05,
   "Motion Start": 0.34999990463256836, "Motion End": 0.34999990463256836, "Motion Time": 16, "Motion Beats": true,
   "Motion Repeat": true, "IntervalUnit": 2, "TrigDur": true, "Pitch": 0, "EnvAttack": 0.05000000074505806,
   "EnvRelease": 0.032258063275657806, "PanAzJit": 0, "Grain Tail": 0.5}},
 {"name": "GrainStretch 08 - SlowDown2", "set": {
   "Wet Mode": 1, "Drone": false, "Grainless": false, "Position": 0.0, "PosJit": 0.0, "Motion": true, "Motion Mode": 2,
   "Interval": 0.5, "Overlap": 1.0, "EnvShape": 0, "Amp Attack": 0.005, "Amp Release": 0.05, "Motion Start": -2,
   "Motion End": -2, "Motion Time": 16, "Motion Beats": true, "Motion Repeat": true, "IntervalUnit": 2, "TrigDur": true,
   "Pitch": -1.8239994049072266, "EnvAttack": 1, "EnvRelease": 0.5384839100390594, "PanAzJit": 0, "Grain Tail": 291.692923}}
])JSON");
    for(auto& preset:factory) preset=gbpRoutedStretch(preset,playheads[0]->mod->sourceCount(),MOD_TARGETS);
    return factory;
}


// The presets bar (as AdditiveBox's): a dropdown of the named sounds (the 16
// shared snapshot slots), previous / next, Save... (a name: the same name
// overwrites, a new one takes the next free slot), and a menu (delete, banks,
// Morph A / B, publish "Snapshot"). Recall glides when Glide is on (Alt: the
// other way).
// ── FX EQ: scGraphicEQ's curve display (scEQEditor) with draggable band
//    handles (drag: frequency / gain, wheel: Q / slope, double-click: 0 dB).
//    The band values stay saved / publishable parameters ("EQ Low Freq",
//    "EQ Low", "EQ Low Slope"...), with no table in the window. ──

// ════════════════════════════════════════════════════════════════════════════
// Modulation (the shared system, one per engine). The engine's LFOs have one
// oscillator per playhead (a phase offset each, from the LFO's indexer), the
// envelopes follow each playhead's Gate, and the routing reaches Pos / Dur /
// Pitch / Amp / Pan / Rate / Cut. The voices are the X variants only while
// something is routed (scGrainBoxPoly.scd: modApply); the control synth runs
// the LFOs' phases (free or on the transport) and adds the Cut modulation.
// ════════════════════════════════════════════════════════════════════════════

namespace {
// the scModulation sources the X voices run, in modApply's order
static_assert(scModulation::MAX_LFOS >= scGrainBoxPoly::MOD_LFOS && scModulation::MAX_ENVS >= scGrainBoxPoly::MOD_ENVS
              && scModulation::MAX_EXT >= scGrainBoxPoly::MOD_EXTS, "GrainBox runs more sources than scModulation has");
const char* kModTargets[scGrainBoxPoly::MOD_TARGETS] = {"Pos", "Dur", "Pitch", "Amp", "Pan", "Rate", "Cut"};
// amount 1: the control's whole span (Pitch: 48 st; Cut 20..20000 Hz); kModLegacy, the ranges older saves used
const float kModRange[scGrainBoxPoly::MOD_TARGETS]   = {1.0f, 1.0f, 48.0f, 1.0f, 2.0f, 8.0f, 120.0f};
const float kModLegacy[scGrainBoxPoly::MOD_TARGETS]  = {1.0f, 0.5f, 24.0f, 1.0f, 1.0f, 8.0f, 48.0f};
const char* kModUnit[scGrainBoxPoly::MOD_TARGETS]    = {"of Position span", "of the region", "st", "", "(2 = round)",
                                                        "grains / beat", "st"};
void gbpSetn(ofxSCServer* srv, int bus, const std::vector<float>& v) {
    if(!srv || bus < 0 || v.empty()) return;
    ofxOscMessage m;
    m.setAddress("/c_setn");
    m.addIntArg(bus);
    m.addIntArg((int)v.size());
    for(float x : v) m.addFloatArg(x);
    srv->sendMsg(m);
}
} // namespace

void scGrainBoxPoly::setupModulation(Playhead& ph) {
    Playhead* p = &ph;
    ph.mod = std::make_unique<scModulation>();
    auto& m = *ph.mod;
    scModulation::Host h;
    h.node = this;
    // its parameters join the publish registry (initializePublishableEditorParameters);
    // a change goes to the module's synths (send) and marks the Amp Envelope block
    h.regF = [p](ofParameter<float>& q, std::function<void()> send) {
        p->modF.push_back(&q); p->listeners.push(q.newListener([p, send](float&) { if(send) send(); p->modDirty = true; }));
    };
    h.regI = [p](ofParameter<int>& q, std::function<void()> send) {
        p->modI.push_back(&q); p->listeners.push(q.newListener([p, send](int&) { if(send) send(); p->modDirty = true; }));
    };
    h.regB = [p](ofParameter<bool>& q, std::function<void()> send) {
        p->modB.push_back(&q); p->listeners.push(q.newListener([p, send](bool&) { if(send) send(); p->modDirty = true; }));
    };
    h.regV = [p](ofParameter<vector<float>>& q, std::function<void()> send) {
        p->modV.push_back(&q); p->listeners.push(q.newListener([p, send](vector<float>&) { if(send) send(); p->modDirty = true; }));
    };
    h.publishMenu = [this](const std::string& k) { drawNodePublishContextMenu(k); };
    // a Routing cell's parameter, registered after setup: the registry again
    h.registryChanged = [this]() { initializePublishableEditorParameters(); };
    h.control = [this](const std::string& k) -> ofAbstractParameter* {
        if(k.rfind("Trigger", 0) == 0 || k.rfind("Gate", 0) == 0) return nullptr;   // events, not values
        const auto* a = findPublishableEditorParameter(k);
        return a ? a->param : nullptr;
    };
    // the menu underlines a control's label; a Routing cell (no label) gets the whole cell
    h.publishedUnderline = [this, p](const std::string& k) { if(p->mod && p->mod->isCellKey(k)) drawPublishedCurrentItemUnderline(k); };
    h.unpublish = [this](const std::string& k) { unpublishEditorParameterFromNode(k); };
    h.publishedKeys = [this]() -> const std::vector<std::string>& { return publishedEditorParameterKeys; };
    h.voices = [this, p]() { return phVoices(*p); };
    if(fxMode)m.stopGo=[this,p](){
        // Engine 1 supplies the shared Go unless this engine publishes its Gate.
        Playhead& owner=(p->index>0 && !isEditorParameterPublished(p->gate.getEscapedName()))?ph0():*p;
        if(hasInputConnection(owner.gate.getName()))return;
        auto gate=owner.gate.get();
        if(std::any_of(gate.begin(),gate.end(),[](float v){return v>0;}))owner.gate.set(std::vector<float>(gate.size(),0));
    };
    m.nameSuffix = ph.sfx;
    m.maxVoices = MAX_VOICES;   // up to 500 playheads: the indexer's ranges
    m.fitBusWidth = true;       // buses as wide as the playheads (CHUNK steps); Mod* copies past 32
    m.maxLfos = MOD_LFOS;
    m.maxEnvs = MOD_ENVS;
    m.maxExts = MOD_EXTS;
    m.grainExtras = true;
    m.regionSec = [this, p]() { return regionSecOf(*p); };
    m.changed = [p]() { p->modDirty = true; };
    h.voiceParamsChanged = [p]() { p->modDirty = true; };
    for(auto* q : {&ph.ampA,&ph.ampD,&ph.ampS,&ph.ampR,&ph.ampCA,&ph.ampCD,&ph.ampCR}) m.addVoiceParam(*q);
    std::vector<scModulation::Target> targets;
    for(int t = 0; t < MOD_TARGETS; t++) targets.push_back({kModTargets[t], kModRange[t], kModUnit[t], t == 0, kModLegacy[t]});   // Pos unipolar
    m.setup(h, targets, true, false, true);
    m.targetOfKey = {{ph.position.getEscapedName(), 0}, {ph.duration.getEscapedName(), 1},
                     {ph.pitch.getEscapedName(), 2}, {ph.amp.getEscapedName(), 3}, {ph.panAz.getEscapedName(), 4},
                     {ph.autoTrigBeatDiv.getEscapedName(), 5}, {ph.cutoff.getEscapedName(), 6}};
}

#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
bool scGrainBoxPoly::getTimelineInstrument(ofxOceanodeTimelineInstrument& out) {
    Playhead& p = ph0();
    if(p.pitchMode.get() != 1 || !p0GateHandle || !p0PitchHandle) return false;   // notes need MIDI Pitch
    out.gate = p0GateHandle.get();
    out.pitch = p0PitchHandle.get();
    out.voices = phVoices(p);
    return true;
}
#endif

// The Amp Envelope controls note playback unless Drone is enabled.
// GrainFxBox: no Drone of its own; Effect On Gate plays the engines through
// their Amp Envelope (the effect fades in / out), Always on drones
bool scGrainBoxPoly::ampGated(const Playhead& ph) const {
    if(fxMode) return wetGated();
    return !ph.drone.get();
}
// 1 gated, 0 droning; fractional while a snapshot morph crossfades the two
float scGrainBoxPoly::ampGatedAmount(const Playhead& ph) const {
    if(fxMode) return wetGated() ? 1.0f : 0.0f;
    return 1.0f - snaps.morph.activation(ph.drone);
}

float scGrainBoxPoly::regionSecOf(const Playhead& ph) const {
    return std::max(0.001f, (outRelOf(ph) - inRelOf(ph)) * lengthSec(ph));
}

// PanAz per playhead (GrainBuf's units: 0..2 round the speakers; stereo -1..1)
// after Placement: Manual = PanAz; Spread = PanAz's first value + the
// playheads evenly round the speakers (Spread Width: how far); Channels =
// playhead i on speaker i (round again past the last)
std::vector<float> scGrainBoxPoly::panSend(const Playhead& ph, int n) const {
    std::vector<float> base = expandF(ph.panAz.get(), n);
    auto evaluate = [&](int mode) {
    const int C = phChannels(ph);
    if(mode == 0 || C < 2) return base;
    std::vector<float> out(n);
    const float center = base.empty() ? 0.0f : base[0];
    const float wdt = ph.spreadWidth.get();
    for(int i = 0; i < n; i++) {
        if(mode == 1) {
            if(C == 2) out[i] = center + wdt * 0.999f * (n > 1 ? (float)i / (n - 1) * 2.0f - 1.0f : 0.0f);
            else       out[i] = center + wdt * 2.0f * (float)i / n;
        } else {
            const int c = i % C;
            // GrainBuf: speaker c sounds alone at (2c - 1) / C (stereo: -1 / +1)
            out[i] = C == 2 ? (c == 0 ? -1.0f : 0.999f) : (2.0f * c - 1.0f) / C;
        }
    }
    return out;
    };
    if(!snaps.morph.hasEffective(ph.placement)) return evaluate(ph.placement.get());
    const auto weights = snaps.morph.weights(ph.placement);
    std::vector<float> blended(n, 0.f);
    for(size_t mode = 0; mode < weights.size(); ++mode) if(weights[mode] > 0){
        const auto values = evaluate(int(mode));
        for(int i = 0; i < n; ++i) blended[i] += weights[mode] * values[i];
    }
    return blended;
}

// ── The shared modulation (scModulation's synths) ────────────────────────────
// Per engine and server: the gate and Amp Envelope buses at once (the voices
// read them from their first /s_new); once the control synth runs, two groups
// right before it (sources: the ModGate copies, the LFOs and envelopes; then
// the routes) and the module. More playheads than a Mod* def is wide
// (scModulation::CHUNK): copies, CHUNK playheads each.
void scGrainBoxPoly::ensureModResources(Playhead& ph, ofxSCServer* srv) {
    if(!srv) return;
    constexpr int CH = scModulation::CHUNK;
    auto& M = ph.modSC[srv];
    auto& m = *ph.mod;
    const int nv = phVoices(ph);
    const int w = std::max((int)scModulation::W, (nv + CH - 1) / CH * CH);   // = the module's bus width
    auto audio = [&](ofxSCBus*& b, int ch) {
        if(b && (!scLive::bus(srv, b) || b->channels != ch)) { if(scLive::bus(srv, b)) b->free(); delete b; b = nullptr; }
        if(!b) b = new ofxSCBus(RATE_AUDIO, ch, srv);
    };
    auto control = [&](ofxSCBus*& b, int ch) {
        if(b && (!gbpCtlBusIsLive(srv, b) || b->channels != ch)) { if(gbpCtlBusIsLive(srv, b)) b->free(); delete b; b = nullptr; }
        if(!b) {
            b = new ofxSCBus(RATE_CONTROL, ch, srv);
            if(!gbpCtlBusIsLive(srv, b)) { b->free(); delete b; b = nullptr; }
        }
    };
    const bool resized = M.width != w;
    audio(M.gateBus, w);
    control(M.amp, 8 * w + 1);
    if(resized) { M.width = w; ph.modDirty = true; }
    ofxSCSynth* ctl = ph.synths.count(srv) ? ph.synths[srv] : nullptr;
    if(!ctl || !ctl->isCreated()) return;
    if(!M.src) {
        M.src = new ofxSCGroup(srv);
        M.src->create(2, ctl->nodeID);       // addBefore the control synth
        M.route = new ofxSCGroup(srv);
        M.route->create(3, M.src->nodeID);   // after the sources
        // the node is deactivated, switched Off or unheard: paused with the rest
        if(!runsOn(srv)) { M.src->run(false); M.route->run(false); }
    }
    const int gb = M.gateBus ? M.gateBus->index : 0;
    const bool changed = !M.created || M.voices != nv || resized;
    if(!M.created) { m.create(srv, M.src->nodeID, M.route->nodeID, gb); M.created = true; }
    else if(changed) { m.setGateBus(srv, gb); m.rebuild(srv); }
    M.voices = nv;
    if(!changed && !M.gates.empty()) return;
    // the gates: ModGate copies at the head of the sources (the envelopes after them)
    for(auto* g : M.gates) if(g) { g->free(); delete g; }
    M.gates.clear();
    for(int c = 0; c * CH < nv; c++) {
        auto* g = new ofxSCSynth("ModGate" + ofToString(std::min(CH, nv - c * CH)), srv);
        M.gates.push_back(g);
    }
    sendGates(ph, srv);                      // init args (buses) before /s_new
    for(auto* g : M.gates) g->createAndRun(0, M.src->nodeID, true);
    sendGates(ph, srv);                      // a Gate cable: mapped once they run
}

void scGrainBoxPoly::freeModResources(Playhead& ph, ofxSCServer* srv, bool sendFree) {
    auto it = ph.modSC.find(srv);
    if(it == ph.modSC.end()) return;
    auto& M = it->second;
    // the groups take their synths along (ModGate copies and the module's)
    for(auto* g : M.gates) delete g;
    M.gates.clear();
    if(M.created) ph.mod->free(srv, false);
    for(auto** g : {&M.route, &M.src})
        if(*g) { if(sendFree) (*g)->free(); delete *g; *g = nullptr; }
    if(M.gateBus) { if(scLive::bus(srv, M.gateBus)) M.gateBus->free(); delete M.gateBus; M.gateBus = nullptr; }
    if(M.amp) { if(gbpCtlBusIsLive(srv, M.amp)) M.amp->free(); delete M.amp; M.amp = nullptr; }
    ph.modSC.erase(it);
}

// The ModGate copies: Gate (values, or the cable mapped), Drone, their buses
void scGrainBoxPoly::sendGates(Playhead& ph, ofxSCServer* srv, bool notesOnly) {
    auto it = ph.modSC.find(srv);
    if(it == ph.modSC.end() || it->second.gates.empty()) return;
    auto& M = it->second;
    auto& m = *ph.mod;
    constexpr int CH = scModulation::CHUNK;
    auto inEffect = noteInputs.inEffectNow();   // the gates as they stand now
    const int nv = phVoices(ph);
    // GrainFxBox: an engine whose Gate is not published follows engine 1's
    const Playhead& gp = (fxMode && ph.index > 0 && !isEditorParameterPublished(ph.gate.getEscapedName())) ? ph0() : ph;
    const auto gates = expandF(gp.gate.get(), nv);
    const int cable = gp.gateIn.bus(srv);
    for(int c = 0; c < (int)M.gates.size(); c++) {
        auto* g = M.gates[c];
        if(!g) continue;
        const int k = std::min(CH, nv - c * CH);
        scSynthControlBatch controls(g, srv);
        controls.set("gate", std::vector<float>(gates.begin() + c * CH, gates.begin() + c * CH + k));
        controls.set("drone", ampGatedAmount(ph) < 0.5f ? 1.0f : 0.0f);
        if(!notesOnly || !g->isCreated()) {
            controls.set("velocity", std::vector<float>(k, 1.0f));
            controls.set("out", (M.gateBus ? M.gateBus->index : 0) + c * CH);
            controls.set("vel", m.sourceBus(srv, scModulation::SRC_VEL) + c * CH);
            controls.set("rnd", m.sourceBus(srv, scModulation::SRC_RND) + c * CH);
            controls.set("gate_sel", cable >= 0 ? 1.0f : 0.0f);
            controls.set("vel_sel", 0.0f);
        }
        controls.send();
        if(!notesOnly && cable >= 0 && g->isCreated()) g->mapan("gate_ar", cable + c * CH, k);
    }
}

// A voice's buses: the targets (-1 until the module runs), the gates, the Amp Envelope
void scGrainBoxPoly::setModArgs(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv) {
    if(!s) return;
    auto it = ph.modSC.find(srv);
    if(it == ph.modSC.end()) return;
    const auto& M = it->second;
    s->set("modbus", M.created ? (float)ph.mod->targetBus(srv, 0) : -1.0f);
    s->set("modw", (float)std::max(1, M.width));   // = the module's bus width once it runs
    s->set("gatebus", M.gateBus ? (float)M.gateBus->index : -1.0f);
    s->set("ampbus", M.amp ? (float)M.amp->index : -1.0f);
}

// The control synth: Cut's modulation (playhead 1's channel of its target bus)
void scGrainBoxPoly::setCtlModArgs(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv) {
    if(!s) return;
    ph.modDirty = true;   // a new control synth (or server): write everything again
    auto it = ph.modSC.find(srv);
    const bool on = it != ph.modSC.end() && it->second.created;
    s->set("cutbus", on ? (float)ph.mod->targetBus(srv, 6) : -1.0f);
    setPositionModArgs(ph, s, srv);   // the gate bus it follows
    if(ph.index == 0) setDryArgs(srv);
}

float scGrainBoxPoly::positionModScale(const Playhead& ph) const {
    const float span=ph.positionModSpan.get();
    if(ph.positionModUnit.get()==0) return span;
    const float seconds=ph.positionModUnit.get()==1?span*0.001f:span*60.0f/std::max(1.0f,effectiveBpm());
    return seconds/posScaleSec(ph);
}

void scGrainBoxPoly::setPositionModArgs(Playhead& ph,ofxSCSynth* s,ofxSCServer* srv) {
    if(!s)return;
    scSynthControlBatch c(s,srv);c.set("posmodscale",positionModScale(ph));
    // GrainFxBox: the Gate is the effect switch, so Freeze only with Effect On Gate
    c.set("freezegate",ph.freezeOnGate.get() && (!fxMode || wetGated())?1.0f:0.0f);
    c.set("scanpitch",ph.followScanPitch.get()?1.0f:0.0f);
    auto it=ph.modSC.find(srv);
    c.set("gatebus",it!=ph.modSC.end() && it->second.gateBus?float(it->second.gateBus->index):-1.0f);
    c.send();
}

// The Amp Envelope block: ADSR + curves per playhead (as modulated), gated
void scGrainBoxPoly::writeAmp(Playhead& ph, ofxSCServer* srv) {
    auto it = ph.modSC.find(srv);
    if(it == ph.modSC.end() || !it->second.amp) return;
    const auto& M = it->second;
    const int w = M.width, nv = std::min(phVoices(ph), w);
    std::vector<float> v(7 * w + 1, 0.0f);
    int k = 0;
    for(auto* q : {&ph.ampA, &ph.ampD, &ph.ampS, &ph.ampR, &ph.ampCA, &ph.ampCD, &ph.ampCR}) {
        const auto vals = expandF(ph.mod->voiceValues(*q), nv);
        for(int i = 0; i < nv; i++) v[k * w + i] = vals[i];
        k++;
    }
    v[7 * w] = ampGatedAmount(ph);
    gbpSetn(srv, M.amp->index, v);
}

// Per frame: the tempo, the voice count, the module (once the control synth
// runs; again for a new count), what changed written, the meters
void scGrainBoxPoly::updateModulation(Playhead& ph) {
    auto& m = *ph.mod;
    m.setBpm(effectiveBpm());
    if(fxMode) m.setRampTrigger(wetGated() ? 2 : 0);   // Ramps start with the effect
    if(ph.modVoices != phVoices(ph)) { ph.modVoices = phVoices(ph); m.voicesChanged(); ph.modDirty = true; }
    const float gated = ampGatedAmount(ph);
    if(gated != ph.ampGatedSent) {
        ph.ampGatedSent = gated;
        ph.modDirty = true;
        for(auto& [srv, s] : ph.synths) if(s) sendGates(ph, srv, true);   // Drone
    }
    for(auto& [srv, s] : ph.synths) {
        if(!s) continue;
        auto& M = ph.modSC[srv];
        const bool was = M.created;
        const int oldW = M.width, oldV = M.voices;
        ensureModResources(ph, srv);
        if(M.created && (!was || M.width != oldW || M.voices != oldV)) {
            for(auto* v : ph.voices[srv]) setModArgs(ph, v, srv);
            setCtlModArgs(ph, s, srv);
        }
        if(ph.modDirty) writeAmp(ph, srv);
    }
    ph.modDirty = false;
    // the Amp Envelope meters (playheads 1..17), while the window shows them
    ph.ampLive.clear();
    if(m.showing) {
        for(auto& [srv, M] : ph.modSC) {
            if(!M.amp || !gbpCtlBusIsLive(srv, M.amp)) continue;
            const int base = 7 * M.width + 1, k = std::min(phVoices(ph), 17);
            const auto& rv = M.amp->readValues;
            for(int v = 0; v < k; v++) ph.ampLive.push_back(base + v < (int)rv.size() ? rv[base + v] : 0.0f);
            const float now = ofGetElapsedTimef();
            if(now >= ph.nextAmpRead) {
                ph.nextAmpRead = now + 1.0f / 30.0f;
                srv->requestControlValues(M.amp->index + base, k);
            }
            break;
        }
    }
}

// Presets from before the shared modulation: each per-target LFO with a
// strength becomes an LFO routed to its target (the first MOD_LFOS of them)
void scGrainBoxPoly::migrateAmpEnvelope(Playhead& ph, const ofJson& j) {
    if(j.contains(ph.ampA.getEscapedName())) return;   // saved with the Amp Envelope
    auto& m = *ph.mod;
    constexpr int kAmp = 3;
    bool found = false;
    for(int e = 0; e < 2; e++) {   // (there were 2 envelopes)
        float& cell = m.matrix[(scModulation::SRC_ENV + e) * MOD_TARGETS + kAmp];
        if(std::abs(cell) < 1e-4f) continue;
        if(!found && e < m.envCount) {
            const auto E = m.envValues(e);
            ph.ampA.set(E.a); ph.ampD.set(E.d); ph.ampS.set(E.s); ph.ampR.set(E.r);
            ph.ampCA.set(E.ca); ph.ampCD.set(E.cd); ph.ampCR.set(E.cr);
            ph.drone.set(false);
            found = true;
        }
        cell = 0.0f;   // now a route to Amp sets each grain's level
    }
}

void scGrainBoxPoly::migrateOldLfos(Playhead& ph, const ofJson& j) {
    static const char* names[7] = {"Pos", "Dur", "Pitch", "Amp", "Pan", "TrRt", "Cut"};
    static const float oldMax[7] = {1.0f, 1.0f, 48.0f, 1.0f, 2.0f, 16.0f, 8.0f};
    std::string sfx = ph.sfx;
    std::replace(sfx.begin(), sfx.end(), ' ', '_');
    auto num = [&](const std::string& base, float fallback) {
        const std::string k = base + sfx;
        if(j.contains(k)) {
            if(j[k].is_number()) return j[k].get<float>();
            if(j[k].is_array() && !j[k].empty() && j[k][0].is_number()) return j[k][0].get<float>();
            if(j[k].is_string()) return ofToFloat(j[k].get<std::string>());
        }
        // playhead 1's legacy keys
        if(ph.index == 0) {
            std::string lk = base;
            if(lk.rfind("LFO", 0) == 0) lk = "lfo" + lk.substr(3);
            if(j.contains(lk) && j[lk].is_number()) return j[lk].get<float>();
        }
        return fallback;
    };
    auto set = [&](const std::string& key, const ofJson& v) {
        if(const auto* a = findPublishableEditorParameter(key)) if(a->loadValue) a->loadValue(v);
    };
    auto& m = *ph.mod;
    int li = 0;
    for(int t = 0; t < 7 && li < MOD_LFOS; t++) {
        const float str = num(std::string("LFOStr") + names[t], 0.0f);
        if(str <= 1e-6f) continue;
        const float speed = num(std::string("LFOSpeed") + names[t], 1.0f);   // cycles per bar
        const int shape = (int)std::round(num(std::string("LFOShape") + names[t], 0.0f));
        const std::string L = "LFO" + ofToString(li + 1) + "_";
        set(L + "Sync" + sfx, true);
        set(L + "Beats" + sfx, 4.0f / std::max(1.0f / 128.0f, speed));
        set(L + "Phase" + sfx, num(std::string("LFOPhase") + names[t], 0.0f));
        set(L + "Steps" + sfx, (int)std::round(num(std::string("LFOQuant") + names[t], 0.0f)));
        // 0 sin 1 tri 2 saw 3 inverse saw 4 random steps 5 random curve
        set(L + "Round" + sfx, shape == 1 || shape == 2 || shape == 3 ? 0.0f : 0.5f);
        set(L + "Skew" + sfx, shape == 2 ? 1.0f : shape == 3 ? -1.0f : 0.0f);
        set(L + "Noise" + sfx, shape >= 4);
        set(L + "S&H" + sfx, shape == 4 ? std::max(1.0f / 128.0f, speed) / 4.0f * 4.0f : 0.0f);
        // the old LFO added 0..Str; now -1..1 x amount x range: half the
        // strength, in the target's units (Cut: octaves -> semitones)
        const int target = t == 5 ? 5 : t;
        float amount = str * (t == 6 ? 12.0f : 1.0f) * 0.5f / kModRange[target];
        if(t == 4) amount = str * 0.5f / kModRange[4];
        m.matrix[li * MOD_TARGETS + target] = ofClamp(amount, -1.0f, 1.0f);
        (void)oldMax;
        li++;
    }
    m.lfoCount = li;
}

// The rest of scGrainBoxPoly's member functions, by subject (same translation unit)
#include "scGrainBoxPolyWindow.inl"
#include "scGrainBoxPolyPresets.inl"
#include "scGrainBoxPolySample.inl"
