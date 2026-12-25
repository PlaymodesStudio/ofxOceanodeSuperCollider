# Reaktor's Noise register and the NOISE track's chain (wnoise_cascade.ens), as models, from noise/REPORT.md.
#  - register: b[n] = b[n-19] ^ b[n-27] ^ b[n-32], sign + for a set bit; state(n) = the bits b[n..n+31], b[n] on top
#  - START: the register at REAPER's stem sample 0 (song 60 s = the timeline's beat 0), found by stepping back from the
#    first note's state in the report; every one of the report's ten note states then follows (self-test below)
#  - chain: noise x EventADSRKernel law -> "2 Pole SV C" HP -> the same as LP, in double precision
import numpy as np
M32 = 0xffffffff
START = 0x4154ABEB
SR = 44100
SPB = SR * 60.0 / 80.0                      # samples per beat at the song's 80 BPM: 33075


def step(s): return ((s << 1) & M32) | (((s >> 31) ^ (s >> 26) ^ (s >> 18)) & 1)
def unstep(s): return (s >> 1) | ((((s) ^ (s >> 27) ^ (s >> 19)) & 1) << 31)
def _apply(cols, s):
    r = 0; i = 0
    while s:
        if s & 1: r ^= cols[i]
        s >>= 1; i += 1
    return r
def _square(A): return [_apply(A, A[i]) for i in range(32)]
FWD = [[step(1 << i) for i in range(32)]]; BWD = [[unstep(1 << i) for i in range(32)]]
for _ in range(1, 64): FWD.append(_square(FWD[-1])); BWD.append(_square(BWD[-1]))


def state_at(n, s=START):
    """state at position n (n < 0 allowed) by matrix powers"""
    T = BWD if n < 0 else FWD; m = abs(int(n)); k = 0
    while m:
        if m & 1: s = _apply(T[k], s)
        m >>= 1; k += 1
    return s


def state_by_stepping(n, s=START):
    for _ in range(n): s = step(s)
    return s


def bits(n0, count):
    """b[n0 .. n0+count-1] as uint8 (vectorised recurrence from state_at(n0))"""
    N = count + 32; b = np.zeros(N, np.uint8); s = state_at(n0)
    b[:32] = [(s >> (31 - k)) & 1 for k in range(32)]
    for a in range(32, N, 19):
        e = min(a + 19, N); b[a:e] = b[a - 19:e - 19] ^ b[a - 27:e - 27] ^ b[a - 32:e - 32]
    return b[:count]


def signs(n0, count): return bits(n0, count).astype(np.float64) * 2 - 1


# the report's ten notes (start s, end s, pitch, velocity) and their register states (first 32 signs, + = 1)
NOTES = [(77.8125, 78.0, 31, 127), (86.4375, 86.625, 30, 115), (86.8125, 87.0, 120, 12),
         (90.56530854129012, 90.75280854129012, 28, 127), (92.44030854129012, 92.62780854129012, 30, 115),
         (125.8125, 126.0, 31, 127), (134.4463302114677, 134.6338302114677, 30, 115),
         (134.8213302114677, 135.0088302114677, 120, 12), (138.5625, 138.75, 28, 127), (140.4375, 140.625, 30, 115)]
STATES = [0xA85CC6C2, 0x323FE277, 0xC208380C, 0x9214F5CC, 0x6BAD713F, 0x4BB63E4E, 0xD1891587, 0x0483A040, 0x5296D69F, 0x11559425]
EARLY = {7: 1}          # "one starts a sample earlier" (report 1): note 8 starts at round((t - 60) x 44100) - 1
CUT = {28: (0.0035, 55.5230), 30: (0.0040, 59.5216), 31: (0.0040, 61.5458), 120: (111.1714, 119.9973)}
RES, ATT, DEC, SUS, REL = 0.73, 10 ** (7.0 / 20), 100.0, 1.0, 1.0
FADER = 2.36982255532589


def note_samples():
    """exact stem sample of each note-on and note-off (lengths 8268 / 8269 as in the report)"""
    out = []
    for i, (a, b, p, v) in enumerate(NOTES):
        s0 = round((a - 60) * SR) - EARLY.get(i, 0); s1 = round((b - 60) * SR) - EARLY.get(i, 0)
        out.append((s0, s1, p, v))
    return out


