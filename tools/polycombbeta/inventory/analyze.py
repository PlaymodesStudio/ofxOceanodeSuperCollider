#!/usr/bin/env python3
"""Stage 2 of the inventory: structure families, preset identity, provenance, Beta-bank duplicates.

    analyze.py TABLE.pkl OUT_DIR

Reads load.py's table. Writes OUT_DIR/inventory.json (one record per snapshot) and OUT_DIR/analysis.pkl (for
report.py). The rules (see REPORT.md, "Method"):
  - keys: snapshot ids (local ids), values: the stored word (fader 0..1 position, list / switch entry id), which is
    what a copy of a snapshot keeps when its ensemble changes;
  - PolyComb snapshot: stores >= 12 of the synth's snapshot ids common to 1.7, 10 and 2025 (others are snapshots of
    other instruments in the same ensemble: sequencers, OSC receivers, effects);
  - same preset: equal on every shared stored id, sharing >= 60 % of the smaller one's stored ids and >= 25 ids;
  - edited variant: shares as much, differs on 1 .. max(4, 12 %) of the shared ids (by more than half a step);
  - made-by version: the structure family whose control set explains the stored set (stores >= 85 % of what that
    family and the carrying file have in common, and <= 3 ids the family lacks); oldest carrying file bounds it.
"""
import collections, json, math, os, pickle, re, sys
import numpy as np

T = pickle.load(open(sys.argv[1], 'rb'))
OUT = sys.argv[2]
os.makedirs(OUT, exist_ok=True)
table, files = T['table'], T['files']
byname = {v['name']: k for k, v in files.items()}
def fid(name):
    return byname[name]

F10 = fid('PolyComb_10_espills_quad_24_cristalls.ens')
F17 = fid('PolyComb_1.7.ens')
F25 = fid('POLYCOMB_2025.ens')
BETA_BANKS = ('SELECTED', 'Bank 2', '2018')

# ── control keys: (snapshot id, signature) ──
# A snapshot id names the same control across copies of an instrument, but the 2019+ ensembles reuse ids for new
# controls (POLY LFO3 / CT VOLUME / SPAT ... share ids between newlfo versions). So a control is keyed by its id AND
# its signature (type, panel label, range, step): different meanings never compare. Records decoded without a path
# (4osc_sonificator: object ids unresolved) borrow the signature the id has in the 2018 ensembles (Instrument#5).
sigmap = collections.defaultdict(collections.Counter)
lab = collections.defaultdict(collections.Counter)
for r in table:
    for k, v in r['stored'].items():
        if v[4] is not None and r['instrument'] == 'Instrument#5':
            sigmap[k][v[4]] += 1
SIGMAP = {k: c.most_common(1)[0][0] for k, c in sigmap.items()}
def ckey(sid, sig):
    return (sid, sig if sig is not None else SIGMAP.get(sid))
for r in table:
    r['stored'] = {ckey(k, v[4]): v for k, v in r['stored'].items()}
    r['sids'] = [ckey(k, g) for k, g in r['sids']]
    for k, v in r['stored'].items():
        if v[3]:
            tail = '/'.join(re.sub(r'#\d+', '', v[3]).split('/')[-2:])
            lab[k][tail + (' "%s"' % k[1][1] if k[1] and k[1][1] else '')] += 1
LABEL = {k: c.most_common(1)[0][0] for k, c in lab.items()}
for k in {k for r in table for k in r['stored']} - set(LABEL):
    LABEL[k] = 'id %d %s' % (k[0], k[1][0] if k[1] else '?')

def sidset(f):
    s = set()
    for r in table:
        if r['file'] == f:
            s |= set(r['sids'])
    return s

# PolyComb core ids: present in 1.7, 10 and 2025 synth snapshots
core = None
for f in (F17, F10, F25):
    ids = collections.Counter()
    n = 0
    for r in table:
        if r['file'] == f and len(r['stored']) > 20:
            n += 1
            ids.update(r['stored'].keys())
    s = {k for k, c in ids.items() if c > 0.5 * n}
    core = s if core is None else core & s
CORE = core
for r in table:
    r['polycomb'] = len(CORE & set(r['stored'])) >= 12

# ── structure family per file: control snapshot-id set of its PolyComb instrument(s) ──
ctl = {}
for f in files:
    s = collections.Counter()
    n = 0
    for r in table:
        if r['file'] == f and r['polycomb']:
            s.update(set(r['sids']))
            n += 1
    ctl[f] = frozenset(k for k, c in s.items() if c >= 0.5 * n) if n else frozenset()

def jac(a, b):
    return len(a & b) / max(1, len(a | b))

def date(f):
    return files[f]['mtimes'][0]

