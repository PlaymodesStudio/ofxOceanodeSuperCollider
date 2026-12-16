#!/usr/bin/env python3
"""RhythmBox Sub track: drawn notes at the right pitch, the From -> Note slide,
the AMP envelope ending the note, phase restart on every hit (so each hit
matches the kick it reinforces) without a click when a hit lands on a
sounding note."""
from pathlib import Path
import math
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/aliasingbox'))
sys.path.insert(0, str(ROOT / 'tools/rhythmbox_test'))
from render_test import message, bundle, read_wav

SCSYNTH = '/Applications/SuperCollider.app/Contents/Resources/scsynth'
RATE = 48000
STEP = .5   # 120 bpm, one step per beat

def compile_defs(out):
    classes = out / 'classes'; classes.mkdir()
    (classes / 'oceanodeParameter.sc').write_bytes((ROOT / 'synthdefs/Oceanode/oceanodeParameter.sc').read_bytes())
    config = out / 'config.yaml'
    config.write_text(f'includePaths:\n    - {ROOT}/sclang/SCClassLibrary\n    - {classes}\nexcludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    (out / 'tracks.scd').write_bytes((ROOT / 'synthdefs/Defaults/RhythmBox/scRhythmBoxTracks.scd').read_bytes())
    script = out / 'compile.scd'
    script.write_text(f'Archive.archiveDir="{out}";\n"{out / "tracks.scd"}".load;\n0.exit;\n')
    result = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(config), str(script)],
                            capture_output=True, text=True, timeout=120, stdin=subprocess.DEVNULL)
    assert 'RhythmBox typed dry sources written' in result.stdout, result.stdout + result.stderr
    return out / 'CompiledSynthdefs/RhythmBox/RhythmBoxSubTrack.scsyndef'

def render(out, synthdef, args, steps=(1.,) * 4, pitches=(0,) * 4, seconds=2.4):
    events = [(0., message('/d_recv', synthdef.read_bytes())), (.01, message('/g_new', 1, 0, 0)),
              (.05, message('/s_new', 'RhythmBoxSubTrack', 1000, 1, 1, 'play', 0., 'out', 0, 'mixOut', 16,
                            'stepBus', 0, 'gateBus', 1, 'bpm', 120., 'stepsPerBeat', 1., 'numSteps', float(len(steps)),
                            'kickStartNote', 33., 'kickEndNote', 33., 'envAttack', .003, 'envHoldSteps', 1.,
                            'envDecay', .3, 'envCurveD', -4., *args)),
              (.06, message('/n_setn', 1000, 'stepOn', 64, *(list(steps) + [0.] * (64 - len(steps))))),
              (.06, message('/n_setn', 1000, 'stepPitch', 64, *([float(p) for p in pitches] + [0.] * (64 - len(pitches))))),
              (.1, message('/n_set', 1000, 'play', 1.)), (seconds, message('/g_freeAll', 1))]
    osc = out / 'score.osc'
    osc.write_bytes(b''.join(bundle(t, [c]) for t, c in sorted(events, key=lambda e: e[0])))
    wav = out / 'render.wav'; wav.unlink(missing_ok=True)
    subprocess.run([SCSYNTH, '-N', str(osc), '_', str(wav), str(RATE), 'WAV', 'float',
                    '-U', '/Applications/SuperCollider.app/Contents/Resources/plugins', '-o', '2', '-i', '0',
                    '-a', '1024', '-c', '512', '-m', '65536', '-w', '4096', '-D', '0'],
                   capture_output=True, text=True, timeout=60)
    samples, channels, rate = read_wav(wav)
    return [samples[i] for i in range(0, len(samples), channels)]

def onset(x, after=0.):
    return next(i for i in range(int(after * RATE), len(x)) if abs(x[i]) > 1e-4)

def freq(x, a, b):
    """Frequency from upward zero crossings between a and b seconds."""
    i0, i1 = int(a * RATE), int(b * RATE)
    ups = [i + x[i] / (x[i] - x[i + 1]) for i in range(i0, i1) if x[i] <= 0 < x[i + 1]]
    return (len(ups) - 1) * RATE / (ups[-1] - ups[0])

def rms(x, a, b):
    part = x[int(a * RATE):int(b * RATE)]
    return math.sqrt(sum(v * v for v in part) / max(len(part), 1))

