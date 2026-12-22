#pragma once
#include "../../synthdefs/scSynthdef.h"
#include "scBoxWindow.h"
#include "../shared/scKeyboardPiano.h"
#include "../shared/scModulation.h"
#include "../shared/scBoxControls.h"
#include "../shared/scBoxWidgets.h"
#include "../shared/scFxChain.h"
#include "../shared/scSynthdefIndex.h"
#include "../../../ui/scTimelineMenu.h"
#include "../../../ui/scDropdowns.h"
#include "../../../ui/scEQEditor.h"
#include "../../../audio/scSynthControlBatch.h"
#include "../../../audio/scSynthStartup.h"
#include "../../../audio/scFxRouting.h"
#include "../../../audio/scLive.h"
#include "../../../serverManager.h"
#include "ofxSCGroup.h"
#include "ofImage.h"
#include "ofxOceanodeShared.h"
#include <array>
#include <filesystem>
#include <map>
#include <set>

// Retain scSynthdef's vector controls, NRT scheduling, global tuning,
// snapshots and dynamic channel compilation. The editor uses those same pins.
//
// Around the one WaspBox synth, per server, a root group right after it:
//   ModGate (the synth's own gates, \modgate) -> the shared modulation's
//   sources (LFOs, envelopes) -> its routes -> the effect stages.
// The routes write the targets' buses, which the synth reads a block later
// (\modbus, waspBox.scd); its output goes to the first running effect stage
// (the node's out bus stays what the graph gave it: getOutputBusIndex).
#include "../../../integration/scAssistantControls.h"
class scWaspBox final : public scSynthdef, public scAssistantControls {
public:
    // The composition assistant sets the window's controls (scAssistantControls.h)
    ofAbstractParameter* assistantControl(const std::string& key, int pad) override {
        auto* control = pad == 0 ? controls.find(key) : nullptr;
        return control != nullptr ? control->param : nullptr;
    }
    std::vector<std::string> assistantControlKeys(int) override {
        std::vector<std::string> keys;
        for(const auto& c : controls) keys.push_back(c.key);
        return keys;
    }
private:
    ofParameter<bool> show, pins;
    ofEventListener visibility;
    ofEventListeners own;
    scKeyboardPiano piano;
    ofImage panel;
    bool attempted = false;
    // Every panel control is a node parameter already (scSynthdef's pins),
    // hidden on the node. Publishing to the node GUI only shows its widget,
    // so the panel and the node edit the same parameter. "Pins" shows them all.
    std::set<std::string> published;
    scTimelineMenu timeline;
    using Floats = std::vector<float>;
    struct Dial {
        const char *key;
        int x, y;
    };

    // ── Modulation and effects (the Boxes' shared ones) ──────────────────────
    // Built-in targets: the SynthDef adds their buses (same order as waspBox.scd)
    enum Target { TPitch, TCutoff, TRes, TFilterEnv, TOscMix, TPw, TFm, TSub, TFine2, TDrive, TTone, TLevel, NUM_TARGETS };
    enum Stage { StSat, StEq, StEcho, StRvb, NumStages };
    struct Fx {
        ofxSCSynth *synth = nullptr;
        ofxSCBus *in = nullptr;
        bool running = false;
        float offAt = -1;
        int outSent = -1;
        scSynthControlBatch::Cache sent;
    };
    enum Slot { SlGate, SlSrc, SlRoute, SlFx, NumSlots = SlFx + NumStages };
    struct State {
        ofxSCGroup *root = nullptr;
        std::array<ofxSCGroup *, NumSlots> groups{};
        std::array<Fx, NumStages> fx{};
        std::vector<ofxSCSynth *> gates;       // ModGate, one per 32 voices
        ofxSCBus *gateIn = nullptr;            // the synth's gates (\modgate)
        ofxSCBus *gateOut = nullptr;           // ModGate's: the envelopes follow them
        int out = -1, outIndex = 0, head = -1; // the node's out bus, the synth's (first stage or out)
        int voices = 0, channels = 0;
        bool created = false;
    };
    std::vector<serverManager *> servers;
    std::map<ofxSCServer *, State> states;
    scModulation mod;
    scBoxControls controls;
    scDropdowns dropdowns;
    scBoxWidgets ui;
    scEQEditor eqEditor;
    ofJson initial;
    bool restoring = false, stagesDirty = false;
    float bpm = 120;

