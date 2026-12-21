#!/usr/bin/env python3
"""BeatRepeat Pro on the grid when an FX track sets its Repeat for a block (app's scsynth, installed SynthDef).

    python3 tools/fx_track/beatrepeat_sync_test.py

A click on a bar line at 132 BPM, BeatRepeat Pro's Go on that bar line, Repeat changed for the block from a
sixteenth (16) to a dotted beat (2.667). The repetitions of the click must land every dotted beat after it.
  - "same instant": Repeat sent with Go (what the FX track did): the SynthDef reads Repeat a block late, so the
    first capture keeps the old length and every repetition is off the grid.
  - "lead": Repeat sent 1/32 beat before (ofxOceanodeTimelineFxTracks.inl kFxValueLeadBeats).
  - BeatRepeat Pro's Limiter (on by default) looks 10 ms ahead: everything it plays is 10 ms late. The FX track
    makes its BeatRepeat Pro with the Limiter off. On the grid: lead and no limiter.
"""
import math, pathlib, struct, subprocess, sys, tempfile
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from routing_test import message, bundle, write_wav, read_wav, OA, SCSYNTH, PLUGINS

SR, BPM = 48000, 132.0
BEAT = 60.0 / BPM
DEF = OA / 'Synthdefs/Defaults/BeatRepeatPro/BeatRepeatPro2.scsyndef'
WORK = pathlib.Path(tempfile.gettempdir()) / 'oceanode_fx_track_test'


def render(lead_beats, limiter, division=4 / 1.5):
    T = 4 * BEAT                       # the bar line (beat 4)
    dur = T + 8 * BEAT
    frames = [(0.0, 0.0)] * int(SR * dur)
    click = int(round(T * SR))
    frames[click] = (1.0, 1.0)         # the click on the bar line, nothing else
    inp = WORK / 'br_in.wav'; write_wav(inp, frames, 2)
    set2 = lambda name, v: message('/n_setn', 1000, name, 2, float(v), float(v))
    score = bundle(0.0, [message('/d_recv', DEF.read_bytes())])
    score += bundle(0.0, [message('/s_new', 'BeatRepeatPro2', 1000, 1, 0, 'in', 2, 'out', 0),
                          set2('bpm', BPM), set2('division', 16), set2('mix', 1), set2('levels', 1), set2('go', 0), set2('limiter', limiter)])
    if lead_beats > 0:
        score += bundle(T - lead_beats * BEAT, [set2('division', division)])
        score += bundle(T, [set2('go', 1)])
    else:
        score += bundle(T, [set2('go', 1), set2('division', division)])
    score += bundle(dur, [message('/c_set', 0, 0.0)])
    osc = WORK / 'br.osc'; osc.write_bytes(score)
    wav = WORK / 'br_out.wav'; wav.unlink(missing_ok=True)
    subprocess.run([str(SCSYNTH), '-N', str(osc), str(inp), str(wav), str(SR), 'WAV', 'float', '-o', '2', '-i', '2',
                    '-z', '64', '-D', '0', '-m', '262144', '-U', PLUGINS], capture_output=True, text=True, timeout=300)
    out = [f[0] for f in read_wav(wav)]
    # Peaks after the live click: the repetitions.
    peaks, n = [], click + int(0.02 * SR)
    while n < len(out):
        if abs(out[n]) > 0.3:
            peaks.append(n); n += int(0.02 * SR)
        else: n += 1
    L = 60.0 / BPM * 4 / division
    errors = [((p - click) / SR - (k + 1) * L) * 1000 for k, p in enumerate(peaks[:4])]
    return peaks, errors


def main():
    WORK.mkdir(exist_ok=True)
    failures = 0
    for label, lead, limiter in (('same instant, limiter on (before)', 0.0, 1), ('lead 1/32, limiter on', 1.0 / 32, 1),
                                 ('lead 1/32, limiter off (now)', 1.0 / 32, 0)):
        peaks, errors = render(lead, limiter)
        ok = len(errors) >= 3 and all(abs(e) < 0.5 for e in errors)
        print(f"{label:34s} repetitions off the dotted-beat grid by (ms): {', '.join(f'{e:+.2f}' for e in errors)}  {'on the grid' if ok else 'OFF'}")
        if limiter == 0 and not ok: failures += 1
    print('PASS' if failures == 0 else 'FAIL')
    return failures


if __name__ == '__main__':
    sys.exit(main())
