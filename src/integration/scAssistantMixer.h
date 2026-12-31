//
//  scAssistantMixer.h
//  ofxOceanodeSuperCollider
//
//  Mixer Pro as text for the timeline's composition assistant: a pure
//  function of the mixerPro block a Mixer Pro saves (scMixerPro::presetSave),
//  so the live tool (scTimelineAssistant.h) and the tests share it. Levels in
//  dB; only what is on or differs from a fresh strip. Header only.
//

#pragma once

#include "ofJson.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace scAssistantMixer {

inline std::string fixed(double value, int decimals) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
    std::string text = buffer;
    if(text.find('.') != std::string::npos) {
        while(text.back() == '0') text.pop_back();
        if(text.back() == '.') text.pop_back();
    }
    return text == "-0" ? "0" : text;
}
// A linear gain as dB ("+2.6 dB", "0 dB", "-inf dB").
inline std::string dB(double gain) {
    if(gain <= 1e-6) return "-inf dB";
    const double db = 20.0 * std::log10(gain);
    if(std::abs(db) < 0.05) return "0 dB";
    return (db > 0 ? "+" : "") + fixed(db, 1) + " dB";
}
inline double number(const ofJson& j, const char* key, double fallback = 0.0) {
    return j.is_object() && j.contains(key) && j[key].is_number() ? j[key].get<double>() : fallback;
}
inline bool flag(const ofJson& j, const char* key) {
    return j.is_object() && j.contains(key) && j[key].is_boolean() && j[key].get<bool>();
}
inline double at(const ofJson& array, size_t index, double fallback = 0.0) {
    return array.is_array() && index < array.size() && array[index].is_number() ? array[index].get<double>() : fallback;
}

