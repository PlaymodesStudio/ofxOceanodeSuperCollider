//
//  OceanodeAbyss.cpp — AbyssVoice, AbyssDrive, AbyssDelays, AbyssReverb: the sound engine of
//  ABYSS (https://github.com/Tentacletunes/abyss, firmware/dsp/abyss_dsp.c) for
//  the SC AbyssBox node (src/nodes/boxSynths/abyssBox).
//
//  ABYSS is licensed GPL-3.0-only; this port is a derived work and carries the
//  same licence (SPDX-License-Identifier: GPL-3.0-only).
//
//  AbyssVoice   one voice (AbyssKernel.h): three oscillators bending each other
//               sample by sample, sub, ring, six noises, the saturating filter.
//               Its inputs are read once per control tick (0.725 ms, the
//               source's block); pitch may be an audio cable.
//  AbyssDrive   the six drives (soft, hard, fold, fuzz, crush, decimate), tone
//               and mix.
//  AbyssDelays  the two PT2399-style lines: stored at half rate (or, lofi 0, at full rate), the time
//               glides (turning it bends the pitch), wobble, feedback to 110 %
//               through a tone filter, a DC blocker and a soft clipper, cross
//               feedback, in series or side by side. Outputs the two taps.
//  AbyssReverb  the big reverb: diffusers into an eight-line network at half rate,
//               SIZE up to FREEZE, tone, modulation, SHIMMER. Outputs wet L, R.
//
#include "SC_PlugIn.h"
#include "AbyssKernel.h"

static InterfaceTable* ft;

// ── AbyssVoice ────────────────────────────────────────────────────────────────
enum { V_PITCH, V_TUNE2, V_TUNE3, V_WAVE1, V_WAVE2, V_WAVE3, V_PW, V_G1, V_G2, V_G3, V_GSUB, V_GNOISE, V_NTYPE,
       V_FM, V_XMOD, V_RING, V_SYNC, V_CHAOS, V_CUTOFF, V_RES, V_FTYPE, V_SLOT, V_NUM };

struct AbyssVoice : public Unit {
    abyss::Voice v;
};

static inline int toInt(float x, int lo, int hi) { int i = (int)std::lround(x); return i < lo ? lo : i > hi ? hi : i; }
static inline float finite(float x, float fallback) { return std::isfinite(x) ? x : fallback; }

static void AbyssVoice_read(AbyssVoice* unit, int at)
{
    abyss::Controls& c = unit->v.c;
    c.pitch = finite(INRATE(V_PITCH) == calc_FullRate ? IN(V_PITCH)[at] : IN0(V_PITCH), 60.0f);
    c.tune2 = finite(IN0(V_TUNE2), 0);
    c.tune3 = finite(IN0(V_TUNE3), 0);
    for (int k = 0; k < 3; k++) c.wave[k] = toInt(IN0(V_WAVE1 + k), 0, 3);
    c.pw = finite(IN0(V_PW), 0.5f);
    for (int k = 0; k < 5; k++) c.gain[k] = abyss::Voice::clampf(finite(IN0(V_G1 + k), 0), 0.0f, 2.0f);
    c.noiseType = toInt(IN0(V_NTYPE), 0, 5);
    c.fm = finite(IN0(V_FM), 0); c.xmod = finite(IN0(V_XMOD), 0); c.ring = finite(IN0(V_RING), 0);
    c.sync = toInt(IN0(V_SYNC), 0, 3);
    c.chaos = finite(IN0(V_CHAOS), 0);
    c.cutoff = finite(IN0(V_CUTOFF), 4000.0f);
    c.res = finite(IN0(V_RES), 0);
    c.filterType = toInt(IN0(V_FTYPE), 0, 2);
}

void AbyssVoice_next(AbyssVoice* unit, int inNumSamples)
{
    float* out = OUT(0);
    abyss::Voice& v = unit->v;
    for (int i = 0; i < inNumSamples; i++) {
        if (v.tickAt <= 0) AbyssVoice_read(unit, i);
        out[i] = v.process();
    }
}

void AbyssVoice_Ctor(AbyssVoice* unit)
{
    new (&unit->v) abyss::Voice();
    RGen& rgen = *unit->mParent->mRGen;
    unit->v.init(SAMPLERATE, rgen.trand(), (uint32_t)toInt(IN0(V_SLOT), 0, 1023));
    AbyssVoice_read(unit, 0);
    SETCALC(AbyssVoice_next);
    OUT0(0) = 0.0f;
}

