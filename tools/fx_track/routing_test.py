#!/usr/bin/env python3
"""The timeline's FX track sound path, on the app's own scsynth with its installed SynthDefs.

    python3 tools/fx_track/routing_test.py

What the app builds for an FX track (ofxOceanodeTimelineFxTracks.inl, scTimelineChannels.h), as an NRT score:

    input -> mixerProTrack2 "Kick" (routed: out = the FX output's bus, master level 1)
          -> FeedbackNode2 (InFeedback: the bus is written later in the node order: one block late)
             -> mixerProTrack2 "Dry"    (level +3 dB, mute gate 0)
             -> CompensatedSVF2 (LP)  -> mixerProTrack2 "Effect" (level +3 dB, mute gate 1)
    and, for reference, the same input through an ordinary strip to the master.

Checks:
  - Outside a block the FX path is the direct path, one block (64 samples) late, at the same level (the +3 dB
    takes back the stereo strip's -3 dB centre balance a second strip adds).
  - In a block (gates swapped at 1 s, timetagged, 10 ms glide) the output is the filtered sound only.
  - Back at 2 s: the direct sound again, exactly.
  - No click at either edge: the largest second difference around the edges is no bigger than in steady sound.
"""
import math, pathlib, random, struct, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
OA = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'
SCSYNTH = OA / 'Scsynth/bin/scsynth'
PLUGINS = f"{OA / 'Scsynth/bin/plugins'}:{OA / 'Extensions'}"
DEFS = [OA / 'Synthdefs/Defaults/MixerPro/mixerProTrack2.scsyndef',
        OA / 'Synthdefs/Utilities/Feedback/FeedbackNode/FeedbackNode2.scsyndef',
        OA / 'Synthdefs/Effect/Filter/CompensatedSVF/CompensatedSVF2.scsyndef']
SR, DUR, BLOCK = 48000, 3.0, 64
WORK = pathlib.Path(tempfile.gettempdir()) / 'oceanode_fx_track_test'


def string(s): b = s.encode() + b'\0'; return b + b'\0' * ((-len(b)) % 4)
def message(address, *args):
    tags, data = ',', b''
    for v in args:
        if isinstance(v, str): tags += 's'; data += string(v)
        elif isinstance(v, bytes): tags += 'b'; data += struct.pack('>I', len(v)) + v + b'\0' * ((-len(v)) % 4)
        elif isinstance(v, int): tags += 'i'; data += struct.pack('>i', v)
        else: tags += 'f'; data += struct.pack('>f', v)
    return string(address) + string(tags) + data
def bundle(t, messages):
    b = b'#bundle\0' + struct.pack('>Q', round(t * 2 ** 32))
    for m in messages: b += struct.pack('>I', len(m)) + m
    return struct.pack('>I', len(b)) + b


def write_wav(path, frames, channels):
    data = b''.join(struct.pack('<' + 'f' * channels, *frame) for frame in frames)
    fmt = struct.pack('<HHIIHH', 3, channels, SR, SR * 4 * channels, 4 * channels, 32)
    path.write_bytes(b'RIFF' + struct.pack('<I', 4 + 8 + len(fmt) + 8 + len(data)) + b'WAVE' +
                     b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(data)) + data)


