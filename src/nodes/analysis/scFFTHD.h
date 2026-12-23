//
//  scFFTHD.h
//  ofxOceanodeSupercollider
//
//  High-resolution FFT spectrum analyzer — 1080 log-spaced bands.
//  Uses a 4096-point FFT (2048 real bins; bin width follows the active server sample rate).
//  Log-band aggregation (max) and normalization happen inside the SynthDef,
//  matching the proven scFFT / fftanalyzer.scd pattern exactly.
//  All 1080 output bands map to ≥1 real FFT bin — no interpolation.
//  Output is a float vector suitable for driving a texture column → spectrogramShift.
//
//  IMPORTANT: Before using this node, generate the required SynthDef binaries
//  by running "fftanalyzerHD_synthdefs.scd" once in SuperCollider.
//  Delete any old fftanalyzerHD/*.scsyndef files first.
//

#ifndef scFFTHD_h
#define scFFTHD_h

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "ofxOceanodeShared.h"
#include "scAnalyzerNode.h"
#include "imgui.h"
#include <array>
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class scFFTHD : public scAnalyzerNode {
public:
    static constexpr int   NUM_BANDS    = 1080;   // matches SynthDef output (log-aggregated)
    static constexpr float FREQ_MIN     = 20.0f;   // at the SynthDef's 44.1 kHz reference rate
    static constexpr float REFERENCE_SR = 44100.0f;

    scFFTHD(vector<serverManager*> outputServers)
        : scAnalyzerNode("SC FFT HD", outputServers)
    {
        displayMagnitudes.fill(0.0f);
        outputBuffer.assign(NUM_BANDS, 0.0f);
    }

    ~scFFTHD() {
        clearSynth();
    }

    void setup() override {
        addParameter(showWindow.set("Show", false));
        addInputParameters();
        addParameter(enabled.set("Enable", true));

        addParameter(dbScale.set("dB Y",     true));
        addParameter(dbFloor.set("dB Floor", -80.0f, -120.0f, -40.0f));
        addParameter(smoothing.set("Smooth",  0.7f,    0.0f,   0.99f));

        demand.watch(addOutputParameter(spectrumData.set("Spectrum",
            vector<float>(NUM_BANDS, 0.0f),
            vector<float>(NUM_BANDS, 0.0f),
            vector<float>(NUM_BANDS, 1.0f))));
        spectrumData.setSerializable(false); // never save 1080 stale floats to preset JSON

        addInspectorParameter(widgetWidth.set("Widget Width",  240.0f, 100.0f, 800.0f));
        addInspectorParameter(widgetHeight.set("Widget Height", 140.0f,  60.0f, 400.0f));

        addCustomRegion(
            ofParameter<std::function<void()>>().set("Spectrum", [this](){ drawSpectrumWidget(); }),
            ofParameter<std::function<void()>>().set("Spectrum", [this](){ drawSpectrumWidget(); })
        );

        // ── Listeners ──────────────────────────────────────────────────────
        listeners.push(enabled.newListener([this](bool &) {
            refreshSynth();
        }));
    }

    void update(ofEventArgs &) override {
        if(!synth || !fftBus || !enabled.get()) return;
        // Not shown and Spectrum not read: no poll or notify (resumes when needed)
        if(!runWhileNeeded()) return;   // pauses the synth too

        const vector<float>& raw = fftBus->readValues;
        if((int)raw.size() == NUM_BANDS) {
            const float coeff        = smoothing.get();
            const float oneMinusCoeff = 1.0f - coeff;
            for(int i = 0; i < NUM_BANDS; i++) {
                displayMagnitudes[i] = displayMagnitudes[i] * coeff
                                     + raw[i] * oneMinusCoeff;
                outputBuffer[i] = displayMagnitudes[i];
            }
            spectrumData = outputBuffer;   // every frame while read: listeners may step per notification
        }
        fftBus->requestValues();
    }

    void draw(ofEventArgs &) override {
        if(!showWindow) return;
        string title = (canvasID == "Canvas" ? "" : canvasID + "/")
                       + "SC FFT HD " + ofToString(getNumIdentifier());
        if(ImGui::Begin(title.c_str(), (bool*)&showWindow.get())) {
            ImVec2 avail = ImGui::GetContentRegionAvail();
            drawSpectrumFull(ImGui::GetWindowDrawList(),
                             ImGui::GetCursorScreenPos().x,
                             ImGui::GetCursorScreenPos().y,
                             std::max(avail.x, 100.0f),
                             std::max(avail.y,  60.0f));
            ImGui::Dummy(avail);
        }
        ImGui::End();
    }

private:
    // ── SC resources ───────────────────────────────────────────────────────
    ofxSCBus*   fftBus = nullptr;

    // ── Parameters ─────────────────────────────────────────────────────────
    ofParameter<bool>     showWindow;
    ofParameter<bool>     enabled;
    ofParameter<bool>     dbScale;
    ofParameter<float>    dbFloor;
    ofParameter<float>    smoothing;
    ofParameter<float>    widgetWidth;
    ofParameter<float>    widgetHeight;

    ofParameter<vector<float>> spectrumData;

    ofEventListeners listeners;

    std::array<float, NUM_BANDS> displayMagnitudes;
    vector<float>                outputBuffer;       // pre-allocated, avoids per-frame heap alloc

    float getCurrentSampleRate() const {
        if(serverIndex >= 0 && serverIndex < (int)servers.size() && servers[serverIndex] != nullptr){
            return (float)std::max(1, servers[serverIndex]->getSampleRate());
        }
        return (float)scPreferences().hardwareSampleRate;
    }

    // ── SC management ──────────────────────────────────────────────────────
    // Called after ALL parameters are set AND all connections are remade.
    // At this point input->getNodeRef() is guaranteed to be valid if the
    // connection exists, so recreateSynth() can safely start the FFT synth.
    void presetHasLoaded() override {
        if(wantsSynth()) recreateSynth();
    }

    // Created first, "in" and "fftbus" set after it (as before)
    bool buildSynth(ofxSCServer* srv, int inBus) override {
        if(!newControlBus(fftBus, NUM_BANDS, srv)) return false;

        string defName = "fftanalyzerHD" + ofToString(numChannels.get());
        synth = new ofxSCSynth(defName, srv);
        synth->set("in",     inBus);
        synth->set("fftbus", fftBus->index);
        synth->createAndRun(1, 1, getActive()); // addToTail, its buses already in the /s_new

        fftBus->requestValues();
        return true;
    }

    bool wantsSynth() const override {
        return scAnalyzerNode::wantsSynth() && enabled.get();
    }

    void onSynthCleared() override {
        displayMagnitudes.fill(0.0f);
    }

    // ── Visualization ───────────────────────────────────────────────────────
    void drawSpectrumFull(ImDrawList* dl, float xS, float yS, float W, float totalH) {
        demand.markShown();
        static constexpr float LABEL_H = 14.0f;
        const float specH     = totalH - LABEL_H;
        const float xE        = xS + W;
        const float yE        = yS + specH;
        const float yLabelTop = yE + 1.0f;
        const float floorVal  = dbFloor.get();
        const bool  useDb     = dbScale.get();
        const float sampleRate = getCurrentSampleRate();
        const float freqMin   = FREQ_MIN * sampleRate / REFERENCE_SR;
        const float freqMax   = std::max(freqMin * 1.01f, sampleRate / 2.0f);
        const float logRatio  = std::log(freqMax / freqMin);

        dl->PushClipRect(ImVec2(xS, yS), ImVec2(xE, yLabelTop + LABEL_H), true);

        dl->AddRectFilled(ImVec2(xS, yS), ImVec2(xE, yE),                  IM_COL32(10, 12, 18, 255));
        dl->AddRectFilled(ImVec2(xS, yE), ImVec2(xE, yLabelTop + LABEL_H), IM_COL32( 8, 10, 16, 255));
        dl->AddRect(      ImVec2(xS, yS), ImVec2(xE, yLabelTop + LABEL_H), IM_COL32(60, 60, 80, 255));

        static const float gridFreqs[]  = { 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        static const char* gridLabels[] = { "50","100","200","500","1k","2k","5k","10k","20k" };

        for(int g = 0; g < 9; g++) {
            if(gridFreqs[g] < freqMin) continue;
            if(gridFreqs[g] > freqMax) break;
            float gx = xS + W * (std::log(gridFreqs[g] / freqMin) / logRatio);
            dl->AddLine(ImVec2(gx, yS),      ImVec2(gx, yE),    IM_COL32(35, 35,  50, 200));
            dl->AddText(ImVec2(gx + 2.0f, yLabelTop),           IM_COL32(90, 90, 110, 210), gridLabels[g]);
        }

        auto magToY = [&](float mag) -> float {
            if(useDb) {
                float db = 20.0f * std::log10f(std::max(mag, 1e-12f));
                return yE - specH * ofClamp((db - floorVal) / (-floorVal), 0.0f, 1.0f);
            }
            return yE - specH * ofClamp(mag, 0.0f, 1.0f);
        };

        const int N = NUM_BANDS;
        for(int j = 0; j < N - 1; j++) {
            float x1 = xS + W * (float)j       / (float)N;
            float x2 = xS + W * (float)(j + 1) / (float)N;
            float y1 = magToY(displayMagnitudes[j]);
            float y2 = magToY(displayMagnitudes[j + 1]);
            float t  = (float)j / (float)(N - 1);
            ImU32 col = IM_COL32((int)(40+200*t), (int)(200-160*t), (int)(255-220*t), 210);
            dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), col, 1.0f);
        }

        dl->PopClipRect();
    }

    void drawSpectrumWidget() {
        float zoom = ofxOceanodeShared::getZoomLevel();
        static constexpr float LABEL_H = 14.0f;
        static constexpr float PAD     =  2.0f;
        ImDrawList* dl     = ImGui::GetWindowDrawList();
        ImVec2      cursor = ImGui::GetCursorScreenPos();
        const float W      = widgetWidth.get() * zoom;
        const float totalH = (widgetHeight.get() + LABEL_H) * zoom;
        drawSpectrumFull(dl, cursor.x + PAD * zoom, cursor.y + PAD * zoom, W, totalH);
        ImGui::SetCursorScreenPos(ImVec2(cursor.x, cursor.y + totalH + PAD * zoom * 2.0f));
        ImGui::Dummy(ImVec2(W, 4.0f * zoom));
    }
};

#endif /* scFFTHD_h */
