#!/usr/bin/env python3
"""What a Reaktor PolyComb ensemble PLAYS for a snapshot or a live plugin state.

The importer's first half (import_ensemble.py is the second: those values as PolyCombBox controls).
"Played" is not what the file stores:

  1. Fader quantisation   Reaktor snaps a fader's value to the fader's step: the older faders FLOOR the
                          (grid-snapped) value, the newer ones round (tools/polycombbeta/convert/quant.py,
                          fader_quant.json / fader_quant17.json: range, step, grid and rounding flag of every
                          fader). A Size of 71.65 with step 1 plays 71; BPM* 2.65 plays 2.
  2. Neutral rule         a control the snapshot does not store plays at the neutral value of the version of
                          the ensemble that made the preset (the feature off, as when the preset was made),
                          not at whatever the ensemble file was last saved with (neutral.json; for the 1.7
                          structure conv_legacy17.NEUTRAL).
  3. Version rule         the presets of today's ensemble file were made with five generations of it
                          (legacy_presets.json "eras"):
                            A   PolyComb 1.7 (Bank 2, SELECTED 1-82): the OLD ensemble's values and laws
                            B'  SELECTED 83-128: the 1.7 structure with PolyComb 6's first additions
                            B   bank 2018, made with PolyComb 6 (34);  C  with PolyComb 7 (10)
                            D   today's structure (52; by the version saved with: PolyComb 8 / 9 / 10)
                          A control means different things in different generations, so the laws are
                          picked by the preset's era, not by the file it is read from.

All three are the PolycombBetaBox converter's (tools/polycombbeta/convert, checked against Reaktor renders
preset by preset): this module feeds it and returns its result, so both instruments' importers agree on
what the ensemble plays by construction. The values come back in that converter's vocabulary, which is the
ensemble's own (one name per panel control, its own units: `combfb` Feed, `precut` pitch, `lfo1beats`
beats ...); synthdefs/Source/Special/polycombbetabox.scd documents every name and law.

Inputs:
    Ensemble(path)                       an .ens decoded by tools/ReaktorPatchExtractor
    ens.bank_presets(bank)               its snapshots, each played by its era
    ens.state_preset(vstpreset, name)    a live plugin state (.vstpreset / VST chunk of a DAW project): the
                                         instrument as it was left, every control stored, no neutral rule
A preset is a dict: name, bank, slot, era, source, params {name: played value}, fx {PolyCombBox effect key:
value} (the 1.7 effects, fitted to the Box's stages by conv_fx17), gain_dB (level the effect stages' mix laws
ask for), notes [what has no counterpart in the Beta SynthDef], neutral [controls that took a neutral value],
stored {hierarchy path: value in the control's own units, unquantised} for the tables of import_check.py.
"""
import collections
import hashlib
import json
import math
import os
import pathlib
import pickle
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BETA = ROOT / 'tools/polycombbeta'
for _p in (str(BETA / 'convert'), str(BETA)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import common            # noqa: E402  (the Reader with the neutral rule)
import conv_audio        # noqa: E402
import conv_fx17         # noqa: E402
import conv_legacy17     # noqa: E402
import conv_legacy67     # noqa: E402
import conv_mod          # noqa: E402
import conv_pitch        # noqa: E402

EXTRACTOR = ROOT / 'tools/ReaktorPatchExtractor/dist/Reaktor Patch Extractor.app/Contents/MacOS/ReaktorPatchExtractor'
BPM = 80.0      # the tempo 1.7's tempo-synced delay division is resolved for (the sandglassdust project's)
# structure of an ensemble file, by a module only that generation has
STRUCTURES = (('1.7', '/Instrument#5/Comb_oscillator#60/Comb Filter#63/Sat Lvl#74'),
              ('today', '/Instrument#5/Comb_oscillator#60/Reson#50166/Fader#106781'))
# 1.7's two Manual tables (snapshot ids of the Event Tables; 12 values each)
TABLES17 = {'osc': 215, 'reso': 230}


def decode(path, cache=None):
    """The extractor's JSON for an ensemble. `cache`: a folder for the decoded JSON (keyed by the file's hash)."""
    path = pathlib.Path(path)
    if cache:
        cache = pathlib.Path(cache)
        cache.mkdir(parents=True, exist_ok=True)
        tag = hashlib.sha256(path.read_bytes()).hexdigest()[:16]
        hit = cache / ('%s-%s.json' % (path.stem, tag))
        if hit.exists():
            return json.loads(hit.read_text())
    out = subprocess.check_output([str(EXTRACTOR), str(path.resolve())], text=True)
    if cache:
        hit.write_text(out)
    return json.loads(out)


def short17(path):
    """A 1.7 hierarchy path as conv_legacy17 / legacy_presets.json name it: the macros without their ids, the
    control with its own ('/Instrument#5/Comb_oscillator#60/Comb Filter#63/Sat Lvl#74' ->
    'Comb_oscillator/Comb Filter/Sat Lvl#74')."""
    parts = [p for p in path.split('/') if p][1:]
    return '/'.join([p.rsplit('#', 1)[0] for p in parts[:-1]] + parts[-1:])


def state_records(path):
    """The control records of a live Reaktor plugin state (VST3 .vstpreset or the VST2 chunk a DAW stores):
    {snapshot id: (type code, value, raw u32)}. After the state's name come records `id, 1, size, payload`; a
    scalar payload is 32 bytes: 2, 2, type (1 integer / 2 float), 1, 1, 1, value, 0. Faders hold their 0..1
    position, switches and lists the entry id, buttons 0 / 0.5: the same as a bank snapshot's records, but every
    control of the instrument is there (a live state has no "not stored")."""
    b = pathlib.Path(path).read_bytes()
    u = lambda o: struct.unpack_from('<I', b, o)[0]
    best = None
    for o in range(48, len(b) - 48):
        if u(o + 4) == 1 and 0 < u(o) < 100000 and u(o + 8) == 32 and u(o + 12) == 2 and u(o + 16) == 2:
            recs, c = collections.OrderedDict(), o
            while c + 12 <= len(b) and u(c + 4) == 1 and 0 < u(c) < 100000 and 8 <= u(c + 8) <= 1 << 16 and c + 12 + u(c + 8) <= len(b):
                i, size = u(c), u(c + 8)
                if size == 32 and u(c + 12) == 2 and u(c + 16) == 2:
                    tc, raw = u(c + 20), u(c + 36)
                    recs[i] = (tc, struct.unpack('<f', struct.pack('<I', raw))[0] if tc == 2 else struct.unpack('<i', struct.pack('<I', raw))[0], raw)
                else:
                    recs[i] = (None, b[c + 12:c + 12 + size], None)      # a table or another compound state
                c += 12 + size
            if best is None or len(recs) > len(best):
                best = recs
            if len(recs) > 50:
                break
    if not best:
        raise ValueError('%s: no Reaktor control records found' % path)
    return best


class Ensemble:
    def __init__(self, path, cache=None, report=None):
        self.path = pathlib.Path(path)
        self.report = report or decode(path, cache)
        self.modules = {}

        def walk(ms):
            for m in ms:
                self.modules[m['object_id']] = m
                walk(m['children'])
        walk(self.report['top_level'])
        self.by_path = {m['hierarchy_path']: m for m in self.modules.values() if m.get('hierarchy_path')}
        self.structure = next((name for name, probe in STRUCTURES if probe in self.by_path), None)
        if self.structure is None:
            raise ValueError('%s: neither the PolyComb 1.7 structure nor today\'s' % self.path.name)
        self._raw = None

    # ── the file's snapshots ──
    def banks(self):
        out = collections.OrderedDict()
        for s in self.report['snapshots']:
            out[s.get('bank_name')] = out.get(s.get('bank_name'), 0) + 1
        return out

    def snapshots(self, bank=None):
        return [s for s in self.report['snapshots'] if bank is None or s.get('bank_name') == bank]

    def raw(self):
        if self._raw is None:
            self._raw = self.path.read_bytes()
        return self._raw

    def beta_snapshot(self, s):
        """An extractor snapshot in the shape tools/polycombbeta/convert/common.py reads."""
        params = {}
        for i, p in enumerate(s['parameters']):
            # (a record without a panel control, e.g. a Receive's selection, goes by its place in the snapshot:
            # conv_pitch reads 'u143')
            key = p.get('hierarchy_path') or 'u%d' % i
            params[key] = (p.get('value'), p.get('value_type_code'), p.get('raw_value_u32'), p.get('record_size'))
        return dict(name=s.get('container_name', s['name']), bank=s.get('bank_name'), slot=s.get('bank_slot'),
                    params=params, effective=s.get('effective_controls'))

    def tables17(self, s):
        """1.7's Manual tables of a snapshot: {'osc': [12], 'reso': [12]} (the Event Tables' records: 548 bytes,
        64 floats from byte 40, 8 apart)."""
        raw, out = self.raw(), {}
        cursor = int(s['offset'], 16) + 4 + len(s['name'].encode()) + 108 + s['metadata_extension_bytes']
        for r in s['parameters']:
            sid, size = struct.unpack_from('<I', raw, cursor - 4)[0], struct.unpack_from('<I', raw, cursor)[0]
            assert sid == r['local_module_object_id'] and size == r['record_size'], 'snapshot records out of step'
            for name, table_id in TABLES17.items():
                if sid == table_id and size == 548 and r.get('value_type_code') == 4:
                    out[name] = [struct.unpack_from('<f', raw, cursor + 40 + i * 8)[0] for i in range(12)]
            cursor += size + 8
        return out

    def values17(self, s):
        """A 1.7 snapshot as conv_legacy17 wants it: {short path: value in the control's own units, unquantised;
        None = the snapshot does not store it}."""
        out = {}
        for p in s['parameters']:
            path = p.get('hierarchy_path')
            if not path or p.get('value_type') == 'compound_state':
                continue
            out[short17(path)] = self._own(path, p.get('module_type_name'), p.get('value_type_code'), p.get('value'))
        return out

    def _own(self, path, kind, type_code, value):
        """A record's value in the control's own units: a fader's 0..1 position between its range's ends;
        lists and switches their entry id, buttons 0 / 0.5 / 1 as stored. None stays None (not stored)."""
        if value is None:
            return None
        if kind == 'Fader' and type_code == 2:
            cp = (self.by_path.get(path) or {}).get('control_properties') or {}
            lo, hi = cp.get('range_endpoint_1'), cp.get('range_endpoint_2')
            if lo is not None and hi is not None:
                return lo + (hi - lo) * value
        return value

    # ── a live state as a snapshot ──
    def descriptors(self):
        """{snapshot id: (hierarchy path or None, type name, place in a snapshot's record list)} of the
        instrument's controls (every snapshot of a file lists the same records in the same order)."""
        out = {}
        for i, p in enumerate(self.report['snapshots'][0]['parameters']):
            out[p['local_module_object_id']] = (p.get('hierarchy_path'), p.get('module_type_name'), i)
        return out

    def state_snapshot(self, state, name):
        """A live plugin state in the shape of beta_snapshot(): every control stored."""
        recs, desc = state_records(state), self.descriptors()
        params, effective, unknown = {}, [], []
        for sid, (tc, value, raw) in recs.items():
            if sid not in desc:
                unknown.append(sid)
                continue
            path, kind, place = desc[sid]
            if tc is None:
                continue                                    # tables: read where a law needs them
            params[path or 'u%d' % place] = (value, tc, raw, 40)
            if not path:
                continue
            cp = (self.by_path.get(path) or {}).get('control_properties') or {}
            effective.append(dict(hierarchy_path=path, module_type_name=kind, control_properties=cp,
                                  value=self._own(path, kind, tc, value), source='snapshot_override'))
        snap = dict(name=name, bank=None, slot=None, params=params, effective=effective)
        snap['state'] = dict(records=len(recs), scalars=len(params), unknown_ids=unknown,
                             missing=[sid for sid in desc if sid not in recs],
                             tables={sid: v for sid, (tc, v, raw) in recs.items() if tc is None})
        return snap

    # ── played ──
    def bank_presets(self, bank=None, bpm=BPM, era_d='rule'):
        return [self.played(s, bpm=bpm, era_d=era_d) for s in self.snapshots(bank)]

    def played(self, s, bpm=BPM, era_d='rule'):
        """One snapshot of the file, played by its era."""
        key = '%s/%s' % (s.get('bank_name'), s.get('bank_slot'))
        if self.structure == '1.7':
            values, tables = self.values17(s), self.tables17(s)
            dc = _comb_dc().get(key)
            out = played17(values, tables, None, dc['combdc'] if dc else None, bpm)
            out.update(era='A', source='PolyComb 1.7', comb_state=dc)
            if dc and dc['reaktor_dB'] < -50:
                out['notes'].append('Feed >= 1: in PolyComb 1.7 this preset\'s comb is held at a constant after a fresh load '
                                    'and the held note is at %.0f dB' % dc['reaktor_dB'])
        else:
            out = self._played_today(self.beta_snapshot(s), key, bpm, era_d)
        out.update(name=s.get('container_name', s['name']), bank=s.get('bank_name'), slot=s.get('bank_slot'))
        return out

    def _played_today(self, snap, key, bpm, era_d):
        era = conv_legacy17.eras().get(key, 'D')
        legacy = conv_legacy17.presets().get(key)
        if legacy is not None:
            # eras A and B': the old ensemble's own values (the 1.7 file's for A, PolyComb 6's read with the 1.7
            # structure for B'), not today's file's
            out = played17(legacy['values'], legacy['tables'], legacy['extras'], legacy['combdc'], bpm)
            if era == "B'":
                out['notes'].append('reverb, EQ, cabinet, the oscillators\' sine vibrato and the Random waves\' smoothing of '
                                    'this preset are in no file: off')
            out.update(era=era, source=legacy['source'] + (' (1.7 structure, %s)' % legacy['level'] if legacy['level'] else ''),
                       comb_state=legacy['comb_state'])
            return out
        reader = common.Reader(snap, 'neutral')
        if key in conv_legacy67.presets():
            p67 = conv_legacy67.presets()[key]
            c = conv_legacy67.convert(key, reader, bpm=bpm)
            return dict(params=c['params'], fx=c['fx'], gain_dB=c['gain_dB'], notes=list(c['notes']), era=era,
                        source='%s (%s)' % (p67['source'], p67['level']), neutral=sorted(set(reader.used_neutral)), stored=_stored(snap))
        params = {}
        for part in (conv_pitch, conv_mod, conv_audio):
            params.update(part.convert(reader))
        notes, saved = list(conv_pitch.problems(reader)), None
        if era_d != 'today':
            params, more = conv_legacy67.era_d(key, reader, params)
            notes += more
            saved = {'pc8': 'PolyComb 8', 'pc9': 'PolyComb 9', 'pc10q': 'PolyComb 10 quad'}.get(conv_legacy67.structure_d().get(key))
        return dict(params=params, fx={}, gain_dB=0.0, notes=notes, era=era, neutral=sorted(set(reader.used_neutral)),
                    source='PolyComb 10' + (' (saved with %s)' % saved if saved else ''), stored=_stored(snap))

    def older_modules(self, stored, params, bpm):
        """A today-structure file that still has modules of PolyComb 6 .. 9 (PolyComb_9_32OSC, PolyComb_16osc ...:
        SubOSC, DELTA, Compressor, Delay, Micro Space, Volume; today's file dropped them): their controls by module
        id, with the laws conv_legacy67 / conv_fx17 give those modules. Faders outside the quantisation tables
        (they were made from 1.7's and today's files) are rounded to their own step: an assumption, not a reading
        of their rounding flag. -> (fx, gain_dB, notes)"""
        ids = {}
        for path, x in stored.items():
            if x is None or '#' not in path:
                continue
            props = (self.by_path.get(path) or {}).get('control_properties') or {}
            step = props.get('step_or_resolution')
            kind = (self.by_path.get(path) or {}).get('type_name')
            if kind == 'Fader' and step and path not in _quant_today():
                x = round(math.floor(x / step + 0.5) * step, 6)
            try:
                ids[int(path.rsplit('#', 1)[1])] = x
            except ValueError:
                pass
        g = lambda i, d=None: ids.get(i, d)
        clip = lambda v, lo, hi: max(lo, min(hi, v))
        fx, gain, notes = {}, 0.0, []
        if g(40067) is not None:
            params.update(sublevel=round(clip(g(40067), 0.0, 4.0), 5), suboct=g(40070, 1.0), subsemi=g(40086, 0.0),
                          subrelease=round(clip(0.001 * 10.0 ** (g(56062, 60.0) / 20.0), 0.001, 10.0), 6))
        if g(35495) is not None:
            params.update(deltalfo1=g(36846, 0.0), deltalfo2=g(36845, 0.0), deltatime=round(clip(g(35483, 1000.0) / 1000.0, 0.0, 1.0), 6),
                          deltagain=g(35495, 0.0), deltapow=g(51426, 1.0), oscdelta=g(35575, 0.0), combdelta=g(36842, 0.0),
                          postdelta=g(36839, 0.0))
        if any(25959 <= i <= 31700 for i in ids):
            fx = conv_fx17.convert({'x#%d' % i: x for i, x in ids.items() if 25959 <= i <= 31700}, bpm=bpm)
            gain, notes = fx.pop('_gain_dB'), list(fx.pop('_notes'))
        if g(63612, 0) == 1 and g(63604, 0.0) > 0:
            reverb, dry = conv_legacy67.micro_space(g(63604))
            fx.update(reverb)
            gain += dry
            notes.append('Micro Space (mix %g): the Box\'s reverb fitted to it (conv_legacy67.MICRO_SPACE)' % g(63604))
        if g(50130) is not None:
            params['outgain'] = round(conv_legacy67.volume_db(g(50130, 7.0)), 3)
            if fx.get('Comp_On') and params['outgain']:
                fx['Comp_Threshold'] = round(clip(fx['Comp_Threshold'] + params['outgain'], -60.0, 0.0), 3)
        return fx, round(gain, 3), notes

    def state_preset(self, state, name, bpm=BPM, max_voices=24):
        """A live plugin state played: today's laws on every control as stored (structure 'today'), or the 1.7
        laws (structure '1.7'). No neutral rule, no era: the state is the instrument as it was left."""
        snap = self.state_snapshot(state, name)
        if self.structure == '1.7':
            values = {short17(e['hierarchy_path']): e['value'] for e in snap['effective']}
            tables = {}
            for key, sid in TABLES17.items():
                blob = snap['state']['tables'].get(sid)
                if blob is not None and len(blob) >= 32 + 12 * 8:
                    tables[key] = [struct.unpack_from('<f', blob, 32 + i * 8)[0] for i in range(12)]
            out = played17(values, tables, None, None, bpm)
            out.update(era='A', source='PolyComb 1.7 live state')
        else:
            reader = common.Reader(snap, 'file')
            params = {}
            for part in (conv_pitch, conv_mod, conv_audio):
                params.update(part.convert(reader))
            stored = _stored(snap)
            fx, gain, notes = self.older_modules(stored, params, bpm)
            out = dict(params=params, fx=fx, gain_dB=gain, notes=list(conv_pitch.problems(reader)) + notes, era='live', neutral=[],
                       source='live state of %s' % self.path.name, stored=stored)
        out.update(name=name, bank=None, slot=None, state=snap['state'])
        return out


def played17(values, tables, extras, combdc, bpm=BPM):
    """A preset of the 1.7 structure: conv_legacy17 (voice, modulators, pitch law) + conv_fx17 (its effects)."""
    v = conv_legacy17.Values(values)
    params = conv_legacy17.convert(v, tables, extras, combdc)
    fx = conv_fx17.convert(values, bpm=bpm)
    gain, notes = fx.pop('_gain_dB'), list(fx.pop('_notes')) + conv_legacy17.notes(values, extras)
    return dict(params=params, fx=fx, gain_dB=gain, notes=notes, neutral=sorted(set(v.neutral_used)),
                stored={k: x for k, x in values.items() if x is not None}, tables=tables)


def _stored(snap):
    """{hierarchy path: value in own units} of what a today-structure snapshot stores."""
    stored = {p for p, v in snap['params'].items() if v[0] is not None}
    return {e['hierarchy_path']: e.get('value') for e in (snap.get('effective') or []) if e['hierarchy_path'] in stored}


_QT = None


def _quant_today():
    global _QT
    if _QT is None:
        _QT = json.loads((BETA / 'convert/fader_quant.json').read_text())
    return _QT


_DC = None


def _comb_dc():
    global _DC
    if _DC is None:
        p = BETA / 'convert/comb_dc17.json'
        _DC = json.loads(p.read_text())['presets'] if p.exists() else {}
    return _DC


if __name__ == '__main__':
    e = Ensemble(sys.argv[1], cache=os.environ.get('POLYCOMB_DECODE_CACHE'))
    print(e.path.name, 'structure', e.structure, dict(e.banks()))