def peak(p, v): return 0.5 * (0.5 if p > 64 else 1.0) * v / 127.0


def svf(x, hz, res, typ, sr=SR):
    """Reaktor Core '2 Pole SV C' (CoreDSP.h SVFState), double precision; hz per sample"""
    y = np.empty_like(x); prev = s1 = s2 = 0.0
    d = max(.02, 2 * (1 - res))
    for i in range(len(x)):
        w = min(max(2 * np.pi * hz[i] / sr, 0.0), 1.89999998)
        wd = ((2 + w) * (2 - w) * d) / (2 * ((2 - w) + w * d))
        fir = (x[i] + prev) * .25; prev = x[i]
        b = (fir - (s1 * wd + s2)) * w + s1; l = b * w + s2
        lp = l + s2; hp = x[i] - (b * wd + lp)
        s1 = b; s2 = l
        y[i] = hp if typ == 0 else (b + b if typ == 1 else lp)
    return y


def envelope(trig, gate, pk, sr=SR):
    """EventADSRKernel law (OceanodePrimitives.cpp) in double, per-sample trigger / gate / peak"""
    env = 0.0; peak_ = target = resid = 0.0; prev = 0.0; stage = 0; out = np.empty(len(trig))
    ka = 1000.0 / (ATT * sr); kd = max(0.0, 1 - 1000.0 / (DEC * sr)); kr = max(0.0, 1 - 1000.0 / (REL * sr))
    for i in range(len(trig)):
        t = trig[i]
        if t > 0 and prev <= 0:
            peak_ = max(env, pk[i]); target = peak_ * SUS; resid = peak_ - target; stage = 1 if env > pk[i] else 3
        prev = t
        if gate[i] <= 0: stage = 0
        if stage == 0: env = (env + 1e-12) * kr
        if stage == 1: resid = (resid + 1e-12) * kd; env = target + resid
        if stage == 3:
            env += ka * peak_
            if env > peak_: env = peak_; stage = 1
        out[i] = env
    return out


def drive(n, notes):
    """per-sample trigger, gate, peak, HP and LP cutoff (pitch) arrays for notes [(on, off, pitch, vel)] in samples;
    peak and cutoffs step at each note-on and hold until the next"""
    trig = np.zeros(n); gate = np.zeros(n); pk = np.full(n, 0.5); hp = np.full(n, 0.004); lp = np.full(n, 61.5458)
    for j, (s0, s1, p, v) in enumerate(notes):
        trig[s0:s1] = 1; gate[s0:s1] = 1
        nxt = notes[j + 1][0] if j + 1 < len(notes) else n
        pk[s0:nxt] = peak(p, v); hp[s0:nxt] = CUT[p][0]; lp[s0:nxt] = CUT[p][1]
    return trig, gate, pk, hp, lp


def midicps(m): return 440.0 * 2.0 ** ((np.asarray(m) - 69.0) / 12.0)


def chain(n, notes, noise_n0=0):
    """the exact model of the track (plugin level, mono): noise from register position noise_n0 at sample 0"""
    trig, gate, pk, hpc, lpc = drive(n, notes)
    x = signs(noise_n0, n) * envelope(trig, gate, pk)
    return svf(svf(x, midicps(hpc), RES, 0), midicps(lpc), RES, 2)


if __name__ == '__main__':
    for (a, b, p, v), (s0, s1, _, _), st in zip(NOTES, note_samples(), STATES):
        j = state_at(s0)
        print('note %.4f s  sample %8d  state by jump %08X  report %08X  %s' % (a, s0, j, st, 'OK' if j == st else 'MISMATCH'))
    for n in (0, 1, 31, 32, 33, 1000, 123457, 785531, 3547294):
        assert state_at(n) == state_by_stepping(n), n
    b = bits(0, 4000000)
    for n in (785531, 3299620, 3547294):
        assert all(((STATES[[s for s, _, _, _ in note_samples()].index(n)] >> (31 - k)) & 1) == b[n + k] for k in range(32))
    print('jump = stepping at 9 positions up to 3.5 M; vectorised bits agree with the report states')