    ofParameter<bool> eqOn;
    ofParameter<float> eqGain[5], eqFreq[5], eqShape[5];
    ofParameter<bool> satOn;
    ofParameter<float> satDrive, satBias, satTone, satOutput, satMix;
    ofParameter<bool> echoOn, echoBeats;
    ofParameter<int> echoFilter;
    ofParameter<float> echoDelay, echoBeatVal, echoFeed, echoCutoff, echoResonance, echoPingPong, echoMix;
    ofParameter<bool> rvbOn;
    ofParameter<float> rvbMix, rvbDecay, rvbSize, rvbPredelay, rvbLate, rvbSpread, rvbLowpass, rvbHiDamp,
        rvbLoDamp, rvbModRate, rvbSpin, rvbWander;

    template <class T> void reg(ofParameter<T> &p, std::function<void()> send) {
        controls.add(p);
        own.push(p.newListener([this, send](T &) {
            if (!restoring)
                send();
        }));
    }
    void setupModulationAndEffects();
    int outputChannels() {
        auto &group = getParameterGroup();
        if (!group.contains("Channels"))
            return 2;
        return std::clamp(getParameter<int>("Channels").get(), 1, 16);
    }
    int voiceCount() const { return std::max(1, numChannels.get()); }
    void createExtras(ofxSCServer *server);
    void releaseExtras(ofxSCServer *server, State &st, bool sendFree = true);
    void sendModControls(ofxSCServer *server);
    void routeChain(ofxSCServer *server, State &st);
    void updateStages(ofxSCServer *server, State &st);
    float stageOn(int s) const;
    std::string stageDef(int s);
    float stageTail(int s) const;
    float echoDelaySec() const;
    void sendStage(int s, ofxSCSynth *x, ofxSCServer *server);
    void requireSynthdefs();
    void drawFxTab(float w);
    void updateEngine();
    ofJson captureControls() const;

