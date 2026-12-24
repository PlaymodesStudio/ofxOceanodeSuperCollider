#!/usr/bin/env python3
"""Writes the library macro Macros/AUDIO/SYNTH/MOOGBASS: the sandglassdust MONARK track (an AnalogBox fitted to NI Monark by
render, ../abfit.py) as a reusable instrument. The song preset keeps its own local copy of the track macro; this is a copy in
the global library only.
    python3 make_moogbass.py [--preset <preset folder>] [--force]
Ports: Pitch, Gate (vectors: the note's pitch and gate level; a timeline note track or cables), Master (the AnalogBox's master).
Output: stereo, at Monark's own output level (the fit's +7.42 dB on top of the AnalogBox at Master 0.8)."""
import json, os, shutil, sys
DATA = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')
SRC = os.path.join(DATA, 'Presets', 'GENERATIVE_MUSIC', '206--SANDGLASSDUST_ALLNATIVE', 'Macro_1', 'Macro_8')
OUT = os.path.join(DATA, 'Macros', 'AUDIO', 'SYNTH', 'MOOGBASS')
HERE = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[1:]
if '--preset' in args: SRC = os.path.join(args[args.index('--preset') + 1], 'Macro_1', 'Macro_8')
if os.path.exists(OUT) and '--force' not in args: raise SystemExit('%s exists: --force to rewrite it' % OUT)
gain_db = json.load(open(os.path.join(HERE, '..', 'abfit.json')))['gain']
box = json.load(open(os.path.join(SRC, 'SC_analogBox_1.json')))
box.update({"Gate": [0.0], "Pitch": [36.0], "Mute_When_Stopped": "0", "Show": "0"})
vf = lambda name, v, lo, hi: {"Exclude_From_Snapshots": "0", "Name": name, "Value": [float(v)], "Min": [float(lo)], "Max": [float(hi)], "expanded": True}
files = {
    'Router_v_f_1.json': vf('Pitch', 36, 0, 127),
    'Router_v_f_2.json': vf('Gate', 0, 0, 1),
    'Router_f_1.json': {"Exclude_From_Snapshots": "0", "Max": "1", "Min": "0", "Name": "Master", "Value": "0.8", "expanded": True},
    'SC_analogBox_1.json': box,
    'SC_LinearGain*_1.json': {"N_Chan": "2", "Gain": [round(10 ** (gain_db / 20), 6)], "expanded": True},
    'Router_ScBus_1.json': {"Exclude_From_Snapshots": "0", "Name": "Out", "expanded": True},
    'connections.json': {
        "Router_v_f_1": {"Value": {"SC_analogBox_1": {"Pitch": None}}},
        "Router_v_f_2": {"Value": {"SC_analogBox_1": {"Gate": None}}},
        "Router_f_1": {"Value": {"SC_analogBox_1": {"Master": None}}},
        "SC_analogBox_1": {"Out": {"SC_LinearGain*_1": {"In": None}}},
        "SC_LinearGain*_1": {"Out": {"Router_ScBus_1": {"Value": None}}}},
    'modules.json': {"Router v_f": {"01": [-780.0, 40.0], "02": [-780.0, 160.0]}, "Router f": {"01": [-780.0, 280.0]},
                     "SC analogBox": {"01": [-320.0, 40.0]}, "SC LinearGain*": {"01": [140.0, 40.0]}, "Router ScBus": {"01": [600.0, 40.0]}},
}
files['description.json'] = {"Description": "Moog-style bass: an AnalogBox fitted by render to NI Monark (sandglassdust MONARK track). Pitch and Gate in (a note track or cables), Master, stereo out at Monark's level."}
os.makedirs(OUT, exist_ok=True)
for k, v in files.items(): json.dump(v, open(os.path.join(OUT, k), 'w'), indent=4)
for k in ('comments.json', 'midi.json', 'custom_guis.json', 'scope_config.json'):
    if os.path.exists(os.path.join(SRC, k)): shutil.copyfile(os.path.join(SRC, k), os.path.join(OUT, k))
print('written', OUT, '| output gain %.3f (%.2f dB)' % (10 ** (gain_db / 20), gain_db))
