#!/usr/bin/env python3
"""Stage 2 of the inventory: shared control keys, preset identity, Beta duplicates.

    analyze2.py TABLE.pkl OUT.pkl

TABLE.pkl from load2.py. Writes OUT.pkl for families.py / report.py.

1. Carriers: (file, synth instrument); the three instruments of a sonificator file share one carrier (one sid
   space). PolyComb 10 (24 cristalls, the Beta source) is processed first.
2. Shared control keys. A control's snapshot id (sid) is stable inside one instrument lineage, but the 2019+
   instrument (Instrument#143572) re-created most controls (new sids) and some lineages reuse a sid for a new
   control. So every (carrier, sid) is mapped to a canonical key learned from ANCHORS: snapshots with the same bank
   and name in both carriers (the old banks travel from file to file). A sid maps onto a reference carrier's sid
   when their stored words agree on >= 90 % of >= 8 anchors (same sid) or >= 95 % of >= 15 anchors with >= 3
   distinct words and a unique best match (a re-created control carrying the old values by copy-paste). Anchors: same
   bank + name, plus a name unique in both carriers. A sid too few anchors store (old-bank copies store few of a newer
   version's controls) maps to the same sid when its control path and type are the same in both files (or unknown in
   either) and no anchor contradicts it. One key per carrier at most (identity first, then best agreement); unmapped
   sids get a key of their own.
3. Identity: on the shared keys of two states (>= 20 and >= 60 % of the smaller one's stored keys):
     identical = every stored word equal; near = 1..3 keys differ; edited variant = 4 .. 15 % of shared keys differ.
   Byte-identical states with the same name are one content; identical contents join one PRESET when they have
   the same name, or when both are full states (>= 60 % of their carrier's keys) sharing >= 80 % of their keys
   (a renamed copy). Identical but thin, differently named states (a later file dropped the controls that told them
   apart) are only marked 'indistinct'.
"""
import collections, hashlib, json, os, pickle, re, struct, sys
import numpy as np

T = pickle.load(open(sys.argv[1], 'rb'))
OUT = sys.argv[2]
table, files = T['table'], T['files']
F10 = next(f for f, v in files.items() if v['name'] == 'PolyComb_10_espills_quad_24_cristalls.ens')
BETA_BANKS = ('SELECTED', 'Bank 2', '2018')
ONE_SEVEN_DATE = '2017-01-01 00:00'        # PolyComb_1.7.ens is a 2026 download: its own date is not on disk


def nname(x):
    return re.sub(r'\s+', ' ', (x or '').strip().lower())


def fdate(f):
    return ONE_SEVEN_DATE if files[f]['name'] == 'PolyComb_1.7.ens' else files[f]['mtimes'][0]


# ── carriers ──
carriers = collections.OrderedDict()
for i, r in enumerate(table):
    r['i'] = i
    # one sid space per FILE: the three PolyComb instruments of PolyComb_4osc_sonificator* are copies of one
    # instrument (their sid sets agree at 0.94-1.00), and their bank blocks are not always in instrument order
    r['cid'] = '%s:%s' % (r['file'], 'synth' if files[r['file']]['multi'] else r['inst'])
    r['nn'] = nname(r['raw_name'] or r['cont'] or r['dec_name'])
    carriers.setdefault(r['cid'], []).append(i)
corder = sorted(carriers, key=lambda c: (c.split(':')[0] != F10, fdate(c.split(':')[0]), c))