    // ── The panel's controls ─────────────────────────────────────────────────
    ofxOceanodeAbstractParameter *nodeParameter(const std::string &key) {
        auto &group = getParameterGroup();
        return group.contains(key) ? dynamic_cast<ofxOceanodeAbstractParameter *>(&group.get(key)) : nullptr;
    }
    bool isWaspControl(const std::string &key) const {
        for (auto &spec : synthDescription.params) {
            auto k = spec.first;
            k[0] = toupper(k[0]);
            if (k == key)
                return key != "Gate" && key != "Out";
        }
        return false;
    }
    bool visible(const std::string &key) const { return pins.get() || published.count(key); }
    void setPublished(const std::string &key, bool on) {
        if (on)
            published.insert(key);
        else
            published.erase(key);
        compact(pins.get());
    }
    // After a panel control: its marks (timeline line, underline when on the
    // node) and its right-click menu (value, publish, timeline, MIDI, Modulate).
    void controlMenu(const std::string &key) {
        if (visible(key)) {
            auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y), b, IM_COL32(106, 212, 196, 255), 2);
        }
        timeline.nodeParameterMenu(key, nullptr, [this, key]() {
            auto *p = nodeParameter(key);
            if (pins.get())
                ImGui::TextDisabled("Pins shows every control");
            else if (!published.count(key)) {
                if (ImGui::MenuItem("Publish to Node GUI"))
                    setPublished(key, true);
            } else if (p && (p->hasInConnection() || p->hasOutConnections()))
                ImGui::TextDisabled("Disconnect it to unpublish");
            else if (ImGui::MenuItem("Unpublish from Node"))
                setPublished(key, false);
            mod.modulateMenu(key);
        });
    }
    void compact(bool all) {
        for (auto &spec : synthDescription.params) {
            auto key = spec.first;
            key[0] = toupper(key[0]);
            if (key == "Pitch" || key == "Gate" || key == "Gain" || key == "Out" ||
                !getParameterGroup().contains(key))
                continue;
            if (auto *p = nodeParameter(key)) {
                auto f = p->getFlags();
                auto wanted = all || published.count(key) ? f & ~ofxOceanodeParameterFlags_NoGuiWidget
                                                          : f | ofxOceanodeParameterFlags_NoGuiWidget;
                if (wanted != f)
                    p->setFlags(wanted);
            }
        }
    }
    template <typename T> int read(const char *key) {
        auto &v = getParameter<std::vector<T>>(key).get();
        return v.empty() ? 0 : int(std::round(v[0]));
    }
    template <typename T> void write(const char *key, int value) {
        auto &param = getParameter<std::vector<T>>(key);
        auto v = param.get();
        if (v.empty())
            v.resize(1);
        std::fill(v.begin(), v.end(), T(value));
        param.set(v);
    }
    void drawPanel(bool skin, float imageW, float imageH) {
        const float scale = imageW / 457.f;
        // The piano footer changes height when it is unfolded: grow or
        // shrink the window by what the panel and its hint line lack.
        if (skin)
            windowH = std::round(ImGui::GetWindowHeight() + imageH + ImGui::GetStyle().ItemSpacing.y +
                                 ImGui::GetTextLineHeightWithSpacing() - ImGui::GetContentRegionAvail().y);
        auto corner = ImGui::GetCursorScreenPos();
        corner = ImVec2(std::floor(corner.x), std::floor(corner.y));
        auto pos = [&](float x, float y) { return ImVec2(corner.x + scale * x, corner.y + scale * y); };
        auto *dl = ImGui::GetWindowDrawList();
        if (skin) {
            auto &tex = panel.getTexture().getTextureData();
            dl->AddImage((ImTextureID)(uintptr_t)tex.textureID, corner, ImVec2(corner.x + imageW, corner.y + imageH),
                         ImVec2(0, 0), ImVec2(tex.tex_t, tex.tex_u));
        }
        const Dial dials[] = {{"Cutoff", 25, 37},          {"Resonance", 65, 37},
                              {"Filterenv", 105, 37},      {"Osc1coarse", 158, 37},
                              {"Osc1fine", 198, 37},       {"Osc2coarse", 249, 37},
                              {"Osc2fine", 289, 37},       {"Osc3amount", 341, 37},
                              {"Pulsewidth", 391, 39},     {"Fm", 433, 39},
                              {"Lfo1amount", 60, 134},     {"Lfo1speed", 99, 134},
                              {"Lfo2amount", 60, 230},     {"Lfo2speed", 99, 230},
                              {"Ampattack", 143, 178},     {"Ampdecay", 183, 178},
                              {"Ampsustain", 222, 178},    {"Amprelease", 261, 178},
                              {"Filterattack", 315, 178},  {"Filterdecay", 354, 178},
                              {"Filtersustain", 394, 178}, {"Filterrelease", 433, 178},
                              {"Drive", 393, 255},         {"Tone", 433, 255}};
        for (auto d : dials) {
            int hi = std::string(d.key) == "Cutoff" ? 512 : 128;
            int v = read<float>(d.key);
            if (!skin) {
                if (ImGui::SliderInt(d.key, &v, 0, hi))
                    write<float>(d.key, v);
                controlMenu(d.key);
                continue;
            }
            ImGui::SetCursorScreenPos(pos(d.x - 15, d.y - 15));
            ImGui::InvisibleButton(d.key, ImVec2(30 * scale, 30 * scale));
            if (ImGui::IsItemActivated())
                start = v;
            if (ImGui::IsItemActive()) {
                v = std::clamp(start - int(ImGui::GetMouseDragDelta(0, 0).y * hi / (160 * scale)), 0, hi);
                if (v != read<float>(d.key))
                    write<float>(d.key, v);
            }
            if (ImGui::IsItemHovered() || ImGui::IsItemActive())
                ImGui::SetTooltip("%s  %d", d.key, v);
            controlMenu(d.key);
            float a = (.75f + 1.5f * v / hi) * PI;
            dl->AddLine(pos(d.x + 6 * cos(a), d.y + 6 * sin(a)), pos(d.x + 13 * cos(a), d.y + 13 * sin(a)),
                        IM_COL32(198, 255, 158, 255), 2 * scale);
        }
        auto button = [&](const char *key, int x, int y, int index = -1) {
            bool selected = index < 0 ? read<float>(key) > 0 : read<int>(key) == index;
            ImGui::PushID(key);
            ImGui::PushID(index);
            if (skin) {
                ImGui::SetCursorScreenPos(pos(x - 5, y - 5));
                if (selected)
                    dl->AddCircleFilled(pos(x, y), 3.3f * scale, IM_COL32(192, 255, 94, 255));
            }
            bool hit = skin ? ImGui::InvisibleButton("##switch", ImVec2(10 * scale, 10 * scale))
                            : ImGui::RadioButton(
                                  (std::string(key) + (index >= 0 ? " " + ofToString(index) : "")).c_str(), selected);
            if (hit) {
                if (index < 0)
                    write<float>(key, !selected);
                else
                    write<int>(key, index);
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", key);
            controlMenu(key);
            ImGui::PopID();
            ImGui::PopID();
        };
        for (int i = 0; i < 4; i++) {
            button("Osc1shape", 147 + 19 * i, 77, i);
            button("Osc2shape", 239 + 19 * i, 77, i);
            button("Lfo1shape", 47 + 19 * i, 103, i);
            button("Lfo2shape", 47 + 19 * i, 199, i);
        }
        for (int i = 0; i < 2; i++)
            button("Osc3shape", 331 + 19 * i, 77, i);
        for (int i = 0; i < 3; i++) {
            button("Lfo1target", 5, 112 + 12 * i, i);
            button("Lfo2target", 5, 208 + 12 * i, i);
            button("Filtertype", 6 + 47 * i, 76, i);
            button("Filtertype", 6 + 47 * i, 86, i + 3);
        }
        for (auto d : std::initializer_list<Dial>{{"Keytrack", 86, 8},
                                                  {"Distortion", 371, 225},
                                                  {"Dualvoice", 370, 86},
                                                  {"Ringmod", 370, 76},
                                                  {"Lfo1sync", 6, 151},
                                                  {"Lfo1reset", 6, 162},
                                                  {"Lfo2sync", 6, 247},
                                                  {"Lfo2reset", 6, 258}})
            button(d.key, d.x, d.y);
        if (skin) {
            for (int i = 0; i < 2; i++) {
                int x = i ? 294 : 124;
                auto y = [&](int j) { return read<float>(dials[14 + 4 * i + j].key) / 128.f; };
                float a = 48 * y(0), d = a + 48 * y(1), r = 154 - 48 * y(3), s = 153 - 39 * y(2) * y(2);
                ImVec2 path[] = {pos(x, 153), pos(x + a, 114), pos(x + d, s), pos(x + r, s), pos(x + 154, 153)};
                dl->AddPolyline(path, 5, IM_COL32(157, 255, 201, 255), 0, 1.5f * scale);
            }
            ImGui::SetCursorScreenPos(ImVec2(corner.x, corner.y + imageH));
            ImGui::Dummy(ImVec2(imageW, 0));
        }
        ImGui::TextDisabled("Drag dials up or down. Right-click: value, publish, modulate, timeline, MIDI.");
    }
    void editor() {
        if (!attempted) {
            attempted = true;
            panel.load("Supercollider/WaspBox/Back.bmp");
            // One texel per unit, never blended with its neighbours.
            if (panel.isAllocated())
                panel.getTexture().setTextureMinMagFilter(GL_NEAREST, GL_NEAREST);
        }
        const bool skin = panel.isAllocated();
        const float z = ofxOceanodeShared::getZoomLevel();
        // Pixel perfect: the artwork is drawn at exactly its own resolution,
        // whatever that is, and the window is made to fit it. No zoom, no
        // stretching with the window. The dial layout is that of the
        // 457 pixel wide original and follows a skin of another size.
        // The Modulation and Effects tabs get a wide window of their own.
        const float imageW = skin ? panel.getWidth() : 457, imageH = skin ? panel.getHeight() : 286;
        const bool panelTab = tab == 0;
        int flags = 0;
        if (panelTab && skin) {
            if (windowH <= 0)
                windowH = imageH + 150;
            ImGui::SetNextWindowSize(ImVec2(imageW + 2 * ImGui::GetStyle().WindowPadding.x, windowH),
                                     ImGuiCond_Always);
            flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        } else if (panelTab) {
            ImGui::SetNextWindowSize(ImVec2(473, 600), ImGuiCond_FirstUseEver);
        } else if (sizedTab != tab) {
            if (wideSize.x <= 0)
                wideSize = ImVec2(1000 * z, 720 * z);
            ImGui::SetNextWindowSize(wideSize, ImGuiCond_Always);
        }
        sizedTab = tab;
        bool open = true;
        scBoxWindowOnTop();
        if (ImGui::Begin(getWindowId().c_str(), &open, flags)) {
            if (!panelTab)
                wideSize = ImGui::GetWindowSize();
            piano.beginContent(getParameter<Floats>("Pitch"), getParameter<Floats>("Gate"), numChannels.get());
            if (ImGui::BeginTabBar("##waspTabs")) {
                if (ImGui::BeginTabItem("Panel")) {
                    tab = 0;
                    drawPanel(skin, imageW, imageH);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Modulation", nullptr, mod.jumpFlags(scModulation::JumpBoth))) {
                    tab = 1;
                    const float w = ImGui::GetContentRegionAvail().x;
                    auto gap = []() {
                        ImGui::Spacing();
                        ImGui::Separator();
                        ImGui::Spacing();
                    };
                    mod.drawEnvelopes(w);
                    gap();
                    mod.drawLfos(w);
                    gap();
                    mod.drawRouting(w);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Effects")) {
                    tab = 2;
                    drawFxTab(ImGui::GetContentRegionAvail().x);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            scKeyboardPiano::endContent();
        }
        ImGui::End();
        if (!open)
            show = false;
    }
    int start = 0;
    float windowH = 0;
    int tab = 0, sizedTab = -1;
    ImVec2 wideSize{0, 0};

  public:
    scWaspBox(synthdefDesc desc, std::vector<serverManager *> serverList)
        : scSynthdef(std::move(desc)), servers(std::move(serverList)) {}
    ~scWaspBox() {
        own.unsubscribeAll();
        for (auto &[s, st] : states)
            releaseExtras(s, st);
    }
    void setup() override;
    void update(ofEventArgs &e) override;
    void draw(ofEventArgs &) override {
        if (show.get())
            editor();
        piano.finishFrame();
    }
    std::string getWindowTitle() override { return "WaspBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool> *getWindowToggle() override { return &show; }
    void setBpm(float b) override;
    // A published LFO output is read back from the server: keep running
    bool keepsGraphAlive() const override { return mod.hasLfoOutputs(); }

    void createSynth(ofxSCServer *server) override;
    void free(ofxSCServer *server) override;
    void moveSynthBefore(ofxSCServer *server, int nodeID) override;
    void setOutputBus(ofxSCServer *server, int index, int bus) override;
    int getOutputBusIndex(ofxSCServer *server, int index) override;
    void activate() override;
    void deactivate() override;
    void applyGraphSuspended(ofxSCServer *server, bool suspended) override;
    void resendParametersForNRT() override;

    void presetSave(ofJson &json) override;
    void loadBeforeConnections(ofJson &json) override;
    void presetRecallAfterSettingParameters(ofJson &json) override;
};

#include "scWaspBoxEngine.inl"