order = sorted(files, key=lambda f: (date(f) if f != F17 else '2000', files[f]['name']))
fam, famrep = {}, []
for f in order:
    if not ctl[f]:
        fam[f] = None
        continue
    for k, rep in enumerate(famrep):
        if ctl[f] == ctl[rep]:
            fam[f] = k
            break
    else:
        fam[f] = len(famrep)
        famrep.append(f)
FAMS = []
for k, rep in enumerate(famrep):
    mem = [f for f in order if fam.get(f) == k]
    FAMS.append(dict(id=k, rep=rep, members=mem, n_ctl=len(ctl[rep]), first=min(date(f) for f in mem)))
# family chronology (1.7 first; real file dates otherwise)
FAMORDER = sorted(range(len(FAMS)), key=lambda k: ('2000' if F17 in FAMS[k]['members'] else FAMS[k]['first']))
for k in range(len(FAMS)):
    prev = [j for j in FAMORDER[:FAMORDER.index(k)]]
    best = max(prev, key=lambda j: jac(ctl[FAMS[j]['rep']], ctl[FAMS[k]['rep']]), default=None)
    FAMS[k]['parent'] = best
    FAMS[k]['parent_jaccard'] = round(jac(ctl[FAMS[best]['rep']], ctl[FAMS[k]['rep']]), 3) if best is not None else None
    a = ctl[FAMS[k]['rep']]
    b = ctl[FAMS[best]['rep']] if best is not None else frozenset()
    FAMS[k]['added'] = sorted(a - b)
    FAMS[k]['removed'] = sorted(b - a)

# ── preset identity ──
P = [r for r in table if r['polycomb']]
for n, r in enumerate(P):
    r['n'] = n
def nname(x):
    return re.sub(r'\s+', ' ', (x or '').strip().lower())
content = {}
for r in P:
    # identical stored words AND the same name: a copy. (Identical words under different names happen when a later
    # ensemble dropped the controls that told them apart: LULLABY / OBOES / ENO in the 2019 Cyclo files store 58 ids.)
    r['full'] = len(r['stored']) >= 0.6 * max(1, len(ctl[r['file']]))
    key = (frozenset((k, v[0]) for k, v in r['stored'].items()), nname(r['raw_name'] or r['name']))
    content.setdefault(key, []).append(r['n'])
U = list(content.values())                                   # groups of byte-identical snapshots
urep = [P[g[0]] for g in U]
SIDS = sorted({k for r in urep for k in r['stored']}, key=repr)
col = {k: i for i, k in enumerate(SIDS)}
M = np.full((len(urep), len(SIDS)), np.nan, dtype=np.float64)
for i, r in enumerate(urep):
    for k, v in r['stored'].items():
        M[i, col[k]] = v[1]
TOL = 0.5 / 127                     # half a step of the 0..1 grid (lists / switches: entry ids, any change counts)
present = ~np.isnan(M)
nst = present.sum(1)
freq = present.mean(0)
FCOLS = [j for j in range(len(SIDS)) if freq[j] >= 0.05]
Mz = np.nan_to_num(M, nan=-9.0)

def compare(i, j):
    """(shared stored ids, ids that differ by more than TOL) on every stored id."""
    a, b = urep[i]['stored'], urep[j]['stored']
    ks = set(a) & set(b)
    return len(ks), sum(1 for k in ks if abs(a[k][1] - b[k][1]) > TOL)

unames = [{nname(P[n]['raw_name'] or P[n]['name']) for n in g} for g in U]
same, variant, indist = [], [], []
Bk = 128
pf = present[:, FCOLS].astype(np.float32)
for a0 in range(0, len(urep), Bk):
    a1 = min(len(urep), a0 + Bk)
    common = pf[a0:a1] @ pf.T
    diffs = np.zeros(common.shape, dtype=np.int32)
    for j in FCOLS:
        pa = present[a0:a1, j]
        if not pa.any():
            continue
        diffs += (np.abs(Mz[a0:a1, j][:, None] - Mz[:, j][None, :]) > TOL) & pa[:, None] & present[:, j][None, :]
    for ii in range(a1 - a0):
        i = a0 + ii
        mn = np.minimum(nst[i], nst)
        cand = (common[ii] >= 20) & (common[ii] >= 0.5 * mn) & (diffs[ii] <= np.maximum(4, 0.12 * common[ii]))
        cand[:i + 1] = False
        for j in np.nonzero(cand)[0]:
            j = int(j)
            c, d = compare(i, j)
            if c < 25 or c < 0.6 * min(nst[i], nst[j]):
                continue
            if d == 0 and (unames[i] & unames[j] or (c >= 0.8 * max(nst[i], nst[j]) and urep[i]['full'] and urep[j]['full'])):
                same.append((i, j))
            elif d == 0:
                indist.append((i, j, c))
            elif d <= max(4, 0.12 * c):
                variant.append((i, j, d, c))
# union "same"
par = list(range(len(urep)))
def find(x):
    while par[x] != x:
        par[x] = par[par[x]]
        x = par[x]
    return x