def anchors(ca, cb):
    def idx(c):
        d = collections.defaultdict(list)
        for i in carriers[c]:
            r = table[i]
            if r['nn']:
                d[(r['bank'], r['nn'])].append(i)
        # a name twice in one bank: only when the copies are the same (the sonificator's three instruments)
        return {k: v[0] for k, v in d.items() if len(v) == 1 or all(table[i]['words'] == table[v[0]]['words'] for i in v)}
    a, b = idx(ca), idx(cb)
    ks = sorted(set(a) & set(b))
    out = [(a[k], b[k]) for k in ks]
    # plus a name unique in both carriers whatever its bank (a bank renamed or re-saved: Cyclo -> OCTOBER 2020)
    def byname(c, keyed):
        d = collections.defaultdict(set)
        for (bank, nn), i in keyed.items():
            d[nn].add(i)
        return {n: next(iter(v)) for n, v in d.items() if len(v) == 1}
    na, nb = byname(ca, a), byname(cb, b)
    used_a, used_b = {x for x, y in out}, {y for x, y in out}
    for n in sorted(set(na) & set(nb)):
        if na[n] not in used_a and nb[n] not in used_b:
            out.append((na[n], nb[n]))
    return out


def wordmat(rows, sids):
    col = {s: j for j, s in enumerate(sids)}
    W = np.full((len(rows), len(sids)), -1, dtype=np.int64)
    for n, i in enumerate(rows):
        for s, v in table[i]['words'].items():
            j = col.get(s)
            if j is not None:
                W[n, j] = v[2]
    return W


contradicted = set()


def match(ca, cb, anc):
    """[(sid in ca, sid in cb, agreement, n)] candidate mappings, identity first."""
    ra, rb = [a for a, b in anc], [b for a, b in anc]
    sa = sorted({s for i in ra for s in table[i]['words']})
    sb = sorted({s for i in rb for s in table[i]['words']})
    A, B = wordmat(ra, sa), wordmat(rb, sb)
    pa, pb = A >= 0, B >= 0
    both = pa.T.astype(np.float32) @ pb.astype(np.float32)
    eq = np.zeros(both.shape, dtype=np.int32)
    for j in range(len(sa)):
        eq[j] = ((A[:, j:j + 1] == B) & pa[:, j:j + 1] & pb).sum(0)
    distinct_a = [len(set(A[pa[:, j], j].tolist())) for j in range(len(sa))]
    distinct_b = [len(set(B[pb[:, j], j].tolist())) for j in range(len(sb))]
    colb = {s: j for j, s in enumerate(sb)}
    out = []
    contradicted.clear()
    for j, s in enumerate(sa):
        k = colb.get(s)
        if k is not None and both[j, k] >= 8 and eq[j, k] >= 0.9 * both[j, k]:
            out.append((s, s, eq[j, k] / both[j, k], int(both[j, k]), 'same sid'))
            continue
        if k is not None and both[j, k] >= 8:
            contradicted.add(s)
        if distinct_a[j] < 3:
            continue
        with np.errstate(invalid='ignore', divide='ignore'):
            ag = np.where(both[j] >= 15, eq[j] / np.maximum(both[j], 1), 0)
        for kk in np.argsort(-ag)[:1]:
            if ag[kk] >= 0.95 and distinct_b[kk] >= 3:
                second = np.sort(ag)[-2] if len(ag) > 1 else 0
                if second < ag[kk] - 0.05 or sb[kk] == s:
                    out.append((s, sb[kk], float(ag[kk]), int(both[j, kk]), 'carried'))
    return out


def content_anchors(ca, cb):
    ra, rb = carriers[ca], carriers[cb]
    sids = sorted({s for i in ra for s in table[i]['words']} & {s for i in rb for s in table[i]['words']})
    if len(sids) < 30:
        return []
    A, B = wordmat(ra, sids), wordmat(rb, sids)
    pa, pb = A >= 0, B >= 0
    both = pa.astype(np.float32) @ pb.T.astype(np.float32)
    eq = np.zeros(both.shape, dtype=np.int32)
    for j in range(len(sids)):
        eq += (A[:, j:j + 1] == B[:, j][None, :]) & pa[:, j:j + 1] & pb[:, j][None, :]
    out, usedb = [], set()
    for x in range(len(ra)):
        y = int(np.argmax(eq[x]))
        if both[x, y] >= 30 and eq[x, y] >= 0.97 * both[x, y] and y not in usedb:
            out.append((ra[x], rb[y]))
            usedb.add(y)
    return out


