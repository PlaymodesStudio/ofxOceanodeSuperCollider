#!/usr/bin/env python3
"""Render the MidiFilePlayer SynthDef offline and measure what it plays.

Compile synthdefs/Defaults/MidiFilePlayer/midiFilePlayer.scd first. Plays a
one-bar strummed chord (the notes of a real file, 960 ticks per beat) from the
buffer layout the node writes, and checks every note's start to the sample,
its gate level and length, its pitch, the loop's second pass, Transpose and
the flush. No sound device or running server; plain Python.
"""
import argparse, pathlib, struct, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
SR, TPB, VOICES, CH, CHUNK = 48000, 48, 16, 4, 384

def string(s):
    b = s.encode() + b'\0'; return b + b'\0' * ((-len(b)) % 4)
def message(address, *args):
    tags = ','; data = b''
    for v in args:
        if isinstance(v, str): tags += 's'; data += string(v)
        elif isinstance(v, bytes): tags += 'b'; data += struct.pack('>I', len(v)) + v + b'\0' * ((-len(v)) % 4)
        elif isinstance(v, int): tags += 'i'; data += struct.pack('>i', v)
        else: tags += 'f'; data += struct.pack('>f', v)
    return string(address) + string(tags) + data
def bundle(t, messages):
    b = b'#bundle\0' + struct.pack('>Q', round(t * 2**32))
    for m in messages: b += struct.pack('>I', len(m)) + m
    return struct.pack('>I', len(b)) + b
