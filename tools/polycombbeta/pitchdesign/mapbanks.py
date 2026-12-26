#!/usr/bin/env python3
"""polycombBetaBox bank files with the pitch map of the single law (Pitch_Map_Version 2).

    python3 mapbanks.py SRC_FOLDER OUT_FOLDER       rewrite every bank file of SRC_FOLDER into OUT_FOLDER
    python3 mapbanks.py --library SRC OUT           the same for a snapshot library folder (snapshot_*.json)

A slot saved before the single law holds a version-1 map (the Law and each set's Rules: Pitch_Map_Version 1) or the
older pitch controls (Tonal Mode, Mapping, Sequence ..., Global Pitch Knob, the Box's Incoming Pitches / User Scale
A / B: no marker). Each becomes the single law's map settings exactly as the node migrates it when it loads such a
slot (scPolycombBetaPitch.h migrate(), run through pitch_native: the same C++ function; scPolycombBetaBox::complete):
the map parameters (fields()), the Custom lists (vectorFields(): Osc_Map_Custom ... as lists of 24), Transpose +
Global Pitch Knob in Transpose (older controls only), the marker 2. Every other key is kept as it is. A slot that
already has marker 2 is copied.

    migrate_slots(slots) -> slots, reports
    presets(folder) -> [{bank, slot, name, P, N, V, controls, arrays}]   a folder of version-2 banks as the new build plays it
"""
import json, os, pathlib, sys
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import pitchlib

MARKER, VERSION = 'Pitch_Map_Version', 2
BOX_KEYS = ('Incoming_Pitches', 'User_Scale_A', 'User_Scale_B')
_fields = _vfields = _v1fields = None


def fields():
    """[(key, kind (0 float, 1 int, 2 bool), min, max, default)] of the map parameters"""
    global _fields
    if _fields is None:
        _fields = []
        for line in pitchlib.run('fields\n').strip().split('\n'):
            w = line.split()
            _fields.append((w[0], int(w[1]), float(w[2]), float(w[3]), float(w[4])))
    return _fields


def vector_fields():
    """[(key, min, max)]: the Custom lists (24 values each)"""
    global _vfields
    if _vfields is None:
        _vfields = [(w[0], float(w[1]), float(w[2])) for w in (l.split() for l in pitchlib.run('vfields\n').strip().split('\n'))]
    return _vfields


def v1_fields():
    """the version-1 map's keys (what a slot saved with marker 1 holds)"""
    global _v1fields
    if _v1fields is None:
        _v1fields = [l.split()[0] for l in pitchlib.run('v1fields\n').strip().split('\n')]
    return _v1fields


# map keys that were parameters until 2026-12-26 and that the SynthDef never read (the oscillators' random key start, the
# resonators' random transpose): no longer in fields(); a slot's copies are dropped (the node ignores them)
RETIRED_KEYS = ('Osc_Map_Key_Start', 'Comb_Map_Tr_Random', 'Comb_Map_Tr_Q', 'Comb_Map_Tr_Clock')


def strip_retired(slots):
    """slots without the RETIRED_KEYS (None and other entries pass); returns (slots, indexes of the slots changed)"""
    out, changed = list(slots), []
    for i, s in enumerate(slots):
        if isinstance(s, dict) and any(k in s for k in RETIRED_KEYS):
            out[i] = {k: v for k, v in s.items() if k not in RETIRED_KEYS}; changed.append(i)
    return out, changed


def _tables():
    import bank
    # (the ensemble's LFO controls left the SynthDef on 2026-12-25: an older slot's Mono LFO destinations still count here)
    return bank.sound_controls() + bank.legacy_lfo_controls(), bank.legacy_pitch_controls()


def _f32(x): return float(np.float32(x))


def _record(n, s, sound, legacy):
    """the pitch_native record of a slot (its sound controls, and its older map or controls)"""
    lines = ['begin %s' % n]
    for c in sound:
        v = s.get(c['key'], c['def'])
        if isinstance(v, (bool, int, float)): lines.append('c %s %.9g' % (c['sc'], float(v)))
    version = s.get(MARKER)
    if version == 1:
        for k in v1_fields():
            if k in s: lines.append('m %s %.9g' % (k, float(s[k])))
    elif version is None:
        for c in legacy:
            lines.append('c %s %.9g' % (c['sc'], float(s.get(c['key'], c['def']))))
        lines.append('box %d %d %d' % (int(s.get('Incoming_Pitches', 0)), int(s.get('User_Scale_A', 2741)), int(s.get('User_Scale_B', 137))))
    return lines


