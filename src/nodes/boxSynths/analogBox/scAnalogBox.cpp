#include "../../../audio/scSynthControlBatch.h"
#include "scBoxWindow.h"
#include "../shared/scDroneMode.h"
#include "../../../audio/scFxRouting.h"
//
//  scAnalogBox.cpp
//  ofxOceanodeSuperCollider
//

#include "scAnalogBox.h"
#include "../shared/scGlobalPitch.h"
#include "../../../ui/scEnvelopeCurve.h"
#include "../../../ui/scTypedValue.h"
#include "ofxOceanodeShared.h"
#include "../../../ofxOceanodeSuperColliderConfig.h"
#include "../shared/scSynthdefIndex.h"
#include "ofxSCServer.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <filesystem>
#include <numeric>
#include <random>

namespace {
bool liveControlBus(ofxSCServer* s, ofxSCBus* b) {
    return s && b && b->index >= 0 && b->index < (int)s->controlBusses.size() && s->controlBusses[b->index] == b;
}
bool liveAudioBus(ofxSCServer* s, ofxSCBus* b) {
    return s && b && b->index >= 0 && b->index < (int)s->audioBusses.size() && s->audioBusses[b->index] == b;
}
std::vector<float> expand(const std::vector<float>& v, int n, float fallback = 0.0f) {
    if(v.empty()) return std::vector<float>(n, fallback);
    std::vector<float> out(v);
    out.resize(n, v.back());
    return out;
}
float first(const std::vector<float>& v, float fallback = 0.0f) { return v.empty() ? fallback : v[0]; }

// ── Palette (GrainBox's) ─────────────────────────────────────────────────────
namespace pal {
const ImU32 canvas     = IM_COL32( 11,  12,  14, 255);
const ImU32 border     = IM_COL32( 46,  50,  58, 255);
const ImU32 grid       = IM_COL32(255, 255, 255,  14);
const ImU32 gridStrong = IM_COL32(255, 255, 255,  34);
const ImU32 header     = IM_COL32( 30,  32,  38, 255);
const ImU32 headerText = IM_COL32(205, 205, 215, 255);
const ImU32 textDim    = IM_COL32(150, 150, 160, 255);
const ImU32 accent     = IM_COL32(150, 165, 255, 255);   // periwinkle
const ImU32 envAmp     = IM_COL32(150, 165, 255, 235);
const ImU32 envMod     = IM_COL32(236, 178,  96, 235);
const ImU32 osc[6]     = {IM_COL32(150, 165, 255, 255), IM_COL32(236, 178, 96, 255), IM_COL32(96, 200, 176, 255),
                          IM_COL32(228, 122, 146, 255), IM_COL32(170, 208, 112, 255), IM_COL32(186, 146, 232, 255)};
}

// ── Routing ──────────────────────────────────────────────────────────────────
const char* kTargets[scAnalogBox::NUM_TARGETS] = {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise",
                                                  "Cutoff", "Reso", "Drive", "Filter Fb", "Amp", "Pan",
                                                  "F2 Cutoff", "F2 Reso", "F3 Cutoff", "F3 Reso", "F4 Cutoff", "F4 Reso"};
// amount 1: the control's whole span (pitches: 48 st); kTargetLegacy, the ranges older saves used
const float kTargetRange[scAnalogBox::NUM_TARGETS] = {48, 48, 1, 2, 1, 4, 1, 140, 1, 36, 1, 1, 1, 140, 1, 140, 1, 140, 1};
const float kTargetLegacy[scAnalogBox::NUM_TARGETS] = {24, 24, 0.5f, 1, 0.5f, 2, 1, 48, 1, 24, 1, 1, 1, 48, 1, 48, 1, 48, 1};
const char* kTargetUnit[scAnalogBox::NUM_TARGETS] = {"st", "st", "", "", "", "cycles", "", "st", "", "dB", "", "", "of the width",
                                                     "st", "", "st", "", "st", ""};

const std::vector<const char*> kFilterModes = {"SVF 12 dB", "SVF 24 dB", "Ladder 12 dB", "Ladder 24 dB", "Comb"};
const std::vector<const char*> kFilterTypes = {"Low pass", "Band pass", "High pass", "Notch"};
const std::vector<const char*> kCombTypes = {"Feedback +", "Feedback -", "Feedforward +", "Feedforward -"};
constexpr int kComb = 4;

// ── MorphOsc's shape (OceanodeAnalog.cpp / ModLfo), for the window ──────────
double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
double lin(double x, double a, double b, double c, double d) { return b == a ? c : c + (x - a) / (b - a) * (d - c); }
double customPow(double v, double amt) {
    const double k1 = 2.0 * amt * 0.99999, k2 = k1 / ((-amt * 0.999999) + 1.0);
    return v * (k2 + 1.0) / std::max(k2 * std::fabs(v) + 1.0, 1e-6);
}
float morphShape(double ph, double skew, double round, double pw, bool centered) {
    pw = clampd(pw, 0.001, 1.0);
    skew = clampd(skew, -1.0, 1.0);
    const double midpoint = clampd(lin(skew, -1, 1, 1, 0), 0, 1);
    double w;
    if(pw < 0.5){
        w = centered ? clampd(lin(ph, clampd(0.5 - pw, 0, 1), clampd(0.5 + pw, 0, 1), 0, 1), 0, 1)
                     : clampd(lin(ph, 0, std::min(std::max(pw * 2, 1e-7), 1.0), 0, 1), 0, 1);
        if(w >= 0.99999) w = 0;   // after the window: rests at the cycle's start
    }else if(pw >= 0.99999) w = midpoint;
    else{
        const double leftMax = clampd(lin(1 - pw, 0, 0.5, 0, midpoint), 0, 1), rightMin = clampd(lin(pw, 0.5, 1, midpoint, 1), 0, 1);
        w = ph < midpoint ? clampd(lin(ph, 0, std::max(leftMax, 1e-7), 0, midpoint), 0, midpoint)   // held at the peak between
                          : clampd(lin(ph, std::min(rightMin, 1 - 1e-7), 1, midpoint, 1), midpoint, 1);
    }
    const double th = clampd(0.5 - skew * 0.5, 0, 1);
    w = w >= th ? clampd(lin(w, std::min(th, 1 - 1e-7), 1, 0.5, 1), 0.5, 1) : clampd(lin(w, 0, std::max(th, 1e-7), 0, 0.5), 0, 0.5);
    double s;
    const double cosRaw = std::cos(w * TWO_PI + PI);
    if(round >= 1.0) s = (w >= 0.25 && w < 0.75) ? 1.0 : 0.0;
    else if(round >= 0.5) s = clampd((customPow(cosRaw, (round - 0.5) * 2.0) + 1.0) * 0.5, 0, 1);
    else{
        const double tri = std::max(0.0, 1.0 - std::fabs(2.0 * w - 1.0)), cm = clampd((cosRaw + 1.0) * 0.5, 0, 1);
        s = tri + (cm - tri) * (round / 0.5);
    }
    return (float)(s * 2.0 - 1.0);
}

// ── AnalogFilter's response (its analog prototypes; the comb's delay), at f ─
std::complex<float> filterH(int mode, int type, float f, float fc, float res) {
    if(mode == kComb){
        // one period of fc; feedback: peaks on the harmonics (-: odd ones of fc / 2)
        const float g = (type == 1 || type == 3 ? -1.0f : 1.0f) * res * 0.995f;
        const std::complex<float> e = std::polar(1.0f, -2.0f * (float)M_PI * f / std::max(1.0f, fc));
        if(type <= 1) return (1.0f - 0.75f * res) / (1.0f - g * e);
        return (1.0f + g * e) / (1.0f + 0.5f * res);
    }
    const std::complex<float> s(0.0f, f / std::max(1.0f, fc));
    std::complex<float> h;
    auto svf = [&](float k, int t){
        const std::complex<float> d = s * s + k * s + 1.0f;
        switch(t){
            case 0: return 1.0f / d;
            case 1: return (k * s) / d;
            case 2: return (s * s) / d;
            default: return (s * s + 1.0f) / d;
        }
    };
    const std::complex<float> G = 1.0f / (1.0f + s);
    if(mode == 0) h = svf(std::max(0.005f, 2.0f * (1.0f - res)), type);
    else if(mode == 1) h = svf(1.8478f, type) * svf(std::max(0.005f, 0.7654f * 2.0f * (1.0f - res)), type);
    else if(mode == 2){
        const float k = res * res * 24.0f;
        const std::complex<float> u = 1.0f / (1.0f + k * G * G);
        const std::complex<float> y1 = G * u, y2 = G * G * u;
        switch(type){
            case 0: h = y2 * (1.0f + k); break;
            case 1: h = 2.0f * (y1 - y2) * std::sqrt(1.0f + k * k * 0.25f); break;
            case 2: h = u - 2.0f * y1 + y2; break;
            default: h = y2 + (u - 2.0f * y1 + y2); break;
        }
    }else{
        const float k = res * 4.2f;
        const std::complex<float> u = 1.0f / (1.0f + k * G * G * G * G);
        const std::complex<float> y1 = G * u, y2 = G * y1, y3 = G * y2, y4 = G * y3;
        const std::complex<float> hp = u - 4.0f * y1 + 6.0f * y2 - 4.0f * y3 + y4;
        switch(type){
            case 0: h = y4 * (1.0f + 0.5f * k); break;
            case 1: h = 4.0f * (y2 - 2.0f * y3 + y4) / (1.0f + 0.6f * k); break;
            case 2: h = hp; break;
            default: h = y4 - hp; break;
        }
    }
    return h;
}
float filterDb(int mode, int type, float f, float fc, float res) {
    return 20.0f * std::log10(std::max(1e-6f, std::abs(filterH(mode, type, f, fc, res))));
}
}

// ════════════════════════════════════════════════════════════════════════════
// Setup
// ════════════════════════════════════════════════════════════════════════════

scAnalogBox::scAnalogBox(std::vector<serverManager*> s) : scNode("analogBox"), servers(std::move(s)) {
    description = "Polyphonic subtractive synth. Up to 6 band-limited morphing oscillators (the LFOs' width / skew / "
                  "round shape at audio rate) with sync and FM, noise, ring, an SVF or ladder filter (2 / 4 poles, "
                  "drive, saturation, feedback), envelopes, LFOs and a modulation matrix, spread over the speakers, "
                  "then sine shaper, saturation, ring mod, chorus, EQ, echo and reverb. Show opens the editor; "
                  "right-click a control there to publish or modulate it.";
}

scAnalogBox::~scAnalogBox() {
    scGlobalPitch::unfollow(this);
    listeners.unsubscribeAll();
    for(auto& [server, st] : states) freeAll(server, st);
    states.clear();
}

