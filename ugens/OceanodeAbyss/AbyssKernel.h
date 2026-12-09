// AbyssKernel: the voice of ABYSS, the experimental noise synth firmware for
// the M-VAVE FM-1 by Tentacletunes (https://github.com/Tentacletunes/abyss,
// firmware/dsp/abyss_dsp.c), ported from its 32-bit fixed point to floating
// point at any sample rate.
//
// ABYSS is licensed GPL-3.0-only; this port is a derived work and carries the
// same licence (SPDX-License-Identifier: GPL-3.0-only).
//
// One voice: three oscillators that bend each other through their last
// samples (FM 2 > 1, cross mod 1 <> 3, noise FM and a slow random drift:
// CHAOS), hard sync of 2 / 3 to 1, a sub square, ring 1 x 2, six noises, and
// a saturating state-variable filter run twice a sample. The amp envelope,
// LEVEL and the effects are not here (the SynthDef's / the node's).
//
// What is kept from the source, because it is the sound:
//  - the order inside a sample: bend from the last outputs, the three
//    oscillators, the phases, then sync;
//  - the FM law: the bent part of the increment is floored to a 2.69 Hz grid
//    and capped at a quarter of the original rate, the index clamped to +-2,
//    negative frequencies run the phase backwards;
//  - sync only while oscillator 1 runs forwards;
//  - the filter's levels: half the mix in, two passes, band / low states
//    clamped at 2, the high-pass at 4, no make-up gain;
//  - the control tick: 32 samples at 44117.6 Hz (0.725 ms). Its one-pole
//    smoothings (mixer gains, the filter coefficient, the drift) are per tick.
#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace abyss {

static constexpr double kOrigRate = 24000000.0 / 544.0;   // the FM-1's rate: 44117.6 Hz
enum { WSine, WTri, WSaw, WSquare };
enum { NWhite, NPink, NBrown, NDigital, NMetal, NCrackle };
enum { FLow, FBand, FHigh };

struct Controls {
    float pitch = 57;          // oscillator 1's note (MIDI, with everything added)
    float tune2 = 12, tune3 = -12;   // semitones from oscillator 1 (detune included)
    int wave[3] = {WSaw, WSquare, WSaw};
    float pw = 0.5f;           // 0.05 .. 0.95
    float gain[5] = {0.8f, 0.7f, 0.7f, 0, 0};   // oscillators 1..3, sub, noise
    int noiseType = NWhite;
    float fm = 0, xmod = 0, ring = 0, chaos = 0;   // 0..1
    int sync = 0;              // bit 0: oscillator 2, bit 1: oscillator 3
    float cutoff = 4000;       // Hz, the filter's real corner (half the figure ABYSS shows)
    float res = 0.15f;         // 0..1
    int filterType = FLow;
};

struct Voice {
    double sr = 48000, ph[3] = {0, 1.0 / 3.0, 2.0 / 3.0}, subPh = 0, noisePh = 0;
    double inc[3] = {0, 0, 0}, subInc = 0, noiseInc = 0;   // cycles a sample (before bending)
    float o[3] = {0, 0, 0};
    float lp = 0, bp = 0, fCur = 0, damp = 2;
    float g[5] = {0, 0, 0, 0, 0}, drift[3] = {0, 0, 0};
    float pk0 = 0, pk1 = 0, pk2 = 0, brown = 0, crk = 0;
    uint32_t rng = 0x2545F491u, lfsr = 1u;
    int tickLen = 32, tickAt = 0;
    bool started = false;
    Controls c;

    // slot: the voice's place among ABYSS's four, which sets where its oscillators start
    void init(double sampleRate, uint32_t seed, uint32_t slot = 0)
    {
        sr = sampleRate;
        tickLen = std::max(1, (int)std::lround(32.0 * sr / kOrigRate));
        rng = seed ? seed : 0x2545F491u;
        // the oscillators do not start in phase (an analog drone never restarts)
        const uint32_t k = slot & 3u;
        ph[0] = (double)(uint32_t)(k * 0x3C6EF372u) / 4294967296.0;
        ph[1] = (double)(uint32_t)(0x55555555u + k * 0x2F0E1D3Bu) / 4294967296.0;
        ph[2] = (double)(uint32_t)(0xAAAAAAAAu + k * 0x1B3D5A77u) / 4294967296.0;
    }
    inline uint32_t rand32() { uint32_t x = rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng = x; }
    inline float white(uint32_t r) { return (float)((int32_t)r >> 16) / 32768.0f; }
    static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
    static inline double noteHz(double p) { return 440.0 * std::pow(2.0, (std::min(std::max(p, 0.0), 131.98) - 69.0) / 12.0); }