def migrate_slots(slots):
    """older slots -> slots with the single law's map (None and version-2 slots pass); also the migration's reports"""
    sound, legacy = _tables()
    legacy_keys = {c['key'] for c in legacy}
    todo = [i for i, s in enumerate(slots) if isinstance(s, dict) and s.get(MARKER) != VERSION]
    lines = []
    for n, i in enumerate(todo):
        lines += _record(n, slots[i], sound, legacy) + ['params', 'end']
    params, reports, cur = [], [], None
    for line in pitchlib.run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w: continue
        if w[0] == 'params': cur = {}; params.append(cur)
        elif w[0] == 'report': reports.append([int(x) for x in w[1:]])
        elif len(w) > 2 and w[1] == 'v': cur[w[0]] = [_f32(x) for x in w[2:]]
        else: cur[w[0]] = float(w[1])
    kinds = {f[0]: f[1] for f in fields()}
    old_map = set(v1_fields()) - set(kinds)
    out = list(slots)
    gdef = next(c['def'] for c in legacy if c['sc'] == 'gpitch')
    for i, p in zip(todo, params):
        s = slots[i]
        older = s.get(MARKER) is None
        new = {k: v for k, v in s.items() if k not in old_map and k not in RETIRED_KEYS and not (older and (k in legacy_keys or k in BOX_KEYS))}
        for k, v in p.items():
            if isinstance(v, list): new[k] = v
            else: new[k] = bool(v > 0.5) if kinds[k] == 2 else int(round(v)) if kinds[k] == 1 else v
        if older:
            new['Transpose'] = _f32(_f32(s.get('Transpose', 0.0)) + _f32(s.get('Global_Pitch_Knob', gdef)))
        new[MARKER] = VERSION
        out[i] = new
    return out, dict(zip(todo, reports))


FOLD_KEYS = ('Comb_Map_Shift', 'Comb_Map_Key_Start')


def fold_slots(slots):
    """version-2 slots with the node's fold-aways (scPolycombBetaPitch.h foldKeyStart(), run through pitch_native: the
    resonators' random key that is never drawn joins Shift). Returns (slots, indexes of the slots changed). A slot keeps
    every other key; a folded slot gets both keys written."""
    lines, todo = [], []
    mapkeys = {f[0] for f in fields()}
    for i, s in enumerate(slots):
        if not isinstance(s, dict) or s.get(MARKER) != VERSION: continue
        todo.append(i)
        lines.append('begin %d' % i)
        lines += ['n %s %.9g' % (k, float(v)) for k, v in s.items() if k in mapkeys]
        lines += ['fold', 'params', 'end']
    params, cur = [], None
    for line in pitchlib.run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w: continue
        if w[0] == 'params': cur = {}; params.append(cur)
        elif w[0] == 'report' or (len(w) > 2 and w[1] == 'v'): continue
        else: cur[w[0]] = float(w[1])
    out, changed = list(slots), []
    defaults = {f[0]: f[4] for f in fields()}
    for i, p in zip(todo, params):
        s = slots[i]
        before = {k: _f32(s.get(k, defaults[k])) for k in FOLD_KEYS}
        after = {k: _f32(p[k]) for k in FOLD_KEYS}
        if before == after: continue
        new = dict(s)
        for k in FOLD_KEYS: new[k] = after[k]
        out[i] = new; changed.append(i)
    return out, changed


def migrate_slot(slot):
    return migrate_slots([slot])[0][0]


def rewrite(src, dst):
    os.makedirs(dst, exist_ok=True)
    total = [0, 0, 0, 0]
    for name in sorted(os.listdir(src)):
        if not name.endswith('.json'): continue
        j = json.load(open(os.path.join(src, name)))
        rep = {}
        if isinstance(j, dict) and isinstance(j.get('slots'), list):
            j['slots'], rep = migrate_slots(j['slots'])
        with open(os.path.join(dst, name), 'w') as f:
            json.dump(j, f, indent=4)
            f.write('\n')
        r = [sum(x[k] for x in rep.values()) for k in range(4)]
        total = [a + b for a, b in zip(total, r)]
        print('%-14s %3d slots: %d sets Custom, %d sets Ramp, %d voices with an offset, %d voices unmatched'
              % (name, sum(1 for s in j.get('slots', []) if isinstance(s, dict)), *r))
    return total