void scAnalogBox::setup() {
    addOnToggle();   // On switch in the node bar (scNode.h)
    scGlobalPitch::follow(this, true, [this](){ for(auto& [server, st] : states) sendPitch(st); });
    timeline.setup(this, [this](const std::string& k){ publish(k); }, [this](const std::string& k){ unpublish(k); },
                   [this](){ return publishedKeys; });
    auto vec = [](ofParameter<std::vector<float>>& p, const std::string& name, float def, float lo, float hi) {
        p.set(name, {def}, {lo}, {hi});
    };
    // While a snapshot applies, these only mark their part: morphChanged sends
    // each once (oscillators, filters, parts and stages it sends anyway)
    auto toGate = [this]() { if(snaps.morph.applying()){ gateDirty = true; return; } forStates([this](ofxSCServer*, ServerState& st){ sendGate(st,true); }); };
    auto toPitch = [this]() { if(snaps.morph.applying()){ pitchDirty = true; return; } forStates([this](ofxSCServer*, ServerState& st){ sendPitch(st); }); };
    auto toAmp = [this]() { if(snaps.morph.applying()){ ampDirty = true; return; } forStates([this](ofxSCServer*, ServerState& st){ sendAmp(st); }); };
    auto toSpread = [this]() { if(snaps.morph.applying()){ spreadDirty = true; return; } forStates([this](ofxSCServer*, ServerState& st){ sendSpread(st); }); };
    auto toFilter = [this]() { if(snaps.morph.applying()) return; forStates([this](ofxSCServer*, ServerState& st){ sendFilter(st); }); };
    auto toOsc = [this](int k) { return [this, k]() { if(snaps.morph.applying()) return; forStates([this, k](ofxSCServer*, ServerState& st){ sendOsc(st, k); }); }; };
    auto toAllOsc = [this]() { if(snaps.morph.applying()) return; forStates([this](ofxSCServer*, ServerState& st){ for(int k = 0; k < MAX_OSCS; k++) sendOsc(st, k); }); };
    auto toParts = [this]() { if(snaps.morph.applying()) return; forStates([this](ofxSCServer* sv, ServerState& st){ updateParts(sv, st); }); };

    // ── The node ─────────────────────────────────────────────────────────────
    addParameter(showWindow.set("Show", false));
    addParameter(voices.set("Voices", 4, 1, MAX_VOICES));
    addParameter(outChannels.set("Channels", 2, 1, MAX_VOICES));
    // Gate (levels: a gate rising to 0.2 plays at 0.2), Pitch: Oceanode values or audio cables
    gateIn.attach(addParameter(gate.set("Gate", {0.0f}, {0.0f}, {1.0f})), availableInputs, [this](){ refreshOutputs(); });
    pitchIn.attach(addParameter(pitch.set("Pitch", {48.0f}, {0.0f}, {127.0f})), availableInputs, [this](){ refreshOutputs(); });
    noteInputs.add(gateIn.handle, gate);
    noteInputs.add(pitchIn.handle, pitch);
    noteInputs.enable(this, [this](){ for(auto& [server, st] : states) if(st.created && st.gateS) return true; return false; });
    addParameter(master.set("Master", 0.7f, 0.0f, 1.0f));
    addParameter(resetLFOs.set("Reset"));
    scNode::addOutput("Out");

    // ── Voices onto the speakers ─────────────────────────────────────────────
    spreadMode.set("Placement", 0, 0, 2);                reg(spreadMode, toSpread);
    spreadWidth.set("Spread", 1.0f, 0.0f, 1.0f);         reg(spreadWidth, toSpread);
    spreadCenter.set("Spread Center", 0.0f, -1.0f, 1.0f); reg(spreadCenter, toSpread);
    panP.set("Pan", {0.5f}, {0.0f}, {1.0f});             reg(panP, toSpread);
    spreadLayout.set("Speaker Layout", 0, 0, 1);         reg(spreadLayout, toSpread);

    // ── Gate, amp envelope, pitch ────────────────────────────────────────────
    drone.set("Drone", false);                      reg(drone, [this]() { sendEnvMode(true); });
    extraVoices.set("Extra Voices", true);                 reg(extraVoices, [](){});   // (update() rebuilds at the new pool size)
    velSens.set("Vel Sens", 0.5f, 0.0f, 1.0f);             reg(velSens, toAmp);
    glide.set("Glide", 0.0f, 0.0f, 2.0f);                  reg(glide, toPitch);
    vec(transpose, "Transpose", 0, -48, 48);               reg(transpose, toPitch);
    vec(detune, "Detune", 0, 0, 1);                        reg(detune, toPitch);
    vibRate.set("Vib Rate", 5.0f, 0.0f, 20.0f);            reg(vibRate, toPitch);
    vibRand.set("Vib Rate Random", 0.0f, 0.0f, 1.0f);      reg(vibRand, toPitch);
    vibAmt.set("Vib Amount", 0.0f, 0.0f, 2.0f);            reg(vibAmt, toPitch);
    drift.set("Drift", 0.1f, 0.0f, 1.0f);                  reg(drift, toAllOsc);

    // ── Oscillators: as many as Oscillators says ─────────────────────────────
    oscCount.set("Oscillators", 2, 1, MAX_OSCS);           reg(oscCount, [this, toParts]() { toParts(); });
    for(int k = 0; k < MAX_OSCS; k++){
        Osc& O = osc[k];
        const std::string p = "Osc" + ofToString(k + 1) + " ";
        O.oct.set(p + "Octave", 0, -4, 4);                  reg(O.oct, toOsc(k));
        O.channelDetune.set(p + "Channel Detune", 0.0f, -100.0f, 100.0f); reg(O.channelDetune, toOsc(k));
        O.semi.set(p + "Semi", 0.0f, -24.0f, 24.0f);        reg(O.semi, toOsc(k));
        O.fine.set(p + "Fine", k == 1 ? 7.0f : 0.0f, -100.0f, 100.0f); reg(O.fine, toOsc(k));
        O.ratio.set(p + "Ratio", 1.0f, 0.125f, 16.0f);      reg(O.ratio, toOsc(k));
        vec(O.level, p + "Level", k == 0 ? 0.6f : 0.4f, 0, 1); reg(O.level, toOsc(k));
        // 1 and 2: saws (2 a little sharp), the others squares
        O.skew.set(p + "Skew", k < 2 ? 1.0f : 0.0f, -1.0f, 1.0f); reg(O.skew, toOsc(k));
        O.round.set(p + "Round", k < 2 ? 0.0f : 1.0f, 0.0f, 1.0f); reg(O.round, toOsc(k));
        O.width.set(p + "Width", 0.5f, 0.0f, 1.0f);         reg(O.width, toOsc(k));
        O.centered.set(p + "Centered", true);               reg(O.centered, toOsc(k));
        O.sync.set(p + "Sync", false);                      reg(O.sync, toOsc(k));
        vec(O.fm, p + "FM", 0, 0, 4);                       reg(O.fm, toOsc(k));
        O.fmFrom.set(p + "FM From", 0, 0, MAX_OSCS);        reg(O.fmFrom, toOsc(k));
        O.noise.set(p + "Noise", 0.0f, 0.0f, 1.0f);         reg(O.noise, toOsc(k));
    }
    vec(noiseLevel, "Noise", 0, 0, 1);                      reg(noiseLevel, [this, toParts]() { toParts(); });
    noiseColor.set("Noise Color", 0.0f, -1.0f, 1.0f);       reg(noiseColor, [this]() { forStates([this](ofxSCServer*, ServerState& st){ sendNoise(st); }); });
    vec(ringLevel, "Ring", 0, 0, 1);                        reg(ringLevel, [this, toParts]() { toParts(); });

    // ── Filter ───────────────────────────────────────────────────────────────
    filterOn.set("Filter On", true);                        reg(filterOn, toFilter);
    fMode.set("Filter Mode", 3, 0, kComb);                      reg(fMode, toFilter);
    fType.set("Filter Type", 0, 0, 3);                      reg(fType, toFilter);
    vec(cutoff, "Cutoff", 84, 0, 140);                      reg(cutoff, toFilter);
    vec(res, "Resonance", 0.25f, 0, 1);                     reg(res, toFilter);
    keyTrack.set("Key Track", 0.5f, 0.0f, 1.0f);            reg(keyTrack, toFilter);
    fDrive.set("Filter Drive", 0.0f, 0.0f, 36.0f);          reg(fDrive, toFilter);
    fSat.set("Filter Saturation", 0.3f, 0.0f, 1.0f);        reg(fSat, toFilter);
    fFeedback.set("Filter Feedback", 0.0f, 0.0f, 1.0f);     reg(fFeedback, toFilter);
    hpf.set("HPF", 10.0f, 10.0f, 2000.0f);                  reg(hpf, toFilter);
    fLevel.set("Filter Level", 1.0f, 0.0f, 2.0f);           reg(fLevel, toFilter);
    // more filters, added at will: in series (each into the next) or in parallel (summed)
    filterCount.set("Filters", 1, 1, MAX_FILTERS);          reg(filterCount, toParts);
    filterRouting.set("Filter Routing", 0, 0, 1);          reg(filterRouting, toFilter);
    for(int k = 0; k < MAX_FILTERS - 1; k++){
        auto& f = moreF[k];
        const std::string p = "F" + ofToString(k + 2) + " ";
        f.on.set(p + "On", true);                            reg(f.on, toFilter);
        f.mode.set(p + "Mode", 0, 0, kComb);                 reg(f.mode, toFilter);
        f.type.set(p + "Type", 1, 0, 3);                     reg(f.type, toFilter);
        vec(f.cutoff, p + "Cutoff", 96, 0, 140);             reg(f.cutoff, toFilter);
        vec(f.res, p + "Resonance", 0.3f, 0, 1);             reg(f.res, toFilter);
        f.keyTrack.set(p + "Key Track", 0.5f, 0.0f, 1.0f);   reg(f.keyTrack, toFilter);
        f.drive.set(p + "Drive", 0.0f, 0.0f, 36.0f);         reg(f.drive, toFilter);
        f.sat.set(p + "Saturation", 0.0f, 0.0f, 1.0f);       reg(f.sat, toFilter);
        f.feedback.set(p + "Feedback", 0.0f, 0.0f, 1.0f);    reg(f.feedback, toFilter);
        f.level.set(p + "Level", 1.0f, 0.0f, 2.0f);          reg(f.level, toFilter);
    }

    // ── Effects ──────────────────────────────────────────────────────────────
    auto toStages = [this]() { if(snaps.morph.applying()) return; forStates([this](ofxSCServer* sv, ServerState& st){ if(st.created) updateStages(sv, st); }); };
    auto toStage = [this](int s) { return [this, s]() { if(snaps.morph.applying()){ stageDirty |= 1u << s; return; } sendStageAll(s); }; };
    shaperOn.set("Shaper On", false);                       reg(shaperOn, toStages);
    shaperDrive.set("Shaper Drive", 2.0f, 0.0f, 20.0f);     reg(shaperDrive, toStage(StShaper));
    shaperMix.set("Shaper Mix", 1.0f, 0.0f, 1.0f);          reg(shaperMix, toStage(StShaper));
    satOn.set("Saturation On", false);                      reg(satOn, toStages);
    satDrive.set("Saturation Drive", 6.0f, 0.0f, 36.0f);    reg(satDrive, toStage(StSat));
    satBias.set("Saturation Bias", 0.0f, 0.0f, 1.0f);       reg(satBias, toStage(StSat));
    satTone.set("Saturation Tone", 20000.0f, 500.0f, 20000.0f); reg(satTone, toStage(StSat));
    satOutput.set("Saturation Output", 0.0f, -24.0f, 12.0f); reg(satOutput, toStage(StSat));
    satMix.set("Saturation Mix", 1.0f, 0.0f, 1.0f);         reg(satMix, toStage(StSat));
    ringFxOn.set("Ring Mod On", false);                     reg(ringFxOn, toStages);
    ringFreq.set("Ring Mod Freq", 440.0f, 0.1f, 15000.0f);  reg(ringFreq, toStage(StRing));
    ringSpread.set("Ring Mod Spread", 0.0f, 0.0f, 12.0f);   reg(ringSpread, toStage(StRing));
    ringMix.set("Ring Mod Mix", 0.5f, 0.0f, 1.0f);          reg(ringMix, toStage(StRing));
    chorusOn.set("Chorus On", false);                       reg(chorusOn, toStages);
    shiftOn.set("Freq Shift On", false);                    reg(shiftOn, toStages);
    shiftHz.set("Freq Shift", 50.0f, -2000.0f, 2000.0f);   reg(shiftHz, toStage(StShift));
    shiftSpread.set("Freq Shift Spread", 0.0f, 0.0f, 50.0f); reg(shiftSpread, toStage(StShift));
    shiftBoth.set("Freq Shift Both", false);               reg(shiftBoth, toStage(StShift));
    shiftFeed.set("Freq Shift Feedback", 0.0f, 0.0f, 0.95f); reg(shiftFeed, toStage(StShift));
    shiftDelay.set("Freq Shift Delay", 0.0f, 0.0f, 2.0f);  reg(shiftDelay, toStage(StShift));
    shiftTone.set("Freq Shift Tone", 12000.0f, 200.0f, 20000.0f); reg(shiftTone, toStage(StShift));
    shiftMix.set("Freq Shift Mix", 1.0f, 0.0f, 1.0f);      reg(shiftMix, toStage(StShift));
    chorusRate.set("Chorus Rate", 0.6f, 0.01f, 10.0f);      reg(chorusRate, toStage(StChorus));
    chorusDepth.set("Chorus Depth", 3.0f, 0.0f, 20.0f);     reg(chorusDepth, toStage(StChorus));
    chorusDelay.set("Chorus Delay", 8.0f, 1.0f, 40.0f);     reg(chorusDelay, toStage(StChorus));
    chorusSpread.set("Chorus Spread", 0.5f, 0.0f, 1.0f);    reg(chorusSpread, toStage(StChorus));
    chorusMix.set("Chorus Mix", 0.5f, 0.0f, 1.0f);          reg(chorusMix, toStage(StChorus));
    eqOn.set("EQ On", false);                               reg(eqOn, toStages);
    {
        const char* names[5] = {"Low", "Lo Mid", "Mid", "Hi Mid", "High"};
        const float freqs[5] = {80, 250, 1000, 4000, 12000};
        for(int b = 0; b < 5; b++){
            const bool shelf = scEQEditor::isShelf(b);
            eqGain[b].set(std::string("EQ ") + names[b], 0.0f, -24.0f, 24.0f);
            eqFreq[b].set(std::string("EQ ") + names[b] + " Freq", freqs[b], 20.0f, 20000.0f);
            eqShape[b].set(std::string("EQ ") + names[b] + (shelf ? " Slope" : " Q"), 1.0f, 0.1f, shelf ? 4.0f : 20.0f);
            for(auto* p : {&eqGain[b], &eqFreq[b], &eqShape[b]}) reg(*p, toStage(StEq));
        }
    }
    echoOn.set("Echo On", false);             reg(echoOn, toStages);
    echoDelay.set("Echo Delay", 0.375f, 0.005f, 4.0f);
    echoBeats.set("Echo Sync", true);
    echoBeatVal.set("Echo Beats", 0.75f, 0.0625f, 4.0f);
    echoFeed.set("Echo Feed", 0.45f, 0.0f, 0.98f);
    echoCutoff.set("Echo Cutoff", 84.0f, 12.0f, 130.0f);
    echoResonance.set("Echo Resonance", 0.2f, 0.0f, 0.9f);
    echoFilter.set("Echo Filter", 0, 0, 3);
    echoPingPong.set("Echo Ping-pong", 0.5f, 0.0f, 1.0f);
    echoMix.set("Echo Mix", 0.3f, 0.0f, 1.0f);
    for(auto* p : {&echoDelay, &echoBeatVal, &echoFeed, &echoCutoff, &echoResonance, &echoPingPong, &echoMix}) reg(*p, toStage(StEcho));
    reg(echoBeats, toStage(StEcho));
    reg(echoFilter, toStage(StEcho));
    // the combos' names (published: dropdowns); FM From and the filter types follow the sound (syncDropdowns)
    dropdowns.set(spreadMode.getEscapedName(), {"Spread", "Channels", "Manual"});
    dropdowns.set(spreadLayout.getEscapedName(), {"Ring", "Line"});

    dropdowns.set(filterRouting.getEscapedName(), {"Series", "Parallel"});
    dropdowns.set(echoFilter.getEscapedName(), {"LowPass", "HighPass", "BandPass", "PeakEQ"});
    for(int k = 0; k < MAX_FILTERS; k++) dropdowns.set(filterRef(k).mode->getEscapedName(), kFilterModes);
    syncDropdowns();
    rvbOn.set("Reverb On", false);            reg(rvbOn, toStages);
    rvbMix.set("Reverb Mix", 0.3f, 0.0f, 1.0f);
    rvbDecay.set("Reverb Decay", 3.0f, 0.05f, 30.0f);
    rvbSize.set("Reverb Size", 30.0f, 0.0f, 60.0f);
    rvbPredelay.set("Reverb Predelay", 20.0f, 0.0f, 500.0f);
    rvbLate.set("Reverb Late", 0.8f, 0.0f, 1.0f);
    rvbSpread.set("Reverb Spread", 0.15f, -1.0f, 1.0f);
    rvbLowpass.set("Reverb Lowpass", 10000.0f, 20.0f, 20000.0f);
    rvbHiDamp.set("Reverb Hi Damp", 6.0f, 0.0f, 60.0f);
    rvbLoDamp.set("Reverb Lo Damp", 0.0f, 0.0f, 60.0f);
    rvbModRate.set("Reverb Mod Rate", 0.2f, 0.001f, 20.0f);
    rvbSpin.set("Reverb Spin", 1.0f, 0.0f, 20.0f);
    rvbWander.set("Reverb Wander", 0.25f, 0.0f, 20.0f);
    for(auto* p : {&rvbMix, &rvbDecay, &rvbSize, &rvbPredelay, &rvbLate, &rvbSpread, &rvbLowpass,
                   &rvbHiDamp, &rvbLoDamp, &rvbModRate, &rvbSpin, &rvbWander}) reg(*p, toStage(StRvb));

    // ── Snapshots ────────────────────────────────────────────────────────────
    // (scSnapshots: the parameters act through their own listeners)
    snaps.setupParameters();
    for(auto* p : {&snaps.snapshotP, &snaps.morphAP, &snaps.morphBP, &snaps.morphCurveP, &snaps.morphSwitchP}) reg(*p, [](){});
    for(auto* p : {&snaps.morphP, &snaps.morphTimeP}) reg(*p, [](){});
    for(auto* p : {&snaps.morphBeatsP, &snaps.morphGlideP}) reg(*p, [](){});

    // ── The shared modulation ───────────────────────────────────────────────
    {
        scModulation::Host h;
        h.node = this;
        h.voiceParamsChanged = [this](){ forStates([this](ofxSCServer*, ServerState& st){ sendPitch(st); for(int k=0;k<oscs();++k) sendOsc(st,k); sendNoise(st); sendFilter(st); sendAmp(st); }); };
        h.regF = [this](ofParameter<float>& p, std::function<void()> f){ reg(p, f); };
        h.regI = [this](ofParameter<int>& p, std::function<void()> f){ reg(p, f); };
        h.regB = [this](ofParameter<bool>& p, std::function<void()> f){ reg(p, f); };
        h.regV = [this](ofParameter<std::vector<float>>& p, std::function<void()> f){ reg(p, f); };
        h.control = [this](const std::string& k) -> ofAbstractParameter* {
            if(k == gate.getEscapedName()) return nullptr;
            for(auto& c : controls) if(c.key == k) return c.param;
            return nullptr;
        };
        h.publishMenu = [this](const std::string& k){ publishMenu(k); };
        h.publishedUnderline = [this](const std::string& k){ publishedUnderline(k); };
        h.unpublish = [this](const std::string& k){ unpublish(k); };
        h.publishedKeys = [this]() -> const std::vector<std::string>& { return publishedKeys; };
        h.voices = [this](){ return n(); };
        std::vector<scModulation::Target> targets;
        for(int t = 0; t < NUM_TARGETS; t++) targets.push_back({kTargets[t], kTargetRange[t], kTargetUnit[t], false, kTargetLegacy[t]});
        modulation.envelopeStages = true;
        modulation.setup(h, targets, true, true, true);
        for(auto* p : {&glide, &vibRate, &vibRand, &vibAmt, &drift, &noiseColor, &velSens, &hpf}) modulation.addVoiceParam(*p);
        for(auto& o : osc) for(auto* p : {&o.semi,&o.fine,&o.ratio,&o.skew,&o.round,&o.width,&o.noise}) modulation.addVoiceParam(*p);
        for(int k=0;k<MAX_FILTERS;++k){ auto f=filterRef(k); for(auto* p : {f.keyTrack,f.drive,f.sat,f.feedback,f.level}) modulation.addVoiceParam(*p); }
        modulation.lfoCount = 1;
        modulation.envCount = 2;
        modulation.extCount = 0;
        // Env 1 -> Amp (the VCA), Env 2 -> Cutoff (the filter envelope)
        modulation.matrix[SRC_ENV * NUM_TARGETS + TAmp] = 1.0f;
        modulation.matrix[(SRC_ENV + 1) * NUM_TARGETS + TCut] = 0.4f * kTargetLegacy[TCut] / kTargetRange[TCut];   // 19.2 st
        modulation.changed = [this]() { ampDirty = true; };
        auto setControl = [this](const std::string& name, float v){
            for(auto& c : controls) if(c.name == name){ c.load(ofJson(v)); return; }
        };
        setControl("Env1 Attack", 0.005f); setControl("Env1 Decay", 0.4f);
        setControl("Env1 Sustain", 0.75f); setControl("Env1 Release", 0.4f);
        setControl("Env2 Attack", 0.005f); setControl("Env2 Decay", 0.35f);
        setControl("Env2 Sustain", 0.2f); setControl("Env2 Release", 0.4f);
        modulation.targetOfKey = {{pitch.getEscapedName(), TPitch}, {transpose.getEscapedName(), TPitch},
                                  {cutoff.getEscapedName(), TCut}, {res.getEscapedName(), TRes},
                                  {fDrive.getEscapedName(), TDrive}, {fFeedback.getEscapedName(), TFb},
                                  {moreF[0].cutoff.getEscapedName(), TCut2}, {moreF[0].res.getEscapedName(), TRes2},
                                  {moreF[1].cutoff.getEscapedName(), TCut3}, {moreF[1].res.getEscapedName(), TRes3},
                                  {moreF[2].cutoff.getEscapedName(), TCut4}, {moreF[2].res.getEscapedName(), TRes4},
                                  {noiseLevel.getEscapedName(), TNoise}, {panP.getEscapedName(), TPan}};
    }

    // ── Node parameters' listeners ───────────────────────────────────────────
    // While a preset loads, Extra Voices / Drone may still change the pool
    // size: update() rebuilds once, at the final count
    listeners.push(voices.newListener([this](int&) { modulation.voicesChanged(); if(!ofxOceanodeShared::isPresetLoading()) rebuildAll(); }));
    listeners.push(outChannels.newListener([this](int&) { rebuildOutput(); }));
    // The timeline's frame set of a value it already sent timetagged: nothing to do.
    listeners.push(gate.newListener([this, toGate](std::vector<float>& v) {
        if(scScheduling::isBackendSendSuppressed()) return;
        toGate();
    }));
    listeners.push(pitch.newListener([this, toPitch](std::vector<float>&) {
        if(scScheduling::isBackendSendSuppressed()) return;
        toPitch();
        if(allocating()) forStates([this](ofxSCServer*, ServerState& st){ sendGate(st,true,true); });   // the pitches go through the allocator
    }));
    listeners.push(master.newListener([toAmp](float&) { toAmp(); }));
    listeners.push(resetLFOs.newListener([this]() { modulation.resetLfos(); }));

    requireSynthdefs();
    defaultSnap = captureSnapshot();     // what the factory snapshots start from
    {
        scSnapshots::Host h;
        h.folder = "AnalogBox";
        h.title = "AnalogBox";
        h.capture = [this](){ return captureSnapshot(); };
        h.apply = [this](const ofJson& a, const ofJson& b, float t, bool sw){ applyState(a, b, t, sw); };
        h.factory = [this](){ return factorySnapshots(); };
        h.bpm = [this](){ return currentBpm; };
        h.paramMenu = [this](const std::string& k){ publishedUnderline(k); publishMenu(k); };
        for(auto* p : {&shaperOn, &satOn, &ringFxOn, &shiftOn, &chorusOn, &eqOn, &echoOn, &rvbOn})
            snaps.morph.bypass(*p, scMorphPolicies::field(p->getEscapedName(), "controls"));
        snaps.morph.bypass(shiftBoth, scMorphPolicies::field(shiftBoth.getEscapedName(), "controls"));
        for(int k = 0; k < MAX_FILTERS; ++k) {
            auto f = filterRef(k);
            snaps.morph.bypass(*f.on, scMorphPolicies::field(f.on->getEscapedName(), "controls"));
            snaps.morph.neutralDepth(*f.mode,*f.on,"controls");
            snaps.morph.neutralDepth(*f.type,*f.on,"controls");
        }
        for(auto& o : osc) {
            snaps.morph.bypass(o.sync, scMorphPolicies::field(o.sync.getEscapedName(), "controls"));
            snaps.morph.mode(o.fmFrom, MAX_OSCS + 1, scMorphPolicies::field(o.fmFrom.getEscapedName(), "controls"));
            snaps.morph.enabledDepth(o.fmFrom, o.fm,
                scMorphPolicies::field(o.fmFrom.getEscapedName(), "controls"),
                scMorphPolicies::field(o.fm.getEscapedName(), "controls"));
        }
        h.morphChanged = [this]() {
            forStates([this](ofxSCServer* sv, ServerState& st) {
                if(st.created) { updateStages(sv, st);updateParts(sv,st);sendFilter(st);for(int k=0;k<oscs();++k)sendOsc(st,k); }
            });
            flushMorphSends();
        };
        // A snapshot's envelope owns Amp when its matrix routes one there
        ampMorph.setup(snaps.morph, drone, [this](const ofJson& j){
            std::vector<float> m;
            try { if(j.contains("matrix")) m = scModulation::fitMatrix(j["matrix"].get<std::vector<float>>(), NUM_SOURCES, NUM_TARGETS); } catch(...) {}
            int envs = modulation.envCount;
            if(j.contains("envs") && j["envs"].is_number()) envs = j["envs"].get<int>();
            for(int e = 0; e < std::clamp(envs, 0, (int)NUM_ENVS); e++){
                const size_t i = size_t(SRC_ENV + e) * NUM_TARGETS + TAmp;
                if(i < m.size() && std::abs(m[i]) > 1e-4f) return true;
            }
            return false;
        }, [](const ofJson& j){
            const auto sound = scDroneMode::migrated(j);
            return sound.contains("controls") && sound["controls"].contains("Drone") ? sound["controls"]["Drone"] : ofJson();
        });
        h.morphBlocked = [this](const std::string& k) {
            auto it = published.find(k); return it != published.end() && it->second->hasInConnection();
        };
        snaps.morph.mode(echoFilter, 4, scMorphPolicies::field(echoFilter.getEscapedName(), "controls"));
        snaps.setup(h);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Engine: the parts and what they get
// ════════════════════════════════════════════════════════════════════════════

void scAnalogBox::forStates(const std::function<void(ofxSCServer*, ServerState&)>& f) {
    for(auto& [server, st] : states) if(st.created) f(server, st);
}
int scAnalogBox::src(const ServerState& st, int s) const { return modulation.sourceBus(st.server, s); }
int scAnalogBox::mod(const ServerState& st, int t) const { return modulation.targetBus(st.server, t); }

void scAnalogBox::sendVec(ofxSCSynth* s, const std::string& name, const std::vector<float>& v) {
    if(!s) return;
    if(v.size() <= 1) s->setMultiple(name, first(v), n());
    else s->set(name, expand(v, n()));
}

#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
bool scAnalogBox::getTimelineInstrument(ofxOceanodeTimelineInstrument& out) {
    if(!gateIn.handle || !pitchIn.handle) return false;
    out.gate = gateIn.handle.get();
    out.pitch = pitchIn.handle.get();
    out.velocity = nullptr;
    out.voices = nIn();
    return true;
}
#endif

void scAnalogBox::sendGate(ServerState& st, bool notesOnly, bool pitchOnly) {
    auto* s = st.gateS;
    if(!s) return;
    auto inEffect = noteInputs.inEffectNow();   // not a scheduled send: the notes as they stand now
    if(notesOnly && s->isCreated()) {
        scSynthControlBatch update(s,st.server);
        const int count=allocating()?nIn():n();
        update.set(pitchOnly?"pitch":"gate",expand(pitchOnly?pitch.get():gate.get(),count));
        update.send();return;
    }
    if(allocating()){
        // ABGateAlloc<Voices>: the inputs (Voices wide) -> the pool (n() wide)
        const int ni = nIn();
        auto vec = [&](const std::string& name, const std::vector<float>& v, float def){
            if(v.size() <= 1) s->setMultiple(name, first(v, def), ni); else s->set(name, expand(v, ni));
        };
        vec("gate", gate.get(), 0.0f);
        vec("velocity", {1.0f}, 1.0f); // Gate carries note velocity.
        vec("pitch", pitch.get(), 48.0f);
        s->set("out", st.gateBus ? st.gateBus->index : 0);
        s->set("pitchout", st.poolPitch ? st.poolPitch->index : 0);
        s->set("vel", src(st, SRC_VEL));
        s->set("rnd", src(st, SRC_RND));
        const int gb = gateIn.bus(st.server), pb = pitchIn.bus(st.server);
        if(gb >= 0){ s->set("gate_sel", 1.0f); s->mapan("gate_ar", gb, ni); } else s->set("gate_sel", 0.0f);
        s->set("vel_sel", 0.0f);
        if(pb >= 0){ s->set("pitch_sel", 1.0f); s->mapan("pitch_ar", pb, ni); } else s->set("pitch_sel", 0.0f);
        return;
    }
    sendVec(s, "gate", gate.get());
    sendVec(s, "velocity", {1.0f});
    s->set("drone", ampMorph.gateDrone() ? 1.0f : 0.0f);
    s->set("out", st.gateBus ? st.gateBus->index : 0);
    s->set("vel", src(st, SRC_VEL));
    s->set("rnd", src(st, SRC_RND));
    const int gb = gateIn.bus(st.server);
    if(gb >= 0){ s->set("gate_sel", 1.0f); s->mapan("gate_ar", gb, n()); }
    else s->set("gate_sel", 0.0f);
    s->set("vel_sel", 0.0f);
}


void scAnalogBox::sendPitch(ServerState& st) {
    auto* s = st.pitchS;
    if(!s) return;
    scSynthControlBatch updates(s,st.server);
    auto vec=[&](const std::string& key,const std::vector<float>& v){ updates.set(key,expand(v,n())); };
    auto inEffect = noteInputs.inEffectNow();
    updates.set("out", st.noteBus ? st.noteBus->index : 0);
    updates.set("mpitch", mod(st, TPitch));
    vec( "pitch", pitch.get());
    const int pb = allocating() ? (st.poolPitch ? st.poolPitch->index : -1) : pitchIn.bus(st.server);   // pooled: the allocator's
    if(pb >= 0){ updates.set("pitch_sel", 1.0f); s->mapan("pitch_ar", pb, n()); }
    else updates.set("pitch_sel", 0.0f);
    updates.set("gtrbus", scGlobalPitch::bus(this, st.server));
    vec( "transpose", transpose.get());
    vec( "detune", detune.get());
    updates.set("glide", modulation.voiceValues(glide));
    updates.set("vibrate", modulation.voiceValues(vibRate));
    updates.set("vibrand", modulation.voiceValues(vibRand));
    updates.set("vibamt", modulation.voiceValues(vibAmt));
    updates.send();
}

void scAnalogBox::sendOsc(ServerState& st, int k) {
    for(auto& bank : st.banks) sendOsc(st, bank, k);
}

void scAnalogBox::sendOsc(ServerState& st, VoiceBank& bank, int k) {
    auto* s = bank.osc[k];
    if(!s) return;
    scSynthControlBatch updates(s,st.server,&bank.oscSent[k]);
    auto vec=[&](const std::string& key,const std::vector<float>& v){ updates.set(key,expand(v,n())); };
    const Osc& O = osc[k];
    updates.set("note", st.noteBus ? st.noteBus->index : 0);
    updates.set("out", bank.mixBus ? bank.mixBus->index : 0);
    updates.set("raw", bank.raw[k] ? bank.raw[k]->index : 0);
    updates.set("freqout", bank.freq[k] ? bank.freq[k]->index : 0);
    updates.set("presence",oscillatorPresence(k));
    updates.set("oct", (float)O.oct.get());
    updates.set("semi", modulation.voiceValues(O.semi));
    auto fine = modulation.voiceValues(O.fine);
    if(bank.offset != 0){
        auto cents = modulation.voiceValues(O.channelDetune);
        for(size_t i=0; i<fine.size(); ++i) fine[i] += bank.offset * cents[i % cents.size()];
    }
    updates.set("fine", fine);
    updates.set("ratio", modulation.voiceValues(O.ratio));
    updates.set("skew", modulation.voiceValues(O.skew));
    updates.set("round", modulation.voiceValues(O.round));
    updates.set("pw", modulation.voiceValues(O.width));
    updates.set("centered", O.centered.get() ? 1.0f : 0.0f);
    updates.set("noise", modulation.voiceValues(O.noise));
    updates.set("drift", modulation.voiceValues(drift));
    updates.set("slave", k > 0 ? 1.0f : 0.0f);
    // hard sync: to oscillator 1's frequency (ABOsc: on / off; ABOscMorph: 0..1, crossfaded)
    updates.set("sync", k > 0 ? snaps.morph.activation(O.sync) : 0.0f);
    updates.set("syncfreq", bank.freq[0] ? bank.freq[0]->index : 0);
    // FM: from any oscillator in use (an earlier one this block, a later one / itself a block late)
    auto fmWeights = snaps.morph.weights(O.fmFrom);
    std::vector<float> fmBuses(MAX_OSCS, bank.raw[k] ? bank.raw[k]->index : 0);
    for(int j=0; j<MAX_OSCS; ++j) {
        if(j < oscs() && bank.raw[j]) fmBuses[j] = bank.raw[j]->index;
        else fmWeights[j+1] = 0;
    }
    updates.set("fmsources", fmBuses);
    updates.set("fmweights", fmWeights);
    vec( "fmamt", snaps.morph.value(O.fm));
    vec( "level", O.level.get());
    updates.set("mslave", mod(st, TSlave)); updates.set("mpw", mod(st, TWidth)); updates.set("mskew", mod(st, TSkew));
    updates.set("mround", mod(st, TRound)); updates.set("mfm", mod(st, TFm));
    updates.send();
}

void scAnalogBox::sendNoise(ServerState& st) {
    for(auto& bank : st.banks) sendNoise(st, bank);
}

void scAnalogBox::sendNoise(ServerState& st, VoiceBank& bank) {
    auto* s = bank.noise;
    if(!s) return;
    scSynthControlBatch updates(s,st.server,&bank.noiseSent);
    auto vec=[&](const std::string& key,const std::vector<float>& v){ updates.set(key,expand(v,n())); };
    updates.set("out", bank.mixBus ? bank.mixBus->index : 0);
    vec( "level", noiseLevel.get());
    updates.set("color", modulation.voiceValues(noiseColor));
    updates.set("mnoise", mod(st, TNoise));
    updates.send();
}

void scAnalogBox::sendRing(ServerState& st) {
    for(auto& bank : st.banks) sendRing(st, bank);
}

void scAnalogBox::sendRing(ServerState& st, VoiceBank& bank) {
    auto* s = bank.ring;
    if(!s) return;
    scSynthControlBatch updates(s,st.server,&bank.ringSent);
    auto vec=[&](const std::string& key,const std::vector<float>& v){ updates.set(key,expand(v,n())); };
    updates.set("a", bank.raw[0] ? bank.raw[0]->index : 0);
    updates.set("b", bank.raw[1] ? bank.raw[1]->index : 0);
    updates.set("out", bank.mixBus ? bank.mixBus->index : 0);
    vec( "level", ringLevel.get());
    updates.send();
}

bool scAnalogBox::vcaOn() const {
    for(int e = 0; e < modulation.envCount; e++)
        if(std::abs(modulation.matrix[(SRC_ENV + e) * NUM_TARGETS + TAmp]) > 1e-4f) return true;
    return false;
}

scAnalogBox::FilterRef scAnalogBox::filterRef(int k) {
    if(k <= 0) return {&filterOn, &fMode, &fType, &cutoff, &res, &keyTrack, &fDrive, &fSat, &fFeedback, &fLevel};
    auto& f = moreF[std::min(k, MAX_FILTERS - 1) - 1];
    return {&f.on, &f.mode, &f.type, &f.cutoff, &f.res, &f.keyTrack, &f.drive, &f.sat, &f.feedback, &f.level};
}

// Filter k: in series from the one before (the first from the mix) into the
// next (the last into the amp); in parallel all from the mix, summed
void scAnalogBox::sendFilterK(ServerState& st, VoiceBank& bank, int k) {
    auto* s = k == 0 ? bank.filter : bank.moreFilters[k - 1];
    if(!s) return;
    scSynthControlBatch updates(s,st.server,&bank.filterSent[k]);
    auto vec=[&](const std::string& key,const std::vector<float>& v){ updates.set(key,expand(v,n())); };
    const int nf = filters();
    auto bus = [](ofxSCBus* b){ return b ? b->index : 0; };
    const bool series = filterRouting.get() == 0;
    updates.set("in", series && k > 0 ? bus(bank.chainBus[k - 1]) : bus(bank.mixBus));
    updates.set("out", series && k < nf - 1 ? bus(bank.chainBus[k]) : bus(bank.filtBus));
    updates.set("note", bus(st.noteBus));
    const FilterRef f = filterRef(k);
    updates.set("on", snaps.morph.activation(*f.on));
    updates.set("mode", (float)f.mode->get());
    updates.set("type", (float)f.type->get());
    vec( "cutoff", f.cutoff->get());
    vec( "res", f.res->get());
    updates.set("keytrack", modulation.voiceValues(*f.keyTrack));
    updates.set("drive", modulation.voiceValues(*f.drive));
    updates.set("sat", modulation.voiceValues(*f.sat));
    updates.set("fb", modulation.voiceValues(*f.feedback));
    updates.set("level", modulation.voiceValues(*f.level));
    updates.set("hpf", k == 0 ? modulation.voiceValues(hpf) : std::vector<float>(n(),10.0f));
    updates.set("vis", st.visBlock ? st.visBlock->index + VIS_CUT : 0);
    updates.set("vison", k == 0 && &bank == &st.banks.front() ? 1.0f : 0.0f);
    static const Target cuts[MAX_FILTERS] = {TCut, TCut2, TCut3, TCut4}, ress[MAX_FILTERS] = {TRes, TRes2, TRes3, TRes4};
    updates.set("mcut", mod(st, cuts[k])); updates.set("mres", mod(st, ress[k]));
    // Drive and Filter Fb modulation: every filter
    updates.set("mdrive", mod(st, TDrive)); updates.set("mfb", mod(st, TFb));
    updates.send();
}

void scAnalogBox::sendFilter(ServerState& st) {
    for(auto& bank : st.banks) for(int k = 0; k < filters(); k++) sendFilterK(st, bank, k);
}

void scAnalogBox::sendAmp(ServerState& st) {
    for(auto& bank : st.banks) sendAmp(st, bank);
}

void scAnalogBox::sendAmp(ServerState& st, VoiceBank& bank) {
    auto* s = bank.amp;
    if(!s) return;
    scSynthControlBatch updates(s,st.server);
    updates.set("in", bank.filtBus ? bank.filtBus->index : 0);
    updates.set("out", bank.voiceBus ? bank.voiceBus->index : 0);
    updates.set("vca", ampMorph.vcaAmount(vcaOn()));
    updates.set("drone", ampMorph.droneAmount());
    updates.set("gate", st.gateBus ? st.gateBus->index : 0);
    updates.set("vel", src(st, SRC_VEL));
    updates.set("velsens", modulation.voiceValues(velSens));
    updates.set("level", master.get());
    updates.set("mamp", mod(st, TAmp));
    updates.send();
}

void scAnalogBox::sendSpread(ServerState& st) {
    for(auto& bank : st.banks) sendSpread(st, bank);
}

void scAnalogBox::sendSpread(ServerState& st, VoiceBank& bank) {
    auto* s = bank.spread;
    if(!s) return;
    scSynthControlBatch updates(s,st.server);
    updates.set("in", bank.voiceBus ? bank.voiceBus->index : 0);
    updates.set("voices", (float)n());
    updates.set("line", spreadLayout.get() == 1 ? 1.0f : 0.0f);
    auto pan = panPositions();
    if(st.banks.size() > 1){
        // The circular layout wraps at one. A line includes both endpoints.
        const bool ring = outChannels.get() > 2 && spreadLayout.get() == 0;
        const float shift = ring ? (bank.offset + 0.5f) * (outChannels.get()-1) / outChannels.get() - 0.5f : bank.offset;
        for(auto& pos : pan) pos += shift;
    }
    updates.set("pan", expand(pan, W, 0.5f));
    updates.set("mpan", mod(st, TPan));
    updates.set("vis", bank.panScratch ? bank.panScratch->index : (st.visBlock ? st.visBlock->index + VIS_PAN : 0));
    updates.send();
}

bool scAnalogBox::noiseWanted() const {
    for(float v : noiseLevel.get()) if(v > 0.0001f) return true;
    return false;
}
bool scAnalogBox::ringWanted() const {
    if(oscs() < 2) return false;
    for(float v : ringLevel.get()) if(v > 0.0001f) return true;
    return false;
}

// The oscillators in use (each in its own slot, in order), the noise and the
// ring while their levels are up: created / freed to match
int scAnalogBox::bankCount() const {
    if(outChannels.get() > 1)
        for(int k = 0; k < oscs(); ++k)
            if(std::abs(osc[k].channelDetune.get()) > 1e-4f) return outChannels.get();
    return 1;
}

void scAnalogBox::releaseBank(ofxSCServer* server, VoiceBank& bank, bool freeNodes) {
    auto drop = [freeNodes](ofxSCSynth* s){
        if(s && freeNodes) s->free();
        delete s;
    };
    for(auto* s : bank.osc) drop(s);
    for(auto& r : bank.retiring) drop(r.synth);
    for(auto* s : bank.moreFilters) drop(s);
    drop(bank.filter); drop(bank.amp); drop(bank.spread);
    drop(bank.noise); drop(bank.ring);
    auto audio = [&](ofxSCBus* b){ if(b && liveAudioBus(server,b)) b->free(); delete b; };
    auto control = [&](ofxSCBus* b){ if(b && liveControlBus(server,b)) b->free(); delete b; };
    audio(bank.mixBus); audio(bank.filtBus); audio(bank.voiceBus);
    for(auto* b : bank.raw) audio(b);
    for(auto* b : bank.chainBus) audio(b);
    for(auto* b : bank.freq) control(b);
    control(bank.panScratch);
}

void scAnalogBox::syncBanks(ServerState& st) {
    auto* server = st.server;
    const int count = bankCount();
    const bool changed = count != (int)st.banks.size();
    while((int)st.banks.size() > count){
        releaseBank(server, st.banks.back(), true);
        st.banks.pop_back();
    }
    st.banks.resize(count);
    bool route = changed;
    for(int i = 0; i < count; ++i){
        auto& bank = st.banks[i];
        bank.offset = count == 1 ? 0.f : float(i) / (count - 1) - 0.5f;
        auto audio = [&](ofxSCBus*& bus, int width){
            if(!bus) bus = new ofxSCBus(RATE_AUDIO, width, server);
            return liveAudioBus(server, bus);
        };
        auto control = [&](ofxSCBus*& bus){
            if(!bus) bus = new ofxSCBus(RATE_CONTROL, W, server);
            return liveControlBus(server, bus);
        };
        // Spread reads W channels. Other audio buses only need the voice pool.
        bool ok = audio(bank.mixBus,n()) && audio(bank.filtBus,n()) && audio(bank.voiceBus,W);
        for(int k=0; ok && k<oscs(); ++k)
            ok = audio(bank.raw[k],n()) && control(bank.freq[k]);
        for(int k=1; ok && k<filters(); ++k) ok = audio(bank.chainBus[k-1],n());
        if(i && ok) ok = control(bank.panScratch);
        if(!ok){
            ofLogError("AnalogBox") << "Not enough server buses for " << count << " channel banks";
            while((int)st.banks.size() > i){
                releaseBank(server, st.banks.back(), true);
                st.banks.pop_back();
            }
            break;
        }
        auto create = [&](ofxSCSynth*& synth, const std::string& name, int slot, auto send){
            if(synth) return;
            synth = new ofxSCSynth(name, server);
            send();
            synth->createAndRun(1, st.groups[slot]->nodeID, true);
        };
        create(bank.filter, def("ABFilter"), SlFilter, [&](){ sendFilterK(st, bank, 0); });
        create(bank.amp, def("ABAmp"), SlAmp, [&](){ sendAmp(st, bank); });
        if(!bank.spread){
            create(bank.spread, "PolyCombSpread" + ofToString(outChannels.get()), SlSpread,
                   [&](){ sendSpread(st, bank); });
            route = true;
        }else if(changed) sendSpread(st, bank);
    }
    if(route) routeChain(st);
}

void scAnalogBox::updateParts(ofxSCServer* server, ServerState& st) {
    if(!st.created) return;
    syncBanks(st);
    for(auto& bank : st.banks) updateBank(st, bank);
}

void scAnalogBox::updateBank(ServerState& st, VoiceBank& bank) {
    auto* server = st.server;
    for(int k = 0; k < MAX_OSCS; k++){
        auto*& s = bank.osc[k];
        if(k < oscs()){
            const bool morph = syncMorphing(k);
            if(!s){
                s = new ofxSCSynth(def(morph ? "ABOscMorph" : "ABOsc"), server);
                bank.oscMorph[k] = morph;
                bank.oscSent[k].clear();
                sendOsc(st, bank, k);
                s->createAndRun(1, st.groups[SlOsc + k]->nodeID, true);
            }else if(bank.oscMorph[k] != morph) swapOsc(server, st, bank, k, morph);   // into a Sync morph
        }else if(s){ s->free(); delete s; s = nullptr; bank.oscSent[k].clear(); bank.oscMorph[k] = false; }
    }
    for(int k = 0; k < oscs(); k++) sendOsc(st, bank, k);    // FM sources may have come or gone
    auto part = [&](ofxSCSynth*& s, Sent& sent, bool wanted, const std::string& defName, std::function<void()> send){
        if(wanted && !s){
            s = new ofxSCSynth(defName, server);
            sent.clear();
            send();
            s->createAndRun(1, st.groups[SlNoise]->nodeID, true);
        }else if(wanted) send();
        else if(s){ s->free(); delete s; s = nullptr; sent.clear(); }
    };
    part(bank.noise, bank.noiseSent, noiseWanted(), def("ABNoise"), [&](){ sendNoise(st, bank); });
    part(bank.ring, bank.ringSent, ringWanted(), def("ABRing"), [&](){ sendRing(st, bank); });
    // filters 2..: after the first, in order (series: each reads the one before)
    for(int k = 1; k < MAX_FILTERS; k++){
        auto*& s = bank.moreFilters[k - 1];
        if(k < filters() && !s){
            s = new ofxSCSynth(def("ABFilter"), server);
            bank.filterSent[k].clear();
            sendFilterK(st, bank, k);
            s->createAndRun(1, st.groups[SlFilter]->nodeID, true);
        }else if(k >= filters() && s){ s->free(); delete s; s = nullptr; bank.filterSent[k].clear(); }
    }
    for(int k=0; k<filters(); ++k) sendFilterK(st, bank, k);
}

// Sync between 0 and 1 (a snapshot morph): oscillator k runs ABOscMorph, two
// MorphOscs (free and synced) crossfaded; held SYNC_SETTLE after the last
// fractional value so the def's 0.03 s lag lands on 0 / 1 first, where ABOsc
// (one MorphOsc, sync on / off) sounds the same. Oscillator 1 never syncs.
bool scAnalogBox::syncMorphing(int k) {
    if(k <= 0 || k >= MAX_OSCS) return false;
    const float a = snaps.morph.activation(osc[k].sync);
    const float now = ofGetElapsedTimef();
    if(a > 1e-4f && a < 1.0f - 1e-4f) syncMorphUntil[k] = now + SYNC_SETTLE;
    return now < syncMorphUntil[k];
}

// Oscillator k's synth swapped for the other def (ABOsc <-> ABOscMorph): the
// new one rises from silence beside the old one (its slot group, after it;
// \fadein) while the old one glides out on \presence's 0.03 s lag and is freed
// SWAP_FADE later. A new synth restarts the oscillator's phase (and its LeakDC,
// drift, sync master), so this is a short crossfade between two phases rather
// than a seamless handover: done once when a Sync morph starts and once after
// it settles (where both defs sound the same).
void scAnalogBox::swapOsc(ofxSCServer* server, ServerState& st, VoiceBank& bank, int k, bool morph) {
    if(!server || !st.groups[SlOsc + k]) return;
    if(auto* old = bank.osc[k]){
        old->set("presence", 0.0f);
        bank.retiring.push_back({old, ofGetElapsedTimef() + SWAP_FADE});
    }
    auto* s = bank.osc[k] = new ofxSCSynth(def(morph ? "ABOscMorph" : "ABOsc"), server);
    bank.oscMorph[k] = morph;
    bank.oscSent[k].clear();
    sendOsc(st, bank, k);                      // its controls, as creation arguments
    s->set("fadein", SWAP_FADE_IN);
    s->createAndRun(1, st.groups[SlOsc + k]->nodeID, true);
}

void scAnalogBox::retireOscs(VoiceBank& bank, bool all) {
    const float now = ofGetElapsedTimef();
    for(auto it = bank.retiring.begin(); it != bank.retiring.end();){
        if(!all && now < it->freeAt){ ++it; continue; }
        if(it->synth){ it->synth->free(); delete it->synth; }
        it = bank.retiring.erase(it);
    }
}

void scAnalogBox::clearSent(ServerState& st) {
    for(auto& bank : st.banks){
        for(auto& c : bank.oscSent) c.clear();
        for(auto& c : bank.filterSent) c.clear();
        bank.noiseSent.clear(); bank.ringSent.clear();
    }
    for(auto& f : st.fx) f.sent.clear();
}

void scAnalogBox::ensureBuses(ofxSCServer* server, ServerState& st) {
    auto audio = [&](ofxSCBus*& b, int channels){
        if(liveAudioBus(server, b)) return;
        delete b;
        b = new ofxSCBus(RATE_AUDIO, channels, server);
        if(!liveAudioBus(server, b)){ b->free(); delete b; b = nullptr; }
    };
    auto control = [&](ofxSCBus*& b, int channels){
        if(liveControlBus(server, b)) return;
        delete b;
        b = new ofxSCBus(RATE_CONTROL, channels, server);
        if(!liveControlBus(server, b)){ b->free(); delete b; b = nullptr; }
    };
    st.server = server;
    ofxSCBus* oldGate = st.gateBus;
    audio(st.gateBus, W); audio(st.poolPitch, W);
    control(st.noteBus, 2 * W);
    control(st.visBlock, 4 * W);
    if(st.modCreated && st.gateBus != oldGate) modulation.setGateBus(server, st.gateBus ? st.gateBus->index : 0);
}

void scAnalogBox::createAll(ofxSCServer* server, ServerState& st) {
    ensureBuses(server, st);
    clearSent(st);
    st.builtVoices = n();
    st.builtChannels = outChannels.get();
    auto fixed = [&](ofxSCSynth*& s, const std::string& defName, int slot, std::function<void()> send){
        s = new ofxSCSynth(defName, server);
        send();
        s->createAndRun(1, st.groups[slot]->nodeID, true);
    };
    if(!st.modCreated){
        modulation.create(server, st.groups[SlSrc]->nodeID, st.groups[SlRoute]->nodeID, st.gateBus ? st.gateBus->index : 0);
        st.modCreated = true;
    }
    fixed(st.gateS, allocating() ? "ABGateAlloc" + ofToString(nIn()) : def("ModGate"), SlGate, [&](){ sendGate(st); });
    fixed(st.pitchS, def("ABPitch"), SlPitch, [&](){ sendPitch(st); });
    updateParts(server, st);
    updateStages(server, st);
}

void scAnalogBox::freeSynths(ServerState& st) {
    auto drop = [](ofxSCSynth*& s){ if(s){ s->free(); delete s; s = nullptr; } };
    drop(st.gateS); drop(st.pitchS);
    for(auto& bank : st.banks) releaseBank(st.server, bank, true);
    st.banks.clear();
    for(auto& f : st.fx){ drop(f.synth); f.running = false; f.offAt = -1.0f; }
    clearSent(st);
}

void scAnalogBox::freeAll(ofxSCServer* server, ServerState& st) {
    if(st.root && st.created) st.root->free();
    auto forget = [](ofxSCSynth*& s){ delete s; s = nullptr; };
    forget(st.gateS); forget(st.pitchS);
    for(auto& bank : st.banks) releaseBank(st.server, bank, false);
    st.banks.clear();
    clearSent(st);
    if(st.modCreated) modulation.free(server, false);
    st.modCreated = false;
    for(auto& f : st.fx){ forget(f.synth); f.running = false; }
    for(auto*& g : st.groups){ delete g; g = nullptr; }
    delete st.root;
    st.root = nullptr;
    st.created = false;
    auto audio = [&](ofxSCBus*& b){ if(b && liveAudioBus(server, b)) b->free(); delete b; b = nullptr; };
    auto control = [&](ofxSCBus*& b){ if(b && liveControlBus(server, b)) b->free(); delete b; b = nullptr; };
    audio(st.gateBus); audio(st.poolPitch);
    for(auto& f : st.fx) audio(f.in);
    control(st.noteBus); control(st.visBlock);
}

void scAnalogBox::rebuildAll() {
    forStates([this](ofxSCServer* server, ServerState& st){
        const bool wasLatency = server->getBLatency();
        server->setBLatency(true);
        freeSynths(st);
        modulation.rebuild(server);
        createAll(server, st);
        server->setBLatency(wasLatency);
    });
}

void scAnalogBox::rebuildOutput() {
    forStates([this](ofxSCServer* server, ServerState& st){
        const bool wasLatency = server->getBLatency();
        server->setBLatency(true);
        for(auto& bank : st.banks) if(bank.spread){
            bank.spread->free(); delete bank.spread; bank.spread = nullptr;
        }
        for(auto& f : st.fx){
            if(f.synth){ f.synth->free(); delete f.synth; f.synth = nullptr; }
            f.sent.clear();
            if(f.in && liveAudioBus(server, f.in)) f.in->free();
            delete f.in;
            f.in = nullptr;
            f.running = false; f.offAt = -1.0f;
        }
        updateParts(server, st);
        st.builtChannels = outChannels.get();
        updateStages(server, st);
        server->setBLatency(wasLatency);
    });
}

void scAnalogBox::sendEnvMode(bool force) {
    // Gates are held open once a morph has fully arrived at Drone; ABAmp
    // crossfades its own drone path until then
    const int d = ampMorph.gateDrone() ? 1 : 0;
    if(!force && d == sentDrone) return;
    sentDrone = d;
    forStates([d](ofxSCServer*, ServerState& st){ if(st.gateS) st.gateS->set("drone", (float)d); });
}

float scAnalogBox::matrixCell(int s, int t) const { return modulation.matrix[s * NUM_TARGETS + t]; }
void scAnalogBox::setMatrixCell(int s, int t, float v) {
    modulation.matrix[s * NUM_TARGETS + t] = ofClamp(v, -1.0f, 1.0f);
    modulation.sendMatrix();
}

// ════════════════════════════════════════════════════════════════════════════
// The graph: the node is one group (its slots inside)
// ════════════════════════════════════════════════════════════════════════════

void scAnalogBox::buildSynth(ofxSCServer* server) {
    if(!server) return;
    auto& st = states[server];
    freeAll(server, st);
    st.root = new ofxSCGroup(server);
}

void scAnalogBox::createSynth(ofxSCServer* server) {
    auto it = states.find(server);
    if(it == states.end() || !it->second.root) return;
    auto& st = it->second;
    st.root->create(0, 1);
    for(auto*& g : st.groups){
        g = new ofxSCGroup(server);
        g->create(1, st.root->nodeID);
    }
    st.created = true;
    if(!runsOn(server)) st.root->run(false);
    createAll(server, st);
}

void scAnalogBox::free(ofxSCServer* server) {
    auto it = states.find(server);
    if(it == states.end()) return;
    freeAll(server, it->second);
    it->second.outBus = -1;
}

void scAnalogBox::moveSynthBefore(ofxSCServer* server, int nodeID) {
    auto it = states.find(server);
    if(it == states.end() || !it->second.created) return;
    routeChain(it->second);
    it->second.root->moveBefore(nodeID);
}
int scAnalogBox::getLastSynthID(ofxSCServer* server) {
    auto it = states.find(server);
    return (it != states.end() && it->second.created && it->second.root) ? it->second.root->nodeID : -1;
}

void scAnalogBox::setOutputBus(ofxSCServer* server, int, int bus) {
    auto& st = states[server];
    st.outBus = bus;
    routeChain(st);
}
int scAnalogBox::getOutputBusIndex(ofxSCServer* server, int) {
    auto it = states.find(server);
    return it != states.end() ? it->second.outBus : -1;
}

void scAnalogBox::setInputBus(ofxSCServer* server, scNode* node, int bus) {
    auto& st = states[server];
    if(gateIn.take(server, node, bus)) sendGate(st);
    if(pitchIn.take(server, node, bus)){
        sendPitch(st);
        // with Extra Voices the pitch cable goes into the allocator (ABGateAlloc)
        if(allocating()) sendGate(st);
    }
}
void scAnalogBox::resetInputBusses(ofxSCServer* server, int) {
    auto& st = states[server];
    gateIn.reset(server); pitchIn.reset(server);
    sendGate(st);
    sendPitch(st);
}

void scAnalogBox::resendParametersForNRT() {
    forStates([this](ofxSCServer* server, ServerState& st){
        clearSent(st);    // an explicit full resend
        sendGate(st); sendPitch(st); sendFilter(st); sendAmp(st); sendSpread(st);
        for(int k = 0; k < MAX_OSCS; k++) sendOsc(st, k);
        sendNoise(st); sendRing(st);
        for(int s = 0; s < NumStages; s++) if(st.fx[s].synth) sendStage(s, st);
        routeChain(st);
    });
    modulation.resend();
}

void scAnalogBox::activate() { for(auto& [s, st] : states) if(st.created) st.root->run(runsOn(s)); }
void scAnalogBox::deactivate() { for(auto& [s, st] : states) if(st.created) st.root->run(false); }

void scAnalogBox::setBpm(float bpm) {
    currentBpm = bpm;
    modulation.setBpm(bpm);
    if(echoBeats.get()) sendStageAll(StEcho);
}

// ── Effects (at the speaker count) ──────────────────────────────────────────

void scAnalogBox::updateStages(ofxSCServer* server, ServerState& st) {
    if(!st.created) return;
    for(int s = 0; s < NumStages; s++){
        auto& f = st.fx[s];
        if(stageOn(s)){
            if(!f.synth && !scFxDefinitionsReady(servers, server)) continue;
            if(!liveAudioBus(server, f.in)){
                delete f.in;
                f.in = new ofxSCBus(RATE_AUDIO, outChannels.get(), server);
                if(!liveAudioBus(server, f.in)){ f.in->free(); delete f.in; f.in = nullptr; continue; }
                if(f.synth) f.synth->set("in", f.in->index);
            }
            if(!f.synth){
                f.synth = new ofxSCSynth(stageDef(s), server);
                f.sent.clear();
                f.synth->set("in", f.in->index);
                f.synth->set("out", st.outBus);
                sendStage(s, st);
                f.synth->createAndRun(1, st.groups[SlFx + s]->nodeID, true);
            }else{
                sendStage(s, st);
                if(!f.running) f.synth->run(true);
            }
            f.running = scFxCanRoute(f.synth, server);
            f.offAt = -1.0f;
        }else if(f.synth && f.running && f.offAt < 0.0f){
            if(s != StEq){ f.synth->set("on", 0.0f); f.sent["on"] = {0.0f}; }
            f.offAt = ofGetElapsedTimef() + stageTail(s);
        }
    }
    routeChain(st);
}

// the spreader -> the running effects -> out
void scAnalogBox::routeChain(ServerState& st) {
    int next = st.outBus;
    for(int s = NumStages - 1; s >= 0; s--){
        auto& f = st.fx[s];
        if(!f.synth || !f.running || !f.in) continue;
        f.synth->set("out", next);
        next = f.in->index;
    }
    for(auto& bank : st.banks) if(bank.spread) bank.spread->set("out", next);
}

void scAnalogBox::update(ofEventArgs&) {
    timeline.update();
    syncDropdowns();
    sendEnvMode();
    // the pool's size follows Voices, Extra Voices and gated / droning: rebuilt at the new one
    {
        bool rebuild = false;
        for(auto& [server, st] : states) if(st.created && st.builtVoices != n()) rebuild = true;
        if(rebuild){ modulation.voicesChanged(); rebuildAll(); }
    }
    if(ampDirty){ ampDirty = false; forStates([this](ofxSCServer*, ServerState& st){ sendAmp(st); }); }
    modulation.showing = showWindow.get();
    modulation.update();
    snaps.update();
    const float now = ofGetElapsedTimef();
    if(oscillatorRetireAt>=0 && now>=oscillatorRetireAt){
        oscillatorRetireAt=-1;
        oscillatorCapacity=oscillatorWeights.empty()?0:scVoiceCountMorph::activeCount(oscillatorWeights);
        forStates([this](ofxSCServer* server,ServerState& st){updateParts(server,st);});
        if(scVoiceCountMorph::single(oscillatorWeights))oscillatorWeights.clear();
    }
    // swapped-out oscillators freed once faded; a settled Sync morph back to ABOsc
    for(auto& [server, st] : states){
        if(!st.created) continue;
        if((int)st.banks.size() != bankCount()) updateParts(server, st);
        for(auto& bank : st.banks){
            retireOscs(bank, false);
            for(int k = 1; k < MAX_OSCS; ++k)
                if(bank.osc[k] && bank.oscMorph[k] && !syncMorphing(k)) swapOsc(server, st, bank, k, false);
        }
    }
    for(auto& [server, st] : states) if(st.created &&
        scFxAwaitingRoute(st.fx, server, [this](int stage){ return stageOn(stage) > 0; },
                          scFxDefinitionsReady(servers, server)))
        updateStages(server, st);
    for(auto& [server, st] : states){
        if(!st.created) continue;
        for(auto& f : st.fx){
            if(f.offAt < 0.0f || now < f.offAt) continue;
            f.offAt = -1.0f;
            f.running = false;
            routeChain(st);
            if(f.synth) f.synth->run(false);
        }
    }
    visValues.clear();
    if(showWindow.get()){
        for(auto& [server, st] : states){
            if(!st.created || !liveControlBus(server, st.visBlock)) continue;
            visValues = st.visBlock->readValues;
            if(now >= nextVisRead){
                nextVisRead = now + 1.0f / 30.0f;
                server->requestControlValues(st.visBlock->index + VIS_PAN, n());
                if(filterOn.get()){
                    server->requestControlValues(st.visBlock->index + VIS_CUT, n());
                    server->requestControlValues(st.visBlock->index + VIS_CUT + W, n());
                }
            }
            break;
        }
    }
}

float scAnalogBox::stageOn(int s) const {
    switch(s){
        case StShaper: return snaps.morph.activation(shaperOn);
        case StSat: return snaps.morph.activation(satOn);
        case StRing: return snaps.morph.activation(ringFxOn);
        case StShift: return snaps.morph.activation(shiftOn);
        case StChorus: return snaps.morph.activation(chorusOn);
        case StEq: return snaps.morph.activation(eqOn);
        case StEcho: return snaps.morph.activation(echoOn);
        default: return snaps.morph.activation(rvbOn);
    }
}

std::string scAnalogBox::stageDef(int s) const {
    static const char* names[NumStages] = {"ABFxShaper", "mixerProSat", "ABFxRing", "ABFxShift", "ABFxChorus", "mixerProEQ", "mixerProEcho", "mixerProRvb"};
    return names[s] + ofToString(outChannels.get());
}

float scAnalogBox::echoDelaySec() const {
    if(!echoBeats.get()) return ofClamp(echoDelay.get(), 0.005f, 4.0f);
    return ofClamp(echoBeatVal.get() * 60.0f / std::max(1.0f, currentBpm), 0.005f, 4.0f);
}

float scAnalogBox::stageTail(int s) const {
    if(s == StEq) return 0.0f;
    if(s == StEcho){
        const float feed = ofClamp(echoFeed.get(), 0.0f, 0.98f);
        const float repeats = feed > 0.001f ? std::log(0.001f) / std::log(feed) : 0.0f;
        return std::min(30.0f, echoDelaySec() * (repeats + 1.0f) + 0.2f);
    }
    if(s == StRvb) return std::min(30.0f, rvbDecay.get() + rvbPredelay.get() * 0.001f + 0.3f);
    if(s == StChorus) return 0.1f;
    if(s == StShift){
        const float feed = ofClamp(shiftFeed.get(), 0.0f, 0.95f);
        const float repeats = feed > 0.001f ? std::log(0.001f) / std::log(feed) : 0.0f;
        return std::min(30.0f, (shiftDelay.get() + 0.002f) * (repeats + 1.0f) + 0.1f);
    }
    return 0.05f;
}

void scAnalogBox::sendStage(int s, ServerState& st) {
    auto* x = st.fx[s].synth;
    if(!x) return;
    scSynthControlBatch c(x, st.server, &st.fx[s].sent);   // only what changed
    const float on = stageOn(s);
    switch(s){
        case StShaper:
            c.set("drive", shaperDrive.get());
            c.set("mix", shaperMix.get());
            c.set("on", on);
            break;
        case StSat:
            c.set("drive", satDrive.get());
            c.set("bias", satBias.get());
            c.set("autogain", 1.0f);
            c.set("tone", satTone.get());
            c.set("output", satOutput.get());
            c.set("mix", satMix.get());
            c.set("on", on);
            break;
        case StRing:
            c.set("freq", ringFreq.get());
            c.set("spread", ringSpread.get());
            c.set("mix", ringMix.get());
            c.set("on", on);
            break;
        case StShift:
            c.set("shift", shiftHz.get());
            c.set("spread", shiftSpread.get());
            c.set("both", snaps.morph.activation(shiftBoth));
            c.set("fb", shiftFeed.get());
            c.set("delay", shiftDelay.get());
            c.set("tone", shiftTone.get());
            c.set("mix", shiftMix.get());
            c.set("on", on);
            break;
        case StChorus:
            c.set("rate", chorusRate.get());
            c.set("depth", chorusDepth.get());
            c.set("delay", chorusDelay.get());
            c.set("spread", chorusSpread.get());
            c.set("mix", chorusMix.get());
            c.set("on", on);
            break;
        case StEq:
            c.set("on", on);
            for(int b = 0; b < 5; b++){
                const std::string k = "b" + ofToString(b + 1);
                c.set(k + "gain", eqGain[b].get());
                c.set(k + "freq", eqFreq[b].get());
                if(scEQEditor::isShelf(b)) c.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(eqShape[b].get(), eqGain[b].get()));
                else c.set(k + "rq", 1.0f / std::max(0.01f, eqShape[b].get()));
            }
            break;
        case StEcho:
            c.set("delay", echoDelaySec());
            c.set("feed", ofClamp(echoFeed.get(), 0.0f, 0.98f));
            c.set("cutoff", ofClamp(echoCutoff.get(), 12.0f, 130.0f));
            c.set("resonance", ofClamp(echoResonance.get(), 0.0f, 0.9f));
            c.set("filterweights", snaps.morph.weights(echoFilter));
            c.set("filtertype", (float)ofClamp(echoFilter.get(), 0, 3));
            c.set("pingpong", ofClamp(echoPingPong.get(), 0.0f, 1.0f));
            c.set("mix", ofClamp(echoMix.get(), 0.0f, 1.0f));
            c.set("on", on);
            break;
        default:
            c.set("mix", ofClamp(rvbMix.get(), 0.0f, 1.0f));
            c.set("decay", std::max(0.05f, rvbDecay.get()));
            c.set("size", ofClamp(rvbSize.get(), 0.0f, 60.0f));
            c.set("predelay", ofClamp(rvbPredelay.get(), 0.0f, 500.0f));
            c.set("position", ofClamp(rvbLate.get(), 0.0f, 1.0f));
            c.set("spread", ofClamp(rvbSpread.get(), -1.0f, 1.0f));
            c.set("lowpass", ofClamp(rvbLowpass.get(), 20.0f, 20000.0f));
            c.set("highdamp", ofClamp(rvbHiDamp.get(), 0.0f, 60.0f));
            c.set("lowdamp", ofClamp(rvbLoDamp.get(), 0.0f, 60.0f));
            c.set("modfreq", ofClamp(rvbModRate.get(), 0.001f, 20.0f));
            c.set("spin", ofClamp(rvbSpin.get(), 0.0f, 20.0f));
            c.set("wander", ofClamp(rvbWander.get(), 0.0f, 20.0f));
            c.set("on", on);
            break;
    }
    c.send();
}

void scAnalogBox::sendStageAll(int s) {
    for(auto& [server, st] : states){
        auto& f = st.fx[s];
        if(!f.synth) continue;
        sendStage(s, st);
        if(!stageOn(s) && s != StEq){ f.synth->set("on", 0.0f); f.sent["on"] = {0.0f}; }
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Presets
// ════════════════════════════════════════════════════════════════════════════

void scAnalogBox::presetSave(ofJson& j) {
    modulation.saveLfoOutputs(j);
    auto& c = j["analogBox"] = ofJson::object();
    for(const auto& control : controls) c[control.key] = control.save();
    modulation.patchBases(c);
    modulation.patchBases(j);
    modulation.save(j, "analogBoxMod");
    j["analogBoxPublished"] = publishedKeys;
    timeline.save(j, "analogBoxTimeline");
}

void scAnalogBox::loadBeforeConnections(ofJson& j) {
    scDroneMode::migrate(j);
    modulation.loadLfoOutputs(j);
    if(!j.contains("analogBoxPublished") || !j["analogBoxPublished"].is_array()) return;
    std::vector<std::string> wanted;
    for(const auto& k : j["analogBoxPublished"]) if(k.is_string()) wanted.push_back(k.get<std::string>());
    const auto old = publishedKeys;
    for(const auto& k : old) if(std::find(wanted.begin(), wanted.end(), k) == wanted.end()) unpublish(k);
    for(const auto& k : wanted) publish(k);
    timeline.load(j, "analogBoxTimeline");
}

void scAnalogBox::presetRecallAfterSettingParameters(ofJson& j) {
    scDroneMode::migrate(j);
    if(!j.contains(drone.getEscapedName())) drone = false;
    if(j.contains("analogBox") && j["analogBox"].is_object()){
        restoring = true;
        for(const auto& control : controls){
            if(j["analogBox"].contains(control.key)) control.load(j["analogBox"][control.key]);
            else if(control.key.find("_Channel_Detune") != std::string::npos) control.load(ofJson(0.0f));
            else if(control.key.rfind("Env",0)==0 &&
                    ((control.key.size()>=6 && control.key.compare(control.key.size()-6,6,"_Delay")==0) ||
                     (control.key.size()>=5 && control.key.compare(control.key.size()-5,5,"_Hold")==0)) &&
                    !j.contains(control.key)) control.load(ofJson(0.0f));
        }
        restoring = false;
    }
    sendEnvMode(true);
    modulation.load(j, "analogBoxMod");
    modulation.afterLoad();
    resendParametersForNRT();
    for(auto& [server, st] : states){
        if(!st.created) continue;
        updateParts(server, st);
        updateStages(server, st);
    }
}

// ── MacroMixer: a saved sound blends on the running synths ─────────────────
ofxOceanodeNodeModel::MorphKeys scAnalogBox::morphKeys() const {
    return {{"analogBox", "analogBoxModMatrix", "analogBoxModLfos", "analogBoxModEnvs", "analogBoxModExts",
             "analogBoxModParams", "analogBoxModGenerators"}, {"analogBoxPublished"}};
}

ofxOceanodeNodeModel::MorphHint scAnalogBox::morphHint(const ofxOceanodeAbstractParameter& p) const {
    const std::string key = p.getEscapedName();
    if(key == outChannels.getEscapedName()) return MorphHint::Structural;
    if(key == voices.getEscapedName()) return MorphHint::Switch;   // other synths: rebuilt once, half way
    // the window; a published control blends with the rest of the sound
    if(key == showWindow.getEscapedName() || published.count(key)) return MorphHint::Skip;
    return MorphHint::Interpolate;
}

bool scAnalogBox::morphCheck(const ofJson& target, std::string& reason) const {
    if(target.contains("analogBox") && target["analogBox"].is_object()) return true;
    reason = "no saved analogBox sound";
    return false;
}

ofJson scAnalogBox::snapshotOf(const ofJson& j) const {
    ofJson s = ofJson::object();
    s["controls"] = j.value("analogBox", ofJson::object());
    if(j.contains("analogBoxModGenerators")) s["controls"]["Generators"] = j["analogBoxModGenerators"];
    s["params"] = j.value("analogBoxModParams", ofJson::array());
    if(j.contains("analogBoxModMatrix")) s["matrix"] = j["analogBoxModMatrix"];
    for(const auto& [from, to] : {std::pair<const char*, const char*>{"analogBoxModLfos", "lfos"}, {"analogBoxModEnvs", "envs"}, {"analogBoxModExts", "exts"}})
        if(j.contains(from) && j[from].is_number()) s[to] = j[from];
    return s;
}

bool scAnalogBox::morphBegin(const ofJson& target, std::string& reason) {
    return morphCheck(target, reason) && macroMorph.begin(snaps, snapshotOf(target), reason);
}

void scAnalogBox::requireSynthdefs() {
    auto find = [](const std::string& expected, const std::string& bundledDir){
        std::filesystem::path folder;
        try {
            folder = scSynthdefIndex::find(expected);   // one walk of the tree per process
            if(folder.empty()){
                const auto bundled = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / bundledDir;
                if(std::filesystem::exists(bundled / expected)) folder = bundled;
            }
        } catch(const std::exception& e) { ofLogWarning("scAnalogBox") << e.what(); }
        return folder;
    };
    for(const auto& [expected, dir] : std::vector<std::pair<std::string, std::string>>{
            {"ABOscMorph2.scsyndef", "synthdefs/Defaults/AnalogBox/CompiledSynthdefs/AnalogBox"},   // (the newest def)
            {"PolyCombSpread2.scsyndef", "synthdefs/Defaults/PolyComb/CompiledSynthdefs/PolyComb"},
            {"ModLfo2.scsyndef", "synthdefs/Defaults/Modulation/CompiledSynthdefs/Modulation"}}){
        const auto folder = find(expected, dir);
        if(folder.empty()){ ofLogError("scAnalogBox") << "Compile the SynthDefs of " << dir; continue; }
        for(auto* sm : servers) if(sm) sm->requireSynthdefFolder(folder.string());
    }
}

bool scAnalogBox::droning() const {
    return drone.get();
}

template<typename T>
void scAnalogBox::reg(ofParameter<T>& p, std::function<void()> send) {
    Control c;
    c.key = p.getEscapedName();
    c.name = p.getName();
    c.param = &p;
    c.add = [this, &p]() { return addParameter(p); };
    c.save = [&p]() { return ofJson(p.get()); };
    c.load = [&p](const ofJson& j) { try { p.set(j.get<T>()); } catch(...) {} };
    controls.push_back(std::move(c));
    listeners.push(p.newListener([this, &p, send](T&) { snaps.morph.edited(p);
        if(p.getEscapedName()==oscCount.getEscapedName() && !snaps.morph.applying()){
            oscillatorWeights.clear();oscillatorCapacity=0;oscillatorRetireAt=-1;
        }
        if(!restoring) send(); }));
}

void scAnalogBox::publish(const std::string& key) {
    if(published.count(key)) return;
    auto it = std::find_if(controls.begin(), controls.end(), [&](const Control& c){ return c.key == key; });
    if(it == controls.end() || getParameterGroup().contains(key)) return;
    if(!publishedSeparator){ addSeparator("Published", ofColor(200)); publishedSeparator = true; }
    published[key] = it->add();
    dropdowns.apply(key, published[key]);
    publishedKeys.push_back(key);
    parameterGroupChanged.notify(this);
}

// The combos whose names follow the sound, and the snapshot names
void scAnalogBox::syncDropdowns() {
    auto handle = [this](const std::string& key) { auto it = published.find(key); return it == published.end() ? nullptr : it->second; };
    auto sync = [&](const std::string& key, const std::vector<std::string>& items) { dropdowns.set(key, items, handle(key)); };
    // Called every frame: the lists depend only on the oscillator count and
    // which filters are combs (a later publish gets its names from publish())
    std::array<int, 1 + MAX_FILTERS> signature{oscs()};
    for(int k = 0; k < MAX_FILTERS; k++) signature[1 + k] = filterRef(k).mode->get() == kComb ? 1 : 0;
    if(!dropdownSignatureValid || signature != dropdownSignature) {
        dropdownSignatureValid = true;
        dropdownSignature = signature;
        std::vector<std::string> from = {"FM off"};
        for(int j = 0; j < oscs(); j++) from.push_back("from Osc " + ofToString(j + 1));
        for(int k = 0; k < MAX_OSCS; k++) sync(osc[k].fmFrom.getEscapedName(), from);
        const std::vector<std::string> combTypes(kCombTypes.begin(), kCombTypes.end()), filterTypes(kFilterTypes.begin(), kFilterTypes.end());
        for(int k = 0; k < MAX_FILTERS; k++) {
            const FilterRef f = filterRef(k);
            sync(f.type->getEscapedName(), f.mode->get() == kComb ? combTypes : filterTypes);
        }
    }
    const auto& names = snaps.slotNames();
    for(const auto& key : snaps.slotKeys()) sync(key, names);
}

void scAnalogBox::unpublish(const std::string& key) {
    auto it = published.find(key);
    if(it == published.end() || isConnected(key)) return;
    removeParameter(it->second->getName());
    published.erase(it);
    publishedKeys.erase(std::remove(publishedKeys.begin(), publishedKeys.end(), key), publishedKeys.end());
    if(published.empty() && publishedSeparator){ removeSeparator("Published"); publishedSeparator = false; }
    parameterGroupChanged.notify(this);
}

bool scAnalogBox::isConnected(const std::string& key) const {
    auto it = published.find(key);
    return it != published.end() && it->second && (it->second->hasInConnection() || it->second->hasOutConnections());
}

void scAnalogBox::publishMenu(const std::string& key) {
    if(!ImGui::BeginPopupContextItem(("##abPublish" + key).c_str())) return;
    ImGui::TextDisabled("%s", key.c_str());
    ImGui::Separator();
    // the value, typed
    auto it = std::find_if(controls.begin(), controls.end(), [&](const Control& c){ return c.key == key; });
    if(it != controls.end()) scTyped::jsonField(key, it->save, it->load);
    if(timeline.isHidden(key)){
        if(ImGui::MenuItem("Publish to Node GUI")) timeline.reveal(key);
    }else if(published.count(key)){
        if(isConnected(key)) ImGui::TextDisabled("Disconnect it to unpublish");
        else if(ImGui::MenuItem("Unpublish from Node")) timeline.unpublish(key);
    }else if(getParameterGroup().contains(key)) ImGui::TextDisabled("On the node");
    else if(ImGui::MenuItem("Publish to Node GUI")) publish(key);
    timeline.menuItems(key);
    modulation.modulateMenu(key);
    ImGui::EndPopup();
}

void scAnalogBox::publishedUnderline(const std::string& key) const {
    timeline.mark(key);
    if(!published.count(key) || timeline.isHidden(key)) return;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y - 1.0f), ImVec2(b.x, b.y - 1.0f), ImGui::GetColorU32(ImGuiCol_Text));
}

std::vector<float> scAnalogBox::panPositions() const {
    const int nv = n(), c = outChannels.get();
    const bool ring = c > 2 && spreadLayout.get() == 0;
    std::vector<float> p(nv, 0.5f);
    if(spreadMode.get() == 2) return expand(panP.get(), nv, 0.5f);
    for(int i = 0; i < nv; i++){
        if(spreadMode.get() == 1){                       // each voice on a channel
            const int ch = i % std::max(1, c);
            p[i] = c <= 1 ? 0.5f : ring ? (float)ch / c : (float)ch / (c - 1);
        }else if(ring){                                  // evenly around the ring
            p[i] = (float)i / nv * spreadWidth.get() + spreadCenter.get() * 0.5f;
        }else{                                           // evenly from left to right
            const float t = nv > 1 ? (float)i / (nv - 1) : 0.5f;
            p[i] = 0.5f + (t - 0.5f) * spreadWidth.get() + spreadCenter.get() * 0.5f;
        }
    }
    return p;
}


// ════════════════════════════════════════════════════════════════════════════
// Window widgets (GrainBox's look: label column | slider, filled headers)
// ════════════════════════════════════════════════════════════════════════════

namespace {
float zoom() { return ofxOceanodeShared::getZoomLevel(); }
float gapW() { return 12.0f * zoom(); }
float colW(float w, int n) { return (w - gapW() * (n - 1)) / n; }
void nextCol() { ImGui::EndGroup(); ImGui::SameLine(0, gapW()); ImGui::BeginGroup(); }
void canvas(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, pal::canvas, 3.0f * zoom());
    dl->AddRect(a, b, pal::border, 3.0f * zoom());
}
// magnitude (dB) of an RBJ 2-pole filter at f
float biquadDb(int type, float f, float fc, float q, float sr = 48000.0f) {
    const float w0 = TWO_PI * fc / sr, alpha = std::sin(w0) / (2.0f * q), c = std::cos(w0);
    float b0, b1, b2, a0 = 1 + alpha, a1 = -2 * c, a2 = 1 - alpha;
    switch(type){
        case 0: b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; break;
        case 1: b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; break;
        case 2: b0 = alpha; b1 = 0; b2 = -alpha; break;
        default: b0 = 1; b1 = -2 * c; b2 = 1; break;
    }
    const std::complex<float> zz = std::polar(1.0f, -TWO_PI * f / sr);
    const auto h = (b0 + b1 * zz + b2 * zz * zz) / (a0 + a1 * zz + a2 * zz * zz);
    return 20.0f * std::log10(std::max(1e-6f, std::abs(h)));
}
}



