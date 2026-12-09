#!/usr/bin/env python3
"""AbyssBox: the controls and the 21 factory sounds of ABYSS as Box snapshots.

    python3 tools/abyssbox/make_data.py <path to a clone of github.com/Tentacletunes/abyss>

Reads firmware/dsp/abyss_params.h and abyss_presets.h and writes
src/nodes/boxSynths/abyssBox/scAbyssBoxData.h. Knob steps become units with
the formulas of ABYSS's tools/gen_tables.py; its LFO 1, LFO 2, RANDOM and
ENV MOD become LFOs, Env 1 and routes of the shared modulation matrix.
"""
import json, math, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(sys.argv[1]) / 'firmware/dsp'
params_h = (SRC / 'abyss_params.h').read_text()
presets_h = (SRC / 'abyss_presets.h').read_text()

# ---- the source's tables -----------------------------------------------------
consts = {}
for body in re.findall(r'enum\s*\{(.*?)\}', params_h, re.S):
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    k = 0
    for name in [n.strip() for n in body.split(',') if n.strip()]:
        if '=' in name: continue
        consts[name] = k; k += 1
defaults = {}
for name, lo, hi, d in re.findall(r'\[(P_\w+)\]\s*=\s*\{"[^"]*",\s*"[^"]*",\s*(-?\w+),\s*([\w\s\-]+?),\s*(-?\w+),', params_h):
    defaults[name] = consts[d] if d in consts else int(d)
presets = []
for name, body in re.findall(r'\{"([A-Z0-9 ]+)",\s*\{(.*?)END\}\}', presets_h, re.S):
    p = dict(defaults)
    for key, value in re.findall(r'\{(P_\w+),\s*(-?\w+)\}', body):
        p[key] = consts[value] if value in consts else int(value)
    presets.append((name, p))
assert len(presets) == 21, len(presets)

# ---- units ---------------------------------------------------------------------
def env_time(k): return 0.001 * 10000 ** (k / 127)
def lfo_hz(k): return 0.02 * 2000 ** (k / 127)
def tone_hz(t): return 400 * (18000 / 400) ** (t / 100)
def delay_s(k): return 0.020 * (1.4 / 0.020) ** (k / 127)
def cutoff_note(k):          # the filter's real corner (half the figure ABYSS shows), as a note
    return 69 + 12 * math.log2(10 * 900 ** (k / 127) / 440)
CUT_LO, CUT_HI = cutoff_note(0), cutoff_note(127)
CUT_SPAN = CUT_HI - CUT_LO

WAVES = ["Sine", "Triangle", "Saw", "Square"]
def C(name, sc, group, lo, hi, d, mode="float", options=None, help=""):
    c = {"name": name, "sc": sc, "group": group, "min": lo, "max": hi, "def": d, "mode": mode, "description": help}
    if options: c["options"] = options
    return c