// ── AbyssDrive ────────────────────────────────────────────────────────────────
enum { D_IN, D_TYPE, D_DRIVE, D_TONE, D_MIX };
struct AbyssDrive : public Unit {
    float tone, hold;
    int holdN;
};

void AbyssDrive_next(AbyssDrive* unit, int inNumSamples)
{
    const float* in = IN(D_IN);
    float* out = OUT(0);
    const int type = toInt(IN0(D_TYPE), 0, 5);
    const float d = abyss::Voice::clampf(finite(IN0(D_DRIVE), 0), 0, 1) * 100.0f;
    const float gain = std::pow(2.0f, d / 18.0f);                    // 1 .. 47
    const int bits = (int)(d * 14.0f / 100.0f);                      // CRUSH: bits taken off, 0 .. 14
    const float step = (float)(1 << bits) / 32768.0f;
    const int holdLen = std::max(1, (int)std::lround((1.0 + std::floor(d * d / 200.0)) * SAMPLERATE / abyss::kOrigRate));
    const float fc = abyss::Voice::clampf(finite(IN0(D_TONE), 18000.0f), 20.0f, 18000.0f);
    const float tk = fc >= 17999.0f ? 1.0f : 1.0f - std::exp(-2.0f * (float)M_PI * fc / (float)SAMPLERATE);
    const float mix = abyss::Voice::clampf(finite(IN0(D_MIX), 1), 0, 1);
    float wet = mix;
    if (type <= 3)                               // the clippers sit near full scale: back towards the voice's level
        wet *= (100.0f - std::min(d, 40.0f) - (d > 40.0f ? (d - 40.0f) * 0.25f : 0.0f)) / 100.0f;
    float tone = unit->tone, hold = unit->hold;
    int holdN = unit->holdN;
    for (int i = 0; i < inNumSamples; i++) {
        const float x = finite(in[i], 0), v = x * gain;
        float y;
        switch (type) {
        case 0: y = abyss::softClip(v); break;
        case 1: y = abyss::Voice::clampf(v, -1.0f, 1.0f); break;
        case 2: { float u = v + 1.0f; u -= 4.0f * std::floor(u * 0.25f); y = u < 2.0f ? u - 1.0f : 3.0f - u; break; }   // a triangle fold
        case 3: y = v > 0 ? abyss::softClip(v) : (v < -0.6714f ? -0.6714f : v); break;   // round on top, flat at the bottom
        case 4: y = std::floor(abyss::Voice::clampf(x, -1.0f, 1.0f) / step) * step; break;
        default:
            if (++holdN >= holdLen) { holdN = 0; hold = x; }
            y = hold;
            break;
        }
        y = abyss::Voice::clampf(y, -2.0f, 2.0f);
        tone += (y - tone) * tk;
        out[i] = x * (1.0f - mix) + tone * wet;
    }
    unit->tone = zapgremlins(tone); unit->hold = hold; unit->holdN = holdN;
}

void AbyssDrive_Ctor(AbyssDrive* unit)
{
    unit->tone = unit->hold = 0; unit->holdN = 0;
    SETCALC(AbyssDrive_next);
    OUT0(0) = 0.0f;
}

// ── AbyssDelays ───────────────────────────────────────────────────────────────
enum { L_IN, L_TIME1, L_FB1, L_WOB1, L_TIME2, L_FB2, L_WOB2, L_XFB, L_TONE, L_MODE, L_LOFI };
struct AbyssDelays : public Unit {
    float* buf[2];
    uint32_t size, mask;          // half-rate samples (the buffers hold twice that: the full-rate mode)
    bool lofi;
    uint32_t wc;
    float acc[2], ftone[2], dc[2], wobRnd[2];
    double cur[2], wobPh[2];
    float target[2];
    int tickLen, tickAt;
    uint32_t rng;
    bool started;
};

static inline float delaysRand(AbyssDelays* u)
{
    uint32_t x = u->rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; u->rng = x;
    return (float)((int32_t)x >> 16) / 32768.0f;
}