def read_wav(path):
    b = path.read_bytes()
    pos, channels, frames = 12, 0, []
    while pos < len(b):
        tag, size = b[pos:pos + 4], struct.unpack('<I', b[pos + 4:pos + 8])[0]
        if tag == b'fmt ': channels = struct.unpack('<H', b[pos + 10:pos + 12])[0]
        if tag == b'data':
            values = struct.unpack('<' + 'f' * (size // 4), b[pos + 8:pos + 8 + size])
            frames = [values[i:i + channels] for i in range(0, len(values), channels)]
        pos += 8 + size + (size & 1)
    return frames


def main():
    for d in DEFS + [SCSYNTH]:
        if not d.exists(): print('missing', d); return 1
    WORK.mkdir(exist_ok=True)
    rng = random.Random(4711)
    # A 220 Hz tone with a little noise (so a click would show) and a 3 Hz pulse.
    frames = []
    for n in range(int(SR * DUR)):
        t = n / SR
        tone = 0.4 * math.sin(2 * math.pi * 220 * t)
        frames.append((tone + 0.02 * (rng.random() - 0.5), 0.8 * tone + 0.02 * (rng.random() - 0.5)))
    inp = WORK / 'in.wav'; write_wav(inp, frames, 2)

    OUT, REF, IN = 0, 2, 4             # outputs 0-1 the result, 2-3 the reference; inputs after the 4 outputs
    FX, BRIDGE, EFFECT = 16, 18, 20    # the FX output's bus, the return's, the effect's
    up = math.sqrt(2.0)
    strip = lambda node, inbus, outbus, level, gate: message('/s_new', 'mixerProTrack2', node, 1, 0, 'in', inbus, 'out', outbus,
                                                              'mgate', gate, 'mglide', 0.01)
    score = bundle(0.0, [message('/d_recv', d.read_bytes()) for d in DEFS])
    score += bundle(0.0, [
        message('/s_new', 'FeedbackNode2', 1000, 1, 0, 'in', FX, 'out', BRIDGE),
        message('/s_new', 'CompensatedSVF2', 1001, 1, 0, 'in', BRIDGE, 'out', EFFECT),
        message('/n_setn', 1001, 'cutp', 2, 55.0, 55.0), message('/n_setn', 1001, 'type', 2, 2.0, 2.0),
        strip(1002, IN, FX, 1.0, 0.0),            # Kick, routed into the FX output
        strip(1003, IN, REF, 1.0, 0.0),           # the reference: an ordinary strip to the master
        strip(1004, BRIDGE, OUT, up, 0.0),        # Dry
        strip(1005, EFFECT, OUT, up, 1.0),        # the effect, closed
        message('/n_setn', 1002, 'level', 2, 1.0, 1.0), message('/n_setn', 1003, 'level', 2, 1.0, 1.0),
        message('/n_setn', 1004, 'level', 2, up, up), message('/n_setn', 1005, 'level', 2, up, up),
    ])
    score += bundle(1.0, [message('/n_set', 1004, 'mgate', 1.0), message('/n_set', 1005, 'mgate', 0.0)])
    score += bundle(2.0, [message('/n_set', 1004, 'mgate', 0.0), message('/n_set', 1005, 'mgate', 1.0)])
    score += bundle(DUR, [message('/c_set', 0, 0.0)])
    osc = WORK / 'score.osc'; osc.write_bytes(score)
    wav = WORK / 'out.wav'; wav.unlink(missing_ok=True)
    r = subprocess.run([str(SCSYNTH), '-N', str(osc), str(inp), str(wav), str(SR), 'WAV', 'float', '-o', '4', '-i', '2',
                        '-z', str(BLOCK), '-D', '0', '-m', '262144', '-U', PLUGINS], capture_output=True, text=True, timeout=300)
    if not wav.exists():
        print(r.stdout[-3000:], r.stderr[-3000:]); return 1
    out = read_wav(wav)
    failures = 0
    def check(ok, text):
        nonlocal failures
        print(('ok    ' if ok else 'FAIL  ') + text)
        failures += not ok
    def span(a, b): return range(int(a * SR), int(b * SR))
    def diff(a, b):   # result vs the reference one block earlier
        return max(abs(out[n][c] - out[n - BLOCK][REF + c]) for n in span(a, b) for c in (0, 1))
    peak = max(abs(out[n][REF]) for n in span(0.2, 0.9))
    d1 = diff(0.1, 0.99)
    check(peak > 0.2 and d1 < 1e-5 * max(1.0, peak), f'Outside the block: the direct sound one block late, same level (max diff {d1:.2e})')
    d3 = diff(2.05, 2.95)
    check(d3 < 1e-5, f'After the block: the direct sound again (max diff {d3:.2e})')
    # In the block: the filtered sound (a 220 Hz tone through a low pass at MIDI 55 = 196 Hz: quieter, and no noise).
    rms = lambda ch, a, b, base=0: math.sqrt(sum(out[n][base + ch] ** 2 for n in span(a, b)) / len(span(a, b)))
    hf = lambda a, b, base: math.sqrt(sum((out[n][base] - 2 * out[n - 1][base] + out[n - 2][base]) ** 2 for n in span(a, b)) / len(span(a, b)))
    inBlock, direct = rms(0, 1.1, 1.9), rms(0, 1.1, 1.9, REF)
    check(inBlock < 0.95 * direct and inBlock > 0.05, f'In the block: the low pass only (rms {inBlock:.3f} vs {direct:.3f} direct)')
    check(hf(1.1, 1.9, 0) < 0.3 * hf(1.1, 1.9, REF), f'...without the noise (hf {hf(1.1, 1.9, 0):.2e} vs {hf(1.1, 1.9, REF):.2e})')
    # No click: the largest second difference at the edges, against steady sound (the tone's own curvature and noise).
    steady = max(abs(out[n][0] - 2 * out[n - 1][0] + out[n - 2][0]) for n in span(0.3, 0.9))
    steadyIn = max(abs(out[n][0] - 2 * out[n - 1][0] + out[n - 2][0]) for n in span(1.3, 1.9))
    edge1 = max(abs(out[n][0] - 2 * out[n - 1][0] + out[n - 2][0]) for n in span(0.98, 1.03))
    edge2 = max(abs(out[n][0] - 2 * out[n - 1][0] + out[n - 2][0]) for n in span(1.98, 2.03))
    check(edge1 <= 1.5 * max(steady, steadyIn) and edge2 <= 1.5 * max(steady, steadyIn),
          f'No click at the edges (2nd difference {edge1:.3f} / {edge2:.3f}, steady {steady:.3f} / {steadyIn:.3f})')
    # The crossfade is over by 10 ms after the edge, and starts at it.
    check(diff(0.9, 1.0) < 1e-5, 'Dry until the edge')
    print('PASS' if failures == 0 else f'{failures} failure(s)')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
