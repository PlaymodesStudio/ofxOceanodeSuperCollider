//
//  scBoxFxStandard.h
//  ofxOceanodeSuperCollider
//
//  The Boxes' standard effects (MixerPro's EQ, Echo and Reverb SynthDefs:
//  mixerProEQ, mixerProEcho, mixerProRvb) as one set of parameters: their
//  names and ranges (which are preset keys: never change them), what each
//  stage's synth is sent, and how long a stage rings after it is switched
//  off. shared/scFxChain.h starts, routes and tails off the stages; this
//  holds what every Box said of these three in the same words.
//
//  A Box inherits it beside its node class and keeps its own stage list (a
//  compressor or a saturator before these, another echo model), its On
//  switches' morphing, its window and its registry:
//
//      class scMyBox : public ..., public scBoxFxStandard { ... };
//      setupEq([&](auto& p) { reg(p, toStages); });          // in setup
//      setupEcho([&](auto& p) { reg(p, toStages); }, false);
//      setupReverb([&](auto& p) { reg(p, toStages); });
//      sendEcho(batch, on, bpm);                              // in sendStage
//
//  The order parameters are registered in is each Box's own, as before
//  (setupEcho's switchesFirst). A Box that treats a stage's On apart from its
//  values (On rebuilds the chain, a value only re-sends its stage) gives two
//  registrations: setupEq(regOn, regValue).
//

#pragma once

#include "ofParameter.h"
#include "ofMath.h"
#include "imgui.h"
#include "../../../ui/scEQEditor.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// The starting values a Box may have of its own (they are what a preset
// without that key loads: never change one a Box has shipped with).
struct scBoxFxEchoDefaults { bool sync = true; float feed = 0.45f, pingPong = 0.5f, mix = 0.3f; };
struct scBoxFxReverbDefaults { float mix = 0.3f, decay = 3.0f, predelay = 20.0f, lowpass = 10000.0f; };

struct scBoxFxStandard {
    ofParameter<bool> eqOn;
    ofParameter<float> eqGain[5], eqFreq[5], eqShape[5];
    ofParameter<bool> echoOn, echoBeats;
    ofParameter<int> echoFilter;
    ofParameter<float> echoDelay, echoBeatVal, echoFeed, echoCutoff, echoResonance, echoPingPong, echoMix;
    ofParameter<bool> rvbOn;
    ofParameter<float> rvbMix, rvbDecay, rvbSize, rvbPredelay, rvbLate, rvbSpread, rvbLowpass,
                       rvbHiDamp, rvbLoDamp, rvbModRate, rvbSpin, rvbWander;