// The inserts and settings of one strip that differ from a fresh strip.
inline std::vector<std::string> stripParts(const ofJson& s, const std::vector<std::string>& trackNames,
                                           const std::vector<std::string>& returnNames, bool isReturn) {
    std::vector<std::string> parts;
    parts.push_back(dB(number(s, "level", 1.0)));
    const double balance = number(s, "balance");
    if(std::abs(balance) > 0.01) parts.push_back("pan " + fixed(balance, 2));
    if(flag(s, "mute")) parts.push_back("MUTED");
    if(flag(s, "solo")) parts.push_back("SOLO");
    if(s.contains("adapt") && s["adapt"].is_array()) {
        static const char* modes[] = {"Direct", "Wrap", "Blocks", "Stretch"};
        const int mode = static_cast<int>(at(s["adapt"], 0));
        const int in = static_cast<int>(at(s["adapt"], 1));
        if(mode > 0 && mode < 4) parts.push_back(std::string("adapt ") + modes[mode] + (in > 0 ? " from " + std::to_string(in) + " ch" : ""));
    }
    const auto& sc = s.contains("sidechain") ? s["sidechain"] : ofJson();
    // (the first source, then "sidechainMore": the strip ducks to the loudest)
    std::vector<int> sources;
    if(static_cast<int>(at(sc, 0)) > 0) sources.push_back(static_cast<int>(at(sc, 0)));
    if(s.contains("sidechainMore") && s["sidechainMore"].is_array())
        for(size_t k = 0; k < s["sidechainMore"].size(); ++k)
            if(const int more = static_cast<int>(at(s["sidechainMore"], k)); more > 0) sources.push_back(more);
    if(!sources.empty()) {
        std::string from;
        for(const int source : sources)
            from += (from.empty() ? "" : " + ") + (source - 1 < static_cast<int>(trackNames.size()) ? trackNames[static_cast<size_t>(source - 1)]
                                                                                                   : "strip " + std::to_string(source));
        parts.push_back("ducked by " + from + " (strength " + fixed(at(sc, 1, 1.0), 2) + ", threshold " + fixed(at(sc, 4, -18.0), 1) +
                        " dB, attack " + fixed(at(sc, 2, 10.0), 0) + " ms, release " + fixed(at(sc, 3, 200.0), 0) + " ms" +
                        (at(sc, 5) > 0.5 ? ", post-fader key" : "") + ")");
    }
    const auto& hp = s.contains("hp") ? s["hp"] : ofJson();
    if(flag(hp, "on")) parts.push_back("high-pass " + fixed(number(hp, "freq"), 0) + " Hz" + (flag(hp, "24dB") ? " 24 dB/oct" : " 12 dB/oct"));
    if(flag(s, "eq") && s.contains("bands") && s["bands"].is_array()) {
        std::string eq;
        for(const auto& band : s["bands"])
            if(std::abs(at(band, 1)) > 0.05) eq += (eq.empty() ? "" : ", ") + fixed(at(band, 0), 0) + " Hz " +
                                                   (at(band, 1) > 0 ? "+" : "") + fixed(at(band, 1), 1) + " dB";
        parts.push_back("EQ " + (eq.empty() ? std::string("flat") : eq));
    }
    const auto& comp = s.contains("comp") ? s["comp"] : ofJson();
    if(flag(comp, "on"))
        parts.push_back("comp " + fixed(number(comp, "ratio"), 1) + ":1 at " + fixed(number(comp, "threshold"), 1) + " dB, attack " +
                        fixed(number(comp, "attack"), 1) + " ms, release " + fixed(number(comp, "release"), 0) + " ms" +
                        (std::abs(number(comp, "makeup")) > 0.05 ? ", makeup " + fixed(number(comp, "makeup"), 1) + " dB" : "") +
                        (number(comp, "mix", 1.0) < 0.99 ? ", mix " + fixed(number(comp, "mix"), 2) : ""));
    const auto& sat = s.contains("sat") ? s["sat"] : ofJson();
    if(flag(sat, "on"))
        parts.push_back("saturation drive " + fixed(number(sat, "drive"), 1) +
                        (std::abs(number(sat, "warmth")) > 0.01 ? ", warmth " + fixed(number(sat, "warmth"), 2) : "") +
                        (number(sat, "tone", 20000.0) < 19000.0 ? ", tone " + fixed(number(sat, "tone"), 0) + " Hz" : "") +
                        (number(sat, "mix", 1.0) < 0.99 ? ", mix " + fixed(number(sat, "mix"), 2) : ""));
    const auto& echo = s.contains("echo") ? s["echo"] : ofJson();
    if(flag(echo, "on"))
        parts.push_back("echo " + (flag(echo, "beats") ? fixed(number(echo, "delayBeats"), 3) + " beat" : fixed(number(echo, "delay") * 1000.0, 0) + " ms") +
                        ", feedback " + fixed(number(echo, "feed"), 2) + ", mix " + fixed(number(echo, "mix"), 2) +
                        (number(echo, "pingpong") > 0.01 ? ", ping-pong" : ""));
    const auto& rvb = s.contains("rvb") ? s["rvb"] : ofJson();
    if(flag(rvb, "on"))
        parts.push_back("reverb decay " + fixed(number(rvb, "decay"), 1) + " s, size " + fixed(number(rvb, "size"), 0) +
                        ", predelay " + fixed(number(rvb, "predelay"), 0) + " ms, mix " + fixed(number(rvb, "mix"), 2));
    const auto& wide = s.contains("wide") ? s["wide"] : ofJson();
    if(flag(wide, "on")) {
        std::string w = "stereo";
        if(std::abs(number(wide, "width", 1.0) - 1.0) > 0.01) w += " width " + fixed(number(wide, "width"), 2);
        if(number(wide, "diffuse") > 0.01) w += " diffuse " + fixed(number(wide, "diffuse"), 2);
        if(flag(wide, "bassMono")) w += " mono below " + fixed(number(wide, "bassFreq"), 0) + " Hz";
        parts.push_back(w);
    }
    if(!isReturn && s.contains("sends") && s["sends"].is_array()) {
        for(size_t k = 0; k < s["sends"].size() && k < returnNames.size(); ++k) {
            const double level = at(s["sends"][k], 0);
            if(level <= 1e-4) continue;
            const bool pre = s["sends"][k].is_array() && s["sends"][k].size() > 1 && s["sends"][k][1].is_boolean() && s["sends"][k][1].get<bool>();
            parts.push_back("send to " + returnNames[k] + " " + dB(level) + (pre ? " pre" : ""));
        }
    }
    if(!isReturn && number(s, "output") > 0.5) parts.push_back("out to bus " + fixed(number(s, "output"), 0));
    const int role = static_cast<int>(number(s, "fxRole"));
    if(role == 1) parts.push_back("FX track dry strip");
    if(role == 2) parts.push_back("FX track effect strip");
    return parts;
}