controls = [
    C("Osc 1 Tune", "tune1", "Osc 1", -48, 48, 0, help="Oscillator 1, semitones from the note"),
    C("Osc 1 Wave", "wave1", "Osc 1", 0, 3, 2, "switch", WAVES),
    C("Osc 1 Level", "lvl1", "Osc 1", 0, 1, 0.8),
    C("Sub", "sub", "Osc 1", 0, 1, 0, help="A square an octave below oscillator 1"),
    C("Osc 2 Tune", "tune2", "Osc 2", -48, 48, 12, help="Semitones from oscillator 1"),
    C("Osc 2 Wave", "wave2", "Osc 2", 0, 3, 3, "switch", WAVES),
    C("Osc 2 Level", "lvl2", "Osc 2", 0, 1, 0.7),
    C("Detune", "detune", "Osc 2", 0, 100, 6, help="Cents: oscillator 2 up, oscillator 3 down"),
    C("Osc 3 Tune", "tune3", "Osc 3", -48, 48, -12, help="Semitones from oscillator 1"),
    C("Osc 3 Wave", "wave3", "Osc 3", 0, 3, 2, "switch", WAVES),
    C("Osc 3 Level", "lvl3", "Osc 3", 0, 1, 0.7),
    C("Pulse Width", "pw", "Osc 3", 0.05, 0.95, 0.5, help="Of every square"),
    C("Osc Mix", "mix", "Osc 3", 0, 1, 0.5, help="Oscillator 1 + sub .. oscillators 2 + 3"),
    C("FM 2 to 1", "fm", "Cross", 0, 1, 0, help="Oscillator 2 bends oscillator 1 (linear, through zero; 1 = index 2)"),
    C("Cross Mod 1-3", "xmod", "Cross", 0, 1, 0, help="Oscillators 1 and 3 bend each other, a feedback pair"),
    C("Ring 1x2", "ring", "Cross", 0, 1, 0, help="Adds oscillator 1 x oscillator 2"),
    C("Sync", "sync", "Cross", 0, 3, 0, "switch", ["Off", "Osc 2", "Osc 3", "2 + 3"], "Hard sync to oscillator 1"),
    C("Chaos", "chaos", "Cross", 0, 1, 0, help="Each oscillator drifts on its own random walk (up to 12 st) and gets noise FM"),
    C("Noise Level", "noise", "Noise", 0, 1, 0),
    C("Noise Type", "ntype", "Noise", 0, 5, 0, "switch", ["White", "Pink", "Brown", "Digital", "Metal", "Crackle"],
      "Digital / Metal: a shift register clocked at 16 x oscillator 1"),
    C("Cutoff", "cutoff", "Filter", round(CUT_LO, 2), round(CUT_HI, 2), round(cutoff_note(112), 2), help="The filter's corner, as a note (10 Hz .. 8.8 kHz)"),
    C("Resonance", "res", "Filter", 0, 1, 0.15, help="Near 1 the filter self-oscillates and growls (its states saturate)"),
    C("Filter Type", "ftype", "Filter", 0, 2, 0, "switch", ["Low Pass", "Band Pass", "High Pass"]),
    C("Key Track", "key_track", "Filter", 0, 1, 0, help="The cutoff follows the note (around C4). ABYSS has none: 0"),
    C("Glide", "glide", "Voice", 0, 5, 0, help="Seconds: each voice slides from its last note"),
    C("Voice Spread", "voice_spread", "Voice", 0, 100, 0, help="Cents: the voices detuned against each other"),
    C("Poly Gain", "polygain", "Voice", 0.25, 1, 1, help="Each voice's level before the drive. ABYSS: 1 / sqrt(its VOICES)"),
]

NT = 12   # scAbyssBox::Target: Pitch, Osc2, Cutoff, Res, Fm, XMod, Chaos, Noise, Level, Amp, Pan, + NUM
T = {"Pitch": 0, "Osc2": 1, "Cutoff": 2, "Res": 3, "Fm": 4, "XMod": 5, "Chaos": 6, "Noise": 7, "Level": 8, "Amp": 9, "Pan": 10}
NT = len(T)
RANGE = {"Pitch": 48, "Osc2": 48, "Cutoff": CUT_SPAN, "Res": 1, "Fm": 1, "Noise": 1, "Level": 1}
NUM_SOURCES, SRC_ENV = 23, 8
D = ["PITCH", "OSC2", "CUTOFF", "RES", "LEVEL", "FM", "NOISE", "DRIVE", "DTIME", "FDBK", "RMIX"]
# what a full-depth bipolar source swings a destination by, each way (abyss_dsp.c)
SWING = {"PITCH": ("Pitch", 12), "OSC2": ("Osc2", 12), "CUTOFF": ("Cutoff", 64 * CUT_SPAN / 127), "RES": ("Res", 0.5),
         "FM": ("Fm", 1.0), "NOISE": ("Noise", 1.0)}