void AbyssDelays_next(AbyssDelays* unit, int inNumSamples)
{
    const float* in = IN(L_IN);
    float* out0 = OUT(0);
    float* out1 = OUT(1);
    if (!unit->buf[0]) { ClearUnitOutputs(unit, inNumSamples); return; }
    const double sr = SAMPLERATE, half = sr * 0.5, rate = abyss::kOrigRate / sr;
    static const double wobHz[2] = {0.6417, 0.9305};
    const float fb[2] = {abyss::Voice::clampf(finite(IN0(L_FB1), 0), 0, 1.1f), abyss::Voice::clampf(finite(IN0(L_FB2), 0), 0, 1.1f)};
    const float xfb = abyss::Voice::clampf(finite(IN0(L_XFB), 0), 0, 1) * 0.7f;
    const float fc = abyss::Voice::clampf(finite(IN0(L_TONE), 4000.0f), 20.0f, 18000.0f);
    const float tk = fc >= 17999.0f ? 1.0f : 1.0f - std::exp(-2.0f * (float)M_PI * fc / (float)sr);
    const bool series = IN0(L_MODE) < 0.5f;
    // lofi 1 (ABYSS, and SynthDefs built before the input existed): the lines store every other sample.
    // 0: every sample, the same times. A change of mode empties the lines (their contents are at the other rate)
    const bool lofi = unit->mNumInputs > L_LOFI ? IN0(L_LOFI) > 0.5f : true;
    if (lofi != unit->lofi) {
        unit->lofi = lofi;
        memset(unit->buf[0], 0, 2u * unit->size * sizeof(float));
        memset(unit->buf[1], 0, 2u * unit->size * sizeof(float));
        unit->acc[0] = unit->acc[1] = 0;
    }
    const uint32_t mask = lofi ? unit->mask : 2u * unit->size - 1u;
    const float glide = (float)std::min(1.0, rate / 2048.0), dck = (float)std::min(1.0, rate / 1024.0);
    for (int i = 0; i < inNumSamples; i++) {
        if (unit->tickAt <= 0) {                 // the times: TIME, with WOBBLE's slow sine and flutter
            unit->tickAt = unit->tickLen;
            for (int q = 0; q < 2; q++) {
                double h = abyss::Voice::clampf(finite(IN0(q ? L_TIME2 : L_TIME1), 0.25f), 0.0005f, 10.0f) * half;
                unit->wobPh[q] += wobHz[q] * unit->tickLen / sr;
                unit->wobPh[q] -= std::floor(unit->wobPh[q]);
                unit->wobRnd[q] += (delaysRand(unit) - unit->wobRnd[q]) / 16.0f;
                const float wob = abyss::Voice::clampf(finite(IN0(q ? L_WOB2 : L_WOB1), 0), 0, 1);
                h += h * ((std::sin(2.0 * M_PI * unit->wobPh[q]) + unit->wobRnd[q]) * wob * 0.29297);
                unit->target[q] = (float)std::min(std::max(h, 4.0), (double)unit->size - 800.0);
                if (!unit->started) unit->cur[q] = unit->target[q];
            }
            unit->started = true;
        }
        unit->tickAt--;
        const float x = abyss::Voice::clampf(finite(in[i], 0), -2.0f, 2.0f);
        float wv[2], inq[2];
        for (int q = 0; q < 2; q++) {
            unit->cur[q] += (unit->target[q] - unit->cur[q]) * glide;   // the time glides: the PT2399 pitch bend
            double rp = lofi ? (double)unit->wc * 0.5 - unit->cur[q] : (double)unit->wc - 2.0 * unit->cur[q];
            const double fl = std::floor(rp);
            const uint32_t idx = (uint32_t)(int64_t)fl & mask;
            const float fr = (float)(rp - fl), a = unit->buf[q][idx], b = unit->buf[q][(idx + 1u) & mask];
            wv[q] = a + (b - a) * fr;
        }
        inq[0] = x + wv[0] * fb[0] + wv[1] * xfb;
        inq[1] = (series ? wv[0] : x + wv[0] * xfb) + wv[1] * fb[1];
        for (int q = 0; q < 2; q++) {            // the feedback path: darkened, DC-blocked, soft-clipped as it is written
            float v = abyss::Voice::clampf(inq[q], -2.0f, 2.0f);
            unit->ftone[q] += (v - unit->ftone[q]) * tk;
            v = unit->ftone[q] - unit->dc[q];
            unit->dc[q] += (unit->ftone[q] - unit->dc[q]) * dck;
            if (!lofi) {
                unit->buf[q][unit->wc & mask] = zapgremlins(abyss::Voice::clampf(abyss::softClip(v), -1.0f, 1.0f));
                continue;
            }
            unit->acc[q] += abyss::softClip(v);
            if (unit->wc & 1u) {
                unit->buf[q][(unit->wc >> 1) & unit->mask] = zapgremlins(abyss::Voice::clampf(unit->acc[q] * 0.5f, -1.0f, 1.0f));
                unit->acc[q] = 0;
            }
        }
        unit->wc++;
        out0[i] = wv[0];
        out1[i] = wv[1];
    }
    for (int q = 0; q < 2; q++) { unit->ftone[q] = zapgremlins(unit->ftone[q]); unit->dc[q] = zapgremlins(unit->dc[q]); }
}

