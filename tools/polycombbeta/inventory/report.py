#!/usr/bin/env python3
"""Stage 4: version lines, status, the proposed bank layout; writes inventory.json and the generated tables.

    report.py AN.pkl FAM.pkl FILES.json LEGACY.json OUTDIR

OUTDIR/inventory.json   one record per snapshot state (see its "_fields"), one per unique preset, the layout
OUTDIR/tables.md        generated tables (files, families, counts, the full layout, skipped presets): included
                        by REPORT.md section by section.
Relations used here (stricter than analyze2's candidate pairs):
  near    = 1..3 controls differ by more than half a fader step (or any list / switch entry)
  variant = 4 .. max(6, 8 % of the shared keys) differ
"""
import collections, json, os, pickle, re, sys

A = pickle.load(open(sys.argv[1], 'rb'))
Fm = pickle.load(open(sys.argv[2], 'rb'))
FILES = json.load(open(sys.argv[3]))
ERAS = json.load(open(sys.argv[4]))['eras']
OUT = sys.argv[5]
T, P, F = A['table'], A['PRESETS'], A['files']
REL, IND = A['REL'], A['IND']
FAM, CI, fam_of = Fm['FAM'], Fm['CI'], Fm['fam_of']
for p in P:
    p.update(Fm['MADE'][p['id']])
F10 = A['F10']
HOME = os.path.expanduser('~/')

# ── version lines (families grouped by structure history; see REPORT.md section 2) ──
LINES = collections.OrderedDict([
    ('A', ('1.7', 'PolyComb 1.7 (era A)', True)),
    ('B', ('6', 'PolyComb 6 (era B)', True)),
    ('C', ('7', 'PolyComb 7 (era C)', True)),
    ('D', ('8-10', 'PolyComb 8 / 9_32OSC / 10 / 16osc (era D)', True)),
    ('S', ('sonificator', 'PolyComb_4osc_sonificator* (Aug-Sep 2018, 3 x 4-voice instruments)', False)),
    ('E', ('desfases', 'desfases / polycomb32_octa / polycomb32_16 (Dec 2018 - Mar 2019)', False)),
    ('Y', ('cyclo', 'polycomb_reese / Cyclo (Jun - Aug 2019)', False)),
    ('N', ('newlfo', 'polycomb_newlfo 1-5, choir, 3_midi (Sep 2019 - Sep 2020)', False)),
    ('N6', ('newlfo6/2025', 'polycomb_newlfo6 (Sep 2020) = Morph2, POLYCOMB_2025, midi_simple_c', False)),
    ('M', ('morph', 'PolyComb_Morph (Jan 2021, 16 voices, 16 outs)', False)),
    ('R', ('reaper/2022', 'PolyComb_Espills_REAPER, PolyComb_2022, DUOMO_L, LEV, Parallels (2021-22)', False)),
    ('AS', ('astral/arp', 'PolyComb_Astral, Astral_saws, arp (Jan 2022)', False)),
])


def line_of_family(k):
    n = FAM[k]['name']
    if n == 'PolyComb_1.7':
        return 'A'
    if n == 'PolyComb_6_beta_Espills':
        return 'B'
    if n == 'PolyComb_7_beta_Espills':
        return 'C'
    if n in ('PolyComb_8_beta_Espills', 'PolyComb_9_32OSC', 'PolyComb_10_espills_quad', 'PolyComb_16osc'):
        return 'D'
    if 'sonificator' in n or 'ESPILLS' in n:
        return 'S'
    if n in ('desfases', 'polycomb32_octa', 'polycomb32_16', 'polycomb32_16_smoothCut'):
        return 'E'
    if 'reese' in n or 'yclo' in n:
        return 'Y'
    if n == 'PolyComb_Morph':
        return 'M'
    if 'newlfo6' in n or n in ('PolyComb_Morph2', 'POLYCOMB_2025', 'POLYCOMB_2025_8ch', 'polycomb_midi_simple_c'):
        return 'N6'
    if 'newlfo' in n:
        return 'N'
    if 'Astral' in n or 'arp' in n:
        return 'AS'
    return 'R'


ORDER = list(LINES)
for p in P:
    if p['made'] is not None:
        p['line'] = line_of_family(p['made'])
        p['made_label'] = FAM[p['made']]['name']
        p['before'] = False
    else:
        car = line_of_family(fam_of[p['first_carrier']])
        prev = ORDER[max(0, ORDER.index(car) - 1)]
        # stored before the oldest carrying family: credited to that family's line, marked "before"
        p['line'] = car
        p['made_label'] = 'between %s and %s (version not on disk)' % (LINES[prev][0], CI[p['first_carrier']]['name'].replace('.ens', ''))
        p['before'] = True
    p['playable'] = LINES[p['line']][2]
    p['nn'] = re.sub(r'\s+', ' ', (p['names'].most_common(1)[0][0] or '').strip().lower())
