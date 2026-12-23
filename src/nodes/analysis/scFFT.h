//
//  scFFT.h
//  ofxOceanodeSupercollider
//
//  Standalone 128-bin FFT spectrum analyzer.
//  Displays a frequency spectrum and outputs band magnitudes as a float vector.
//  Toggle 'Enable' to start/stop polling (avoids OSC flooding when not needed).
//  'Show' opens a floating/dockable ImGui window (same pattern as scWavescope).
//

#ifndef scFFT_h
#define scFFT_h

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "scAnalyzerNode.h"
#include "imgui.h"
#include "ofxOceanodeShared.h"
#include <array>
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class scFFT : public scAnalyzerNode {
public:
    static constexpr int   NUM_BINS     = 128;
    static constexpr float FREQ_MIN     = 20.0f;     // at the SynthDef's 44.1 kHz reference rate
    static constexpr float REFERENCE_SR = 44100.0f;

    scFFT(vector<serverManager*> outputServers)
        : scAnalyzerNode("SC FFT", outputServers)
    {
        displayMagnitudes.fill(0.0f);
        outputBuffer.assign(NUM_BINS, 0.0f);
    }

    ~scFFT() {
        clearSynth();
    }

    void setup() override {
        addParameter(showWindow.set("Show", false));
        addInputParameters();
        addParameter(enabled.set("Enable",    true));

        addParameter(logScale.set("Log X",    true));
        addParameter(dbScale.set("dB Y",      true));
        addParameter(dbFloor.set("dB Floor", -80.0f, -120.0f, -40.0f));
        addParameter(smoothing.set("Smooth",   0.7f,    0.0f,   0.99f));
        addParameter(lineMode.set("Line Mode", false));

        demand.watch(addOutputParameter(spectrumData.set("Spectrum",
            vector<float>(NUM_BINS, 0.0f),
            vector<float>(NUM_BINS, 0.0f),
            vector<float>(NUM_BINS, 1.0f))));

        addInspectorParameter(widgetWidth.set("Widget Width",  240.0f, 100.0f, 800.0f));
        addInspectorParameter(widgetHeight.set("Widget Height", 140.0f,  60.0f, 400.0f));

        // Embedded spectrum display (shown when node is expanded)
        addCustomRegion(
            ofParameter<std::function<void()>>().set("Spectrum", [this](){ drawSpectrumWidget(); }),
            ofParameter<std::function<void()>>().set("Spectrum", [this](){ drawSpectrumWidget(); })
        );

        // ── Listeners ──────────────────────────────────────────────────────

        listeners.push(enabled.newListener([this](bool &) {
            refreshSynth();
        }));
    }

    void update(ofEventArgs &args) override {
        if(!synth || !fftBus || !enabled.get()) return;
        // Not shown and Spectrum not read: no poll or notify (resumes when needed)
        if(!runWhileNeeded()) return;   // pauses the synth too

        const vector<float>& raw = fftBus->readValues;
        if((int)raw.size() == NUM_BINS) {
            float coeff = smoothing.get();
            for(int i = 0; i < NUM_BINS; i++) {
                displayMagnitudes[i] = displayMagnitudes[i] * coeff
                                     + raw[i] * (1.0f - coeff);
                outputBuffer[i] = displayMagnitudes[i];
            }
            spectrumData = outputBuffer;   // every frame while read: listeners may step per notification
        }
        fftBus->requestValues();
    }

    // Floating / dockable window — same pattern as scWavescope
    void draw(ofEventArgs &) override {
        if(!showWindow) return;
        string title = (canvasID == "Canvas" ? "" : canvasID + "/")
                       + "SC FFT " + ofToString(getNumIdentifier());
        if(ImGui::Begin(title.c_str(), (bool*)&showWindow.get())) {
            ImVec2 avail  = ImGui::GetContentRegionAvail();
            float  W      = std::max(avail.x, 100.0f);
            float  H      = std::max(avail.y,  60.0f);
            ImVec2 cursor = ImGui::GetCursorScreenPos();
            drawSpectrumFull(ImGui::GetWindowDrawList(), cursor.x, cursor.y, W, H);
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
    ofParameter<bool>     logScale;
    ofParameter<bool>     dbScale;
    ofParameter<float>    dbFloor;
    ofParameter<float>    smoothing;
    ofParameter<bool>     lineMode;
    ofParameter<float>    widgetWidth;
    ofParameter<float>    widgetHeight;

    ofParameter<vector<float>> spectrumData;

    // ── Listeners ──────────────────────────────────────────────────────────
    ofEventListeners listeners;

    // ── State ──────────────────────────────────────────────────────────────
    std::array<float, NUM_BINS> displayMagnitudes;
    vector<float>               outputBuffer;   // reused: no per-frame allocation

    float getCurrentSampleRate() const {
        if(serverIndex >= 0 && serverIndex < (int)servers.size() && servers[serverIndex] != nullptr){
            return (float)std::max(1, servers[serverIndex]->getSampleRate());
        }
        return (float)scPreferences().hardwareSampleRate;
    }

    // ── SC management ──────────────────────────────────────────────────────
    // Created first, "in" and "fftbus" set after it (as before)
    bool buildSynth(ofxSCServer* srv, int inBus) override {
        if(!newControlBus(fftBus, NUM_BINS, srv)) return false;

        string defName = "fftanalyzer" + ofToString(numChannels.get());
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

    // ── Core drawing ───────────────────────────────────────────────────────
    //
    // drawSpectrumFull: renders bars/lines + freq labels into (xS,yS)→(xS+W, yS+totalH).
    // The bottom LABEL_H pixels are reserved for the frequency labels; the rest is
    // the spectrum bars area. This is shared between the embedded widget and the
    // floating window so both stay in sync visually.
    //
    void drawSpectrumFull(ImDrawList* dl,
                          float xS, float yS,
                          float W,  float totalH,
                          float labelH = 14.0f)
    {
        demand.markShown();
        const float LABEL_H = labelH;

        const float specH     = totalH - LABEL_H;   // height of bars area
        const float xE        = xS + W;
        const float yE        = yS + specH;          // bottom of bars area
        const float yLabelTop = yE + 1.0f;
        const float sampleRate = getCurrentSampleRate();
        const float nyquist   = sampleRate / 2.0f;
        // SynthDef bands contain fixed FFT bins. Their frequencies scale with
        // the server sample rate, including the first band's lower boundary.
        const float freqMin   = FREQ_MIN * sampleRate / REFERENCE_SR;
        const float freqMax   = std::max(freqMin * 1.01f, nyquist);
        const float floorVal  = dbFloor.get();
        const bool  useLog    = logScale.get();
        const bool  useDb     = dbScale.get();
        const bool  useLine   = lineMode.get();

        // Clip everything to prevent drawing outside our bounds
        dl->PushClipRect(ImVec2(xS, yS), ImVec2(xE, yLabelTop + LABEL_H), true);

        // ── Backgrounds ────────────────────────────────────────────────────
        dl->AddRectFilled(ImVec2(xS, yS), ImVec2(xE, yE),                  IM_COL32(10, 12, 18, 255));
        dl->AddRectFilled(ImVec2(xS, yE), ImVec2(xE, yLabelTop + LABEL_H), IM_COL32( 8, 10, 16, 255));
        dl->AddRect(      ImVec2(xS, yS), ImVec2(xE, yLabelTop + LABEL_H), IM_COL32(60, 60, 80, 255));

        // ── Frequency grid + labels ─────────────────────────────────────────
        static const float gridFreqs[]  = { 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        static const char* gridLabels[] = { "50","100","200","500","1k","2k","5k","10k","20k" };
        const float logRatio = std::log(freqMax / freqMin);

        for(int g = 0; g < 9; g++) {
            if(gridFreqs[g] < freqMin) continue;
            if(gridFreqs[g] > freqMax) break;
            float gx = useLog
                ? xS + W * (std::log(gridFreqs[g] / freqMin) / logRatio)
                : xS + W * (gridFreqs[g] / nyquist);

            dl->AddLine(ImVec2(gx, yS),       ImVec2(gx, yE),   IM_COL32(35, 35,  50, 200));
            dl->AddText(ImVec2(gx + 2.0f, yLabelTop),            IM_COL32(90, 90, 110, 210), gridLabels[g]);
        }

        // ── Helpers ────────────────────────────────────────────────────────
        auto bandToX = [&](float b) -> float {
            float t = b / (float)NUM_BINS;
            if(useLog) return xS + W * t;
            float fc = freqMin * std::pow(freqMax / freqMin, t);
            return xS + W * (fc / nyquist);
        };

        auto magToY = [&](float mag) -> float {
            if(useDb) {
                float db = 20.0f * std::log10f(std::max(mag, 1e-12f));
                return yE - specH * ofClamp((db - floorVal) / (-floorVal), 0.0f, 1.0f);
            }
            return yE - specH * ofClamp(mag, 0.0f, 1.0f);
        };

        auto bandColor = [&](int b, int alpha) -> ImU32 {
            float t = (float)b / (float)(NUM_BINS - 1);
            return IM_COL32((int)(40+200*t), (int)(200-160*t), (int)(255-220*t), alpha);
        };

        // ── Spectrum ───────────────────────────────────────────────────────
        if(useLine) {
            // Filled area under curve
            for(int b = 0; b < NUM_BINS - 1; b++) {
                float x1 = bandToX(b + 0.5f),    x2 = bandToX(b + 1.5f);
                float y1 = magToY(displayMagnitudes[b]),
                      y2 = magToY(displayMagnitudes[b+1]);
                dl->AddQuadFilled(ImVec2(x1,y1), ImVec2(x2,y2),
                                  ImVec2(x2,yE),  ImVec2(x1,yE), IM_COL32(60,180,220,40));
            }
            // Coloured line on top
            for(int b = 0; b < NUM_BINS - 1; b++) {
                float x1 = bandToX(b + 0.5f),    x2 = bandToX(b + 1.5f);
                float y1 = magToY(displayMagnitudes[b]),
                      y2 = magToY(displayMagnitudes[b+1]);
                dl->AddLine(ImVec2(x1,y1), ImVec2(x2,y2), bandColor(b, 230), 1.5f);
            }
        } else {
            for(int b = 0; b < NUM_BINS; b++) {
                float t1 = (float)b       / (float)NUM_BINS;
                float t2 = (float)(b + 1) / (float)NUM_BINS;

                float x1, x2;
                if(useLog) {
                    x1 = xS + W * t1;
                    x2 = xS + W * t2;
                } else {
                    float fc1 = freqMin * std::pow(freqMax / freqMin, t1);
                    float fc2 = freqMin * std::pow(freqMax / freqMin, t2);
                    x1 = xS + W * (fc1 / nyquist);
                    x2 = xS + W * (fc2 / nyquist);
                }
                if(x2 <= x1 + 0.3f) continue;

                float barTop = magToY(displayMagnitudes[b]);
                dl->AddRectFilled(ImVec2(x1, barTop), ImVec2(x2 - 0.5f, yE), bandColor(b, 210));
            }
        }

        dl->PopClipRect();
    }

    // ── Embedded node widget ────────────────────────────────────────────────
    void drawSpectrumWidget() {
        float zoom = ofxOceanodeShared::getZoomLevel();

        const float LABEL_H = 14.0f * zoom;
        const float PAD     =  2.0f * zoom;

        ImDrawList* dl     = ImGui::GetWindowDrawList();
        ImVec2      cursor = ImGui::GetCursorScreenPos();

        const float W      = widgetWidth.get() * zoom;
        const float specH  = widgetHeight.get() * zoom;
        const float totalH = specH + LABEL_H;

        drawSpectrumFull(dl, cursor.x + PAD, cursor.y + PAD, W, totalH, LABEL_H);

        // Claim the full area so ImGui lays out correctly
        ImGui::SetCursorScreenPos(ImVec2(cursor.x, cursor.y + totalH + PAD * 2.0f));
        ImGui::Dummy(ImVec2(W, 4.0f * zoom));
    }
};

#endif /* scFFT_h */
