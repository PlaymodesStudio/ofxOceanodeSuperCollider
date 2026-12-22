//
//  scTimelineAssistant.h
//  ofxOceanodeSuperCollider
//
//  What the timeline's composition assistant learns from this addon
//  (ofxOceanodeTimeline's Assistant/ofxOceanodeTimelineAssistantProvider.h,
//  docs/assistant.md there): the node notes in assistant/ (knowledge files),
//  Mixer Pro as text, and the sample libraries to search.
//
//  The mixer text itself is scAssistantMixer.h (a pure function, shared
//  with the tests).
//
//  Only ofxOceanodeSuperCollider.cpp includes this (header only).
//

#pragma once

#include "../nodes/boxSynths/metroBox/scMetroBoxJson.h"
#include "scAssistantMixer.h"
#include "scAssistantNode.h"
#include "scAssistantMixerEdit.h"
#include "scAssistantControls.h"

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimeline.h"
#include "Assistant/ofxOceanodeTimelineAssistantProvider.h"
#include "../nodes/routing/scMixerPro.h"
#include "../ofxOceanodeSuperColliderController.h"
#include <cstdlib>
#include <filesystem>

class scTimelineAssistant : public ofxOceanodeTimelineAssistantProvider {
public:
    static scTimelineAssistant& get() {
        static scTimelineAssistant assistant;
        return assistant;
    }
    static void install(ofxOceanodeSuperColliderController* controller = nullptr) {
        get().controller = controller;
        ofxOceanodeTimelineAssistantProviders::setProvider(&get());
    }
    // Render Audio is the controller's (the assistant's renders go through it).
    ofxOceanodeSuperColliderController* controller = nullptr;
    bool startRender(const std::string& timelineName, double inBeat, double outBeat, double beatsPerBar, float bpm, bool stems,
                     const std::string& path, std::string& error) override {
        if(controller == nullptr) { error = "The SuperCollider controller is not available."; return false; }
        return controller->startAssistantRender(timelineName, inBeat, outBeat, beatsPerBar, bpm, stems, path, error);
    }
    void cancelRender() override { if(controller != nullptr) controller->cancelAssistantRender(); }
    bool renderEnded(bool& ok, std::string& message) override {
        if(controller == nullptr) { ok = false; message = "No controller."; return true; }
        if(controller->assistantRenderRunning()) return false;
        ok = !controller->lastTimelineRenderFailed();
        message = controller->lastTimelineRenderMessage();
        return true;
    }

    // assistant/ in this addon, beside src/ (found from this header, as the
    // synthdefs folder is: a development build reads the addon itself).
    static std::string notesFolder() {
        return (std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "assistant").string();
    }

    std::vector<std::string> knowledgeFiles() override {
        std::vector<std::string> files;
        std::error_code error;
        const std::filesystem::path folder = notesFolder();
        for(const char* sub : {"nodes", "library"}) {
            std::vector<std::string> found;
            for(std::filesystem::directory_iterator it(folder / sub, error), end; !error && it != end; it.increment(error))
                if(it->path().extension() == ".md") found.push_back(it->path().string());
            std::sort(found.begin(), found.end());
            files.insert(files.end(), found.begin(), found.end());
        }
        return files;
    }

    std::string describeMixer(ofxOceanodeNodeModel& node, const std::map<int, std::string>& trackOfStrip) override {
        auto* mixer = dynamic_cast<scMixerPro*>(&node);
        if(mixer == nullptr) return "";
        ofJson saved;
        mixer->presetSave(saved);
        return scAssistantMixer::describe(saved.contains("mixerPro") ? saved["mixerPro"] : ofJson(), trackOfStrip,
                                          "Mixer Pro \"" + node.getParameterGroup().getName() + "\"");
    }

