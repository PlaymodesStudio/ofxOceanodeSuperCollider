#!/usr/bin/env python3
"""Imported PolyCombBox presets against the ensemble, by ear's measures: offline renders of the same note.

    import_render_check.py WORK --pair NEW.json:BETA_BANK[:OLD.json[,OLD.json]] [--pair ...]
                           [--every 8 | --slots 0,5,12] [--note 60] [--channels 2] [--bpm 80] [--json OUT.json]

    NEW.json    a bank written by import_ensemble.py
    BETA_BANK   (or report=IMPORT-REPORT.json: the played values of that import as PolycombBetaBox controls, for a
                live state or a bank that is not installed) the polycombBetaBox bank with the same presets in the same slots (SELECTED, "Bank 2", 2018), read
                from the application's nodeSnapshots/PolycombBetaBox/banks: PolycombBetaBox is the exact port of the
                ensemble (within about 0.5 dB of Reaktor on the presets measured) and stands in for it here
    OLD.json    banks of the first importer holding the same presets (matched by name, in order): rendered the same
                way, so the table says where the new import is closer and where it is not

Per preset: level (dB, both channels' power) of each import minus the reference's; the RMS difference of the ten
octave bands (20 Hz .. 20 kHz, the bands within 50 dB of the reference's loudest), with ("bands") and without
("shape") the level difference; how many of the reference's eight strongest pitches are among the import's twelve
strongest (within 0.5 st). The note is held 9 s and measured from 1.5 s to 8.5 s; one render each, the same random
seed: presets with random pitches, pans or LFO phases move by a few dB from one render to the next in BOTH instruments.
The PolyCombBox side is box_render.py's emulation of the node (see there for what it leaves out).
"""
import argparse
import json
import math
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / 'polycombbeta'))
import box_render as br      # noqa: E402

BETA_BANKS = br.APP / 'nodeSnapshots/PolycombBetaBox/banks'


def beta_presets(bank_name):
    """[dict(name, params, fx) or None per slot] of an installed polycombBetaBox bank."""
    import bank
    by = {c['key']: c for c in bank.sound_controls()}
    fx = {c['key'] for c in bank.FX_CONTROLS}
    out = []
    for s in json.loads((BETA_BANKS / (bank_name + '.json')).read_text())['slots']:
        out.append(None if not s else dict(name=s.get('name'), params={by[k]['sc']: v for k, v in s.items() if k in by and by[k]['sc'] != 'bpm'},
                                           fx={k: v for k, v in s.items() if k in fx}))
    return out


def report_presets(path):
    """The reference from an import report instead of a polycombBetaBox bank (a live state has no bank): the played
    values the importer worked from as PolycombBetaBox controls, the effect stages' level correction in its Output Gain."""
    out = {}
    banks = json.loads(pathlib.Path(path).read_text())['banks']
    for rows in banks.values():
        for k, e in enumerate(rows):
            params = dict(e['played'])
            params['outgain'] = params.get('outgain', 0.0) + e.get('fx_gain_dB', 0.0)
            out[e['slot'] if e.get('slot') is not None else k] = dict(name=e['name'], params=params, fx=e.get('fx') or {})
    return [out.get(i) for i in range(max(out) + 1)]


def migrated(slots):
    """Older bank slots as the node recalls them (its own migration of saved controls)."""
    from migration import migrate
    return [dict(slot, controls=controls) for slot, controls in zip(slots, migrate([s['controls'] for s in slots]))]


def compare(x, ref):
    heard = [i for i, b in enumerate(ref['bands']) if b > max(ref['bands']) - 50.0]
    d = [x['bands'][i] - ref['bands'][i] for i in heard]
    mean = sum(d) / len(d)
    top = [p for p, _ in ref['peaks'][:8]]
    mine = [p for p, _ in x['peaks'][:12]]
    found = sum(1 for p in top if any(abs(p - q) <= 0.5 for q in mine))
    return dict(level=round(x['level'] - ref['level'], 1), bands=round(math.sqrt(sum(v * v for v in d) / len(d)), 1),
                shape=round(math.sqrt(sum((v - mean) ** 2 for v in d) / len(d)), 1), pitches='%d/%d' % (found, len(top)), found=found, of=len(top))


