//
//  scAssistantNode.h
//  ofxOceanodeSuperCollider
//
//  A Box synth's sound as text for the timeline's composition assistant
//  (get_node): what its window holds, read from the state the node saves
//  (presetSave), because a Box shows few of its controls on the node itself.
//  Pure (saved JSON in, text out), shared by the live provider
//  (scTimelineAssistant.h) and the test (tools/assistant/mixer_state_test.py).
//
//  Kept short: a section whose "<Section>_On" switches are all off is left
//  out, as are oscillators and filters past the counts in use, LFOs no
//  matrix route reads, and external inputs at zero. The modulation matrix is
//  listed as its non-zero routes. Header only.
//

#pragma once

#include "ofJson.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace scAssistantNode {

inline std::string value(const ofJson& v) {
    char buffer[48];
    if(v.is_boolean()) return v.get<bool>() ? "on" : "off";
    if(v.is_number_integer()) return std::to_string(v.get<long long>());
    if(v.is_number()) {
        const double d = v.get<double>();
        std::snprintf(buffer, sizeof(buffer), std::abs(d) >= 100 ? "%.1f" : "%.3g", d);
        return buffer;
    }
    if(v.is_string()) {
        auto s = v.get<std::string>();
        char* end = nullptr;
        const double d = std::strtod(s.c_str(), &end);
        if(!s.empty() && end != nullptr && *end == '\0') return value(ofJson(d));   // a number saved as text
        const auto slash = s.find_last_of('/');
        if(slash != std::string::npos && s.size() > 40) s = s.substr(slash + 1);   // a file: its name
        return s.size() > 60 ? s.substr(0, 57) + "..." : s;
    }
    if(v.is_array() && v.size() <= 4) {
        std::string out = v.size() == 1 ? "" : "[";
        for(size_t i = 0; i < v.size(); ++i) out += (i ? ", " : "") + value(v[i]);
        return out + (v.size() == 1 ? "" : "]");
    }
    return "";
}

// "Osc3_Width" -> "Osc3"; "Cutoff" -> "Cutoff".
inline std::string sectionOf(const std::string& key) {
    const auto underscore = key.find('_');
    return underscore == std::string::npos ? key : key.substr(0, underscore);
}
// The number at the end of a section name ("Osc3" -> 3, "F2" -> 2, "LFO8" -> 8), 0 for none.
inline int sectionIndex(const std::string& section) {
    size_t i = section.size();
    while(i > 0 && std::isdigit(static_cast<unsigned char>(section[i - 1]))) --i;
    return i < section.size() ? std::atoi(section.c_str() + i) : 0;
}
inline std::string sectionStem(const std::string& section) {
    size_t i = section.size();
    while(i > 0 && std::isdigit(static_cast<unsigned char>(section[i - 1]))) --i;
    return section.substr(0, i);
}

// Sources of the shared modulation (scModulation): LFO 1-8, Env 1-4,
// velocity, random, external 1-8, voice index.
inline std::string modSource(int s) {
    if(s < 8) return "LFO" + std::to_string(s + 1);
    if(s < 12) return "Env" + std::to_string(s - 7);
    if(s == 12) return "Velocity";
    if(s == 13) return "Random";
    if(s < 22) return "Ext" + std::to_string(s - 13);
    if(s == 22) return "Voice";
    return "Source" + std::to_string(s + 1);
}

// The sections of a flat control map ("Osc1_Width", "Env2_Decay"...), one
// line each, leaving out what does not sound (see the file comment). `pad`:
// a kit pad's controls, where only the first envelope and no LFO is listed.
inline std::string sections(const ofJson& state, const std::set<int>& usedSources, bool pad, int& skipped) {
    std::ostringstream out;
    auto count = [&](const char* key) {
        if(!state.contains(key)) return -1;
        const auto text = value(state[key]);
        return text.empty() ? -1 : std::atoi(text.c_str());
    };
    const int oscillators = count("Oscillators"), filters = count("Filters");
    std::vector<std::string> order;
    std::map<std::string, std::vector<std::pair<std::string, const ofJson*>>> grouped;
    for(auto it = state.begin(); it != state.end(); ++it) {
        const auto section = sectionOf(it.key());
        if(!grouped.count(section)) order.push_back(section);
        grouped[section].push_back({it.key(), &it.value()});
    }
    // Effects switched off by a switch of another name ("Compressor_On" for "Comp_Ratio").
    std::vector<std::string> offSwitches;
    for(auto it = state.begin(); it != state.end(); ++it) {
        const auto& key = it.key();
        if(key.size() > 3 && key.compare(key.size() - 3, 3, "_On") == 0 && value(it.value()) != "on" && value(it.value()) != "1")
            offSwitches.push_back(key.substr(0, key.size() - 3));
    }
    for(const auto& section : order) {
        const auto& entries = grouped[section];
        const auto stem = sectionStem(section);
        if(std::any_of(offSwitches.begin(), offSwitches.end(), [&](const std::string& off) {
               return off != section && section.size() >= 3 && off.rfind(section, 0) == 0;
           })) { ++skipped; continue; }
        const int index = sectionIndex(section);
        if(stem == "Osc" && oscillators >= 0 && index > oscillators) { ++skipped; continue; }
        if(stem == "F" && filters >= 0 && index > filters) { ++skipped; continue; }
        if(stem == "LFO" && index > 0 && (pad || !usedSources.count(index - 1))) { ++skipped; continue; }
        if(pad && stem == "Env" && index > 1) { ++skipped; continue; }
        bool anySwitch = false, anyOn = false;
        for(const auto& [key, v] : entries)
            if(key.size() > 3 && key.compare(key.size() - 3, 3, "_On") == 0) { anySwitch = true; anyOn |= value(*v) == "on" || value(*v) == "1"; }
        if(anySwitch && !anyOn) { ++skipped; continue; }
        std::string line;
        for(const auto& [key, v] : entries) {
            const auto text = value(*v);
            if(text.empty()) continue;
            if(stem == "Ext" && (text == "0" || text == "[0]")) continue;
            const std::string name = key == section ? std::string() : key.substr(section.size() + 1);
            line += (line.empty() ? "" : ", ") + (name.empty() ? text : name + " " + text);
        }
        if(!line.empty()) out << "  " << section << ": " << line << "\n";
    }
    return out.str();
}

