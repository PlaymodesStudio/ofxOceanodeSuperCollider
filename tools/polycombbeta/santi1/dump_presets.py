#!/usr/bin/env python3
"""SANTI_1 (PolycombBox bank): every control that differs from the node's default, per preset.

    python3.14 tools/polycombbeta/santi1/dump_presets.py            # text table
    python3.14 tools/polycombbeta/santi1/dump_presets.py --json OUT # {preset: {key: value}} of the non-default keys

Defaults are read from the node's own source (scPolyComb.cpp `.set(...)` / `vec(...)` and scModulation.cpp for the
LFO / envelope controls), so the table follows the code. Only LFOs below the snapshot's `lfos` count and envelopes
below `envs` are listed (the others do not run). The routing matrix is printed as source -> target = amount, with
the node's legacy range rescale applied when the snapshot has no '@span' param (as scModulation::applyState).
"""
import json, os, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
DATA = pathlib.Path(os.environ.get('OCEANAUDIO_DATA', os.path.expanduser(
    '~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')))
BANK = DATA / 'nodeSnapshots/PolyComb/banks/SANTI_1.json'
CPP = ROOT / 'src/nodes/boxSynths/polyComb/scPolyComb.cpp'
MOD = ROOT / 'src/nodes/boxSynths/shared/scModulation.cpp'
TARGETS = ["Pitch", "FM Amt", "FM Ratio", "Cutoff", "Reso", "Comb Pitch", "Comb Fb", "Comb Mix", "Ring Mix", "Post Cut",
           "Drive", "PW", "Amp", "Pan"]
TARGET_RANGE = [48, 1, 31.9375, 135, 1, 48, 2.2, 1, 1, 135, 30, 0.98, 1, 1]
TARGET_LEGACY = [24, 1, 4, 48, 1, 24, 1, 1, 1, 48, 10, 0.5, 1, 1]
SOURCES = ['LFO%d' % i for i in range(1, 9)] + ['Env%d' % i for i in range(1, 5)] + ['Velocity', 'Random'] + \
          ['Ext%d' % i for i in range(1, 9)] + ['Voice', 'Delta']


def lit(s):
    s = s.strip().rstrip('f')
    if s in ('true', 'false'): return s == 'true'
    try: return float(s)
    except ValueError: return None


def defaults():
    d = {}
    src = CPP.read_text()
    for m in re.finditer(r'\.set\("([^"]+)",\s*(\{[^}]*\}|[^,)]+)', src):
        name, v = m.group(1), m.group(2)
        if v.startswith('{'):
            vals = [lit(x) for x in v.strip('{}').split(',') if x.strip()]
            d[name.replace(' ', '_')] = vals if len(vals) != 1 else vals[0]
        else:
            d[name.replace(' ', '_')] = lit(v)
    for m in re.finditer(r'vec\(\w+,\s*"([^"]+)",\s*([^,]+),', src):
        d[m.group(1).replace(' ', '_')] = lit(m.group(2))
    for pre in ('Osc Map ', 'Comb Map '):
        for m in re.finditer(r'\.set\(pre\s*\+\s*"([^"]+)",\s*(\{[^}]*\}|[^,)]+)', src):
            v = m.group(2)
            key = (pre + m.group(1)).replace(' ', '_')
            d[key] = [lit(x) for x in v.strip('{}').split(',')] if v.startswith('{') else lit(v)
        for m in re.finditer(r'\.set\(pre\s*\+\s*"([^"]+)"\s*,\s*([^,)]+)', src.replace('pre+"', 'pre + "')):
            d.setdefault((pre + m.group(1)).replace(' ', '_'), lit(m.group(2)))
    ms = MOD.read_text()
    for li in range(8):
        L = 'LFO%d_' % (li + 1)
        for m in re.finditer(r'\.set\(L\s*\+\s*"([^"]+)"\s*\+\s*X\s*,\s*([^,)]+)', ms):
            d[L + m.group(1).replace(' ', '_')] = lit(m.group(2))
        for m in re.finditer(r'vec\(\w+\[li\],\s*L\s*\+\s*"([^"]+)"\s*\+\s*X\s*,\s*([^,]+),', ms):
            v = m.group(2)
            d[L + m.group(1).replace(' ', '_')] = float(1 << min(li, 4)) if 'li' in v else lit(v)
        d[L + 'Quantize'] = 32.0; d[L + 'Modulo'] = 32.0
    for e in range(4):
        E = 'Env%d_' % (e + 1)
        for k, v in {'Attack': 0.01, 'Decay': 0.5, 'Sustain': 0.0, 'Release': 0.5, 'Attack_Curve': -4.0, 'Decay_Curve': -4.0,
                     'Release_Curve': -4.0, 'Vel': 0.0, 'Delay': 0.0, 'Hold': 0.0, 'Beats': False}.items():
            d[E + k] = v
    return d


