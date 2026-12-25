"""net.py TAG MACRO_ID [--deep] : the Primary-level netlist of one macro (and with --deep its sub-macros).

One line per module: id Type "label" {control / constant info}  <- in0: source ; in1: source ...
A source is `id Type "label" .outIndex`; an In terminal shows the wire that reaches the macro's port from outside
(ports are matched by position: the k-th In / Out child is the macro's k-th input / output, which holds for the
macros checked by label), an Out terminal which outside modules it feeds. Send / Receive pairs are named by label
(Receive: its selected Send is not in the JSON; Sends with the same label are listed)."""
import sys, collections
import labels


class Net:
    def __init__(self, tag):
        self.e = labels.annotate(tag)
        self.byid = self.e['byid']
        self.kids = collections.defaultdict(list)
        for m in self.e['modules']:
            self.kids[m['parent']].append(m)
        self.inc = collections.defaultdict(list)    # target id -> [(input index, source id, source out)]
        self.out = collections.defaultdict(list)    # source id -> [(out index, target id, input index)]
        for c in self.e['conns']:
            self.inc[c['target_object_id']].append((c['target_input_index'], c['source_object_id'], c['source_output_index']))
            self.out[c['source_object_id']].append((c['source_output_index'], c['target_object_id'], c['target_input_index']))
        self.cellsha = {c['object_id']: (c.get('core_document') or {}).get('decoded_sha256', '')[:12] for c in self.e['cells']}

    def name(self, i):
        m = self.byid.get(i)
        if m is None: return '?%s' % i
        s = '%d %s' % (i, m['type_name'])
        if m.get('label'): s += ' "%s"' % m['label']
        if 'constant_value' in m: s += '=%s' % labels.fmt(m['constant_value'])
        return s

    def terminals(self, macro_id, kind):
        return [m for m in self.kids[macro_id] if m['type_name'] == kind]

    def line(self, m):
        i = m['object_id']; t = m['type_name']
        s = self.name(i)
        cp = m.get('control_properties')
        if cp: s += ' [%s..%s/%s]' % (labels.fmt(cp.get('range_endpoint_1')), labels.fmt(cp.get('range_endpoint_2')), labels.fmt(cp.get('step_or_resolution')))
        if 'saved_control_value' in m: s += ' saved=%s' % labels.fmt(m['saved_control_value'])
        if 'snapshot_control_id' in m: s += ' sid=%s' % m['snapshot_control_id']
        if m.get('entries') and t in ('List', 'Switch'): s += ' {%s}' % ', '.join('%s:%s' % (x[2], x[0]) for x in m['entries'])
        if m.get('module_properties'): s += ' %s' % m['module_properties']
        if t == 'Core Cell': s += ' core=%s in(%s) out(%s)' % (self.cellsha.get(i), ','.join(m['ports_in']), ','.join(m['ports_out']))
        if t in ('Macro', 'Stacked Macro'): s += ' in(%s) out(%s)' % (','.join(m['ports_in']), ','.join(m['ports_out']))
        ins = sorted(self.inc.get(i, []))
        if t == 'In':
            par = m['parent']; ins_t = self.terminals(par, 'In')
            k = [x['object_id'] for x in ins_t].index(i)
            ext = [(a, b, c) for a, b, c in self.inc.get(par, []) if a == k]
            s += '   <= outside port %d: %s' % (k, ' ; '.join('%s .%d' % (self.name(b), c) for a, b, c in ext) or '(nothing)')
        elif ins:
            s += '   <- ' + ' ; '.join('in%d: %s .%d' % (a, self.name(b), c) for a, b, c in ins)
        if t == 'Out':
            par = m['parent']; outs_t = self.terminals(par, 'Out')
            k = [x['object_id'] for x in outs_t].index(i)
            ext = [(b, c) for a, b, c in self.out.get(par, []) if a == k]
            s += '   => outside port %d: %s' % (k, ' ; '.join('%s in%d' % (self.name(b), c) for b, c in ext) or '(nothing)')
        return s

    def dump(self, macro_id, deep=False, depth=0, out=sys.stdout):
        m = self.byid[macro_id]
        out.write('%s## %s\n' % ('  ' * depth, self.line(m)))
        for k in self.kids[macro_id]:
            out.write('%s%s\n' % ('  ' * (depth + 1), self.line(k)))
        if deep:
            for k in self.kids[macro_id]:
                if k['type_name'] in ('Macro', 'Stacked Macro') and self.kids[k['object_id']]:
                    self.dump(k['object_id'], True, depth + 1, out)


if __name__ == '__main__':
    n = Net(sys.argv[1])
    for a in sys.argv[2:]:
        if a != '--deep':
            n.dump(int(a), '--deep' in sys.argv)