for i, j in same:
    par[find(i)] = find(j)
groups = collections.defaultdict(list)
for i in range(len(urep)):
    groups[find(i)].append(i)
pid_of_u = {}
PRESETS = []
for g in groups.values():
    k = len(PRESETS)
    for i in g:
        pid_of_u[i] = k
    PRESETS.append(dict(id=k, u=g))
for ui, g in enumerate(U):
    for n in g:
        P[n]['pid'] = pid_of_u[ui]
        P[n]['u'] = ui
# variants between presets (closest kept)
VAR = collections.defaultdict(dict)
for i, j, d, c in variant:
    a, b = pid_of_u[i], pid_of_u[j]
    if a == b:
        continue
    for x, y in ((a, b), (b, a)):
        if y not in VAR[x] or VAR[x][y][0] > d:
            VAR[x][y] = (d, c, i, j) if x == a else (d, c, j, i)

def diff_detail(ui, uj, top=4):
    """controls that differ between two distinct contents: [(label, sid, value a, value b)] (normalized / entry)."""
    a, b = urep[ui]['stored'], urep[uj]['stored']
    out = []
    for k in set(a) & set(b):
        if abs(a[k][1] - b[k][1]) > TOL:
            out.append((LABEL.get(k, '?'), k, round(a[k][1], 4), round(b[k][1], 4)))
    out.sort(key=lambda x: -abs(x[2] - x[3]))
    return out[:top], len(out)

# ── per preset: occurrences, names, earliest file, Beta membership ──
for pr in PRESETS:
    occ = [r for r in P if r['pid'] == pr['id']]
    pr['occ'] = occ
    pr['files'] = sorted({r['file'] for r in occ}, key=lambda f: (date(f) if f != F17 else '2000'))
    pr['names'] = collections.Counter((r['raw_name'] or r['name']) for r in occ)
    pr['beta'] = sorted({(r['bank'], r['slot']) for r in occ if r['file'] == F10 and r['bank'] in BETA_BANKS})
    pr['nstored'] = max(len(r['stored']) for r in occ)

# made-by. Snapshot ids are stable inside a lineage, so this part compares plain ids.
#   1. oldest file carrying the preset (1.7 counts as the oldest file of all);
#   2. if its copy there is FULL (stores >= 85 % of that file's controls) -> made by that file's family;
#   3. else (a copy carried from an older version) -> the latest OLDER family whose control set explains the stored
#      ids (stores >= 85 % of what that family and the carrying file share, <= 5 ids that family lacks), else
#      "older than <family>, a version not on disk".
ctlp = {f: frozenset(k[0] for k in c) for f, c in ctl.items()}
def fdate(f):
    return '2000' if f == F17 else date(f)
for pr in PRESETS:
    first = pr['files'][0]
    copy = max((r for r in pr['occ'] if r['file'] == first), key=lambda r: len(r['stored']))
    S = {k[0] for k in copy['stored']}
    frac = len(S) / max(1, len(ctlp[first]))
    pr['first_file'] = first
    pr['first_frac'] = round(frac, 3)
    kf = fam.get(first)
    if first == F17:
        pr['made'], pr['made_conf'], pr['made_how'] = kf, 'high', 'stored in PolyComb 1.7'
    elif frac >= 0.85:
        pr['made'], pr['made_conf'], pr['made_how'] = kf, 'high', 'full copy in the oldest carrying file'
    else:
        best = None
        for k in FAMORDER:
            rep = FAMS[k]['rep']
            if fdate(rep) >= fdate(first) or k == kf:
                continue
            C = ctlp[rep]
            want = C & ctlp[first]
            cov = len(S & want) / max(1, len(want))
            extra = len(S - C)
            if cov >= 0.85 and extra <= 5:
                best = (k, cov, extra)
        if best:
            pr['made'], pr['made_conf'], pr['made_how'] = best[0], 'medium', 'stored ids fit an older family (cov %.2f, %d extra)' % best[1:]
        else:
            pr['made'], pr['made_conf'], pr['made_how'] = None, 'low', 'partial copy (%.0f %% of %s): older than that family, version not on disk' % (100 * frac, files[first]['name'])

pickle.dump(dict(INDIST=indist, unames=unames, FAMS=FAMS, FAMORDER=FAMORDER, fam=fam, ctl=ctl, PRESETS=PRESETS, VAR=dict(VAR), U=U, urep=urep,
                 P=P, LABEL=LABEL, CORE=CORE, table=table, files=files, F10=F10, F17=F17, F25=F25),
            open(os.path.join(OUT, 'analysis.pkl'), 'wb'))
print('snapshots', len(table), 'polycomb', len(P), 'distinct contents', len(U), 'presets', len(PRESETS),
      'families', len(FAMS), 'same pairs', len(same), 'variant pairs', len(variant))
