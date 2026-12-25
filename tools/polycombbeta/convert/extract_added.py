#!/usr/bin/env python3.14
"""Builds added_presets.json: the inputs of the 15 presets added to polycombBetaBox's bank 2018 (slots 97-111) from
other Reaktor ensemble files, in the formats the converter already reads (convert.py converts them).

    extract_added.py --decodes DIR [--check] [--out FILE]

DIR: a folder for the extractor's decodes (tools/ReaktorPatchExtractor, run with a file argument only; a decode
already there is reused). --check: first rebuild the existing inputs the same way and compare (legacy_presets.json's
46 B' entries, legacy67_presets.json's 44 B / C entries, and the B / C readers against PolyComb 10's own copies of
those presets, each learnt without the preset itself); stops if anything differs.

Which presets and their names: the inventory (inventory/REPORT.md T5, inventory.json), the user's decisions of
2026-12-25. Each is converted from its own file and slot by the rules of the version that made it:
  B'  ELECTRIC MOON, VENT 1, WIND, 256, mmin9 (PolyComb_6_beta_Espills Bank 1 / 3, made between 1.7 and 6): a
      legacy_presets.json entry read as SELECTED 83-128 were (the 1.7 structure: 1.7's module ids, 1.7's fader ranges,
      the controls made after 1.7 as extras, the level from the extras stored, the Manual tables, the Random waves'
      low-pass at none)
  B   Espills-atonal3 (PolyComb 6, 2018 33) and C drama (PolyComb 7, 2018 43): legacy67_presets.json entries
      (values quantized as the old faders, made_with / level from the presets of the same file that store the same
      controls: L11 rept with LFO 2 ease, C3 Modulo; the engine fields the converter reads from the values; the
      Scales&Chords sequencer), and a PolyComb 10-shaped reader: every PolyComb 10 control maps to the old module id
      whose stored position equals PolyComb 10's on every preset both files hold (the same id, or the source of a
      re-created control); one PolyComb 10 stores with a single value in all of them takes that value
  D   analog, sonifica1-5, epic, artemisa (PolyComb_16osc_sonificator 2018 87-94, made by PolyComb 16osc): its own
      snapshot is the reader (the file has PolyComb 10's paths and ranges), era_d "pc16", and its DELTA / SubOSC /
      Compressor / Delay / Micro Space / Volume and Voices (conv_legacy67.older_modules) quantized as its faders.
The extractor misreads ensemble-bank slots (PolyComb 6 "Bank 1"): those presets are found by bank and name.
"""
import argparse, collections, json, math, os, pathlib, pickle, re, struct, subprocess, sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
EXTRACTOR = ROOT / 'tools/ReaktorPatchExtractor/dist/Reaktor Patch Extractor.app/Contents/MacOS/ReaktorPatchExtractor'
ENS = pathlib.Path(os.path.expanduser('~/Dropbox (Personal)/SANDGLASSDUST/ENS'))
FILES = {'p10': ENS / 'PolyComb_10_espills_quad_24_cristalls.ens', 'p6': ENS / 'PolyComb_6_beta_Espills.ens',
         'p7': ENS / 'PolyComb_7_beta_Espills.ens', 'p16': ENS / 'PolyComb_16osc_sonificator.ens',
         'p17': pathlib.Path(os.path.expanduser('~/Downloads/PolyComb_1.7.ens'))}
LEG = json.load(open(HERE / 'legacy_presets.json'))
L67 = json.load(open(HERE / 'legacy67_presets.json'))['presets']

