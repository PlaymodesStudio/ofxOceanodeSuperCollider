#!/usr/bin/env python3
"""Write an OceanAudio preset that plays every Mutable Instruments SynthDef (synthdefs/*/Mutable) into one
SC Mixer Pro, a track per synth, to mute and solo them.
  python3.13 tools/mutable/make_demo_preset.py <app data>/Presets/DEBUG [number]

  MiGrids (3 ch: kick, snare, hi-hat gates) -> 3 x SC ChannelExtractor -> Gate of
      MiPlaits (BassDrum engine), MiBraids (Snare model), MiElements (struck bell)
  MiTides (2 ch, slow) -> Cutoff of MiOmi (2 ch, held drone)
  Effects, wet only: MiMu <- Plaits, MiWarps <- Braids (carrier) x Plaits (modulator),
      MiClouds <- Omi, MiVerb <- Elements
  Mono synths go through SC NtoM* (1 to 2): a Mixer Pro track reads as many channels as the mixer has.
The preset's other files come from 38--reese_classic, the mixer's from 28--mixerpro_globalpitch, so they are in
the app's format. An existing folder is never overwritten."""
import sys, json, copy, pathlib, shutil

dest = pathlib.Path(sys.argv[1])
number = int(sys.argv[2]) if len(sys.argv) > 2 else 1 + max(int(p.name.split('--')[0]) for p in dest.iterdir() if '--' in p.name)
folder = dest / f'{number}--mutable_instruments'
if folder.exists(): sys.exit(f'exists, not overwritten: {folder}')
model = dest / '38--reese_classic'
mixer_model = json.load(open(dest / '28--mixerpro_globalpitch' / 'SC_Mixer_Pro_1.json'))

BASE = {'On': '1', 'Mute_When_Stopped': '0', 'expanded': True}
def synth(n, **controls): return {**BASE, 'N_Chan': str(n), **controls}

nodes, modules, conn = {}, {}, {}
def node(kind, index, x, y, state):
    """kind as Oceanode lists it ("SC MiPlaits*"); the file and connection id replace spaces with _"""
    ident = f"{kind.replace(' ', '_')}_{index}"
    nodes[ident + '.json'] = state
    modules.setdefault(kind, {})['%02d' % index] = [float(x), float(y)]
    return ident
def cable(src, port, dst, dport):
    conn.setdefault(src, {}).setdefault(port, {}).setdefault(dst, {})[dport] = None

# --- rhythm: Grids, its three gates pulled apart ---
grids = node('SC MiGrids*', 1, -900, 100, synth(3, Run=1, Bpm=118.0, Mapx=0.3, Mapy=0.65, Chaos=0.15,
                                                  Bddens=0.55, Sddens=0.5, Hhdens=0.7, Mode=0, Swing=0, Config=0, Gatems=30.0))
extract = []
for ch in range(3):
    e = node('SC ChannelExtractor*', ch + 1, -560, 20 + 200 * ch, synth(3, Channel=ch))
    cable(grids, 'Out', e, 'In'); extract.append(e)

# --- sources ---
plaits = node('SC MiPlaits*', 1, -200, -100, synth(1, Pitch=34.0, Engine=13, Harm=0.4, Timbre=0.45, Morph=0.6,
                                                   Lpgmode=0, Decay=0.55, Lpgcolour=0.5, Amp=0.8))
braids = node('SC MiBraids*', 1, -200, 250, synth(1, Pitch=62.0, Model=36, Timbre=0.55, Color=0.4, Envmode=0,
                                                   Attack=0.001, Decay=0.25, Decim=1, Bits=0, Shaper=0.1, Amp=0.95))
elements = node('SC MiElements*', 1, -200, 600, synth(1, Pitch=79.0, Strength=0.7, Strikelevel=0.7, Mallet=0.6,
                                                      Striketimb=0.6, Model=0, Geom=0.8, Bright=0.6, Damp=0.55,
                                                      Pos=0.3, Space=0.4, Amp=0.9))
for e, s in zip(extract, (plaits, braids, elements)): cable(e, 'Out', s, 'Gate')
tides = node('SC MiTides*', 1, -560, 900, synth(2, Hz=0.15, Shape=0.5, Slope=0.4, Smooth=0.5, Shift=0.35,
                                                Ramp=1, Output=3, Rate=0, Min=0.25, Max=0.65))
omi = node('SC MiOmi*', 1, -200, 950, synth(2, Gate=1.0, Pitch=41.0, Contour=0.85, Detune=0.3, Ratio1=0.5,
                                            Ratio2=0.62, Fm1=0.3, Fm2=0.15, Fb=0.1, Filtermode=0.0, Cutoff=0.45,
                                            Reson=0.35, Strength=0.6, Envamt=0.2, Rotate=0.3, Space=0.7, Amp=0.75))
cable(tides, 'Out', omi, 'Cutoff')