canon = {}          # (cid, sid) -> key
keyinfo = {}        # key -> (cid, sid) where it was introduced
how = {}            # (cid, sid) -> how it was mapped
processed = []
anc_count = {}
for c in corder:
    sids = sorted({s for i in carriers[c] for s in table[i]['words']} | {s for i in carriers[c] for s in table[i]['empty']})
    refs = []
    for p in processed:
        anc = anchors(c, p)
        anc_count[(c, p)] = len(anc)
        if len(anc) >= 15:
            refs.append((len(anc), p, anc))
    if not refs:
        # no shared bank / name with any earlier carrier (project files that dropped the old banks): anchors by
        # content, states equal on >= 97 % of >= 30 shared sids
        for p in processed:
            anc = content_anchors(c, p)
            anc_count[(c, p)] = len(anc)
            if len(anc) >= 15:
                refs.append((len(anc), p, anc))
    if not refs:
        # nothing in common by name or content: same sid AND same control path / type (structure only, unvalidated)
        fc = files[c.split(':')[0]]['sidinfo']
        pathref = []
        for p in processed:
            fp = files[p.split(':')[0]]['sidinfo']
            psids = {s for i in carriers[p] for s in table[i]['words']}
            same = [s for s in sids if s in psids and s in fc and s in fp and fc[s].get('path') and
                    (fc[s]['path'], fc[s]['type']) == (fp[s].get('path'), fp[s].get('type'))]
            if len(same) >= max(60, 0.25 * len(sids)):
                pathref.append((len(same), p, same))
        pathref.sort(key=lambda x: (-x[0], x[1]))
        used = set()
        for n, p, same in pathref[:2]:
            for s in same:
                key = canon.get((p, s))
                if (c, s) not in canon and key is not None and key not in used:
                    canon[(c, s)] = key
                    used.add(key)
                    how[(c, s)] = (p, s, None, 0, 'same sid and path')
        anc_count[(c, 'path')] = [(n, p) for n, p, x in pathref[:2]]
    # the closest relatives: most anchors, and the most recent earlier carriers; PolyComb 10 names most keys
    by_n = sorted(refs, key=lambda x: -x[0])[:3]
    by_date = sorted(refs, key=lambda x: (fdate(x[1].split(':')[0]), x[1]), reverse=True)[:3]
    chosen = []
    for x in by_date + by_n + [x for x in refs if x[1].startswith(F10)]:
        if x not in chosen:
            chosen.append(x)
    used = {canon[(c, s)] for s in sids if (c, s) in canon}
    for n, p, anc in chosen:
        cand = match(c, p, anc)
        cand.sort(key=lambda x: (x[4] != 'same sid', -x[2], -x[3]))
        for s, t, ag, nb, kind in cand:
            if (c, s) in canon:
                continue
            key = canon.get((p, t))
            if key is None or key in used:
                continue
            canon[(c, s)] = key
            used.add(key)
            how[(c, s)] = (p, t, round(ag, 3), nb, kind)
        # the same sid with too few anchors storing it to judge (old-bank copies store few of a newer version's
        # controls): same sid AND same control path / type in both files (or no path known in either), unless the
        # anchors that do store it disagree
        bad = set(contradicted)
        fc, fp = files[c.split(':')[0]]['sidinfo'], files[p.split(':')[0]]['sidinfo']
        psids = {x for i in carriers[p] for x in list(table[i]['words']) + table[i]['empty']}
        if len(psids & set(sids)) >= 0.5 * len(sids):
            for s in sids:
                if (c, s) in canon or s not in psids or s in bad:
                    continue
                pc, pp = (fc.get(s) or {}), (fp.get(s) or {})
                if pc.get('path') and pp.get('path') and (pc['path'], pc.get('type')) != (pp['path'], pp.get('type')):
                    continue
                key = canon.get((p, s))
                if key is None or key in used:
                    continue
                canon[(c, s)] = key
                used.add(key)
                how[(c, s)] = (p, s, None, 0, 'same sid, path (no anchor evidence)')
    # consistency with EVERY earlier carrier sharing anchors: a mapped key whose stored words disagree there on
    # >= 10 % of >= 8 anchors is undone (parallel branches add controls that get the same next free sid: newlfo4
    # and PolyComb_Morph both added a POLY LFO3 after newlfo3, with the same sids and different values)
    undone = 0
    for n, p, anc in refs:
        ra, rb = [a for a, b in anc], [b for a, b in anc]
        mk = [s for s in sids if (c, s) in canon and canon[(c, s)] != (c, s)]
        if not mk:
            break
        keys = [canon[(c, s)] for s in mk]
        pk = {}
        for i in rb:
            for x, v in table[i]['words'].items():
                kk = canon.get((p, x))
                if kk is not None:
                    pk.setdefault(kk, None)
        idx = [j for j, k in enumerate(keys) if k in pk]
        if not idx:
            continue
        A_ = np.full((len(ra), len(idx)), -1, dtype=np.int64)
        B_ = np.full((len(rb), len(idx)), -1, dtype=np.int64)
        kcol = {keys[j]: m for m, j in enumerate(idx)}
        scol = {mk[j]: m for m, j in enumerate(idx)}
        for r_, i in enumerate(ra):
            for x, v in table[i]['words'].items():
                m = scol.get(x)
                if m is not None:
                    A_[r_, m] = v[2]
        for r_, i in enumerate(rb):
            for x, v in table[i]['words'].items():
                m = kcol.get(canon.get((p, x)))
                if m is not None:
                    B_[r_, m] = v[2]
        both_ = ((A_ >= 0) & (B_ >= 0)).sum(0)
        eq_ = ((A_ == B_) & (A_ >= 0)).sum(0)
        for m, j in enumerate(idx):
            if both_[m] >= 8 and eq_[m] < 0.9 * both_[m]:
                s_ = mk[j]
                used.discard(canon[(c, s_)])
                del canon[(c, s_)]
                how[(c, s_)] = (p, None, round(float(eq_[m]) / both_[m], 3), int(both_[m]), 'undone: disagrees with this carrier')
                undone += 1
    for s in sids:
        if (c, s) not in canon:
            key = (c, s)
            canon[(c, s)] = key
            keyinfo[key] = (c, s)
            used.add(key)
    processed.append(c)
    nm = sum(1 for s in sids if canon[(c, s)] != (c, s))
    print('%-62s %4d sids, %4d mapped (%d undone) via %s' % (files[c.split(':')[0]]['name'][:45] + ' ' + c.split(':')[1][-8:], len(sids), nm, undone,
                                                ', '.join('%s(%d)' % (files[p.split(':')[0]]['name'][:22], n) for n, p, a in chosen)))

