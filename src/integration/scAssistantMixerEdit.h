//
//  scAssistantMixerEdit.h
//  ofxOceanodeSuperCollider
//
//  The composition assistant's mixer edits: one strip of a Mixer Pro changed
//  by named settings in musical units (level in dB, sends by return name,
//  ducking by track name, Adapt by its mode's name). A pure function of the
//  mixerPro block (scMixerPro::presetSave): the block is edited, then the
//  provider applies it to the live mixer through its state path, which clamps
//  every value to its parameter's range (scTimelineAssistant.h). Validated
//  whole: an unknown setting or a value out of range changes nothing.
//  Tested by tools/assistant/mixer_state_test.py. Header only.
//

#pragma once

#include "scAssistantMixer.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace scAssistantMixer {

inline std::string lower(std::string text) {
    for(auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
inline bool numberOf(const std::string& text, double& value) {
    std::string t = lower(text);
    for(const char* unit : {"db", "hz", "ms", "%", "s"})
        if(t.size() > std::strlen(unit) && t.compare(t.size() - std::strlen(unit), std::strlen(unit), unit) == 0) { t.erase(t.size() - std::strlen(unit)); break; }
    while(!t.empty() && t.back() == ' ') t.pop_back();
    if(t.empty()) return false;
    char* end = nullptr;
    value = std::strtod(t.c_str(), &end);
    return end != nullptr && *end == '\0' && std::isfinite(value);
}
inline bool isOff(const std::string& text) { const auto t = lower(text); return t == "off" || t == "no" || t == "false" || t == "none" || t == "0"; }
inline bool isOn(const std::string& text) { const auto t = lower(text); return t == "on" || t == "yes" || t == "true" || t == "1"; }
inline double gainOf(double db) { return std::pow(10.0, db / 20.0); }

// The strip `query` names: a track strip by name or number, "return <name or n>",
// "bus <name or n>". Sets `list` ("tracks" / "buses" / "returns") and `index`.
inline bool findStrip(const ofJson& state, const std::string& query, std::string& list, size_t& index, std::string& error) {
    std::string q = lower(query);
    list = "tracks";
    for(const auto& [prefix, key] : {std::pair<const char*, const char*>{"return ", "returns"}, {"bus ", "buses"}, {"track ", "tracks"}, {"strip ", "tracks"}})
        if(q.rfind(prefix, 0) == 0) { list = key; q.erase(0, std::strlen(prefix)); break; }
    auto search = [&](const char* key) {
        if(!state.contains(key) || !state[key].is_array()) return false;
        const auto& strips = state[key];
        for(size_t i = 0; i < strips.size(); ++i) if(lower(strips[i].value("name", std::string())) == q) { list = key; index = i; return true; }
        return false;
    };
    if(search(list.c_str())) return true;
    double n = 0.0;
    if(numberOf(q, n) && n >= 1 && state.contains(list) && n <= state[list].size()) { index = static_cast<size_t>(n) - 1; return true; }
    // A return or a bus named without its prefix.
    if(search("returns") || search("buses")) return true;
    error = "No strip \"" + query + "\". Strips:";
    for(const char* key : {"tracks", "buses", "returns"})
        if(state.contains(key) && state[key].is_array())
            for(size_t i = 0; i < state[key].size(); ++i)
                error += std::string(" ") + (std::string(key) == "returns" ? "return " : std::string(key) == "buses" ? "bus " : "") +
                         state[key][i].value("name", std::string("?")) + ";";
    return false;
}

// Edits `state` (a mixerPro block) in place; `result` says what changed, one
// line a setting. False with `error` (state untouched) when anything is wrong.
inline bool edit(ofJson& state, const std::string& stripQuery, const std::vector<std::pair<std::string, std::string>>& settings,
                 std::string& result, std::string& error) {
    std::string list;
    size_t index = 0;
    if(!findStrip(state, stripQuery, list, index, error)) return false;
    ofJson strip = state[list][index];
    const bool isReturn = list == "returns";
    std::vector<std::string> trackNames, returnNames;
    if(state.contains("tracks")) for(const auto& t : state["tracks"]) trackNames.push_back(t.value("name", std::string()));
    if(state.contains("returns")) for(const auto& r : state["returns"]) returnNames.push_back(r.value("name", std::string()));
    std::ostringstream out;
    auto bad = [&](const std::string& why) { error = why + " Nothing was changed."; return false; };
    // A number in [low, high] into block[key].
    auto number = [&](ofJson& block, const char* key, const std::string& name, const std::string& text, double low, double high, const char* unit) {
        double value = 0.0;
        if(!numberOf(text, value) || value < low - 1e-9 || value > high + 1e-9) {
            error = name + " takes " + fixed(low, 2) + " .. " + fixed(high, 2) + (unit[0] ? std::string(" ") + unit : std::string()) + ", not \"" + text + "\". Nothing was changed.";
            return false;
        }
        const double before = block.contains(key) && block[key].is_number() ? block[key].get<double>() : 0.0;
        block[key] = value;
        out << "  " << name << ": " << fixed(before, 2) << " -> " << fixed(value, 2) << (unit[0] ? std::string(" ") + unit : std::string()) << "\n";
        return true;
    };
    auto toggle = [&](ofJson& block, const char* key, const std::string& name, const std::string& text) {
        if(!isOn(text) && !isOff(text)) { error = name + " is on or off, not \"" + text + "\". Nothing was changed."; return false; }
        block[key] = isOn(text);
        out << "  " << name << ": " << (isOn(text) ? "on" : "off") << "\n";
        return true;
    };
    auto ensureArray = [&](const char* key, size_t size, std::initializer_list<double> defaults) {
        if(!strip.contains(key) || !strip[key].is_array() || strip[key].size() < size) {
            strip[key] = ofJson::array();
            for(double d : defaults) strip[key].push_back(d);
        }
    };
    for(const auto& [rawKey, value] : settings) {
        std::string key = lower(rawKey);
        for(auto& c : key) if(c == ' ' || c == '-') c = '_';
        if(key == "level") {
            const double before = strip.value("level", 1.0);
            double db = 0.0;
            if(lower(value) == "-inf" || lower(value) == "-inf db") db = -200.0;
            else if(!numberOf(value, db) || db > 12.0 + 1e-9) return bad("level is in dB, up to +12 (\"-3\", \"+2.5 dB\", \"-inf\"), not \"" + value + "\".");
            strip["level"] = db <= -120.0 ? 0.0 : gainOf(db);
            out << "  level: " << dB(before) << " -> " << dB(strip["level"].get<double>()) << "\n";
        } else if(key == "pan") { if(!number(strip, "balance", "pan", value, -1, 1, "")) return false; }
        else if(key == "mute") { if(!toggle(strip, "mute", "mute", value)) return false; }
        else if(key == "solo") { if(!toggle(strip, "solo", "solo", value)) return false; }
        else if(key.rfind("send_", 0) == 0 || key.rfind("send", 0) == 0) {
            if(isReturn) return bad("A return has no sends.");
            std::string to = key.substr(key.rfind("send_", 0) == 0 ? 5 : 4);
            if(to.rfind("to_", 0) == 0) to.erase(0, 3);
            int which = -1;
            for(size_t k = 0; k < returnNames.size(); ++k) {
                std::string name = lower(returnNames[k]);
                for(auto& c : name) if(c == ' ' || c == '-') c = '_';
                if(name == to || to == std::to_string(k + 1)) which = static_cast<int>(k);
            }
            if(which < 0) {
                std::string names;
                for(const auto& r : returnNames) names += " " + r + ";";
                return bad("No return \"" + to + "\" to send to. Returns:" + names);
            }
            if(!strip.contains("sends") || !strip["sends"].is_array()) strip["sends"] = ofJson::array();
            while(static_cast<int>(strip["sends"].size()) <= which) strip["sends"].push_back({0.0, false});
            const double before = at(strip["sends"][static_cast<size_t>(which)], 0);
            double db = 0.0, gain = 0.0;
            if(isOff(value) || lower(value) == "-inf") gain = 0.0;
            else if(numberOf(value, db) && db <= 1e-9) gain = db <= -120.0 ? 0.0 : gainOf(db);
            else return bad("A send is in dB, 0 or below (\"-12\"), or off; not \"" + value + "\".");
            strip["sends"][static_cast<size_t>(which)][0] = gain;
            out << "  send to " << returnNames[static_cast<size_t>(which)] << ": " << (before <= 1e-4 ? std::string("off") : dB(before)) << " -> "
                << (gain <= 1e-4 ? std::string("off") : dB(gain)) << "\n";
        } else if(key == "duck_by" || key == "sidechain" || key == "ducked_by") {
            ensureArray("sidechain", 6, {0, 1.0, 10.0, 200.0, -18.0, 0});
            // One track, or several with commas (the strip ducks to the loudest; 4 at most)
            std::vector<int> sources;
            if(!isOff(value)) {
                std::string rest = value;
                bool whole = false;   // (a track whose name has a comma)
                for(const auto& name : trackNames) if(lower(name) == lower(value)) whole = true;
                while(true) {
                    const size_t comma = whole ? std::string::npos : rest.find(',');
                    std::string name = rest.substr(0, comma);
                    while(!name.empty() && name.front() == ' ') name.erase(0, 1);
                    while(!name.empty() && name.back() == ' ') name.pop_back();
                    int source = 0;
                    for(size_t k = 0; k < trackNames.size(); ++k) if(lower(trackNames[k]) == lower(name)) source = static_cast<int>(k) + 1;
                    if(source == 0) return bad("No track strip \"" + name + "\" to duck by (or \"off\").");
                    if(list == "tracks" && source == static_cast<int>(index) + 1) return bad("A strip cannot duck by itself.");
                    if(std::find(sources.begin(), sources.end(), source) == sources.end()) sources.push_back(source);
                    if(comma == std::string::npos) break;
                    rest.erase(0, comma + 1);
                }
                if(sources.size() > 4) return bad("A strip ducks by 4 tracks at most.");
            }
            strip["sidechain"][0] = sources.empty() ? 0 : sources[0];
            strip["sidechainMore"] = ofJson::array();
            out << "  ducked by: ";
            if(sources.empty()) out << "off";
            for(size_t k = 0; k < sources.size(); ++k) {
                if(k > 0) strip["sidechainMore"].push_back(sources[k]);
                out << (k ? " + " : "") << trackNames[static_cast<size_t>(sources[k] - 1)];
            }
            out << "\n";
        } else if(key == "duck_strength" || key == "duck_attack" || key == "duck_release" || key == "duck_threshold") {
            ensureArray("sidechain", 6, {0, 1.0, 10.0, 200.0, -18.0, 0});
            const int slot = key == "duck_strength" ? 1 : key == "duck_attack" ? 2 : key == "duck_release" ? 3 : 4;
            const double low = slot == 1 ? 0 : slot == 2 ? 0.1 : slot == 3 ? 5 : -60, high = slot == 1 ? 1 : slot == 2 ? 200 : slot == 3 ? 2000 : 0;
            double v = 0.0;
            if(!numberOf(value, v) || v < low || v > high) return bad(key + " takes " + fixed(low, 1) + " .. " + fixed(high, 1) + ", not \"" + value + "\".");
            out << "  " << key << ": " << fixed(at(strip["sidechain"], static_cast<size_t>(slot)), 2) << " -> " << fixed(v, 2) << "\n";
            strip["sidechain"][static_cast<size_t>(slot)] = v;
        } else if(key == "adapt") {
            static const char* modes[] = {"direct", "wrap", "blocks", "stretch"};
            int mode = -1;
            for(int m = 0; m < 4; ++m) if(lower(value) == modes[m]) mode = m;
            if(mode < 0) return bad("adapt is Direct, Wrap, Blocks or Stretch, not \"" + value + "\".");
            ensureArray("adapt", 3, {0, 0, 0});
            strip["adapt"][0] = mode;
            out << "  adapt: " << modes[mode] << "\n";
        } else if(key == "highpass" || key == "high_pass" || key == "hp") {
            if(isOff(value)) { strip["hp"]["on"] = false; out << "  high-pass: off\n"; }
            else { if(!number(strip["hp"], "freq", "high-pass", value, 10, 2000, "Hz")) return false; strip["hp"]["on"] = true; }
        } else if(key == "hp_slope" || key == "highpass_slope") {
            double v = 0.0;
            if(!numberOf(value, v) || (v != 12 && v != 24)) return bad("The high-pass slope is 12 or 24 dB/oct.");
            strip["hp"]["24dB"] = v == 24;
            out << "  high-pass slope: " << fixed(v, 0) << " dB/oct\n";
        }
        else if(key == "comp" || key == "compressor") { if(!toggle(strip["comp"], "on", "compressor", value)) return false; }
        else if(key == "comp_threshold") { if(!number(strip["comp"], "threshold", key, value, -60, 0, "dB")) return false; }
        else if(key == "comp_ratio") { if(!number(strip["comp"], "ratio", key, value, 1, 20, ":1")) return false; }
        else if(key == "comp_attack") { if(!number(strip["comp"], "attack", key, value, 0.1, 200, "ms")) return false; }
        else if(key == "comp_release") { if(!number(strip["comp"], "release", key, value, 5, 2000, "ms")) return false; }
        else if(key == "comp_makeup") { if(!number(strip["comp"], "makeup", key, value, -12, 24, "dB")) return false; }
        else if(key == "comp_mix") { if(!number(strip["comp"], "mix", key, value, 0, 1, "")) return false; }
        else if(key == "sat" || key == "saturation") { if(!toggle(strip["sat"], "on", "saturation", value)) return false; }
        else if(key == "sat_drive") { if(!number(strip["sat"], "drive", key, value, 0, 36, "dB")) return false; }
        else if(key == "sat_mix") { if(!number(strip["sat"], "mix", key, value, 0, 1, "")) return false; }
        else if(key == "echo") { if(!toggle(strip["echo"], "on", "echo", value)) return false; }
        else if(key == "echo_beats") { if(!number(strip["echo"], "delayBeats", key, value, 1.0 / 32.0, 8, "beats")) return false; strip["echo"]["beats"] = true; }
        else if(key == "echo_feedback") { if(!number(strip["echo"], "feed", key, value, 0, 0.95, "")) return false; }
        else if(key == "echo_mix") { if(!number(strip["echo"], "mix", key, value, 0, 1, "")) return false; }
        else if(key == "reverb") { if(!toggle(strip["rvb"], "on", "reverb", value)) return false; }
        else if(key == "reverb_decay") { if(!number(strip["rvb"], "decay", key, value, 0.1, 30, "s")) return false; }
        else if(key == "reverb_size") { if(!number(strip["rvb"], "size", key, value, 1, 100, "")) return false; }
        else if(key == "reverb_predelay") { if(!number(strip["rvb"], "predelay", key, value, 0, 250, "ms")) return false; }
        else if(key == "reverb_mix") { if(!number(strip["rvb"], "mix", key, value, 0, 1, "")) return false; }
        else if(key == "width") { if(!number(strip["wide"], "width", key, value, 0, 2, "")) return false; strip["wide"]["on"] = true; }
        else if(key == "mono_below") {
            if(isOff(value)) { strip["wide"]["bassMono"] = false; out << "  mono lows: off\n"; }
            else { if(!number(strip["wide"], "bassFreq", "mono below", value, 40, 400, "Hz")) return false; strip["wide"]["bassMono"] = true; strip["wide"]["on"] = true; }
        }
        else return bad("Unknown setting \"" + rawKey + "\". Settings: level (dB), pan, mute, solo, send <return> (dB or off), duck_by (track, several with commas, or off), "
                        "duck_strength, duck_threshold, duck_attack, duck_release, adapt, highpass (Hz or off), hp_slope, comp (on/off), comp_threshold, "
                        "comp_ratio, comp_attack, comp_release, comp_makeup, comp_mix, sat (on/off), sat_drive, sat_mix, echo (on/off), echo_beats, "
                        "echo_feedback, echo_mix, reverb (on/off), reverb_decay, reverb_size, reverb_predelay, reverb_mix, width, mono_below (Hz or off).");
    }
    if(settings.empty()) return bad("No settings given.");
    state[list][index] = strip;
    result = std::string(isReturn ? "Return " : list == "buses" ? "Bus " : "Strip ") + strip.value("name", std::string("?")) + ":\n" + out.str();
    // What the strip is now, as get_node("mixer") prints it.
    const auto parts = stripParts(strip, trackNames, returnNames, isReturn);
    result += "  now: ";
    for(size_t p = 0; p < parts.size(); ++p) result += (p ? "; " : "") + parts[p];
    result += "\n";
    return true;
}

}  // namespace scAssistantMixer