    // A Box keeps most of its sound in its window, not on the node: what it
    // saves, summarized (scAssistantNode.h). Mixer Pro is get_node "mixer".
    std::string describeNode(ofxOceanodeNodeModel& node) override {
        if(dynamic_cast<scMixerPro*>(&node) != nullptr) return "";
        if(auto* described = dynamic_cast<scAssistantDescribed*>(&node)) return described->assistantDescription();
        ofJson saved;
        node.presetSave(saved);
        // A MetroBox: its lanes, each with what differs from a new lane (the
        // names set_generator's "metro" takes: a lane carries over as it is).
        if(saved.contains("MetroBoxLayers") && saved["MetroBoxLayers"].is_array()) {
            const ofJson fresh = metrobox::layerToJson(metrobox::Layer());
            // Which lanes play: the node's Layers; its Seed is the rows' globalSeed.
            int layers = 8, seed = 1;
            auto numberOf = [&](const char* key, int fallback) {
                if(!saved.contains(key)) return fallback;
                const auto& v = saved[key];
                if(v.is_number()) return static_cast<int>(v.get<double>());
                if(v.is_string()) return std::atoi(v.get<std::string>().c_str());
                return fallback;
            };
            layers = numberOf("Layers", 8);
            seed = numberOf("Seed", 1);
            std::string out = "  MetroBox: Layers " + std::to_string(layers) + " (only lanes 1.." + std::to_string(layers) + " play; channel n of its Gates output is lane n), Seed " +
                              std::to_string(seed) + " (the rows' globalSeed).\n  Its lanes (times in ticks, 48 to a beat; each is what set_generator kind metro takes for a Drum Grid row):\n";
            int number = 0;
            for(const auto& lane : saved["MetroBoxLayers"]) {
                ++number;
                if(!lane.is_object()) continue;
                ofJson differs = ofJson::object();
                for(auto it = lane.begin(); it != lane.end(); ++it)
                    if(it.key() != "advanced" && it.key() != "id" && it.key() != "ops" && (!fresh.contains(it.key()) || fresh[it.key()] != it.value()))
                        differs[it.key()] = it.value();
                // Its mutations as text set_generator takes back ("ops=type:seed|type:seed").
                std::string ops;
                if(lane.contains("ops") && lane["ops"].is_array())
                    for(const auto& op : lane["ops"])
                        if(op.is_array() && op.size() >= 2) ops += (ops.empty() ? "" : "|") + std::to_string(op[0].get<int>()) + ":" + std::to_string(op[1].get<uint32_t>());
                if(!ops.empty()) differs["ops"] = ops;
                std::string text = differs.dump();
                text.erase(std::remove(text.begin(), text.end(), '"'), text.end());
                out += "    lane " + std::to_string(number) + (number > layers ? " (not playing: beyond Layers)" : lane.value("mute", false) ? " (muted)" : "") + ": " + text +
"\n";
            }
            return out;
        }
        std::vector<std::string> targets;
        std::string name = node.nodeName();
        for(auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if(name.find("analogbox") != std::string::npos)
            targets = {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise", "Cutoff", "Reso", "Drive", "Filter Fb",
                       "Amp", "Pan", "Cutoff 2", "Reso 2", "Cutoff 3", "Reso 3", "Cutoff 4", "Reso 4"};
        return scAssistantNode::describe(saved, "", targets);
    }

    // ---- Building sound: the Boxes' window controls, pads, routes; Mixer Pro ----
    ofAbstractParameter* soundControl(ofxOceanodeNodeModel& node, const std::string& key, int pad) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantControl(key, pad) : nullptr;
    }
    std::vector<std::string> soundControlKeys(ofxOceanodeNodeModel& node, int pad) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantControlKeys(pad) : std::vector<std::string>{};
    }
    int kitPads(ofxOceanodeNodeModel& node) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantPads() : 0;
    }
    bool setStepPattern(ofxOceanodeNodeModel& node, const nlohmann::json& request, std::string& result, std::string& error,
                        std::function<void()>& undo) override {
        auto* box = dynamic_cast<scAssistantPattern*>(&node);
        return box != nullptr && box->assistantSetPattern(request, result, error, undo);
    }
    int kitPadLimit(ofxOceanodeNodeModel& node) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantPadLimit() : 0;
    }
    bool loadSample(ofxOceanodeNodeModel& node, int pad, const std::string& path, std::string& previous, std::string& error) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        if(box == nullptr) { error = "This node loads no samples."; return false; }
        return box->assistantLoadSample(pad, path, previous, error);
    }
    std::vector<std::string> routeTargets(ofxOceanodeNodeModel& node) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantRouteTargets() : std::vector<std::string>{};
    }
    bool setRoute(ofxOceanodeNodeModel& node, int source, int target, float amount, float& previous) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr && box->assistantRoute(source, target, amount, previous);
    }
    // The saved block edited (scAssistantMixerEdit.h), then applied through
    // the mixer's own state path, which clamps each value to its parameter.
    bool editMixer(ofxOceanodeNodeModel& node, const std::string& strip, const std::vector<std::pair<std::string, std::string>>& settings,
                   std::function<void()>& undo, std::string& result, std::string& error) override {
        auto* mixer = dynamic_cast<scMixerPro*>(&node);
        if(mixer == nullptr) { error = "Not a Mixer Pro."; return false; }
        ofJson before;
        mixer->presetSave(before);
        ofJson after = before;
        if(!after.contains("mixerPro") || !scAssistantMixer::edit(after["mixerPro"], strip, settings, result, error)) {
            if(error.empty()) error = "The mixer has no state to edit.";
            return false;
        }
        if(!applyState(*mixer, after, error)) return false;
        undo = [mixer, before]() { std::string ignored; applyState(*mixer, before, ignored); };
        return true;
    }
    static bool applyState(scMixerPro& mixer, const ofJson& state, std::string& error) {
        if(!mixer.morphCheck(state, error) || !mixer.morphBegin(state, error)) return false;
        mixer.morphApply(1.0f, true);
        mixer.morphEnd(true);
        return true;
    }

    std::vector<LibraryRoot> sampleRoots() override {
        std::vector<LibraryRoot> roots;
        const char* home = std::getenv("HOME");
        if(home != nullptr) {
            const std::filesystem::path samples = std::filesystem::path(home) / "Documents" / "SAMPLES";
            // The best one-shots first: Splice percussion, then the whole library.
            roots.push_back({(samples / "PERCUSSION" / "SPLICE").string(), "SAMPLES/PERCUSSION/SPLICE", 0});
            roots.push_back({samples.string(), "SAMPLES", 1});
        }
        roots.push_back({ofToDataPath("Supercollider/Samples", true), "app Samples", 2});
        return roots;
    }
};

#endif