betaid = {p['id'] for p in P if p['beta']}


def rels(pid):
    out = []
    for q, v in REL.get(pid, {}).items():
        sh = v['shared']
        if v['ndiff'] <= 3:
            kind = 'near'
        elif v['ndiff'] <= max(6, 0.08 * sh):
            kind = 'variant'
        else:
            continue
        out.append((v['ndiff'], q, kind, v))
    return sorted(out, key=lambda x: (x[0], x[1]))


def origin(p):
    i = min(p['occ'], key=lambda i: (CI[T[i]['cid']]['date'], T[i]['offset']))
    r = T[i]
    return r


def oname(r):
    return '%s, %s %d' % (CI[r['cid']]['name'].replace('.ens', '').replace('.ssf', '.ssf'), r['bank'], r['slot'] + 1)


JUNK = {'init', 'init test', 'test-chans', 'debug', 'test', 'tonetests'}

# ── layout ──
placed = {}          # pid -> (bank, slot index)
banks = collections.OrderedDict()
skipped = []         # (pid, reason, related pid)
moved = []


def put(bank, pid, note=''):
    banks.setdefault(bank, [])
    banks[bank].append(dict(pid=pid, note=note))
    placed[pid] = (bank, len(banks[bank]) - 1)


def beta_slot_pid(bname, s):
    for p in P:
        if (bname, s) in p['beta']:
            return p['id']


for bname, newname in (('SELECTED', 'Selected'), ('Bank 2', 'Classic'), ('2018', '2018')):
    n = {'SELECTED': 128, 'Bank 2': 128, '2018': 96}[bname]
    banks.setdefault(newname, [])
    for s in range(n):
        pid = beta_slot_pid(bname, s)
        if pid in placed:
            # the Beta banks stay as they are (slot numbers kept): a preset in two Beta slots is only reported
            moved.append((bname, s, pid, placed[pid]))
            banks[newname].append(dict(pid=pid, note='same preset as %s %d' % (placed[pid][0], placed[pid][1] + 1)))
            continue
        put(newname, pid)


def nearest_placed(pid):
    # a re-save of a kept preset: same name, 1..3 controls differ (a near preset under another name is kept, noted)
    for nd, q, kind, v in rels(pid):
        if q in placed and kind == 'near' and P[q]['nn'] == P[pid]['nn']:
            return q, v
    return None, None


def place_group(pids, bank_names, cap=128):
    bi = 0
    for pid in pids:
        p = P[pid]
        if pid in placed:
            continue
        if p['nn'] in JUNK:
            skipped.append((pid, 'init / test snapshot', None))
            continue
        q, v = nearest_placed(pid)
        if q is not None:
            skipped.append((pid, 'near-duplicate (%d control%s differ)' % (v['ndiff'], '' if v['ndiff'] == 1 else 's'), q))
            continue
        while len(banks.get(bank_names[bi], [])) >= cap:
            bi += 1
        put(bank_names[bi], pid)


def okey(p):
    r = origin(p)
    return (CI[r['cid']]['date'], r['bank_offset'] or 0, r['slot'], r['offset'])


new = [p for p in P if not p['beta']]
# playable now: after the 96 of 2018
place_group([p['id'] for p in sorted([p for p in new if p['playable']], key=okey)], ['2018', '2018+'])
# unported lines
plan = [('S', ['Espills', 'Sonificator']), ('E', ['2019']), ('Y', ['Artilleria', 'Artilleria+']), ('N', ['Cyclo', 'Cyclo+']),
        ('N6', ['2020']), ('M', ['Whoosh']), ('R', ['2021', '2022']), ('AS', ['2022'])]
for ln, bn in plan:
    grp = sorted([p for p in new if p['line'] == ln], key=okey)
    if ln == 'R':
        a = [p['id'] for p in grp if CI[origin(p)['cid']]['date'] < '2022']
        b = [p['id'] for p in grp if CI[origin(p)['cid']]['date'] >= '2022']
        place_group(a, ['2021', '2021+'])
        place_group(b, ['2022', '2022+'])
    else:
        place_group([p['id'] for p in grp], bn)