    // ── Parameters: named, ranged, and handed to the Box's registry ─────────
    // bandNames: a Box's own five band names where it shipped with others (they are in its preset keys)
    template<class Reg> void setupEq(Reg&& reg, const char* const* bandNames = nullptr) { setupEq(reg, reg, bandNames); }
    template<class RegOn, class Reg> void setupEq(RegOn&& regOn, Reg&& reg, const char* const* bandNames = nullptr) {
        eqOn.set("EQ On", false); regOn(eqOn);
        static const char* const standard[5] = {"Low", "Lo Mid", "Mid", "Hi Mid", "High"};
        const char* const* names = bandNames != nullptr ? bandNames : standard;
        const float freqs[5] = {80, 250, 1000, 4000, 12000};
        for(int b = 0; b < 5; b++) {
            const bool shelf = scEQEditor::isShelf(b);
            eqGain[b].set(std::string("EQ ") + names[b], 0.0f, -24.0f, 24.0f);
            eqFreq[b].set(std::string("EQ ") + names[b] + " Freq", freqs[b], 20.0f, 20000.0f);
            eqShape[b].set(std::string("EQ ") + names[b] + (shelf ? " Slope" : " Q"), 1.0f, 0.1f, shelf ? 4.0f : 20.0f);
            for(auto* p : {&eqGain[b], &eqFreq[b], &eqShape[b]}) reg(*p);
        }
    }
    // switchesFirst: Sync and Filter registered before the sliders (else after)
    template<class Reg> void setupEcho(Reg&& reg, bool switchesFirst, const scBoxFxEchoDefaults& d = {}) { setupEcho(reg, reg, switchesFirst, d); }
    template<class RegOn, class Reg> void setupEcho(RegOn&& regOn, Reg&& reg, bool switchesFirst, const scBoxFxEchoDefaults& d = {}) {
        echoOn.set("Echo On", false);
        echoDelay.set("Echo Delay", 0.375f, 0.005f, 4.0f);
        echoBeats.set("Echo Sync", d.sync);
        echoBeatVal.set("Echo Beats", 0.75f, 0.0625f, 4.0f);
        echoFeed.set("Echo Feed", d.feed, 0.0f, 0.98f);
        echoCutoff.set("Echo Cutoff", 84.0f, 12.0f, 130.0f);
        echoResonance.set("Echo Resonance", 0.2f, 0.0f, 0.9f);
        echoFilter.set("Echo Filter", 0, 0, 3);
        echoPingPong.set("Echo Ping-pong", d.pingPong, 0.0f, 1.0f);
        echoMix.set("Echo Mix", d.mix, 0.0f, 1.0f);
        regOn(echoOn);
        if(switchesFirst) { reg(echoBeats); reg(echoFilter); }
        for(auto* p : {&echoDelay, &echoBeatVal, &echoFeed, &echoCutoff, &echoResonance, &echoPingPong, &echoMix}) reg(*p);
        if(!switchesFirst) { reg(echoBeats); reg(echoFilter); }
    }
    static std::vector<std::string> echoFilterNames() { return {"LowPass", "HighPass", "BandPass", "PeakEQ"}; }
    template<class Reg> void setupReverb(Reg&& reg, const scBoxFxReverbDefaults& d = {}) { setupReverb(reg, reg, d); }
    template<class RegOn, class Reg> void setupReverb(RegOn&& regOn, Reg&& reg, const scBoxFxReverbDefaults& d = {}) {
        rvbOn.set("Reverb On", false);
        rvbMix.set("Reverb Mix", d.mix, 0.0f, 1.0f);
        rvbDecay.set("Reverb Decay", d.decay, 0.05f, 30.0f);
        rvbSize.set("Reverb Size", 30.0f, 0.0f, 60.0f);
        rvbPredelay.set("Reverb Predelay", d.predelay, 0.0f, 500.0f);
        rvbLate.set("Reverb Late", 0.8f, 0.0f, 1.0f);
        rvbSpread.set("Reverb Spread", 0.15f, -1.0f, 1.0f);
        rvbLowpass.set("Reverb Lowpass", d.lowpass, 20.0f, 20000.0f);
        rvbHiDamp.set("Reverb Hi Damp", 6.0f, 0.0f, 60.0f);
        rvbLoDamp.set("Reverb Lo Damp", 0.0f, 0.0f, 60.0f);
        rvbModRate.set("Reverb Mod Rate", 0.2f, 0.001f, 20.0f);
        rvbSpin.set("Reverb Spin", 1.0f, 0.0f, 20.0f);
        rvbWander.set("Reverb Wander", 0.25f, 0.0f, 20.0f);
        regOn(rvbOn);
        for(auto* p : {&rvbMix, &rvbDecay, &rvbSize, &rvbPredelay, &rvbLate, &rvbSpread, &rvbLowpass,
                       &rvbHiDamp, &rvbLoDamp, &rvbModRate, &rvbSpin, &rvbWander}) reg(*p);
    }

    // ── Times ───────────────────────────────────────────────────────────────
    float fxEchoDelaySec(float bpm) const {
        if(!echoBeats.get()) return ofClamp(echoDelay.get(), 0.005f, 4.0f);
        return ofClamp(echoBeatVal.get() * 60.0f / std::max(1.0f, bpm), 0.005f, 4.0f);
    }
    // seconds the stage rings after it is switched off
    float fxEchoTail(float bpm) const {
        const float feed = ofClamp(echoFeed.get(), 0.0f, 0.98f);
        const float repeats = feed > 0.001f ? std::log(0.001f) / std::log(feed) : 0.0f;
        return std::min(30.0f, fxEchoDelaySec(bpm) * (repeats + 1.0f) + 0.2f);
    }
    float fxReverbTail() const { return std::min(30.0f, rvbDecay.get() + rvbPredelay.get() * 0.001f + 0.3f); }

