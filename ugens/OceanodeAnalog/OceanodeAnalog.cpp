//
//  OceanodeAnalog.cpp — AnalogBox's UGens.
//
//  MorphOsc.ar(freq, pm, skew, round, pw, centered, syncFreq)
//    The shared LFOs' morphing shape (scModulation / ModLfo: Width, Skew,
//    Round: triangle .. sine .. square) as a band-limited audio oscillator.
//    The shape is evaluated at 4x the sample rate; every corner (slope change)
//    and step (jump) of the shape gets a polyBLAMP / polyBLEP correction where
//    the phase crosses it (found from the shape itself: the breakpoints of the
//    piecewise warps, their sizes measured on either side), then two halfband
//    FIRs (19 and 63 taps, Kaiser, ~80 dB) decimate. Very steep stretches (Round near
//    1) are measured over half a sample, so they are corrected as steps.
//      freq      Hz (audio rate: exponential / linear FM from the synth)
//      pm        phase modulation, in cycles (audio rate)
//      skew      -1..1, round 0..1, pw 0..1, centered 0 / 1 (as the LFOs)
//      syncFreq  > 0: hard sync to a master at this frequency (exact: the
//                reset lands between samples, with its step corrected)
//    Output -1..1 (asymmetric shapes carry DC: LeakDC after it).
//
//  AnalogFilter.ar(in, freq, res, mode, type, drive, sat, feedback)
//    Zero-delay-feedback (TPT) filters: mode 0 SVF 2-pole, 1 SVF 4-pole
//    (resonance on the second stage), 2 ladder 2-pole, 3 ladder 4-pole;
//    type 0 LP, 1 BP, 2 HP, 3 notch. drive: input gain into the filter's tanh
//    (on its input / in its loop: the resonance squashes and growls), the
//    level made up after; sat 0..1: an asymmetric saturator after the filter;
//    feedback 0..1: the output back into the input through a clipper and a DC
//    block (screams with resonance). Cutoff at audio rate is fine.
//    mode 4 Comb: a delay of one period of freq (fractional, cubic), res
//    0..1 its gain; type 0 feedback +, 1 feedback - (odd harmonics, an
//    octave down), 2 feedforward +, 3 feedforward -; feedback 0..1 damps
//    the loop (a one-pole low-pass in it); drive pushes the loop's tanh.
//

#include "SC_PlugIn.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <alloca.h>

static InterfaceTable* ft;

namespace {

inline float inAt(Unit* unit, int index, int i) {
    return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index);
}
inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline double frac(double x) { return x - std::floor(x); }
// LinLin then clip (as the SynthDef's LinLin.kr(...).clip(...))
inline double lin(double x, double a, double b, double c, double d) {
    if (b == a) return c;
    return c + (x - a) / (b - a) * (d - c);
}

// ── The LFOs' shape (modulation.scd, ModLfo) ────────────────────────────────
struct ShapeParams {
    double skew = 0, round = 0.5, pw = 0.5;
    bool centered = true;
};

inline double customPow(double v, double amt) {
    const double k1 = 2.0 * amt * 0.99999;
    const double k2 = k1 / ((-amt * 0.999999) + 1.0);
    const double k3 = k2 * std::fabs(v) + 1.0;
    return v * (k2 + 1.0) / std::max(k3, 1e-6);
}

// Width (narrowing / widening) then skew: the phase the shape reads
struct Warp {
    double midpoint, leftMax, rightMin, lo, hi, threshold, pw, skew;
    bool centered;
    void set(const ShapeParams& s) {
        pw = clampd(s.pw, 0.001, 1.0);
        skew = clampd(s.skew, -1.0, 1.0);
        centered = s.centered;
        midpoint = clampd(lin(skew, -1, 1, 1, 0), 0, 1);
        leftMax = clampd(lin(1 - pw, 0, 0.5, 0, midpoint), 0, 1);
        rightMin = clampd(lin(pw, 0.5, 1, midpoint, 1), 0, 1);
        lo = clampd(0.5 - pw, 0, 1);
        hi = clampd(0.5 + pw, 0, 1);
        threshold = clampd(0.5 - skew * 0.5, 0, 1);
    }
    double width(double ph) const {
        if (pw < 0.5) {
            double n = centered ? clampd(lin(ph, lo, hi, 0, 1), 0, 1)
                                : clampd(lin(ph, 0, std::min(std::max(pw * 2, 1e-7), 1.0), 0, 1), 0, 1);
            // after the narrowed window: back to the cycle's start (it rests there
            // until the next one; the LFOs only do this with a negative skew)
            if (n >= 0.99999) n = 0;
            return n;
        }
        if (pw >= 0.99999) return midpoint;
        // widening: the first half quickly, a hold at the peak, the second
        // half quickly (each half clamped to its own range, as the Oceanode
        // oscillator's ofMap: clamping to 0..1 would play two cycles)
        if (ph < midpoint) return clampd(lin(ph, 0, std::max(leftMax, 1e-7), 0, midpoint), 0, midpoint);
        return clampd(lin(ph, std::min(rightMin, 1 - 1e-7), 1, midpoint, 1), midpoint, 1);
    }
    double skewed(double w) const {
        if (w >= threshold) return clampd(lin(w, std::min(threshold, 1 - 1e-7), 1, 0.5, 1), 0.5, 1);
        return clampd(lin(w, 0, std::max(threshold, 1e-7), 0, 0.5), 0, 0.5);
    }
    double operator()(double ph) const { return skewed(width(ph)); }
    // where the shape's window ends (narrowing: the warp drops to 0 after it)
    double windowEnd() const {
        if (pw >= 0.5) return 1.0 - 1e-12;
        // just before the drop (the warp reaches 0.99999 there)
        const double a = centered ? lo : 0.0, b = centered ? hi : std::min(1.0, pw * 2);
        return a + (b - a) * 0.99998;
    }
};

inline double shapeAt(double ph, double round) {
    const double w = ph * 2.0 * M_PI;
    if (round >= 1.0) return (ph >= 0.25 && ph < 0.75) ? 1.0 : 0.0;
    const double cosRaw = std::cos(w + M_PI);
    if (round >= 0.5) return clampd((customPow(cosRaw, (round - 0.5) * 2.0) + 1.0) * 0.5, 0, 1);
    const double tri = std::max(0.0, 1.0 - std::fabs(2.0 * ph - 1.0));
    const double cosMapped = clampd((cosRaw + 1.0) * 0.5, 0, 1);
    return tri + (cosMapped - tri) * (round / 0.5);
}

// ── Halfband decimators (Kaiser, ~80 dB): 4x -> 2x (19 taps, the wide
// transition there), 2x -> 1x (63 taps: pass to 20 kHz, stop from 28 kHz) ──
template<int N>
struct HalfbandTaps {
    static constexpr int TAPS = N, CENTER = N / 2;
    float h[N];
    HalfbandTaps() {
        const int HB_TAPS = N, HB_CENTER = N / 2;
        auto bessel0 = [](double x) {
            double sum = 1, term = 1;
            for (int k = 1; k < 40; k++) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
            return sum;
        };
        const double beta = 7.86;
        double total = 0;
        for (int n = 0; n < HB_TAPS; n++) {
            const double m = n - HB_CENTER;
            const double sinc = m == 0 ? 1.0 : std::sin(M_PI * m / 2.0) / (M_PI * m / 2.0);
            const double r = m / HB_CENTER;
            const double win = bessel0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / bessel0(beta);
            h[n] = (float)(0.5 * sinc * win);
            total += h[n];
        }
        for (float& x : h) x = (float)(x / total);
    }
};
constexpr int HB_TAPS = 63, HB_CENTER = 31, HB1_TAPS = 19, HB1_CENTER = 9;
constexpr int OVERSAMPLE = 4;
const HalfbandTaps<HB_TAPS>& halfband() {
    static const HalfbandTaps<HB_TAPS> taps;
    return taps;
}
const HalfbandTaps<HB1_TAPS>& halfband1() {
    static const HalfbandTaps<HB1_TAPS> taps;
    return taps;
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════
// MorphOsc
// ════════════════════════════════════════════════════════════════════════════

enum { kFreq, kPm, kSkew, kRound, kPw, kCentered, kSync, kAwake };

struct MorphOsc : public Unit {
    double phase, master, prevPhi;
    float prevPm;
    double prevY;                  // the last oversampled value (still open to corrections)
    float hist[HB_TAPS * 2];       // 2x -> 1x history (doubled ring: contiguous reads)
    int histPos;
    float hist1[HB1_TAPS * 2];     // 4x -> 2x history
    int hist1Pos;
    ShapeParams shape;
    Warp warp;
    double h;                      // measuring window (phase) of the breakpoints
    // breakpoints: phase, jump, slope change (per unit phase)
    static constexpr int MAX_BP = 12;
    double bp[MAX_BP], bpJump[MAX_BP], bpSlope[MAX_BP];
    int numBp;
    bool primed;
    float held;                    // while asleep: the output's mean (below)
    int warm;                      // samples left before it may sleep
};

// The optional awake input (after the last one the UGen always had): a block
// whose samples are all <= 0 computes nothing, holds a value and keeps every
// state as it was, so waking continues where it stopped (a silent voice:
// AnalogBox passes its gate / Amp envelope). Absent: always awake.
// MorphOsc holds its output's mean (a LeakDC after it then drains to the
// waveform's own DC: no thump when the waveform resumes); AnalogFilter its last
// value. Neither sleeps in its first 0.1 s (`warm`), so the state downstream
// is settled before a voice's first note.
static inline bool asleep(Unit* unit, int index, int inNumSamples, int& warm) {
    if ((int)unit->mNumInputs <= index) return false;
    if (warm > 0) { warm -= inNumSamples; return false; }
    if (INRATE(index) != calc_FullRate) return IN0(index) <= 0.f;
    const float* a = IN(index);
    for (int i = 0; i < inNumSamples; i++) if (a[i] > 0.f) return false;
    return true;
}
static inline void holdOut(float* out, float v, int inNumSamples) {
    for (int i = 0; i < inNumSamples; i++) out[i] = v;
}

static void MorphOsc_next(MorphOsc* unit, int inNumSamples);

static inline double morphValue(const MorphOsc* unit, double phi) {
    return shapeAt(unit->warp(frac(phi)), unit->shape.round) * 2.0 - 1.0;
}

// The phases where the width stage changes slope (it is straight between
// them, up to the window's end), sorted, in 0..end
static int widthKnots(const Warp& w, double* k) {
    const double end = w.windowEnd();
    int n = 0;
    k[n++] = 0.0;
    if (w.pw < 0.5) {
        if (w.centered) { k[n++] = w.lo; k[n++] = w.hi; }
        else k[n++] = std::min(std::max(w.pw * 2, 1e-7), 1.0);
    } else if (w.pw < 0.99999) {
        k[n++] = std::max(w.leftMax, 1e-7); k[n++] = w.midpoint; k[n++] = std::min(w.rightMin, 1 - 1e-7);
    }
    k[n++] = end;
    for (int i = 0; i < n; i++) k[i] = clampd(k[i], 0.0, end);
    std::sort(k, k + n);
    return n;
}

// The smallest phase in the knots' span where f (rising, straight between the
// knots) reaches target, or -1: exact, where a bisection took 48 evaluations
template<class F>
static double inverseRising(F f, const double* k, int n, double target) {
    double a = k[0], fa = f(a);
    if (fa >= target) return a;
    for (int i = 1; i < n; i++) {
        const double b = k[i], fb = f(b);
        if (fb >= target) {
            if (b <= a || fb <= fa) return b;
            return clampd(a + (target - fa) / (fb - fa) * (b - a), a, b);
        }
        a = b; fa = fb;
    }
    return -1;
}

// The smallest phase whose warped value reaches `target` (the warp only
// rises, except the one drop narrowing makes, itself a breakpoint).
// skew bends the warp where the width stage crosses its threshold: a knot too
static double inverseWarp(const Warp& w, double target) {
    double k[8];
    int n = widthKnots(w, k);
    const double t = inverseRising([&](double p) { return w.width(p); }, k, n, w.threshold);
    if (t >= 0) { k[n++] = t; std::sort(k, k + n); }
    return inverseRising(w, k, n, target);
}

// Breakpoints of the shape now, with their step and corner sizes
static void MorphOsc_breakpoints(MorphOsc* unit, double dt) {
    Warp& w = unit->warp;
    double cand[24];
    int n = 0;
    cand[n++] = 0.0;
    if (w.pw < 0.5) {
        if (w.centered) { cand[n++] = w.lo; cand[n++] = w.hi; }
        else cand[n++] = std::min(1.0, w.pw * 2);
    } else if (w.pw < 0.99999) {
        cand[n++] = w.leftMax; cand[n++] = w.rightMin; cand[n++] = w.midpoint;
    }
    // the skew threshold, then the shape's own corners / edges (0.25, 0.5, 0.75)
    {
        // the width stage alone: where it reaches the threshold
        double k[8];
        const int nk = widthKnots(w, k);
        const double t = inverseRising([&](double p) { return w.width(p); }, k, nk, w.threshold);
        if (t >= 0) cand[n++] = t;
    }
    for (double target : {0.25, 0.5, 0.75}) {
        const double p = inverseWarp(w, target);
        if (p >= 0) cand[n++] = p;
    }
    std::sort(cand, cand + n);
    const double hh = clampd(std::fabs(dt) * 0.5, 1e-6, 0.02);
    unit->h = hh;
    unit->numBp = 0;
    double last = -1;
    for (int i = 0; i < n && unit->numBp < MorphOsc::MAX_BP; i++) {
        const double b = frac(cand[i]);
        if (last >= 0 && std::fabs(b - last) < 1e-9) continue;
        last = b;
        const double fl = morphValue(unit, b - hh), fl2 = morphValue(unit, b - 2 * hh);
        const double fr = morphValue(unit, b + hh), fr2 = morphValue(unit, b + 2 * hh);
        const double sl = (fl - fl2) / hh, sr = (fr2 - fr) / hh;
        // the step: both sides extrapolated to b (a steep stretch inside the window counts as a step)
        const double jump = (fr - sr * hh) - (fl + sl * hh);
        const double slope = sr - sl;
        if (std::fabs(jump) < 1e-7 && std::fabs(slope) < 1e-5) continue;
        unit->bp[unit->numBp] = b;
        unit->bpJump[unit->numBp] = jump;
        unit->bpSlope[unit->numBp] = slope;
        unit->numBp++;
    }
}

static void MorphOsc_Ctor(MorphOsc* unit) {
    unit->phase = 0;
    unit->master = 0;
    unit->prevPm = 0;
    unit->prevPhi = 0;
    unit->prevY = 0;
    std::fill(unit->hist, unit->hist + HB_TAPS * 2, 0.0f);
    unit->histPos = 0;
    std::fill(unit->hist1, unit->hist1 + HB1_TAPS * 2, 0.0f);
    unit->hist1Pos = 0;
    unit->numBp = 0;
    unit->primed = false;
    unit->held = 0.f;
    unit->warm = (int)(SAMPLERATE * 0.1);
    halfband();
    halfband1();
    SETCALC(MorphOsc_next);
    MorphOsc_next(unit, 1);
    // the first sample again from the start (the Ctor's call only primed the state)
    unit->phase = 0;
    unit->master = 0;
    unit->prevY = 0;
    std::fill(unit->hist, unit->hist + HB_TAPS * 2, 0.0f);
    unit->histPos = 0;
    std::fill(unit->hist1, unit->hist1 + HB1_TAPS * 2, 0.0f);
    unit->hist1Pos = 0;
    unit->held = 0.f;
}

// Corrections for a phase segment a -> a + d (d may be negative: PM) lasting
// `dur` oversampled samples and ending `after` samples before the current one
static inline void MorphOsc_cross(MorphOsc* unit, double a, double d, double dur, double after, double& yPrev, double& yCur) {
    if (d == 0) return;
    const double ad = std::fabs(d);
    const double dir = d > 0 ? 1.0 : -1.0;
    for (int k = 0; k < unit->numBp; k++) {
        const double b = unit->bp[k];
        const double x = d > 0 ? frac(b - a) : frac(a - b);   // distance to the breakpoint along the motion
        if (x <= 0 || x > ad) continue;
        // time from the crossing to the current sample, in (oversampled) samples
        double tau = (ad - x) / ad * dur + after;
        if (tau >= 1.0) tau = 0.999999;
        const double J = dir * unit->bpJump[k];
        const double K = dir * unit->bpSlope[k] * (d / std::max(dur, 1e-9));   // slope change per sample
        const double u = 1.0 - tau;
        yCur += J * (-0.5 * u * u) + K * (u * u * u / 6.0);
        yPrev += J * (0.5 * tau * tau) + K * (tau * tau * tau / 6.0);
    }
}

void MorphOsc_next(MorphOsc* unit, int inNumSamples) {
    float* out = OUT(0);
    // asleep: the phases stay where they stopped, so the waveform (and the
    // filters after it, asleep too) resume seamlessly. (Moving the phase on by
    // the time slept, as if free-running, was tried: the jump is remembered by a
    // comb / resonant filter and heard a period into the next note.)
    if (asleep(unit, kAwake, inNumSamples, unit->warm)) { holdOut(out, unit->held, inNumSamples); return; }
    const double sr2 = SAMPLERATE * OVERSAMPLE;   // (the oversampled rate)
    // the shape: control rate (its first sample when audio rate)
    ShapeParams s;
    s.skew = IN0(kSkew);
    s.round = clampd(IN0(kRound), 0, 1);
    s.pw = IN0(kPw);
    s.centered = IN0(kCentered) > 0.5f;
    const double dt0 = IN0(kFreq) / sr2;
    if (!unit->primed || s.skew != unit->shape.skew || s.round != unit->shape.round || s.pw != unit->shape.pw ||
        s.centered != unit->shape.centered || std::fabs(std::fabs(dt0) * 0.5 - unit->h) > unit->h * 0.25) {
        unit->shape = s;
        unit->warp.set(s);
        MorphOsc_breakpoints(unit, dt0);
        unit->primed = true;
    }
    const float* taps = halfband().h;
    const float* taps1 = halfband1().h;

    for (int i = 0; i < inNumSamples; i++) {
        const double dt = inAt(unit, kFreq, i) / sr2;
        const float pmNow = inAt(unit, kPm, i);
        const double mdt = inAt(unit, kSync, i) / sr2;
        for (int k = 0; k < OVERSAMPLE; k++) {
            const double pm = unit->prevPm + (pmNow - unit->prevPm) * (k + 1) / (double)OVERSAMPLE;
            double yPrev = unit->prevY, yCur;
            bool synced = false;
            double syncT = 0;   // samples since the master's wrap
            if (mdt > 0) {
                unit->master += mdt;
                if (unit->master >= 1.0) {
                    unit->master -= std::floor(unit->master);
                    synced = true;
                    syncT = std::min(0.999999, unit->master / mdt);
                }
            }
            const double pOld = unit->phase;
            if (synced) {
                const double atWrap = pOld + dt * (1.0 - syncT);      // the slave's phase when reset
                const double phiWrap = atWrap + pm;
                const double phiStart = 0.0 + pm;
                unit->phase = frac(dt * syncT);
                const double phi = unit->phase + pm;
                yCur = morphValue(unit, phi);
                // before the reset: prevPhi -> phiWrap, ending syncT samples ago
                double d1 = phiWrap - unit->prevPhi;
                d1 -= std::round(d1);
                MorphOsc_cross(unit, unit->prevPhi, d1, 1.0 - syncT, syncT, yPrev, yCur);
                // the reset itself: a step and a corner
                const double hh = unit->h;
                const double vBefore = morphValue(unit, phiWrap), vAfter = morphValue(unit, phiStart);
                const double sBefore = (vBefore - morphValue(unit, phiWrap - hh)) / hh;
                const double sAfter = (morphValue(unit, phiStart + hh) - vAfter) / hh;
                const double J = vAfter - vBefore, K = (sAfter - sBefore) * dt;
                const double tau = syncT, u = 1.0 - tau;
                yCur += J * (-0.5 * u * u) + K * (u * u * u / 6.0);
                yPrev += J * (0.5 * tau * tau) + K * (tau * tau * tau / 6.0);
                // after it: phiStart -> phi
                MorphOsc_cross(unit, phiStart, phi - phiStart, syncT, 0.0, yPrev, yCur);
                unit->prevPhi = phi;
            } else {
                unit->phase = frac(pOld + dt);
                const double phi = unit->phase + pm;
                yCur = morphValue(unit, phi);
                double d = phi - unit->prevPhi;
                d -= std::round(d);
                MorphOsc_cross(unit, unit->prevPhi, d, 1.0, 0.0, yPrev, yCur);
                unit->prevPhi = phi;
            }
            // yPrev is final: into the 4x -> 2x decimator; every second one on to 2x -> 1x
            const int p1 = unit->hist1Pos;
            unit->hist1[p1] = unit->hist1[p1 + HB1_TAPS] = (float)yPrev;
            unit->hist1Pos = (p1 + 1) % HB1_TAPS;
            if (k & 1) {
                const float* x1 = unit->hist1 + unit->hist1Pos;
                float a1 = taps1[HB1_CENTER] * x1[HB1_CENTER];
                for (int j = 0; j < HB1_TAPS; j += 2) a1 += taps1[j] * x1[j];
                const int pos = unit->histPos;
                unit->hist[pos] = unit->hist[pos + HB_TAPS] = a1;
                unit->histPos = (pos + 1) % HB_TAPS;
            }
            unit->prevY = yCur;
        }
        unit->prevPm = pmNow;
        // decimate: the newest HB_TAPS values, oldest first from histPos
        const float* x = unit->hist + unit->histPos;
        float acc = taps[HB_CENTER] * x[HB_CENTER];
        for (int j = 0; j < HB_TAPS; j += 2) acc += taps[j] * x[j];   // odd offsets from the centre (the even ones are 0)
        out[i] = zapgremlins(acc);
    }
    // the mean (a one-pole over ~50 ms of block means): held while asleep
    double sum = 0;
    for (int i = 0; i < inNumSamples; i++) sum += out[i];
    const double a = 1.0 - std::exp(-inNumSamples / (0.05 * SAMPLERATE));
    unit->held = zapgremlins((float)(unit->held + a * (sum / inNumSamples - unit->held)));
}

// ════════════════════════════════════════════════════════════════════════════
// AnalogFilter
// ════════════════════════════════════════════════════════════════════════════

enum { fIn, fFreq, fRes, fMode, fType, fDrive, fSat, fFeedback, fAwake };

struct AnalogFilter : public Unit {
    double s1, s2, s3, s4;      // ladder stage states / SVF integrators (stage 1: s1 s2, stage 2: s3 s4)
    double lastOut, fbLow;       // the output (feedback) and its DC block
    double lastFc, g;
    float* line;                 // the comb's delay line (a power of two, >= 0.11 s)
    int lineMask, writePos;
    double damp, dcIn, dcOut;    // the comb's loop low-pass and DC block
    float held;                  // the last output (held while asleep: the awake input, as MorphOsc's)
    int warm;
};

static void AnalogFilter_next(AnalogFilter* unit, int inNumSamples);

static void AnalogFilter_Ctor(AnalogFilter* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.11) + 8) len <<= 1;
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->lineMask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->writePos = 0;
    unit->damp = unit->dcIn = unit->dcOut = 0;
    unit->s1 = unit->s2 = unit->s3 = unit->s4 = 0;
    unit->lastOut = 0;
    unit->fbLow = 0;
    unit->lastFc = -1;
    unit->g = 0;
    unit->held = 0.f;
    unit->warm = (int)(SAMPLERATE * 0.1);
    SETCALC(AnalogFilter_next);
    AnalogFilter_next(unit, 1);
    unit->s1 = unit->s2 = unit->s3 = unit->s4 = 0;
    unit->lastOut = 0;
    unit->held = 0.f;
}

