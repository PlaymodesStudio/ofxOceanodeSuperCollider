#!/usr/bin/env python3
"""The node's message pattern for Option A (scPolycombBetaBox.h), NRT: the voice group, the shared bus zeroed, the shared
synth and the out synth with every control as creation arguments, the voices before the out synth; then what the node
does live: controls to the group, Voices up (voice synths made with what the group holds) and down (the last ones
freed), a Pitch cable mapped on the group (/n_mapan), unmapped again, Channels 2. Checks: no scsynth messages, finite
output, the level of each part against the single synth given the same changes, and the played pitch.

    step2_node_sim.py SINGLE_DEF PARTS_DIR PLUGIN_DIR [bank/slot]
"""
import sys
import numpy as np
import h, compare as C, realA

SINGLE, PARTS, PLUG = sys.argv[1:4]
KEY = tuple(sys.argv[4].split('/')) if len(sys.argv) > 4 else ('Selected', '0')
KEY = (KEY[0], int(KEY[1]))
G, SH, OUT, VB = 5000, 5001, 5002, 5100
SBUS, VBUS, CBUS = 12000, 900, 960         # CBUS: the Pitch cable's audio bus
DUR = 16.0


def controls():
    p = [x for x in h.presets() if (x['bank'], x['slot']) == KEY][0]
    c = dict(p['controls']); c['voices'] = 8.0
    return c


def args_of(c):
    return h.args_of(c, ('out',))


def parts_score(c):
    full = dict(c); full.update(gate=1.0, pitch=57.0, bpm=120.0)
    a = args_of(full)
    ev = [(0.05, [h.msg('/c_fill', SBUS, 2 * realA.K, 0.0), h.msg('/g_new', G, 1, 0),
                  h.msg('/s_new', 'PolycombBetaShared', SH, 1, G, 'sbus', float(SBUS), *a),
                  h.msg('/s_new', 'PolycombBetaOut2', OUT, 1, G, 'sbus', float(SBUS), 'vbus', float(VBUS), 'out', 0.0, *a)]
                 + [h.msg('/s_new', 'PolycombBetaVoice2', VB + v, 2, OUT, 'vi', float(v), 'sbus', float(SBUS), 'vbus', float(VBUS), *a) for v in range(1, 9)])]
    # Voices 12: the group's control, then 4 voice synths with what the group holds
    full['voices'] = 12.0; a = args_of(full)
    ev.append((3.0, [h.msg('/n_setn', G, 'voices', 1, 12.0)] +
               [h.msg('/s_new', 'PolycombBetaVoice2', VB + v, 2, OUT, 'vi', float(v), 'sbus', float(SBUS), 'vbus', float(VBUS), *a) for v in range(9, 13)]))
    # Voices 6: the last six freed
    ev.append((6.0, [h.msg('/n_setn', G, 'voices', 1, 6.0)] + [h.msg('/n_free', VB + v) for v in range(7, 13)]))
    # a Pitch cable (a constant 64 on an audio bus), mapped on the group; unmapped at 12 s (the control's 57 again)
    ev.append((8.0, [h.msg('/s_new', 'pcbsimDC', 6000, 0, 0, 'bus', float(CBUS), 'val', 64.0), h.msg('/n_mapan', G, 'pitch', CBUS, 1)]))
    ev.append((12.0, [h.msg('/n_mapan', G, 'pitch', -1, 1)]))
    ev.append((DUR, [h.msg('/c_set', 0, 0)]))
    return ev


def single_score(c):
    a = ['PolycombBetaBox2', 1000, 1, 0, 'out', 0.0, 'gate', 1.0, 'pitch', 57.0, 'bpm', 120.0] + h.args_of(c, ('gate', 'pitch', 'out', 'bpm'))
    return [(0.05, [h.msg('/s_new', *a)]), (3.0, [h.msg('/n_set', 1000, 'voices', 12.0)]), (6.0, [h.msg('/n_set', 1000, 'voices', 6.0)]),
            (8.0, [h.msg('/n_set', 1000, 'pitch', 64.0)]), (12.0, [h.msg('/n_set', 1000, 'pitch', 57.0)]), (DUR, [h.msg('/c_set', 0, 0)])]


def dc_def():
    """a tiny SynthDef writing a constant to an audio bus (the cable), built once with sclang"""
    import subprocess, os
    d = h.HERE / 'nodesim'; d.mkdir(exist_ok=True)
    f = d / 'pcbsimDC.scsyndef'
    if not f.exists():
        run = d / 'run.scd'
        run.write_text('(SynthDef(\\pcbsimDC, { Out.ar(\\bus.kr(0), DC.ar(1) * \\val.kr(0)) }).writeDefFile("%s"); 0.exit;)' % d)
        subprocess.run([h.SCLANG, '-l', str(h.CONF), str(run)], stdin=subprocess.DEVNULL, capture_output=True, env=dict(os.environ, HOME=str(h.HOME)))
    return f


def pitch_of(x, a, b):
    """the strongest partial's pitch in a stretch (MIDI)"""
    seg = x[int(a * 44100):int(b * 44100)].mean(1).astype('f8')
    w = np.hanning(len(seg)); f = np.abs(np.fft.rfft(seg * w)); fr = np.fft.rfftfreq(len(seg), 1 / 44100)
    k = np.argmax(f * (fr > 30))
    return 69 + 12 * np.log2(fr[k] / 440)


if __name__ == '__main__':
    c = controls()
    for k in ('oscdet', 'combdet', 'detune', 'oscvib', 'combvib'): c[k] = 0.0      # (a clear pitch to read)
    dc = dc_def()
    xa, _, pa = h.nrt(single_score(c), [SINGLE], 2, PLUG, tag='nsa', seed=1234)
    xb, _, pb = h.nrt(parts_score(c), realA.defs(PARTS, 2) + [dc], 2, PLUG, tag='nsb', seed=1234)
    print('preset %s/%d; scsynth messages: single %s, parts %s; parts finite: %s' % (KEY[0], KEY[1], pa or 'none', pb or 'none', bool(np.isfinite(xb).all())))
    for a, b, what in [(1, 3, 'Voices 8'), (4, 6, 'Voices 12 (4 voice synths added at 3 s)'), (6.5, 8, 'Voices 6 (6 freed at 6 s)'),
                       (9, 12, 'Pitch cable 64 on the group'), (13, 16, 'cable unmapped: Pitch 57')]:
        la = 10 * np.log10((xa[int(a * 44100):int(b * 44100)].astype('f8') ** 2).mean() + 1e-30)
        lb = 10 * np.log10((xb[int(a * 44100):int(b * 44100)].astype('f8') ** 2).mean() + 1e-30)
        print('  %5.1f-%4.1f s %-42s level single %6.1f dB, parts %6.1f dB; strongest partial single %6.2f, parts %6.2f' %
              (a, b, what, la, lb, pitch_of(xa, a, b), pitch_of(xb, a, b)))
    # a click where the voices come and go: the largest sample step around 3 s and 6 s against the signal's own steps
    d = np.abs(np.diff(xb.astype('f8'), axis=0)).max(1)
    for t in (3.0, 6.0):
        i = int(t * 44100)
        print('  largest sample step within 10 ms of %.0f s: %.4f (the 2 s before: %.4f)' % (t, d[i - 441:i + 441].max(), d[i - 88200:i - 441].max()))
