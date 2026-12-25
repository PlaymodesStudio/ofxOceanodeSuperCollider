"""pitch_core.py TAG CELL_ID [...]: the whole decoded structure of Core cells (every nested structure as a netlist),
with tools/ReaktorPatchExtractor/core_view.py's printer, read from the ens.py cache (no 420 MB JSON load).
pitch_core.py TAG --list [path substring]: the cells (id, path, name, module count, content hash)."""
import os, sys
import ens
sys.path.insert(0, os.path.join(ens.REPO, 'tools', 'ReaktorPatchExtractor'))
import core_view


def cells(tag):
    return {c['object_id']: c for c in ens.load(tag)['cells']}


def walk(s, out):
    out.append(core_view.net(s))
    for m in s['modules']:
        if m.get('inner_structure'):
            walk(m['inner_structure'], out)


def text(tag, cid):
    c = cells(tag)[cid]
    s = (c.get('core_document') or {}).get('structure')
    if not s: return '(not decoded)'
    out = ['#### cell %d %s  hash %s' % (cid, c['hierarchy_path'], c['core_document'].get('decoded_sha256', '')[:12])]
    walk(s, out)
    return '\n'.join(out)


if __name__ == '__main__':
    tag = sys.argv[1]
    if sys.argv[2] == '--list':
        sub = sys.argv[3] if len(sys.argv) > 3 else ''
        for cid, c in cells(tag).items():
            s = (c.get('core_document') or {}).get('structure')
            if sub in c['hierarchy_path']:
                print(cid, c['hierarchy_path'], '|', s['properties'].get('name') if s else '-', core_view.count(s) if s else 0, c['core_document'].get('decoded_sha256', '')[:12])
    else:
        for a in sys.argv[2:]:
            print(text(tag, int(a)))