static void AnalogFilter_Dtor(AnalogFilter* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}

// Comb: fractional delay (cubic) of one period, gain res, damped loop
static inline double combRead(const AnalogFilter* unit, double delay) {
    const float* b = unit->line;
    const int m = unit->lineMask;
    const double pos = unit->writePos - delay;
    const int i = (int)std::floor(pos);
    const double t = pos - i;
    const double y0 = b[(i - 1) & m], y1 = b[i & m], y2 = b[(i + 1) & m], y3 = b[(i + 2) & m];
    const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

static inline double softSat(double x, double amount) {
    return amount <= 0 ? x : x + (std::tanh(x) - x) * amount;
}

void AnalogFilter_next(AnalogFilter* unit, int inNumSamples) {
    float* out = OUT(0);
    if (asleep(unit, fAwake, inNumSamples, unit->warm)) { holdOut(out, unit->held, inNumSamples); return; }
    const double sr = SAMPLERATE;
    const int mode = std::clamp((int)IN0(fMode), 0, unit->line ? 4 : 3);
    const int type = std::clamp((int)IN0(fType), 0, 3);
    // drive: the input gain into the filter's own nonlinearity (tanh on its
    // input / in its loop), the level made up after; sat: a saturator after the
    // filter (its harmonics stay); feedback: the output back into the input
    // through a clipper and a DC block
    const double drive = std::max(0.01f, IN0(fDrive));
    // half of the drive (in dB) pushes the filter's input, half a clipper after it (grit that stays)
    const double driveIn = std::sqrt(drive), drivePost = std::sqrt(drive);
    const double makeup = std::pow(driveIn, -0.6), postNorm = drive > 1.0001 ? 1.0 / (std::tanh(drivePost) * std::sqrt(drivePost)) : 1.0;
    const double sat = clampd(IN0(fSat), 0, 1);
    const double satK = 1.0 + 9.0 * sat, satBias = 0.2 * sat, satOff = std::tanh(satBias), satNorm = 1.0 / std::sqrt(satK);
    const double fbAmt = mode == 4 ? 0.0 : clampd(IN0(fFeedback), 0, 1);
    // comb: Feedback is the loop's damping (a one-pole low-pass, 18 kHz .. 400 Hz)
    const double dampAmt = clampd(IN0(fFeedback), 0, 1);
    const double dampHz = 18000.0 * std::pow(400.0 / 18000.0, dampAmt);
    const double dampCoef = 1.0 - std::exp(-2.0 * M_PI * std::min(dampHz, sr * 0.45) / sr);
    const double dcCoef = 1.0 - 2.0 * M_PI * 10.0 / sr;
    const double fbCoef = 1.0 - std::exp(-2.0 * M_PI * 120.0 / sr);   // the loop's DC block / low cut
    const double fbMakeup = 1.0 / (1.0 + 2.5 * fbAmt);
    double s1 = unit->s1, s2 = unit->s2, s3 = unit->s3, s4 = unit->s4, lastOut = unit->lastOut, fbLow = unit->fbLow;

    for (int i = 0; i < inNumSamples; i++) {
        const double fc = clampd(inAt(unit, fFreq, i), 10.0, sr * 0.45);
        if (fc != unit->lastFc) { unit->lastFc = fc; unit->g = std::tan(M_PI * fc / sr); }
        const double g = unit->g;
        const double res = clampd(inAt(unit, fRes, i), 0, 1);
        double x = inAt(unit, fIn, i);
        x *= driveIn;
        if (fbAmt > 0) {
            const double f = std::tanh(2.0 * lastOut);
            fbLow += fbCoef * (f - fbLow);
            x += fbAmt * 2.0 * (f - fbLow);
        }
        double y = 0;

        if (mode == 4) {
            // comb: one period of fc (feedback -: half the pitch, odd harmonics)
            const double delay = clampd(sr / fc, 2.0, (double)unit->lineMask - 4.0);
            const double gain = (type == 1 || type == 3 ? -1.0 : 1.0) * res * 0.995;
            double d = combRead(unit, delay);
            unit->damp += dampCoef * (d - unit->damp);
            d = unit->damp;
            double w;
            if (type <= 1) {
                // feedback: the loop through tanh (drive pushes it), a DC block
                y = x + gain * d;
                w = drive > 1.0001 ? std::tanh(y) : clampd(y, -4.0, 4.0);
                const double dc = w - unit->dcIn + dcCoef * unit->dcOut;
                unit->dcIn = w; unit->dcOut = dc;
                w = dc;
                y *= 1.0 - 0.75 * res;          // the peaks' level, about as the dry
            } else {
                // feedforward: notches between the harmonics (or on them)
                w = x;
                y = (x + gain * d) / (1.0 + 0.5 * res);
            }
            unit->line[unit->writePos & unit->lineMask] = (float)w;
            unit->writePos = (unit->writePos + 1) & unit->lineMask;
        } else if (mode <= 1) {
            // Cytomic / Simper SVF
            auto svf = [&](double v0, double k, double& ic1, double& ic2, double& lp, double& bp, double& hp) {
                const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const double v3 = v0 - ic2;
                const double v1 = a1 * ic1 + a2 * v3;
                const double v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = std::tanh(2 * v1 - ic1);
                ic2 = 2 * v2 - ic2;
                lp = v2; bp = v1; hp = v0 - k * v1 - v2;
            };
            auto pick = [&](double lp, double bp, double hp, double k) {
                switch (type) {
                    case 0: return lp;
                    case 1: return bp * k;   // unity at the peak
                    case 2: return hp;
                    default: return lp + hp;
                }
            };
            double lp, bp, hp;
            x = std::tanh(x);
            if (mode == 0) {
                const double k = std::max(0.005, 2.0 * (1.0 - res));
                svf(x, k, s1, s2, lp, bp, hp);
                y = pick(lp, bp, hp, std::max(k, 0.3));
            } else {
                // 4-pole: Butterworth pair, the resonance on the second stage
                const double k1 = 1.8478, k2 = std::max(0.005, 0.7654 * 2.0 * (1.0 - res) / 1.0);
                svf(x, k1, s1, s2, lp, bp, hp);
                const double first = pick(lp, bp, hp, k1);
                svf(first, k2, s3, s4, lp, bp, hp);
                y = pick(lp, bp, hp, std::max(k2, 0.3));
            }
        } else {
            // Zavalishin TPT ladder
            const double G = g / (1.0 + g), beta = 1.0 / (1.0 + g);
            // the resonance takes the lows down (LP gain 1 / (1 + k)): the LP is
            // made up after (all of it in the 2-pole, half in the 4-pole, Moog-like)
            double u, y1, y2, y3, y4, k;
            if (mode == 3) {
                k = res * 4.2;
                const double S = G * G * G * beta * s1 + G * G * beta * s2 + G * beta * s3 + beta * s4;
                u = (x - k * S) / (1.0 + k * G * G * G * G);
            } else {
                k = res * res * 24.0;
                const double S = G * beta * s1 + beta * s2;
                u = (x - k * S) / (1.0 + k * G * G);
            }
            u = std::tanh(u);
            auto stage = [&](double in, double& s) {
                const double v = (in - s) * G;
                const double o = v + s;
                s = o + v;
                return o;
            };
            y1 = stage(u, s1);
            y2 = stage(y1, s2);
            if (mode == 3) {
                y3 = stage(y2, s3);
                y4 = stage(y3, s4);
                const double hp4 = u - 4.0 * y1 + 6.0 * y2 - 4.0 * y3 + y4;
                switch (type) {
                    case 0: y = y4 * (1.0 + 0.5 * k); break;
                    case 1: y = 4.0 * (y2 - 2.0 * y3 + y4) / (1.0 + 0.6 * k); break;
                    case 2: y = hp4; break;
                    default: y = y4 - hp4; break;   // in phase at the cutoff: the difference notches
                }
            } else {
                switch (type) {
                    case 0: y = y2 * (1.0 + k); break;
                    case 1: y = 2.0 * (y1 - y2) * std::sqrt(1.0 + k * k * 0.25); break;   // unity at the cutoff
                    case 2: y = u - 2.0 * y1 + y2; break;
                    default: y = y2 + (u - 2.0 * y1 + y2); break;   // opposite at the cutoff: the sum notches
                }
            }
        }
        if (!std::isfinite(y)) {
            y = 0; s1 = s2 = s3 = s4 = 0; fbLow = 0;
            if (unit->line) std::fill(unit->line, unit->line + unit->lineMask + 1, 0.0f);
            unit->damp = unit->dcIn = unit->dcOut = 0;
        }
        lastOut = y;
        y *= makeup * fbMakeup;
        if (drive > 1.0001) y = std::tanh(y * drivePost) * postNorm;
        if (sat > 0) y = (std::tanh(y * satK + satBias) - satOff) * satNorm;
        out[i] = (float)y;
    }
    auto flush = [](double v) { return std::fabs(v) < 1e-30 ? 0.0 : v; };
    unit->s1 = flush(s1); unit->s2 = flush(s2);
    unit->s3 = flush(s3); unit->s4 = flush(s4);
    unit->lastOut = lastOut;
    unit->fbLow = flush(fbLow);
    unit->damp = flush(unit->damp); unit->dcOut = flush(unit->dcOut);
    unit->held = out[inNumSamples - 1];
}

// ReaktorComb: the original PolyComb's comb (its Comb Filter macro and Core
// cell), per sample: y = in + fb * sat(y[n - period], level), the period one
// cycle of freq (cubic read); sat: the Core library's parabolic saturator,
// x (1 - |x| / 4L) on x clipped at +-2L (full saturation at L). Out: the dry
// input and the delayed signal crossfaded by mix, through the same saturator
// at outLevel (the macro's output Saturator). Feedback may exceed 1: the
// saturator holds the loop. damp (optional 7th input, 0..1): a one-pole low-pass
// in the loop, lp = (1 - damp) y + damp lp, written to the line (0: none, the
// loop as it was, sample for sample); each turn loses more of the high partials.
// Optional inputs after it (ReaktorComb.arLegacy; absent: as before, sample for sample):
//   law     0: dry / wet linear, 1: equal power (cos / sin of the quarter turn)
//   extra   samples added to the loop (PolyComb 6 / 7: 1, their loop is one sample long)
//   dc      Hz of a one-pole high-pass on what is written to the line (0: none)
// The line: 0.19 s (8192 samples at 44.1 kHz) as it always was. The legacy variant alone goes on to one second, as
// Reaktor's Single Delay (its buffer is 1000 ms): the first time a delay longer than the line is asked for, a line of
// one second takes its place (its content kept). Callers without the legacy inputs never get there: same samples.
//   active  (optional input after dc) at or below 0.5: zeros out, nothing computed, the loop's state kept; its line is
//           allocated the first time it is active (a voice whose resonator is another circuit pays nothing here)
struct ReaktorComb : public Unit {
    float* line;
    int mask, writePos;
    double lp, dcState;
    bool grown, tried;
};
static void ReaktorComb_next(ReaktorComb* unit, int inNumSamples);
static inline double rcSat(double x, double L) {
    L = std::max(L, 2e-12);
    const double m = 2.0 * L;
    x = std::clamp(x, -m, m);
    return x * (1.0 - std::fabs(x) / (4.0 * L));
}
static inline bool ReaktorComb_active(const ReaktorComb* unit) { return !(unit->mNumInputs > 10 && IN0(10) <= 0.5f); }
static void ReaktorComb_alloc(ReaktorComb* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.11) + 8) len <<= 1;
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->mask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->tried = true;
}
static void ReaktorComb_Ctor(ReaktorComb* unit) {
    unit->line = nullptr; unit->mask = 0; unit->tried = false;
    if (ReaktorComb_active(unit)) ReaktorComb_alloc(unit);
    unit->writePos = 0;
    unit->lp = 0.0;
    unit->dcState = 0.0;
    unit->grown = false;
    SETCALC(ReaktorComb_next);
    OUT0(0) = 0.0f;
}
static void ReaktorComb_Dtor(ReaktorComb* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}
static void ReaktorComb_next(ReaktorComb* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    if (!ReaktorComb_active(unit)) { for (int i = 0; i < inNumSamples; ++i) out[i] = 0.0f; return; }
    if (!unit->line && !unit->tried) ReaktorComb_alloc(unit);
    if (!unit->line) { for (int i = 0; i < inNumSamples; ++i) out[i] = in[i]; return; }
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    float* b = unit->line;
    const int m = unit->mask;
    int w = unit->writePos;
    const double sr = SAMPLERATE, maxDelay = (double)(m - 4);
    const bool hasDamp = unit->mNumInputs > 6;     // defs built before the input existed
    const bool legacy = unit->mNumInputs > 9;      // law, extra, dc
    const bool power = legacy && IN0(7) > 0.5f;
    const double extra = legacy ? std::clamp((double)IN0(8), 0.0, 8.0) : 0.0;
    const double dcHz = legacy ? std::max(0.0, (double)IN0(9)) : 0.0;
    const double dcA = dcHz > 0.0 ? std::exp(-2.0 * M_PI * dcHz / sr) : 0.0;
    double lp = unit->lp, dcS = unit->dcState;
    if (legacy && !unit->grown) {
        // (legacy only) a period longer than the line: one second of line from here on
        double fmin = at(1, 0);
        if (INRATE(1) == calc_FullRate) for (int i = 1; i < inNumSamples; ++i) fmin = std::min(fmin, (double)IN(1)[i]);
        if (sr / std::max(fmin, 1.0) + extra > maxDelay) {
            int len = 1;
            while (len < (int)sr + 8) len <<= 1;
            float* nb = len > m + 1 ? (float*)RTAlloc(unit->mWorld, len * sizeof(float)) : nullptr;
            unit->grown = true;                      // (no memory: the short line stays, and is not asked again)
            if (nb) {
                std::fill(nb, nb + len, 0.0f);
                const int nm = len - 1;
                for (int k = 1; k <= m + 1; ++k) nb[(w - k) & nm] = b[(w - k) & m];      // the past, where the new line looks for it
                RTFree(unit->mWorld, b);
                unit->line = nb; unit->mask = nm;
                unit->writePos = w = w & nm;
                ReaktorComb_next(unit, inNumSamples);
                return;
            }
        }
    }
    // (Reaktor's Single Delay holds one second)
    const double maxD = legacy ? std::min(maxDelay, sr) : maxDelay;
    // (the mix at control rate: its cos / sin once per block, the same numbers)
    const bool mixK = INRATE(4) != calc_FullRate;
    const double mixB = std::clamp((double)IN0(4), 0.0, 1.0);
    const double cosB = std::cos(mixB * 0.5 * M_PI), sinB = std::sin(mixB * 0.5 * M_PI);
    for (int i = 0; i < inNumSamples; ++i) {
        const double x = in[i];
        const double fc = std::clamp(at(1, i), 1.0, sr * 0.45);
        const double fb = at(2, i), L = at(3, i), mix = std::clamp(at(4, i), 0.0, 1.0), outL = at(5, i);
        const double a = hasDamp ? std::clamp(at(6, i), 0.0, 0.9999) : 0.0;
        const double delay = std::clamp(sr / fc + extra, 2.0, maxD);
        const double pos = w - delay;
        const int k = (int)std::floor(pos);
        const double t = pos - k;
        const double y0 = b[(k - 1) & m], y1 = b[k & m], y2 = b[(k + 1) & m], y3 = b[(k + 2) & m];
        const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        const double d = ((c3 * t + c2) * t + c1) * t + y1;
        double y = x + fb * rcSat(d, L);
        if (!std::isfinite(y) || std::fabs(y) < 1e-30) y = 0.0;
        if (a > 0.0) {
            lp = (1.0 - a) * y + a * lp;
            if (!std::isfinite(lp) || std::fabs(lp) < 1e-30) lp = 0.0;
            y = lp;
        } else lp = y;
        if (dcA > 0.0) {
            // what goes round the loop loses its constant part (the input's share of it too)
            dcS = (1.0 - dcA) * y + dcA * dcS;
            if (!std::isfinite(dcS) || std::fabs(dcS) < 1e-30) dcS = 0.0;
            y -= dcS;
        }
        b[w & m] = (float)y;
        w = (w + 1) & m;
        if (power) out[i] = mixK ? (float)rcSat(cosB * x + sinB * d, outL) : (float)rcSat(std::cos(mix * 0.5 * M_PI) * x + std::sin(mix * 0.5 * M_PI) * d, outL);
        else out[i] = (float)rcSat((1.0 - mix) * x + mix * d, outL);
    }
    unit->lp = lp;
    unit->dcState = dcS;
    unit->writePos = w;
}