# layout slot (1-based, bank 2018), name in the bank, source file, bank, slot (1-based, the inventory's), name there,
# era, made-by (inventory), inventory preset id
ADDED = [
    (97, 'ELECTRIC MOON 2018', 'p6', 'Bank 1', 3, 'ELECTRIC MOON', "B'", 'between 1.7 and PolyComb_6_beta_Espills (version not on disk)', 629),
    (98, 'VENT 1', 'p6', 'Bank 3', 2, 'VENT 1', "B'", 'between 1.7 and PolyComb_6_beta_Espills (version not on disk)', 379),
    (99, 'WIND', 'p6', 'Bank 3', 3, 'WIND', "B'", 'between 1.7 and PolyComb_6_beta_Espills (version not on disk)', 380),
    (100, '256 2018', 'p6', 'Bank 3', 4, '256', "B'", 'between 1.7 and PolyComb_6_beta_Espills (version not on disk)', 381),
    (101, 'mmin9', 'p6', 'Bank 3', 5, 'mmin9', "B'", 'between 1.7 and PolyComb_6_beta_Espills (version not on disk)', 382),
    (102, 'Espills-atonal3 3', 'p6', '2018', 33, 'Espills-atonal3', 'B', 'PolyComb_6_beta_Espills', 1015),
    (103, 'drama 2', 'p7', '2018', 43, 'drama', 'C', 'PolyComb_7_beta_Espills', 1016),
] + [(104 + i, n, 'p16', '2018', 87 + i, n, 'D', 'PolyComb_16osc', 469 + i)
     for i, n in enumerate(['analog', 'sonifica1', 'sonifica2', 'sonifica3', 'sonifica4', 'sonifica5', 'epic', 'artemisa'])]
# legacy67 entry to take made_with / level / descriptive engine from (same file, same stored controls)
TEMPLATE = {'B': ('2018/31', None), 'C': ('2018/41', 'C3 Modulo (+ Octave poly buttons, as C4)')}


# ── a decoded ensemble ────────────────────────────────────────────────────────────────────────────────────────────────
class Dec:
    def __init__(self, decode_json, ens_path):
        self.d = json.load(open(decode_json))
        self.raw = pathlib.Path(ens_path).read_bytes()
        self.mods = {}

        def walk(ms):
            for m in ms:
                self.mods[m['object_id']] = m
                walk(m.get('children') or [])
        walk(self.d['top_level'])

    def snaps(self):
        return self.d['snapshots']

    def find(self, bank, slot):
        out = [s for s in self.d['snapshots'] if s.get('bank_name') == bank and s.get('bank_slot') == slot]
        assert len(out) == 1, (bank, slot, len(out))
        return out[0]

    def find_name(self, bank, name):
        out = [s for s in self.d['snapshots'] if s.get('bank_name') == bank and (s.get('container_name') or s['name']) == name]
        assert len(out) == 1, (bank, name, len(out))
        return out[0]

    def endpoints(self, mid):
        cp = (self.mods.get(mid) or {}).get('control_properties') or {}
        return cp.get('range_endpoint_1'), cp.get('range_endpoint_2'), cp.get('step_or_resolution')

    def records(self, s):
        return {p['module_object_id']: p for p in s['parameters'] if p.get('module_object_id') is not None}

    def own(self, p, ends=None):
        """a stored record in the control's own units (fader: between its range ends; else as stored); None: not stored"""
        v = p.get('value')
        if v is None:
            return None
        if p.get('module_type_name') == 'Fader' and p.get('value_type_code') == 2:
            lo, hi, _ = ends if ends else self.endpoints(p['module_object_id'])
            if lo is not None and hi is not None:
                return lo + (hi - lo) * v
        return v

    def tables(self, s, ids={'osc': 215, 'reso': 230}):
        """Event-table records (548 bytes) by snapshot id: 12 floats from byte 40, 8 apart (ensemble_played.tables17)"""
        raw, out = self.raw, {}
        cursor = int(s['offset'], 16) + 4 + len(s['name'].encode()) + 108 + s['metadata_extension_bytes']
        for r in s['parameters']:
            sid, size = struct.unpack_from('<I', raw, cursor - 4)[0], struct.unpack_from('<I', raw, cursor)[0]
            assert sid == r['local_module_object_id'] and size == r['record_size'], 'snapshot records out of step'
            for name, table_id in ids.items():
                if sid == table_id and size == 548 and r.get('value_type_code') == 4:
                    out[name] = [struct.unpack_from('<f', raw, cursor + 40 + i * 8)[0] for i in range(12)]
            cursor += size + 8
        return out

    def fader_props(self, mid):
        """(grid, flag) of a fader's module record (checked against fader_quant.json on all 248 faders of PolyComb 10)"""
        o = int(self.mods[mid]['offset'], 16)
        return struct.unpack_from('<II', self.raw, o + 84)