# names: keep the user's; flag repeated names with different content (suffix = the bank, then a number)
byname = collections.defaultdict(list)
for bank, rows in banks.items():
    for k, row in enumerate(rows):
        byname[P[row['pid']]['nn']].append((bank, k))
for nn, locs in byname.items():
    if len(locs) < 2:
        continue
    for j, (bank, k) in enumerate(locs[1:], 1):
        row = banks[bank][k]
        first = banks[locs[0][0]][locs[0][1]]
        same_bank = sum(1 for b, kk in locs[:j] if b == bank)
        suffix = (' %d' % (same_bank + 1)) if bank == locs[0][0] or same_bank else ' %s' % bank
        row['rename'] = P[row['pid']]['names'].most_common(1)[0][0].strip() + suffix
        row['note'] = (row['note'] + '; ' if row['note'] else '') + 'name also used by %s %d (different content)' % (
            locs[0][0], locs[0][1] + 1)

# ── status per preset ──
for p in P:
    r = rels(p['id'])
    if p['beta']:
        p['status'] = 'in Beta'
    elif p['playable']:
        p['status'] = 'new, playable now'
    else:
        p['status'] = 'new, needs %s' % LINES[p['line']][0]
    p['rel'] = [(q, kind, nd) for nd, q, kind, v in r[:3]]
    pl = placed.get(p['id'])
    p['proposed'] = '%s %d' % (pl[0], pl[1] + 1) if pl else None

# ── inventory.json ──
files_out = []
seen = set()
for fid, v in F.items():
    files_out.append(dict(id=fid, name=v['name'], sha1=v['sha1'], size=v['size'], paths=[x.replace(HOME, '~/') for x in v['paths']],
                          dates=v['mtimes'], family=FAM[fam_of[[c for c in CI if c.startswith(fid)][0]]]['name'] if any(c.startswith(fid) for c in CI) else None,
                          synth_states=v['n_synth'], extract_snapshots=v['n_extract_snaps'], raw_names=v['n_raw_names'],
                          decode_error=bool(v.get('decode_error'))))
placeholders = [dict(path=r['path'].replace(HOME, '~/'), size=r['size'], date=r['mtime']) for r in FILES if not r['local']]
rec = []
firstocc = {}
for p in P:
    for i in p['occ']:
        firstocc.setdefault(p['id'], i)
rows_sorted = sorted(T, key=lambda r: (CI[r['cid']]['date'], r['file'], r['offset']))
rowidx = {r['i']: n for n, r in enumerate(rows_sorted)}
firstrow = {}
for r in rows_sorted:
    firstrow.setdefault(r['pid'], rowidx[r['i']])
for r in rows_sorted:
    p = P[r['pid']]
    rel = p['rel'][0] if p['rel'] else None
    n = rowidx[r['i']]
    rec.append([
        r['file'], r['inst'], r['bank'], r['slot'] + 1, r['scope'], r['raw_name'],
        r['dec_name'] if r['dec_name'] != r['raw_name'] else None,
        fam_of[r['cid']], LINES[line_of_family(fam_of[r['cid']])][0], r['nstored'],
        p['id'], p['fp'], p['made'] if p['made'] is not None else -1, p['made_conf'],
        None if firstrow[p['id']] == n else firstrow[p['id']],
        None if not rel else '%s:%d:%d' % (rel[1], rel[0], rel[2]),
        p['status'], p['proposed']])
presets_out = []
for p in P:
    o = origin(p)
    presets_out.append(dict(
        id=p['id'], fp=p['fp'], names=dict(p['names'].most_common()), copies=len(p['occ']), files=len(p['files']),
        origin=oname(o), made_by=p['made_label'], line=LINES[p['line']][0], confidence=p['made_conf'], how=p['made_how'],
        beta=['%s %d' % (b, s + 1) for b, s in p['beta']], status=p['status'], proposed=p['proposed'],
        rename=next((row.get('rename') for b, rows in banks.items() for row in rows if row['pid'] == p['id'] and row.get('rename')), None),
        near_or_variant=[dict(preset=q, kind=k, controls=nd, name=P[q]['names'].most_common(1)[0][0],
                              beta=['%s %d' % (b, s + 1) for b, s in P[q]['beta']]) for q, k, nd in p['rel']],
        indistinct_from=sorted(IND.get(p['id'], {}))[:5], stored_keys=p['nstored']))
layout = collections.OrderedDict((b, [dict(slot=k + 1, preset=row['pid'], name=row.get('rename') or P[row['pid']]['names'].most_common(1)[0][0],
                                           note=row['note']) for k, row in enumerate(rows)]) for b, rows in banks.items())
