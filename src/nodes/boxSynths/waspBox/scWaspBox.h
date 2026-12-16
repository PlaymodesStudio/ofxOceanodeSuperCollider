#pragma once
#include "../../synthdefs/scSynthdef.h"
#include "scBoxWindow.h"
#include "../shared/scKeyboardPiano.h"
#include "../../../ui/scTimelineMenu.h"
#include "ofImage.h"
#include "ofxOceanodeShared.h"
#include <set>

// Retain scSynthdef's vector controls, NRT scheduling, global tuning,
// snapshots and dynamic channel compilation. The editor uses those same pins.
class scWaspBox final : public scSynthdef {
    ofParameter<bool> show, pins;
    ofEventListener visibility;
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
    ofxOceanodeAbstractParameter *nodeParameter(const std::string &key) {
        auto &group = getParameterGroup();
        return group.contains(key) ? dynamic_cast<ofxOceanodeAbstractParameter *>(&group.get(key)) : nullptr;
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
    // node) and its right-click menu (value, publish, timeline and MIDI).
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
    void editor() {
        if (!attempted) {
            attempted = true;
            panel.load("Supercollider/WaspBox/Back.bmp");
            // One texel per unit, never blended with its neighbours.
            if (panel.isAllocated())
                panel.getTexture().setTextureMinMagFilter(GL_NEAREST, GL_NEAREST);
        }
        const bool skin = panel.isAllocated();
        // Pixel perfect: the artwork is drawn at exactly its own resolution,
        // whatever that is, and the window is made to fit it. No zoom, no
        // stretching with the window. The dial layout is that of the
        // 457 pixel wide original and follows a skin of another size.
        const float imageW = skin ? panel.getWidth() : 457, imageH = skin ? panel.getHeight() : 286;
        const float scale = imageW / 457.f;
        int flags = 0;
        if (skin) {
            if (windowH <= 0)
                windowH = imageH + 120;
            ImGui::SetNextWindowSize(ImVec2(imageW + 2 * ImGui::GetStyle().WindowPadding.x, windowH),
                                     ImGuiCond_Always);
            flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        } else {
            ImGui::SetNextWindowSize(ImVec2(473, 600), ImGuiCond_FirstUseEver);
        }
        bool open = true;
        scBoxWindowOnTop();
        if (ImGui::Begin(getWindowId().c_str(), &open, flags)) {
            piano.beginContent(getParameter<Floats>("Pitch"), getParameter<Floats>("Gate"),
                               numChannels.get());
            // The piano footer changes height when it is unfolded: grow or
            // shrink the window by what the panel and its hint line lack.
            if (skin)
                windowH = std::round(ImGui::GetWindowHeight() + imageH + ImGui::GetStyle().ItemSpacing.y +
                                     ImGui::GetTextLineHeightWithSpacing() -
                                     ImGui::GetContentRegionAvail().y);
            auto corner = ImGui::GetCursorScreenPos();
            corner = ImVec2(std::floor(corner.x), std::floor(corner.y));
            auto pos = [&](float x, float y) { return ImVec2(corner.x + scale * x, corner.y + scale * y); };
            auto *dl = ImGui::GetWindowDrawList();
            if (skin) {
                auto &tex = panel.getTexture().getTextureData();
                dl->AddImage((ImTextureID)(uintptr_t)tex.textureID, corner,
                             ImVec2(corner.x + imageW, corner.y + imageH), ImVec2(0, 0),
                             ImVec2(tex.tex_t, tex.tex_u));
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
                dl->AddLine(pos(d.x + 6 * cos(a), d.y + 6 * sin(a)),
                            pos(d.x + 13 * cos(a), d.y + 13 * sin(a)), IM_COL32(198, 255, 158, 255),
                            2 * scale);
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
                bool hit = skin
                               ? ImGui::InvisibleButton("##switch", ImVec2(10 * scale, 10 * scale))
                               : ImGui::RadioButton(
                                     (std::string(key) + (index >= 0 ? " " + ofToString(index) : "")).c_str(),
                                     selected);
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
                    ImVec2 path[] = {pos(x, 153), pos(x + a, 114), pos(x + d, s), pos(x + r, s),
                                     pos(x + 154, 153)};
                    dl->AddPolyline(path, 5, IM_COL32(157, 255, 201, 255), 0, 1.5f * scale);
                }
                ImGui::SetCursorScreenPos(ImVec2(corner.x, corner.y + imageH));
                ImGui::Dummy(ImVec2(imageW, 0));
            }
            ImGui::TextDisabled("Drag dials up or down. Right-click: value, publish, timeline, MIDI.");
            scKeyboardPiano::endContent();
        }
        ImGui::End();
        if (!open)
            show = false;
    }
    int start = 0;
    float windowH = 0;

  public:
    explicit scWaspBox(synthdefDesc desc) : scSynthdef(std::move(desc)) {}
    void setup() override {
        scSynthdef::setup();
        addParameter(show.set("Show", false));
        addParameter(pins.set("Pins", false));
        visibility = pins.newListener([this](bool &all) { compact(all); });
        compact(false);
        timeline.setup(
            this, nullptr, nullptr, [this]() { return std::vector<std::string>(published.begin(), published.end()); });
    }
    void presetSave(ofJson &json) override {
        scSynthdef::presetSave(json);
        json["waspBoxPublished"] = std::vector<std::string>(published.begin(), published.end());
    }
    void loadBeforeConnections(ofJson &json) override {
        scSynthdef::loadBeforeConnections(json);
        published.clear();
        if (json.contains("waspBoxPublished") && json["waspBoxPublished"].is_array())
            for (auto &k : json["waspBoxPublished"])
                if (k.is_string())
                    published.insert(k.get<std::string>());
        compact(pins.get());
    }
    std::string getWindowTitle() override { return "WaspBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool> *getWindowToggle() override { return &show; }
    void draw(ofEventArgs &) override {
        if (show.get())
            editor();
        piano.finishFrame();
    }
};