def read_wav(path):
    b = path.read_bytes(); p = 12
    while p < len(b) - 8:
        tag, size = struct.unpack_from('<4sI', b, p); p += 8
        if tag == b'fmt ': fmt, channels, rate = struct.unpack_from('<HHI', b, p)
        if tag == b'data':
            size = min(size, len(b) - p)
            return struct.unpack_from('<' + 'f' * (size // 4), b, p), channels
        p += size + (size % 2)
    raise AssertionError('No WAV data')

# (file tick at 960 per beat, pitch, velocity, length in file ticks, voice)
NOTES = [(0, 38, 84, 3600, 0), (16, 50, 101, 3600, 1), (48, 53, 91, 3600, 2), (160, 57, 104, 3600, 3),
         (168, 69, 127, 3610, 4), (1804, 81, 127, 1920, 5)]

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--server', default='/Applications/SuperCollider.app/Contents/Resources/scsynth')
    ap.add_argument('--output', type=pathlib.Path, default=pathlib.Path('/tmp/midifile-render'))
    args = ap.parse_args(); args.output.mkdir(parents=True, exist_ok=True)
    d = ROOT / 'synthdefs/Defaults/MidiFilePlayer/CompiledSynthdefs/MidiFilePlayer/MidiFilePlayer.scsyndef'
    bpm = 120.0; spb = 60.0 / bpm
    t0 = 0.1                      # the anchor: beat 0
    setn = []
    for bar in range(2):          # the chunk the node writes: beats 0..8, two passes
        for tick, pitch, vel, length, voice in NOTES:
            pos = (bar * 4 + tick / 960.0) * TPB
            frame = int(pos + 1e-6); off = pos - frame
            setn.append(message('/b_setn', 0, (frame * VOICES + voice) * CH, 4, vel / 127.0, length / 960.0 * TPB, float(pitch), off))
    score = bundle(0, [message('/d_recv', d.read_bytes()), message('/g_new', 1, 0, 0), message('/b_alloc', 0, 4 * CHUNK, VOICES * CH)])
    score += bundle(0.02, setn)
    score += bundle(0.05, [message('/s_new', 'MidiFilePlayer', 1000, 0, 1, 'buf', 0, 'trigout', 0, 'gateout', 16, 'pitchout', 32, 'run', 0.0)])
    score += bundle(t0, [message('/n_set', 1000, 'bpm', bpm, 'run', 1.0, 'anchorPos', 0.0, 'anchorFire', 1.0, 'base', 0.0,
                                 'jump', 1.0, 'anchorHard', 1.0, 'anchorId', 1.0)])
    tTranspose = t0 + 5.0 * spb   # beat 5: +12, the notes sounding move too
    tFlush = t0 + 6.0 * spb       # beat 6: everything released
    score += bundle(tTranspose, [message('/n_set', 1000, 'transpose', 12.0)])
    score += bundle(tFlush, [message('/n_set', 1000, 'flush', 2.0)])
    # A third pass (beats 8..12, the next chunk), a jump exactly on its first
    # note (a loop restart: the notes starting there play), then a soft anchor
    # that was queued before: it carries the same counters and releases nothing
    more = []
    for tick, pitch, vel, length, voice in NOTES:
        pos = (8 + tick / 960.0) * TPB
        frame = int(pos + 1e-6); off = pos - frame
        more.append(message('/b_setn', 0, (frame * VOICES + voice) * CH, 4, vel / 127.0, length / 960.0 * TPB, float(pitch), off))
    score += bundle(tFlush + 0.1, more)
    tJump = t0 + 8.0 * spb
    score += bundle(tJump, [message('/n_set', 1000, 'bpm', bpm, 'run', 1.0, 'anchorPos', 384.0, 'anchorFire', 1.0, 'base', 384.0,
                                    'jump', 2.0, 'anchorHard', 2.0, 'anchorId', 2.0)])
    tSoft = t0 + 9.0 * spb
    score += bundle(tSoft, [message('/n_set', 1000, 'bpm', bpm, 'run', 1.0, 'anchorPos', 384.0 + TPB, 'anchorFire', 0.0, 'base', 384.0 + TPB,
                                    'jump', 2.0, 'anchorHard', 2.0, 'anchorId', 3.0)])
    dur = t0 + 10.0 * spb
    score += bundle(dur, [message('/c_set', 0, 0.0)])
    osc = args.output / 'score.osc'; wav = args.output / 'out.wav'
    osc.write_bytes(score)
    if wav.exists(): wav.unlink()
    subprocess.run([args.server, '-N', str(osc), '_', str(wav), str(SR), 'WAV', 'float', '-o', '48'],
                   capture_output=True, text=True, timeout=300, stdin=subprocess.DEVNULL)
    assert wav.exists(), 'scsynth wrote no file'
    samples, channels = read_wav(wav)
    assert channels == 48
    n = len(samples) // channels
    col = lambda c: samples[c::channels][:n]
    fails = []
    def check(ok, what):
        if not ok: fails.append(what)
    s0 = round(t0 * SR)
    worst = 0.0
    for tick, pitch, vel, length, voice in NOTES:
        trig, gate, pit = col(voice), col(16 + voice), col(32 + voice)
        hits = [i for i, v in enumerate(trig) if v > 0.5]
        ups = [i for i in range(1, n) if gate[i] > 0 and gate[i - 1] <= 0]
        downs = [i for i in range(1, n) if gate[i] <= 0 and gate[i - 1] > 0]
        expect = [s0 + (bar * 4 + tick / 960.0) * spb * SR for bar in range(3)]
        check(len(hits) == 3, f'voice {voice}: {len(hits)} trigs, expected 3')
        for h, e in zip(hits, expect):
            worst = max(worst, abs(h - e))
            check(abs(h - e) <= 2.0, f'voice {voice}: trig at {h}, expected {e:.1f}')
        check(ups[:2] == hits[:2], f'voice {voice}: gate rises {ups[:3]} vs trigs {hits[:3]}')
        if hits:
            check(abs(gate[hits[0] + 10] - vel / 127.0) < 1e-4, f'voice {voice}: gate level {gate[hits[0] + 10]:.4f}')
            check(abs(pit[hits[0] + 10] - pitch) < 1e-4, f'voice {voice}: pitch {pit[hits[0] + 10]:.2f}')
            if downs:
                lenS = downs[0] - hits[0]
                check(abs(lenS - length / 960.0 * spb * SR) <= 3.0, f'voice {voice}: gate {lenS} samples, expected {length / 960.0 * spb * SR:.0f}')
        # after Transpose: an octave up, at once
        i = round((tTranspose + 0.01) * SR)
        check(abs(pit[i] - (pitch + 12)) < 1e-4, f'voice {voice}: transposed pitch {pit[i]:.2f}')
        # after the flush nothing sounds (no notes follow: beats 8.. are empty)
        i = round((tFlush + 0.005) * SR)
        check(max(gate[i:round((tJump - 0.005) * SR)]) <= 0.0, f'voice {voice}: still sounding after the flush')
        # the third pass plays from the jump on and through the soft anchor after it
        if voice < 5:
            check(gate[round((tSoft - 0.01) * SR)] > 0, f'voice {voice}: silent after the jump')
            check(gate[round((tSoft + 0.2) * SR)] > 0, f'voice {voice}: cut by the soft anchor')
        # and it did sound just before it (the second pass)
        if voice < 5: check(gate[round((tFlush - 0.01) * SR)] > 0, f'voice {voice}: silent before the flush')
    for v in range(6, 16): check(max(col(16 + v)) <= 0.0, f'voice {v}: plays, expected silence')
    print(f'worst start error {worst:.2f} samples')
    print('\n'.join(fails) if fails else 'all passed')
    sys.exit(1 if fails else 0)

if __name__ == '__main__':
    main()