void scAnalogBox::sectionHeader(const char* title, float w, ofParameter<bool>* on, ImU32 accent) {
    const float z = zoom();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 cur = ImGui::GetCursorScreenPos();
    const float bh = ImGui::GetFrameHeight() + 6.0f * z;
    dl->AddRectFilled(cur, ImVec2(cur.x + w, cur.y + bh), pal::header, 3.0f * z);
    dl->AddLine(ImVec2(cur.x, cur.y + bh), ImVec2(cur.x + w, cur.y + bh), accent ? accent : pal::accent, 1.5f * z);
    ImGui::SetCursorScreenPos(ImVec2(cur.x + 6.0f * z, cur.y + 3.0f * z));
    if(on){
        bool v = on->get();
        ImGui::PushID(title);
        if(ImGui::Checkbox("##on", &v)) *on = v;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s on / off", title);
        publishMenu(on->getEscapedName());
        ImGui::PopID();
        ImGui::SameLine(0, 4.0f * z);
    }
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, pal::headerText);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + bh + 4.0f * z));
    ImGui::Dummy(ImVec2(w, 0.0f));
}

void scAnalogBox::slider(ofParameter<float>& p, const char* label, float w, const char* fmt, bool log) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    float v = p.get();
    if(ImGui::SliderFloat("##v", &v, p.getMin(), p.getMax(), fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) p.set(v);
    modulation.drawOverlay(key, v, p.getMin(), p.getMax(), log);
    publishMenu(key);
    ImGui::PopID();
}

