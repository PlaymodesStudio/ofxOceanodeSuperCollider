"""audio_net.py TAG MACRO_ID [--deep]: net.py with the macro terminals matched by their real port index.

An In / Out terminal stores the index of the macro port it stands for as the u32 just before its own first port
record (']' 1 index '[' KOutPort / KInPort); net.py assumes child order, which is wrong for most macros here.
Also: Receives show their snapshot id and the Send selected in the file (see audio_receives.py)."""
import struct, sys
import labels, net


def port_index(seg):
    k = min([x for x in (seg.find(b'[\x08\x00\x00\x00KOutPort'), seg.find(b'[\x07\x00\x00\x00KInPort')) if x >= 0] or [-1])
    if k < 9 or seg[k - 9:k - 4] != b']\x01\x00\x00\x00':
        return None
    return struct.unpack_from('<I', seg, k - 4)[0]


_RAW = {}


def raw(tag):
    if tag not in _RAW:
        _RAW[tag] = open(labels.ens.ENSEMBLES[tag], 'rb').read()
    return _RAW[tag]


def record(tag, m):
    off = int(m['offset'], 16)
    return raw(tag)[off:off + m['record_size']]


class Net(net.Net):
    def __init__(self, tag):
        super().__init__(tag)
        self.tag = tag
        self.pidx = {}
        for m in self.e['modules']:
            if m['type_name'] in ('In', 'Out'):
                self.pidx[m['object_id']] = port_index(record(tag, m))
        self.recv = {}
        try:
            import audio_receives
            self.recv = audio_receives.receives(tag)
        except Exception:
            pass

    def term(self, macro_id, kind, index):
        """The In / Out child of a macro that stands for port `index`."""
        for m in self.kids[macro_id]:
            if m['type_name'] == kind and self.pidx.get(m['object_id']) == index:
                return m
        return None

    def line(self, m):
        i = m['object_id']; t = m['type_name']
        if t not in ('In', 'Out'):
            s = super().line(m)
            if t == 'Receive' and i in self.recv:
                r = self.recv[i]
                s += '   [sid=%s selected=%s]' % (r['sid'], r['selected'])
            return s
        s = self.name(i)
        k = self.pidx.get(i); par = m['parent']
        if t == 'In':
            ext = [(a, b, c) for a, b, c in self.inc.get(par, []) if a == k]
            s += '   <= outside port %s: %s' % (k, ' ; '.join('%s .%d' % (self.name(b), c) for a, b, c in ext) or '(nothing)')
        else:
            ins = sorted(self.inc.get(i, []))
            if ins: s += '   <- ' + ' ; '.join('in%d: %s .%d' % (a, self.name(b), c) for a, b, c in ins)
            ext = [(b, c) for a, b, c in self.out.get(par, []) if a == k]
            s += '   => outside port %s: %s' % (k, ' ; '.join('%s in%d' % (self.name(b), c) for b, c in ext) or '(nothing)')
        return s


if __name__ == '__main__':
    n = Net(sys.argv[1])
    for a in sys.argv[2:]:
        if a != '--deep':
            n.dump(int(a), '--deep' in sys.argv)
