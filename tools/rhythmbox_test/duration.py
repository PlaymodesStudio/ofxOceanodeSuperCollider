#!/usr/bin/env python3
"""Per-step Duration (DUR tab): Duration 1 is sample-identical to the SynthDef
before the lane existed, and a shorter step goes silent when it should, on
every hit (not only the first)."""
from pathlib import Path
import math
import struct
import subprocess
import sys
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/aliasingbox'))
from render_test import message, bundle, read_wav

SCSYNTH = '/Applications/SuperCollider.app/Contents/Resources/scsynth'
RATE = 48000
STEP = .5          # seconds per step (120 bpm, 1 step per beat)
SOUND = .4         # seconds of the test sample

def compile_defs(out, name, source_bytes):
    folder = out / name; folder.mkdir()
    classes = folder / 'classes'; classes.mkdir()
    (classes / 'oceanodeParameter.sc').write_bytes((ROOT / 'synthdefs/Oceanode/oceanodeParameter.sc').read_bytes())
    config = folder / 'config.yaml'
    config.write_text(f'includePaths:\n    - {ROOT}/sclang/SCClassLibrary\n    - {classes}\nexcludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    (folder / 'tracks.scd').write_bytes(source_bytes)
    script = folder / 'compile.scd'
    script.write_text(f'Archive.archiveDir="{folder}";\n"{folder / "tracks.scd"}".load;\n0.exit;\n')
    result = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(config), str(script)],
                            capture_output=True, text=True, timeout=120, stdin=subprocess.DEVNULL)
    assert 'RhythmBox typed dry sources written' in result.stdout, result.stdout + result.stderr
    return folder / 'CompiledSynthdefs/RhythmBox'

def render(out, defs, kind, dur=None, extra=()):
    name = f'RhythmBox{kind}Track'
    events = [(0., message('/d_recv', (defs / f'{name}.scsyndef').read_bytes())),
              (.01, message('/g_new', 1, 0, 0)),
              (.01, message('/b_allocRead', 0, str(out / 'tone.wav'), 0, 0)),
              (.05, message('/s_new', name, 1000, 1, 1, 'bufnum', 0, 'play', 0., 'out', 0, 'mixOut', 16,
                            'stepBus', 0, 'gateBus', 1, 'bpm', 120., 'stepsPerBeat', 1., 'numSteps', 4.,
                            'envDecay', .3, *extra)),
              (.06, message('/n_setn', 1000, 'stepOn', 64, *([1.] * 64)))]
    if dur is not None:
        events.append((.06, message('/n_setn', 1000, 'stepDur', 64, *([dur] * 64))))
    events += [(.1, message('/n_set', 1000, 'play', 1.)), (2.4, message('/g_freeAll', 1)), (2.5, message('/c_set', 0, 0.))]
    osc = out / 'score.osc'
    osc.write_bytes(b''.join(bundle(t, [command]) for t, command in sorted(events, key=lambda e: e[0])))
    wav = out / 'render.wav'
    wav.unlink(missing_ok=True)
    subprocess.run([SCSYNTH, '-N', str(osc), '_', str(wav), str(RATE), 'WAV', 'float',
                    '-U', '/Applications/SuperCollider.app/Contents/Resources/plugins',
                    '-o', '2', '-i', '0', '-a', '1024', '-c', '512', '-m', '65536', '-w', '4096', '-D', '0'], capture_output=True, text=True, timeout=60)
    samples, channels, rate = read_wav(wav)   # scsynth may exit -11 at shutdown: the file is the gate
    assert rate == RATE and len(samples) > RATE * channels
    return [samples[i] for i in range(0, len(samples), channels)]

def rms(x, a, b):
    part = x[int(a * RATE):int(b * RATE)]
    return math.sqrt(sum(v * v for v in part) / max(len(part), 1))