FIXED_ENDS = {52966: (0.0, 10.0, None)}     # DELTA low-pass: the decoder reads no range (10 - value Hz, 0..10)
UNQUANTIZED = {50130}                        # Volume: legacy67_presets.json holds its position unquantized (4 decimals)
_Q17 = None


def quant17():
    global _Q17
    if _Q17 is None:
        _Q17 = {int(k.rsplit('#', 1)[1]): v for k, v in json.load(open(HERE / 'fader_quant17.json')).items()}
    return _Q17


def played(dec, p):
    """a stored record as the old file played it, in its own units (legacy67_presets.json's values): faders quantized
    as quant.quantize does, by the 1.7 table where it has the fader (no grid there: not quantized) and else by the
    record's grid / flag; buttons 0 / 1; lists and switches their entry id; None: not stored"""
    v = p.get('value')
    if v is None:
        return None
    kind, mid = p.get('module_type_name'), p.get('module_object_id')
    if kind == 'Fader' and p.get('value_type_code') == 2:
        lo, hi, step = FIXED_ENDS.get(mid) or dec.endpoints(mid)
        if lo is None or hi is None:
            return v
        norm = min(1.0, max(0.0, v))
        if not step:
            return round(lo + norm * (hi - lo), 6)
        q17 = quant17().get(mid)
        if mid in UNQUANTIZED or (q17 is not None and q17.get('grid') is None):
            return round(lo + norm * (hi - lo), 4)
        grid, flag = (q17['grid'], q17['flag']) if q17 is not None else dec.fader_props(mid)
        val = lo + norm * (hi - lo)
        if flag == 0 and grid:
            g = lo + round(norm * grid) / grid * (hi - lo)
            val = lo + math.floor((g - lo) / step + 1e-6) * step
        else:
            val = lo + math.floor((val - lo) / step + 0.5) * step
        return round(val, 6)
    if kind == 'Button':
        return 1 if v > 0 else 0
    return v


# ── era B': legacy_presets.json entries ───────────────────────────────────────────────────────────────────────────────
LEVELS = [('L5 LFO1 share', ['53107']), ('L4 Voices / new comb macro / Volume / fine', ['47742', '50130', '50177', '51427', '51428']),
          ('L3 POST rndm', ['45633']), ('L2 pitch Q', ['44105', '44170']), ('L1 rndm det', ['42196', '42202'])]


def bprime_entry(p6, p17, s):
    rec = p6.records(s)
    values = {}
    for i in LEG['paths']:
        r = rec.get(int(i))
        ends = p17.endpoints(int(i))
        values[i] = None if r is None else p6.own(r, ends if ends[0] is not None else None)
    values['6990'] = values['7079'] = 1.0      # the Random waves' low-pass (not in PolyComb 6): none
    extras = {}
    for i in LEG['extra_ids']:
        r = rec.get(int(i))
        extras[i] = None if r is None else p6.own(r, FIXED_ENDS.get(int(i)))
    level = next((name for name, keys in LEVELS if any(extras.get(k) is not None for k in keys)), 'L0')
    return dict(name=s.get('container_name') or s['name'], source='PolyComb 6', level=level, values=values, extras=extras,
                tables=p6.tables(s))


# ── eras B / C: legacy67_presets.json entries ─────────────────────────────────────────────────────────────────────────
ENTRIES = {25: ('wholetone', [0, 2, 4, 6, 8, 10, 12]), 51: ('Maj', [4, 8, 11]), 52: ('Maj7', [3, 4, 8, 11]),
           53: ('Maj9', [3, 4, 6, 8, 11]), 55: ('Min7', [2, 4, 7, 11]), 57: ('Santi-1', [4, 6, 7, 11]),
           59: ('Min6', [1, 4, 7, 11]), 68: ('Maj/min7', [4, 6, 7, 11]), 70: ('sus2', [4, 6, 11])}      # (as seen in the 25)
