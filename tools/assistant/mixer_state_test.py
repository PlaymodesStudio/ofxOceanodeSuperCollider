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
    print(f'Mixer and Box state passed: mixer {len(text)}, AnalogBox {len(analog)}, SampleBox {len(kit)} characters.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