# ── canonical states ──
KEYS = sorted({k for k in canon.values()}, key=repr)
KCOL = {k: j for j, k in enumerate(KEYS)}


def fval(v):
    size, tc, w = v
    if tc == 2:
        return struct.unpack('<f', struct.pack('<I', w))[0]
    return float(struct.unpack('<i', struct.pack('<I', w))[0])


for r in table:
    r['cw'] = {canon[(r['cid'], s)]: v for s, v in r['words'].items()}
    r['nstored'] = len(r['cw'])
universe = {c: len({canon[(c, s)] for i in rows for s in list(table[i]['words']) + table[i]['empty']}) for c, rows in carriers.items()}
for r in table:
    r['full'] = r['nstored'] >= 0.6 * universe[r['cid']]

# unique contents: same canonical words AND same name
content = collections.OrderedDict()
for r in table:
    key = (frozenset((k, v[2]) for k, v in r['cw'].items()), r['nn'])
    content.setdefault(key, []).append(r['i'])
U = list(content.values())
urep = [table[g[0]] for g in U]
for ui, g in enumerate(U):
    for i in g:
        table[i]['u'] = ui
print('synth states', len(table), 'distinct contents', len(U))

# ── pairwise comparison of distinct contents ──
nU = len(U)
order = sorted(range(nU), key=lambda u: (urep[u]['cid'], u))
W = np.full((nU, len(KEYS)), -1, dtype=np.int64)
for u in range(nU):
    for k, v in urep[u]['cw'].items():
        W[u, KCOL[k]] = v[2]
