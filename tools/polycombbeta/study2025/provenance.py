"""provenance.py: which ensemble version most likely made each Synth snapshot of POLYCOMB_2025 / _8ch.

Evidence per snapshot (Synth instrument state, raw records via snapraw.py):
  stored      records holding a value (a 32-byte record = the control did not exist when the snapshot was last stored)
  new_stored  stored records of controls that exist in no older file (snapshot id > 1385 and not copy-pasted from a
              PolyComb 10 control with its values, see oldmatch_p10.json) -> the snapshot was stored again in a version
              that had them
  harmony_era stored records of controls of the Harmony-era Synth (pitch maps' H/P switch 2381 / 2623, Sine Shaper 2659,
              ADSR H 2738, Stereo 2741 ...): only a snapshot stored with (nearly) today's structure has them
  namesakes   for PolyComb 10 / 9 / 8 / 7 / 6 / 1.7: the snapshot with the same bank, slot and name (else the same name
              anywhere): how many of the controls both store (same snapshot id) hold the same raw value
Verdict rules (stated in the table's "why"):
  2025      stored >= 340 (every control of today's Synth): made / last stored with POLYCOMB_2025's structure
  carried   stored < 340, no harmony-era control, values equal to a PolyComb 10 namesake on every shared control
            (Receives left out: they store a Send id numbered per file): the PolyComb 10 snapshot (or its ancestor)
            carried into the file; the made-by version is the one that made the PolyComb 10 snapshot
            (legacy_presets.json era). Controls created later by copy-pasting carry the source's values into every
            old snapshot (Reaktor copies a pasted control's snapshot values), so `new_stored` > 0 is no sign of a re-store.
  edited    as carried but some shared values differ: re-stored later (with an intermediate version)
  intermediate  stored between the carried set and 340, or new controls stored: stored again with a version between
            PolyComb 10 and 2025 (no file of that version is decoded here: doubtful)
Writes provenance25.json and prints the table."""
import json, os, re, collections
import snapraw

HERE = os.path.dirname(os.path.abspath(__file__))
OLD = ('p10', 'p9', 'p8', 'p7', 'p6', 'p17')
HARMONY_ERA = {2381, 2623, 2659, 2655, 2657, 2658, 2738, 2741, 2648, 2649, 2565, 2624, 2714, 2717, 2718}


def synth_states(tag):
    inst = 143572 if tag.startswith('p25') else 5
    return [s for s in snapraw.states(tag) if s['instrument'] == inst]


def raw(s):
    return {r[0]: r[3] for r in s['records'] if r[1] != 32}


def nm(s):
    return (s['container'] or s['inner'] or '').strip()


def main():
    eras = json.load(open(os.path.join(HERE, '..', 'convert', 'legacy_presets.json')))['eras']
    om = {r['sid']: r for r in json.load(open(os.path.join(HERE, 'oldmatch_p10.json')))['rows']}
    carried_ids = {sid for sid, r in om.items() if r['compared'] >= 30 and r['equal_raw'] >= 0.95 * r['compared']}
    old_sids = set()
    for t in OLD:
        old_sids |= set(snapraw.sidmap(t)[5])
    ref = {}
    for t in OLD:
        S = synth_states(t)
        ref[t] = dict(by_place={(s['bank'], s['bank_slot'], nm(s).lower()): s for s in S},
                      by_name=collections.defaultdict(list))
        for s in S: ref[t]['by_name'][nm(s).lower()].append(s)
    lab = {t: snapraw.sidmap(t)[5] for t in OLD}
    lab25 = snapraw.sidmap('p25')[143572]
    rows = []
    for tag in ('p25', 'p25_8ch'):
        for s in synth_states(tag):
            r25 = raw(s)
            stored = len(r25)
            new_stored = sorted(i for i in r25 if i not in old_sids and i not in carried_ids)
            harm = sorted(i for i in r25 if i in HARMONY_ERA)
            comp = {}
            for t in OLD:
                o = ref[t]['by_place'].get((s['bank'], s['bank_slot'], nm(s).lower()))
                how = 'place'
                if o is None and ref[t]['by_name'].get(nm(s).lower()):
                    o = ref[t]['by_name'][nm(s).lower()][0]; how = 'name (%s %s)' % (o['bank'], o['bank_slot'])
                if o is None: continue
                ro = raw(o)
                # Receives are left out: they store a Send's id, numbered per file
                shared = [i for i in r25 if i in ro and lab[t].get(i) is not None and lab[t][i].get('label') == lab25.get(i, {}).get('label')
                          and lab25.get(i, {}).get('type_name') != 'Receive']
                eq = sum(1 for i in shared if r25[i] == ro[i])
                comp[t] = dict(how=how, shared=len(shared), equal=eq, old_stored=len(ro),
                               differ=[(i, lab25.get(i, {}).get('label')) for i in shared if r25[i] != ro[i]][:8])
            p10 = comp.get('p10')
            era = eras.get('%s/%s' % (s['bank'], s['bank_slot']))
            if stored >= 340:
                verdict, why = '2025', 'stores %d of %d records: all of today\'s Synth' % (stored, len(s['records']))
            elif harm:
                verdict, why = 'intermediate (doubtful)', 'stores %d Harmony-era controls but only %d records' % (len(harm), stored)
            elif p10 and p10['shared'] and p10['equal'] == p10['shared'] and p10['how'] == 'place':
                verdict = 'carried'
                why = 'identical to PolyComb 10 (same bank / slot / name) on all %d shared controls' % p10['shared']
                if new_stored:
                    why += '; %d later controls hold values inherited by copy-paste in a version between 10 and 2025 (%s ...)' % (
                        len(new_stored), ', '.join(map(str, new_stored[:6])))
            elif p10 and p10['shared']:
                verdict = 'edited'
                why = 'PolyComb 10 namesake (%s) differs on %d of %d shared controls' % (p10['how'], p10['shared'] - p10['equal'], p10['shared'])
            else:
                verdict, why = 'no PolyComb 10 namesake', 'stores %d records' % stored
            older = {t: c for t, c in comp.items() if t != 'p10' and c['shared'] and c['equal'] == c['shared']}
            rows.append(dict(file=tag, bank=s['bank'], slot=s['bank_slot'], name=nm(s), inner=s['inner'], stored=stored,
                             records=len(s['records']), new_stored=len(new_stored), new_stored_ids=new_stored[:30],
                             harmony_era=harm, legacy_era=era, verdict=verdict, why=why, namesakes=comp,
                             identical_in=sorted(older)))
    json.dump(rows, open(os.path.join(HERE, 'provenance25.json'), 'w'), indent=0)
    for r in rows:
        if r['file'] != 'p25': continue
        c = r['namesakes'].get('p10')
        print('%-12s %3s %-28s st %3d new %3d harm %2d era %-3s | p10 %s | %-26s | also identical: %s' % (
            r['bank'], r['slot'], r['name'][:28], r['stored'], r['new_stored'], len(r['harmony_era']), r['legacy_era'] or '-',
            ('%s %d/%d' % (c['how'][:12], c['equal'], c['shared'])) if c else '-', r['verdict'], ','.join(r['identical_in'])))


if __name__ == '__main__':
    main()
