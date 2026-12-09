#!/usr/bin/env python3
"""ReeseBass demo renders (48 kHz mono WAV, one per patch + all in a row).   demo.py <work dir> <out dir>
Each patch plays the same two-bar riff; some have an LFO cabled into the filter's cutoff."""
import sys, pathlib, wave
from common import *
work, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
H = helpers(work); D, _ = build(work, 'Source/Special/reesebass.scd', 1)
RIFF = [(0, 1.5, 29), (1.5, 0.5, 29), (2, 1, 32), (3, 0.5, 29), (3.5, 0.5, 41), (4, 1.5, 27), (5.5, 0.5, 27), (6, 0.75, 34), (6.75, 0.25, 34), (7, 1, 36)]   # beat, beats, note
PATCHES = {   # name: (bpm, controls, cutoff LFO as (cycles per beat, low note, high note) or None)
    '1_classic_reese':  (172, dict(unison=2, detune=18, retrig=0, drive=6, drive2=0, cutp=84, res=0.15, cutp2=120, ott=0.25, notchdepth=0.6, notchrate=0.12, sub=0.8, release=0.12), None),
    '2_neuro_default':  (172, dict(), None),
    '3_neuro_bandpass': (172, dict(unison=3, detune=28, drive=24, curve=1, filter=1, res=0.55, drive2=18, curve2=2, cutp2=116, ott=0.85, notchamt=20, notchrate=0.6, fm=0.15, fmratio=2), (0.5, 62, 104)),
    '4_dubstep_growl':  (140, dict(unison=4, detune=35, fm=0.35, fmratio=1, drive=28, curve=3, filter=1, res=0.7, drive2=22, curve2=2, cutp2=110, res2=0.3, ott=1, notchdepth=1, notchwidth=0.7, notchamt=24, notchrate=1.3, sub=0.85), (1.5, 58, 100)),
    '5_fold_metal':     (172, dict(unison=2, detune=9, drive=30, curve=2, cutp=100, res=0.4, drive2=12, curve2=1, filter2=0, cutp2=118, ott=0.7, notchdepth=0.8, notchspread=14, notchrate=2.2, notchamt=9), (0.25, 70, 112)),
}
everything = []
for name, (bpm, kw, lfo) in PATCHES.items():
    beat = 60 / bpm; s = Score().load(H, D)
    if lfo: s.new(0, 'RBLfo', 901, action=0, out=18, freq=lfo[0] / beat, lo=lfo[1], hi=lfo[2])
    s.new(0, 'ReeseBass1', 1000, out=0, levels=0.9, **kw)
    if lfo: s.cable(0, 1000, 'cutp', 18)
    for bar in range(2):
        for b, l, note in RIFF:
            t = 0.05 + (bar * 8 + b) * beat
            s.set(t, 1000, pitch=note, gate=1).set(t + l * beat * 0.92, 1000, gate=0)
    x = s.render(work / 'demo.wav', 0.05 + 16 * beat + 0.6, 1)[0]
    p = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; fr = np.fft.rfftfreq(len(x), 1 / SR); tot = np.sum(p)
    bands = ' '.join('%s %5.1f' % (nm, 10 * np.log10(np.sum(p[(fr >= a) & (fr < b)]) / tot + 1e-12)) for nm, a, b in (('<100', 20, 100), ('100-400', 100, 400), ('400-2k', 400, 2000), ('2k-8k', 2000, 8000), ('>8k', 8000, 24000)))
    print('%-17s rms %5.1f dB peak %.2f crest %4.1f dB   band energy dB of total: %s' % (name, db(rms(x)), np.max(np.abs(x)), db(np.max(np.abs(x))) - db(rms(x)), bands))
    assert np.all(np.isfinite(x))
    for path, data in ((out / (name + '.wav'), x),): 
        with wave.open(str(path), 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(data, -1, 1) * 32767).astype('<i2').tobytes())
    everything += [x, np.zeros(SR // 3)]
with wave.open(str(out / 'reesebass_demo.wav'), 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(np.concatenate(everything), -1, 1) * 32767).astype('<i2').tobytes())
print('written to', out)