    // ── What each stage's synth is sent (batch: a scSynthControlBatch) ──────
    // mixerProEQ: gains dB, freqs Hz, shelves bNslope (= 1/S), peaks bNrq (= 1/Q).
    // gainScale: 1, or the EQ's On amount where the bands' gains fade with it
    // (0 dB: the exact dry signal) instead of the stage having an \on.
    template<class Batch> void sendEqBands(Batch& c, float gainScale) const {
        for(int b = 0; b < 5; b++) {
            const std::string k = "b" + ofToString(b + 1);
            c.set(k + "gain", eqGain[b].get() * gainScale);
            c.set(k + "freq", eqFreq[b].get());
            if(scEQEditor::isShelf(b)) c.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(eqShape[b].get(), eqGain[b].get() * gainScale));
            else c.set(k + "rq", 1.0f / std::max(0.01f, eqShape[b].get()));
        }
    }
    // beforeFilter: what a Box adds in front of \filtertype (the filter's morph weights)
    template<class Batch> void sendEcho(Batch& c, float on, float bpm) const { sendEcho(c, on, bpm, []{}); }
    template<class Batch, class Extra> void sendEcho(Batch& c, float on, float bpm, Extra&& beforeFilter) const {
        sendEchoMixed(c, on, bpm, echoMix.get(), beforeFilter);
    }
    // mix: the Mix to send where it is not the parameter's own value (one blended by a morph)
    template<class Batch, class Extra> void sendEchoMixed(Batch& c, float on, float bpm, float mix, Extra&& beforeFilter) const {
        c.set("delay", fxEchoDelaySec(bpm));
        c.set("feed", ofClamp(echoFeed.get(), 0.0f, 0.98f));
        c.set("cutoff", ofClamp(echoCutoff.get(), 12.0f, 130.0f));
        c.set("resonance", ofClamp(echoResonance.get(), 0.0f, 0.9f));
        beforeFilter();
        c.set("filtertype", (float)ofClamp(echoFilter.get(), 0, 3));
        c.set("pingpong", ofClamp(echoPingPong.get(), 0.0f, 1.0f));
        c.set("mix", ofClamp(mix, 0.0f, 1.0f));
        c.set("on", on);
    }
    // held: each value kept inside its range (false: only Mix and Decay are, as AnimaBox has always sent them)
    template<class Batch> void sendReverb(Batch& c, float on, bool held = true) const {
        auto in = [held](float v, float lo, float hi) { return held ? ofClamp(v, lo, hi) : v; };
        c.set("mix", ofClamp(rvbMix.get(), 0.0f, 1.0f));
        c.set("decay", std::max(0.05f, rvbDecay.get()));
        c.set("size", in(rvbSize.get(), 0.0f, 60.0f));
        c.set("predelay", in(rvbPredelay.get(), 0.0f, 500.0f));
        c.set("position", in(rvbLate.get(), 0.0f, 1.0f));
        c.set("spread", in(rvbSpread.get(), -1.0f, 1.0f));
        c.set("lowpass", in(rvbLowpass.get(), 20.0f, 20000.0f));
        c.set("highdamp", in(rvbHiDamp.get(), 0.0f, 60.0f));
        c.set("lowdamp", in(rvbLoDamp.get(), 0.0f, 60.0f));
        c.set("modfreq", in(rvbModRate.get(), 0.001f, 20.0f));
        c.set("spin", in(rvbSpin.get(), 0.0f, 20.0f));
        c.set("wander", in(rvbWander.get(), 0.0f, 20.0f));
        c.set("on", on);
    }

    // ── The window's two Reverb columns (ui: the Box's scBoxWidgets; nextCol:
    // what moves to the next column, scBoxLayout::nextCol) ──────────────────
    template<class Ui, class NextCol> void drawReverbColumns(Ui& ui, float cw, NextCol&& nextCol) {
        ui.sectionHeader("Reverb", cw, &rvbOn);
        if(!rvbOn.get()) ImGui::BeginDisabled();
        ui.slider(rvbMix, "Mix", cw, "%.2f");
        ui.slider(rvbDecay, "Decay", cw, "%.2f s", true);
        ui.slider(rvbSize, "Size", cw, "%.1f");
        ui.slider(rvbPredelay, "Predelay", cw, "%.0f ms");
        ui.slider(rvbLate, "Late", cw, "%.2f");
        ui.slider(rvbSpread, "Spread", cw, "%+.2f");
        if(!rvbOn.get()) ImGui::EndDisabled();
        nextCol();
        ui.sectionHeader("Reverb Tone", cw);
        if(!rvbOn.get()) ImGui::BeginDisabled();
        ui.slider(rvbLowpass, "Lowpass", cw, "%.0f Hz", true);
        ui.slider(rvbHiDamp, "Hi Damp", cw, "%.1f dB");
        ui.slider(rvbLoDamp, "Lo Damp", cw, "%.1f dB");
        ui.slider(rvbModRate, "Mod Rate", cw, "%.3f Hz", true);
        ui.slider(rvbSpin, "Spin", cw, "%.2f");
        ui.slider(rvbWander, "Wander", cw, "%.2f");
        if(!rvbOn.get()) ImGui::EndDisabled();
    }
};
