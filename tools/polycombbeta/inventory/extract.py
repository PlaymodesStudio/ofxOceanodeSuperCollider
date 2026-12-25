#!/usr/bin/env python3
"""Compact extract of one PolyComb-like Reaktor ensemble for the preset inventory.

    extract.py FILE.ens OUT.json [--decoded DECODED.json] [--keep-decode]

Runs tools/ReaktorPatchExtractor headless (binary with a file argument, never the .app) into a temporary
file next to OUT, reads what the inventory needs and deletes the big decode (unless --decoded names an
existing decode, which is then only read). OUT holds:
  meta        size, sha1, mtime, parser revision, counts
  instruments top-level instruments (path, child count)
  macros      every macro / instrument hierarchy path (structure fingerprint)
  controls    every module with control properties: path, type, label, range, step
  snapshots   bank, bank_index, slot, name, container_name, offset, scope instrument, params
              [path-or-null, local id, module id, type code, raw u32, value, record size, type name, instance label]
  raw_names   [(byte offset, name)] from the UTF-16 names after the DSIN header (decoder name bug check)
"""
import hashlib, json, os, re, subprocess, sys, time, pathlib, collections

ROOT = pathlib.Path(__file__).resolve().parents[3]
EXTRACTOR = ROOT / 'tools/ReaktorPatchExtractor/dist/Reaktor Patch Extractor.app/Contents/MacOS/ReaktorPatchExtractor'
NAME_RE = re.compile(rb'DSINl.{15}DSIN.{32}((?:[\x20-\x7e]\x00){2,60})', re.S)


def raw_names(b):
    return [(m.start(1), m.group(1).decode('utf-16-le')) for m in NAME_RE.finditer(b)]


def main():
    a = sys.argv[1:]
    src, out = pathlib.Path(a[0]), pathlib.Path(a[1])
    decoded = pathlib.Path(a[a.index('--decoded') + 1]) if '--decoded' in a else None
    keep = '--keep-decode' in a
    b = src.read_bytes()
    st = src.stat()
    meta = dict(path=str(src), size=st.st_size, sha1=hashlib.sha1(b).hexdigest(),
                mtime=time.strftime('%Y-%m-%d %H:%M', time.localtime(st.st_mtime)))
    names = raw_names(b)
    del b
    tmp = None
    if decoded is None or not decoded.exists():
        tmp = out.with_suffix('.decode.json')
        with open(tmp, 'w') as f:
            r = subprocess.run([str(EXTRACTOR), str(src.resolve())], stdout=f, stderr=subprocess.PIPE, text=True)
        if r.returncode != 0:
            meta['decode_error'] = r.stderr[-2000:]
            json.dump(dict(meta=meta, raw_names=names), open(out, 'w'))
            os.remove(tmp)
            print('decode failed', src, r.stderr[-500:])
            return
        decoded = tmp
    d = json.load(open(decoded))
    if tmp and not keep:
        os.remove(tmp)
    meta.update(parser_revision=d.get('parser_revision'), schema=d.get('schema'),
                counts={k: v for k, v in (d.get('counts') or {}).items() if k != 'module_kinds'},
                warnings=(d.get('warnings') or [])[:20])
    macros, controls, instruments = [], {}, []

    def walk(ms):
        for m in ms:
            p = m.get('hierarchy_path')
            if m.get('type_name') == 'Instrument' and p and p.count('/') == 1:
                instruments.append(dict(path=p, children=m.get('child_count')))
            if m.get('kind') in (4, 7, 9) or m.get('type_name') in ('Instrument', 'Macro'):
                macros.append(p)
            cp = m.get('control_properties')
            if cp and p:
                controls[p] = dict(type=m.get('type_name'), label=m.get('label') or m.get('instance_label'),
                                   lo=cp.get('range_endpoint_1'), hi=cp.get('range_endpoint_2'),
                                   step=cp.get('step_or_resolution'))
            walk(m.get('children') or [])
    walk(d['top_level'])
    # ensemble outputs / inputs and each instrument's own audio In / Out ports (channel count)
    io = dict(top=[[m.get('type_name'), m.get('hierarchy_path')] for m in d['top_level'] if m.get('type_name') != 'Instrument'],
              instruments={m.get('hierarchy_path'): collections.Counter(c.get('type_name') for c in (m.get('children') or [])
                                                                         if c.get('type_name') in ('In', 'Out', 'Voice Info', 'Voice Combiner'))
                           for m in d['top_level'] if m.get('type_name') == 'Instrument'})
    snaps = []
    for i, s in enumerate(d['snapshots']):
        ps = []
        for p in s.get('parameters') or []:
            ps.append([p.get('hierarchy_path'), p.get('local_module_object_id'), p.get('module_object_id'),
                       p.get('value_type_code'), p.get('raw_value_u32'), p.get('value'), p.get('record_size'),
                       p.get('module_type_name'), p.get('instance_label')])
            hp = p.get('hierarchy_path')
            if hp and hp not in controls and p.get('module_type_name'):
                controls.setdefault(hp, dict(type=p.get('module_type_name'), label=p.get('instance_label')))
        eff = {}
        for e in s.get('effective_controls') or []:
            cp = e.get('control_properties') or {}
            hp = e.get('hierarchy_path')
            if hp and hp in controls and controls[hp].get('lo') is None and cp:
                controls[hp].update(lo=cp.get('range_endpoint_1'), hi=cp.get('range_endpoint_2'), step=cp.get('step_or_resolution'))
            if e.get('source') == 'snapshot_override':
                eff[hp] = e.get('value')
        insts = collections.Counter(pp[0].split('/')[1] for pp in ps if pp[0])
        snaps.append(dict(i=i, bank=s.get('bank_name'), bank_index=s.get('bank_index'), slot=s.get('bank_slot'),
                          name=s.get('name'), container_name=s.get('container_name'), offset=s.get('offset'),
                          container_name_offset=s.get('container_name_offset'), scope=s.get('snapshot_scope'),
                          instrument=insts.most_common(1)[0][0] if insts else None,
                          mapping=s.get('object_id_mapping_status'), params=ps, own=eff))
    json.dump(dict(meta=meta, instruments=instruments, io=io, macros=macros, controls=controls, snapshots=snaps,
                   raw_names=names), open(out, 'w'))
    print('%s: %d snapshots, %d controls, %d macros, %d raw names' % (src.name, len(snaps), len(controls), len(macros), len(names)))


if __name__ == '__main__':
    main()