SEQ = {'osc': dict(mode=7201, lists=[59360, 59361, 59362, 59363], keys=[59345, 59347, 59348, 59349], trans=[59350, 59352, 59353, 59354],
                   on=59484, len=59334, beat=59393, div=59410, third=59402, in_q=59374, key_rnd=59377, trns_rnd=59379, trns_q=59385,
                   octave=59503, oct_rnd=66373, sub=64253, gliss=59499),
       'reso': dict(mode=7297, lists=[59710, 59711, 59712, 59713], keys=[59695, 59697, 59698, 59699], trans=[59700, 59702, 59703, 59704],
                    on=59834, len=59684, beat=59743, div=59760, third=59752, in_q=59724, key_rnd=59727, trns_rnd=59729, trns_q=59735,
                    octave=59846, oct_rnd=66384, sub=64267, gliss=59842)}


def seq_of(f, r):
    out = {}
    pv = lambda i: played(f, r[i]) if i in r else None
    for name, ids in SEQ.items():
        if pv(ids['mode']) != 4:
            continue
        if pv(ids['third']):
            raise ValueError('the 1/3 clock button: in no preset converted so far')
        slots = []
        for j in range(4):
            nm, notes = ENTRIES[pv(ids['lists'][j])]
            slots.append(dict(name=nm, notes=list(notes), n=len(notes), key=float(pv(ids['keys'][j])), trans=float(pv(ids['trans'][j])), bypass=False))
        tick = round(max(1, math.floor(3.0 * 2.0 ** pv(ids['beat']) / pv(ids['div']) + 0.5)) / 24.0, 6)
        out[name] = dict(on=pv(ids['on']), len=pv(ids['len']), tick_beats=tick, in_q=pv(ids['in_q']), key_rnd=float(pv(ids['key_rnd'])),
                         trns_rnd=float(pv(ids['trns_rnd'])), trns_q=float(pv(ids['trns_q'])), octave=float(pv(ids['octave'])),
                         oct_rnd=float(pv(ids['oct_rnd'])), sub_octave_voice1=None if pv(ids['sub']) is None else float(pv(ids['sub'])),
                         gliss=pv(ids['gliss']), slots=slots)
    return out


def engine_used(values, era, mw):
    """the engine fields conv_legacy67.convert reads, from the values (rules that reproduce all 44 entries)"""
    g = lambda i, d=None: d if values.get(str(i)) is None else values[str(i)]
    carbon = g(70972)
    v6208 = g(6208)
    return dict(comb='loop6_plain' if carbon is None else ('comb2_6' if carbon else 'loop6_color'),
                colour_lfo1=g(81121, 0.0) if era == 'C' else ('unknown: stored 1.0 is a copy of the LFO1 share; 0 or 1.0'
                                                              if mw.get('color_lfo1') == 'unknown' else 0),
                lfo1_before_saturator=g(53107, 1.0),
                lfo1_pow_exponent=(v6208 if v6208 <= 1 else 1.0 + 99.0 * (v6208 - 1.0)) if mw.get('lfo1_pow_scanner') == 'yes' else 5.0 * v6208,
                lfo1_smoothing_hz=round(1000.0 / g(76161), 3) if mw.get('lfo1_ease') == 'yes' else 82.41,
                lfo2_smoothing_hz=(round(1000.0 / g(78393), 3) if mw.get('lfo2_ease') == 'yes' else
                                   ('unknown: 466.16 or 200' if mw.get('lfo2_ease') == 'unknown' else 466.16)))


def l67_entry(f, s, era, template_key, level=None):
    r = f.records(s)
    t = L67[template_key]
    values = {i: (played(f, r[int(i)]) if int(i) in r else None) for i in t['values']}
    mw = dict(t['made_with'])
    eng = dict(t['engine'])
    eng.update(engine_used(values, era, mw))
    return dict(name=s.get('container_name') or s['name'], era=era, source=t['source'], level=level or t['level'], made_with=mw,
                engine=eng, values=values, seq=seq_of(f, r) if era == 'B' else {})