def same(a, b):
    if isinstance(a, list) and len(a) == 1: a = a[0]
    if isinstance(b, list) and len(b) == 1: b = b[0]
    if isinstance(a, bool) or isinstance(b, bool): return bool(a) == bool(b)
    if isinstance(a, (int, float)) and isinstance(b, (int, float)): return abs(float(a) - float(b)) < 1e-6
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    return a == b


def matrix_routes(s):
    m = [float(x) for x in s.get('matrix', [])]
    m = (m + [0.0] * (24 * 14))[:24 * 14]
    params = s.get('params') or []
    if not any(isinstance(p, dict) and p.get('key') == '@span' for p in params):
        for t in range(14):
            if TARGET_LEGACY[t] != TARGET_RANGE[t]:
                k = TARGET_LEGACY[t] / TARGET_RANGE[t]
                for src in range(24): m[src * 14 + t] = max(-1, min(1, m[src * 14 + t] * k))
    bip = None
    for p in params:
        if isinstance(p, dict) and p.get('key') == '@routes': bip = set(p.get('bipolar') or [])
    out = []
    for src in range(24):
        for t in range(14):
            a = m[src * 14 + t]
            if abs(a) > 1e-4:
                b = (src * 14 + t in bip) if bip is not None else src < 8
                out.append((SOURCES[src], TARGETS[t], a, a * TARGET_RANGE[t], b))
    return out


def nondefault(s, d):
    c = s['controls']; nl = int(s.get('lfos', 2)); ne = int(s.get('envs', 1))
    out = {}
    for k in sorted(c):
        mm = re.match(r'LFO(\d)_', k)
        if mm and int(mm.group(1)) > nl: continue
        mm = re.match(r'Env(\d)_', k)
        if mm and int(mm.group(1)) > ne: continue
        if k not in d: out[k] = ('?', c[k]); continue
        if not same(c[k], d[k]): out[k] = (d[k], c[k])
    return out


def main():
    d = defaults()
    bank = json.loads(BANK.read_text())
    res = {}
    for s in bank['slots']:
        nd = nondefault(s, d)
        res[s['name']] = {'voices': s.get('voices'), 'lfos': s.get('lfos'), 'envs': s.get('envs'), 'exts': s.get('exts'),
                          'controls': {k: v[1] for k, v in nd.items()},
                          'defaults': {k: v[0] for k, v in nd.items()},
                          'routes': [list(r) for r in matrix_routes(s)], 'params': s.get('params')}
        if '--json' not in sys.argv:
            print('=' * 100)
            print('%s  voices %s  lfos %s  envs %s  exts %s' % (s['name'], s.get('voices'), s.get('lfos'), s.get('envs'), s.get('exts')))
            for k, (dv, v) in nd.items():
                print('   %-28s %-30s (default %s)' % (k, json.dumps(v)[:60], json.dumps(dv)[:40]))
            for r in matrix_routes(s):
                print('   ROUTE %-8s -> %-10s amount %+.4f (= %+.3f in target units) %s' % (r[0], r[1], r[2], r[3], 'bipolar' if r[4] else 'unipolar'))
            if s.get('params'): print('   PARAMS', json.dumps(s['params']))
    if '--json' in sys.argv:
        pathlib.Path(sys.argv[sys.argv.index('--json') + 1]).write_text(json.dumps(res, indent=1))


if __name__ == '__main__':
    main()
