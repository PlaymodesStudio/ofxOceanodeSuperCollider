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

#include "scAssistantMixer.h"
#include "scAssistantNode.h"

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimeline.h"
#include "Assistant/ofxOceanodeTimelineAssistantProvider.h"
#include "../nodes/routing/scMixerPro.h"
#include <cstdlib>
#include <filesystem>

class scTimelineAssistant : public ofxOceanodeTimelineAssistantProvider {
public:
    static scTimelineAssistant& get() {
        static scTimelineAssistant assistant;
        return assistant;
    }
    static void install() { ofxOceanodeTimelineAssistantProviders::setProvider(&get()); }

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
        ofJson saved;
        node.presetSave(saved);
        std::vector<std::string> targets;
        std::string name = node.nodeName();
        for(auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if(name.find("analogbox") != std::string::npos)
            targets = {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise", "Cutoff", "Reso", "Drive", "Filter Fb",
                       "Amp", "Pan", "Cutoff 2", "Reso 2", "Cutoff 3", "Reso 3", "Cutoff 4", "Reso 4"};
        return scAssistantNode::describe(saved, "", targets);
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