void AbyssDelays_Ctor(AbyssDelays* unit)
{
    const double sr = SAMPLERATE;
    uint32_t size = 32768;                       // 1.49 s at half the original rate
    while (size < 0.75 * sr) size <<= 1;
    unit->size = size; unit->mask = size - 1u;
    unit->buf[0] = (float*)RTAlloc(unit->mWorld, 2u * size * sizeof(float));
    unit->buf[1] = unit->buf[0] ? (float*)RTAlloc(unit->mWorld, 2u * size * sizeof(float)) : nullptr;
    if (!unit->buf[1]) {
        if (unit->buf[0]) RTFree(unit->mWorld, unit->buf[0]);
        unit->buf[0] = nullptr;
        Print("AbyssDelays: no memory for the delay lines\n");
    } else {
        memset(unit->buf[0], 0, 2u * size * sizeof(float));
        memset(unit->buf[1], 0, 2u * size * sizeof(float));
    }
    unit->wc = 0;
    unit->lofi = true;
    for (int q = 0; q < 2; q++) { unit->acc[q] = unit->ftone[q] = unit->dc[q] = unit->wobRnd[q] = 0; unit->cur[q] = 0; unit->wobPh[q] = 0; unit->target[q] = 0; }
    unit->tickLen = std::max(1, (int)std::lround(32.0 * sr / abyss::kOrigRate));
    unit->tickAt = 0;
    unit->rng = (uint32_t)unit->mParent->mRGen->trand() | 1u;
    unit->started = false;
    SETCALC(AbyssDelays_next);
    OUT0(0) = 0.0f; OUT0(1) = 0.0f;
}

void AbyssDelays_Dtor(AbyssDelays* unit)
{
    if (unit->buf[0]) RTFree(unit->mWorld, unit->buf[0]);
    if (unit->buf[1]) RTFree(unit->mWorld, unit->buf[1]);
}

// ── AbyssReverb ───────────────────────────────────────────────────────────────
// ABYSS's REVERB (NYMA's): a big modulated space. The input (mono) is smeared by
// four allpass diffusers (more as SIZE grows), then feeds an eight-line feedback
// delay network (Hadamard mixing, a damping low-pass in each line, four lines'
// lengths slowly wobbling: MOD). SIZE sets the loop gains for a decay of 0.8 ..
// 60 s; at 1 it FREEZEs: no loss, no damping, no new input, what is in it rings
// on. SHIMMER feeds the tail back an octave up. It runs at half the sample rate:
// dark, long. Outputs the wet left and right, with the source's make-up gain.
enum { R_IN, R_SIZE, R_TONE, R_MOD, R_SHIMMER };
struct AbyssReverb : public Unit {
    static constexpr int kLines = 8, kAps = 4, kShim = 2048;
    float* mem;
    int off[kLines], size[kLines], len[kLines], wp[kLines];
    int apOff[kAps], apLen[kAps], apW[kAps];
    float lp[kLines], m[4];
    double lfo[4];
    float prevL, prevR, heldL, heldR, inAcc, shLp, shDc;
    float* shim;
    uint32_t shW, shP;
    int phase;                    // 0 / 1: which of the pair of samples
    double halfRate, ratio;
};

static inline float reverbShimmer(AbyssReverb* u, float x)   // the tail an octave up: a line read at twice the speed
{
    const uint32_t N = AbyssReverb::kShim, p = u->shP, p2 = (p + N / 2u) & (N - 1u), w = u->shW;
    const float s1 = u->shim[(w - (N - p)) & (N - 1u)], s2 = u->shim[(w - (N - p2)) & (N - 1u)];
    const float w1 = (float)(p < N / 2u ? p : N - p) / (float)(N / 2u), w2 = (float)(p2 < N / 2u ? p2 : N - p2) / (float)(N / 2u);
    u->shim[w & (N - 1u)] = abyss::Voice::clampf(x, -1.0f, 1.0f);
    u->shW = w + 1u;
    u->shP = (p + 1u) & (N - 1u);
    u->shLp += ((s1 * w1 + s2 * w2) - u->shLp) * 0.5f;
    u->shDc += (u->shLp - u->shDc) / 256.0f;
    return u->shLp - u->shDc;
}