// One slider for every voice; a connected (per voice) vector shows its values
// as bars instead (dragging on them sets every voice to one value)
void scAnalogBox::sliderVec(ofParameter<std::vector<float>>& p, const char* label, float w, const char* fmt, bool log) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    const float sw = std::max(30.0f * z, w - labelW * z);
    const float lo = first(p.getMin(), 0.0f), hi = first(p.getMax(), 1.0f);
    const auto& values = p.get();
    if(values.size() > 1){
        const ImVec2 a = ImGui::GetCursorScreenPos(), size(sw, ImGui::GetFrameHeight());
        ImGui::InvisibleButton("##bars", size);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        canvas(dl, a, ImVec2(a.x + size.x, a.y + size.y));
        const float bw = size.x / values.size();
        for(size_t i = 0; i < values.size(); i++){
            const float t = ofClamp((values[i] - lo) / std::max(1e-6f, hi - lo), 0.0f, 1.0f);
            dl->AddRectFilled(ImVec2(a.x + i * bw + 1, a.y + size.y * (1 - t)), ImVec2(a.x + (i + 1) * bw - 1, a.y + size.y), pal::accent);
        }
        if(ImGui::IsItemActive()){
            const float t = ofClamp((ImGui::GetMousePos().x - a.x) / size.x, 0.0f, 1.0f);
            p.set({lo + t * (hi - lo)});
        }
        modulation.drawBarsOverlay(key, values, lo, hi);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%d values, one per voice (from a connection)\nDrag: one value for every voice", (int)values.size());
    }else{
        ImGui::SetNextItemWidth(sw);
        float v = first(values, lo);
        if(ImGui::SliderFloat("##v", &v, lo, hi, fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) p.set({v});
        modulation.drawOverlay(key, v, lo, hi, log);
    }
    publishMenu(key);
    ImGui::PopID();
}