// ReaktorMulti4: the original PolyComb's filters (Reaktor's Multi/LP 4-Pole): a
// 4-pole ladder (zero-delay feedback, linear), resonance 0..1 -> loop gain 0..4
// (1: self-oscillation), its outputs mixed from the stages (u: the input after
// the loop, y1..y4 the stages). type as PolyComb's filter types:
//   0 LP (4-pole)  1 HP (2-pole)  2 BP (2-pole)  3 notch  4 LP2  5 LP4  6 HP2
//   7 HP4  8 BP2  9 BP4  10 BL4 (1-pole HP, 3-pole LP)  11 notch
// type at audio rate switches per sample (the stages are shared by every type).
// The ladder's g = tan(pi fc / sr) and G = g / (1 + g) for the last cutoff asked: the same numbers while it holds
// (lastFc starts as NaN, which equals nothing: the first sample computes them).
struct ReaktorMulti4Coefs {
    double lastFc = std::numeric_limits<double>::quiet_NaN(), g = 0.0, G = 0.0;
};
struct ReaktorMulti4 : public Unit {
    double s[4];
    ReaktorMulti4Coefs coefs;
};
static void ReaktorMulti4_next(ReaktorMulti4* unit, int inNumSamples);
static void ReaktorMulti4_Ctor(ReaktorMulti4* unit) {
    for (double& v : unit->s) v = 0.0;
    unit->coefs = ReaktorMulti4Coefs();
    SETCALC(ReaktorMulti4_next);
    OUT0(0) = 0.0f;
}
// the kernel, shared with PolyCombBoxFilter (types 12..23): one sample, x the input, the type already 0..11
static inline double reaktorMulti4Tick(double* s, ReaktorMulti4Coefs& coefs, double x0, double fcIn, double resIn, int type, double sr) {
    if (fcIn != coefs.lastFc) {
        const double fc = std::clamp(fcIn, 10.0, sr * 0.45);
        coefs.g = std::tan(M_PI * fc / sr);
        coefs.G = coefs.g / (1.0 + coefs.g);
        coefs.lastFc = fcIn;
    }
    const double k = 4.0 * std::clamp(resIn, 0.0, 0.995);
    const double G = coefs.G;
    // y4 = G^4 u + S, u = x - k y4
    const double S = G * G * G * (1.0 - G) * s[0] + G * G * (1.0 - G) * s[1] + G * (1.0 - G) * s[2] + (1.0 - G) * s[3];
    const double G4 = G * G * G * G;
    const double u = (x0 - k * S) / (1.0 + k * G4);
    double y[4], x = u;
    for (int n = 0; n < 4; ++n) {
        const double v = (x - s[n]) * G;
        y[n] = v + s[n];
        s[n] = y[n] + v;
        if (!std::isfinite(s[n]) || std::fabs(s[n]) < 1e-30) s[n] = 0.0;
        x = y[n];
    }
    double o;
    switch (type) {
        case 1: case 6: o = u - 2.0 * y[0] + y[1]; break;                                   // HP2
        case 2: case 8: o = 2.0 * (y[0] - y[1]); break;                                     // BP2
        case 3: case 11: o = u - 2.0 * y[0] + 2.0 * y[1]; break;                            // notch
        case 4: o = y[1]; break;                                                            // LP2
        case 7: o = u - 4.0 * y[0] + 6.0 * y[1] - 4.0 * y[2] + y[3]; break;                 // HP4
        case 9: o = 4.0 * (y[1] - 2.0 * y[2] + y[3]); break;                                // BP4
        case 10: o = 3.0 * (y[2] - y[3]); break;                                            // BL4 (about unity at its peak)
        default: o = y[3];                                                                  // LP4
    }
    return o;
}
static void ReaktorMulti4_next(ReaktorMulti4* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    const double sr = SAMPLERATE;
    double* s = unit->s;
    for (int i = 0; i < inNumSamples; ++i) {
        const int type = std::clamp((int)at(3, i), 0, 11);   // per sample when audio rate
        out[i] = (float)reaktorMulti4Tick(s, unit->coefs, in[i], at(1, i), at(2, i), type, sr);
    }
}

// Reaktor's Multi 2-Pole at resonance 0, the loop filter of both resonators of the PolyComb ensembles: a Chamberlin
// state-variable low-pass whose f and q come from Reaktor's tables by cutoff / Nyquist (the resonance-0 rows of
// kReaktorSVF4F / kReaktorSVF4Q below; q = 2 - f there, i.e. two equal one-poles: no loss and no delay with the
// cutoff at Nyquist, (2 - 2f) / f samples of delay below). Checked on the ensemble by the pitch of both loops.
static const float kReaktorLP2F[11] = {0.0f, 0.281789988f, 0.503920019f, 0.673889995f, 0.79907f, 0.88669002f, 0.943790018f, 0.977230012f, 0.993629992f, 0.999279975f, 1.0f};
static const float kReaktorLP2Q[11] = {2.0f, 1.71820998f, 1.49608004f, 1.32611001f, 1.20093f, 1.11330998f, 1.05621004f, 1.02277005f, 1.00636995f, 1.00072002f, 1.0f};
static inline void reaktorLP2Coefs(double freq, double sr, double& f, double& q) {
    const double x = clampd(freq * 2.0 / sr, 0.0, 1.0) * 10.0;
    const int ix = std::min(9, (int)x);
    const double fx = std::min(1.0, x - ix);
    f = (1.0 - fx) * kReaktorLP2F[ix] + fx * kReaktorLP2F[ix + 1];
    q = (1.0 - fx) * kReaktorLP2Q[ix] + fx * kReaktorLP2Q[ix + 1];
}

// ReaktorColorComb: one voice of NI's Resonator macro (Reaktor 5 library): per
// sample y = in + fb * d, d = the loop's line read one period of freq back
// (cubic), the line holding LP(y). LP: the macro's "Color" Multi 2-Pole, a
// state-variable low-pass at color Hz with Reaktor's resonance mapping (res
// clipped to 0..1, damping 2 - 2 res; the macro's negative res is 0 there, so
// Q 0.5), as a zero-delay (TPT) SVF. The loop's length is the whole period,
// as in Reaktor (its Single Delay is set one sample short of it, the feedback
// sample supplying the rest); the filter's phase lowers the pitch slightly, as
// there. Output: y (the input plus the ringing).
// active (optional 7th input, after satlevel) at or below 0.5: zeros out, nothing computed, the state kept; the line is
// allocated the first time it is active.
struct ReaktorColorComb : public Unit {
    float* line;
    int mask, writePos;
    double s1, s2;
    double lastFl, cf, cq;   // arSat: the Multi 2-Pole's coefficients for the last cutoff
    double tanFl, tanG;      // the plain loop: tan(pi fl / sr) for the last (clipped) cutoff
    bool tried;
};
static void ReaktorColorComb_next(ReaktorColorComb* unit, int inNumSamples);
static inline bool ReaktorColorComb_active(const ReaktorColorComb* unit) { return !(unit->mNumInputs > 6 && IN0(6) <= 0.5f); }
static void ReaktorColorComb_alloc(ReaktorColorComb* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.26) + 8) len <<= 1;   // down to 4 Hz
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->mask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->tried = true;
}
static void ReaktorColorComb_Ctor(ReaktorColorComb* unit) {
    unit->line = nullptr; unit->mask = 0; unit->tried = false;
    if (ReaktorColorComb_active(unit)) ReaktorColorComb_alloc(unit);
    unit->writePos = 0;
    unit->s1 = unit->s2 = 0.0;
    unit->lastFl = -1.0; unit->cf = 1.0; unit->cq = 1.0;
    unit->tanFl = std::numeric_limits<double>::quiet_NaN(); unit->tanG = 0.0;
    SETCALC(ReaktorColorComb_next);
    OUT0(0) = 0.0f;
}
static void ReaktorColorComb_Dtor(ReaktorColorComb* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}
static void ReaktorColorComb_next(ReaktorColorComb* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    if (!ReaktorColorComb_active(unit)) { for (int i = 0; i < inNumSamples; ++i) out[i] = 0.0f; return; }
    if (!unit->line && !unit->tried) ReaktorColorComb_alloc(unit);
    if (!unit->line) { for (int i = 0; i < inNumSamples; ++i) out[i] = in[i]; return; }
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    float* b = unit->line;
    const int m = unit->mask;
    int w = unit->writePos;
    double s1 = unit->s1, s2 = unit->s2;
    const double sr = SAMPLERATE, maxDelay = (double)(m - 4);
    // optional 6th input (ReaktorColorComb.arSat): the ensemble's loop exactly. L = the level of the saturator it has
    // in this loop, y = in + fb * sat(d); the loop filter is Reaktor's own Multi 2-Pole (tables, see reaktorLP2Coefs)
    // instead of the zero-delay one; the output is d, the delayed signal (the ensemble's wet tap), not y
    const bool sat = unit->mNumInputs > 5 && IN0(5) > 0.f;
    const double satL = sat ? (double)IN0(5) : 1.0;
    for (int i = 0; i < inNumSamples; ++i) {
        const double fc = std::clamp(at(1, i), 1.0, sr * 0.45);
        const double fb = at(2, i);
        const double fl = std::clamp(at(3, i), 10.0, sr * 0.45);
        const double k = 2.0 - 2.0 * std::clamp(at(4, i), 0.0, 1.0);
        const double delay = std::clamp(sr / fc, 2.0, maxDelay);
        const double pos = w - delay;
        const int n0 = (int)std::floor(pos);
        const double t = pos - n0;
        const double y0 = b[(n0 - 1) & m], y1 = b[n0 & m], y2 = b[(n0 + 1) & m], y3 = b[(n0 + 2) & m];
        const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        const double d = ((c3 * t + c2) * t + c1) * t + y1;
        double ds = d;
        if (sat) {   // the ensemble's "Parabol Sat": clip(x, +-2L) * (1 - |x| / (4L))
            const double c = std::clamp(d, -2.0 * satL, 2.0 * satL);
            ds = c * (1.0 - std::fabs(c) / (4.0 * satL));
        }
        double y = in[i] + fb * ds;
        if (!std::isfinite(y)) { y = 0.0; s1 = s2 = 0.0; }
        if (sat) {
            const double flr = at(3, i);
            if (flr != unit->lastFl) { reaktorLP2Coefs(flr, sr, unit->cf, unit->cq); unit->lastFl = flr; }
            const double hp = y - (unit->cq * s1 + s2);      // s1 = band-pass, s2 = low-pass
            s1 += unit->cf * hp;
            s2 += unit->cf * s1 + 1e-12;
            b[w & m] = std::fabs(s2) < 1e-30 ? 0.0f : (float)s2;
            w = (w + 1) & m;
            out[i] = (float)d;
            continue;
        }
        // Cytomic / Simper SVF, low-pass output
        if (fl != unit->tanFl) { unit->tanG = std::tan(M_PI * fl / sr); unit->tanFl = fl; }
        const double g = unit->tanG;
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = y - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        if (std::fabs(s1) < 1e-30) s1 = 0.0;
        if (std::fabs(s2) < 1e-30) s2 = 0.0;
        b[w & m] = std::fabs(v2) < 1e-30 ? 0.0f : (float)v2;
        w = (w + 1) & m;
        out[i] = (float)y;
    }
    unit->writePos = w;
    unit->s1 = s1; unit->s2 = s2;
}

// ReaktorComb2: the "Comb2" resonator of the Reaktor PolyComb ensembles (PolyComb 10, decoded
// from the ensemble): per sample y = in + g * S(L(d)), d the line read one period of freq back
// (4-point cubic), L a 2-pole low-pass at lpfreq Hz with Q 0.5 (Reaktor's Multi 2-Pole at
// resonance 0), S a first-order low shelf of shelfdb dB below shelffreq Hz. No saturator: g is
// the loop gain itself (the ensemble's Feed knob through its table, 0.8 -> 0.9945) and must
// stay below 1 / max|S L|; it is clipped to +-0.9999. Output: y, the loop sum (the input plus
// the ringing), which is what the ensemble takes as the wet signal.
// The ensemble's table "ET LP 2 add ms cor": by the loop filter's cutoff pitch (0..139), the tenths of a millisecond
// the delay is shortened by, to make up for that filter's own delay
static const float kReaktorComb2Cor[140] = {
    20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f,
    20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f,
    20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 20.000f, 19.528f, 18.898f, 18.583f, 18.110f, 17.795f, 17.480f, 17.008f,
    16.693f, 16.378f, 15.748f, 15.276f, 14.961f, 14.488f, 13.858f, 13.543f, 12.913f, 12.598f, 12.283f, 11.654f, 11.024f, 11.024f,
    10.551f, 10.236f, 9.921f, 9.606f, 9.134f, 8.819f, 8.346f, 8.031f, 7.742f, 7.546f, 7.309f, 7.073f, 6.797f, 6.522f,
    6.246f, 5.931f, 5.695f, 5.498f, 5.262f, 5.065f, 4.807f, 4.593f, 4.396f, 4.160f, 3.884f, 3.569f, 3.268f, 3.050f,
    2.787f, 2.673f, 2.548f, 2.422f, 2.297f, 2.109f, 1.935f, 1.736f, 1.603f, 1.437f, 1.371f, 1.271f, 1.105f, 1.038f,
    0.939f, 0.872f, 0.839f, 0.773f, 0.706f, 0.640f, 0.607f, 0.540f, 0.474f, 0.395f, 0.360f, 0.326f, 0.300f, 0.266f,
    0.230f, 0.196f, 0.162f, 0.144f, 0.118f, 0.102f, 0.068f, 0.042f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f};