def rewrite_library(src, dst):
    """a snapshot library folder: every snapshot_*.json one slot; library.json and the rest copied"""
    import shutil
    os.makedirs(dst, exist_ok=True)
    names = sorted(n for n in os.listdir(src) if n.startswith('snapshot_') and n.endswith('.json'))
    slots = [json.load(open(os.path.join(src, n))) for n in names]
    new, rep = migrate_slots(slots)
    for n, s in zip(names, new):
        with open(os.path.join(dst, n), 'w') as f:
            json.dump(s, f, indent=4)
            f.write('\n')
    for n in os.listdir(src):
        if n not in names and os.path.isfile(os.path.join(src, n)): shutil.copy2(os.path.join(src, n), os.path.join(dst, n))
    r = [sum(x[k] for x in rep.values()) for k in range(4)]
    print('library %d snapshots: %d sets Custom, %d sets Ramp, %d voices with an offset, %d voices unmatched' % (len(names), *r))
    return r


def presets(folder, banks=('Selected', 'Classic', '2018', 'Santi', 'Factory'), slots_of=None):
    """a folder of bank files with the single law's map, as the new build plays each slot: its controls (SynthDef names,
    the arrays from the map settings, \\gpitch the whole part of Transpose) and the arrays"""
    sound, legacy = _tables()
    key2sc = {c['key']: c['sc'] for c in sound}
    defaults = {c['sc']: c['def'] for c in sound}
    mapkeys = {f[0] for f in fields()}
    vkeys = {f[0] for f in vector_fields()}
    out, lines = [], []
    for bank in banks:
        p = os.path.join(folder, bank + '.json')
        if not os.path.exists(p): continue
        slots = json.load(open(p))['slots'] if slots_of is None else slots_of(bank)
        for i, s in enumerate(slots):
            if not isinstance(s, dict): continue
            assert s.get(MARKER) == VERSION, '%s/%d has no single-law map' % (bank, i)
            P = dict(defaults)
            for k, v in s.items():
                if k in key2sc and isinstance(v, (bool, int, float)): P[key2sc[k]] = float(v)
            N = {k: float(v) for k, v in s.items() if k in mapkeys}
            V = {k: [float(x) for x in v] for k, v in s.items() if k in vkeys}
            n = len(out)
            lines.append('begin %d' % n)
            lines += ['c %s %.9g' % (k, v) for k, v in P.items()]
            lines += ['n %s %.9g' % (k, v) for k, v in N.items()]
            lines += ['nv %s %s' % (k, ' '.join('%.9g' % x for x in v)) for k, v in V.items()]
            lines += ['arrays', 'end']
            out.append(dict(bank=bank, slot=i, name=s.get('name', ''), P=P, N=N, V=V))
    arrs, cur = [], None
    for line in pitchlib.run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w: continue
        if w[0] == 'arrays': cur = {}; arrs.append(cur)
        elif w[0] in ('pgeo', 'poff', 'pset', 'pseq', 'ptab'): cur[w[0]] = [float(x) for x in w[1:]]
        elif w[0] == 'played': cur['played'] = int(w[1])
        elif w[0] in ('oscdet', 'combdet'): cur[w[0]] = float(w[1])
    for p, a in zip(out, arrs):
        c = {k: v for k, v in p['P'].items() if k != 'bpm'}
        c['gpitch'] = float(np.round(np.float32(c.get('transpose', 0.0))))     # (as the node sends Transpose: whole part to \gpitch)
        c['transpose'] = _f32(np.float32(c.get('transpose', 0.0)) - np.float32(c['gpitch']))
        c.update(pgeo=a['pgeo'], poff=a['poff'], pset=a['pset'], pseq=a['pseq'], ptab=a['ptab'])
        ext = [0.0] * 42; ext[0] = float(a['played'])
        for v in range(24): ext[16 + v] = 60.0
        c['ext'] = ext
        p['controls'] = c; p['arrays'] = a
    return out


if __name__ == '__main__':
    if sys.argv[1] == '--library': rewrite_library(sys.argv[2], sys.argv[3])
    else: rewrite(sys.argv[1], sys.argv[2])