void scAnalogBox::sliderInt(ofParameter<int>& p, const char* label, float w) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    int v = p.get();
    if(ImGui::SliderInt("##v", &v, p.getMin(), p.getMax())) p.set(v);
    publishMenu(key);
    ImGui::PopID();
}

void scAnalogBox::combo(ofParameter<int>& p, const char* label, float w) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    const auto items = dropdowns.names(key);
    if(items.empty()) return;
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    int v = std::clamp(p.get(), 0, (int)items.size() - 1);
    if(ImGui::Combo("##v", &v, items.data(), (int)items.size())) p.set(v);
    publishMenu(key);
    ImGui::PopID();
}

void scAnalogBox::toggle(ofParameter<bool>& p, const char* label) {
    bool v = p.get();
    if(ImGui::Checkbox(label, &v)) p.set(v);
    publishedUnderline(p.getEscapedName());
    publishMenu(p.getEscapedName());
}





// ════════════════════════════════════════════════════════════════════════════
// Panning: where each voice sits on the speakers
// ════════════════════════════════════════════════════════════════════════════

void scAnalogBox::drawPanTab(float w) {
    const float z = zoom();
    const int nv = n(), c = outChannels.get();
    const bool ring = c > 2 && spreadLayout.get() == 0;
    const float cw = colW(w, 3);
    auto voiceCol = [](int v, int alpha){
        ImColor col = ImColor::HSV(std::fmod(v * 0.61803f, 1.0f), 0.5f, 0.98f);
        col.Value.w = alpha / 255.0f;
        return (ImU32)col;
    };
    ImGui::BeginGroup();
    sectionHeader("Placement", cw);
    combo(spreadMode, "Mode", cw);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Spread: evenly across the speakers\nChannels: voice 1 on speaker 1, voice 2 on speaker 2...\n"
                                                 "Manual: each voice where you put it (drag it, or the Pan vector)");
    if(spreadMode.get() == 0){
        slider(spreadWidth, "Spread", cw, "%.2f");
        slider(spreadCenter, "Center", cw, "%+.2f");
    }
    if(spreadMode.get() == 2) sliderVec(panP, "Pan", cw, "%.2f");
    if(c > 2) combo(spreadLayout, "Speakers", cw);
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw);
    ImGui::TextColored(ImColor(pal::textDim), "%d voices on %d speaker%s. Drag a voice to place it (Shift: onto a speaker). "
                       "To move them, route an LFO (or anything) to Pan in Routing: the filled dots show where each voice is now.",
                       nv, c, c == 1 ? "" : "s");
    ImGui::PopTextWrapPos();
    if(c == 1) ImGui::TextColored(ImColor(pal::envMod), "One channel: nothing to pan.");
    nextCol();
    const float vw = 2 * cw + gapW();
    sectionHeader("Speakers", vw);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float h = ring ? std::min(vw, 340.0f * z) : std::max(120.0f * z, nv * 18.0f * z + 40 * z);
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + vw, a.y + h);
        ImGui::InvisibleButton("##panView", ImVec2(vw, h));
        const bool hovered = ImGui::IsItemHovered();
        canvas(dl, a, b);
        const auto base = panPositions();
        auto live = [&](int v){ const int i = VIS_PAN + v; return i < (int)visValues.size() ? visValues[i] : base[v]; };
        const ImVec2 m = ImGui::GetMousePos();
        int hoverVoice = -1;
        // where position p (0..1) is drawn, for voice v
        std::function<ImVec2(float, int)> place;
        float pad = 30.0f * z;
        if(ring){
            const ImVec2 ctr((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            const float R = h * 0.5f - pad;
            dl->AddCircle(ctr, R, pal::gridStrong, 64, 1.0f * z);
            for(int k = 0; k < c; k++){
                const float ang = -HALF_PI + TWO_PI * k / c;
                const ImVec2 sp(ctr.x + std::cos(ang) * (R + 14 * z), ctr.y + std::sin(ang) * (R + 14 * z));
                dl->AddRectFilled(ImVec2(sp.x - 7 * z, sp.y - 7 * z), ImVec2(sp.x + 7 * z, sp.y + 7 * z), pal::header, 2 * z);
                dl->AddRect(ImVec2(sp.x - 7 * z, sp.y - 7 * z), ImVec2(sp.x + 7 * z, sp.y + 7 * z), pal::headerText, 2 * z);
                const std::string t = ofToString(k + 1);
                const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
                dl->AddText(ImVec2(sp.x - ts.x * 0.5f, sp.y - ts.y * 0.5f), pal::headerText, t.c_str());
            }
            place = [=](float p, int v){
                const float r = R * (0.35f + 0.6f * (nv > 1 ? (float)v / (nv - 1) : 1.0f));
                const float ang = -HALF_PI + TWO_PI * p;
                return ImVec2(ctr.x + std::cos(ang) * r, ctr.y + std::sin(ang) * r);
            };
            for(int v = 0; v < nv; v++){
                const float r = R * (0.35f + 0.6f * (nv > 1 ? (float)v / (nv - 1) : 1.0f));
                dl->AddCircle(ctr, r, pal::grid, 64);
            }
        }else{
            const float x0 = a.x + pad, x1 = b.x - pad;
            const int sp = std::max(1, c);
            for(int k = 0; k < sp; k++){
                const float x = c <= 1 ? (x0 + x1) * 0.5f : x0 + (x1 - x0) * k / (c - 1);
                dl->AddLine(ImVec2(x, a.y + 22 * z), ImVec2(x, b.y - 6 * z), pal::grid);
                dl->AddRectFilled(ImVec2(x - 9 * z, a.y + 4 * z), ImVec2(x + 9 * z, a.y + 20 * z), pal::header, 2 * z);
                const std::string t = c == 2 ? (k == 0 ? "L" : "R") : ofToString(k + 1);
                const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
                dl->AddText(ImVec2(x - ts.x * 0.5f, a.y + 12 * z - ts.y * 0.5f), pal::headerText, t.c_str());
            }
            const float rowH = (h - 34 * z) / std::max(1, nv);
            place = [=](float p, int v){ return ImVec2(x0 + (x1 - x0) * ofClamp(p, 0.0f, 1.0f), a.y + 28 * z + (v + 0.5f) * rowH); };
        }
        for(int v = 0; v < nv; v++){
            const ImVec2 pb = place(base[v], v), pl = place(live(v), v);
            dl->AddLine(pb, pl, voiceCol(v, 90), 1.0f * z);
            dl->AddCircle(pb, 7 * z, voiceCol(v, 230), 0, 2 * z);
            dl->AddCircleFilled(pl, 4.5f * z, voiceCol(v, 255));
            const std::string t = ofToString(v + 1);
            dl->AddText(ImVec2(pb.x + 9 * z, pb.y - 7 * z), voiceCol(v, 200), t.c_str());
            if(hovered && std::hypot(m.x - pb.x, m.y - pb.y) < 9 * z) hoverVoice = v;
        }
        // dragging a voice: Manual from here on
        if(ImGui::IsItemActivated() && hoverVoice >= 0){
            panDragVoice = hoverVoice;
            if(spreadMode.get() != 2){ panP.set(panPositions()); spreadMode = 2; }
        }
        if(ImGui::IsItemActive() && panDragVoice >= 0 && panDragVoice < nv){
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
            auto v = expand(panP.get(), nv, 0.5f);
            v[panDragVoice] = p;
            panP.set(v);
        }
        if(ImGui::IsItemDeactivated()) panDragVoice = -1;
        if(hovered && hoverVoice >= 0 && panDragVoice < 0)
            ImGui::SetTooltip("Voice %d at %.2f (now %.2f)\nDrag to place it (Shift: onto a speaker)", hoverVoice + 1, base[hoverVoice], live(hoverVoice));
    }
    ImGui::EndGroup();
}