# ── eras B / C: the PolyComb 10-shaped reader ─────────────────────────────────────────────────────────────────────────
PREFER = {81121}      # B: 106726 / 126985 / 106789 / 122792 carry 81121 = 53107 in every B anchor; C shows 81121


def mid_of(path):
    m = re.search(r'#(\d+)$', path or '')
    return int(m.group(1)) if m else None


class Readers:
    def __init__(self, p10_snaps, files):
        self.p10 = p10_snaps
        self.real = {(s['bank'], s['slot']): s for s in p10_snaps}
        self.files = files
        self._rules = {}

    def anchors(self, era):
        f = self.files[era]
        return [(k, self.real[('2018', int(k.split('/')[1]))], f.find('2018', int(k.split('/')[1]))) for k, e in L67.items() if e['era'] == era]

    def rules(self, era, exclude=None):
        key = (era, exclude)
        if key in self._rules:
            return self._rules[key]
        A = [a for a in self.anchors(era) if a[0] != exclude]
        ref_vals, old_vals = collections.defaultdict(dict), collections.defaultdict(dict)
        for k, ref, old in A:
            for path, v in ref['params'].items():
                if v[0] is not None:
                    ref_vals[path][k] = v
            for p in old['parameters']:
                if p.get('value') is not None and p.get('module_object_id') is not None:
                    old_vals[p['module_object_id']][k] = p['value']
        out, n = {}, len(A)
        for path, rv in ref_vals.items():
            mid = mid_of(path)
            cands = [om for om, ov in old_vals.items() if all(k in ov and abs(rv[k][0] - ov[k]) < 1e-6 for k in rv)]
            distinct = len(set(round(v[0], 6) for v in rv.values()))
            if mid in cands:
                out[path] = ('id', mid)
            elif len(cands) == 1 and set(old_vals[cands[0]]) == set(rv):
                out[path] = ('id', cands[0])
            elif distinct >= 2 and len(cands) == 1:
                out[path] = ('id', cands[0])
            elif distinct >= 2 and len(cands) > 1 and (set(cands) & PREFER):
                out[path] = ('id', sorted(set(cands) & PREFER)[0])
            elif distinct == 1 and len(rv) == n:
                out[path] = ('const', next(iter(rv.values())))
            else:
                out[path] = ('unknown', None)
        self._rules[key] = out
        return out

    def build(self, era, s, exclude=None):
        R = self.rules(era, exclude)
        base = self.p10[0]
        rec = {p.get('module_object_id'): p for p in s['parameters'] if p.get('module_object_id') is not None and p.get('value') is not None}
        params, used = {}, collections.Counter()
        for path, v in base['params'].items():
            kind, x = R.get(path, ('none', None))
            if kind == 'id' and x in rec:
                r = rec[x]
                params[path] = (r['value'], v[1], r.get('raw_value_u32'), v[3]); used['id'] += 1
            elif kind == 'const':
                params[path] = tuple(x); used['const'] += 1
            else:
                params[path] = (None,) + tuple(v[1:]); used[kind if kind != 'id' else 'id-not-stored'] += 1
        effective = []
        for e in base['effective']:
            e2 = dict(e)
            v = params.get(e['hierarchy_path'])
            if v is not None and v[0] is not None:
                cp = e.get('control_properties') or {}
                lo, hi = cp.get('range_endpoint_1'), cp.get('range_endpoint_2')
                e2['value'] = lo + (hi - lo) * v[0] if (e.get('module_type_name') == 'Fader' and v[1] == 2 and lo is not None and hi is not None) else v[0]
                e2['source'] = 'snapshot_override'
            else:
                e2['source'] = 'p10_file'
            effective.append(e2)
        return dict(name=s.get('container_name') or s['name'], bank=s.get('bank_name'), slot=s.get('bank_slot'), params=params,
                    effective=effective), used


def snapshot_of(s):
    params = {}
    for i, p in enumerate(s['parameters']):
        params[p.get('hierarchy_path') or 'u%d' % i] = (p.get('value'), p.get('value_type_code'), p.get('raw_value_u32'), p.get('record_size'))
    return dict(name=s.get('container_name', s['name']), bank=s.get('bank_name'), slot=s.get('bank_slot'), params=params,
                effective=s.get('effective_controls'))


