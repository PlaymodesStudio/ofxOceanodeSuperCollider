#!/usr/bin/env python3
"""Stage 1 of the inventory: every PolyComb SYNTH state of every distinct file, from the raw reader (raw.py).

    load2.py FILES.json XDIR RAWDIR OUT.pkl

FILES.json: [{path, size, alloc, local, mtime, sha1}] for every copy found (placeholders included, local false).
XDIR: compact extracts x_<sha10>.json (extract.py), RAWDIR: raw_<sha10>.pkl (raw.py).

Synth instrument(s) of a file: the top-level instrument with the most states of >= 20 records. PolyComb_4osc_sonificator*
hold THREE PolyComb instruments, each with its own copy of the banks (SELECTED .. 2018), plus ensemble snapshots
("Espills") holding one state per instrument in instrument order: there the instrument is the bank block (nearest
SELECTED header) for instrument snapshots and the order of the big runs inside the DSIN entry for ensemble ones.
Companions: the other instrument states of the same ensemble entry (Harmony, sequencer, effects).
Per sid: path / type / range / step from the extract (synth instrument preferred: overlapping ids in multi-instrument
files are mapped by the extractor onto other instruments).
"""
import bisect, collections, json, os, pickle, re, sys


def strip(p):
    return re.sub(r'#\d+', '', p) if p else p


def sidinfo(x, inst):
    """{sid: dict(path, type, label, lo, hi, step)} for the synth instrument (others as fallback)."""
    ctl = x.get('controls', {})
    c = collections.defaultdict(collections.Counter)
    for s in x.get('snapshots', []):
        for p in s['params']:
            if p[0] and p[1] is not None:
                c[p[1]][(p[0], p[7], p[8])] += 1
    out = {}
    for sid, cc in c.items():
        own = [k for k in cc if inst and k[0].split('/')[1] == inst]
        path, t, lab = max(own or cc, key=lambda k: cc[k])
        cp = ctl.get(path) or {}
        out[sid] = dict(path=strip(path), type=t, label=lab, lo=cp.get('lo'), hi=cp.get('hi'), step=cp.get('step'),
                        foreign=not own and inst is not None)
    return out


def main():
    files = json.load(open(sys.argv[1]))
    xdir, rdir, outp = sys.argv[2:5]
    copies = collections.defaultdict(list)
    for r in files:
        if r.get('sha1'):
            copies[r['sha1'][:10]].append(r)
    table, finfo = [], {}
    for fid in sorted(copies):
        rp = os.path.join(rdir, 'raw_%s.pkl' % fid)
        xp = os.path.join(xdir, 'x_%s.json' % fid)
        if copies[fid][0]['path'].endswith('.ssf'):
            xp = os.path.join(rdir, 'x_ssf_stub.json')      # a snapshot bank file: no structure to extract
        if not os.path.exists(rp) or not os.path.exists(xp):
            print('missing raw/extract', fid, copies[fid][0]['path'])
            continue
        R = pickle.load(open(rp, 'rb'))
        x = json.load(open(xp))
        big = [s for s in R['states'] if s['n'] >= 20]
        cnt = collections.Counter(s['instrument'] for s in big)
        main_inst = cnt.most_common(1)[0][0] if cnt else None
        banks = R['banks']
        sel = [b[0] for b in banks if b[1] == 'SELECTED']
        multi = len(sel) > 1 or copies[fid][0]['path'].endswith('.ssf')
        # instrument tag per state
        by_entry = collections.defaultdict(list)
        for s in R['states']:
            if s['entry'] is not None:
                by_entry[s['entry']].append(s)
        def tag(s):
            if not multi:
                return s['instrument'] if s['instrument'] == main_inst and s['n'] >= 20 else None
            if s['n'] < 200:
                return None
            if s['scope'] == 'ensemble':
                order = [t for t in by_entry[s['entry']] if t['n'] >= 200]
                return 'synth%d' % (order.index(s) + 1)
            bo = s['bank_offset']
            k = min(range(len(sel)), key=lambda i: abs(sel[i] - bo))
            # a bank header just before a SELECTED header (Bank 1 of the next instrument) belongs to that block
            return 'synth%d' % (k + 1)
        si = sidinfo(x, main_inst if not multi else None)
        # bank-local slot: the raw slot table when present, else order of appearance in the bank
        seen = collections.Counter()
        n_synth = 0
        # the extractor's own name for a state (the decoder bug check): its snapshot record nearest the state
        xo = sorted((int(e['offset'], 16), e) for e in x.get('snapshots', []) if e.get('offset'))
        xoffs = [o for o, e in xo]
        def decoded(off):
            k = bisect.bisect_left(xoffs, off)
            best = min((j for j in (k - 1, k) if 0 <= j < len(xo)), key=lambda j: abs(xoffs[j] - off), default=None)
            if best is None or abs(xoffs[best] - off) > 400:
                return None
            return xo[best][1].get('name')
        for s in R['states']:
            t = tag(s)
            if t is None:
                continue
            key = (t, s['bank_offset'])
            order = seen[key]
            seen[key] += 1
            words = {k: v for k, v in s['rec'].items() if v[0] == 40}
            empty = sorted(k for k, v in s['rec'].items() if v[0] == 32)
            comp = []
            if s['entry'] is not None and s['scope'] == 'ensemble':
                for t2 in by_entry[s['entry']]:
                    if t2 is s or (multi and t2['n'] >= 200) or (not multi and t2['instrument'] == main_inst):
                        continue
                    comp.append(dict(instrument=t2['instrument'], n=t2['n'],
                                     words={k: v for k, v in t2['rec'].items() if v[0] == 40}))
            table.append(dict(file=fid, inst=t, bank=s['bank'], bank_offset=s['bank_offset'],
                              slot=s['slot'] if s['slot'] is not None else order, order=order,
                              raw_name=s['raw_name'], dec_name=decoded(s['offset']), cont=s['cont'], inner=s['inner'], scope=s['scope'],
                              offset=s['offset'], entry=s['entry'], words=words, empty=empty, comp=comp))
            n_synth += 1
        cps = copies[fid]
        finfo[fid] = dict(sha1=R['meta']['sha1'], name=os.path.basename(cps[0]['path']), size=R['meta']['size'],
                          paths=[c['path'] for c in cps], mtimes=sorted(c['mtime'] for c in cps),
                          main_inst=main_inst, multi=multi, banks=banks, sidinfo=si,
                          instruments=x.get('instruments'), io=x.get('io'),
                          macros=sorted(set(m for m in x.get('macros', []) if m)),
                          controls=x.get('controls', {}),
                          n_states=len(R['states']), n_synth=n_synth, n_raw_names=len(R['names']),
                          n_extract_snaps=len(x.get('snapshots', [])), decode_error=x['meta'].get('decode_error'))
        print('%-50s %-18s synth states %4d (extract %4d snapshots, %4d raw names)' % (
            finfo[fid]['name'][:50], main_inst if not multi else 'x%d' % len(sel), n_synth,
            finfo[fid]['n_extract_snaps'], finfo[fid]['n_raw_names']))
    pickle.dump(dict(table=table, files=finfo), open(outp, 'wb'), protocol=4)


if __name__ == '__main__':
    main()