# --- effects, wet only so every track is its own sound ---
mu = node('SC MiMu*', 1, 200, -100, synth(1, Gain=6.0, Mix=1.0, Amp=0.3))
cable(plaits, 'Out', mu, 'In')
warps = node('SC MiWarps*', 1, 200, 250, synth(1, Carlevel=0.95, Modlevel=0.95, Algo=2.5, Timbre=0.4, Osc=0,
                                               Pitch=48.0, Vgain=1.0, Easteregg=0, Mix=1.0, Amp=0.75))
cable(braids, 'Out', warps, 'In'); cable(plaits, 'Out', warps, 'In2')
clouds = node('SC MiClouds*', 1, 200, 950, synth(2, Mode=0, Transpose=12.0, Pos=0.6, Size=0.5, Dens=0.7, Tex=0.6,
                                                 Mix=1.0, Ingain=3.0, Spread=0.8, Rvb=0.4, Fb=0.2, Freeze=0, Lofi=0, Amp=1.0))
cable(omi, 'Out', clouds, 'In')
verb = node('SC MiVerb*', 1, 560, 600, synth(2, Time=0.9, Mix=1.0, Damp=0.5, Hp=0.1, Diff=0.7, Freeze=0, Amp=1.0))

# --- to the mixer: mono ones through NtoM (1 to 2) ---
ntom_n = 0
def stereo(src):
    global ntom_n; ntom_n += 1
    pos = modules  # (layout: next to its source)
    x, y = 560 if src in (mu, warps) else 200, {plaits: -100, braids: 250, elements: 600, mu: -100, warps: 250}[src] + 120
    m = node('SC NtoM*', ntom_n, x + 180, y, {'Autogain': '0', 'Level': 1.0, 'Mute_When_Stopped': '0', 'N_Chan': '1',
                                              'NumOut': '2', 'On': '1', 'expanded': True})
    cable(src, 'Out', m, 'In'); return m
el2 = stereo(elements)
cable(el2, 'Out', verb, 'In')
TRACKS = [   # name, node feeding it, level, colour
    ('PLAITS', stereo(plaits), 0.75, [214, 96, 77]), ('BRAIDS', stereo(braids), 0.6, [222, 160, 60]),
    ('ELEMENTS', el2, 0.6, [190, 190, 80]), ('OMI', omi, 0.6, [110, 180, 90]),
    ('MU', stereo(mu), 0.5, [80, 170, 170]), ('WARPS', stereo(warps), 0.5, [80, 130, 210]),
    ('CLOUDS', clouds, 0.6, [140, 100, 210]), ('VERB', verb, 0.5, [200, 100, 170]),
]
mp = copy.deepcopy(mixer_model)
template = mp['mixerPro']['tracks'][0]
tracks = []
for name, src, level, colour in TRACKS:
    t = copy.deepcopy(template)
    t.update(name=name, level=level, balance=0.0, mute=False, solo=False, output=0, color=colour, server=0)
    for fx in ('comp', 'echo', 'hp', 'rvb', 'sat'):
        if isinstance(t.get(fx), dict) and 'on' in t[fx]: t[fx]['on'] = False
    t['eq'] = False; t['sends'] = [0.0] * len(t['sends']) if isinstance(t.get('sends'), list) else t.get('sends')
    tracks.append(t)
mp['mixerPro'].update(tracks=tracks, numTracks=len(tracks), buses=[], numBuses=0, returns=[], numReturns=0,
                      numChannels=2, published=[], timeline=[], inputNamesFollowTracks=True, faderNamesFollowTracks=True)
mp.update(Num_Inputs=str(len(tracks)), N_Chan='2', Show='1', Master_Level=1.0,
          Gain_Vec=[t['level'] for t in tracks], Balance_Vec=[0.0] * len(tracks))
mixer = node('SC Mixer Pro', 1, 1000, 350, mp)
for name, src, _, _ in TRACKS: cable(src, 'Out', mixer, name)
out = node('SC Output', 1, 1400, 400, json.load(open(model / 'SC_Output_1.json')))
cable(mixer, 'Out S1', out, 'In')

# --- write ---
def dump(path, obj): path.write_text(json.dumps(obj, indent=4))
folder.mkdir()
for f in ('comments.json', 'custom_guis.json', 'midi.json', 'scope_config.json', 'timeline.json', 'transportSync.json', 'layout.json'):
    shutil.copy(model / f, folder / f)
dump(folder / 'transport.json', {'bpm': 118.0})
for f, obj in nodes.items(): dump(folder / f, obj)
dump(folder / 'modules.json', dict(sorted(modules.items())))
dump(folder / 'connections.json', dict(sorted(conn.items())))
dump(folder / '.oceanode-node-files.json', {'localMacros': [], 'nodes': sorted(nodes), 'protectedNodes': [], 'version': 1})
print('written', folder)