def compact(snap):
    return dict(name=snap['name'], bank=snap['bank'], slot=snap['slot'],
                params={p: [v[0], v[1], v[2]] for p, v in snap['params'].items()},
                effective={e['hierarchy_path']: [e.get('value'), (e.get('control_properties') or {}).get('range_endpoint_1'),
                                                 (e.get('control_properties') or {}).get('range_endpoint_2'),
                                                 (e.get('control_properties') or {}).get('step_or_resolution'), e.get('module_type_name')]
                           for e in snap['effective']})


OLDER_IDS = [36846, 36845, 35483, 35495, 51426, 35575, 36842, 52966, 36839,      # DELTA (+ D>O, D>C, D>P)
             40067, 40070, 40086, 56062,                                         # SubOSC
             63599, 63600, 63601, 63602, 63603, 63604, 63612,                    # Micro Space
             50130,                                                              # Volume
             47742, 131315]                                                      # Voices, the oscillator level's Scanner (16osc only)
OLDER_RANGE = (25959, 31700)                                                     # Compressor / Delay (conv_fx17's ids)


def decode(path, folder):
    out = pathlib.Path(folder) / (path.stem + '.json')
    if not out.exists():
        with open(out, 'w') as f:
            subprocess.run([str(EXTRACTOR), str(path)], stdout=f, check=True)
    return out


def close(a, b, tol=1e-4):
    if isinstance(a, (int, float)) and isinstance(b, (int, float)) and not isinstance(a, bool):
        return abs(a - b) <= tol * max(1.0, abs(b))
    return a == b