with tempfile.TemporaryDirectory(prefix='rhythmbox-duration-') as directory:
    out = Path(directory)
    with wave.open(str(out / 'tone.wav'), 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<hh', *([int(20000 * math.sin(2 * math.pi * 220 * i / RATE))] * 2))
                               for i in range(int(SOUND * RATE))))
    before = compile_defs(out, 'before', subprocess.check_output(
        ['git', '-C', str(ROOT), 'show', (sys.argv[1] if len(sys.argv) > 1 else 'f73186c')
         + ':synthdefs/Defaults/RhythmBox/scRhythmBoxTracks.scd']))
    now = compile_defs(out, 'now', (ROOT / 'synthdefs/Defaults/RhythmBox/scRhythmBoxTracks.scd').read_bytes())

    for kind in ['Sample', 'Slice', 'Kick', 'Noise', 'Snare', 'Click']:
        extra = ('stepSliceEnd', 1.) if kind == 'Slice' else ()
        old, new = render(out, before, kind), render(out, now, kind)
        assert rms(old, 0, 2.3) > 1e-4, kind
        if kind in ['Noise', 'Snare']:   # noise generators: seeds differ per render, compare the level
            assert abs(rms(old, 0, 2.3) - rms(new, 0, 2.3)) < .05 * rms(old, 0, 2.3), kind
            print(f'PASS: {kind} Duration 1: same level as before')
        else:
            diff = max(abs(a - b) for a, b in zip(old, new))
            assert len(old) == len(new) and diff == 0, (kind, diff)
            print(f'PASS: {kind} Duration 1: sample-identical to the SynthDef before the lane')

    # Half duration: sample 0.4 s -> cut at 0.2 s; kick envelope 0.3 s -> cut at 0.15 s.
    # Noise envelope 0.3 + 0.1 s release -> cut at 0.2 s.
    for kind, cut in [('Sample', SOUND / 2), ('Slice', SOUND / 2), ('Kick', .15), ('Sub', .15), ('Noise', .2)]:
        full = render(out, now, kind, 1., ('durFade', .005))
        half = render(out, now, kind, .5, ('durFade', .005))
        first = next(i / RATE for i, v in enumerate(full) if abs(v) > 1e-3)
        for hit in range(4):
            t = first + hit * STEP
            assert rms(full, t + cut + .02, t + cut + .08) > 1e-3, (kind, hit, 'full is silent')
            assert rms(half, t + .01, t + cut - .01) > .4 * rms(full, t + .01, t + cut - .01), (kind, hit, 'half too quiet before the cut')
            assert rms(half, t + cut + .02, t + STEP - .02) < 1e-5, (kind, hit, rms(half, t + cut + .02, t + STEP - .02))
        print(f'PASS: {kind} Duration 0.5: plays then silent {cut * 1000:.0f} ms after each of 4 hits')

    # A longer fade is heard after the cut.
    slow = render(out, now, 'Sample', .5, ('durFade', .1, 'durCurve', 0.))
    first = next(i / RATE for i, v in enumerate(slow) if abs(v) > 1e-3)
    assert rms(slow, first + .22, first + .28) > 1e-2 and rms(slow, first + .32, first + .38) < 1e-5
    print('PASS: Sample Duration 0.5 with a 100 ms fade: fades, then silent')

    # ARP children (8 per second here) inherit the step's duration: 0.25 x 0.4 s = 0.1 s each.
    arp = ('arpEnabled', 1., 'globalArpEnabled', 1., 'globalArpSpeed', 4., 'arpInterval', 0., 'durFade', .003)
    full, short = render(out, now, 'Sample', 1., arp), render(out, now, 'Sample', .25, arp)
    first = next(i / RATE for i, v in enumerate(full) if abs(v) > 1e-3)
    for child in range(12):
        t = first + child * .125
        assert rms(full, t + .108, t + .12) > 1e-2, child
        assert rms(short, t + .02, t + .09) > 1e-2, child
        assert rms(short, t + .108, t + .12) < 1e-5, (child, rms(short, t + .108, t + .12))
    print('PASS: Sample with ARP, Duration 0.25: each of 12 child hits is cut at 100 ms')