with tempfile.TemporaryDirectory(prefix='rhythmbox-sub-') as directory:
    out = Path(directory)
    synthdef = compile_defs(out)

    # Drawn notes: A1, C2, E1, A2 from the PITCH lane.
    x = render(out, synthdef, (), pitches=(0, 3, -5, 12))
    t0 = onset(x) / RATE
    for hit, semis in enumerate((0, 3, -5, 12)):
        expected = 55 * 2 ** (semis / 12)
        got = freq(x, t0 + hit * STEP + .03, t0 + hit * STEP + .3)
        assert abs(got / expected - 1) < .003, (hit, got, expected)
    print('PASS: notes from the PITCH lane: 55.0, 65.4, 41.2, 110.0 Hz within 0.3%')

    # Balance2 at the centre gives each side 0.707 of the sine. AMP envelope: hold one step (0.5 s) then a 0.3 s decay -> silent before the next note's slot.
    x = render(out, synthdef, (), steps=(1., 0., 0., 0.))
    t0 = onset(x) / RATE
    assert rms(x, t0 + .05, t0 + .45) > .45, rms(x, t0 + .05, t0 + .45)
    assert rms(x, t0 + .85, t0 + 1.4) < 1e-5, rms(x, t0 + .85, t0 + 1.4)
    print('PASS: AMP envelope: full level for the held step, silent after the decay')

    # Slide From A2 (45) to A1 (33) over 0.1 s.
    x = render(out, synthdef, ('kickStartNote', 45., 'kickPitchDecay', .1, 'kickPitchCurve', 0.), steps=(1., 0., 0., 0.))
    t0 = onset(x) / RATE
    start, end = freq(x, t0 + .002, t0 + .03), freq(x, t0 + .15, t0 + .4)
    assert start > 85 and abs(end / 55 - 1) < .003, (start, end)
    print(f'PASS: slide From 45 to Note 33: starts near {start:.0f} Hz, settles at {end:.1f} Hz')

    # Phase restarts on every hit: each hit, once the dip is over, matches the first hit sample for sample.
    x = render(out, synthdef, ('envHoldSteps', 4.), steps=(1.,) * 4, pitches=(0, 0, 0, 0))
    t0 = onset(x)
    first = x[t0 + 200:t0 + 4000]
    for hit in (1, 2, 3):
        k = t0 + hit * int(STEP * RATE)
        later = x[k + 200:k + 4000]
        assert max(abs(a - b) for a, b in zip(first, later)) < 1e-3, hit
    print('PASS: every hit restarts the sine at the same phase (aligned with the kick)')

    # No click when a hit lands on a sounding note: the phase jump happens inside
    # a 1.5 ms dip, so the largest sample-to-sample step stays a small fraction of
    # the 0.7 a bare phase reset can make (the dip's own slope, ~0.015 at most).
    for hit in (1, 2, 3):
        k = t0 + hit * int(STEP * RATE)
        jump = max(abs(x[i + 1] - x[i]) for i in range(k - 200, k + 400))
        assert jump < .02, (hit, jump)
    print(f'PASS: retrigger over a sounding note: largest step {jump:.4f} (a bare reset can jump 0.7)')

    # Harmonic adds the octave without raising the peak much.
    x = render(out, synthdef, ('subHarm', 1.), steps=(1., 0., 0., 0.))
    t0 = onset(x) / RATE
    seg = x[int((t0 + .05) * RATE):int((t0 + .4) * RATE)]
    assert max(abs(v) for v in seg) < 1.2 * .7072
    print('PASS: Harmonic 1 stays under 1.2x the plain sine peak')

    def harmonics(x, a, b, f0, n=6):
        """Amplitude of the first n harmonics of f0 between a and b seconds."""
        i0, i1 = int(a * RATE), int(b * RATE)
        seg = x[i0:i1]
        return [abs(sum(v * complex(math.cos(2 * math.pi * f0 * k * j / RATE), -math.sin(2 * math.pi * f0 * k * j / RATE))
                        for j, v in enumerate(seg))) * 2 / len(seg) for k in range(1, n + 1)]

    # FM Index 0 is the pure sine (the default), sample for sample.
    plain = render(out, synthdef, (), steps=(1., 0., 0., 0.))
    zero = render(out, synthdef, ('subFMRatio', 2., 'subFMIndex', 0.), steps=(1., 0., 0., 0.))
    assert max(abs(a - b) for a, b in zip(plain, zero)) == 0
    print('PASS: FM Index 0: identical to the pure sine')

    # Ratio 1, Index 2: harmonics 2-4 appear, still a 55 Hz pitch.
    fm = render(out, synthdef, ('subFMRatio', 1., 'subFMIndex', 2.), steps=(1., 0., 0., 0.))
    t0 = onset(fm) / RATE
    h = harmonics(fm, t0 + .05, t0 + .05 + 20 / 55, 55)
    hp = harmonics(plain, t0 + .05, t0 + .05 + 20 / 55, 55)
    assert hp[1] < .01 and h[1] > .1 and h[2] > .1, (h, hp)
    print('PASS: FM Ratio 1 Index 2: 2nd ' + f'{h[1]:.2f}, 3rd {h[2]:.2f} (pure sine 2nd {hp[1]:.3f})')

    # Decay 0.05 s: harmonics at the start, pure sine later; every hit the same.
    fmd = render(out, synthdef, ('subFMRatio', 1., 'subFMIndex', 3., 'subFMDecay', .05, 'envHoldSteps', 4.))
    t0 = onset(fmd)
    early = harmonics(fmd, t0 / RATE + .004, t0 / RATE + .004 + 1 / 55, 55)
    late = harmonics(fmd, t0 / RATE + .3, t0 / RATE + .3 + 8 / 55, 55)   # whole cycles: no leakage
    assert early[1] > .1 and late[1] < .005, (early, late)
    first = fmd[t0 + 200:t0 + 4000]
    for hit in (1, 2, 3):
        k = t0 + hit * int(STEP * RATE)
        assert max(abs(a - b) for a, b in zip(first, fmd[k + 200:k + 4000])) < 1e-3, hit
    print('PASS: FM Decay 50 ms: bright attack, pure sine after; identical on every hit')