// A Mixer Pro (its saved mixerPro block) as text. `trackOfStrip`: the
// timeline track playing each track strip (0-based), when it has one.
inline std::string describe(const ofJson& state, const std::map<int, std::string>& trackOfStrip, const std::string& title = "Mixer Pro") {
    if(!state.is_object()) return "";
    std::ostringstream out;
    const auto& tracks = state.contains("tracks") && state["tracks"].is_array() ? state["tracks"] : ofJson::array();
    const auto& buses = state.contains("buses") && state["buses"].is_array() ? state["buses"] : ofJson::array();
    const auto& returns = state.contains("returns") && state["returns"].is_array() ? state["returns"] : ofJson::array();
    std::vector<std::string> trackNames, returnNames;
    for(const auto& t : tracks) trackNames.push_back(t.value("name", std::string("?")));
    for(const auto& r : returns) returnNames.push_back(r.value("name", std::string("?")));
    out << "MIXER " << title << ": " << tracks.size() << " track strips, " << buses.size() << " buses, " << returns.size()
        << " returns, " << state.value("numChannels", 2) << " channels. Levels are fader gains in dB; only settings that are on are listed.\n";
    for(size_t i = 0; i < tracks.size(); ++i) {
        const auto& s = tracks[i];
        out << "  " << i + 1 << " " << s.value("name", std::string("?"));
        const auto played = trackOfStrip.find(static_cast<int>(i));
        if(played != trackOfStrip.end() && played->second != s.value("name", std::string())) out << " (track " << played->second << ")";
        out << ": ";
        const auto parts = stripParts(s, trackNames, returnNames, false);
        for(size_t p = 0; p < parts.size(); ++p) out << (p ? "; " : "") << parts[p];
        out << "\n";
    }
    for(size_t i = 0; i < buses.size(); ++i) {
        out << "  bus " << i + 1 << " " << buses[i].value("name", std::string("?")) << ": ";
        const auto parts = stripParts(buses[i], trackNames, returnNames, false);
        for(size_t p = 0; p < parts.size(); ++p) out << (p ? "; " : "") << parts[p];
        out << "\n";
    }
    for(size_t i = 0; i < returns.size(); ++i) {
        out << "  return " << i + 1 << " " << returnNames[i] << ": ";
        const auto parts = stripParts(returns[i], trackNames, returnNames, true);
        for(size_t p = 0; p < parts.size(); ++p) out << (p ? "; " : "") << parts[p];
        out << "\n";
    }
    if(state.contains("master") && state["master"].is_object()) {
        const auto& m = state["master"];
        std::vector<std::string> parts;
        if(m.contains("hp") && flag(m["hp"], "on")) parts.push_back("high-pass " + fixed(number(m["hp"], "freq"), 0) + " Hz");
        if(m.contains("eq") && flag(m["eq"], "on")) parts.push_back("EQ on");
        if(m.contains("max") && flag(m["max"], "on"))
            parts.push_back("maximizer drive " + fixed(number(m["max"], "drive"), 1) + " dB, ceiling " + fixed(number(m["max"], "ceiling"), 1) + " dB");
        if(m.contains("lim") && flag(m["lim"], "on")) parts.push_back("limiter ceiling " + fixed(number(m["lim"], "ceiling"), 1) + " dB");
        out << "  master: ";
        if(parts.empty()) out << "plain";
        for(size_t p = 0; p < parts.size(); ++p) out << (p ? "; " : "") << parts[p];
        out << "\n";
    }
    return out.str();
}

}  // namespace scAssistantMixer
