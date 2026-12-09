#!/usr/bin/env python3
"""Write ReeseBass demo presets into an app's preset folder.
  make_presets.py <app data>/Presets/DEBUG [first number]
Each preset: SC ArpeggiatorBox (one voice, low octave, F minor) -> SC ReeseBass -> SC NtoM (1 to 2) -> SC Output,
some with an SC MorphLFO cabled into the filter's Cutp and restarted by the gate. The arpeggiator's state and the
preset's other files are taken from a model preset in the same folder (36--flutepro), so they are in the app's format.
Existing folders are never overwritten."""
import sys, json, pathlib, shutil
dest = pathlib.Path(sys.argv[1]); first = int(sys.argv[2]) if len(sys.argv) > 2 else 1 + max(int(p.name.split('--')[0]) for p in dest.iterdir() if '--' in p.name)
model = dest / '36--flutepro'
arp0 = json.load(open(model / 'SC_ArpeggiatorBox_1.json'))

def arp(beat_div, seq, dur, pattern=0, octave=2, scale=(0, 3, 7, 10), root=5, hits=None):
    a = json.loads(json.dumps(arp0)); s = a['ArpeggiatorBox']
    s.update(polyphony=1, addBass=False, voiceMode=0, rrVoices=0, octave=octave, octaveDev=0.0, octaveFold=0, pitchExpand=False,
             pitchDev=0.0, idxDev=0.0, beatDiv=float(beat_div), seqSize=seq, patternMode=pattern, durBase=float(dur), durRndm=0.0,
             durEucStrength=0.0, durationPatternMode=0, durationRandomizeSeedEachCycle=False, velBase=1.0, velRndm=0.0,
             velocitySlowRndm=0.0, velStepRndm=0.0, eucAccStrength=0.0, stepShift=0, swing=0.0, strum=0.0)
    if hits: s.update(eucHits=hits[0], eucLen=hits[1], eucOff=0)
    a.update(Scale=[float(x) for x in scale], Root=str(root), Total_Voices='1', ArpeggiatorBoxPublished=[], ArpeggiatorBoxTimeline=[], Snapshot='0', Show='0')
    for k in ('PitchOut', 'GateOut', 'GateVelOut', 'VelOut', 'DurOut', 'EucGateOut', 'EucAccOut', 'EucDurOut'):
        if k in a: a[k] = a[k][:1]
    return a

REESE_DEFAULTS = dict(Gate=0.0, Levels=0.6, N_Chan='1', On='1', Mute_When_Stopped='0', expanded=True)
PRESETS = [   # name, bpm, arpeggiator, ReeseBass controls, cutoff LFO (Hz, low note, high note) or None
    ('reese_classic', 172, dict(beat_div=1, seq=4, dur=0.95),
     dict(Unison=2.0, Detune=18.0, Retrig=0, Drive=6.0, Drive2=0.0, Cutp=84.0, Res=0.15, Cutp2=120.0, Ott=0.25, Notchdepth=0.6, Notchrate=0.12, Sub=0.8, Release=0.12, Glide=0.06), None),
    ('reese_neuro', 172, dict(beat_div=2, seq=8, dur=0.9, hits=(5, 8)),
     dict(), None),
    ('reese_neuro_bandpass', 172, dict(beat_div=2, seq=8, dur=0.9, hits=(5, 8)),
     dict(Unison=3.0, Detune=28.0, Drive=24.0, Curve=1, Filter=1, Res=0.55, Drive2=18.0, Curve2=2, Cutp2=116.0, Ott=0.85, Notchamt=20.0, Notchrate=0.6, Fm=0.15, Fmratio=2.0), (1.43, 62.0, 104.0)),
    ('reese_dubstep_growl', 140, dict(beat_div=1, seq=4, dur=0.95),
     dict(Unison=4.0, Detune=35.0, Fm=0.35, Fmratio=1.0, Drive=28.0, Curve=3, Filter=1, Res=0.7, Drive2=22.0, Curve2=2, Cutp2=110.0, Res2=0.3, Ott=1.0, Notchdepth=1.0, Notchwidth=0.7, Notchamt=24.0, Notchrate=1.3, Sub=0.85), (3.5, 58.0, 100.0)),
    ('reese_fold_metal', 172, dict(beat_div=2, seq=8, dur=0.9, pattern=1, hits=(3, 8)),
     dict(Unison=2.0, Detune=9.0, Drive=30.0, Curve=2, Cutp=100.0, Res=0.4, Drive2=12.0, Curve2=1, Cutp2=118.0, Ott=0.7, Notchdepth=0.8, Notchspread=14.0, Notchrate=2.2, Notchamt=9.0), (0.72, 70.0, 112.0)),
]
def dump(path, obj): path.write_text(json.dumps(obj, indent=4))
for i, (name, bpm, akw, rkw, lfo) in enumerate(PRESETS):
    folder = dest / ('%d--%s' % (first + i, name))
    if folder.exists(): print('exists, skipped:', folder.name); continue
    folder.mkdir()
    for f in ('comments.json', 'custom_guis.json', 'midi.json', 'scope_config.json', 'timeline.json', 'transportSync.json'): shutil.copy(model / f, folder / f)
    layout = json.load(open(model / 'layout.json')); dump(folder / 'layout.json', layout)
    dump(folder / 'transport.json', {'bpm': float(bpm)})
    nodes = {'SC_ArpeggiatorBox_1.json': arp(**akw), 'SC_ReeseBass*_1.json': {**REESE_DEFAULTS, **rkw},
             'SC_NtoM*_1.json': {'Autogain': '0', 'Level': 1.0, 'Mute_When_Stopped': '0', 'N_Chan': '1', 'NumOut': '2', 'On': '1', 'expanded': True},
             'SC_Output_1.json': json.load(open(model / 'SC_Output_1.json'))}
    modules = {'SC ArpeggiatorBox': {'01': [-141.0, 122.0]}, 'SC ReeseBass*': {'01': [296.0, 148.0]}, 'SC NtoM*': {'01': [700.0, 280.0]}, 'SC Output': {'01': [1082.0, 329.0]}}
    conn = {'SC_ArpeggiatorBox_1': {'Gate': {'SC_ReeseBass*_1': {'Gate': None}}, 'Pitch': {'SC_ReeseBass*_1': {'Pitch': None}}},
            'SC_ReeseBass*_1': {'Out': {'SC_NtoM*_1': {'In': None}}}, 'SC_NtoM*_1': {'Out': {'SC_Output_1': {'In': None}}}}
    if lfo:
        nodes['SC_MorphLFO*_1.json'] = {'Hz': lfo[0], 'Min': lfo[1], 'Max': lfo[2], 'N_Chan': '1', 'On': '1', 'Mute_When_Stopped': '0', 'expanded': True}
        modules['SC MorphLFO*'] = {'01': [-141.0, 700.0]}
        conn['SC_MorphLFO*_1'] = {'Out': {'SC_ReeseBass*_1': {'Cutp': None}}}
        conn['SC_ArpeggiatorBox_1']['Gate']['SC_MorphLFO*_1'] = {'Reset': None}
    for f, obj in nodes.items(): dump(folder / f, obj)
    dump(folder / 'modules.json', dict(sorted(modules.items()))); dump(folder / 'connections.json', dict(sorted(conn.items())))
    dump(folder / '.oceanode-node-files.json', {'localMacros': [], 'nodes': sorted(nodes), 'protectedNodes': [], 'version': 1})
    print('written', folder.name, sorted(nodes))