P = W >= 0
nst = P.sum(1)
freq = P.sum(0)
cols = [j for j in range(len(KEYS)) if freq[j] >= 2]
Pf = P[:, cols].astype(np.float32)
Wc, Pc = W[:, cols], P[:, cols]
pairs = []
BK = 256
for a0 in range(0, nU, BK):
    a1 = min(nU, a0 + BK)
    common = Pf[a0:a1] @ Pf.T
    diff = np.zeros(common.shape, dtype=np.int32)
    present_any = Pc[a0:a1].any(0)
    for jj in np.nonzero(present_any)[0]:
        pa = Pc[a0:a1, jj]
        diff += ((Wc[a0:a1, jj][:, None] != Wc[:, jj][None, :]) & pa[:, None] & Pc[:, jj][None, :])
    for ii in range(a1 - a0):
        i = a0 + ii
        mn = np.minimum(nst[i], nst)
        ok = (common[ii] >= 20) & (common[ii] >= 0.6 * mn) & (diff[ii] <= np.maximum(3, 0.15 * common[ii]))
        ok[:i + 1] = False
        for j in np.nonzero(ok)[0]:
            pairs.append((i, int(j), int(common[ii, j]), int(diff[ii, j])))
print('candidate pairs', len(pairs))


def sidinfo_for(key):
    c, s = keyinfo.get(key, key) if key in keyinfo else key
    return files[c.split(':')[0]]['sidinfo'].get(s, {}) if isinstance(c, str) else {}


def keylabel(key):
    c, s = key
    si = files[c.split(':')[0]]['sidinfo'].get(s) or {}
    p = si.get('path') or ''
    tail = '/'.join(p.split('/')[-2:]) if p else 'sid %d' % s
    return '%s [%s]' % (tail, files[c.split(':')[0]]['name'].replace('.ens', '')[:18] + ' sid %d' % s)


def stepnorm(key):
    c, s = key
    si = files[c.split(':')[0]]['sidinfo'].get(s) or {}
    lo, hi, st = si.get('lo'), si.get('hi'), si.get('step')
    if lo is None or hi is None or not st or hi == lo:
        return None
    return abs(st / (hi - lo))


def detail(i, j):
    a, b = urep[i]['cw'], urep[j]['cw']
    out = []
    for k in set(a) & set(b):
        if a[k][2] != b[k][2]:
            va, vb = fval(a[k]), fval(b[k])
            tc = a[k][1]
            sn = stepnorm(k)
            within = tc == 2 and sn is not None and abs(va - vb) <= 0.5 * sn + 1e-7
            out.append(dict(key=k, label=keylabel(k), a=round(va, 5), b=round(vb, 5), int=tc != 2,
                            delta=round(abs(va - vb), 5), within_step=within))
    out.sort(key=lambda d: (d['within_step'], not d['int'], -d['delta']))
    return out


same, indist, near = [], [], []
for i, j, c, d in pairs:
    ri, rj = urep[i], urep[j]
    samename = ri['nn'] == rj['nn']
    renamed = ri['full'] and rj['full'] and c >= 0.8 * max(nst[i], nst[j])
    if d == 0:
        if samename or renamed:
            same.append((0 if samename else 1, -c, i, j))
        else:
            indist.append((i, j, c))
    else:
        dd = detail(i, j)
        real = [x for x in dd if not x['within_step']]
        if not real and (samename or renamed):
            same.append((2, -c, i, j))      # differences below half a fader step: the same preset re-saved
        else:
            near.append((i, j, c, len(real), dd))

# union, guarded: a cluster's members must agree on every key two of them store (a thin copy identical to two
# different fuller states must not join them), within half a fader step
par = list(range(nU))
cons = {u: dict(urep[u]['cw']) for u in range(nU)}