def check(dec, readers):
    sys.path.insert(0, str(HERE))
    import common, conv_legacy67
    bad = collections.Counter()
    for k, e in LEG['presets'].items():                       # B'
        if LEG['eras'][k] != "B'":
            continue
        b, sl = k.split('/')
        mine = bprime_entry(dec['p6'], dec['p17'], dec['p6'].find(b, int(sl)))
        for part in ('values', 'extras'):
            bad["B' values"] += sum(1 for i, v in e[part].items() if not close(mine[part][i], v) and not (mine[part][i] is None and v is None))
        bad["B' fields"] += sum(1 for fl in ('name', 'source', 'level') if mine[fl] != e[fl])
        bad["B' tables"] += sum(1 for t in ('osc', 'reso') if [round(x, 5) for x in mine['tables'].get(t, [])] != [round(x, 5) for x in e['tables'].get(t, [])])
    for k, e in L67.items():                                  # B / C
        f = dec['p6' if e['era'] == 'B' else 'p7']
        mine = l67_entry(f, f.find('2018', int(k.split('/')[1])), e['era'], k)
        bad['B/C values'] += sum(1 for i, v in e['values'].items() if not close(mine['values'][i], v, 1e-3) and not (mine['values'][i] is None and v is None))
        for fl in ('comb', 'colour_lfo1', 'lfo1_before_saturator', 'lfo1_pow_exponent', 'lfo1_smoothing_hz', 'lfo2_smoothing_hz'):
            if fl == 'lfo1_pow_exponent' and isinstance(e['engine'][fl], str):
                continue          # (2018/14: saved between the two laws, a hand decision)
            bad['B/C engine'] += 0 if close(mine['engine'][fl], e['engine'][fl], 1e-3) else 1
        bad['B/C seq'] += json.dumps(mine['seq'], sort_keys=True) != json.dumps(e.get('seq') or {}, sort_keys=True)
    for era in ('B', 'C'):                                    # readers, leave one out
        for k, ref, old in readers.anchors(era):
            mine, _ = readers.build(era, old, exclude=k)
            a = conv_legacy67.convert(k, common.Reader(ref, 'neutral')); b = conv_legacy67.convert(k, common.Reader(mine, 'neutral'))
            bad['B/C readers'] += (a['params'] != b['params'] or a['fx'] != b['fx'] or a['gain_dB'] != b['gain_dB'] or a['notes'] != b['notes'])
    print('check: %d B\', %d B / C entries, %d readers; differences: %s' % (
        sum(1 for k in LEG['eras'] if LEG['eras'][k] == "B'" and k in LEG['presets']), len(L67), len(L67), dict(bad)))
    return not any(bad.values())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--decodes', required=True); ap.add_argument('--check', action='store_true')
    ap.add_argument('--out', default=str(HERE / 'added_presets.json'))
    a = ap.parse_args()
    os.makedirs(a.decodes, exist_ok=True)
    dec = {k: Dec(decode(p, a.decodes), p) for k, p in FILES.items()}
    p10 = [snapshot_of(s) for s in dec['p10'].snaps()]
    readers = Readers(p10, {'B': dec['p6'], 'C': dec['p7']})
    if a.check and not check(dec, readers):
        sys.exit('the existing inputs are not reproduced: nothing written')
    leg, l67, era_d, older, snaps, layout = {}, {}, {}, {}, {}, {}
    for slot, bank_name, fk, sbank, sslot, name, era, made_by, pid in ADDED:
        key = '2018/%d' % (slot - 1)
        f = dec[fk]
        layout[key] = dict(name=bank_name, original_name=name, file=FILES[fk].name, bank=sbank, slot=sslot, era=era, made_by=made_by,
                           inventory_preset=pid)
        if era == "B'":
            leg[key] = bprime_entry(f, dec['p17'], f.find_name(sbank, name))
            snaps[key] = dict(name=bank_name, bank='2018', slot=slot - 1, params={}, effective={})
            continue
        s = f.find(sbank, sslot - 1)
        assert (s.get('container_name') or s['name']) == name, (name, s['name'])
        if era in ('B', 'C'):
            tk, level = TEMPLATE[era]
            e = l67_entry(f, s, era, tk, level)
            e['name'] = name
            l67[key] = e
            r, used = readers.build(era, s)
            layout[key]['reader'] = dict(used)
        else:
            r = snapshot_of(s)
            era_d[key] = 'pc16'
            rec = f.records(s)
            vals = {str(i): (played(f, rec[i]) if i in rec else None) for i in OLDER_IDS}
            vals.update({str(i): played(f, rec[i]) for i in sorted(rec) if i and OLDER_RANGE[0] <= i <= OLDER_RANGE[1]})
            older[key] = dict(version='PolyComb 16osc', polyphony=16, values=vals, file=FILES[fk].name)
        r.update(name=bank_name, bank='2018', slot=slot - 1)
        snaps[key] = compact(r)
    doc = ('Presets added to polycombBetaBox bank 2018 (slots 97-111) from other ensemble files, by the inventory '
           '(tools/polycombbeta/inventory/REPORT.md T5; the user\'s decisions of 2026-12-25). Keys "2018/<slot - 1>" '
           '(today\'s file has no such slots). layout: name in the bank, source file / bank / slot (1-based), era, '
           'made-by, inventory preset id. legacy: entries in legacy_presets.json\'s format (era B\': the 1.7 structure '
           'read from PolyComb_6_beta_Espills.ens); legacy67: entries in legacy67_presets.json\'s format (presets: era '
           'B / C; era_d: "pc16"; older: the PolyComb_16osc modules, conv_legacy67.older_modules); snapshots: each '
           'preset\'s reader in common.py\'s format, compact (params {path: [value or null, type, raw]}, effective '
           '{path: [value, lo, hi, step]}): for era B / C PolyComb 10-shaped from the old file (reader_rules), for '
           'PolyComb_16osc its own snapshot (same paths and ranges). Built by convert/extract_added.py.')
    json.dump(dict(_doc=doc, layout=layout, eras={k: v['era'] for k, v in layout.items()},
                   legacy=dict(presets=leg, eras={k: "B'" for k in leg}), legacy67=dict(presets=l67, era_d=era_d, older=older),
                   snapshots=snaps), open(a.out, 'w'), indent=None, separators=(',', ':'))
    print('%d presets -> %s' % (len(layout), a.out))


if __name__ == '__main__':
    main()
