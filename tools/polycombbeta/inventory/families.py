#!/usr/bin/env python3
"""Structure families of the PolyComb files, and the version each preset was made with.

    families.py AN.pkl VOICES.json OUT.pkl

Structure of a carrier = its control KEYS (analyze2's canonical keys of every snapshot record, stored or empty: a
snapshot has one record per control of the instrument), plus the extract's control paths (type, range, step) and
macro tree. Carriers are taken in date order; a carrier joins the family of an earlier one when their key sets
agree at Jaccard >= 0.97 and they have the same polyphony and the same number of synth outputs; else it starts a new
family. Families are named after their first file.

Made-by version of a preset (the version that STORED it, not the file that carries it), from its oldest copy:
  - copy in PolyComb 1.7, or a FULL copy (stores >= 85 % of its carrier's keys): that carrier's family (high);
  - a partial copy: the stored keys are the controls that existed when it was stored (an empty 32-byte record = the
    control did not exist yet). The latest earlier family whose key set explains the stored keys (stores >= 85 % of
    what that family and the carrier have in common, <= 5 stored keys the family lacks) (medium);
  - none fits: 'older than <carrier family>, a version not on disk' (low).
"""
import collections, json, os, pickle, re, sys

A = pickle.load(open(sys.argv[1], 'rb'))
V = json.load(open(sys.argv[2]))
table, files, carriers, canon = A['table'], A['files'], A['carriers'], A['canon']
F10 = A['F10']
ONE7 = A['ONE_SEVEN_DATE']


def fdate(f):
    return ONE7 if files[f]['name'] == 'PolyComb_1.7.ens' else files[f]['mtimes'][0]


def strip(p):
    return re.sub(r'#\d+', '', p) if p else p


# ── per carrier: keys, structure, voices, outputs ──
CI = {}
for c, rows in carriers.items():
    f, inst = c.split(':')
    keys = {canon[(c, s)] for i in rows for s in list(table[i]['words']) + table[i]['empty']}
    fi = files[f]
    ins = [i['path'].lstrip('/') for i in (fi.get('instruments') or [])]
    ctl = fi.get('controls') or {}
    per = collections.Counter(p.split('/')[1] for p in ctl if p.count('/') >= 1)
    if inst == 'synth':
        big = [i for i in ins if per.get(i, 0) >= 200]
        inames = big
    else:
        inames = [inst] if inst and inst != 'None' else []
    first = inames[0] if inames else None
    sig = frozenset((strip(p).split('/', 2)[-1], v.get('type'), v.get('lo'), v.get('hi'), v.get('step'))
                    for p, v in ctl.items() if first and p.split('/')[1] == first)
    macros = frozenset(strip(m).split('/', 2)[-1] for m in fi.get('macros', []) if first and m.split('/')[1] == first)
    vo = V.get(f, {}).get('instruments', {})
    voices = sorted({(vo.get(i.split('#')[1]) or {}).get('voices') for i in inames} - {None})
    io = (fi.get('io') or {}).get('instruments') or {}
    outs = sorted({(io.get('/' + i) or {}).get('Out') for i in inames} - {None})
    CI[c] = dict(file=f, name=fi['name'], date=fdate(f), keys=keys, sig=sig, macros=macros, instruments=inames,
                 voices=voices, outs=outs, n_states=len(rows), n_keys=len(keys))


def jac(a, b):
    return len(a & b) / max(1, len(a | b))


order = sorted(CI, key=lambda c: (CI[c]['date'], c))
FAM, fam_of = [], {}
for c in order:
    best = None
    for k, fm in enumerate(FAM):
        r = fm['rep']
        j = jac(CI[c]['keys'], CI[r]['keys'])
        if j >= 0.97 and CI[c]['voices'] == CI[r]['voices'] and CI[c]['outs'] == CI[r]['outs']:
            if best is None or j > best[1]:
                best = (k, j)
    if best:
        fam_of[c] = best[0]
        FAM[best[0]]['members'].append(c)
    else:
        fam_of[c] = len(FAM)
        FAM.append(dict(id=len(FAM), rep=c, members=[c]))
for fm in FAM:
    rep = fm['rep']
    fm['name'] = CI[rep]['name'].replace('.ens', '').replace('.ssf', '')
    fm['date'] = CI[rep]['date']
    fm['keys'] = set().union(*[CI[m]['keys'] for m in fm['members']])
    fm['voices'] = CI[rep]['voices']
    fm['outs'] = CI[rep]['outs']