    // The control tick: what the source works out once per block of 32
    void tick()
    {
        const float ch = clampf(c.chaos, 0, 1);
        float d[3];
        for (int k = 0; k < 3; k++) {            // CHAOS: three slow, separate random walks, +-12 semitones at most
            drift[k] += (white(rand32()) - drift[k]) / 256.0f;
            d[k] = clampf(drift[k] * ch * 100.0f, -12.0f, 12.0f);
        }
        const double base = c.pitch;
        inc[0] = noteHz(base + d[0]) / sr;
        inc[1] = noteHz(base + c.tune2 + d[1]) / sr;
        inc[2] = noteHz(base + c.tune3 + d[2]) / sr;
        subInc = inc[0] * 0.5;
        noiseInc = std::min(inc[0] * 16.0, 1.0) * (c.noiseType == NMetal ? 0.5 : 1.0);   // DIGITAL / METAL: clocked by the key
        for (int k = 0; k < 5; k++) {
            if (!started) g[k] = c.gain[k];
            g[k] += (c.gain[k] - g[k]) * 0.25f;
        }
        // (the source's table: 2 sin(pi fc / 4 FS) for the knob's 20 Hz .. 18 kHz, capped at 0.4 FS, in a
        // filter run at 2 FS: the corner really is half the knob's figure, 10 Hz .. 8.8 kHz. c.cutoff is the corner)
        const double fc = std::min((double)std::max(c.cutoff, 1.0f), 0.2 * kOrigRate);
        const float fT = (float)(2.0 * std::sin(M_PI * fc / (2.0 * sr)));
        if (!started) fCur = fT;
        fCur += (fT - fCur) * 0.5f;
        damp = 1.99994f - clampf(c.res, 0, 1) * 1.953125f;   // 2.0 (no resonance) .. 0.05 (self-oscillates)
        started = true;
    }

    // PolyBLEP residual of a step at phase 0 (inc: the size of a sample in phase, >= 0)
    static inline float blep(double p, double inc)
    {
        if (inc <= 0) return 0;
        if (p < inc) { const float t = (float)(p / inc); return 2 * t - t * t - 1; }
        if (p > 1.0 - inc) { const float t = (float)((1.0 - p) / inc); return t * t - 2 * t + 1; }
        return 0;
    }
    static inline float osc(int w, double p, double inc, double pw)
    {
        switch (w) {
        case WSine: return (float)std::sin(2.0 * M_PI * p);
        case WTri: return p < 0.5 ? (float)(4.0 * p - 1.0) : (float)(1.0 - 4.0 * (p - 0.5));
        case WSaw: return (float)(2.0 * p - 1.0) - blep(p, inc);
        default: {
            double q = p - pw; if (q < 0) q += 1.0;
            return (p < pw ? 1.0f : -1.0f) + blep(p, inc) - blep(q, inc);
        }
        }
    }
    // the increment bent by m (index, clamped to +-2): linear FM, through zero
    inline double bend(double inc0, float m) const
    {
        const double hz = std::min(inc0 * sr, kOrigRate * 0.25);          // (the source bends up to 11 kHz)
        const double grid = kOrigRate / 16384.0;                           // 2.69 Hz
        const double a = std::floor(hz / grid) * grid;
        const double r = std::min(hz + a * (double)clampf(m, -2.0f, 2.0f), std::min(kOrigRate, sr) * 0.5);
        return r / sr;
    }
    static inline void wrap(double& p) { p -= std::floor(p); }