def run(pairs, work, every=8, slots=None, note=60.0, channels=2, bpm=80.0, master=0.8):
    rows = []
    for k, pair in enumerate(pairs):
        parts = pair.split(':')
        new = json.loads(pathlib.Path(parts[0]).read_text())['slots']
        beta = report_presets(parts[1][7:]) if parts[1].startswith('report=') else beta_presets(parts[1])
        old_slots = []
        for f in (parts[2].split(',') if len(parts) > 2 else []):
            old_slots += [s for s in json.loads(pathlib.Path(f).read_text())['slots'] if s]
        picks = slots if slots else list(range(0, len(new), every))
        picks = [i for i in picks if i < len(new) and new[i] and i < len(beta) and beta[i]]
        used, olds = set(), []
        for i in picks:
            j = next((j for j, s in enumerate(old_slots) if j not in used and s['name'] == new[i]['name']), None)
            if j is None and len(old_slots) == 1 and len(picks) == 1:
                j = 0                          # one slot against one slot (a live state under another name)
            if j is not None:
                used.add(j)
            olds.append(None if j is None else old_slots[j])
        kw = dict(note=note, channels=channels, bpm=bpm)
        ref = br.render_beta([beta[i] for i in picks], work, name='ref%d' % k, **kw)
        xn = br.render_box([new[i] for i in picks], work, name='new%d' % k, master=master, **kw)
        have = [o for o in olds if o is not None]
        xo = iter(br.render_box(migrated(have), work, name='old%d' % k, master=master, **kw)) if have else iter([])
        for i, r, x, o in zip(picks, ref, xn, olds):
            mr = br.measure(r)
            row = dict(bank=parts[1], slot=i, name=new[i]['name'], note=new[i].get('importNote', ''), ref=mr, new=br.measure(x))
            row['new_vs_ref'] = compare(row['new'], mr)
            if o is not None:
                row['old'] = br.measure(next(xo))
                row['old_vs_ref'] = compare(row['old'], mr)
            rows.append(row)
    return rows


def report(rows):
    print('%-9s %3s %-22s %7s | %-27s | %-27s' % ('bank', '', 'preset', 'ref dB', 'NEW  level  bands shape pitch', 'OLD  level  bands shape pitch'))
    for r in rows:
        f = lambda c: '%+10.1f %6.1f %5.1f %5s' % (c['level'], c['bands'], c['shape'], c['pitches']) if c else '%27s' % '-'
        print('%-9s %3d %-22s %7.1f | %s | %s' % (r['bank'], r['slot'], r['name'][:22], r['ref']['level'], f(r['new_vs_ref']), f(r.get('old_vs_ref'))))
    both = [r for r in rows if 'old_vs_ref' in r and r['ref']['level'] > -80]
    med = lambda v: sorted(v)[len(v) // 2] if v else float('nan')
    for label, sel in (('all', [r for r in rows if r['ref']['level'] > -80]), ('with an old import', both)):
        if not sel:
            continue
        print('\n%s (%d presets; reference above -80 dB):' % (label, len(sel)))
        for key in ('new_vs_ref', 'old_vs_ref'):
            cs = [r[key] for r in sel if key in r]
            if not cs:
                continue
            print('  %s  |level| median %.1f dB, within 3 dB: %d/%d, within 6 dB: %d/%d;  bands median %.1f dB;  shape median %.1f dB;  pitches %d/%d'
                  % (key[:3].upper(), med([abs(c['level']) for c in cs]), sum(1 for c in cs if abs(c['level']) <= 3), len(cs),
                     sum(1 for c in cs if abs(c['level']) <= 6), len(cs), med([c['bands'] for c in cs]), med([c['shape'] for c in cs]),
                     sum(c['found'] for c in cs), sum(c['of'] for c in cs)))
    if both:
        def closer(k):
            return (sum(1 for r in both if abs(r['new_vs_ref'][k]) < abs(r['old_vs_ref'][k]) - 0.5),
                    sum(1 for r in both if abs(r['old_vs_ref'][k]) < abs(r['new_vs_ref'][k]) - 0.5))
        for k, label in (('level', 'level'), ('bands', 'octave bands'), ('shape', 'band shape')):
            n, o = closer(k)
            print('  %-13s new closer in %d, old closer in %d, the same (0.5 dB) in %d' % (label, n, o, len(both) - n - o))
        n = sum(1 for r in both if r['new_vs_ref']['found'] > r['old_vs_ref']['found'])
        o = sum(1 for r in both if r['new_vs_ref']['found'] < r['old_vs_ref']['found'])
        print('  %-13s new closer in %d, old closer in %d, the same in %d' % ('pitches', n, o, len(both) - n - o))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('work', type=pathlib.Path)
    ap.add_argument('--pair', action='append', required=True)
    ap.add_argument('--every', type=int, default=8)
    ap.add_argument('--slots')
    ap.add_argument('--note', type=float, default=60.0)
    ap.add_argument('--channels', type=int, default=2)
    ap.add_argument('--bpm', type=float, default=80.0)
    ap.add_argument('--master', type=float, default=0.8)
    ap.add_argument('--json', type=pathlib.Path)
    a = ap.parse_args()
    if a.json and a.json.exists():
        raise SystemExit('%s exists' % a.json)
    rows = run(a.pair, a.work, a.every, [int(x) for x in a.slots.split(',')] if a.slots else None, a.note, a.channels, a.bpm, a.master)
    report(rows)
    if a.json:
        a.json.write_text(json.dumps(rows, indent=1) + '\n')


if __name__ == '__main__':
    main()