// active (optional 8th input, after the exact flag) at or below 0.5: zeros out, nothing computed, the state kept; the
// line is allocated the first time it is active.
struct ReaktorComb2 : public Unit {
    float* line;
    int mask, writePos;
    double s1, s2, sh;
    double lastFl, cf, cq, cor;   // exact: the Multi 2-Pole's coefficients and the delay correction (samples) for the last cutoff
    double tanFl, tanG;           // the plain loop: tan(pi fl / sr) for the last (clipped) cutoff
    bool tried;
};
static void ReaktorComb2_next(ReaktorComb2* unit, int inNumSamples);
static inline bool ReaktorComb2_active(const ReaktorComb2* unit) { return !(unit->mNumInputs > 7 && IN0(7) <= 0.5f); }
static void ReaktorComb2_alloc(ReaktorComb2* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.26) + 8) len <<= 1;   // down to 4 Hz
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->mask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->tried = true;
}
static void ReaktorComb2_Ctor(ReaktorComb2* unit) {
    unit->line = nullptr; unit->mask = 0; unit->tried = false;
    if (ReaktorComb2_active(unit)) ReaktorComb2_alloc(unit);
    unit->writePos = 0;
    unit->s1 = unit->s2 = unit->sh = 0.0;
    unit->lastFl = -1.0; unit->cf = 1.0; unit->cq = 1.0; unit->cor = 0.0;
    unit->tanFl = std::numeric_limits<double>::quiet_NaN(); unit->tanG = 0.0;
    SETCALC(ReaktorComb2_next);
    OUT0(0) = 0.0f;
}
static void ReaktorComb2_Dtor(ReaktorComb2* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}
static void ReaktorComb2_next(ReaktorComb2* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    if (!ReaktorComb2_active(unit)) { for (int i = 0; i < inNumSamples; ++i) out[i] = 0.0f; return; }
    if (!unit->line && !unit->tried) ReaktorComb2_alloc(unit);
    if (!unit->line) { for (int i = 0; i < inNumSamples; ++i) out[i] = in[i]; return; }
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    float* b = unit->line;
    const int m = unit->mask;
    int w = unit->writePos;
    double s1 = unit->s1, s2 = unit->s2, sh = unit->sh;
    const double sr = SAMPLERATE, maxDelay = (double)(m - 4);
    // optional 7th input (ReaktorComb2.arExact): the ensemble's loop exactly. The loop filter is Reaktor's own
    // Multi 2-Pole (tables, see reaktorLP2Coefs) instead of the zero-delay one, and the delay carries the ensemble's
    // two corrections: its table by the filter's cutoff pitch, and one sample less the loop gain
    const bool exact = unit->mNumInputs > 6 && IN0(6) > 0.f;
    // (the shelf's frequency and gain not at audio rate: their tan / pow once per block, the same numbers)
    const bool fsK = INRATE(4) != calc_FullRate, shK = INRATE(5) != calc_FullRate;
    const double fsB = std::clamp((double)IN0(4), 1.0, sr * 0.45);
    const double gsB = std::tan(M_PI * fsB / sr), GB = gsB / (1.0 + gsB);
    const double shelfB = std::pow(10.0, (double)IN0(5) / 20.0) - 1.0;
    for (int i = 0; i < inNumSamples; ++i) {
        const double fc = std::clamp(at(1, i), 1.0, sr * 0.45);
        const double g = std::clamp(at(2, i), -0.9999, 0.9999);
        const double fl = std::clamp(at(3, i), 10.0, sr * 0.49);
        const double fs = fsK ? fsB : std::clamp(at(4, i), 1.0, sr * 0.45);
        const double shelf = shK ? shelfB : std::pow(10.0, at(5, i) / 20.0) - 1.0;
        double delay = std::clamp(sr / fc, 2.0, maxDelay);
        if (exact) {
            const double flr = at(3, i);
            if (flr != unit->lastFl) {
                reaktorLP2Coefs(flr, sr, unit->cf, unit->cq);
                const double pch = clampd(69.0 + 12.0 * std::log2(std::max(flr, 1.0) / 440.0), 0.0, 139.0);
                const int ip = std::min(138, (int)pch);
                const double fp = pch - ip;
                unit->cor = 0.0001 * sr * ((1.0 - fp) * kReaktorComb2Cor[ip] + fp * kReaktorComb2Cor[ip + 1]);
                unit->lastFl = flr;
            }
            delay = std::clamp(sr / fc - unit->cor + (1.0 - std::fabs(g)), 2.0, maxDelay);
        }
        const double pos = w - delay;
        const int n0 = (int)std::floor(pos);
        const double t = pos - n0;
        const double y0 = b[(n0 - 1) & m], y1 = b[n0 & m], y2 = b[(n0 + 1) & m], y3 = b[(n0 + 2) & m];
        const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        const double d = ((c3 * t + c2) * t + c1) * t + y1;
        double v2;
        if (exact) {
            const double hp = d - (unit->cq * s1 + s2);      // s1 = band-pass, s2 = low-pass
            s1 += unit->cf * hp;
            s2 += unit->cf * s1 + 1e-12;
            v2 = s2;
        } else {
            // 2-pole low-pass, Q 0.5 (k = 2), zero-delay state-variable form
            if (fl != unit->tanFl) { unit->tanG = std::tan(M_PI * fl / sr); unit->tanFl = fl; }
            const double gg = unit->tanG;
            const double a1 = 1.0 / (1.0 + gg * (gg + 2.0)), a2 = gg * a1, a3 = gg * a2;
            const double v3 = d - s2, v1 = a1 * s1 + a2 * v3;
            v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0 * v1 - s1;
            s2 = 2.0 * v2 - s2;
        }
        // first-order low shelf: v2 + (G - 1) * onepole(v2)
        const double gs = fsK ? gsB : std::tan(M_PI * fs / sr), G = fsK ? GB : gs / (1.0 + gs);
        const double lpv = G * (v2 - sh), lp = sh + lpv;
        sh = lp + lpv;
        double y = in[i] + g * (v2 + shelf * lp);
        if (!std::isfinite(y)) { y = 0.0; s1 = s2 = sh = 0.0; }
        if (std::fabs(s1) < 1e-30) s1 = 0.0;
        if (std::fabs(s2) < 1e-30) s2 = 0.0;
        if (std::fabs(sh) < 1e-30) sh = 0.0;
        b[w & m] = std::fabs(y) < 1e-30 ? 0.0f : (float)y;
        w = (w + 1) & m;
        out[i] = (float)y;
    }
    unit->writePos = w;
    unit->s1 = s1; unit->s2 = s2; unit->sh = sh;
}

// ReaktorSVF4: Reaktor 6's Multi/LP 4-Pole exactly (mono::AudioFilt4Lowpass, decoded from
// the Reaktor 6.5 binary for AnimaBox): two Chamberlin state-variable filters in series,
// the second fed by the first's low-pass, one frequency coefficient f and damping q for
// both. f and q: bilinear lookups (EventFiltPLookup / EventFiltResLookup) in Reaktor's
// 11 x 11 tables, rows = resonance x 10 (0..1), columns = cutoff / Nyquist x 10 (0..1).
//   per sample (each stage): hp = x - q bp - lp; bp += f hp; lp += f bp (+1e-12)
//   outputs (out): 0 HP2 (hp1)  1 BP2 (bp1)  2 LP2 (lp1)  3 BP4 (hp2)  4 BL4 (bp2)  5 LP4 (lp2)
// freq in Hz, res 0..1 (1: self-oscillation), both at any rate.
static const float kReaktorSVF4F[121] = {
    0.0f, 0.281789988f, 0.503920019f, 0.673889995f, 0.79907f, 0.88669002f, 0.943790018f, 0.977230012f, 0.993629992f, 0.999279975f, 1.0f,
    0.0f, 0.267859995f, 0.484070003f, 0.653590023f, 0.781620025f, 0.873629987f, 0.935320019f, 0.972670018f, 0.991819977f, 0.998929977f, 1.0f,
    0.0f, 0.268559992f, 0.487340003f, 0.659720003f, 0.789749979f, 0.882239997f, 0.942789971f, 0.97776997f, 0.994229972f, 0.999419987f, 1.0f,
    0.0f, 0.276490003f, 0.503239989f, 0.68189001f, 0.815310001f, 0.907720029f, 0.964770019f, 0.993589997f, 1.00275004f, 1.00180995f, 1.0f,
    0.0f, 0.286229998f, 0.523490012f, 0.711239993f, 0.850730001f, 0.945029973f, 0.999300003f, 1.02091002f, 1.01969004f, 1.0079f, 1.0f,
    0.0f, 0.29479f, 0.543139994f, 0.74217999f, 0.891030013f, 0.990939974f, 1.04567003f, 1.06171f, 1.04890001f, 1.02122998f, 1.0f,
    0.0f, 0.300960004f, 0.560039997f, 0.772119998f, 0.933990001f, 1.04457998f, 1.10525f, 1.12021995f, 1.09723997f, 1.04905999f, 1.0f,
    0.0f, 0.304769993f, 0.574039996f, 0.800890028f, 0.979929983f, 1.10753f, 1.18204999f, 1.20406997f, 1.17679f, 1.10642004f, 1.0f,
    0.0f, 0.307040006f, 0.586510003f, 0.830359995f, 1.03154004f, 1.18417001f, 1.28356004f, 1.32608998f, 1.30850995f, 1.22458005f, 1.0f,
    0.0f, 0.30915001f, 0.600000024f, 0.86423999f, 1.09407997f, 1.28234005f, 1.42234004f, 1.50739002f, 1.52901006f, 1.46875f, 1.0f,
    0.0f, 0.312869996f, 0.618030011f, 0.907980024f, 1.17557001f, 1.41420996f, 1.61802995f, 1.78200996f, 1.90210998f, 1.97537994f, 1.0f};
static const float kReaktorSVF4Q[121] = {
    2.0f, 1.71820998f, 1.49608004f, 1.32611001f, 1.20093f, 1.11330998f, 1.05621004f, 1.02277005f, 1.00636995f, 1.00072002f, 1.0f,
    1.91498005f, 1.67580998f, 1.48092997f, 1.32642996f, 1.20818996f, 1.12193f, 1.06314003f, 1.02696002f, 1.00813997f, 1.00107002f, 1.0f,
    1.70714998f, 1.53100002f, 1.38353002f, 1.26343f, 1.16909003f, 1.09870005f, 1.05008996f, 1.02032995f, 1.00549996f, 1.00057006f, 1.0f,
    1.45825005f, 1.34133005f, 1.24240994f, 1.16103005f, 1.09683001f, 1.04942f, 1.01810002f, 1.00139999f, 0.996420025f, 0.998160004f, 1.0f,
    1.21543002f, 1.14522004f, 1.08659995f, 1.03954005f, 1.00411999f, 0.980599999f, 0.969070017f, 0.96904999f, 0.978420019f, 0.99198997f, 1.0f,
    0.992269992f, 0.955910027f, 0.927799999f, 0.907980024f, 0.896799981f, 0.894789993f, 0.902570009f, 0.920440018f, 0.94730997f, 0.978500008f, 1.0f,
    0.785870015f, 0.772989988f, 0.766480028f, 0.766690016f, 0.774129986f, 0.789640009f, 0.814320027f, 0.849380016f, 0.895420014f, 0.950309991f, 1.0f,
    0.589280009f, 0.591009974f, 0.598140001f, 0.61115998f, 0.630869985f, 0.658439994f, 0.695580005f, 0.74466002f, 0.808870017f, 0.892040014f, 1.0f,
    0.39526999f, 0.403890014f, 0.416920006f, 0.435030013f, 0.45923999f, 0.491050005f, 0.53275001f, 0.588f, 0.663100004f, 0.771380007f, 1.0f,
    0.199200004f, 0.207200006f, 0.218030006f, 0.232309997f, 0.250939995f, 0.275330007f, 0.307729989f, 0.35205999f, 0.416110009f, 0.520630002f, 1.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
struct ReaktorSVF4 : public Unit {
    double hp1, bp1, lp1, hp2, bp2, lp2;
    float lastFreq, lastRes, f, q;
};
static void ReaktorSVF4_next(ReaktorSVF4* unit, int inNumSamples);
static void ReaktorSVF4_coefs(ReaktorSVF4* unit, float freq, float res) {
    const float x = std::clamp(freq * 2.0f / (float)SAMPLERATE, 0.0f, 1.0f) * 10.0f;
    const float r = std::clamp(res, 0.0f, 1.0f) * 10.0f;
    int ix = std::min(9, (int)x), ir = std::min(9, (int)r);
    const float fx = std::min(1.0f, x - ix), fr = std::min(1.0f, r - ir);
    auto bil = [&](const float* t) {
        const int k = ir * 11 + ix;
        return (1 - fr) * ((1 - fx) * t[k] + fx * t[k + 1]) + fr * ((1 - fx) * t[k + 11] + fx * t[k + 12]);
    };
    unit->f = bil(kReaktorSVF4F); unit->q = bil(kReaktorSVF4Q);
    unit->lastFreq = freq; unit->lastRes = res;
}
static void ReaktorSVF4_Ctor(ReaktorSVF4* unit) {
    unit->hp1 = unit->bp1 = unit->lp1 = unit->hp2 = unit->bp2 = unit->lp2 = 0.0;
    ReaktorSVF4_coefs(unit, IN0(1), IN0(2));
    SETCALC(ReaktorSVF4_next);
    OUT0(0) = 0.0f;
}
static void ReaktorSVF4_next(ReaktorSVF4* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    // out / pos below -0.5: idle (zeros out, the filter not run, its state kept): a voice chain whose filter is
    // another UGen pays nothing here
    if (IN0(3) < -0.5f) {
        for (int i = 0; i < inNumSamples; ++i) out[i] = 0.0f;
        return;
    }
    const bool fAudio = INRATE(1) == calc_FullRate, rAudio = INRATE(2) == calc_FullRate;
    const int sel = std::clamp((int)IN0(3), 0, 5);
    // optional 5th input (ReaktorSVF4.arMix): out is a position 0..5 along the six outputs, linear between
    // neighbours (the ensemble's Selector / Scanner after the filter); a whole number is that output exactly
    const double selFrac = (unit->mNumInputs > 4 && IN0(4) > 0.f) ? std::clamp((double)IN0(3), 0.0, 5.0) - sel : 0.0;
    double hp1 = unit->hp1, bp1 = unit->bp1, lp1 = unit->lp1, hp2 = unit->hp2, bp2 = unit->bp2, lp2 = unit->lp2;
    for (int i = 0; i < inNumSamples; ++i) {
        const float freq = fAudio ? IN(1)[i] : IN0(1), res = rAudio ? IN(2)[i] : IN0(2);
        if (freq != unit->lastFreq || res != unit->lastRes) ReaktorSVF4_coefs(unit, freq, res);
        const double f = unit->f, q = unit->q;
        hp1 = in[i] - (q * bp1 + lp1); bp1 += f * hp1; lp1 += f * bp1 + 1e-12;
        hp2 = lp1 - (q * bp2 + lp2);   bp2 += f * hp2; lp2 += f * bp2 + 1e-12;
        double o;
        switch (sel) {
            case 0: o = hp1; break;
            case 1: o = bp1; break;
            case 2: o = lp1; break;
            case 3: o = hp2; break;
            case 4: o = bp2; break;
            default: o = lp2;
        }
        if (selFrac > 0.0) {
            double o2;
            switch (sel + 1) {
                case 1: o2 = bp1; break;
                case 2: o2 = lp1; break;
                case 3: o2 = hp2; break;
                case 4: o2 = bp2; break;
                default: o2 = lp2;
            }
            o += selFrac * (o2 - o);
        }
        out[i] = (float)o;
    }
    // a blown-up state (a resonance at 1 driven hard) starts again from silence
    if (!std::isfinite(lp2) || !std::isfinite(lp1) || std::fabs(lp2) > 1e6) hp1 = bp1 = lp1 = hp2 = bp2 = lp2 = 0.0;
    unit->hp1 = hp1; unit->bp1 = bp1; unit->lp1 = lp1; unit->hp2 = hp2; unit->bp2 = bp2; unit->lp2 = lp2;
}


// ════════════════════════════════════════════════════════════════════════════
// PolyCombOsc: the "Osc" macro of the Reaktor PolyComb 10 ensemble, one voice: its eight sources
// and the "x^y" shaper (decoded from the ensemble, each source checked against renders of it).
//   PolyCombOsc.ar(freq, wave, pw, exponent, fmfreq, fmdepth, regular)
//   wave 0 Saw       rising ramp -1..1, two-sample polynomial correction at the jump; no FM
//        1 SawFM     the same ramp with FM
//        2 Pulse     saw(ph) - saw(ph + (1 + pw) / 2): 1 - pw for (1 + pw) / 2 of the period, -(1 + pw) for the rest
//        3 Triangle  +-1          4 Sine  +-1        (1 .. 4 with FM)
//        5 Noise     the ensemble's generator, state * 1103515245 + 12345 from seed 1: every voice the same signal
//        6 Geiger    single-sample impulses of height 1; interval = T * (regular + (1 - regular) * E),
//                    E exponential with mean 1, T the period in whole samples
//        7 Impulse   one pulse per period (area 8.2 at 44.1 kHz, over two samples by its place between them),
//                    on a baseline that removes its mean
//        8 2 Saws    (PolyComb 1.7) saw(ph) + saw(ph + (1 + pw) / 2): two ramps of amplitude 1; no FM
//   PolycombBox's oscillators (polyCombParts.scd PCOscSSaw / PCOscWhite / PCOscDust, SC's own arithmetic):
//        9 SuperSaw  seven LFSaws (SC's: phase += 2 f_k / SR, wrapped to -1..1, out = the phase before the step),
//                    f_k = f + f k poly11(regular) (PCOscSSaw's detune polynomial and k list, float as its graph),
//                    f with the FM; start phases U(0, 2) from the server's RGen the first time wave 9 is computed;
//                    sum / 7, then SC's HPF at the unmodulated freq (input 0). regular 0..1: the detune (PB's SS Detune)
//        10 White    SC's WhiteNoise (frand2 from the server's RGen); no FM
//        11 Dust     SC's Dust2 at freq * 2^(10 pw) Hz (octaves clipped -10..0, density 0.001..10000) into
//                    Decay2(0.0002, 0.004) * 3 (PB's Dust); no FM
//   Waves 9..11 draw nothing from the RGen until they play (a synth on waves 0..8 draws exactly as before).
//   FM: a sine of fmfreq Hz times fmdepth Hz is added to the frequency (linear, through zero; the
//       phase may run backwards), free-running.
//   exponent y: out = sign(x) * |x|^y (1 = the source as it is, 0 = its sign).
//   freq, fmfreq, fmdepth at control rate are ramped over the block. Phases start at 0 (free-running after that).
//   PolyCombOsc.arMix(in, mix, active, freq ...): inputs 7 active, 8 in, 9 mix: out = in x (1 - mix) + the oscillator x mix
//       (mix ramped over the block); while active is 0 or below, out = in and the oscillator computes and draws nothing
//       (polycombBetaBox's Source 2: it costs nothing while off, and the first source passes as it is).
// ════════════════════════════════════════════════════════════════════════════

// SC's plugins are built without floating-point contraction (no fused multiply-adds): the ports below say so in each
// function (SC_EXACT_FP), so they compute what scsynth's own UGens compute, bit for bit; the code above keeps the
// compiler's default
#define SC_EXACT_FP _Pragma("clang fp contract(off)")

// ── SC's own filters, ported line for line (server/plugins/FilterUGens.cpp, PanUGens.cpp), for PolyCombOsc's
// SuperSaw and PolyCombBoxFilter. Each is one SC unit's state; ctor() is its Ctor (which runs one sample: the
// state is primed with the first input sample, as SC does), next() its _next for a whole block (SC's filters
// always run mFilterLoops x 3 + mFilterRemain samples: the block length). Coefficients interpolate over the block
// exactly as there. ──
struct ScHPF {
    float m_freq;
    double m_y1, m_y2, m_a0, m_b1, m_b2;
    // HPF_Ctor + HPF_next_1: returns the one output sample
    float ctor(const Unit* unit, float inS, float freqF) {
        SC_EXACT_FP
        double in = inS, freq = freqF;
        double y1 = 0., y2 = 0.;
        double pfreq = freq * unit->mRate->mRadiansPerSample * 0.5f;
        double C = tan(pfreq);
        double C2 = C * C;
        double sqrt2C = C * sqrt2_f;
        double a0 = 1. / (1. + sqrt2C + C2);
        double b1 = 2. * (1. - C2) * a0;
        double b2 = -(1. - sqrt2C + C2) * a0;
        double y0 = in + b1 * y1 + b2 * y2;
        float out = a0 * (y0 - 2. * y1 + y2);
        y2 = y1;
        y1 = y0;
        m_freq = freq; m_a0 = a0; m_b1 = b1; m_b2 = b2;
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
        return out;
    }
    void next(const Unit* unit, const float* in, float* out, float freq) {
        SC_EXACT_FP
        const Rate* rate = unit->mRate;
        double y1 = m_y1, y2 = m_y2, a0 = m_a0, b1 = m_b1, b2 = m_b2;
        int i = 0;
        if (freq != m_freq) {
            double pfreq = freq * rate->mRadiansPerSample * 0.5;
            double C = tan(pfreq);
            double C2 = C * C;
            double sqrt2C = C * sqrt2_f;
            double next_a0 = 1. / (1. + sqrt2C + C2);
            double next_b1 = 2. * (1. - C2) * next_a0;
            double next_b2 = -(1. - sqrt2C + C2) * next_a0;
            double a0_slope = (next_a0 - a0) * rate->mFilterSlope;
            double b1_slope = (next_b1 - b1) * rate->mFilterSlope;
            double b2_slope = (next_b2 - b2) * rate->mFilterSlope;
            for (int n = rate->mFilterLoops; n--;) {
                double in0 = in[i], in1 = in[i + 1], in2 = in[i + 2];
                double y0 = in0 + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - 2. * y1 + y2);
                y2 = in1 + b1 * y0 + b2 * y1; out[i + 1] = a0 * (y2 - 2. * y0 + y1);
                y1 = in2 + b1 * y2 + b2 * y0; out[i + 2] = a0 * (y1 - 2. * y2 + y0);
                i += 3;
                a0 += a0_slope; b1 += b1_slope; b2 += b2_slope;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                double y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - 2. * y1 + y2);
                y2 = y1; y1 = y0;
            }
            m_freq = freq; m_a0 = next_a0; m_b1 = next_b1; m_b2 = next_b2;
        } else {
            for (int n = rate->mFilterLoops; n--;) {
                double in0 = in[i], in1 = in[i + 1], in2 = in[i + 2];
                double y0 = in0 + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - 2. * y1 + y2);
                y2 = in1 + b1 * y0 + b2 * y1; out[i + 1] = a0 * (y2 - 2. * y0 + y1);
                y1 = in2 + b1 * y2 + b2 * y0; out[i + 2] = a0 * (y1 - 2. * y2 + y0);
                i += 3;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                double y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - 2. * y1 + y2);
                y2 = y1; y1 = y0;
            }
        }
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
    }
};