def find(x):
    while par[x] != x:
        par[x] = par[par[x]]
        x = par[x]
    return x


def agree(a, b):
    if len(a) > len(b):
        a, b = b, a
    for k, v in a.items():
        w = b.get(k)
        if w is None or w[2] == v[2]:
            continue
        sn = stepnorm(k)
        if v[1] == 2 and sn is not None and abs(fval(v) - fval(w)) <= 0.5 * sn + 1e-7:
            continue
        return False
    return True


refused = []
for pri, negc, i, j in sorted(same):
    a, b = find(i), find(j)
    if a == b:
        continue
    if agree(cons[a], cons[b]):
        par[a] = b
        for k, v in cons[a].items():
            cons[b].setdefault(k, v)
        del cons[a]
    else:
        refused.append((i, j))
groups = collections.defaultdict(list)
for u in range(nU):
    groups[find(u)].append(u)
PRESETS = []
pid_of_u = {}
for g in sorted(groups.values(), key=lambda g: min(min(U[u]) for u in g)):
    k = len(PRESETS)
    for u in g:
        pid_of_u[u] = k
    PRESETS.append(dict(id=k, u=g))
for r in table:
    r['pid'] = pid_of_u[r['u']]

# relations between presets (closest kept)
REL = collections.defaultdict(dict)
for i, j, c, nd, dd in near:
    a, b = pid_of_u[i], pid_of_u[j]
    if a == b:
        continue
    kind = 'near' if nd <= 3 else 'variant'
    for x, y, ui, uj in ((a, b, i, j), (b, a, j, i)):
        if y not in REL[x] or REL[x][y]['ndiff'] > nd:
            REL[x][y] = dict(kind=kind, ndiff=nd, shared=c, u=(ui, uj),
                             diffs=[dict(label=d['label'], a=d['a'] if x == a else d['b'], b=d['b'] if x == a else d['a'],
                                         int=d['int'], within_step=d['within_step']) for d in dd[:6]])
IND = collections.defaultdict(dict)
for i, j in refused:
    a, b = pid_of_u[i], pid_of_u[j]
    if a != b:
        c = len(set(urep[i]['cw']) & set(urep[j]['cw']))
        indist.append((i, j, c))
for i, j, c in indist:
    a, b = pid_of_u[i], pid_of_u[j]
    if a != b:
        IND[a][b] = c
        IND[b][a] = c

for pr in PRESETS:
    occ = sorted((i for u in pr['u'] for i in U[u]), key=lambda i: (fdate(table[i]['file']), i))
    pr['occ'] = occ
    pr['files'] = sorted({table[i]['file'] for i in occ}, key=fdate)
    pr['names'] = collections.Counter(table[i]['raw_name'] or table[i]['cont'] for i in occ)
    pr['beta'] = sorted({(table[i]['bank'], table[i]['slot']) for i in occ
                         if table[i]['file'] == F10 and table[i]['bank'] in BETA_BANKS},
                        key=lambda x: (BETA_BANKS.index(x[0]), x[1]))
    pr['nstored'] = max(table[i]['nstored'] for i in occ)
    rep = max(occ, key=lambda i: table[i]['nstored'])
    pr['fp'] = hashlib.sha1(repr(sorted((repr(k), v[2]) for k, v in table[rep]['cw'].items())).encode()).hexdigest()[:12]

pickle.dump(dict(table=table, files=files, carriers=carriers, corder=corder, canon=canon, keyinfo=keyinfo, how=how,
                 U=U, PRESETS=PRESETS, REL=dict(REL), IND=dict(IND), F10=F10, universe=universe,
                 anc_count=anc_count, ONE_SEVEN_DATE=ONE_SEVEN_DATE, refused=refused), open(OUT, 'wb'), protocol=4)
nb = sum(1 for p in PRESETS if p['beta'])
print('presets', len(PRESETS), 'with a Beta slot', nb, 'same pairs', len(same), 'near/variant pairs', len(near),
      'indistinct pairs', len(indist), 'refused merges', len(refused))
