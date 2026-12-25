#!/usr/bin/env python3
"""Option A as built (synthdefs/Defaults/PolycombBetaBox/polycombBetaParts.scd): PolycombBetaShared + one
PolycombBetaVoice<n> per sounding voice + PolycombBetaOut<n>, in one group, as scPolycombBetaBox.h makes them.

  build(chans, out)            sclang build of the parts into `out` (returns the folder of the defs)
  translate(events, n, ...)    a score made for the single synth PolycombBetaBox<n> (one /s_new, /n_set(n) to it) ->
                               the same score for the parts: a group in the synth's place, the shared synth, the voices
                               (\\vi), the out synth; /n_set(n) to the synth go to the group (as the node sends them)
"""
import os, pathlib, subprocess, time, struct
import h

PARTS = h.R / 'synthdefs/Defaults/PolycombBetaBox/polycombBetaParts.scd'
K = 512
SBUS, VBUS = 12000, 900          # the scores' buses (the node allocates its own)


def build(chans, out, src=PARTS):
    out = pathlib.Path(out); out.mkdir(parents=True, exist_ok=True)
    run = out / 'run.scd'
    run.write_text('''(
try {
~pcbDir = "%s";
~pcbChans = [%s];
"%s".load;
"BUILD DONE".postln;
} { |e| e.reportError; "BUILD FAILED".postln; };
0.exit;
)
''' % (out, ','.join(str(c) for c in chans), src))
    t = time.time()
    r = subprocess.run([h.SCLANG, '-l', str(h.CONF), str(run)], stdin=subprocess.DEVNULL, capture_output=True, text=True,
                       env=dict(os.environ, HOME=str(h.HOME)), timeout=3600)
    log = r.stdout + r.stderr
    (out / 'build.log').write_text(log)
    if 'BUILD DONE' not in log or 'ERROR' in log.replace('ERROR: Class extension for nonexistent class', ''):
        raise RuntimeError('build failed %s\n%s' % (out, log[-4000:]))
    (out / 'build_seconds').write_text('%.2f' % (time.time() - t))
    return out


def decode(m):
    """OSC message -> (address, [args]) (arrays as lists)"""
    i = m.index(b'\0'); addr = m[:i].decode(); i = (i + 4) & ~3
    j = m.index(b'\0', i); tags = m[i + 1:j].decode(); p = (j + 4) & ~3
    out, stack = [], []
    cur = out
    for t in tags:
        if t == '[': stack.append(cur); nl = []; cur.append(nl); cur = nl
        elif t == ']': cur = stack.pop()
        elif t == 'i': cur.append(struct.unpack('>i', m[p:p + 4])[0]); p += 4
        elif t == 'f': cur.append(struct.unpack('>f', m[p:p + 4])[0]); p += 4
        elif t == 's': e = m.index(b'\0', p); cur.append(m[p:e].decode()); p = (e + 4) & ~3
    return addr, out


def parts_msgs(args, n, gid, vbase, sbus=SBUS, vbus=VBUS, voices=None):
    """the /s_new of PolycombBetaBox<n> -> [/g_new, /s_new shared, voices, out] in its place"""
    name, nid, act, tgt = args[:4]
    rest = args[4:]
    kv = dict(zip(rest[0::2], rest[1::2]))
    nv = int(round(kv.get('voices', 24))) if voices is None else voices
    nv = max(1, min(24, nv))
    out_bus = kv.pop('out', 0.0)
    common = [x for k, v in kv.items() for x in (k, v)]
    ms = [h.msg('/c_fill', sbus, 2 * K, 0.0), h.msg('/g_new', gid, act, tgt),
          h.msg('/s_new', 'PolycombBetaShared', gid + 1, 1, gid, 'sbus', float(sbus), *common)]
    for v in range(1, nv + 1):
        ms.append(h.msg('/s_new', 'PolycombBetaVoice%d' % n, vbase + v, 1, gid, 'vi', float(v), 'sbus', float(sbus), 'vbus', float(vbus), *common))
    ms.append(h.msg('/s_new', 'PolycombBetaOut%d' % n, gid + 2, 1, gid, 'sbus', float(sbus), 'vbus', float(vbus), 'out', float(out_bus), *common))
    return ms


def translate(events, n, synth_id, gid=5000, vbase=5100):
    """events of a single-synth score -> the parts' score (the synth's /n_set(n) to the group)"""
    out = []
    for t, msgs in events:
        ms = []
        for m in msgs:
            addr, args = decode(m)
            if addr == '/s_new' and isinstance(args[0], str) and args[0].startswith('PolycombBetaBox') and args[1] == synth_id:
                ms += parts_msgs(args, n, gid, vbase); continue
            if addr in ('/n_set', '/n_setn', '/n_mapan', '/n_map') and args and args[0] == synth_id:
                ms.append(h.msg(addr, gid, *args[1:])); continue
            ms.append(m)
        out.append((t, ms))
    return out


def defs(folder, n):
    folder = pathlib.Path(folder)
    return [folder / 'PolycombBetaShared.scsyndef', folder / ('PolycombBetaVoice%d.scsyndef' % n), folder / ('PolycombBetaOut%d.scsyndef' % n)]


if __name__ == '__main__':
    import sys
    f = build([int(x) for x in (sys.argv[2:] or ['2'])], sys.argv[1])
    for p in sorted(f.glob('*.scsyndef')):
        i = h.parse_def(p); print(p.name, i['ugens'], 'UGens', i['bytes'], 'B', i['params'], 'controls')
    print('build', (f / 'build_seconds').read_text(), 's')
