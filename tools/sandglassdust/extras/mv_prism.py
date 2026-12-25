# MetaVerb's new Lforate control against Reaktor Prism's reverb: the prism/ prototype tests (proto_lfo.py, proto_chain.py)
# run on the INSTALLED-to-be build (MetaVerb2 with Lforate) instead of the scratch MetaVerbX2.
#   python3.14 mv_prism.py <prism working folder (prism/setup.sh + its Prism renders)> <folder with the new MetaVerb2.scsyndef>
# Pings: Prism's dry pings (0.5, 8.5, 16.5, 24.5, 32.5 s) through one reverb, residual against Prism's reverb (mix 1) in the
# first 250 ms and first 1 s of each ping. Passage: the reverb + soft clip stage on Prism's own dry passage against Prism.
import os, sys, shutil, numpy as np
PW, NEW = sys.argv[1], sys.argv[2]
sys.path.insert(0, PW); os.chdir(PW)
from scr import *            # G (graph render), W, SR
from an import ld
from revsys import resdb
D = W + '/mvnew'; os.makedirs(D, exist_ok=True)
for f in ('ClipMinMax2', 'UnaryOps2', 'LinearGain2', 'Arithmetic2@operation1', 'prPlay1', 'prSeed'):
    shutil.copy(W + '/proto/%s.scsyndef' % f, D)
shutil.copy(os.path.join(NEW, 'MetaVerb2.scsyndef'), D)
PER = 1 / (0.66 * (SR / 4) / 9700)


def pings(mul, zero, L2=2.0):
    d = ld('blip_dry')[:, 0]; s = ld('blip_wet'); wf.write(W + '/nrt/blip_dry_mono.wav', d)
    per = PER / mul; t0 = L2 - 0.5 + zero
    while t0 > L2 - 0.45: t0 -= per
    g = G(); ctl = dict(**{'in': 16, 'out': 0}, size=0.73, locut=0.305, hicut=0.555, mix=1.0)
    if mul != 1.0: ctl['lforate'] = mul
    g.synth(t0, 'MetaVerb2', ctl); g.play(L2, W + '/nrt/blip_dry_mono.wav', 16)
    y = g.render(W + '/nrt/mvnew_out.wav', 40.0 + L2, defdir=D)[int((L2 - 0.5) * SR):]
    out = []
    for i in range(5):
        a = int((0.5 + 8 * i) * SR)
        out.append([min(resdb(np.roll(y[a:a + n, 0], lag), s[8 * i * SR:8 * i * SR + n, 0]) for lag in range(0, 12)) for n in (int(.25 * SR), SR)])
    return np.array(out)


for mul, zero in ((1.0, 0.073), (1.046, 0.090)):
    o = pings(mul, zero)
    print('pings, new MetaVerb2, Lforate %.3f (LFO zero at %.3f s): residual first 250 ms per ping %s | first 1 s %s'
          % (mul, zero, np.round(o[:, 0], 1), np.round(o[:, 1], 1)), flush=True)

if '--passage' in sys.argv:
    from plib import read
    from cmp_pass import summary, run_starts
    import graph

    def stage(extra, zero, per):
        T = 2.0; t0 = T + zero
        while t0 > T + 0.02: t0 -= per
        g = G(); B = graph.B
        g.synth(t0, 'MetaVerb2', dict(**{'in': B['st'], 'out': B['rev']}, **graph.REV, **extra))
        g.synth(t0, 'ClipMinMax2', {'in': B['rev'], 'out': B['clip']}, dict(min=[-1.5, -1.5], max=[1.5, 1.5])); g.synth(t0, 'UnaryOps2', {'in': B['clip'], 'out': B['cube']}, dict(operation=[4, 4]))
        g.synth(t0, 'LinearGain2', {'in': B['cube'], 'out': B['c3']}, dict(gain=[4 / 27.0, 4 / 27.0])); g.synth(t0, 'Arithmetic2@operation1', dict(in1=B['clip'], in2=B['c3'], out=0))
        g.play(T, W + '/nrt/pass_dry_unclipped.wav', B['st'])
        return g.render(W + '/nrt/mvnew_chain.wav', 156.6 + T, defdir=D)[int(round(T * SR)):]
    s = read(W + '/nrt/pass_sav.wav')[0]; a = summary(s)
    for name, extra, zero, per in (('new MetaVerb2, Lforate 1 (= installed)', {}, 0.073, PER), ('new MetaVerb2, Lforate 1.046', {'lforate': 1.046}, 0.09, PER / 1.046)):
        y = stage(extra, zero, per); b = summary(y)
        print(name, ': stage - Prism, dB:', ' '.join('%s %+.2f' % (k, b[k] - a[k]) for k in ('rms L', 'rms R', 'env 0.00-0.75', 'env 0.75-2.00', 'env 2.00-4.00', 'env 4.00-8.00')))
        print('     corr 1-3 s: Prism %.2f stage %.2f | first 250 ms residual per run:' % (a['corr 1.0-3.0'], b['corr 1.0-3.0']),
              np.round([10 * np.log10(((y[int(t * SR):int(t * SR) + 11025] - s[int(t * SR):int(t * SR) + 11025]) ** 2).sum() / (s[int(t * SR):int(t * SR) + 11025] ** 2).sum()) for t in run_starts()], 1), flush=True)
    os.remove(W + '/nrt/mvnew_chain.wav')
os.remove(W + '/nrt/mvnew_out.wav')