    inline float noiseSample(uint32_t r, float nz)
    {
        const float rate = (float)(kOrigRate / sr);
        switch (c.noiseType) {
        case NPink:                              // Kellet's economy pink
            pk0 += nz * 0.0990295f - pk0 * 0.00234985f;
            pk1 += nz * 0.2965088f - pk1 * 0.03698730f;
            pk2 += nz * 1.0526733f - pk2 * 0.42999268f;
            return (pk0 + pk1 + pk2 + nz * 0.1848145f) * 0.25f;
        case NBrown:                             // leaky integration
            brown += nz * 0.0625f * std::sqrt(rate) - brown * (rate / 128.0f);
            brown = clampf(brown, -3.0f, 3.0f);
            return brown;
        case NDigital:
        case NMetal: {                           // a 15-bit register; METAL: its short sequence
            noisePh += noiseInc;
            if (noisePh >= 1.0) {
                noisePh -= 1.0;
                const uint32_t b = (lfsr ^ (lfsr >> (c.noiseType == NMetal ? 6u : 1u))) & 1u;
                lfsr = (lfsr >> 1) | (b << 14);
            }
            return lfsr & 1u ? 0.42725f : -0.42725f;
        }
        case NCrackle:                           // sparse impulses, each a short decaying click
            if ((float)(r & 0xFFFFu) < 128.0f * rate) crk = r & 0x80000000u ? -0.91553f : 0.91553f;
            crk -= crk * (1.0f - std::pow(0.9375f, rate));
            return crk;
        default: return nz;
        }
    }

    inline float process()
    {
        if (tickAt <= 0) { tick(); tickAt = tickLen; }
        tickAt--;
        const uint32_t r = rand32();
        const float nz = white(r);
        const float cn = nz * clampf(c.chaos, 0, 1) * 0.25f;   // noise FM: 100 % = index 0.25
        const float fm = clampf(c.fm, 0, 1) * 2.0f, xm = clampf(c.xmod, 0, 1) * 1.4985f;

        const double i0 = bend(inc[0], o[1] * fm + o[2] * xm + cn);
        const double i1 = bend(inc[1], cn);
        const double i2 = bend(inc[2], o[0] * xm + cn);
        const double pw = clampf(c.pw, 0.05f, 0.95f);
        o[0] = clampf(osc(c.wave[0], ph[0], std::fabs(i0), pw), -1.5f, 1.5f);
        o[1] = clampf(osc(c.wave[1], ph[1], std::fabs(i1), pw), -1.5f, 1.5f);
        o[2] = clampf(osc(c.wave[2], ph[2], std::fabs(i2), pw), -1.5f, 1.5f);
        float s = o[0] * g[0] + o[1] * g[1] + o[2] * g[2] + osc(WSquare, subPh, subInc, 0.5) * g[3];
        s += o[0] * o[1] * clampf(c.ring, 0, 1);
        ph[0] += i0; ph[1] += i1; ph[2] += i2; subPh += subInc;
        const bool wrapped = ph[0] >= 1.0;
        wrap(ph[0]); wrap(ph[1]); wrap(ph[2]); wrap(subPh);
        if (c.sync && i0 > 0 && wrapped && inc[0] > 0) {   // oscillator 1 wrapped: the synced ones restart where it is now
            if (c.sync & 1) { ph[1] = ph[0] * inc[1] / inc[0]; wrap(ph[1]); }
            if (c.sync & 2) { ph[2] = ph[0] * inc[2] / inc[0]; wrap(ph[2]); }
        }
        s += noiseSample(r, nz) * g[4];

        // the filter, run twice; the states saturate, so high resonance growls instead of exploding
        const float x = clampf(s * 0.5f, -2.0f, 2.0f);
        float hp = 0;
        for (int k = 0; k < 2; k++) {
            lp += fCur * bp;
            hp = clampf(x - lp - damp * bp, -4.0f, 4.0f);
            bp += fCur * hp;
            bp = clampf(bp, -2.0f, 2.0f);
            lp = clampf(lp, -2.0f, 2.0f);
        }
        return c.filterType == FLow ? lp : c.filterType == FBand ? bp : clampf(hp, -2.0f, 2.0f);
    }
};

// the output's cubic soft clip: about linear to 0.5, 1.0 at 1.5 and above
static inline float softClip(float x)
{
    const float q = x < -1.5f ? -1.5f : x > 1.5f ? 1.5f : x;
    return q - q * q * q * 0.148163f;
}

}   // namespace abyss
