#!/usr/bin/env python3
"""Mixer Pro as the composition assistant reads it (src/integration/scAssistantMixer.h).

Compiles the pure summarizer against the Mixer Pro of OceanAudio's future-garage
demo, preset 68 (Presets/DEBUG/68--FUTURE_GARAGE_revfix/Macro_1/SC_Mixer_Pro_1.json),
and checks: strips by name with levels in dB, sidechain by track name, Adapt
Wrap, compressor, stereo/mono lows, sends to the returns by name, the
returns' inserts, the master; and that it stays compact (MIXER_CHAR_BUDGET).
Skipped (exit 0, "SKIP") when the preset is not there; OCEANODE_ASSISTANT_PRESET
names another folder. Takes a few seconds (no openFrameworks needed).
"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ADDON = Path(__file__).resolve().parents[2]
OF = ADDON.parents[1]
PRESET = Path(os.environ.get('OCEANODE_ASSISTANT_PRESET',
                             OF / 'apps/Playmodes/OceanAudio/bin/data/Presets/DEBUG/68--FUTURE_GARAGE_revfix'))
# ~1.4k tokens at the 1.77 characters a token measured on preset 68 (with the timeline's 6500, near the 5k gate).
MIXER_CHAR_BUDGET = 2500

CASES = r'''
#include "scAssistantMixer.h"
#include "scAssistantNode.h"
#include "scAssistantMixerEdit.h"
#include <fstream>
#include <iostream>
int main(int argc, char** argv) {
    if(argc > 2) {   // a Box: its sound as get_node adds it
        std::ifstream file(argv[2]);
        const std::vector<std::string> targets = {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise", "Cutoff", "Reso",
            "Drive", "Filter Fb", "Amp", "Pan", "Cutoff 2", "Reso 2", "Cutoff 3", "Reso 3", "Cutoff 4", "Reso 4"};
        std::cout << scAssistantNode::describe(ofJson::parse(file), "", std::string(argv[1]) == "analog" ? targets : std::vector<std::string>{});
        return 0;
    }
    std::ifstream file(argv[1]);
    ofJson saved = ofJson::parse(file);
    {   // The assistant's mixer edits (scAssistantMixerEdit.h): printed after "EDITS".
        using Settings = std::vector<std::pair<std::string, std::string>>;
        ofJson state = saved["mixerPro"];
        const ofJson before = state;
        std::string result, error;
        int failures = 0;
        auto ok = [&](const std::string& strip, const Settings& settings) {
            if(!scAssistantMixer::edit(state, strip, settings, result, error)) { std::cerr << "FAIL: refused: " << error << "\n"; ++failures; return std::string(); }
            return result;
        };
        auto refused = [&](const std::string& strip, const Settings& settings) {
            const ofJson held = state;
            if(scAssistantMixer::edit(state, strip, settings, result, error)) { std::cerr << "FAIL: accepted: " << strip << "\n"; ++failures; }
            if(state != held) { std::cerr << "FAIL: a refusal changed the state\n"; ++failures; }
            return error;
        };
        auto expect = [&](bool condition, const std::string& what) { if(!condition) { std::cerr << "FAIL: " << what << "\n"; ++failures; } };
        auto text = ok("Long Bass", {{"level", "-6 dB"}, {"duck_by", "Kick"}, {"duck_strength", "0.7"}, {"highpass", "150 Hz"}, {"send Space", "off"}, {"send echo", "-18"}});
        expect(text.find("level: -4.4 dB -> -6 dB") != std::string::npos && text.find("ducked by: Kick") != std::string::npos &&
               text.find("send to Space: -26 dB -> off") != std::string::npos && text.find("send to Echo: off -> -18 dB") != std::string::npos &&
               text.find("now: -6 dB; adapt Wrap; ducked by Kick (strength 0.7") != std::string::npos, "Long Bass edited: " + text);
        expect(std::abs(state["tracks"][4]["level"].get<double>() - 0.501187) < 1e-4 && state["tracks"][4]["sidechain"][0] == 1 &&
               state["tracks"][4]["hp"]["on"] == true && state["tracks"][3] == before["tracks"][3], "The block holds it; other strips untouched");
        text = ok("return Space", {{"reverb", "on"}, {"reverb_decay", "3.5"}, {"reverb_mix", "1"}});
        expect(state["returns"][0]["rvb"]["on"] == true && text.find("Return Space") != std::string::npos, "A return's reverb switched on");
        text = ok("3", {{"adapt", "Wrap"}, {"mono_below", "120"}, {"comp", "off"}, {"mute", "on"}});
        expect(state["tracks"][2]["adapt"][0] == 1 && state["tracks"][2]["comp"]["on"] == false && state["tracks"][2]["mute"] == true, "By number: adapt, comp, mute");
        expect(refused("Long Bass", {{"level", "+30"}}).find("up to +12") != std::string::npos, "Level over the fader's range refused");
        expect(refused("Long Bass", {{"level", "-3"}, {"sparkle", "11"}}).find("Unknown setting") != std::string::npos, "An unknown setting refuses the whole call");
        expect(refused("Nope", {{"level", "-3"}}).find("return Space") != std::string::npos, "An unknown strip lists the strips");
        expect(refused("Kick", {{"duck_by", "Kick"}}).find("itself") != std::string::npos, "No ducking by itself");
        {   // several sources: the first in "sidechain", the others in "sidechainMore"
            const std::string second = state["tracks"][1].value("name", std::string());
            text = ok("Long Bass", {{"duck_by", "Kick, " + second}});
            expect(text.find("ducked by: Kick + " + second) != std::string::npos && text.find("ducked by Kick + " + second + " (strength") != std::string::npos &&
                   state["tracks"][4]["sidechain"][0] == 1 && state["tracks"][4]["sidechainMore"] == ofJson::array({2}), "Two duck sources: " + text);
            expect(refused("Long Bass", {{"duck_by", "Kick, Long Bass"}}).find("itself") != std::string::npos, "No ducking by itself in a list");
            text = ok("Long Bass", {{"duck_by", "Kick"}});
            expect(state["tracks"][4]["sidechainMore"].empty() && text.find("ducked by Kick (strength") != std::string::npos, "Back to one source");
        }
        expect(refused("Bass", {{"send Hall", "-6"}}).find("Returns: Space; Echo;") != std::string::npos, "An unknown return lists the returns");
        expect(refused("Bass", {{"comp_ratio", "50"}}).find("1 .. 20") != std::string::npos, "A ratio out of range says the range");
        if(failures) return 1;
        std::cerr << "mixer edits ok\n";
    }
    std::map<int, std::string> names{{0, "Kick"}, {2, "Bass"}};
    std::cout << scAssistantMixer::describe(saved["mixerPro"], names);
    // Units.
    bool ok = scAssistantMixer::dB(1.0) == "0 dB" && scAssistantMixer::dB(2.0) == "+6 dB" &&
              scAssistantMixer::dB(0.5) == "-6 dB" && scAssistantMixer::dB(0.0) == "-inf dB";
    if(!ok) { std::cerr << "FAIL: dB\n"; return 1; }
    return 0;
}
'''


def main():
    mixer = PRESET / 'Macro_1/SC_Mixer_Pro_1.json'
    if not mixer.exists():
        print(f'SKIP: {mixer} is not here (set OCEANODE_ASSISTANT_PRESET)')
        return 0
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        (folder / 'ofJson.h').write_text('#pragma once\n#include <nlohmann/json.hpp>\nusing ofJson = nlohmann::json;\n')
        (folder / 'main.cpp').write_text(CASES)
        exe = folder / 'mixer'
        subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++17', '-O0', '-w', '-I' + str(folder),
                        '-I' + str(ADDON / 'src/integration'), '-I' + str(OF / 'libs/json/include'),
                        str(folder / 'main.cpp'), '-o', str(exe)], check=True)
        text = subprocess.run([str(exe), str(mixer)], check=True, capture_output=True, text=True).stdout
        analog = subprocess.run([str(exe), 'analog', str(PRESET / 'Macro_1/Macro_1/SC_analogBox_1.json')],
                                check=True, capture_output=True, text=True).stdout
        kit = subprocess.run([str(exe), 'kit', str(PRESET / 'Macro_1/SC_SampleBox_2.json')],
                             check=True, capture_output=True, text=True).stdout
    print(text)
    failures = 0
    def check(condition, message):
        nonlocal failures
        if not condition:
            print('FAIL:', message, file=sys.stderr)
            failures += 1
    check(len(text) <= MIXER_CHAR_BUDGET, f'compact: {len(text)} > {MIXER_CHAR_BUDGET}')
    check('MIXER Mixer Pro: 10 track strips, 0 buses, 2 returns, 2 channels' in text, 'header')
    check('  1 Kick: +2.6 dB' in text, 'Kick strip, level in dB')
    check('  3 Bass: +11.1 dB' in text, 'Bass strip (3.6 gain)')
    check('ducked by Kick (strength' in text, 'sidechain named by track')
    check('adapt Wrap' in text, 'a mono source on Adapt Wrap')
    check('comp 4:1' in text, 'the Bass compressor')
    check('mono below' in text, 'mono lows')
    check('send to Space' in text or 'send to Echo' in text, 'sends by return name')
    check('return 1 ' in text and 'return 2 Echo' in text, 'returns')
    check('master: high-pass 25 Hz; limiter ceiling -0.3 dB' in text, 'master')
    # get_node's Box summaries (scAssistantNode.h): the Bass AnalogBox and the Drums kit.
    print(analog)
    check('2 oscillator(s), 1 filter(s)' in analog and 'Osc2:' in analog and 'Osc3:' not in analog, 'AnalogBox: used oscillators only')
    check('Env2 -> Cutoff 0.29 [cell 178]' in analog, 'AnalogBox: matrix routes by name and cell (source x 19 + target)')
    check('Chorus:' not in analog and 'LFO1:' not in analog, 'AnalogBox: switched-off effects and unread LFOs left out')
    check(len(analog) <= 2500, f'AnalogBox compact: {len(analog)}')
    check('pad 1 "Snare"' in kit and 'Level:' in kit and 'Comp:' not in kit, 'SampleBox: pads, what is on')
    check(len(kit) <= 8000, f'SampleBox compact: {len(kit)}')
    if failures:
        print(f'{failures} failure(s)', file=sys.stderr)
        return 1
    print(f'Mixer edits passed. Mixer and Box state passed: mixer {len(text)}, AnalogBox {len(analog)}, SampleBox {len(kit)} characters.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