struct PolyCombOsc : public Unit {
    double ph, mph, carry, count;
    float prevFreq, prevFmFreq, prevDepth;
    uint32 noise;
    // waves 9..11: made the first time the wave is computed (nothing drawn before)
    bool ssOn, dustOn;
    double ssPh[7];         // the LFSaws' phases (-1..1)
    float ssX, ssP, ssPrevP;   // the detune, its polynomial, the polynomial of the block before
    ScHPF ssHpf;
    float dDensity, dThresh, dScale;   // Dust2
    double dY1a, dY1b, dB1a, dB1b;     // Decay2
    float prevMix;                     // arMix: the mix of the block before
};
static void PolyCombOsc_next(PolyCombOsc* unit, int inNumSamples);
static void PolyCombOsc_Ctor(PolyCombOsc* unit) {
    // every voice starts at phase 0, as the ensemble's oscillators do when it loads: voices that have always had
    // the same pitch stay in step and add up, the others drift apart on their own
    unit->ph = 0.0;
    unit->mph = 0.0;
    unit->carry = 0.0;
    unit->count = 0.0;
    unit->prevFreq = IN0(0); unit->prevFmFreq = IN0(4); unit->prevDepth = IN0(5);
    unit->noise = 1;
    unit->ssOn = unit->dustOn = false;   // waves 9..11: nothing drawn here
    unit->prevMix = unit->mNumInputs > 9 ? IN0(9) : 0.0f;
    SETCALC(PolyCombOsc_next);
    OUT0(0) = 0.0f;
}
// the ramp 2 ph - 1 with the two-sample correction of its jump, for a phase moving by inc per sample (either way)
static inline double PolyCombOsc_saw(double ph, double inc) {
    double v = 2.0 * ph - 1.0;
    const double a = std::fabs(inc);
    if (a < 1e-9) return v;
    if (inc > 0.0) {
        if (ph < a) { const double t = ph / a; v -= 2.0 * t - t * t - 1.0; }
        else if (ph > 1.0 - a) { const double t = (ph - 1.0) / a; v -= t * t + 2.0 * t + 1.0; }
    } else {
        const double q = 1.0 - ph;
        if (q < a) { const double t = q / a; v += 2.0 * t - t * t - 1.0; }
        else if (q > 1.0 - a) { const double t = (q - 1.0) / a; v += t * t + 2.0 * t + 1.0; }
    }
    return v;
}
static void PolyCombOsc_nextBox(PolyCombOsc* unit, int inNumSamples, int wave, float* out);
// the oscillator into `out`
static void PolyCombOsc_run(PolyCombOsc* unit, int inNumSamples, float* out) {
    const double sr = SAMPLERATE, isr = 1.0 / sr;
    int wave = std::clamp((int)(IN0(1) + 0.5f), 0, 11);
    if (wave >= 9) { PolyCombOsc_nextBox(unit, inNumSamples, wave, out); return; }
    const bool twoSaws = wave == 8;      // PolyComb 1.7's "2 Saws": the Pulse's two ramps added, no FM
    if (twoSaws) wave = 0;
    const double pw = clampd(IN0(2), -1.0, 1.0);
    const double y = std::max(0.0, (double)IN0(3));
    const bool shaped = std::fabs(y - 1.0) > 1e-6;
    const double regular = clampd(IN0(6), 0.0, 1.0);
    const bool fAudio = INRATE(0) == calc_FullRate, dAudio = INRATE(5) == calc_FullRate;
    const double f1 = IN0(0), m1 = IN0(4), d1 = IN0(5);
    double f = fAudio ? f1 : unit->prevFreq, mf = unit->prevFmFreq, dep = dAudio ? d1 : unit->prevDepth;
    const double fs = fAudio ? 0.0 : (f1 - f) / inNumSamples, ms = (m1 - mf) / inNumSamples, ds = dAudio ? 0.0 : (d1 - dep) / inNumSamples;
    double ph = unit->ph, mph = unit->mph, carry = unit->carry, count = unit->count;
    uint32 noise = unit->noise;
    RGen& rgen = *unit->mParent->mRGen;
    const double area = 8.2 * sr / 44100.0;
    for (int i = 0; i < inNumSamples; ++i) {
        if (fAudio) f = IN(0)[i];
        if (dAudio) dep = IN(5)[i];
        double x = 0.0;
        if (wave <= 4) {
            double inc = f * isr;
            if (wave >= 1) {
                // (no FM depth: the same f, without the sine)
                inc = (dep == 0.0 ? f : f + dep * std::sin(2.0 * M_PI * mph)) * isr;
                mph += mf * isr;
                mph -= std::floor(mph);
            }
            inc = clampd(inc, -0.5, 0.5);
            switch (wave) {
                case 0: case 1:
                    x = PolyCombOsc_saw(ph, inc);
                    if (twoSaws) {
                        double p2 = ph + 0.5 * (1.0 + pw);
                        p2 -= std::floor(p2);
                        x += PolyCombOsc_saw(p2, inc);
                    }
                    break;
                case 2: {
                    double p2 = ph + 0.5 * (1.0 + pw);
                    p2 -= std::floor(p2);
                    x = PolyCombOsc_saw(ph, inc) - PolyCombOsc_saw(p2, inc);
                } break;
                case 3: x = ph < 0.25 ? 4.0 * ph : (ph < 0.75 ? 2.0 - 4.0 * ph : 4.0 * ph - 4.0); break;
                default: x = std::sin(2.0 * M_PI * ph);
            }
            ph += inc;
            if (ph >= 1.0) ph -= 1.0; else if (ph < 0.0) ph += 1.0;
        } else if (wave == 5) {
            noise = noise * 1103515245u + 12345u;
            x = (double)(int32)noise * 4.6567e-10;
        } else if (wave == 6) {
            count -= 1.0;
            if (count <= 0.0) {
                x = 1.0;
                const double T = std::max(1.0, std::floor(sr / std::max(f, 1.0) + 0.5));
                const double e = -std::log(std::max(1e-9, 1.0 - (double)rgen.frand()));
                count += std::max(1.0, T * (regular + (1.0 - regular) * e));
            }
        } else {
            const double inc = clampd(f * isr, 0.0, 0.5);
            x = carry - area * inc;
            carry = 0.0;
            ph += inc;
            if (ph >= 1.0) {
                ph -= 1.0;
                const double d = inc > 0.0 ? ph / inc : 0.0;   // the pulse fell d samples before the next sample
                carry = area * (1.0 - d);
                x += area * d;
            }
        }
        if (shaped) {
            const double a = std::fabs(x);
            // (the Geiger's silence between its clicks is exactly 0: Reaktor's x^y gives 0^0 = 1 there, so at
            // exponent 0 the shaped Geiger is the constant 1: measured on PolyComb 1.7)
            x = a > 0.0 ? std::copysign(y > 0.0 ? std::pow(a, y) : 1.0, x) : (wave == 6 && y <= 0.0 ? 1.0 : 0.0);
        }
        out[i] = (float)x;
        f += fs; mf += ms; dep += ds;
    }
    unit->ph = ph; unit->mph = mph; unit->carry = carry; unit->count = count; unit->noise = noise;
    unit->prevFreq = (float)f1; unit->prevFmFreq = (float)m1; unit->prevDepth = (float)d1;
}

// SC's MulAdd (in * mul + add in float, unfused: checked against scsynth's control-rate values)
static inline float scMulAdd(float a, float b, float c) {
    SC_EXACT_FP
    return a * b + c;
}
// PCOscSSaw's detune polynomial, as its SynthDef computes it: UGen by UGen in float (dumped graph: pow, *, -,
// MulAdd, +), so the seven frequencies are SC's to the last bit. SC's pow BinaryOpUGen calls libm's powf; the compiler
// would turn powf(x, 2) into x * x (which rounds differently), hence the opaque pointer
static float (*volatile scPowf)(float, float) = ::powf;
static float PolyCombOsc_ssPoly(float x) {
    SC_EXACT_FP
    auto P = [x](float e) { return scPowf(x, e); };
    const float t8 = (float)10028.7312891634 * P(11.f) - (float)50818.8652045924 * P(10.f);
    const float t13 = scMulAdd(P(9.f), (float)111363.4808729368, t8) - (float)138150.6761080548 * P(8.f);
    const float t18 = scMulAdd(P(7.f), (float)106649.6679158292, t13) - (float)53046.9642751875 * P(6.f);
    const float t23 = scMulAdd(P(5.f), (float)17019.9518580080, t18) - (float)3425.0836591318 * P(4.f);
    const float t28 = scMulAdd(P(3.f), (float)404.2703938388, t23) - (float)24.1878824391 * P(2.f);
    return scMulAdd(x, (float)0.6717417634, t28) + (float)0.0030115596;
}
static const float kPolyCombSSawK[7] = {0.0f, (float)-0.11002313, (float)-0.06288439, (float)-0.01952356,
                                        (float)0.01991221, (float)0.06216538, (float)0.10745242};
// the seven LFSaws summed as the SynthDef's two Sum4 (inputs [k3, k0, k1, k2] then [k6, that, k4, k5]; nova-simd's
// Sum4 adds (in0 + in1) + (in2 + in3)), / 7
static inline float PolyCombOsc_ssSum(const float* s) {
    SC_EXACT_FP
    const float a = (s[3] + s[0]) + (s[1] + s[2]);
    const float b = (s[6] + a) + (s[4] + s[5]);
    return b * (float)(1.0 / 7.0);
}
// waves 9 SuperSaw, 10 White, 11 Dust (PolycombBox's oscillators)
static void PolyCombOsc_nextBox(PolyCombOsc* unit, int inNumSamples, int wave, float* out) {
    SC_EXACT_FP
    const double isr = 1.0 / SAMPLERATE;
    const double y = std::max(0.0, (double)IN0(3));
    const bool shaped = std::fabs(y - 1.0) > 1e-6;
    const bool fAudio = INRATE(0) == calc_FullRate, dAudio = INRATE(5) == calc_FullRate;
    const double f1 = IN0(0), m1 = IN0(4), d1 = IN0(5);
    // PB's oscillators take the note's frequency clipped to 20..20000 (the SuperSaw's high-pass, the Dust's rate)
    const float carrier = std::clamp((float)IN0(0), 20.0f, 20000.0f);
    RGen& rgen = *unit->mParent->mRGen;
    if (wave == 9) {
        if (!unit->ssOn) {
            // LFSaw.ar(f_k, Rand(0, 2)): Rand's frand() * range + lo; the HPF primed as its Ctor is (the sum's first
            // sample, which is the start phases)
#ifdef OCEANODE_TEST_SSAW_PHASES
            static const float test[7] = {0.3f, 1.7f, 0.05f, 1.2f, 0.9f, 1.55f, 0.6f};
            for (int k = 0; k < 7; ++k) unit->ssPh[k] = test[k];
#else
            for (int k = 0; k < 7; ++k) unit->ssPh[k] = rgen.frand() * 2.0f + 0.0f;
#endif
            float s[7];
            for (int k = 0; k < 7; ++k) s[k] = (float)unit->ssPh[k];
            unit->ssHpf.ctor(unit, PolyCombOsc_ssSum(s), carrier);
            unit->ssX = (float)clampd(IN0(6), 0.0, 1.0);
            unit->ssP = unit->ssPrevP = PolyCombOsc_ssPoly(unit->ssX);
            // the installed scsynth's (3.13) LFSaw_Ctor runs LFSaw_next_k on one sample and keeps the phase it reaches
            // (later SC versions restore it): the first block starts one step on
            const float f0 = (float)((fAudio ? IN(0)[0] : unit->prevFreq) + (dAudio ? IN(5)[0] : unit->prevDepth) * std::sin(2.0 * M_PI * unit->mph));
            const float d0 = f0 * unit->ssP, fm0 = 2.0 * unit->mRate->mSampleDur;
            for (int k = 0; k < 7; ++k) {
                const float inc = (k == 0 ? f0 : scMulAdd(d0, kPolyCombSSawK[k], f0)) * fm0;
                double& p = unit->ssPh[k];
                p += inc;
                if (inc >= 0.f) { if (p >= 1.f) p -= 2.f; } else if (p <= -1.f) p += 2.f;
            }
            unit->ssOn = true;
        }
        // the detune's polynomial at control rate; d = f * P is an audio x control-rate BinaryOpUGen in PB, so a new P
        // ramps over the block as there (mul_ak_nova: lane j from P + j slopes, 4 slopes a step; mul_ak otherwise)
        const float x = (float)clampd(IN0(6), 0.0, 1.0);
        if (x != unit->ssX) { unit->ssP = PolyCombOsc_ssPoly(x); unit->ssX = x; }
        float Pl[4];
        float P4 = 0.f, Ps = 0.f;
        const bool ramp = unit->ssP != unit->ssPrevP, nova = (inNumSamples & 3) == 0;
        if (ramp) {
            Ps = (unit->ssP - unit->ssPrevP) * unit->mRate->mSlopeFactor;   // CALCSLOPE (float difference, double factor)
            float p = unit->ssPrevP;
            for (int j = 0; j < 4; ++j) { Pl[j] = p; p = p + Ps; }
            P4 = Ps + Ps + Ps + Ps;
        } else {
            for (int j = 0; j < 4; ++j) Pl[j] = unit->ssP;
        }
        float Pserial = unit->ssPrevP;
        const float freqmul = 2.0 * unit->mRate->mSampleDur;   // LFSaw's mFreqMul
        double f = fAudio ? f1 : unit->prevFreq, mf = unit->prevFmFreq, dep = dAudio ? d1 : unit->prevDepth;
        const double fs = fAudio ? 0.0 : (f1 - f) / inNumSamples, ms = (m1 - mf) / inNumSamples, ds = dAudio ? 0.0 : (d1 - dep) / inNumSamples;
        double mph = unit->mph;
        double ph[7];
        for (int k = 0; k < 7; ++k) ph[k] = unit->ssPh[k];
        for (int i = 0; i < inNumSamples; ++i) {
            if (fAudio) f = IN(0)[i];
            if (dAudio) dep = IN(5)[i];
            // f: the carrier with the FM (PB: f = fr + fm), the detune spread from it (d = f * poly)
            const float ff = (float)(dep == 0.0 ? f : f + dep * std::sin(2.0 * M_PI * mph));   // (no depth: f, without the sine)
            mph += mf * isr;
            mph -= std::floor(mph);
            float P;
            if (!ramp) P = Pl[0];
            else if (nova) { P = Pl[i & 3]; Pl[i & 3] += P4; }
            else { P = Pserial; Pserial += Ps; }
            const float d = ff * P;
            float s[7];
            for (int k = 0; k < 7; ++k) {
                s[k] = (float)ph[k];                                       // LFSaw_next_a: out = the phase before
                const float fk = k == 0 ? ff : scMulAdd(d, kPolyCombSSawK[k], ff);
                ph[k] += fk * freqmul;
                if (ph[k] >= 1.f) ph[k] -= 2.f; else if (ph[k] <= -1.f) ph[k] += 2.f;
            }
            out[i] = PolyCombOsc_ssSum(s);
            f += fs; mf += ms; dep += ds;
        }
        for (int k = 0; k < 7; ++k) unit->ssPh[k] = ph[k];
        unit->ssPrevP = (ramp && !nova) ? Pserial : unit->ssP;
        unit->mph = mph;
        unit->ssHpf.next(unit, out, out, carrier);
    } else if (wave == 10) {
        for (int i = 0; i < inNumSamples; ++i) out[i] = rgen.frand2();   // WhiteNoise_next
    } else {
        if (!unit->dustOn) {
            unit->dDensity = unit->dThresh = unit->dScale = 0.f;           // Dust2_Ctor
            unit->dY1a = unit->dY1b = 0.;                                  // Decay2_Ctor(0.0002, 0.004)
            unit->dB1a = exp(log001 / (0.004f * SAMPLERATE));
            unit->dB1b = exp(log001 / (0.0002f * SAMPLERATE));
            unit->dustOn = true;
        }
        const float oct = std::clamp(10.0f * (float)clampd(IN0(2), -1.0, 1.0), -10.0f, 0.0f);
        const float density = std::clamp(carrier * (float)std::pow(2.0f, oct), 0.001f, 10000.0f);
        if (density != unit->dDensity) {                                   // Dust2_next
            unit->dThresh = density * unit->mRate->mSampleDur;
            unit->dScale = unit->dThresh > 0.f ? 2.f / unit->dThresh : 0.f;
            unit->dDensity = density;
        }
        const float thresh = unit->dThresh, scale = unit->dScale;
        double y1a = unit->dY1a, y1b = unit->dY1b;
        const double b1a = unit->dB1a, b1b = unit->dB1b;
        for (int i = 0; i < inNumSamples; ++i) {
            const float z = rgen.frand();
            const double y0 = z < thresh ? z * scale - 1.f : 0.f;
            y1a = y0 + b1a * y1a;                                          // Decay2_next
            y1b = y0 + b1b * y1b;
            out[i] = (float)(y1a - y1b) * 3.0f;
        }
        unit->dY1a = y1a; unit->dY1b = y1b;
    }
    if (shaped) {
        for (int i = 0; i < inNumSamples; ++i) {
            const double x = out[i], a = std::fabs(x);
            out[i] = (float)(a > 0.0 ? std::copysign(y > 0.0 ? std::pow(a, y) : 1.0, x) : 0.0);
        }
    }
    unit->prevFreq = (float)f1; unit->prevFmFreq = (float)m1; unit->prevDepth = (float)d1;
}