// ════════════════════════════════════════════════════════════════════════════
// Snapshots
// {"name", "controls": {key: value}, "matrix": [...], "lfos", "envs", "exts"}
// ════════════════════════════════════════════════════════════════════════════

bool scAnalogBox::snapExcluded(const std::string& key) const {
    return key.rfind("Snapshot", 0) == 0 || key.rfind("Morph", 0) == 0 || key.rfind("Ext_", 0) == 0
        || key == spreadLayout.getEscapedName();
}

// a connection drives it: a recall leaves it alone
bool scAnalogBox::drivenByConnection(const std::string& key) const {
    auto it = published.find(key);
    return it != published.end() && it->second && it->second->hasInConnection();
}

ofJson scAnalogBox::captureSnapshot() const {
    ofJson s = ofJson::object();
    auto& c = s["controls"] = ofJson::object();
    for(const auto& control : controls) if(!snapExcluded(control.key)) c[control.key] = control.save();
    modulation.patchBases(c);
    modulation.captureGeneratorState(c);
    s["params"] = modulation.paramsJson();
    s["matrix"] = modulation.matrix;
    s["lfos"] = modulation.lfoCount;
    s["envs"] = modulation.envCount;
    s["exts"] = modulation.extCount;
    if(!oscillatorWeights.empty() && !scVoiceCountMorph::single(oscillatorWeights))s["_oscillatorCountBlend"]=oscillatorWeights;
    return s;
}

namespace {
// a value between two snapshots' values: numbers glide (times, rates and
// frequencies in log), switches / modes jump half way
bool logKey(const std::string& k) {
    if(k.find("Curve") != std::string::npos) return false;
    for(const char* w : {"Hz", "Freq", "Lowpass", "Ratio", "Beats", "Delay", "Attack", "Decay", "Release", "Time"})
        if(k.find(w) != std::string::npos) return true;
    return false;
}
float blendNum(float x, float y, float t, bool lg) {
    if(lg && x > 0.0f && y > 0.0f) return std::exp(ofLerp(std::log(x), std::log(y), t));
    return ofLerp(x, y, t);
}
ofJson blendJson(const std::string& key, const ofJson& x, const ofJson& y, float t, bool sw) {
    if(t <= 0.0f) return x;
    if(t >= 1.0f) return y;
    const bool lg = logKey(key);
    if(x.is_number() && y.is_number() && (x.is_number_float() || y.is_number_float()))
        return ofJson(blendNum(x.get<float>(), y.get<float>(), t, lg));
    if(x.is_array() && y.is_array() && !x.empty() && !y.empty() && x[0].is_number() && y[0].is_number()){
        const size_t n = std::max(x.size(), y.size());
        ofJson r = ofJson::array();
        for(size_t i = 0; i < n; i++)
            r.push_back(blendNum(x[std::min(i, x.size() - 1)].get<float>(), y[std::min(i, y.size() - 1)].get<float>(), t, lg));
        return r;
    }
    return sw ? y : x;   // switches and modes: at the switch point
}
}

void scAnalogBox::applyState(const ofJson& aSaved, const ofJson& bSaved, float t, bool sw) {
    // A glide / A-B morph applies the same two snapshots on every frame: their
    // migrated copies (and the pinned controls below) are kept per pair. The
    // policies' pair stamp (from begin() on these same objects) names the pair.
    // (a nested call, from a listener, works on its own copies)
    MorphPairCache nested;
    auto& C = morphCacheDepth > 0 ? nested : morphCache;
    struct Depth { int& d; explicit Depth(int& v):d(v){ ++d; } ~Depth(){ --d; } } depth(morphCacheDepth);
    const unsigned stamp = snaps.morph.applying() && &C == &morphCache ? snaps.morph.pairStamp() : 0;
    if(!stamp || C.stamp != stamp || C.aSaved != &aSaved || C.bSaved != &bSaved){
        C.a = scDroneMode::migrated(aSaved); C.b = scDroneMode::migrated(bSaved);
        C.stamp = stamp; C.aSaved = &aSaved; C.bSaved = &bSaved; C.pinned = false;
    }
    const ofJson& a = C.a;
    const ofJson& b = C.b;
    if(!a.is_object() || !b.is_object()) return;
    t = ofClamp(t, 0.0f, 1.0f);
    // the counts first (the routes need their sources): while blending, the larger
    auto count = [&](const char* k, int current, int lo, int hi) {
        const int x = a.value(k, current), y = b.value(k, current);
        return std::clamp(t <= 0.0f ? x : t >= 1.0f ? y : std::max(x, y), lo, hi);
    };
    auto& M = modulation;
    const int nl = count("lfos", M.lfoCount, 1, NUM_LFOS), ne = count("envs", M.envCount, 0, NUM_ENVS),
              nx = count("exts", M.extCount, 0, NUM_EXT);
    const bool countsChanged = nl != M.lfoCount || ne != M.envCount || nx != M.extCount;
    M.lfoCount = nl; M.envCount = ne; M.extCount = nx;

    // the controls: only what changes is set (each sends what it needs)
    // Pinned selectors depend on the pair, the side of t and which selectors
    // a connection drives: rebuilt only when one of those changes.
    const int side = t < 0.5f ? 0 : 1;
    auto pinBlocked = snaps.morph.pinBlocked();
    if(!C.pinned || C.side != side || C.revision != snaps.morph.revision() || C.pinBlocked != pinBlocked){
        static const ofJson none = ofJson::object();
        C.ca = a.contains("controls") ? a["controls"] : none;
        C.cb = b.contains("controls") ? b["controls"] : none;
        {
            auto pinnedA=a,pinnedB=b;snaps.morph.pinSelectors(pinnedA,pinnedB,t);
            if(pinnedA.contains("controls"))C.ca=std::move(pinnedA["controls"]);
            if(pinnedB.contains("controls"))C.cb=std::move(pinnedB["controls"]);
        }
        C.oscA = C.ca; C.oscB = C.cb;
        if(a.contains("_oscillatorCountBlend"))C.oscA[scVoiceCountMorph::key]=a["_oscillatorCountBlend"];
        if(b.contains("_oscillatorCountBlend"))C.oscB[scVoiceCountMorph::key]=b["_oscillatorCountBlend"];
        // snapshots from before the extra filters and the frequency shifter: those at their defaults
        if(defaultSnap.contains("controls")){
            auto isNew = [](std::string k){
                std::replace(k.begin(), k.end(), '_', ' ');
                for(const char* p : {"F2 ", "F3 ", "F4 ", "Freq Shift"}) if(k.rfind(p, 0) == 0) return true;
                return k.find(" Channel Detune") != std::string::npos || k == "Filters" || k == "Filter Routing" || k == "Filter Level" ||
                    (k.rfind("Env",0)==0 && ((k.size()>=6 && k.compare(k.size()-6,6," Delay")==0) ||
                     (k.size()>=5 && k.compare(k.size()-5,5," Hold")==0)));
            };
            for(auto it = defaultSnap["controls"].begin(); it != defaultSnap["controls"].end(); ++it){
                if(!isNew(it.key())) continue;
                if(!C.ca.contains(it.key())) C.ca[it.key()] = it.value();
                if(!C.cb.contains(it.key())) C.cb[it.key()] = it.value();
            }
        }
        C.pinned = true; C.side = side; C.revision = snaps.morph.revision(); C.pinBlocked = std::move(pinBlocked);
    }
    const ofJson& ca = C.ca;
    const ofJson& cb = C.cb;
    if(!drivenByConnection(oscCount.getEscapedName())){
        oscillatorWeights=scVoiceCountMorph::blend(C.oscA,C.oscB,t,oscCount.get(),MAX_OSCS,oscCount.getEscapedName().c_str());
        oscillatorCapacity=std::max(oscs(),scVoiceCountMorph::activeCount(oscillatorWeights));
        oscillatorRetireAt=ofGetElapsedTimef()+0.35f;
    }else {oscillatorWeights.clear();oscillatorCapacity=0;oscillatorRetireAt=-1;}
    for(const auto& control : controls){
        const std::string& k = control.key;
        if(snapExcluded(k) || drivenByConnection(k)) continue;
        const auto ia = ca.find(k), ib = cb.find(k);
        const bool ha = ia != ca.end(), hb = ib != cb.end();
        ofJson v;
        if(ha && hb) v = blendJson(k, *ia, *ib, t, sw);
        else if(hb && sw) v = *ib;
        else if(ha && !sw) v = *ia;
        else continue;
        if(v != control.save()) control.load(v);
    }

    M.morphGenerators(ca, cb, t, "", [this](const std::string& key){ return drivenByConnection(key); });
    M.sendChanged();

    // the matrix
    std::vector<float> ma(NUM_SOURCES * NUM_TARGETS, 0.0f), mb = ma;
    try { if(a.contains("matrix")) ma = scModulation::fitMatrix(a["matrix"].get<std::vector<float>>(), NUM_SOURCES, NUM_TARGETS); } catch(...) {}
    try { if(b.contains("matrix")) mb = scModulation::fitMatrix(b["matrix"].get<std::vector<float>>(), NUM_SOURCES, NUM_TARGETS); } catch(...) {}
    ma.resize(NUM_SOURCES * NUM_TARGETS, 0.0f);
    mb.resize(NUM_SOURCES * NUM_TARGETS, 0.0f);
    M.rescaleSavedMatrix(ma, a.value("params", ofJson::array()));   // older snapshots: amounts in the old ranges
    M.rescaleSavedMatrix(mb, b.value("params", ofJson::array()));
    bool changed = countsChanged;
    for(size_t i = 0; i < M.matrix.size() && i < ma.size(); i++){
        const float v = ofLerp(ma[i], mb[i], t);
        if(std::abs(v - M.matrix[i]) > 1e-5f){ M.matrix[i] = v; changed = true; }
    }
    if(countsChanged) M.refresh();       // sources created / freed, and the routes
    else if(changed) M.sendMatrix();
    M.loadParamsJson(scModulationMorph::parameters(a.value("params",ofJson::array()),
        b.value("params",ofJson::array()),t,ca,cb,[this](const std::string& key){return drivenByConnection(key);}));
    M.applyParamBases();
}

void scAnalogBox::flushMorphSends() {
    sendEnvMode();
    if(pitchDirty){ pitchDirty = false; forStates([this](ofxSCServer*, ServerState& st){ sendPitch(st); }); }
    if(gateDirty){ gateDirty = false; forStates([this](ofxSCServer*, ServerState& st){ sendGate(st,true); }); }
    if(spreadDirty){ spreadDirty = false; forStates([this](ofxSCServer*, ServerState& st){ sendSpread(st); }); }
    // the amp follows the drone / VCA blend on every frame
    ampDirty = false; forStates([this](ofxSCServer*, ServerState& st){ sendAmp(st); });
    for(int s = 0; s < NumStages; s++) if(stageDirty & (1u << s)) sendStageAll(s);
    stageDirty = 0;
}

// ── Library (shared files) and banks ─────────────────────────────────────────
// ── The bar under the header: a slot menu (recall), store, glide, A/B morph,
//    banks. Every one of them publishable. ─────────────────────────────────────
// ════════════════════════════════════════════════════════════════════════════
// Window
// ════════════════════════════════════════════════════════════════════════════

void scAnalogBox::draw(ofEventArgs&) {
    if(showWindow.get()) drawWindow();
    keyboardPiano.finishFrame();
}

void scAnalogBox::drawWindow() {
    const float z = zoom();
    ImGui::SetNextWindowSize(ImVec2(1200 * z, 800 * z), ImGuiCond_FirstUseEver);
    bool open = showWindow.get();
    const std::string title = getWindowId();
    scBoxWindowOnTop();
    if(!ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)){
        ImGui::End();
        if(!open) showWindow = false;
        return;
    }
    if(!open){ showWindow = false; ImGui::End(); return; }
    keyboardPiano.beginContent(pitch, gate, voices.get());
    const float w = ImGui::GetContentRegionAvail().x;

    // ── Header: voices, channels, master, gate mode, voices' levels ─────────
    {
        labelW = 54.0f;
        ImGui::BeginGroup(); sliderInt(voices, "Voices", 170 * z); ImGui::EndGroup();
        ImGui::SameLine(0, 6 * z);
        toggle(extraVoices, allocating() ? ("+" + ofToString(n() - nIn()) + "##xv").c_str() : "Extra##xv");
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Extra Voices: gated, the synth runs up to twice as many voices (16 at most)\n"
                              "and each new note takes a free one, so a note never cuts a release short (no clicks).\n"
                              "Voices stays the number of Gate / Pitch inputs. Now: %d voices.", n());
        ImGui::SameLine(0, 12 * z);
        ImGui::BeginGroup(); sliderInt(outChannels, "Channels", 170 * z); ImGui::EndGroup();
        ImGui::SameLine(0, 12 * z);
        ImGui::BeginGroup(); slider(master, "Master", 170 * z, "%.2f"); ImGui::EndGroup();
        ImGui::SameLine(0, 12 * z);
        labelW = 64.0f;
        toggle(drone, "Drone");
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Drone: every voice plays continuously. Unchecked: follow Gate.");
        ImGui::SameLine(0, 6 * z);
        ImGui::TextColored(ImColor(droning() ? pal::envMod : pal::accent), droning() ? "droning" : "gated");
        ImGui::SameLine(0, 12 * z);
        if(ImGui::Button("Reset LFOs")) resetLFOs.trigger();
    }
    snaps.drawBar(w);

    if(ImGui::BeginTabBar("##abTabs")){
        auto tab = [&](const char* name, std::function<void(float)> body, ImGuiTabItemFlags flags = 0){
            if(!ImGui::BeginTabItem(name, nullptr, flags)) return;
            ImGui::BeginChild((std::string("##abTab") + name).c_str(), ImVec2(0, 0), false);
            ImGui::Spacing();
            const float tw = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
            labelW = 70.0f;
            body(tw);
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        tab("Oscillators", [this](float tw){ drawOscTab(tw); });
        tab("Filter", [this](float tw){ drawFilterTab(tw); });
        tab("Envelopes", [this](float tw){
            if(!vcaOn()) ImGui::TextColored(ImColor(pal::envMod), "No envelope on Amp: the voices drone. Route an envelope to Amp (Routing) to shape them.");
            modulation.drawEnvelopes(tw);
        }, modulation.jumpFlags(scModulation::JumpEnvelopes));
        tab("LFOs", [this](float tw){ modulation.drawLfos(tw); }, modulation.jumpFlags(scModulation::JumpLfos));
        tab("Routing", [this](float tw){ modulation.drawRouting(tw); });
        tab("Panning", [this](float tw){ drawPanTab(tw); });
        tab("Effects", [this](float tw){ drawFxTab(tw); });
        ImGui::EndTabBar();
    }
    scKeyboardPiano::endContent();
    ImGui::End();
}