void AbyssReverb_next(AbyssReverb* unit, int inNumSamples)
{
    const float* in = IN(R_IN);
    float* outL = OUT(0);
    float* outR = OUT(1);
    if (!unit->mem) { ClearUnitOutputs(unit, inNumSamples); return; }
    const float size = abyss::Voice::clampf(finite(IN0(R_SIZE), 0.6f), 0, 1) * 100.0f;
    const bool freeze = size >= 99.5f;
    const float tone = abyss::Voice::clampf(finite(IN0(R_TONE), 0.55f), 0, 1);
    const float mod = abyss::Voice::clampf(finite(IN0(R_MOD), 0.3f), 0, 1);
    const float shimmer = freeze ? 0.0f : abyss::Voice::clampf(finite(IN0(R_SHIMMER), 0), 0, 1) * 0.29907f;
    const double rt = 0.8 * std::pow(75.0, std::min(size, 99.0f) / 99.0);      // the decay: 0.8 .. 60 s
    float g[AbyssReverb::kLines];
    for (int j = 0; j < AbyssReverb::kLines; j++)
        g[j] = freeze ? 1.0f : (float)std::pow(10.0, -3.0 * (unit->len[j] / unit->halfRate) / rt);
    const float kd = freeze || tone >= 0.995f ? 1.0f
        : (float)(1.0 - std::exp(-2.0 * M_PI * 500.0 * std::pow(20.0, (double)tone) / unit->halfRate));   // damping 500 Hz .. 10 kHz
    const float apg = 0.5f + size * 0.0021973f;      // diffusion 0.5 .. 0.72: bigger blooms more
    const float ing = freeze ? 0.0f : 0.27466f;
    const float depth = mod * 22.0f * (float)unit->ratio;   // up to +-1 ms
    const float mk = (445.0f + (95.0f - std::min(size, 95.0f)) * 8.0f) / 256.0f;   // the wet's make-up
    static const double lfoHz[4] = {0.4077, 0.5650, 0.6902, 0.9309};
    for (int i = 0; i < inNumSamples; i++) {
        unit->inAcc += finite(in[i], 0);
        if (unit->phase == 0) {                      // the first of a pair: halfway to the next value
            unit->phase = 1;
            outL[i] = abyss::Voice::clampf(unit->heldL * mk, -2.0f, 2.0f);
            outR[i] = abyss::Voice::clampf(unit->heldR * mk, -2.0f, 2.0f);
            continue;
        }
        unit->phase = 0;
        const float x = unit->inAcc * 0.5f;
        unit->inAcc = 0;
        const float sh = shimmer > 0 ? reverbShimmer(unit, (unit->prevL + unit->prevR) * 0.5f) * shimmer : 0.0f;
        float v = abyss::Voice::clampf(x * 0.5f, -1.0f, 1.0f), s[8], h[8], a, b;
        for (int j = 0; j < 4; j++) {
            unit->lfo[j] += lfoHz[j] / unit->halfRate;
            if (unit->lfo[j] >= 1.0) unit->lfo[j] -= 1.0;
            unit->m[j] = (float)std::sin(2.0 * M_PI * unit->lfo[j]) * depth;
        }
        for (int j = 0; j < AbyssReverb::kAps; j++) {             // the diffusers
            float* buf = unit->mem + unit->apOff[j];
            const int w = unit->apW[j];
            const float z = buf[w], y = abyss::Voice::clampf(z - apg * v, -2.0f, 2.0f);
            buf[w] = abyss::Voice::clampf(v + apg * y, -1.0f, 1.0f);
            unit->apW[j] = w + 1 == unit->apLen[j] ? 0 : w + 1;
            v = y;
        }
        for (int j = 0; j < 8; j++) {                             // the lines' outputs, damped
            const float* base = unit->mem + unit->off[j];
            const int n = unit->size[j], w = unit->wp[j];
            if (j < 4) {                                          // wobbling: a fractional read
                float r = (float)w - ((float)unit->len[j] + unit->m[j]);
                while (r < 0) r += (float)n;
                const int i0 = (int)r % n, i1 = i0 + 1 == n ? 0 : i0 + 1;
                const float fr = r - std::floor(r);
                s[j] = base[i0] + (base[i1] - base[i0]) * fr;
            } else {
                int r = w - unit->len[j];
                if (r < 0) r += n;
                s[j] = base[r];
            }
            unit->lp[j] += (s[j] - unit->lp[j]) * kd;
            h[j] = unit->lp[j];
        }
        for (int j = 0; j < 8; j += 2) { a = h[j]; b = h[j + 1]; h[j] = a + b; h[j + 1] = a - b; }   // Hadamard 8
        for (int j = 0; j < 8; j += 4) {
            a = h[j]; b = h[j + 2]; h[j] = a + b; h[j + 2] = a - b;
            a = h[j + 1]; b = h[j + 3]; h[j + 1] = a + b; h[j + 3] = a - b;
        }
        for (int j = 0; j < 4; j++) { a = h[j]; b = h[j + 4]; h[j] = a + b; h[j + 4] = a - b; }
        for (int j = 0; j < 8; j++) {                             // / sqrt 8, the loop gain, the input; written
            float* base = unit->mem + unit->off[j];
            const int w = unit->wp[j];
            float f = abyss::Voice::clampf(h[j] * 0.35355339f, -2.0f, 2.0f) * g[j];
            f += (j & 1 ? -v : v) * ing;
            f += j & 2 ? -sh : sh;
            base[w] = zapgremlins(abyss::Voice::clampf(f, -1.0f, 1.0f));
            unit->wp[j] = w + 1 == unit->size[j] ? 0 : w + 1;
        }
        const float yl = (s[0] - s[2] + s[4] - s[6]) * 0.5f, yr = (s[1] - s[3] + s[5] - s[7]) * 0.5f;
        // back to full rate: this sample halfway from the last value, the next one the new value
        outL[i] = abyss::Voice::clampf((unit->prevL + yl) * 0.5f * mk, -2.0f, 2.0f);
        outR[i] = abyss::Voice::clampf((unit->prevR + yr) * 0.5f * mk, -2.0f, 2.0f);
        unit->heldL = yl; unit->heldR = yr;
        unit->prevL = yl; unit->prevR = yr;
    }
    for (int j = 0; j < 8; j++) unit->lp[j] = zapgremlins(unit->lp[j]);
    unit->shLp = zapgremlins(unit->shLp); unit->shDc = zapgremlins(unit->shDc);
}

