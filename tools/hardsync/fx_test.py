#!/usr/bin/env python3
"""ChorusPro (Classic + Hyper) / PhaserPro: build (n = 2), stability, levels, width, notch movement; demo renders
with SyncPro through each effect.  python3 tools/hardsync/fx_test.py"""
import sys, pathlib
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import hardsync_test as H
C = H.C; W = H.WORK; SR = H.SR


def noise_def():
    d = W / 'fxdefs'; d.mkdir(parents=True, exist_ok=True)
    C._run(W / 'fx_run', f'''d = "{d}";
SynthDef(\\FxPink2, {{ RandSeed.ir(1, 7); Out.ar(\\out.kr(16), PinkNoise.ar(\\amp.kr(0.25)) ! 2) }}).writeDefFile(d);''')
    return d / 'FxPink2.scsyndef'


def width(y):
    L, R = y; return ((L - R) / 2).std() / (((L + R) / 2).std() + 1e-12), np.corrcoef(L, R)[0, 1]


def main():
    cho = C.build(W / 'build', 'Effect/Time/Phase/ChorusPro.scd', 2)[0]
    pha = C.build(W / 'build', 'Effect/Time/Phase/PhaserPro.scd', 2)[0]
    syn = C.build(W / 'build', 'Source/Sync/SyncPro.scd', 2)[0]
    pink = noise_def()
    def run(fx, name, kw, src='pink', dur=4.0, wav='fx.wav'):
        s = C.Score().load(fx, pink, syn)
        if src == 'pink': s.at(0, '/s_new', 'FxPink2', 900, 1, 0, 'out', 16.0)
        else:
            s.new(0, 'SyncPro2', 900, out=16, pitch=[36, 36], gate=[1, 1]); s.set(1.07, 900, gate=[0, 0])
        s.at(0, '/s_new', name, 1000, 1, 0, 'in', 16.0, 'out', 0.0); s.set(0, 1000, **kw)
        y = s.render(W / wav, dur, channels=2)
        assert np.isfinite(y).all(), (name, kw)
        return y
    # chorus: width from a mono (duplicated) source, level vs dry
    dry = run(cho, 'ChorusPro2', dict(mix=[0, 0]))
    for kw in [dict(), dict(voices=[1, 1]), dict(voices=[4, 4], depth=[6, 6], rate=[3, 3]), dict(spread=[0, 0]),
               dict(mode=1), dict(mode=1, voices=[6, 6], mix=[1, 1]), dict(mode=1, voices=[6, 6], rate=[8, 8], depth=[10, 10])]:
        y = run(cho, 'ChorusPro2', kw)
        sm, cr = width(y[:, SR:]); print('ChorusPro %-45s side/mid %.2f corr %.2f  rms %+.1f dB re dry  peak %.2f' %
              (kw or 'defaults', sm, cr, C.db(C.rms(y[0, SR:]) / C.rms(dry[0, SR:])), np.abs(y).max()))
    # phaser: notches move (spectral flux of the wet), stable at the extremes
    for kw in [dict(), dict(stages=[16, 16], feedback=[0.95, 0.95]), dict(stages=[16, 16], feedback=[-0.95, -0.95], rate=[20, 20], depth=[8, 8]),
               dict(lfoshape=[2, 2]), dict(envamt=[4, 4]), dict(stages=[2, 2], feedback=[0, 0])]:
        y = run(pha, 'PhaserPro2', kw)
        m = y[0, SR:]; frames = [np.abs(np.fft.rfft(m[i:i + 2048] * np.hanning(2048))) for i in range(0, len(m) - 2048, 4800)]
        # notch depth: spread of the smoothed spectrum (max/min in 200 Hz..8 kHz) of one frame
        f = np.fft.rfftfreq(2048, 1 / SR); band = (f > 200) & (f < 8000)
        depths = [C.db(np.convolve(F, np.ones(5) / 5, 'same')[band].max() / np.convolve(F, np.ones(5) / 5, 'same')[band].min()) for F in frames]
        sm, cr = width(y[:, SR:])
        print('PhaserPro %-60s notch depth %.0f dB  side/mid %.2f  peak %.2f' % (kw or 'defaults', np.median(depths), sm, np.abs(y).max()))


def demo():
    cho = C.build(W / 'build', 'Effect/Time/Phase/ChorusPro.scd', 2)[0]
    pha = C.build(W / 'build', 'Effect/Time/Phase/PhaserPro.scd', 2)[0]
    syn = C.build(W / 'build', 'Source/Sync/SyncPro.scd', 2)[0]
    for fx, name, wav in [(cho, 'ChorusPro2', 'syncpro_choruspro.wav'), (pha, 'PhaserPro2', 'syncpro_phaserpro.wav')]:
        s = C.Score().load(fx, syn)
        s.new(0, 'SyncPro2', 900, out=16, pitch=[36, 36], gate=[1, 1]); s.set(1.07, 900, gate=[0, 0])
        s.at(0, '/s_new', name, 1000, 1, 0, 'in', 16.0, 'out', 0.0)
        y = s.render(W / wav, 1.8, channels=2); print(wav, 'side/mid %.2f corr %.2f' % width(y))


if __name__ == '__main__':
    demo() if '--demo' in sys.argv else main()