// ── Oscillators: the cards (4 per row), then the mixer's other sources and
//    the pitch ────────────────────────────────────────────────────────────────
void scAnalogBox::drawOscCard(int k, float w) {
    const float z = zoom();
    Osc& O = osc[k];
    ImGui::PushID(k);
    ImGui::BeginGroup();
    const std::string title = "Osc " + ofToString(k + 1);
    sectionHeader(title.c_str(), w, nullptr, pal::osc[k]);
    {   // its waveform, as MorphOsc reads it
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float h = 64.0f * z;
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
        canvas(dl, a, b);
        dl->AddLine(ImVec2(a.x, (a.y + b.y) * 0.5f), ImVec2(b.x, (a.y + b.y) * 0.5f), pal::grid);
        std::vector<ImVec2> pts;
        const int N = 160;
        for(int i = 0; i <= N; i++){
            const double ph = std::fmod(2.0 * i / N, 1.0);   // two cycles
            const float y = morphShape(i == N ? 0.999999 : ph, O.skew.get(), O.round.get(), O.width.get(), O.centered.get());
            pts.push_back(ImVec2(a.x + w * i / N, (a.y + b.y) * 0.5f - y * h * 0.42f));
        }
        dl->AddPolyline(pts.data(), (int)pts.size(), pal::osc[k], 0, 1.8f * z);
        if(O.sync.get() && k > 0) dl->AddText(ImVec2(b.x - 40 * z, a.y + 2 * z), pal::envMod, "SYNC");
        ImGui::Dummy(ImVec2(w, h));
    }
    sliderVec(O.level, "Level", w, "%.2f");
    {   // octave / semitones / cents on one row
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Tune");
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        const float sp = ImGui::GetStyle().ItemSpacing.x;
        const float cw = (w - labelW * z - 2 * sp) / 3.0f;
        ImGui::SetNextItemWidth(cw);
        int o = O.oct.get();
        if(ImGui::SliderInt("##oct", &o, -4, 4, "%+d oct")) O.oct = o;
        publishedUnderline(O.oct.getEscapedName()); publishMenu(O.oct.getEscapedName());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(cw);
        float s = O.semi.get();
        if(ImGui::SliderFloat("##semi", &s, -24, 24, "%+.0f st")) O.semi = ImGui::GetIO().KeyShift ? s : std::round(s);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Semitones (Shift: in between)");
        publishedUnderline(O.semi.getEscapedName()); publishMenu(O.semi.getEscapedName());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(cw);
        float f = O.fine.get();
        if(ImGui::SliderFloat("##fine", &f, -100, 100, "%+.0f ct")) O.fine = f;
        publishedUnderline(O.fine.getEscapedName()); publishMenu(O.fine.getEscapedName());
    }
    slider(O.channelDetune, "Ch Detune", w, "%+.1f ct");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Total cents from first to last output, centered on Fine. Negative reverses the order. Zero on all oscillators shares one bank.");
    slider(O.ratio, "Ratio", w, "x%.3f", true);
    slider(O.skew, "Skew", w, "%+.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("-1 / +1: saw (down / up), 0: symmetric");
    slider(O.round, "Round", w, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("0 triangle (saw with Skew), 0.5 sine, 1 square");
    slider(O.width, "Width", w, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Below 0.5 the shape narrows into a pulse (PWM), above it widens");
    slider(O.noise, "Noise", w, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Noise added to this oscillator (into its FM and ring too)");
    toggle(O.centered, "Centered");
    if(k > 0){ ImGui::SameLine(); toggle(O.sync, "Sync to Osc 1"); }
    {   // FM: from which oscillator, how much
        if(O.fmFrom.get() > oscs()) O.fmFrom = 0;
        combo(O.fmFrom, "FM", w);   // FM off, from Osc 1.. (syncDropdowns)
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Phase modulation by another oscillator (itself: feedback FM)");
        if(O.fmFrom.get() > 0) sliderVec(O.fm, "FM Index", w, "%.2f");
    }
    ImGui::EndGroup();
    ImGui::PopID();
}

void scAnalogBox::drawOscTab(float w) {
    const float z = zoom();
    const float cw = colW(w, 4);
    // the oscillators, 4 per row
    for(int k = 0; k < oscs(); k++){
        if(k % 4) ImGui::SameLine(0, gapW());
        drawOscCard(k, cw);
    }
    // the add / remove card
    if(oscs() % 4) ImGui::SameLine(0, gapW());
    ImGui::BeginGroup();
    sectionHeader("Oscillators", cw);
    ImGui::TextColored(ImColor(pal::textDim), "%d in use (up to %d)", oscs(), MAX_OSCS);
    if(oscs() < MAX_OSCS && ImGui::Button("+  Add oscillator", ImVec2(cw, 0))){
        const int k = oscs();
        // a new one: a copy of the one before, an octave down (a sub)
        osc[k].oct = std::max(-4, osc[k - 1].oct.get() - 1);
        oscCount = oscs() + 1;
    }
    if(oscs() > 1 && ImGui::Button(("Remove Osc " + ofToString(oscs())).c_str(), ImVec2(cw, 0))){
        for(int j = 0; j < MAX_OSCS; j++) if(osc[j].fmFrom.get() == oscs()) osc[j].fmFrom = 0;
        oscCount = oscs() - 1;
    }
    publishMenu(oscCount.getEscapedName());
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::Spacing();
    // noise, ring, pitch
    ImGui::BeginGroup();
    sectionHeader("Noise", cw, nullptr, IM_COL32(220, 220, 225, 255));
    sliderVec(noiseLevel, "Level", cw, "%.2f");
    slider(noiseColor, "Color", cw, "%+.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("-1 dark .. 0 white .. +1 bright");
    nextCol();
    sectionHeader("Ring 1 x 2", cw, nullptr, IM_COL32(232, 146, 104, 255));
    if(oscs() < 2) ImGui::TextColored(ImColor(pal::textDim), "Add a second oscillator.");
    else sliderVec(ringLevel, "Level", cw, "%.2f");
    nextCol();
    sectionHeader("Pitch", cw);
    labelW = 62.0f;
    slider(glide, "Glide", cw, "%.3f s", true);
    sliderVec(transpose, "Transpose", cw, "%+.2f st");
    sliderVec(detune, "Detune", cw, "%.2f st");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("A random offset per voice, up to this many semitones");
    slider(velSens, "Vel Sens", cw, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("How much Velocity sets the level (0: not at all)");
    slider(drift, "Drift", cw, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each oscillator wanders a little, as an analog one");
    nextCol();
    sectionHeader("Vibrato", cw);
    slider(vibRate, "Rate", cw, "%.2f Hz");
    slider(vibRand, "Rate Rnd", cw, "%.2f");
    slider(vibAmt, "Depth", cw, "%.2f st");
    labelW = 70.0f;
    ImGui::EndGroup();
}

// ── Filters: a card each (added at will), their routing, the response ──────
void scAnalogBox::drawFilterCard(int k, float cw) {
    const FilterRef f = filterRef(k);
    const bool comb = f.mode->get() == kComb;
    ImGui::BeginGroup();
    ImGui::PushID(k);
    sectionHeader(("Filter " + ofToString(k + 1)).c_str(), cw, f.on, pal::osc[k % 6]);
    const int modeWas = f.mode->get();
    combo(*f.mode, "Mode", cw);
    if(f.mode->get() == kComb && modeWas != kComb){
        // a comb plays the note: tracked, at the note itself
        *f.keyTrack = 1.0f;
        *f.cutoff = std::vector<float>{60.0f};
        if(first(f.res->get(), 0.0f) < 0.6f) *f.res = std::vector<float>{0.9f};
    }
    if(f.mode->get() != modeWas) syncDropdowns();   // the type names, this frame
    combo(*f.type, "Type", cw);
    if(comb && ImGui::IsItemHovered())
        ImGui::SetTooltip("Feedback +: rings at the pitch (its harmonics)\nFeedback -: an octave down, odd harmonics (hollow)\n"
                          "Feedforward: notches between / on the harmonics (phasey)");
    const float note = first(f.cutoff->get(), 84.0f);
    const float fc = 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f);
    std::string fmt;
    if(comb && f.keyTrack->get() > 0.99f) fmt = (note >= 60.0f ? "+" : "") + ofToString(note - 60.0f, 1) + " st from the note";
    else fmt = ofToString(note, 1) + "  (" + (fc >= 1000 ? ofToString(fc / 1000.0f, 2) + " kHz)" : ofToString(fc, 0) + " Hz)");
    if(comb && f.cutoff->get().size() <= 1){
        // a comb rings at its pitch: whole semitones from the note (else it beats against it)
        static const char* intervals[] = {"unison", "minor 2nd", "2nd", "minor 3rd", "3rd", "4th", "tritone", "5th",
                                          "minor 6th", "6th", "minor 7th", "7th"};
        const bool tracked = f.keyTrack->get() > 0.99f;
        int st = (int)std::lround(note - 60.0f);
        const int pc = ((st % 12) + 12) % 12;
        const std::string label = tracked ? ofToString(st >= 0 ? "+" : "") + "%d st  " + intervals[pc] +
                                            (std::abs(st) >= 12 ? " + " + ofToString(std::abs(st) / 12) + " oct" : std::string())
                                          : std::string("note %d");
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Pitch");
        publishedUnderline(f.cutoff->getEscapedName());
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * zoom());
        ImGui::SetNextItemWidth(cw - labelW * zoom());
        int v = tracked ? st : (int)std::lround(note);
        if(ImGui::SliderInt(("##combPitch" + ofToString(k)).c_str(), &v, tracked ? -36 : 0, tracked ? 60 : 140, label.c_str()))
            *f.cutoff = std::vector<float>{(float)(tracked ? 60 + v : v)};
        publishMenu(f.cutoff->getEscapedName());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Whole semitones (right-click: type any value). With Key Track 1, from the note played.%s",
                                                     std::abs(note - std::round(note)) > 0.01f ? "\nNow between semitones: it will beat against the notes" : "");
        if(tracked){
            for(const auto& [name, semis] : std::vector<std::pair<const char*, int>>{{"1", 0}, {"5", 7}, {"8", 12}, {"12", 19}, {"15", 24}}){
                if(ImGui::SmallButton((std::string(name) + "##cp" + ofToString(k) + name).c_str())) *f.cutoff = std::vector<float>{(float)(60 + semis)};
                if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", semis == 0 ? "The note" : semis == 7 ? "A 5th up" : semis == 12 ? "An octave up" : semis == 19 ? "An octave and a 5th up" : "Two octaves up");
                ImGui::SameLine(0, 3);
            }
            ImGui::NewLine();
        }
    }else{
        sliderVec(*f.cutoff, comb ? "Pitch" : "Cutoff", cw, fmt.c_str());
        if(comb && ImGui::IsItemHovered()) ImGui::SetTooltip("With Key Track 1: 60 is the note played (72 an octave up)");
    }
    sliderVec(*f.res, comb ? "Feedback" : "Resonance", cw, "%.2f");
    slider(*f.keyTrack, "Key Track", cw, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("1: follows the note (one octave per octave)");
    slider(*f.drive, "Drive", cw, "%.1f dB");
    slider(*f.sat, "Saturation", cw, "%.2f");
    slider(*f.feedback, comb ? "Damping" : "Feedback", cw, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip(comb ? "Darkens each repeat (a low-pass in the comb's loop)"
                                                      : "The output back into the input, through a saturator");
    slider(*f.level, "Level", cw, "%.2f");
    if(k == 0){
        slider(hpf, "HPF", cw, "%.0f Hz", true);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("A high-pass before the filters (10 Hz: off)");
    }
    if(k > 0 && k == filters() - 1 && ImGui::Button(("Remove Filter " + ofToString(k + 1)).c_str(), ImVec2(cw, 0))) filterCount = filters() - 1;
    ImGui::PopID();
    ImGui::EndGroup();
}

void scAnalogBox::drawFilterTab(float w) {
    const float z = zoom();
    const float cw = colW(w, 4);
    for(int k = 0; k < filters(); k++){
        if(k) ImGui::SameLine(0, gapW());
        drawFilterCard(k, cw);
    }
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::BeginGroup();
    sectionHeader("Filters", cw);
    {
        int r = filterRouting.get();
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Routing");
        publishedUnderline(filterRouting.getEscapedName());
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        ImGui::SetNextItemWidth(cw - labelW * z);
        const auto routings = dropdowns.names(filterRouting.getEscapedName());
        if(ImGui::Combo("##fRouting", &r, routings.data(), (int)routings.size())) filterRouting = r;
        publishMenu(filterRouting.getEscapedName());
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Series: each filter into the next (1 -> 2 -> ...)\nParallel: all from the oscillators, summed (Level: each one's share)");
    }
    ImGui::TextColored(ImColor(pal::textDim), "%d in use (up to %d)", filters(), MAX_FILTERS);
    if(filters() < MAX_FILTERS && ImGui::Button("+  Add filter", ImVec2(cw, 0))){
        auto& f = moreF[filters() - 1];
        // a new one: on, a gentle band pass up high (or a comb, from its Mode)
        f.on = true;
        filterCount = filters() + 1;
    }
    publishMenu(filterCount.getEscapedName());
    for(int pass = 0; pass < 2; pass++){   // Env 2 / LFO 1 -> Cutoff 1, straight from the matrix
        const int source = pass == 0 ? SRC_ENV + 1 : 0;
        const bool has = pass == 0 ? modulation.envCount >= 2 : modulation.lfoCount >= 1;
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(pass == 0 ? "Env 2" : "LFO 1");
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        ImGui::SetNextItemWidth(cw - labelW * z);
        float v = matrixCell(source, TCut);
        if(!has) ImGui::TextColored(ImColor(pal::textDim), pass == 0 ? "add a second envelope" : "add an LFO");
        else if(ImGui::SliderFloat(pass == 0 ? "##envCut" : "##lfoCut", &v, -1.0f, 1.0f, "%+.2f -> Cutoff 1")) setMatrixCell(source, TCut, v);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("The Routing matrix's cell: %+.0f semitones at its peak (F2.. Cutoff: their own columns)", v * kTargetRange[TCut]);
    }
    nextCol();
    const float rw = cw * 3 + gapW() * 2;
    sectionHeader("Response", rw);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float h = 170.0f * z;
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + rw, a.y + h);
        canvas(dl, a, b);
        for(float f : {100.0f, 1000.0f, 10000.0f}){
            const float x = a.x + rw * std::log(f / 20.0f) / std::log(1000.0f);
            dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), pal::grid);
        }
        const float zeroY = a.y + h * 0.3f;
        dl->AddLine(ImVec2(a.x, zeroY), ImVec2(b.x, zeroY), pal::gridStrong);
        constexpr int N = 240;
        auto freqAt = [](int i){ return 20.0f * std::pow(1000.0f, i / (float)N); };
        auto plot = [&](const std::function<float(float)>& db, ImU32 col, float thick){
            std::vector<ImVec2> pts;
            for(int i = 0; i <= N; i++) pts.push_back(ImVec2(a.x + rw * i / N, ofClamp(zeroY - db(freqAt(i)) * h / 72.0f, a.y + 1, b.y - 1)));
            dl->AddPolyline(pts.data(), (int)pts.size(), col, 0, thick);
        };
        // a filter as set (combs at a C3 note when tracked)
        auto H = [&](int k, float f, float cutNote, float r){
            const FilterRef fr = filterRef(k);
            if(!fr.on->get()) return std::complex<float>(1.0f, 0.0f) * fr.level->get();
            const float hz = 440.0f * std::pow(2.0f, (cutNote - 69.0f) / 12.0f);
            return filterH(fr.mode->get(), fr.type->get(), f, ofClamp(hz, 10.0f, 20000.0f), r) * fr.level->get();
        };
        auto setNote = [&](int k){ return first(filterRef(k).cutoff->get(), 84.0f); };
        auto setRes = [&](int k){ return first(filterRef(k).res->get(), 0.25f); };
        // each voice's first filter as it is now (key tracking, envelopes, LFOs...)
        const int nv = n();
        if(filterOn.get() && fMode.get() != kComb && (int)visValues.size() >= VIS_CUT + 2 * W){
            for(int v = 0; v < nv; v++){
                const float vn = visValues[VIS_CUT + v], vr = ofClamp(visValues[VIS_CUT + W + v], 0.0f, 1.0f);
                ImColor col = ImColor::HSV(std::fmod(v * 0.61803f, 1.0f), 0.5f, 0.98f);
                col.Value.w = 0.4f;
                plot([&](float f){ return 20.0f * std::log10(std::max(1e-6f, std::abs(H(0, f, vn, vr)))); }, (ImU32)col, 1.0f * z);
                const float hz = 440.0f * std::pow(2.0f, (vn - 69.0f) / 12.0f);
                const float x = a.x + rw * std::log(ofClamp(hz, 20.0f, 20000.0f) / 20.0f) / std::log(1000.0f);
                dl->AddLine(ImVec2(x, b.y - 6 * z), ImVec2(x, b.y), (ImU32)col, 2.0f * z);
            }
        }
        // each filter alone (faint), then all of them together
        const int nf = filters();
        if(nf > 1) for(int k = 0; k < nf; k++){
            const ImU32 c = (pal::osc[k % 6] & 0x00FFFFFF) | 0x60000000;
            plot([&](float f){ return 20.0f * std::log10(std::max(1e-6f, std::abs(H(k, f, setNote(k), setRes(k))))); }, c, 1.2f * z);
        }
        const bool series = filterRouting.get() == 0;
        plot([&](float f){
            std::complex<float> t = series ? std::complex<float>(1.0f, 0.0f) : std::complex<float>(0.0f, 0.0f);
            for(int k = 0; k < nf; k++){ const auto h = H(k, f, setNote(k), setRes(k)); t = series ? t * h : t + h; }
            return 20.0f * std::log10(std::max(1e-6f, std::abs(t)));
        }, (pal::accent & 0x00FFFFFF) | 0xC0000000, 2.2f * z);
        std::string t = nf == 1 ? std::string(kFilterModes[std::clamp(fMode.get(), 0, kComb)]) + "  " +
                                  (fMode.get() == kComb ? kCombTypes : kFilterTypes)[std::clamp(fType.get(), 0, 3)]
                                : ofToString(nf) + " filters in " + (series ? "series" : "parallel");
        dl->AddText(ImVec2(a.x + 4 * z, b.y - ImGui::GetTextLineHeight() - 2 * z), pal::textDim, t.c_str());
        ImGui::Dummy(ImVec2(rw, h));
    }
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::TextColored(ImColor(pal::textDim), "More movement from Routing (F2..F4 Cutoff / Reso columns), or right-click a control: Modulate with.");
}

// ── Effects: two rows of columns ─────────────────────────────────────────────
void scAnalogBox::drawFxTab(float w) {
    const float z = zoom();
    const float cw = colW(w, 5);
    auto disabledIf = [](bool off){ if(off) ImGui::BeginDisabled(); };
    auto endDisabled = [](bool off){ if(off) ImGui::EndDisabled(); };
    ImGui::BeginGroup();
    sectionHeader("Sine Shaper", cw, &shaperOn);
    disabledIf(!shaperOn.get());
    slider(shaperDrive, "Drive", cw, "%.2f");
    slider(shaperMix, "Mix", cw, "%.2f");
    {   // its transfer curve
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float h = std::min(cw * 0.6f, 100.0f * z);
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + cw, a.y + h);
        canvas(dl, a, b);
        const float dr = shaperDrive.get(), mix = shaperMix.get();
        const float dry = std::cos(mix * HALF_PI), wet = std::sin(mix * HALF_PI);
        std::vector<ImVec2> pts;
        for(int i = 0; i <= 100; i++){
            const float x = -1.0f + 2.0f * i / 100.0f;
            const float y = ofClamp(dry * x + wet * std::sin(x * dr), -1.2f, 1.2f);
            pts.push_back(ImVec2(a.x + cw * i / 100.0f, (a.y + b.y) * 0.5f - y * h * 0.42f));
        }
        dl->AddPolyline(pts.data(), (int)pts.size(), pal::envMod, 0, 2.0f * z);
        ImGui::Dummy(ImVec2(cw, h));
    }
    endDisabled(!shaperOn.get());
    nextCol();
    sectionHeader("Saturation", cw, &satOn);
    disabledIf(!satOn.get());
    slider(satDrive, "Drive", cw, "%.1f dB");
    slider(satBias, "Bias", cw, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Even harmonics (warmth)");
    slider(satTone, "Tone", cw, "%.0f Hz", true);
    slider(satOutput, "Output", cw, "%+.1f dB");
    slider(satMix, "Mix", cw, "%.2f");
    endDisabled(!satOn.get());
    nextCol();
    sectionHeader("Ring Modulator", cw, &ringFxOn);
    disabledIf(!ringFxOn.get());
    slider(ringFreq, "Freq", cw, "%.1f Hz", true);
    slider(ringSpread, "Spread", cw, "%.2f st");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each channel's carrier a little apart (semitones across the speakers)");
    slider(ringMix, "Mix", cw, "%.2f");
    endDisabled(!ringFxOn.get());
    nextCol();
    sectionHeader("Freq Shifter", cw, &shiftOn);
    disabledIf(!shiftOn.get());
    slider(shiftHz, "Shift", cw, "%+.1f Hz");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Every partial moves by this many Hz (not a ratio: inharmonic, metallic)");
    slider(shiftSpread, "Spread", cw, "%.1f Hz");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each channel's shift a little apart (Hz across the speakers): width, beating");
    toggle(shiftBoth, "Both sidebands");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Up and down at once (a ring modulator without its carrier)");
    slider(shiftFeed, "Feedback", cw, "%.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("The shifted sound shifted again, each repeat further: barber-pole spirals");
    slider(shiftDelay, "Delay", cw, "%.3f s");
    slider(shiftTone, "Tone", cw, "%.0f Hz", true);
    slider(shiftMix, "Mix", cw, "%.2f");
    endDisabled(!shiftOn.get());
    nextCol();
    sectionHeader("Chorus", cw, &chorusOn);
    disabledIf(!chorusOn.get());
    slider(chorusRate, "Rate", cw, "%.2f Hz", true);
    slider(chorusDepth, "Depth", cw, "%.2f ms");
    slider(chorusDelay, "Delay", cw, "%.1f ms");
    slider(chorusSpread, "Width", cw, "%.2f");
    slider(chorusMix, "Mix", cw, "%.2f");
    endDisabled(!chorusOn.get());
    ImGui::EndGroup();
    ImGui::Spacing();

    ImGui::BeginGroup();
    sectionHeader("EQ", cw, &eqOn);
    for(int b = 0; b < 5; b++) eqEditor.bands[b] = {eqFreq[b].get(), eqGain[b].get(), eqShape[b].get()};
    eqEditor.dbRange = 24.0f; eqEditor.gainLimit = 24.0f;
    eqEditor.qMin = 0.1f; eqEditor.qMax = 20.0f; eqEditor.slopeMin = 0.1f; eqEditor.slopeMax = 4.0f;
    float sr = 48000.0f;
    for(auto* sm : servers) if(sm && sm->getServer()){ sr = (float)serverManager::getSampleRateForServer(sm->getServer()); break; }
    eqEditor.recompute(sr > 0 ? sr : 48000.0f);
    eqEditor.bandMenu = [this](int b){
        ImGui::TextUnformatted(scEQEditor::bandName(b));
        ImGui::Separator();
        auto value = [this](ofParameter<float>& p, const char* label){
            float v = p.get();
            ImGui::SetNextItemWidth(160.0f * zoom());
            if(ImGui::InputFloat(label, &v, 0, 0, "%.3f")) p.set(ofClamp(v, p.getMin(), p.getMax()));
            const auto key = p.getEscapedName();
            const bool pub = published.count(key) != 0;
            if(ImGui::MenuItem((std::string(pub ? "Unpublish " : "Publish ") + label).c_str(), nullptr, false, !isConnected(key))){
                if(pub) unpublish(key); else publish(key);
            }
        };
        value(eqFreq[b], "Freq (Hz)");
        value(eqGain[b], "Gain (dB)");
        value(eqShape[b], scEQEditor::isShelf(b) ? "Slope" : "Q");
    };
    disabledIf(!eqOn.get());
    if(eqEditor.draw(cw, 150.0f * z, scEQEditor::defaultColors(), eqOn.get(), nullptr, 0, "##abEq")){
        for(int b = 0; b < 5; b++){
            eqFreq[b] = eqEditor.bands[b].freqHz;
            eqGain[b] = eqEditor.bands[b].gainDb;
            eqShape[b] = eqEditor.bands[b].shape;
        }
    }
    endDisabled(!eqOn.get());
    nextCol();
    sectionHeader("Echo", cw, &echoOn);
    disabledIf(!echoOn.get());
    toggle(echoBeats, "Sync to tempo");
    if(echoBeats.get()){
        static const std::vector<std::pair<const char*, float>> notes = {
            {"1/32", 0.125f}, {"1/16T", 1.0f / 6.0f}, {"1/16", 0.25f}, {"1/8T", 1.0f / 3.0f}, {"1/16D", 0.375f},
            {"1/8", 0.5f}, {"1/4T", 2.0f / 3.0f}, {"1/8D", 0.75f}, {"1/4", 1.0f}, {"1/2T", 4.0f / 3.0f},
            {"1/4D", 1.5f}, {"1/2", 2.0f}, {"1/2D", 3.0f}, {"1 bar", 4.0f}};
        int k = 0;
        for(int i = 0; i < (int)notes.size(); i++)
            if(std::abs(notes[i].second - echoBeatVal.get()) < std::abs(notes[k].second - echoBeatVal.get())) k = i;
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Delay");
        publishedUnderline(echoBeatVal.getEscapedName());
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        ImGui::SetNextItemWidth(cw - labelW * z);
        if(ImGui::SliderInt("##echoNote", &k, 0, (int)notes.size() - 1, notes[k].first)) echoBeatVal = notes[k].second;
        publishMenu(echoBeatVal.getEscapedName());
    }else{
        slider(echoDelay, "Delay", cw, "%.3f s", true);
    }
    slider(echoFeed, "Feedback", cw, "%.2f");
    slider(echoCutoff, "Cutoff", cw, "%.0f (note)");
    slider(echoResonance, "Resonance", cw, "%.2f");
    combo(echoFilter, "Filter", cw);
    slider(echoPingPong, "Ping-pong", cw, "%.2f");
    slider(echoMix, "Mix", cw, "%.2f");
    endDisabled(!echoOn.get());
    nextCol();
    sectionHeader("Reverb", cw, &rvbOn);
    disabledIf(!rvbOn.get());
    slider(rvbMix, "Mix", cw, "%.2f");
    slider(rvbDecay, "Decay", cw, "%.2f s", true);
    slider(rvbSize, "Size", cw, "%.1f");
    slider(rvbPredelay, "Predelay", cw, "%.0f ms");
    slider(rvbLate, "Late", cw, "%.2f");
    slider(rvbSpread, "Spread", cw, "%+.2f");
    endDisabled(!rvbOn.get());
    nextCol();
    sectionHeader("Reverb Tone", cw);
    disabledIf(!rvbOn.get());
    slider(rvbLowpass, "Lowpass", cw, "%.0f Hz", true);
    slider(rvbHiDamp, "Hi Damp", cw, "%.1f dB");
    slider(rvbLoDamp, "Lo Damp", cw, "%.1f dB");
    slider(rvbModRate, "Mod Rate", cw, "%.3f Hz", true);
    slider(rvbSpin, "Spin", cw, "%.2f");
    slider(rvbWander, "Wander", cw, "%.2f");
    endDisabled(!rvbOn.get());
    ImGui::EndGroup();
    ImGui::TextColored(ImColor(pal::textDim), "Voices -> Shaper -> Saturation -> Ring -> Freq Shifter -> Chorus -> EQ -> Echo -> Reverb, at the speaker count. "
                       "A stage switched off lets its tail ring out, then stops using CPU.");
}

// ── The factory collection: each one the defaults plus its own settings
//    (control names as in the window), its routes [source, target, amount]
//    (Env 1 -> Amp is each one's VCA; sources: LFO 0-7, Env 8-11, Velocity 12, Random 13, Ext 14-21; targets: Pitch 0,
//    Slave Pitch 1, Width 2, Skew 3, Round 4, FM 5, Noise 6, Cutoff 7, Reso 8,
//    Drive 9, Filter Fb 10, Amp 11, Pan 12, F2 Cutoff 13, F2 Reso 14, F3 Cutoff 15,
//    F3 Reso 16, F4 Cutoff 17, F4 Reso 18) and counts ──
std::vector<ofJson> scAnalogBox::factorySnapshots() const {
    static const char* src = R"JSON([
 {"name": "Init Saw", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.4], [8, 11, 1.0]], "set": {}},
 {"name": "Fat Bass", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.45], [12, 7, 0.15], [8, 11, 1.0]], "set": {"Oscillators": 3, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc2 Skew": 1, "Osc2 Round": 0, "Osc2 Semi": 0, "Osc2 Fine": 9, "Osc3 Octave": -1, "Osc3 Round": 1, "Osc3 Level": 0.5, "Cutoff": 52, "Resonance": 0.35, "Filter Mode": 3, "Filter Drive": 9, "Filter Saturation": 0.5, "Key Track": 0.4, "Env2 Attack": 0.002, "Env2 Decay": 0.25, "Env2 Sustain": 0.1, "Env2 Release": 0.2, "Env1 Attack": 0.002, "Env1 Decay": 0.3, "Env1 Sustain": 0.8, "Env1 Release": 0.15, "Glide": 0.04}},
 {"name": "Acid Line", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.6], [12, 8, 0.2], [8, 11, 1.0]], "set": {"Oscillators": 1, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc1 Level": 0.7, "Cutoff": 48, "Resonance": 0.82, "Filter Mode": 3, "Filter Saturation": 0.7, "Filter Drive": 6, "Key Track": 0.3, "Env2 Attack": 0.001, "Env2 Decay": 0.18, "Env2 Sustain": 0.0, "Env2 Release": 0.1, "Env1 Attack": 0.001, "Env1 Decay": 0.25, "Env1 Sustain": 0.6, "Env1 Release": 0.08, "Glide": 0.06, "Echo On": true, "Echo Beats": 0.75, "Echo Mix": 0.2}},
 {"name": "Sync Lead", "lfos": 1, "envs": 3, "routes": [[9, 7, 0.3], [10, 1, 0.75], [0, 0, 0.01], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc1 Level": 0.25, "Osc2 Skew": 1, "Osc2 Round": 0, "Osc2 Semi": 12, "Osc2 Fine": 0, "Osc2 Sync": true, "Osc2 Level": 0.6, "Cutoff": 96, "Resonance": 0.2, "Filter Mode": 1, "Env3 Attack": 0.001, "Env3 Decay": 0.6, "Env3 Sustain": 0.2, "Env3 Release": 0.4, "Vib Amount": 0.15, "Vib Rate": 5.5, "Glide": 0.05, "Echo On": true, "Echo Beats": 0.5, "Echo Mix": 0.25, "Reverb On": true, "Reverb Mix": 0.2}},
 {"name": "PWM Strings", "lfos": 2, "envs": 2, "routes": [[0, 2, 0.6], [1, 2, -0.4], [9, 7, 0.15], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Round": 1, "Osc1 Skew": 0, "Osc1 Width": 0.35, "Osc2 Round": 1, "Osc2 Skew": 0, "Osc2 Width": 0.35, "Osc2 Semi": 0, "Osc2 Fine": -7, "Osc1 Level": 0.45, "Osc2 Level": 0.45, "LFO1 Sync": false, "LFO1 Hz": 0.35, "LFO1 Spread": 1, "LFO2 Sync": false, "LFO2 Hz": 0.21, "Cutoff": 88, "Resonance": 0.1, "Filter Mode": 1, "HPF": 120, "Env1 Attack": 0.6, "Env1 Decay": 1.0, "Env1 Sustain": 0.85, "Env1 Release": 1.6, "Detune": 0.12, "Drift": 0.3, "Chorus On": true, "Chorus Mix": 0.6, "Reverb On": true, "Reverb Mix": 0.35, "Reverb Decay": 5}},
 {"name": "Brass", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.45], [12, 7, 0.2], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc2 Skew": 1, "Osc2 Round": 0, "Osc2 Semi": 0, "Osc2 Fine": 5, "Cutoff": 60, "Resonance": 0.15, "Filter Mode": 1, "Env2 Attack": 0.08, "Env2 Decay": 0.5, "Env2 Sustain": 0.5, "Env2 Release": 0.4, "Env1 Attack": 0.05, "Env1 Decay": 0.4, "Env1 Sustain": 0.85, "Env1 Release": 0.3, "Vib Amount": 0.08, "Drift": 0.25, "Reverb On": true, "Reverb Mix": 0.2}},
 {"name": "FM Bell", "lfos": 1, "envs": 2, "routes": [[9, 5, 0.6], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 0, "Osc1 Round": 0.5, "Osc1 Level": 0.0, "Osc1 Ratio": 3.5, "Osc2 Skew": 0, "Osc2 Round": 0.5, "Osc2 Semi": 0, "Osc2 Fine": 0, "Osc2 Level": 0.7, "Osc2 FM From": 1, "Osc2 FM": 0.4, "Filter On": false, "Env2 Attack": 0.001, "Env2 Decay": 1.2, "Env2 Sustain": 0.0, "Env2 Release": 1.5, "Env1 Attack": 0.001, "Env1 Decay": 2.5, "Env1 Sustain": 0.0, "Env1 Release": 2.0, "Reverb On": true, "Reverb Mix": 0.35, "Reverb Decay": 6, "Echo On": true, "Echo Mix": 0.15}},
 {"name": "Wobble", "lfos": 1, "envs": 2, "routes": [[0, 7, 0.55], [0, 9, 0.3], [8, 11, 1.0]], "set": {"Oscillators": 3, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc2 Round": 1, "Osc2 Skew": 0, "Osc2 Semi": 0, "Osc2 Fine": 0, "Osc3 Octave": -1, "Osc3 Round": 0.5, "Osc3 Skew": 0, "Osc3 Level": 0.5, "LFO1 Sync": true, "LFO1 Beats": 0.5, "LFO1 Round": 0.5, "Cutoff": 50, "Resonance": 0.55, "Filter Mode": 3, "Filter Drive": 12, "Filter Saturation": 0.6, "Env1 Attack": 0.005, "Env1 Sustain": 1, "Env1 Release": 0.2, "Saturation On": true, "Saturation Drive": 8}},
 {"name": "Noise Sweep", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.7], [8, 11, 1.0]], "set": {"Oscillators": 1, "Osc1 Level": 0.0, "Noise": 0.8, "Noise Color": 0.2, "Cutoff": 30, "Resonance": 0.75, "Filter Mode": 0, "Filter Type": 1, "Env2 Attack": 2.5, "Env2 Decay": 3.0, "Env2 Sustain": 0.3, "Env2 Release": 3.0, "Env1 Attack": 1.5, "Env1 Sustain": 1, "Env1 Release": 3.0, "Reverb On": true, "Reverb Mix": 0.5, "Reverb Decay": 8}},
 {"name": "Pluck", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.55], [12, 7, 0.25], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 0.6, "Osc1 Round": 0.2, "Osc2 Round": 1, "Osc2 Skew": 0, "Osc2 Width": 0.2, "Osc2 Semi": 12, "Osc2 Fine": 3, "Osc2 Level": 0.3, "Cutoff": 46, "Resonance": 0.3, "Filter Mode": 2, "Key Track": 0.7, "Env2 Attack": 0.001, "Env2 Decay": 0.22, "Env2 Sustain": 0.0, "Env2 Release": 0.2, "Env1 Attack": 0.001, "Env1 Decay": 0.6, "Env1 Sustain": 0.0, "Env1 Release": 0.4, "Echo On": true, "Echo Beats": 0.375, "Echo Mix": 0.3, "Echo Ping-pong": 0.8, "Reverb On": true, "Reverb Mix": 0.25}},
 {"name": "Ring Drone", "lfos": 2, "envs": 1, "routes": [[0, 1, 0.08], [1, 7, 0.25], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Round": 0.5, "Osc1 Skew": 0, "Osc2 Round": 0.3, "Osc2 Skew": 0.4, "Osc2 Semi": 7, "Osc2 Fine": 0, "Ring": 0.6, "Osc1 Level": 0.2, "Osc2 Level": 0.2, "LFO1 Sync": false, "LFO1 Hz": 0.05, "LFO1 Noise": true, "LFO1 Noise Scale": 3, "LFO2 Sync": false, "LFO2 Hz": 0.11, "LFO2 Spread": 1, "Cutoff": 80, "Resonance": 0.4, "Filter Mode": 1, "Filter Feedback": 0.3, "Env1 Attack": 2, "Env1 Sustain": 1, "Env1 Release": 4, "Drift": 0.6, "Chorus On": true, "Reverb On": true, "Reverb Mix": 0.45, "Reverb Decay": 10}},
 {"name": "Screaming Feedback", "lfos": 1, "envs": 2, "routes": [[9, 7, 0.3], [0, 10, 0.3], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc2 Round": 1, "Osc2 Skew": 0, "Osc2 Width": 0.15, "Osc2 Semi": 0, "Osc2 Fine": 12, "Cutoff": 70, "Resonance": 0.9, "Filter Mode": 2, "Filter Drive": 18, "Filter Saturation": 0.8, "Filter Feedback": 0.55, "LFO1 Sync": true, "LFO1 Beats": 2, "Shaper On": true, "Shaper Drive": 1.5, "Shaper Mix": 0.4, "Echo On": true, "Echo Mix": 0.2}},
 {"name": "Comb Pluck", "lfos": 1, "envs": 2, "routes": [[9, 6, 1.0], [8, 11, 1.0]], "set": {"Oscillators": 1, "Osc1 Level": 0.0, "Noise": 0.001, "Noise Color": 0.2, "Filter Mode": 4, "Filter Type": 0, "Cutoff": 60, "Key Track": 1, "Resonance": 0.97, "Filter Feedback": 0.3, "Filters": 2, "F2 Mode": 1, "F2 Type": 0, "F2 Cutoff": 100, "F2 Resonance": 0.1, "F2 Key Track": 0.5, "Env2 Attack": 0.001, "Env2 Decay": 0.03, "Env2 Sustain": 0.0, "Env2 Release": 0.03, "Env1 Attack": 0.001, "Env1 Decay": 2.0, "Env1 Sustain": 0.0, "Env1 Release": 1.5, "Reverb On": true, "Reverb Mix": 0.25}},
 {"name": "Hollow Comb Drone", "lfos": 2, "envs": 1, "routes": [[0, 7, 0.08], [1, 13, 0.1], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc2 Skew": 1, "Osc2 Round": 0, "Osc2 Semi": 0, "Osc2 Fine": 7, "Filter Mode": 4, "Filter Type": 1, "Cutoff": 72, "Key Track": 1, "Resonance": 0.85, "Filter Feedback": 0.5, "Filters": 2, "F2 Mode": 3, "F2 Type": 0, "F2 Cutoff": 90, "F2 Resonance": 0.3, "Filter Routing": 0, "LFO1 Sync": false, "LFO1 Hz": 0.07, "LFO2 Sync": false, "LFO2 Hz": 0.11, "Env1 Attack": 1.5, "Env1 Sustain": 1, "Env1 Release": 3, "Drift": 0.4, "Freq Shift On": true, "Freq Shift": 0.3, "Freq Shift Spread": 0.6, "Freq Shift Mix": 0.5, "Reverb On": true, "Reverb Mix": 0.4, "Reverb Decay": 8}},
 {"name": "Parallel Formants", "lfos": 1, "envs": 1, "routes": [[0, 7, 0.06], [0, 13, -0.06], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc2 Skew": 1, "Osc2 Round": 0, "Osc2 Semi": 0, "Osc2 Fine": -6, "Filters": 3, "Filter Routing": 1, "Filter Mode": 0, "Filter Type": 1, "Cutoff": 74, "Resonance": 0.75, "Key Track": 0, "F2 Mode": 0, "F2 Type": 1, "F2 Cutoff": 86, "F2 Resonance": 0.75, "F2 Key Track": 0, "F2 Level": 0.8, "F3 Mode": 0, "F3 Type": 1, "F3 Cutoff": 98, "F3 Resonance": 0.7, "F3 Key Track": 0, "F3 Level": 0.5, "LFO1 Sync": false, "LFO1 Hz": 0.2, "Env1 Attack": 0.15, "Env1 Sustain": 1, "Env1 Release": 0.6, "Vib Amount": 0.12, "Chorus On": true, "Reverb On": true, "Reverb Mix": 0.3}},
 {"name": "Shifted Bells", "lfos": 1, "envs": 1, "routes": [[8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 0, "Osc1 Round": 0.5, "Osc2 Skew": 0, "Osc2 Round": 0.5, "Osc2 Semi": 19, "Osc2 Fine": 0, "Osc2 Level": 0.3, "Filter On": false, "Env1 Attack": 0.001, "Env1 Decay": 2.2, "Env1 Sustain": 0.0, "Env1 Release": 1.8, "Freq Shift On": true, "Freq Shift": 137, "Freq Shift Spread": 4, "Freq Shift Feedback": 0.5, "Freq Shift Delay": 0.18, "Freq Shift Tone": 7000, "Freq Shift Mix": 0.6, "Reverb On": true, "Reverb Mix": 0.3, "Reverb Decay": 5}},
 {"name": "Sub Pad", "lfos": 2, "envs": 2, "routes": [[0, 4, 0.4], [1, 3, 0.3], [9, 7, 0.2], [8, 11, 1.0]], "set": {"Oscillators": 3, "Osc1 Round": 0.2, "Osc1 Skew": 0.3, "Osc2 Round": 0.6, "Osc2 Skew": -0.3, "Osc2 Semi": 0, "Osc2 Fine": -8, "Osc3 Octave": -1, "Osc3 Round": 0.5, "Osc3 Skew": 0, "Osc3 Level": 0.45, "LFO1 Sync": false, "LFO1 Hz": 0.13, "LFO1 Spread": 1, "LFO2 Sync": false, "LFO2 Hz": 0.07, "LFO2 Spread": 1, "Cutoff": 74, "Resonance": 0.2, "Filter Mode": 3, "Env1 Attack": 1.2, "Env1 Decay": 1.5, "Env1 Sustain": 0.9, "Env1 Release": 2.5, "Detune": 0.1, "Drift": 0.4, "Chorus On": true, "Chorus Mix": 0.5, "Reverb On": true, "Reverb Mix": 0.4, "Reverb Decay": 6}},
 {"name": "Blade Runner Brass", "lfos": 1, "envs": 2, "exts": 1, "routes": [[9, 7, 0.9], [12, 7, 0.3], [14, 7, 0.4], [8, 11, 1.0]], "set": {"Oscillators": 2, "Osc1 Skew": 1, "Osc1 Round": 0, "Osc1 Fine": -5, "Osc1 Level": 0.5, "Osc2 Skew": 1, "Osc2 Round": 0, "Osc2 Semi": 0, "Osc2 Fine": 6, "Osc2 Level": 0.5, "Filter Mode": 0, "Filter Type": 0, "Cutoff": 54, "Resonance": 0.12, "Key Track": 0.5, "HPF": 60, "Filter Saturation": 0.2, "Env2 Attack": 0.12, "Env2 Attack Curve": -1, "Env2 Decay": 1.8, "Env2 Sustain": 0.55, "Env2 Release": 1.6, "Env1 Attack": 0.04, "Env1 Decay": 1.0, "Env1 Sustain": 0.9, "Env1 Release": 1.8, "Vel Sens": 0.6, "Vib Amount": 0.06, "Vib Rate": 5.5, "Vib Rate Random": 0.3, "Detune": 0.08, "Drift": 0.35, "Reverb On": true, "Reverb Mix": 0.4, "Reverb Decay": 5.5, "Reverb Size": 45, "Reverb Predelay": 40, "Reverb Lowpass": 6000, "Reverb Hi Damp": 9}}
])JSON";
    std::vector<ofJson> out;
    ofJson list;
    try { list = ofJson::parse(src); } catch(const std::exception& e) { ofLogError("scAnalogBox") << "factory snapshots: " << e.what(); return out; }
    std::map<std::string, std::string> keyOf;
    for(const auto& c : controls) keyOf[c.name] = c.key;
    for(const auto& f : list){
        ofJson s = defaultSnap;
        auto& c = s["controls"];
        for(auto it = f["set"].begin(); it != f["set"].end(); ++it){
            auto k = keyOf.find(it.key());
            if(k == keyOf.end() || !c.contains(k->second)){ ofLogWarning("scAnalogBox") << "factory: no control " << it.key(); continue; }
            const ofJson& d = c[k->second];
            const ofJson& v = it.value();
            if(d.is_array()) c[k->second] = v.is_array() ? v : ofJson::array({v.get<float>()});
            else if(d.is_boolean()) c[k->second] = v.is_boolean() ? v.get<bool>() : v.get<float>() > 0.5f;
            else if(d.is_number_integer()) c[k->second] = (int)std::lround(v.get<float>());
            else c[k->second] = v.get<float>();
        }
        std::vector<float> m(NUM_SOURCES * NUM_TARGETS, 0.0f);
        for(const auto& r : f["routes"]){
            const int so = r[0].get<int>(), ta = r[1].get<int>();
            if(so >= 0 && so < NUM_SOURCES && ta >= 0 && ta < NUM_TARGETS) m[so * NUM_TARGETS + ta] = r[2].get<float>();
        }
        // the routes are written in the older ranges and polarity: rescaled, and
        // without a polarity entry their LFO routes swing around the value
        modulation.rescaleSavedMatrix(m, ofJson::array());
        if(s.contains("params") && s["params"].is_array()){
            ofJson params = ofJson::array();
            for(const auto& e : s["params"]) if(!(e.is_object() && e.value("key", std::string()) == "@routes")) params.push_back(e);
            s["params"] = params;
        }
        s["matrix"] = m;
        s["lfos"] = f.value("lfos", 1);
        s["envs"] = f.value("envs", 1);
        s["exts"] = f.value("exts", defaultSnap.value("exts", 0));
        s["name"] = f["name"];
        out.push_back(s);
    }
    return out;
}

// Mixer Pro "Mute Pauses Sources" (scNode.h): the root group holds every
// synth of the node, and pausing a group keeps its children's own run flags.
void scAnalogBox::applyGraphSuspended(ofxSCServer* server, bool suspended) {
    setGraphSuspendedFlag(server, suspended);
    const auto it = states.find(server);
    if(it != states.end() && it->second.created && it->second.root) it->second.root->run(runsOn(server));
}