void AbyssReverb_Ctor(AbyssReverb* unit)
{
    static const int LEN[8] = {1777, 2129, 2531, 3011, 3583, 4271, 5081, 6037};   // at half the original rate: 80 .. 274 ms
    static const int AP[4] = {211, 331, 563, 797};
    const double sr = SAMPLERATE;
    unit->halfRate = sr * 0.5;
    unit->ratio = sr / abyss::kOrigRate;
    const int pad = (int)std::ceil(48.0 * unit->ratio) + 2;
    int total = 0;
    for (int j = 0; j < 8; j++) {
        unit->len[j] = std::max(8, (int)std::lround(LEN[j] * unit->ratio));
        unit->size[j] = unit->len[j] + pad;
        unit->off[j] = total; total += unit->size[j];
        unit->wp[j] = 0; unit->lp[j] = 0;
    }
    for (int j = 0; j < 4; j++) {
        unit->apLen[j] = std::max(4, (int)std::lround(AP[j] * unit->ratio));
        unit->apOff[j] = total; total += unit->apLen[j];
        unit->apW[j] = 0; unit->m[j] = 0; unit->lfo[j] = j * 0.25;
    }
    unit->mem = (float*)RTAlloc(unit->mWorld, (total + AbyssReverb::kShim) * sizeof(float));
    if (unit->mem) {
        memset(unit->mem, 0, (total + AbyssReverb::kShim) * sizeof(float));
        unit->shim = unit->mem + total;
    } else {
        unit->shim = nullptr;
        Print("AbyssReverb: no memory for the delay lines\n");
    }
    unit->prevL = unit->prevR = unit->heldL = unit->heldR = unit->inAcc = unit->shLp = unit->shDc = 0;
    unit->shW = unit->shP = 0; unit->phase = 0;
    SETCALC(AbyssReverb_next);
    OUT0(0) = 0.0f; OUT0(1) = 0.0f;
}

void AbyssReverb_Dtor(AbyssReverb* unit) { if (unit->mem) RTFree(unit->mWorld, unit->mem); }

PluginLoad(OceanodeAbyss)
{
    ft = inTable;
    DefineSimpleUnit(AbyssVoice);
    DefineSimpleUnit(AbyssDrive);
    DefineDtorUnit(AbyssDelays);
    DefineDtorUnit(AbyssReverb);
}
