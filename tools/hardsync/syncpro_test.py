#!/usr/bin/env python3
"""SyncPro: render the reference-like note (C2, 1.07 s gate) on two channels (left / right) and
compare it with a reference WAV: harmonic levels over time, slave ratio (cepstrum), stereo,
aliasing at a high note, NaN / level checks. Writes renders/syncpro_note.wav and a comparison PNG.
  python3 tools/hardsync/syncpro_test.py [reference.wav]
"""
import sys, pathlib, wave
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import hardsync_test as H
C = H.C; W = H.WORK; SR = H.SR


def read(path):
    w = wave.open(str(path)); sr = w.getframerate(); ch = w.getnchannels()
    raw = w.readframes(w.getnframes())
    x = (np.frombuffer(raw, dtype=np.int16) / 32768.0) if w.getsampwidth() == 2 else np.frombuffer(raw, dtype=np.float32)
    return x.reshape(-1, ch).T.astype(np.float64), sr


def table(x, sr, f0=65.41, label=''):
    M = x.mean(axis=0); T = sr / f0; Wn = 8192
    print(label)
    print(' t    ratio  H1..H16 (dB re frame max)')
    for t in np.arange(0.0, 1.06, 0.1):
        s = int(t * sr); seg = M[s:s + Wn]; seg = np.pad(seg, (0, Wn - len(seg)))
        P = np.abs(np.fft.rfft(seg * np.blackman(Wn))); fr = np.fft.rfftfreq(Wn, 1 / sr)
        h = np.array([P[np.abs(fr - k * f0) < f0 * 0.3].max() for k in range(1, 17)])
        h = 20 * np.log10(h / h.max() + 1e-9)
        seg2 = M[s:s + 4096] * np.hanning(min(4096, len(M[s:s + 4096])))
        c = np.fft.irfft(np.log(np.abs(np.fft.rfft(seg2, 4096)) + 1e-6))
        lo, hi = int(T / 40), int(T / 2.2); ratio = T / (lo + np.argmax(c[lo:hi]))
        print('%.1f %6.1f  ' % (t, ratio) + ' '.join('%3.0f' % v for v in h))
    L, R = x[0], x[-1]; Mi = (L + R) / 2; Si = (L - R) / 2
    print('side/mid rms %.2f  corr %.2f  peak %.2f' % (Si.std() / (Mi.std() + 1e-12), np.corrcoef(L, R)[0, 1], np.abs(x).max()))


def main():
    p = C.build(W / 'build', 'Source/Sync/SyncPro.scd', 2)[0]
    s = C.Score().load(p)
    s.new(0, 'SyncPro2', 1000, out=0, pitch=[36, 36], gate=[1, 1])
    s.set(1.07, 1000, gate=[0, 0])
    y = s.render(W / 'syncpro_note.wav', 1.48, channels=2)
    assert np.isfinite(y).all(), 'NaN'
    table(y, SR, label='SyncPro (C2, 2 channels as L/R)')
    if len(sys.argv) > 1:
        r, sr = read(sys.argv[1]); table(r, sr, f0=65.2, label='\nreference')
    # high note: aliasing with the sweep frozen at its top (ratio 28 at C6 is far above Nyquist: clamped)
    for note, rs in [(72, 8), (84, 6), (96, 28)]:
        s = C.Score().load(p)
        s.new(0, 'SyncPro2', 1000, out=0, pitch=[note, note], gate=[1, 1], ratiostart=[rs, rs], ratioend=[rs, rs], unison=[1, 1], drive=[0, 0], body=[0, 0])
        z = s.render(W / 'syncpro_high.wav', 1.0, channels=2)[0][int(0.3 * SR):]
        assert np.isfinite(z).all()
        _, al = H.harmonics(z, 440 * 2 ** ((note - 69) / 12), 200)
        print('note %d ratio %d: off-harmonic %.1f dB, rms %.3f' % (note, rs, al, C.rms(z)))


if __name__ == '__main__' and '--demo' not in sys.argv:
    main()


def demo():
    """syncpro_note.wav (dry, 2 channels) and syncpro_chorus.wav (through a test-only stereo chorus)."""
    p = C.build(W / 'build', 'Source/Sync/SyncPro.scd', 2)[0]
    d = W / 'demodefs'; d.mkdir(parents=True, exist_ok=True)
    C._run(W / 'demo_run', f'''d = "{d}";
SynthDef(\\TestChorus, {{   // test only: two slow modulated delays per side, opposite phases
    var x = In.ar(\\in.kr(16), 2), mono = x.sum * 0.5;
    var wet = [0, 1].collect {{ |s| 2.collect {{ |k| DelayC.ar(mono, 0.03,
        0.009 + (SinOsc.ar([0.31, 0.47][k], (s + (k * 0.5)) * pi) * 0.0035)) }}.sum * 0.5 }};
    Out.ar(0, (x * 0.6) + (wet * 0.7));
}}).writeDefFile(d);''')
    for name, out in [('syncpro_note', 0), ('syncpro_chorus', 16)]:
        s = C.Score().load(p, d / 'TestChorus.scsyndef')
        s.new(0, 'SyncPro2', 1000, out=out, pitch=[36, 36], gate=[1, 1])
        if out: s.at(0, '/s_new', 'TestChorus', 1001, 1, 0, 'in', 16.0)
        s.set(1.07, 1000, gate=[0, 0])
        y = s.render(W / (name + '.wav'), 1.6, channels=2)
        print(name, 'side/mid %.2f corr %.2f peak %.2f' % (((y[0] - y[1]) / 2).std() / (((y[0] + y[1]) / 2).std()), np.corrcoef(y[0], y[1])[0, 1], np.abs(y).max()))


if __name__ == '__main__' and '--demo' in sys.argv:
    demo()