inv = dict(
    _doc='PolyComb snapshot inventory (tools/polycombbeta/inventory/REPORT.md). snapshots: one row per synth state of '
         'every distinct file, fields in _fields. presets: one per unique preset (identical stored values on the shared '
         'control keys). layout: the PROPOSED banks (not written as bank files).',
    _fields=['file (files[].id)', 'instrument', 'bank', 'slot (1-based)', 'scope', 'raw_name (true name, UTF-16 after DSIN)',
             'decoded_name (the extractor name when it differs: placeholder bug; null = same)', 'family (families[].id)',
             'line', 'stored_keys', 'preset (presets[].id)', 'fingerprint (of the preset)',
             'made_by (families[].id, -1 = a version not on disk: see presets[].made_by)', 'made_conf',
             'duplicate_of (row index of the first identical snapshot; null = first)',
             'near_or_variant_of ("kind:preset:controls that differ", closest)', 'status (of the preset)',
             'proposed (bank slot of the preset in the proposed layout; null = left out)'],
    files=files_out, placeholders=placeholders, families=[dict(id=fm['id'], name=fm['name'], date=fm['date'], voices=fm['voices'],
                                                               outs=fm['outs'], keys=len(fm['keys']),
                                                               members=[CI[m]['name'] for m in fm['members']],
                                                               line=LINES[line_of_family(fm['id'])][0], parent=fm['parent'],
                                                               parent_jaccard=fm.get('parent_jaccard')) for fm in FAM],
    snapshots=rec, presets=presets_out, layout=layout,
    skipped=[dict(preset=pid, name=P[pid]['names'].most_common(1)[0][0], origin=oname(origin(P[pid])), reason=why,
                  of=(None if q is None else '%s (%s)' % (P[q]['names'].most_common(1)[0][0], P[q]['proposed'])))
             for pid, why, q in skipped],
    moved=[dict(beta='%s %d' % (b, s + 1), name=P[pid]['names'].most_common(1)[0][0], kept_at='%s %d' % (pl[0], pl[1] + 1))
           for b, s, pid, pl in moved])
json.dump(inv, open(os.path.join(OUT, 'inventory.json'), 'w'), separators=(',', ':'))

# ── tables.md ──
L = []
w = L.append


def md(s):
    return str(s).replace('|', '/')


w('<!-- generated by report.py: do not edit by hand -->\n')
w('## T1. Files\n')
w('| file | where (copies) | size MB | date | sha1 | family | voices | synth states (extractor) |')
w('|---|---|---|---|---|---|---|---|')
for fo in sorted(files_out, key=lambda x: x['dates'][0]):
    c = [c for c in CI if c.startswith(fo['id'])]
    v = CI[c[0]]['voices'] if c else []
    w('| %s | %s | %.1f | %s | %s | %s | %s | %d (%d)%s |' % (
        md(fo['name']), '<br>'.join(md(os.path.dirname(x)) for x in fo['paths']), fo['size'] / 1e6, fo['dates'][0][:10],
        fo['sha1'][:10], md(fo['family']), ','.join(map(str, v)), fo['synth_states'], fo['extract_snapshots'],
        ' decode failed' if fo['decode_error'] else ''))
w('\nOnline-only placeholders (not opened, not downloaded):\n')
for ph in placeholders:
    w('- `%s` (%d bytes, %s)' % (ph['path'], ph['size'], ph['date']))

w('\n## T2. Structure families\n')
w('| F | first file | date | line | voices | outs | keys | parent (Jaccard, +/- keys) | other members |')
w('|---|---|---|---|---|---|---|---|---|')
for fm in FAM:
    w('| F%d | %s | %s | %s | %s | %s | %d | %s | %s |' % (
        fm['id'], md(fm['name']), fm['date'][:10], LINES[line_of_family(fm['id'])][0], ','.join(map(str, fm['voices'])) or '?',
        ','.join(map(str, fm['outs'])) or '?', len(fm['keys']),
        ('F%d (%.2f, +%d/-%d)' % (fm['parent'], fm['parent_jaccard'], fm['keys_added'], fm['keys_removed'])) if fm['parent'] is not None else '-',
        ', '.join(md(CI[m]['name']) for m in fm['members'][1:])))

