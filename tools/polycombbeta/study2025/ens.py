"""Compact caches of ReaktorPatchExtractor JSON reports, for the POLYCOMB_2025 study.

    load(tag) -> dict(modules, byid, conns, ports, cells, snaps, meta)

`tag` names an ensemble in ENSEMBLES. The first call decodes the .ens with the extractor (if no JSON is in the
scratch folder yet), reads the JSON once and pickles what the study needs next to it; later calls read the pickle.
Scratch folder: $STUDY2025_SCRATCH (default: the session scratchpad; it can be wiped, everything is rebuilt).
"""
import json, os, pickle, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
EXTRACTOR = os.path.join(REPO, 'tools/ReaktorPatchExtractor/dist/Reaktor Patch Extractor.app/Contents/MacOS/ReaktorPatchExtractor')
SCRATCH = os.environ.get('STUDY2025_SCRATCH', '/private/tmp/claude-501/s/082639364471/scratchpad/study2025')
SGD = os.path.expanduser('~/Dropbox (Personal)/SANDGLASSDUST/ENS/')
ENSEMBLES = {
    'p25': os.path.expanduser('~/Desktop/POLYCOMB_2025.ens'),
    'p25_8ch': os.path.expanduser('~/Desktop/POLYCOMB_2025_8ch.ens'),
    'p10': SGD + 'PolyComb_10_espills_quad_24_cristalls.ens',
    'p9': SGD + 'PolyComb_9_32OSC.ens',
    'p16': SGD + 'PolyComb_16osc_mass.ens',
    'p8': SGD + 'PolyComb_8_beta_Espills.ens',
    'p7': SGD + 'PolyComb_7_beta_Espills.ens',
    'p6': SGD + 'PolyComb_6_beta_Espills.ens',
    'p17': os.path.expanduser('~/Downloads/PolyComb_1.7.ens'),
}


def json_path(tag):
    return os.path.join(SCRATCH, 'ens', tag + '.json')


def raw(tag):
    """The whole extractor report (slow for the 2025 files: ~420 MB)."""
    p = json_path(tag)
    if not os.path.exists(p):
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w') as f:
            subprocess.run([EXTRACTOR, ENSEMBLES[tag]], stdout=f, check=True)
    return json.load(open(p))


MOD_KEEP = ('hierarchy_path', 'object_id', 'kind', 'type_name', 'name', 'instance_label', 'snapshot_control_id',
            'saved_control_value', 'saved_control_normalized', 'control_properties', 'module_properties', 'offset',
            'constant_value', 'constant_numeric_value', 'constant_label', 'child_count', 'selection_index',
            'saved_selection_index', 'entries', 'list_entries', 'voice_count', 'properties')


def _walk(nodes, parent, out):
    for n in nodes:
        m = {k: v for k, v in n.items() if k != 'children'}
        m['parent'] = parent
        m['children_ids'] = [c['object_id'] for c in n.get('children') or []]
        out.append(m)
        _walk(n.get('children') or [], n['object_id'], out)


def load(tag, rebuild=False):
    pk = os.path.join(SCRATCH, 'cache', tag + '.pkl')
    if os.path.exists(pk) and not rebuild:
        return pickle.load(open(pk, 'rb'))
    d = raw(tag)
    mods = []
    _walk(d['top_level'], None, mods)
    cells = []
    for c in d['core_cells']:
        c = dict(c); c.pop('serialized_record', None)
        cells.append(c)
    snaps = []
    for s in d['snapshots']:
        s = dict(s)
        s['effective_controls'] = [{k: v for k, v in e.items() if k not in ('module_kind',)} for e in s.get('effective_controls') or []]
        snaps.append(s)
    out = dict(modules=mods, byid={m['object_id']: m for m in mods}, conns=d['connections'], ports=d['ports'], cells=cells,
               snaps=snaps, meta={k: d[k] for k in ('counts', 'source', 'size_bytes', 'warnings', 'parser_revision', 'schema')})
    os.makedirs(os.path.dirname(pk), exist_ok=True)
    pickle.dump(out, open(pk, 'wb'), protocol=4)
    return out


if __name__ == '__main__':
    for t in sys.argv[1:]:
        e = load(t, rebuild='--rebuild' in sys.argv)
        print(t, e['meta']['source'], len(e['modules']), 'modules', len(e['cells']), 'cells', len(e['snaps']), 'snapshots')
