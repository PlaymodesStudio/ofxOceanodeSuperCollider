#!/usr/bin/env python3
"""polycombBetaBox bank files with the pitch map (step 3 of DESIGN.md 5.2).

    python3 mapbanks.py SRC_FOLDER OUT_FOLDER       rewrite every bank file of SRC_FOLDER into OUT_FOLDER

A slot saved before the pitch map holds the older pitch controls (Tonal Mode, Mapping, Sequence ..., Global Pitch
Knob, the Box's Incoming Pitches / User Scale A / B). Each becomes map settings exactly as the node migrates it when
it loads such a slot (scPolycombBetaPitch.h migrate(), run through pitch_native; scPolycombBetaBox::migrateSaved):
the map parameters (fields()), Transpose + Global Pitch Knob in Transpose, the marker "Pitch_Map_Version". Every
other key is kept as it is. A slot that already has the marker is copied.

    migrate_slot(slot) -> slot              (also used by ../convert/convert.py: migrate_params)
    presets(folder) -> [{bank, slot, name, controls, arrays, P}]   a new-format folder as the new build plays it
"""
import json, os, pathlib, sys
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import pitchlib, census

MARKER, VERSION = 'Pitch_Map_Version', 1
BOX_KEYS = ('Incoming_Pitches', 'User_Scale_A', 'User_Scale_B')
_fields = None


def fields():
    """[(key, kind (0 float, 1 int, 2 bool), min, max, default)] of the map parameters"""
    global _fields
    if _fields is None:
        _fields = []
        for line in pitchlib.run('fields\n').strip().split('\n'):
            w = line.split()
            _fields.append((w[0], int(w[1]), float(w[2]), float(w[3]), float(w[4])))
    return _fields


def _tables():
    import bank
    return bank.sound_controls(), bank.legacy_pitch_controls()


def _f32(x): return float(np.float32(x))


def migrate_slots(slots):
    """older slots -> slots with the pitch map (None and marked slots pass)"""
    sound, legacy = _tables()
    by_key = {c['key']: c for c in legacy}
    todo = [i for i, s in enumerate(slots) if isinstance(s, dict) and MARKER not in s]
    lines = []
    for n, i in enumerate(todo):
        s = slots[i]
        lines.append('begin %d' % n)
        for k, c in by_key.items():
            v = s.get(k, c['def'])
            lines.append('c %s %.9g' % (c['sc'], float(v)))
        lines.append('box %d %d %d' % (int(s.get('Incoming_Pitches', 0)), int(s.get('User_Scale_A', 2741)), int(s.get('User_Scale_B', 137))))
        lines += ['params', 'end']
    params, cur = [], None
    for line in pitchlib.run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w: continue
        if w[0] == 'params': cur = {}; params.append(cur)
        else: cur[w[0]] = float(w[1])
    kinds = {f[0]: f[1] for f in fields()}
    out = list(slots)
    gdef = next(c['def'] for c in legacy if c['sc'] == 'gpitch')
    for i, p in zip(todo, params):
        s = slots[i]
        new = {k: v for k, v in s.items() if k not in by_key and k not in BOX_KEYS}
        for k, v in p.items():
            new[k] = bool(v > 0.5) if kinds[k] == 2 else int(round(v)) if kinds[k] == 1 else v
        new['Transpose'] = _f32(_f32(s.get('Transpose', 0.0)) + _f32(s.get('Global_Pitch_Knob', gdef)))
        new[MARKER] = VERSION
        out[i] = new
    return out


def migrate_slot(slot):
    return migrate_slots([slot])[0]


def rewrite(src, dst):
    os.makedirs(dst, exist_ok=True)
    for name in sorted(os.listdir(src)):
        if not name.endswith('.json'): continue
        j = json.load(open(os.path.join(src, name)))
        if isinstance(j, dict) and isinstance(j.get('slots'), list):
            j['slots'] = migrate_slots(j['slots'])
        with open(os.path.join(dst, name), 'w') as f:
            json.dump(j, f, indent=4)
            f.write('\n')
        print('%-14s %d slots' % (name, sum(1 for s in j.get('slots', []) if isinstance(s, dict))))


def presets(folder, banks=('SELECTED', 'Bank 2', '2018')):
    """a folder of bank files with the pitch map, as the new build plays each slot: its controls (SynthDef names, the
    arrays from the map settings, \\gpitch 0) and, for the notes test, the arrays / tuning"""
    sound, legacy = _tables()
    key2sc = {c['key']: c['sc'] for c in sound}
    defaults = {c['sc']: c['def'] for c in sound}
    mapkeys = {f[0] for f in fields()}
    out, lines = [], []
    for bank in banks:
        slots = json.load(open(os.path.join(folder, bank + '.json')))['slots']
        for i, s in enumerate(slots):
            if not isinstance(s, dict): continue
            assert MARKER in s, '%s/%d has no pitch map' % (bank, i)
            P = dict(defaults)
            for k, v in s.items():
                if k in key2sc and isinstance(v, (int, float)): P[key2sc[k]] = float(v)
            m = {k: float(v) for k, v in s.items() if k in mapkeys}
            n = len(out)
            lines.append('begin %d' % n)
            lines += ['c %s %.9g' % (k, v) for k, v in P.items()]
            lines += ['m %s %.9g' % (k, v) for k, v in m.items()]
            lines += ['arrays', 'end']
            out.append(dict(bank=bank, slot=i, name=s.get('name', ''), P=P, M=m))
    arrs = []
    cur = None
    for line in pitchlib.run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w: continue
        if w[0] == 'arrays': cur = {}; arrs.append(cur)
        elif w[0] in ('pgeo', 'pset', 'pseq', 'ptab'): cur[w[0]] = [float(x) for x in w[1:]]
        elif w[0] == 'played': cur['played'] = int(w[1])
        elif w[0] in ('oscdet', 'combdet'): cur[w[0]] = float(w[1])
    for p, a in zip(out, arrs):
        c = {k: v for k, v in p['P'].items() if k != 'bpm'}
        c['gpitch'] = float(np.round(np.float32(c.get('transpose', 0.0))))     # (as the node sends Transpose: whole part to \gpitch)
        c['transpose'] = _f32(np.float32(c.get('transpose', 0.0)) - np.float32(c['gpitch']))
        c.update(pgeo=a['pgeo'], pset=a['pset'], pseq=a['pseq'], ptab=a['ptab'])
        ext = [0.0] * 42; ext[0] = float(a['played'])
        for v in range(24): ext[16 + v] = 60.0
        c['ext'] = ext
        p['controls'] = c; p['arrays'] = a
    return out


if __name__ == '__main__':
    rewrite(sys.argv[1], sys.argv[2])