w('\n## T3. Counts per version line (made-by, not carrying file)\n')
w('| line | made by | snapshots (states) | unique presets | in Beta | new | new: re-save of a kept preset (same name, 1-3 controls) | new init/test | new kept in layout |')
w('|---|---|---|---|---|---|---|---|---|')
sk = {pid: why for pid, why, q in skipped}
for ln, (short, desc, ok) in LINES.items():
    ps = [p for p in P if p['line'] == ln]
    if not ps:
        continue
    nst = sum(len(p['occ']) for p in ps)
    nb = sum(1 for p in ps if p['beta'])
    nw = [p for p in ps if not p['beta']]
    nn = sum(1 for p in nw if sk.get(p['id'], '').startswith('near'))
    nj = sum(1 for p in nw if sk.get(p['id'], '').startswith('init'))
    nk = sum(1 for p in nw if p['id'] in placed)
    w('| %s %s | %s | %d | %d | %d | %d | %d | %d | %d |' % (ln, short, md(desc) + (' (ported)' if ok else ''), nst, len(ps), nb, len(nw), nn, nj, nk))
w('| all | | %d | %d | %d | %d | %d | %d | %d |' % (
    len(T), len(P), len(betaid), len(P) - len(betaid), sum(1 for v in sk.values() if v.startswith('near')),
    sum(1 for v in sk.values() if v.startswith('init')), sum(1 for p in P if not p['beta'] and p['id'] in placed)))

w('\n## T4. Beta slots vs the legacy eras (convert/legacy_presets.json)\n')
cm = collections.Counter()
for p in P:
    for b, s in p['beta']:
        cm[(ERAS.get('%s/%d' % (b, s)), p['made_label'].split(' (')[0] if not p['before'] else 'between ' + p['made_label'].split()[1] + ' and ' + p['made_label'].split()[3], p['made_conf'])] += 1
w('| legacy era | made by (this inventory) | confidence | slots |')
w('|---|---|---|---|')
for (e, m, c), n in sorted(cm.items(), key=lambda x: (str(x[0][0]), x[0][1])):
    w('| %s | %s | %s | %d |' % (e, md(m), c, n))

w('\n## T5. Proposed layout\n')
for bank, rows in banks.items():
    w('\n### %s (%d)\n' % (bank, len(rows)))
    w('| slot | name | origin (file, bank slot) | made by | conf | status | note |')
    w('|---|---|---|---|---|---|---|')
    for k, row in enumerate(rows):
        p = P[row['pid']]
        nm = p['names'].most_common(1)[0][0]
        note = row['note']
        if p['beta']:
            st = 'Beta %s' % ', '.join('%s %d' % (b, s + 1) for b, s in p['beta'])
        else:
            st = p['status']
        for q, kind, nd in [x for x in p['rel'] if P[x[0]]['proposed']][:1]:
            if not (p['beta'] and P[q]['beta']):
                note = (note + '; ' if note else '') + '%s of %s "%s" (%d)' % (kind, P[q]['proposed'], md(P[q]['names'].most_common(1)[0][0]), nd)
        o = origin(p)
        if o['scope'] == 'ensemble' and F[o['file']]['multi']:
            note = (note + '; ' if note else '') + 'layer %s of an ensemble snapshot' % o['inst'][-1]
        w('| %d | %s | %s | %s | %s | %s | %s |' % (k + 1, md(row.get('rename') or nm) + ('' if not row.get('rename') else ' (was "%s")' % md(nm)),
                                             md(oname(origin(p))), md(p['made_label']), p['made_conf'], st, md(note)))

w('\n## T6. One preset in two Beta slots (identical stored values on the shared controls; kept in both)\n')
w('| Beta slot | name | same as |')
w('|---|---|---|')
for b, s, pid, pl in moved:
    w('| %s %d | %s | %s %d |' % (b, s + 1, md(P[pid]['names'].most_common(1)[0][0]), pl[0], pl[1] + 1))

w('\n## T7. New presets left out of the layout\n')
w('| preset | origin | line | reason | of |')
w('|---|---|---|---|---|')
for pid, why, q in skipped:
    p = P[pid]
    w('| %s | %s | %s | %s | %s |' % (md(p['names'].most_common(1)[0][0]), md(oname(origin(p))), LINES[p['line']][0], why,
                                    '' if q is None else '%s (%s)' % (md(P[q]['names'].most_common(1)[0][0]), P[q]['proposed'])))
open(os.path.join(OUT, 'tables.md'), 'w').write('\n'.join(L) + '\n')
print('banks', [(b, len(r)) for b, r in banks.items()])
print('placed', len(placed), 'skipped', len(skipped), 'moved', len(moved))