for fm in FAM:
    rep = fm['rep']
    prev = [g for g in FAM if g['date'] < fm['date'] or (g['date'] == fm['date'] and g['id'] < fm['id'])]
    par = max(prev, key=lambda g: jac(CI[g['rep']]['keys'], CI[rep]['keys']), default=None)
    fm['parent'] = par['id'] if par else None
    if par:
        a, b = CI[rep], CI[par['rep']]
        fm['parent_jaccard'] = round(jac(a['keys'], b['keys']), 3)
        fm['keys_added'] = len(a['keys'] - b['keys'])
        fm['keys_removed'] = len(b['keys'] - a['keys'])
        fm['macros_added'] = sorted(m for m in a['macros'] - b['macros'] if m.count('/') <= 2)[:40]
        fm['macros_removed'] = sorted(m for m in b['macros'] - a['macros'] if m.count('/') <= 2)[:40]
        fm['sig_jaccard'] = round(jac(a['sig'], b['sig']), 3) if a['sig'] and b['sig'] else None

# ── made-by version per preset ──
PRESETS = A['PRESETS']
famkeys = {fm['id']: fm['keys'] for fm in FAM}
for pr in PRESETS:
    occ = pr['occ']
    first = min(occ, key=lambda i: (CI[table[i]['cid']]['date'], -table[i]['nstored']))
    c0 = table[first]['cid']
    copy = max((i for i in occ if table[i]['cid'] == c0), key=lambda i: table[i]['nstored'])
    S = set(table[copy]['cw'])
    frac = len(S) / max(1, CI[c0]['n_keys'])
    k0 = fam_of[c0]
    pr['first_carrier'] = c0
    pr['first_frac'] = round(frac, 3)
    if CI[c0]['name'] == 'PolyComb_1.7.ens':
        pr['made'], pr['made_conf'], pr['made_how'] = k0, 'high', 'stored in PolyComb 1.7'
    elif frac >= 0.85:
        pr['made'], pr['made_conf'], pr['made_how'] = k0, 'high', 'full copy (%.0f %% of the keys) in its oldest carrier' % (100 * frac)
    else:
        best = None
        for fm in sorted(FAM, key=lambda g: g['date']):
            if fm['date'] > CI[c0]['date'] or fm['id'] == k0:
                continue
            C = famkeys[fm['id']]
            want = C & CI[c0]['keys']
            if len(want) < 20:
                continue
            cov = len(S & want) / len(want)
            extra = len(S - C)
            if cov >= 0.85 and extra <= 5:
                best = (fm['id'], cov, extra)
        if best:
            pr['made'], pr['made_conf'] = best[0], 'medium'
            pr['made_how'] = 'partial copy (%.0f %%) in %s; stored keys fit %s (cov %.2f, %d extra)' % (
                100 * frac, CI[c0]['name'], FAM[best[0]]['name'], best[1], best[2])
        else:
            pr['made'], pr['made_conf'] = None, 'low'
            pr['made_how'] = 'partial copy (%.0f %% of the keys) in %s: stored before that family, no version on disk fits' % (
                100 * frac, CI[c0]['name'])
            pr['made_older_than'] = k0

MADE = {pr['id']: {k: pr.get(k) for k in ('made', 'made_conf', 'made_how', 'made_older_than', 'first_carrier', 'first_frac')}
        for pr in PRESETS}
pickle.dump(dict(CI=CI, FAM=FAM, fam_of=fam_of, MADE=MADE), open(sys.argv[3], 'wb'), protocol=4)
for fm in FAM:
    print('F%-2d %-46s %s voices %-6s outs %-6s keys %4d members %2d parent %s j=%s +%s -%s' % (
        fm['id'], fm['name'][:46], fm['date'][:10], fm['voices'], fm['outs'], len(fm['keys']), len(fm['members']),
        fm['parent'], fm.get('parent_jaccard'), fm.get('keys_added'), fm.get('keys_removed')))
    for m in fm['members'][1:]:
        print('       + %s %s' % (CI[m]['name'], CI[m]['date'][:10]))
c = collections.Counter((p['made'], p['made_conf']) for p in PRESETS)
for (k, conf), n in sorted(c.items(), key=lambda x: (str(x[0][0]), x[0][1])):
    print('made by', FAM[k]['name'] if k is not None else '?', conf, n)