def snapshot(name, p):
    v = {
        "Osc 1 Tune": p["P_OSC1"], "Osc 1 Wave": p["P_WAVE1"], "Osc 1 Level": p["P_LVL1"] / 100, "Sub": p["P_SUB"] / 100,
        "Osc 2 Tune": p["P_OSC2"], "Osc 2 Wave": p["P_WAVE2"], "Osc 2 Level": p["P_LVL2"] / 100,
        "Detune": (p["P_DETUNE"] * 64 // 100) / 64 * 100,     # (the source's pitch grid: 1/64 semitone)
        "Osc 3 Tune": p["P_OSC3"], "Osc 3 Wave": p["P_WAVE3"], "Osc 3 Level": p["P_LVL3"] / 100,
        "Pulse Width": p["P_PW"] / 100, "Osc Mix": p["P_MIX"] / 100,
        "FM 2 to 1": p["P_FM"] / 100, "Cross Mod 1-3": p["P_XMOD"] / 100, "Ring 1x2": p["P_RING"] / 100,
        "Sync": p["P_SYNC"], "Chaos": p["P_CHAOS"] / 100,
        "Noise Level": p["P_NOISE"] / 100, "Noise Type": p["P_NTYPE"],
        "Cutoff": cutoff_note(p["P_CUTOFF"]), "Resonance": p["P_RES"] / 100, "Filter Type": p["P_FTYPE"], "Key Track": 0,
        "Glide": 6.91 * 0.000725 * (1 + p["P_GLIDE"] ** 2 / 16) if p["P_GLIDE"] else 0,
        "Voice Spread": p["P_VSPREAD"], "Poly Gain": 1 / math.sqrt(p["P_VOICES"]),
    }
    x = {}
    # ---- the envelope: linear attack, exponential decay / release (-60 dB at the time) ----
    x.update({"Env1_Attack": env_time(p["P_ATK"]), "Env1_Decay": env_time(p["P_DEC"]), "Env1_Sustain": p["P_SUS"] / 100,
              "Env1_Release": env_time(p["P_REL"]), "Env1_Attack_Curve": 0.0, "Env1_Decay_Curve": -6.9,
              "Env1_Release_Curve": -6.9, "Env1_Vel": p["P_VELS"] / 100})
    matrix = [0.0] * (NUM_SOURCES * NT)
    bipolar, extra = [], []
    def cell(s, t): return s * NT + T[t]
    matrix[cell(SRC_ENV, "Amp")] = 1.0
    if p["P_ENVF"]: matrix[cell(SRC_ENV, "Cutoff")] += p["P_ENVF"] / 100 * (CUT_SPAN / RANGE["Cutoff"])
    if p["P_EAMT"]:
        dest = D[p["P_EDEST"]]
        if dest in SWING:
            t, swing = SWING[dest]
            matrix[cell(SRC_ENV, t)] += p["P_EAMT"] / 100 * swing / RANGE[t]
    # ---- LFO 1, LFO 2, RANDOM ----
    lfos = 0
    for rate, depth, wave, dest, smooth in [("P_L1RATE", "P_L1DEPTH", "P_L1WAVE", "P_L1DEST", None),
                                            ("P_L2RATE", "P_L2DEPTH", "P_L2WAVE", "P_L2DEST", None),
                                            ("P_RRATE", "P_RDEPTH", None, "P_RDEST", "P_RSMOOTH")]:
        d = p[depth] / 100
        if d <= 0: continue
        L = f"LFO{lfos + 1}_"
        w = 4 if wave is None else p[wave]              # 0 sine, 1 triangle, 2 square, 3 saw (falling), 4 random
        x.update({L + "Sync": False, L + "Hz": [lfo_hz(p[rate])], L + "Spread": 0.0, L + "Phase": 0.0,
                  L + "Model": 3 if w == 4 else 1, L + "Random_Type": 1 if w == 4 else 0, L + "Random_Same": True,
                  L + "Round": [[0.5, 0.0, 1.0, 0.0, 0.5][w]], L + "Skew": [1.0 if w == 3 else 0.0], L + "Width": [0.5],
                  L + "Random_Smooth": 0.0})
        if smooth and p[smooth]:                        # a one-pole per 0.725 ms block, shift 1 + smooth / 12
            x[L + "Random_Smooth"] = 0.000725 / -math.log(1 - 2.0 ** -(1 + p[smooth] // 12))
        dest = D[p[dest]]
        if dest in SWING:
            t, swing = SWING[dest]
            matrix[cell(lfos, t)] = max(-1.0, min(1.0, d * swing / RANGE[t]))   # (a bipolar route swings amount x range each way)
            bipolar.append(cell(lfos, t))
        elif dest == "LEVEL":                           # 1 down to 1 - depth: unipolar, downwards
            matrix[cell(lfos, "Level")] = -d
        elif dest == "DRIVE":                           # +-50 % of the knob: a parameter route
            extra.append({"key": "Drive", "base": p["P_DRIVE"] / 100, "amounts": {str(lfos): d}, "pol": 1, "bipolar": [lfos]})
        lfos += 1
    x["abyssModMatrix"] = matrix
    x["abyssModLfos"] = lfos; x["abyssModEnvs"] = 1; x["abyssModExts"] = 0
    x["abyssModParams"] = extra + [{"key": "@routes", "pol": 1, "bipolar": bipolar}, {"key": "@span"}]
    x["abyssModRandomShared"] = False
    # ---- effects ----
    wet, rmix = p["P_WET"], p["P_RMIX"]
    x.update({
        "Drive_On": True, "Drive_Type": p["P_DTYPE"], "Drive": p["P_DRIVE"] / 100, "Drive_Tone": tone_hz(p["P_DTONE"]),
        "Drive_Mix": p["P_DMIX"] / 100,
        "Delays_On": wet > 0, "Delays_Mix": wet / 100, "Delay_Routing": p["P_DMODE"], "Delay_Cross_Feedback": p["P_XFB"] / 100,
        "Delay_Tone": tone_hz(p["P_DLTONE"]),
        "Delay_1_Time": delay_s(p["P_T1"]), "Delay_1_Feedback": p["P_FB1"] / 100, "Delay_1_Wobble": p["P_MOD1"] / 100,
        "Delay_1_Pan": p["P_PAN1"] / 100,
        "Delay_2_Time": delay_s(p["P_T2"]), "Delay_2_Feedback": p["P_FB2"] / 100, "Delay_2_Wobble": p["P_MOD2"] / 100,
        "Delay_2_Pan": p["P_PAN2"] / 100,
        "Reverb_On": rmix > 0 or p["P_RSIZE"] >= 100, "Reverb_Mix": rmix / 100, "Reverb_Size": p["P_RSIZE"] / 100,
        "Reverb_Tone": p["P_RTONE"] / 100, "Reverb_Mod": p["P_RMOD"] / 100, "Reverb_Shimmer": p["P_RSHIM"] / 100,
        "EQ_On": False,
    })
    title = name.title().replace("Fm ", "FM ").replace("Osc", "Osc").replace("Int", "Int")
    return {"name": title, "abyss_voices": p["P_VOICES"], "values": v, "extras": x}

factory = [snapshot(n, p) for n, p in presets]
out = ROOT / 'src/nodes/boxSynths/abyssBox/scAbyssBoxData.h'
def raw(o): return 'R"ABYSS(' + json.dumps(o, separators=(',', ':')) + ')ABYSS"'
out.write_text(f'''// Generated by tools/abyssbox/make_data.py from ABYSS's abyss_params.h and
// abyss_presets.h (https://github.com/Tentacletunes/abyss, GPL-3.0-only): the
// factory sounds are that project's, converted. SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace abyssBoxData {{
inline constexpr float cutoffLow = {CUT_LO:.4f}f, cutoffHigh = {CUT_HI:.4f}f;
inline constexpr const char* controls = {raw(controls)};
inline constexpr const char* factory = {raw(factory)};
}}
''')
print(f"{out}: {len(controls)} controls, {len(factory)} sounds")
for f in factory: print(f"  {f['name']:18s} voices {f['abyss_voices']} lfos {f['extras']['abyssModLfos']}")