// *ar (7 inputs): the oscillator, as it always was. *arMix (10): in x (1 - mix) + the oscillator x mix; inactive: in
// as it is, nothing computed or drawn (the frequency inputs followed, so it starts from where they are)
static void PolyCombOsc_next(PolyCombOsc* unit, int inNumSamples) {
    float* out = OUT(0);
    if (unit->mNumInputs <= 9) { PolyCombOsc_run(unit, inNumSamples, out); return; }
    const float* in = IN(8);
    const float m1 = IN0(9);
    if (IN0(7) <= 0.f) {
        if (in != out) std::copy(in, in + inNumSamples, out);
        unit->prevFreq = IN0(0); unit->prevFmFreq = IN0(4); unit->prevDepth = IN0(5);
        unit->prevMix = m1;
        return;
    }
    // (the output may share the input's buffer: the oscillator goes to its own)
    float* osc = (float*)alloca(inNumSamples * sizeof(float));
    PolyCombOsc_run(unit, inNumSamples, osc);
    float m = unit->prevMix;
    const float ms = (m1 - m) / inNumSamples;
    for (int i = 0; i < inNumSamples; ++i) { out[i] = in[i] * (1.0f - m) + osc[i] * m; m += ms; }
    unit->prevMix = m1;
}


// ════════════════════════════════════════════════════════════════════════════
// PolyCombBoxFilter.ar(in, freq, res, type): PolycombBox's filters (polyCombParts.scd's PCFilter, polyCombOptions.scd's
// PCFilterSlopes, polyCombExtras.scd's PCFilterR) in one UGen that computes only the selected type, with SC's own
// UGens' code (FilterUGens.cpp LPF / HPF / BPF / BRF / BLowPass / BHiPass / SOS / OnePole, PanUGens.cpp XFade2; the
// pseudo-UGens BLowPass4 / BHiPass4 of BEQSuite.sc as their SynthDef graph computes them: coefficients UGen by UGen in
// float at control rate, two SOS in series). freq Hz, res 0..1, type (control rate, rounded):
//   < -0.5  the input as it is (nothing computed)
//   0 LP    XFade2(LPF(f), BLowPass4(f, q), res * 2 - 1), q = res.linlin(0, 1, 1.41421356, 0.02)  (PCFilter)
//   1 HP    XFade2(HPF(f), BHiPass4(f, q), res * 2 - 1)
//   2 BP    BPF(f, rq)    3 notch  BRF(f, rq), rq = res.linlin(0, 1, 1, 0.02)
//   4..11   PCFilterSlopes (f clipped to 20 .. min(0.45 SR, 20000), rq2 = (1 - res).clip(0.02, 1)): 4 BLowPass,
//           5 BLowPass4, 6 BHiPass, 7 BHiPass4, 8 BPF, 9 BPF(BPF), 10 four one-poles (x - OnePole(x), 3 more OnePoles,
//           pole exp(-2 pi f / SR)), 11 BRF(BRF)
//   12..23  ReaktorMulti4's types 0..11 (its kernel; Sanitize'd as PCFilterR)
// Every type keeps its own state (switching type is allowed and may click); a type's filters are made (SC's Ctor:
// coefficients set, the state primed with the input's first sample) the first time the type plays.
// ════════════════════════════════════════════════════════════════════════════
struct ScLPF {
    float m_freq;
    double m_y1, m_y2, m_a0, m_b1, m_b2;
    float ctor(const Unit* unit, float in, float freq) {   // LPF_Ctor + LPF_next_1
        SC_EXACT_FP
        double y1 = 0., y2 = 0.;
        double pfreq = freq * unit->mRate->mRadiansPerSample * 0.5;
        double C = 1.f / tan(pfreq);
        double C2 = C * C;
        double sqrt2C = C * sqrt2_f;
        double a0 = 1.f / (1.f + sqrt2C + C2);
        double b1 = -2.f * (1.f - C2) * a0;
        double b2 = -(1.f - sqrt2C + C2) * a0;
        double y0 = in + b1 * y1 + b2 * y2;
        float out = a0 * (y0 + 2. * y1 + y2);
        y2 = y1; y1 = y0;
        m_freq = freq; m_a0 = a0; m_b1 = b1; m_b2 = b2;
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
        return out;
    }
    void next(const Unit* unit, const float* in, float* out, float freq) {
        SC_EXACT_FP
        const Rate* rate = unit->mRate;
        double y0, y1 = m_y1, y2 = m_y2, a0 = m_a0, b1 = m_b1, b2 = m_b2;
        int i = 0;
        if (freq != m_freq) {
            double pfreq = freq * rate->mRadiansPerSample * 0.5;
            double C = 1.f / tan(pfreq);
            double C2 = C * C;
            double sqrt2C = C * sqrt2_f;
            double next_a0 = 1.f / (1.f + sqrt2C + C2);
            double next_b1 = -2.f * (1.f - C2) * next_a0;
            double next_b2 = -(1.f - sqrt2C + C2) * next_a0;
            double a0_slope = (next_a0 - a0) * rate->mFilterSlope;
            double b1_slope = (next_b1 - b1) * rate->mFilterSlope;
            double b2_slope = (next_b2 - b2) * rate->mFilterSlope;
            for (int n = rate->mFilterLoops; n--;) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 + 2. * y1 + y2);
                y2 = in[i + 1] + b1 * y0 + b2 * y1; out[i + 1] = a0 * (y2 + 2. * y0 + y1);
                y1 = in[i + 2] + b1 * y2 + b2 * y0; out[i + 2] = a0 * (y1 + 2.f * y2 + y0);
                i += 3;
                a0 += a0_slope; b1 += b1_slope; b2 += b2_slope;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 + 2. * y1 + y2);
                y2 = y1; y1 = y0;
            }
            m_freq = freq; m_a0 = next_a0; m_b1 = next_b1; m_b2 = next_b2;
        } else {
            for (int n = rate->mFilterLoops; n--;) {
                y0 = in[i] + b1 * y1 + b2 * y2; float out0 = a0 * (y0 + 2. * y1 + y2);
                y2 = in[i + 1] + b1 * y0 + b2 * y1; float out1 = a0 * (y2 + 2. * y0 + y1);
                y1 = in[i + 2] + b1 * y2 + b2 * y0; float out2 = a0 * (y1 + 2. * y2 + y0);
                out[i] = out0; out[i + 1] = out1; out[i + 2] = out2;
                i += 3;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 + 2. * y1 + y2);
                y2 = y1; y1 = y0;
            }
        }
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
    }
};

struct ScBPF {
    float m_freq, m_bw;
    double m_y1, m_y2, m_a0, m_b1, m_b2;
    float ctor(const Unit* unit, float in, float freq, float bw) {   // BPF_Ctor + BPF_next_1
        SC_EXACT_FP
        double y1 = 0., y2 = 0.;
        double pfreq = freq * unit->mRate->mRadiansPerSample;
        double pbw = bw * pfreq * 0.5;
        double C = 1.f / tan(pbw);
        double D = 2.f * cos(pfreq);
        double a0 = 1.f / (1.f + C);
        double b1 = C * D * a0;
        double b2 = (1.f - C) * a0;
        double y0 = in + b1 * y1 + b2 * y2;
        float out = a0 * (y0 - y2);
        y2 = y1; y1 = y0;
        m_freq = freq; m_bw = bw; m_a0 = a0; m_b1 = b1; m_b2 = b2;
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
        return out;
    }
    void next(const Unit* unit, const float* in, float* out, float freq, float bw) {
        SC_EXACT_FP
        const Rate* rate = unit->mRate;
        double y0, y1 = m_y1, y2 = m_y2, a0 = m_a0, b1 = m_b1, b2 = m_b2;
        int i = 0;
        if (freq != m_freq || bw != m_bw) {
            double pfreq = freq * rate->mRadiansPerSample;
            double pbw = bw * pfreq * 0.5f;
            double C = 1.f / tan(pbw);
            double D = 2.f * cos(pfreq);
            double next_a0 = 1.f / (1.f + C);
            double next_b1 = C * D * next_a0;
            double next_b2 = (1.f - C) * next_a0;
            double a0_slope = (next_a0 - a0) * rate->mFilterSlope;
            double b1_slope = (next_b1 - b1) * rate->mFilterSlope;
            double b2_slope = (next_b2 - b2) * rate->mFilterSlope;
            for (int n = rate->mFilterLoops; n--;) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - y2);
                y2 = in[i + 1] + b1 * y0 + b2 * y1; out[i + 1] = a0 * (y2 - y1);
                y1 = in[i + 2] + b1 * y2 + b2 * y0; out[i + 2] = a0 * (y1 - y0);
                i += 3;
                a0 += a0_slope; b1 += b1_slope; b2 += b2_slope;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - y2);
                y2 = y1; y1 = y0;
            }
            m_freq = freq; m_bw = bw; m_a0 = next_a0; m_b1 = next_b1; m_b2 = next_b2;
        } else {
            for (int n = rate->mFilterLoops; n--;) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - y2);
                y2 = in[i + 1] + b1 * y0 + b2 * y1; out[i + 1] = a0 * (y2 - y1);
                y1 = in[i + 2] + b1 * y2 + b2 * y0; out[i + 2] = a0 * (y1 - y0);
                i += 3;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * (y0 - y2);
                y2 = y1; y1 = y0;
            }
        }
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
    }
};

struct ScBRF {
    float m_freq, m_bw;
    double m_y1, m_y2, m_a0, m_a1, m_b2;
    float ctor(const Unit* unit, float in, float freq, float bw) {   // BRF_Ctor + BRF_next_1
        SC_EXACT_FP
        double y1 = 0., y2 = 0.;
        double pfreq = freq * unit->mRate->mRadiansPerSample;
        double pbw = bw * pfreq * 0.5f;
        double C = tan(pbw);
        double D = 2.f * cos(pfreq);
        double a0 = 1.f / (1.f + C);
        double a1 = -D * a0;
        double b2 = (1.f - C) * a0;
        double ay = a1 * y1;
        double y0 = in - ay - b2 * y2;
        float out = a0 * (y0 + y2) + ay;
        y2 = y1; y1 = y0;
        m_freq = freq; m_bw = bw; m_a0 = a0; m_a1 = a1; m_b2 = b2;
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
        return out;
    }
    void next(const Unit* unit, const float* in, float* out, float freq, float bw) {
        SC_EXACT_FP
        const Rate* rate = unit->mRate;
        double ay, y0, y1 = m_y1, y2 = m_y2, a0 = m_a0, a1 = m_a1, b2 = m_b2;
        int i = 0;
        if (freq != m_freq || bw != m_bw) {
            double pfreq = freq * rate->mRadiansPerSample;
            double pbw = bw * pfreq * 0.5f;
            double C = tan(pbw);
            double D = 2.f * cos(pfreq);
            double next_a0 = 1.f / (1.f + C);
            double next_a1 = -D * next_a0;
            double next_b2 = (1.f - C) * next_a0;
            double a0_slope = (next_a0 - a0) * rate->mFilterSlope;
            double a1_slope = (next_a1 - a1) * rate->mFilterSlope;
            double b2_slope = (next_b2 - b2) * rate->mFilterSlope;
            for (int n = rate->mFilterLoops; n--;) {
                ay = a1 * y1; y0 = in[i] - ay - b2 * y2; out[i] = a0 * (y0 + y2) + ay;
                ay = a1 * y0; y2 = in[i + 1] - ay - b2 * y1; out[i + 1] = a0 * (y2 + y1) + ay;
                ay = a1 * y2; y1 = in[i + 2] - ay - b2 * y0; out[i + 2] = a0 * (y1 + y0) + ay;
                i += 3;
                a0 += a0_slope; a1 += a1_slope; b2 += b2_slope;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                ay = a1 * y1; y0 = in[i] - ay - b2 * y2; out[i] = a0 * (y0 + y2) + ay;
                y2 = y1; y1 = y0;
            }
            m_freq = freq; m_bw = bw; m_a0 = next_a0; m_a1 = next_a1; m_b2 = next_b2;
        } else {
            for (int n = rate->mFilterLoops; n--;) {
                ay = a1 * y1; y0 = in[i] - ay - b2 * y2; out[i] = a0 * (y0 + y2) + ay;
                ay = a1 * y0; y2 = in[i + 1] - ay - b2 * y1; out[i + 1] = a0 * (y2 + y1) + ay;
                ay = a1 * y2; y1 = in[i + 2] - ay - b2 * y0; out[i + 2] = a0 * (y1 + y0) + ay;
                i += 3;
            }
            for (int n = rate->mFilterRemain; n--; ++i) {
                ay = a1 * y1; y0 = in[i] - ay - b2 * y2; out[i] = a0 * (y0 + y2) + ay;
                y2 = y1; y1 = y0;
            }
        }
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
    }
};

// BEQSuite's BLowPass / BHiPass (C++, double coefficients; control-rate freq and rq: _next_kk)
static inline void scBPerformFilterLoop(const Unit* unit, int loops, int remain, float* out, const float* in, double& y1,
                                        double& y2, double a0, double a1, double a2, double b1, double b2, double a0slope,
                                        double a1slope, double a2slope, double b1slope, double b2slope) {
                                            SC_EXACT_FP
    int i = 0;
    for (int n = loops; n--;) {
        double in0 = in[i], in1 = in[i + 1], in2 = in[i + 2];
        double y0 = in0 + b1 * y1 + b2 * y2; out[i] = a0 * y0 + a1 * y1 + a2 * y2;
        y2 = in1 + b1 * y0 + b2 * y1; out[i + 1] = a0 * y2 + a1 * y0 + a2 * y1;
        y1 = in2 + b1 * y2 + b2 * y0; out[i + 2] = a0 * y1 + a1 * y2 + a2 * y0;
        i += 3;
        a0 += a0slope; a1 += a1slope; a2 += a2slope; b1 += b1slope; b2 += b2slope;
    }
    for (int n = remain; n--; ++i) {
        double y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * y0 + a1 * y1 + a2 * y2;
        y2 = y1; y1 = y0;
    }
}
struct ScBPass {   // hp false: BLowPass, true: BHiPass
    double m_y1, m_y2, m_a0, m_a1, m_a2, m_b1, m_b2;
    float m_freq, m_rq;
    static void coefs(const Unit* unit, bool hp, float freq, float rq, double& a0, double& a1, double& a2, double& b1, double& b2) {
        SC_EXACT_FP
        double w0 = twopi * (double)freq * SAMPLEDUR;
        double cosw0 = cos(w0);
        double i = hp ? 1. + cosw0 : 1. - cosw0;
        double alpha = sin(w0) * 0.5 * (double)rq;
        double b0rz = 1. / (1. + alpha);
        a0 = i * 0.5 * b0rz;
        a1 = hp ? -i * b0rz : i * b0rz;
        a2 = a0;
        b1 = cosw0 * 2. * b0rz;
        b2 = (1. - alpha) * -b0rz;
    }
    // B*Pass_Ctor: coefficients, then _next_kk on one sample (PUSH_LOOPVALS: no loops, one remaining)
    float ctor(const Unit* unit, bool hp, float in, float freq, float rq) {
        SC_EXACT_FP
        m_freq = freq; m_rq = rq;
        coefs(unit, hp, freq, rq, m_a0, m_a1, m_a2, m_b1, m_b2);
        m_y1 = 0.; m_y2 = 0.;
        float out;
        double y1 = m_y1, y2 = m_y2;
        scBPerformFilterLoop(unit, 0, 1, &out, &in, y1, y2, m_a0, m_a1, m_a2, m_b1, m_b2, 0., 0., 0., 0., 0.);
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
        return out;
    }
    void next(const Unit* unit, bool hp, const float* in, float* out, float nextfreq, float nextrq) {
        SC_EXACT_FP
        const Rate* rate = unit->mRate;
        double y1 = m_y1, y2 = m_y2;
        double a0 = m_a0, a1 = m_a1, a2 = m_a2, b1 = m_b1, b2 = m_b2;
        if ((m_freq != nextfreq) || (m_rq != nextrq)) {
            double next_a0, next_a1, next_a2, next_b1, next_b2;
            coefs(unit, hp, nextfreq, nextrq, next_a0, next_a1, next_a2, next_b1, next_b2);
            double a0slope = (next_a0 - a0) * rate->mFilterSlope;
            double a1slope = (next_a1 - a1) * rate->mFilterSlope;
            double a2slope = (next_a2 - a2) * rate->mFilterSlope;
            double b1slope = (next_b1 - b1) * rate->mFilterSlope;
            double b2slope = (next_b2 - b2) * rate->mFilterSlope;
            m_freq = nextfreq; m_rq = nextrq;
            scBPerformFilterLoop(unit, rate->mFilterLoops, rate->mFilterRemain, out, in, y1, y2, a0, a1, a2, b1, b2,
                                 a0slope, a1slope, a2slope, b1slope, b2slope);
            m_a0 = next_a0; m_a1 = next_a1; m_a2 = next_a2; m_b1 = next_b1; m_b2 = next_b2;
        } else {
            scBPerformFilterLoop(unit, rate->mFilterLoops, rate->mFilterRemain, out, in, y1, y2, a0, a1, a2, b1, b2,
                                 0., 0., 0., 0., 0.);
        }
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
    }
};

