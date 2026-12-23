"""Shared pieces of the PolyComb 10 -> PolycombBetaBox preset converter.

A snapshot is one entry of the compact snapshot file (see `snapshots()`): name, bank, slot,
params {hierarchy_path: (value, type_code, raw_u32, record_size)} and `effective` (the extractor's
per-control records with range endpoints). `Reader` answers "what value does this control have in
this preset" under the project's rule (decided by the user): a control the snapshot does not store is
NEUTRAL, i.e. the value listed in neutral.json (the feature off, as when the preset was made), and only
if the control is not listed there the ensemble file's saved value.

Each part of the converter is a module with `convert(reader) -> {synthdef control name: value}`;
convert.py merges them and writes the banks.
"""
import json, os, pickle

HERE = os.path.dirname(os.path.abspath(__file__))
SNAPSHOTS = os.environ.get('POLYCOMB_SNAPSHOTS', '/private/tmp/claude-501/s/082639364471/scratchpad/sgd/ens/snaps2.pkl')
BANKS = ('SELECTED', 'Bank 2', '2018')


def snapshots():
    """Every snapshot of the ensemble (368), in file order; index = the number rkstate.py / rksnap.py take."""
    return pickle.load(open(SNAPSHOTS, 'rb'))


def neutral():
    """{hierarchy_path: {"value": number in the control's own units (fader) or entry id (list / switch / button),
    "why": text}} for controls that older snapshots do not store."""
    p = os.path.join(HERE, 'neutral.json')
    return json.load(open(p)) if os.path.exists(p) else {}


class Reader:
    def __init__(self, snapshot, policy='neutral'):
        self.s = snapshot
        self.eff = {e['hierarchy_path']: e for e in (snapshot.get('effective') or [])}
        self.neutral = neutral() if policy == 'neutral' else {}
        self.used_neutral = []

    def stored(self, path):
        v = self.s['params'].get(path)
        return v is not None and v[0] is not None

    def endpoints(self, path):
        cp = self.eff.get(path, {}).get('control_properties') or {}
        return cp.get('range_endpoint_1'), cp.get('range_endpoint_2'), cp.get('step_or_resolution')

    def value(self, path, default=None):
        """The control's value in its own units (faders: between the range endpoints; lists / switches: entry id;
        buttons: 0 / 0.5 / 1 as stored)."""
        if not self.stored(path) and path in self.neutral:
            self.used_neutral.append(path)
            return self.neutral[path]['value']
        e = self.eff.get(path)
        if e is not None and e.get('value') is not None:
            return e['value']
        v = self.s['params'].get(path)
        if v is not None and v[0] is not None:
            return v[0]
        return default

    def norm(self, path, default=None):
        """0..1 position of a fader."""
        lo, hi, _ = self.endpoints(path)
        v = self.value(path)
        if v is None or lo is None or hi is None or hi == lo:
            return default
        return (v - lo) / (hi - lo)