// `saved`: what the node's presetSave wrote. `box`: its main key ("analogBox"),
// the object with the most entries when empty. `targets`: the matrix's
// target names in order, when known (else numbered).
inline std::string describe(const ofJson& saved, std::string box = "", const std::vector<std::string>& targets = {}) {
    if(!saved.is_object()) return "";
    if(box.empty()) {
        size_t most = 0;
        for(auto it = saved.begin(); it != saved.end(); ++it)
            if(it.value().is_object() && it.value().size() > most) { most = it.value().size(); box = it.key(); }
    }
    if(box.empty() || !saved.contains(box) || !saved[box].is_object() || saved[box].size() < 12) box.clear();
    static const ofJson none = ofJson::object();
    const auto& state = box.empty() ? none : saved[box];
    bool kit = false;
    for(auto it = saved.begin(); it != saved.end(); ++it)
        kit |= it.key().size() >= 4 && it.key().compare(it.key().size() - 4, 4, "Pads") == 0 && it.value().is_array();
    if(box.empty() && !kit) return "";
    std::ostringstream out;
    // The matrix: non-zero routes, and which sources they read.
    std::set<int> usedSources;
    std::string routes;
    for(auto it = saved.begin(); it != saved.end(); ++it) {
        const auto& key = it.key();
        if(key.size() < 9 || key.compare(key.size() - 9, 9, "ModMatrix") != 0 || !it.value().is_array()) continue;
        const auto& m = it.value();
        const int sources = 23;
        const int perSource = static_cast<int>(m.size()) / sources;
        if(perSource <= 0) continue;
        for(size_t i = 0; i < m.size(); ++i) {
            if(!m[i].is_number() || std::abs(m[i].get<double>()) < 1e-6) continue;
            const int s = static_cast<int>(i) / perSource, t = static_cast<int>(i) % perSource;
            usedSources.insert(s);
            const std::string target = t < static_cast<int>(targets.size()) ? targets[static_cast<size_t>(t)] : "target " + std::to_string(t + 1);
            routes += (routes.empty() ? "" : ", ") + modSource(s) + " -> " + target + " " + value(m[i]) +
                      " [cell " + std::to_string(i) + "]";
        }
    }
    int skipped = 0;
    const auto sectionsText = sections(state, usedSources, false, skipped);
    const int oscillators = state.contains("Oscillators") && state["Oscillators"].is_number() ? state["Oscillators"].get<int>() : -1;
    const int filters = state.contains("Filters") && state["Filters"].is_number() ? state["Filters"].get<int>() : -1;
    out << sectionsText;
    // A kit: its pads (SampleBox), each with its sample and what is on.
    for(auto it = saved.begin(); it != saved.end(); ++it) {
        const auto& key = it.key();
        if(key.size() < 4 || key.compare(key.size() - 4, 4, "Pads") != 0 || !it.value().is_array()) continue;
        int n = 0;
        for(const auto& pad : it.value()) {
            ++n;
            if(!pad.is_object()) continue;
            out << "  pad " << n << " \"" << pad.value("name", std::string()) << "\"";
            if(pad.contains("path") && pad["path"].is_string()) {
                const auto path = pad["path"].get<std::string>();
                out << " sample " << path.substr(path.find_last_of('/') == std::string::npos ? 0 : path.find_last_of('/') + 1);
            }
            out << "\n";
            if(pad.contains("controls") && pad["controls"].is_object()) {
                int padSkipped = 0;
                auto text = sections(pad["controls"], {}, true, padSkipped);
                // Indent under the pad.
                std::string indented;
                for(size_t i = 0; i < text.size(); ++i) { if(i == 0 || text[i - 1] == '\n') indented += "  "; indented += text[i]; }
                out << indented;
            }
        }
    }
    std::string head = "SOUND (" + (box.empty() ? std::string("pads") : box) + ", from the node's window)";
    if(oscillators >= 0) head += ", " + std::to_string(oscillators) + " oscillator(s)";
    if(filters >= 0) head += ", " + std::to_string(filters) + " filter(s)";
    head += "; sections switched off, unused slots and LFOs no route reads are left out (" + std::to_string(skipped) + ")\n";
    std::string text = head + out.str();
    if(!box.empty()) text += "  modulation matrix: " + (routes.empty() ? std::string("no routes") : routes) + "\n";
    return text;
}

}  // namespace scAssistantNode