// SOS with control-rate coefficients (SOS_next_k; SOS_Ctor + SOS_next_1)
struct ScSOS {
    double m_y1, m_y2, m_a0, m_a1, m_a2, m_b1, m_b2;
    float ctor(float in, const float* c) {
        SC_EXACT_FP
        m_y1 = 0.f; m_y2 = 0.f;
        m_a0 = c[0]; m_a1 = c[1]; m_a2 = c[2]; m_b1 = c[3]; m_b2 = c[4];
        float a0 = c[0], a1 = c[1], a2 = c[2], b1 = c[3], b2 = c[4];
        double y1 = m_y1, y2 = m_y2;
        double y0 = in + b1 * y1 + b2 * y2;
        float out = a0 * y0 + a1 * y1 + a2 * y2;
        y2 = y1; y1 = y0;
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
        return out;
    }
    void next(const Unit* unit, const float* in, float* out, const float* c) {
        SC_EXACT_FP
        const Rate* rate = unit->mRate;
        float next_a0 = c[0], next_a1 = c[1], next_a2 = c[2], next_b1 = c[3], next_b2 = c[4];
        double y0, y1 = m_y1, y2 = m_y2;
        double a0 = m_a0, a1 = m_a1, a2 = m_a2, b1 = m_b1, b2 = m_b2;
        double a0_slope = (next_a0 - a0) * rate->mFilterSlope;
        double a1_slope = (next_a1 - a1) * rate->mFilterSlope;
        double a2_slope = (next_a2 - a2) * rate->mFilterSlope;
        double b1_slope = (next_b1 - b1) * rate->mFilterSlope;
        double b2_slope = (next_b2 - b2) * rate->mFilterSlope;
        int i = 0;
        for (int n = rate->mFilterLoops; n--;) {
            float in0 = in[i], in1 = in[i + 1], in2 = in[i + 2];
            y0 = in0 + b1 * y1 + b2 * y2; out[i] = a0 * y0 + a1 * y1 + a2 * y2;
            y2 = in1 + b1 * y0 + b2 * y1; out[i + 1] = a0 * y2 + a1 * y0 + a2 * y1;
            y1 = in2 + b1 * y2 + b2 * y0; out[i + 2] = a0 * y1 + a1 * y2 + a2 * y0;
            i += 3;
            a0 += a0_slope; a1 += a1_slope; a2 += a2_slope; b1 += b1_slope; b2 += b2_slope;
        }
        for (int n = rate->mFilterRemain; n--; ++i) {
            y0 = in[i] + b1 * y1 + b2 * y2; out[i] = a0 * y0 + a1 * y1 + a2 * y2;
            y2 = y1; y1 = y0;
        }
        m_a0 = a0; m_a1 = a1; m_a2 = a2; m_b1 = b1; m_b2 = b2;
        m_y1 = zapgremlins(y1); m_y2 = zapgremlins(y2);
    }
};

// BLowPass4 / BHiPass4's coefficients: BLowPass.sc / BHiPass.sc with rq = sqrt(rq), as the SynthDef graph computes
// them (control-rate UGens, each op in float): w0 = 2pi * freq * SampleDur, ... -> [a0, a1, a0, b1, b2]
// SC's cos / sin UnaryOpUGens call libm's cosf / sinf one at a time; the compiler would merge a cos and a sin of the
// same value into one sincos call, which rounds differently (measured: -65 dB off when swept), hence the opaque pointers
static float (*volatile scCosf)(float) = ::cosf;
static float (*volatile scSinf)(float) = ::sinf;
static void scB4Coefs(const Unit* unit, bool hp, float freq, float rqIn, float* c) {
    SC_EXACT_FP
    const float sampleDur = unit->mWorld->mFullRate.mSampleDur;           // SampleDur.ir
    const float w0 = ((float)6.2831853071796 * freq) * sampleDur;
    const float cw = scCosf(w0);
    const float i = hp ? 1.0f + cw : 1.0f - cw;
    const float rq = rqIn >= 0.f ? std::sqrt(rqIn) : -std::sqrt(-rqIn);   // sc_sqrt
    const float alpha = (scSinf(w0) * 0.5f) * rq;
    const float b0rz = 1.f / (1.0f + alpha);                               // reciprocal
    c[0] = (i * 0.5f) * b0rz;
    c[1] = hp ? (-i) * b0rz : i * b0rz;
    c[2] = c[0];
    c[3] = (cw * 2.0f) * b0rz;
    c[4] = (1.0f - alpha) * (-b0rz);
}

struct ScOnePole {   // OnePole with a control-rate coefficient (OnePole_next_k; OnePole_Ctor runs _next_a once)
    double m_b1, m_y1;
    float ctor(float in, float b1in) {
        SC_EXACT_FP
        m_b1 = b1in;
        m_y1 = 0.f;
        double y1 = m_y1;
        double y0 = in;
        double b1 = b1in;
        float out = y1 = y0 + b1 * (y1 - y0);
        m_y1 = zapgremlins(y1);
        return out;
    }
    void next(const Unit* unit, const float* in, float* out, int inNumSamples, float b1in) {
        SC_EXACT_FP
        double b1 = m_b1;
        m_b1 = b1in;
        double y1 = m_y1;
        if (b1 == m_b1) {
            if (b1 >= 0.f) {
                for (int i = 0; i < inNumSamples; ++i) { double y0 = in[i]; out[i] = y1 = y0 + b1 * (y1 - y0); }
            } else {
                for (int i = 0; i < inNumSamples; ++i) { double y0 = in[i]; out[i] = y1 = y0 + b1 * (y1 + y0); }
            }
        } else {
            double b1_slope = (m_b1 - b1) * unit->mRate->mSlopeFactor;   // CALCSLOPE
            if (b1 >= 0.f && m_b1 >= 0) {
                for (int i = 0; i < inNumSamples; ++i) { double y0 = in[i]; out[i] = y1 = y0 + b1 * (y1 - y0); b1 += b1_slope; }
            } else if (b1 <= 0.f && m_b1 <= 0) {
                for (int i = 0; i < inNumSamples; ++i) { double y0 = in[i]; out[i] = y1 = y0 + b1 * (y1 + y0); b1 += b1_slope; }
            } else {
                for (int i = 0; i < inNumSamples; ++i) {
                    double y0 = in[i]; out[i] = y1 = (1.f - std::abs(b1)) * y0 + b1 * y1; b1 += b1_slope;
                }
            }
        }
        m_y1 = zapgremlins(y1);
    }
};

// OnePoleGate: SC's OnePole (control-rate coefficient) sample for sample while on > 0.5; at or below: zeros out, nothing
// computed, its state kept. For the filters around a resonator circuit that is not heard (polycombBetaBox's Comb2).
struct OnePoleGate : public Unit {
    ScOnePole f;
};
static void OnePoleGate_next(OnePoleGate* unit, int inNumSamples) {
    float* out = OUT(0);
    if (IN0(2) <= 0.5f) { for (int i = 0; i < inNumSamples; ++i) out[i] = 0.0f; return; }
    unit->f.next(unit, IN(0), out, inNumSamples, IN0(1));
}
static void OnePoleGate_Ctor(OnePoleGate* unit) {
    SETCALC(OnePoleGate_next);
    if (IN0(2) > 0.5f) OUT0(0) = unit->f.ctor(IN0(0), IN0(1));
    else { unit->f.m_b1 = IN0(1); unit->f.m_y1 = 0.0; OUT0(0) = 0.0f; }
}

// XFade2 with a control-rate pan and level 1: equal power from SC's sine table. scsynth runs XFade2_next_ak_nova on
// blocks of a multiple of 4 (nova-simd: l * la + r * ra unfused, the gains ramped four lanes at a time: lane j starts
// at la + j slopes, each step adds 4 slopes), XFade2_next_ak otherwise; both reproduced
struct ScXFade2 {
    float m_pos, m_leftamp, m_rightamp;
    void ctor(float pos) {
        SC_EXACT_FP
        m_pos = pos;
        int32 ipos = (int32)(1024.f * pos + 1024.f + 0.5f);
        ipos = sc_clip(ipos, 0, 2048);
        m_leftamp = 1.0f * ft->mSine[2048 - ipos];
        m_rightamp = 1.0f * ft->mSine[ipos];
    }
    float one(float l, float r) const {
        SC_EXACT_FP
        return l * m_leftamp + r * m_rightamp;
    }
    void next(const Unit* unit, const float* leftin, const float* rightin, float* out, int inNumSamples, float pos) {
        SC_EXACT_FP
        float leftamp = m_leftamp, rightamp = m_rightamp;
        const bool nova = (inNumSamples & 3) == 0;
        if (pos != m_pos) {
            int32 ipos = (int32)(1024.f * pos + 1024.f + 0.5f);
            ipos = sc_clip(ipos, 0, 2048);
            float nextleftamp = 1.0f * ft->mSine[2048 - ipos];
            float nextrightamp = 1.0f * ft->mSine[ipos];
            float slopeFactor = unit->mRate->mSlopeFactor;
            float leftampslope = (nextleftamp - leftamp) * slopeFactor;
            float rightampslope = (nextrightamp - rightamp) * slopeFactor;
            if (nova) {
                float la[4], ra[4];
                float l = leftamp, r = rightamp;
                for (int j = 0; j < 4; ++j) { la[j] = l; ra[j] = r; l = l + leftampslope; r = r + rightampslope; }
                const float l4 = leftampslope + leftampslope + leftampslope + leftampslope;
                const float r4 = rightampslope + rightampslope + rightampslope + rightampslope;
                for (int i = 0; i < inNumSamples; i += 4) {
                    for (int j = 0; j < 4; ++j) {
                        const float a = leftin[i + j] * la[j], b = rightin[i + j] * ra[j];
                        out[i + j] = a + b;
                        la[j] += l4; ra[j] += r4;
                    }
                }
            } else {
                for (int i = 0; i < inNumSamples; ++i) {
                    const float a = leftin[i] * leftamp, b = rightin[i] * rightamp;
                    out[i] = a + b;
                    leftamp += leftampslope; rightamp += rightampslope;
                }
            }
            m_pos = pos; m_leftamp = nextleftamp; m_rightamp = nextrightamp;
        } else {
            for (int i = 0; i < inNumSamples; ++i) {
                const float a = leftin[i] * leftamp, b = rightin[i] * rightamp;
                out[i] = a + b;
            }
        }
    }
};

struct PolyCombBoxFilter : public Unit {
    float* tmp;          // one block (the 4-pole branch of types 0 / 1)
    uint32 made;         // bit t: type t's filters made
    ScLPF lp0; ScSOS lp0a, lp0b; ScXFade2 xf0;
    ScHPF hp1; ScSOS hp1a, hp1b; ScXFade2 xf1;
    ScBPF bp2; ScBRF br3;
    ScBPass bl4; ScSOS s5a, s5b; ScBPass bh6; ScSOS s7a, s7b;
    ScBPF bp8; ScBPF bp9a, bp9b; ScOnePole op10[4]; ScBRF br11a, br11b;
    double rm[4];        // ReaktorMulti4's stages (types 12..23, shared as in ReaktorMulti4)
    ReaktorMulti4Coefs rmCoefs;
};
static void PolyCombBoxFilter_next(PolyCombBoxFilter* unit, int inNumSamples);

// the control-rate values each type's SynthDef computes from freq / res (as its UGens do, in float)
struct PCBFControls {
    float f, res;
    float q() const {    // PCFilter: res.linlin(0, 1, 1.41421356, 0.02) = MulAdd(Clip(res, 0, 1), -1.39421356, 1.41421356)
        SC_EXACT_FP
        return scMulAdd(sc_clip(res, 0.f, 1.f), (float)(0.02 - 1.41421356), (float)1.41421356);
    }
    float rq() const {   // PCFilter: res.linlin(0, 1, 1, 0.02)
        SC_EXACT_FP
        return scMulAdd(sc_clip(res, 0.f, 1.f), (float)(0.02 - 1.0), 1.0f);
    }
    float pos() const {  // PCFilter: res * 2 - 1
        SC_EXACT_FP
        const float r2 = res * 2.0f;
        return r2 - 1.0f;
    }
    float rq2() const {  // PCFilterSlopes: (1 - res).clip(0.02, 1)
        SC_EXACT_FP
        return sc_clip(1.0f - res, 0.02f, 1.0f);
    }
    float fc(const Unit* unit) const {   // PCFilterSlopes: freq.clip(20, (SampleRate.ir * 0.45).min(20000))
        SC_EXACT_FP
        const float sr = unit->mWorld->mFullRate.mSampleRate;
        const float hi = sc_min(sr * 0.45f, 20000.0f);
        return sc_clip(f, 20.0f, hi);
    }
    float pole(const Unit* unit) const {   // (-2pi * fc * SampleDur.ir).exp
        SC_EXACT_FP
        const float sampleDur = unit->mWorld->mFullRate.mSampleDur;
        const float w = ((float)-6.2831853071796 * fc(unit)) * sampleDur;
        return std::exp(w);
    }
};

static inline int PolyCombBoxFilter_type(const Unit* unit) {
    SC_EXACT_FP
    const float t = IN0(3);
    if (!(t >= -0.5f)) return -1;   // (NaN too)
    return std::min(23, (int)std::floor(t + 0.5f));
}

// type t's filters made: SC's Ctors, in its SynthDef's order, each primed with its input's first sample; returns the
// type's first output sample
static float PolyCombBoxFilter_make(PolyCombBoxFilter* unit, int t, float x, const PCBFControls& k) {
    SC_EXACT_FP
    const bool reaktorMade = (unit->made & (0xFFFu << 12)) != 0;   // (before this type's bit is set)
    unit->made |= 1u << t;
    float c[5];
    switch (t) {
        case 0: {
            const float l = unit->lp0.ctor(unit, x, k.f);
            scB4Coefs(unit, false, k.f, k.q(), c);
            const float r = unit->lp0b.ctor(unit->lp0a.ctor(x, c), c);
            unit->xf0.ctor(k.pos());
            return unit->xf0.one(l, r);
        }
        case 1: {
            const float l = unit->hp1.ctor(unit, x, k.f);
            scB4Coefs(unit, true, k.f, k.q(), c);
            const float r = unit->hp1b.ctor(unit->hp1a.ctor(x, c), c);
            unit->xf1.ctor(k.pos());
            return unit->xf1.one(l, r);
        }
        case 2: return unit->bp2.ctor(unit, x, k.f, k.rq());
        case 3: return unit->br3.ctor(unit, x, k.f, k.rq());
        case 4: return unit->bl4.ctor(unit, false, x, k.fc(unit), k.rq2());
        case 5: scB4Coefs(unit, false, k.fc(unit), k.rq2(), c); return unit->s5b.ctor(unit->s5a.ctor(x, c), c);
        case 6: return unit->bh6.ctor(unit, true, x, k.fc(unit), k.rq2());
        case 7: scB4Coefs(unit, true, k.fc(unit), k.rq2(), c); return unit->s7b.ctor(unit->s7a.ctor(x, c), c);
        case 8: return unit->bp8.ctor(unit, x, k.fc(unit), k.rq2());
        case 9: return unit->bp9b.ctor(unit, unit->bp9a.ctor(unit, x, k.fc(unit), k.rq2()), k.fc(unit), k.rq2());
        case 10: {
            const float p = k.pole(unit);
            float a = x - unit->op10[0].ctor(x, p);
            for (int n = 1; n < 4; ++n) a = unit->op10[n].ctor(a, p);
            return a;
        }
        case 11: return unit->br11b.ctor(unit, unit->br11a.ctor(unit, x, k.fc(unit), k.rq2()), k.fc(unit), k.rq2());
        default:
            // ReaktorMulti4_Ctor: the stages at 0, nothing run (the twelve types share them)
            if (!reaktorMade) { for (double& v : unit->rm) v = 0.0; unit->rmCoefs = ReaktorMulti4Coefs(); }
            unit->made |= 0xFFFu << 12;
            return 0.0f;
    }
}

static void PolyCombBoxFilter_Ctor(PolyCombBoxFilter* unit) {
    SC_EXACT_FP
    unit->tmp = (float*)RTAlloc(unit->mWorld, unit->mBufLength * sizeof(float));
    unit->made = 0;
    SETCALC(PolyCombBoxFilter_next);
    const int t = PolyCombBoxFilter_type(unit);
    const PCBFControls k{IN0(1), IN0(2)};
    OUT0(0) = t < 0 ? IN0(0) : PolyCombBoxFilter_make(unit, t, IN0(0), k);
}
static void PolyCombBoxFilter_Dtor(PolyCombBoxFilter* unit) {
    SC_EXACT_FP
    if (unit->tmp) RTFree(unit->mWorld, unit->tmp);
}

static void PolyCombBoxFilter_next(PolyCombBoxFilter* unit, int inNumSamples) {
    SC_EXACT_FP
    const float* in = IN(0);
    float* out = OUT(0);
    const int t = PolyCombBoxFilter_type(unit);
    if (t < 0) {
        if (out != in) for (int i = 0; i < inNumSamples; ++i) out[i] = in[i];
        return;
    }
    const PCBFControls k{IN0(1), IN0(2)};
    if (!(unit->made & (1u << t))) PolyCombBoxFilter_make(unit, t, in[0], k);
    float c[5];
    switch (t) {
        case 0: case 1: {
            float* tmp = unit->tmp;
            if (!tmp) { for (int i = 0; i < inNumSamples; ++i) out[i] = 0.f; return; }
            const bool hp = t == 1;
            scB4Coefs(unit, hp, k.f, k.q(), c);
            ScSOS& a = hp ? unit->hp1a : unit->lp0a;
            ScSOS& b = hp ? unit->hp1b : unit->lp0b;
            a.next(unit, in, tmp, c);                   // the 4-pole branch first: out may be the input's buffer
            b.next(unit, tmp, tmp, c);
            if (hp) unit->hp1.next(unit, in, out, k.f); else unit->lp0.next(unit, in, out, k.f);
            (hp ? unit->xf1 : unit->xf0).next(unit, out, tmp, out, inNumSamples, k.pos());
        } break;
        case 2: unit->bp2.next(unit, in, out, k.f, k.rq()); break;
        case 3: unit->br3.next(unit, in, out, k.f, k.rq()); break;
        case 4: unit->bl4.next(unit, false, in, out, k.fc(unit), k.rq2()); break;
        case 5:
            scB4Coefs(unit, false, k.fc(unit), k.rq2(), c);
            unit->s5a.next(unit, in, out, c); unit->s5b.next(unit, out, out, c);
            break;
        case 6: unit->bh6.next(unit, true, in, out, k.fc(unit), k.rq2()); break;
        case 7:
            scB4Coefs(unit, true, k.fc(unit), k.rq2(), c);
            unit->s7a.next(unit, in, out, c); unit->s7b.next(unit, out, out, c);
            break;
        case 8: unit->bp8.next(unit, in, out, k.fc(unit), k.rq2()); break;
        case 9:
            unit->bp9a.next(unit, in, out, k.fc(unit), k.rq2());
            unit->bp9b.next(unit, out, out, k.fc(unit), k.rq2());
            break;
        case 10: {
            float* tmp = unit->tmp;
            if (!tmp) { for (int i = 0; i < inNumSamples; ++i) out[i] = 0.f; return; }
            const float p = k.pole(unit);
            unit->op10[0].next(unit, in, tmp, inNumSamples, p);
            for (int i = 0; i < inNumSamples; ++i) out[i] = in[i] - tmp[i];
            for (int n = 1; n < 4; ++n) unit->op10[n].next(unit, out, out, inNumSamples, p);
        } break;
        case 11:
            unit->br11a.next(unit, in, out, k.fc(unit), k.rq2());
            unit->br11b.next(unit, out, out, k.fc(unit), k.rq2());
            break;
        default: {
            // ReaktorMulti4 (its kernel, per sample with audio-rate freq / res as there), then Sanitize
            const int type = t - 12;
            const double sr = SAMPLERATE;
            const bool fA = INRATE(1) == calc_FullRate, rA = INRATE(2) == calc_FullRate;
            const float* fin = IN(1);
            const float* rin = IN(2);
            double* s = unit->rm;
            for (int i = 0; i < inNumSamples; ++i) {
                const float o = (float)reaktorMulti4Tick(s, unit->rmCoefs, in[i], fA ? fin[i] : fin[0], rA ? rin[i] : rin[0], type, sr);
                out[i] = std::isfinite(o) ? o : 0.0f;
            }
        }
    }
}


