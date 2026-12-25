"""pitch_net.py TAG MACRO_ID [--deep]: net.py with macro ports matched by NAME where the macro's port names are
unique and equal the labels of its In / Out terminals (net.py matches by position, which is wrong when terminals
were added later, e.g. the Synth macro: transpose, INV, P, SIZE, root, G). Falls back to position otherwise."""
import sys
import net, labels


class Net(net.Net):
    def port_of(self, term, kind):
        par = self.byid[term['parent']]
        names = par.get('ports_in' if kind == 'In' else 'ports_out') or []
        terms = self.terminals(term['parent'], kind)
        lab = term.get('label') or ''
        tl = [(t.get('label') or '') for t in terms]
        if len(names) == len(terms) and sorted(names) == sorted(tl) and len(set(names)) == len(names):
            return names.index(lab), 'name'
        # partly named: unique label present once in both
        if lab and names.count(lab) == 1 and tl.count(lab) == 1 and len(names) == len(terms):
            return names.index(lab), 'name'
        return [t['object_id'] for t in terms].index(term['object_id']), 'pos'

    def line(self, m):
        t = m['type_name']
        if t not in ('In', 'Out'):
            return net.Net.line(self, m)
        i = m['object_id']
        s = self.name(i)
        k, how = self.port_of(m, t)
        par = m['parent']
        if t == 'In':
            ext = [(a, b, c) for a, b, c in self.inc.get(par, []) if a == k]
            s += '   <= outside port %d(%s): %s' % (k, how, ' ; '.join('%s .%d' % (self.name(b), c) for a, b, c in ext) or '(nothing)')
        else:
            ins = sorted(self.inc.get(i, []))
            if ins: s += '   <- ' + ' ; '.join('in%d: %s .%d' % (a, self.name(b), c) for a, b, c in ins)
            ext = [(b, c) for a, b, c in self.out.get(par, []) if a == k]
            s += '   => outside port %d(%s): %s' % (k, how, ' ; '.join('%s in%d' % (self.name(b), c) for b, c in ext) or '(nothing)')
        return s


if __name__ == '__main__':
    n = Net(sys.argv[1])
    for a in sys.argv[2:]:
        if a != '--deep':
            n.dump(int(a), '--deep' in sys.argv)