// ════════════════════════════════════════════════════════════════════════════
// PhaserStages
//   PhaserStages.ar(in, freq, stages, feedback, spread)
//   A chain of first-order allpasses (TPT / zero-delay form: stable however
//   fast freq moves) with feedback from the chain's output to its input,
//   one sample around. freq Hz (audio rate fine), stages 1..16 (control
//   rate, rounded), feedback -0.98..0.98 (through a soft clip: it can ring,
//   never run away), spread: octaves between the lowest and the highest
//   stage (0 = all at freq: the classic evenly spread notches).
//   Out: the chain's output; dry + out makes the notches.
// ════════════════════════════════════════════════════════════════════════════

struct PhaserStages : public Unit {
    double s[16];
    double fbPrev;
    // each stage's tan(...) for the last freq, stage count and spread: the same numbers while those hold
    double lastF, lastSpread, g[16];
    int lastStages;
};

static void PhaserStages_next(PhaserStages* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    const int stages = (int)clampd(std::round(IN0(2)), 1, 16);
    const double fb = clampd(IN0(3), -0.98, 0.98);
    const double spread = clampd(IN0(4), -8, 8);
    const double nyq = SAMPLERATE * 0.49;
    double mult[16];
    for (int k = 0; k < stages; k++)
        mult[k] = stages > 1 ? std::pow(2.0, spread * ((double)k / (stages - 1) - 0.5)) : 1.0;
    double* s = unit->s;
    double y = unit->fbPrev;
    if (stages != unit->lastStages || spread != unit->lastSpread) {
        unit->lastStages = stages; unit->lastSpread = spread;
        unit->lastF = std::numeric_limits<double>::quiet_NaN();
    }
    for (int i = 0; i < inNumSamples; i++) {
        const double f = inAt(unit, 1, i);
        if (f != unit->lastF) {
            for (int k = 0; k < stages; k++) unit->g[k] = std::tan(M_PI * clampd(f * mult[k], 5.0, nyq) / SAMPLERATE);
            unit->lastF = f;
        }
        double x = in[i] + fb * (y / (1.0 + std::fabs(y)));   // soft clip in the loop (slope 1 at 0, bounded)
        for (int k = 0; k < stages; k++) {
            const double g = unit->g[k];
            const double v = (x - s[k]) * g / (1.0 + g);
            const double lp = v + s[k];
            s[k] = lp + v;
            x = 2.0 * lp - x;                                        // allpass = 2 LP - in
        }
        y = x;
        out[i] = zapgremlins((float)y);
    }
    unit->fbPrev = zapgremlins((float)y);
    for (int k = 0; k < 16; k++) s[k] = zapgremlins((float)s[k]);
}

static void PhaserStages_Ctor(PhaserStages* unit) {
    for (int k = 0; k < 16; k++) unit->s[k] = 0;
    unit->fbPrev = 0;
    unit->lastF = unit->lastSpread = std::numeric_limits<double>::quiet_NaN();
    unit->lastStages = -1;
    SETCALC(PhaserStages_next);
    PhaserStages_next(unit, 1);
    for (int k = 0; k < 16; k++) unit->s[k] = 0;
    unit->fbPrev = 0;
}

// ════════════════════════════════════════════════════════════════════════════
// PolyComb 1.7 pieces (the older ensemble's voice; decoded from PolyComb_1.7.ens, checked against renders of it)
//
// PolyCombRing.ar(in, freq, ratio, detune, exponent, amount)
//   The RingMod macro: in * A,  A = (1 - m) + m (2 w - 1),  w = ((sin(2 pi f t) + 1) / 2) ^ exponent,
//   f = freq * ratio * 2^(detune / 12), m = amount held in 0..1. amount 0: the input, sample for sample.
// PolyCombAM.kr(in, voice, voices, amount, wave, length, phase, power, invert)
//   The POLY LFOs' "AM per voice" macro: in * ((1 - amount) + amount * a), a = w ^ power (invert: 1 - a),
//   w by wave from ph = (voice - 1) / voices * length + phase:
//   0 (1 + sin(2 pi ph)) / 2 | 1 frac(ph) | 2 1 - frac(ph) | 3 frac(ph) > power / 10.  amount 0: the input.
// PolyCombDelta.kr(a, b, amountA, amountB, time, gain)
//   The DELTA macro: x = amountA a + amountB b;  out = gain / 4 * LP1(|x(t) - x(t - time)|) with the low-pass
//   at 1 / time Hz (time in seconds, up to 1). gain 0: 0.
//   Optional 7th and 8th inputs (PolyComb 6; absent, or power 1 and lowpass 0: as before, value for value):
//   power: out = (gain / 4 * LP1(...)) ^ power;  lowpass: Hz of a one-pole low-pass on the result (0: none).
// ════════════════════════════════════════════════════════════════════════════
struct PolyCombRing : public Unit {
    double ph;
};
static void PolyCombRing_next(PolyCombRing* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    const double m = clampd(IN0(5), 0.0, 1.0);
    const double f = (double)IN0(1) * (double)IN0(2) * std::pow(2.0, (double)IN0(3) / 12.0);
    double inc = f / SAMPLERATE;
    if (!std::isfinite(inc)) inc = 0.0;
    inc = clampd(inc, 0.0, 0.5);
    double ph = unit->ph;
    if (m <= 0.0) {
        for (int i = 0; i < inNumSamples; ++i) out[i] = in[i];
        ph += inc * inNumSamples;
        unit->ph = ph - std::floor(ph);
        return;
    }
    const double e = std::max(0.0, (double)IN0(4));
    const bool plain = std::fabs(e - 1.0) < 1e-9;
    for (int i = 0; i < inNumSamples; ++i) {
        double w = 0.5 * (std::sin(2.0 * M_PI * ph) + 1.0);
        if (!plain) w = std::pow(std::max(w, 0.0), e);
        out[i] = (float)(in[i] * ((1.0 - m) + m * (2.0 * w - 1.0)));
        ph += inc;
        if (ph >= 1.0) ph -= 1.0;
    }
    unit->ph = ph;
}
static void PolyCombRing_Ctor(PolyCombRing* unit) {
    unit->ph = 0.0;
    SETCALC(PolyCombRing_next);
    OUT0(0) = 0.0f;
}

struct PolyCombAM : public Unit {};
static void PolyCombAM_next(PolyCombAM* unit, int inNumSamples) {
    const double amount = clampd(IN0(3), 0.0, 1.0);
    const float x = IN0(0);
    if (amount <= 0.0) { OUT0(0) = x; return; }
    const double nv = std::max(1.0, (double)IN0(2));
    const double phase = ((double)IN0(1) - 1.0) / nv * (double)IN0(5) + (double)IN0(6);
    const double fr = phase - std::floor(phase);
    const double power = std::max(0.0, (double)IN0(7));
    const int wave = std::clamp((int)(IN0(4) + 0.5f), 0, 3);
    double w;
    switch (wave) {
        case 0: w = 0.5 * (1.0 + std::sin(2.0 * M_PI * phase)); break;
        case 1: w = fr; break;
        case 2: w = 1.0 - fr; break;
        default: w = fr > power * 0.1 ? 1.0 : 0.0;
    }
    double a = std::pow(clampd(w, 0.0, 1.0), power);
    if (IN0(8) > 0.5f) a = 1.0 - a;
    OUT0(0) = (float)(x * ((1.0 - amount) + amount * a));
}
static void PolyCombAM_Ctor(PolyCombAM* unit) {
    SETCALC(PolyCombAM_next);
    PolyCombAM_next(unit, 1);
}

struct PolyCombDelta : public Unit {
    float* line;
    int size, pos;
    double lp, lp2;
};
static void PolyCombDelta_next(PolyCombDelta* unit, int inNumSamples) {
    const double gain = IN0(5);
    const double x = (double)IN0(0) * (double)IN0(2) + (double)IN0(1) * (double)IN0(3);
    if (!unit->line) { OUT0(0) = 0.f; return; }
    const double rate = unit->mRate->mSampleRate;
    const double time = clampd(IN0(4), 0.0, 1.0);
    const int d = std::clamp((int)std::floor(time * rate + 0.5), 0, unit->size - 1);
    int rp = unit->pos - d;
    if (rp < 0) rp += unit->size;
    const double old = d > 0 ? unit->line[rp] : x;
    unit->line[unit->pos] = (float)x;
    unit->pos = (unit->pos + 1) % unit->size;
    // the low-pass at 1 / time Hz (time 0: none)
    const double k = time > 0.0 ? 1.0 - std::exp(-2.0 * M_PI / (time * rate)) : 1.0;
    double lp = unit->lp + k * (std::fabs(x - old) - unit->lp);
    if (!std::isfinite(lp) || std::fabs(lp) < 1e-30) lp = 0.0;
    unit->lp = lp;
    if (unit->mNumInputs > 7) {
        const double power = IN0(6), hz = IN0(7);
        double y = gain * 0.25 * lp;
        if (power != 1.0) y = std::pow(std::max(y, 0.0), std::max(power, 0.0));
        if (hz > 0.0) {
            // (Reaktor's 1-pole: y += (x - y) 2 pi F / sr)
            double l2 = unit->lp2 + std::min(1.0, 2.0 * M_PI * hz / rate) * (y - unit->lp2);
            if (!std::isfinite(l2) || std::fabs(l2) < 1e-30) l2 = 0.0;
            unit->lp2 = l2;
            OUT0(0) = (float)l2;
        } else {
            unit->lp2 = y;
            OUT0(0) = (float)y;
        }
        return;
    }
    OUT0(0) = (float)(gain * 0.25 * lp);
}
static void PolyCombDelta_Ctor(PolyCombDelta* unit) {
    unit->size = (int)std::ceil(unit->mRate->mSampleRate * 1.0) + 2;
    unit->line = (float*)RTAlloc(unit->mWorld, unit->size * sizeof(float));
    if (unit->line) std::fill(unit->line, unit->line + unit->size, 0.0f);
    unit->pos = 0;
    unit->lp = 0.0;
    unit->lp2 = 0.0;
    SETCALC(PolyCombDelta_next);
    OUT0(0) = 0.0f;
}
static void PolyCombDelta_Dtor(PolyCombDelta* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}


// ════════════════════════════════════════════════════════════════════════════
// PolyCombShaper.ar(in, drive, pan, on): PolycombBox's sine shaper (PCShaper: XFade2(in, sin(in x drive), pan), drive
// 0..30 and pan -1..1 from the caller), computed only while on > 0.5; otherwise the input passes as it is (so an
// instrument that offers the shaper but does not use it pays a copy). sin is sinf as SC's UnaryOp, the crossfade SC's
// XFade2 (ScXFade2 above); a moving drive ramps over the block as SC's audio x control product does.
// ════════════════════════════════════════════════════════════════════════════
struct PolyCombShaper : public Unit {
    float drive;
    ScXFade2 xf;
    bool ready;
    float* buf;
};
static void PolyCombShaper_next(PolyCombShaper* unit, int inNumSamples) {
    SC_EXACT_FP
    const float* in = IN(0);
    float* out = OUT(0);
    if (IN0(3) <= 0.5f || !unit->buf) {
        if (out != in) std::copy(in, in + inNumSamples, out);
        unit->ready = false;
        return;
    }
    const float drive = IN0(1), pan = IN0(2);
    if (!unit->ready) { unit->drive = drive; unit->xf.ctor(pan); unit->ready = true; }
    float* sh = unit->buf;
    float d = unit->drive;
    const float slope = (drive - d) * unit->mRate->mSlopeFactor;
    for (int i = 0; i < inNumSamples; ++i) { const float x = in[i] * d; sh[i] = scSinf(x); d += slope; }
    unit->drive = drive;
    unit->xf.next(unit, in, sh, out, inNumSamples, pan);
}
static void PolyCombShaper_Ctor(PolyCombShaper* unit) {
    unit->ready = false;
    unit->drive = IN0(1);
    unit->buf = (float*)RTAlloc(unit->mWorld, BUFLENGTH * sizeof(float));
    SETCALC(PolyCombShaper_next);
    OUT0(0) = IN0(0);
}
static void PolyCombShaper_Dtor(PolyCombShaper* unit) {
    if (unit->buf) RTFree(unit->mWorld, unit->buf);
}

// ════════════════════════════════════════════════════════════════════════════
// PolyCombEnd.ar(in, drive, pan, mode): polycombBetaBox's end stage in one unit, computing only the chosen one (2026-12-26;
// what Select.ar(mode, [saturator, PolyCombShaper.ar(in, drive, pan, mode == 1), in]) gave, sample for sample, while that
// computed the saturator's five operations whatever the mode):
//   mode 0  the ensemble's Saturator: c = clip(in, -4, 4), c * (1 - |c| / 8)  (SC's Clip, abs, the division as SC's
//           BinaryOp makes it: times 1 / 8, then 1 - that, times c)
//   mode 1  PolyCombShaper (the sine shaper), its state and drive ramp as PolyCombShaper's with on > 0.5
//   mode 2  the input as it is
// mode as Select's index (truncated, held in 0 .. 2).
// ════════════════════════════════════════════════════════════════════════════
struct PolyCombEnd : public PolyCombShaper {};
static void PolyCombEnd_next(PolyCombEnd* unit, int inNumSamples) {
    SC_EXACT_FP
    const float* in = IN(0);
    float* out = OUT(0);
    const int mode = sc_clip((int32)IN0(3), 0, 2);
    if (mode != 1) {
        unit->ready = false;
        if (mode == 0) {
            const float r8 = 1.f / 8.f;
            for (int i = 0; i < inNumSamples; ++i) {
                const float c = sc_clip(in[i], -4.f, 4.f);
                const float a = std::fabs(c) * r8;
                out[i] = c * (1.f - a);
            }
        } else if (out != in) std::copy(in, in + inNumSamples, out);
        return;
    }
    if (!unit->buf) { if (out != in) std::copy(in, in + inNumSamples, out); return; }
    const float drive = IN0(1), pan = IN0(2);
    if (!unit->ready) { unit->drive = drive; unit->xf.ctor(pan); unit->ready = true; }
    float* sh = unit->buf;
    float d = unit->drive;
    const float slope = (drive - d) * unit->mRate->mSlopeFactor;
    for (int i = 0; i < inNumSamples; ++i) { const float x = in[i] * d; sh[i] = scSinf(x); d += slope; }
    unit->drive = drive;
    unit->xf.next(unit, in, sh, out, inNumSamples, pan);
}
static void PolyCombEnd_Ctor(PolyCombEnd* unit) {
    unit->ready = false;
    unit->drive = IN0(1);
    unit->buf = (float*)RTAlloc(unit->mWorld, BUFLENGTH * sizeof(float));
    SETCALC(PolyCombEnd_next);
    OUT0(0) = IN0(0);
}
static void PolyCombEnd_Dtor(PolyCombEnd* unit) {
    if (unit->buf) RTFree(unit->mWorld, unit->buf);
}

// ShareOut / ShareIn: control values one synth makes for synths after it in the same group (polycombBetaBox: its shared
// synth for its voice synths). scsynth makes a synth's units at its first block, in the order the synths run: a voice
// made with the shared synth is made after the shared synth has run its first block. Its units must still start from
// what the shared synth's started from (what one synth holding both would do), so the bus holds two blocks:
//   ShareOut.kr(bus, values)   n values: bus .. bus + n - 1 this block's, bus + n .. bus + 2n - 1 the block before
//                              (when made: both the values its inputs start from)
//   ShareIn.kr(bus, n)         this block's; when made, the block before's
// A voice made later starts from the values of the block before, as a voice that had been running would. Bus below 0 or
// beyond the control buses: nothing written, zeros read.
struct ShareOut : public Unit {};
static inline float* ShareOut_bus(Unit* unit, int n) {
    World* world = unit->mWorld;
    const int bus = (int)IN0(0);
    if (n <= 0 || bus < 0 || bus + 2 * n > (int)world->mNumControlBusChannels) return nullptr;
    return world->mControlBus + bus;
}
static void ShareOut_next(ShareOut* unit, int) {
    const int n = (int)unit->mNumInputs - 1;
    float* b = ShareOut_bus(unit, n);
    if (!b) return;
    for (int i = 0; i < n; ++i) { b[n + i] = b[i]; b[i] = IN0(i + 1); }
}
static void ShareOut_Ctor(ShareOut* unit) {
    SETCALC(ShareOut_next);
    const int n = (int)unit->mNumInputs - 1;
    float* b = ShareOut_bus(unit, n);
    if (b) for (int i = 0; i < n; ++i) b[i] = b[n + i] = IN0(i + 1);
}
struct ShareIn : public Unit {};
static void ShareIn_read(ShareIn* unit, int offset) {
    const int n = (int)unit->mNumOutputs;
    const float* b = ShareOut_bus(unit, n);
    for (int i = 0; i < n; ++i) OUT0(i) = b ? b[offset + i] : 0.0f;
}
static void ShareIn_next(ShareIn* unit, int) { ShareIn_read(unit, 0); }
static void ShareIn_Ctor(ShareIn* unit) {
    SETCALC(ShareIn_next);
    ShareIn_read(unit, (int)unit->mNumOutputs);   // the block before's
}

PluginLoad(OceanodeAnalog) {
    ft = inTable;
    DefineSimpleUnit(MorphOsc);
    DefineDtorUnit(AnalogFilter);
    DefineDtorUnit(ReaktorComb);
    DefineSimpleUnit(ReaktorMulti4);
    DefineSimpleUnit(ReaktorSVF4);
    DefineDtorUnit(ReaktorColorComb);
    DefineDtorUnit(ReaktorComb2);
    DefineSimpleUnit(PolyCombOsc);
    DefineSimpleUnit(PhaserStages);
    DefineSimpleUnit(PolyCombRing);
    DefineSimpleUnit(PolyCombAM);
    DefineDtorUnit(PolyCombDelta);
    DefineDtorUnit(PolyCombBoxFilter);
    DefineDtorUnit(PolyCombShaper);
    DefineDtorUnit(PolyCombEnd);
    DefineSimpleUnit(OnePoleGate);
    DefineSimpleUnit(ShareOut);
    DefineSimpleUnit(ShareIn);
}
