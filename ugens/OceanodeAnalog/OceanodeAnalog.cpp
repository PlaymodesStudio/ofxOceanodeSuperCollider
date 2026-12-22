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

enum { kFreq, kPm, kSkew, kRound, kPw, kCentered, kSync };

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
};

static void MorphOsc_next(MorphOsc* unit, int inNumSamples);

static inline double morphValue(const MorphOsc* unit, double phi) {
    return shapeAt(unit->warp(frac(phi)), unit->shape.round) * 2.0 - 1.0;
}

// The smallest phase whose warped value reaches `target` (the warp only
// rises, except the one drop narrowing makes, itself a breakpoint)
static double inverseWarp(const Warp& w, double target) {
    const double end = w.windowEnd();
    if (w(end) < target) return -1;
    double lo = 0, hi = end;
    for (int k = 0; k < 48; k++) {
        const double mid = 0.5 * (lo + hi);
        if (w(mid) >= target) hi = mid; else lo = mid;
    }
    return hi;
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
        Warp widthOnly = w;
        // the width stage alone: find where it reaches the threshold
        double lo = 0, hi = w.windowEnd();
        if (w.width(hi) >= w.threshold) {
            for (int k = 0; k < 48; k++) {
                const double mid = 0.5 * (lo + hi);
                if (widthOnly.width(mid) >= w.threshold) hi = mid; else lo = mid;
            }
            cand[n++] = hi;
        }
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
}

// ════════════════════════════════════════════════════════════════════════════
// AnalogFilter
// ════════════════════════════════════════════════════════════════════════════

enum { fIn, fFreq, fRes, fMode, fType, fDrive, fSat, fFeedback };

struct AnalogFilter : public Unit {
    double s1, s2, s3, s4;      // ladder stage states / SVF integrators (stage 1: s1 s2, stage 2: s3 s4)
    double lastOut, fbLow;       // the output (feedback) and its DC block
    double lastFc, g;
    float* line;                 // the comb's delay line (a power of two, >= 0.11 s)
    int lineMask, writePos;
    double damp, dcIn, dcOut;    // the comb's loop low-pass and DC block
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
    SETCALC(AnalogFilter_next);
    AnalogFilter_next(unit, 1);
    unit->s1 = unit->s2 = unit->s3 = unit->s4 = 0;
    unit->lastOut = 0;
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
struct ReaktorComb : public Unit {
    float* line;
    int mask, writePos;
    double lp;
};
static void ReaktorComb_next(ReaktorComb* unit, int inNumSamples);
static inline double rcSat(double x, double L) {
    L = std::max(L, 2e-12);
    const double m = 2.0 * L;
    x = std::clamp(x, -m, m);
    return x * (1.0 - std::fabs(x) / (4.0 * L));
}
static void ReaktorComb_Ctor(ReaktorComb* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.11) + 8) len <<= 1;
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->mask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->writePos = 0;
    unit->lp = 0.0;
    SETCALC(ReaktorComb_next);
    OUT0(0) = 0.0f;
}
static void ReaktorComb_Dtor(ReaktorComb* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}
static void ReaktorComb_next(ReaktorComb* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    if (!unit->line) { for (int i = 0; i < inNumSamples; ++i) out[i] = in[i]; return; }
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    float* b = unit->line;
    const int m = unit->mask;
    int w = unit->writePos;
    const double sr = SAMPLERATE, maxDelay = (double)(m - 4);
    const bool hasDamp = unit->mNumInputs > 6;     // defs built before the input existed
    double lp = unit->lp;
    for (int i = 0; i < inNumSamples; ++i) {
        const double x = in[i];
        const double fc = std::clamp(at(1, i), 1.0, sr * 0.45);
        const double fb = at(2, i), L = at(3, i), mix = std::clamp(at(4, i), 0.0, 1.0), outL = at(5, i);
        const double a = hasDamp ? std::clamp(at(6, i), 0.0, 0.9999) : 0.0;
        const double delay = std::clamp(sr / fc, 2.0, maxDelay);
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
        b[w & m] = (float)y;
        w = (w + 1) & m;
        out[i] = (float)rcSat((1.0 - mix) * x + mix * d, outL);
    }
    unit->lp = lp;
    unit->writePos = w;
}

// ReaktorMulti4: the original PolyComb's filters (Reaktor's Multi/LP 4-Pole): a
// 4-pole ladder (zero-delay feedback, linear), resonance 0..1 -> loop gain 0..4
// (1: self-oscillation), its outputs mixed from the stages (u: the input after
// the loop, y1..y4 the stages). type as PolyComb's filter types:
//   0 LP (4-pole)  1 HP (2-pole)  2 BP (2-pole)  3 notch  4 LP2  5 LP4  6 HP2
//   7 HP4  8 BP2  9 BP4  10 BL4 (1-pole HP, 3-pole LP)  11 notch
// type at audio rate switches per sample (the stages are shared by every type).
struct ReaktorMulti4 : public Unit {
    double s[4];
};
static void ReaktorMulti4_next(ReaktorMulti4* unit, int inNumSamples);
static void ReaktorMulti4_Ctor(ReaktorMulti4* unit) {
    for (double& v : unit->s) v = 0.0;
    SETCALC(ReaktorMulti4_next);
    OUT0(0) = 0.0f;
}
static void ReaktorMulti4_next(ReaktorMulti4* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    const double sr = SAMPLERATE;
    double* s = unit->s;
    for (int i = 0; i < inNumSamples; ++i) {
        const int type = std::clamp((int)at(3, i), 0, 11);   // per sample when audio rate
        const double fc = std::clamp(at(1, i), 10.0, sr * 0.45);
        const double k = 4.0 * std::clamp(at(2, i), 0.0, 0.995);
        const double g = std::tan(M_PI * fc / sr), G = g / (1.0 + g);
        // y4 = G^4 u + S, u = x - k y4
        const double S = G * G * G * (1.0 - G) * s[0] + G * G * (1.0 - G) * s[1] + G * (1.0 - G) * s[2] + (1.0 - G) * s[3];
        const double G4 = G * G * G * G;
        const double u = (in[i] - k * S) / (1.0 + k * G4);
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
        out[i] = (float)o;
    }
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
struct ReaktorColorComb : public Unit {
    float* line;
    int mask, writePos;
    double s1, s2;
};
static void ReaktorColorComb_next(ReaktorColorComb* unit, int inNumSamples);
static void ReaktorColorComb_Ctor(ReaktorColorComb* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.26) + 8) len <<= 1;   // down to 4 Hz
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->mask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->writePos = 0;
    unit->s1 = unit->s2 = 0.0;
    SETCALC(ReaktorColorComb_next);
    OUT0(0) = 0.0f;
}
static void ReaktorColorComb_Dtor(ReaktorColorComb* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}
static void ReaktorColorComb_next(ReaktorColorComb* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    if (!unit->line) { for (int i = 0; i < inNumSamples; ++i) out[i] = in[i]; return; }
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    float* b = unit->line;
    const int m = unit->mask;
    int w = unit->writePos;
    double s1 = unit->s1, s2 = unit->s2;
    const double sr = SAMPLERATE, maxDelay = (double)(m - 4);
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
        double y = in[i] + fb * d;
        if (!std::isfinite(y)) { y = 0.0; s1 = s2 = 0.0; }
        // Cytomic / Simper SVF, low-pass output
        const double g = std::tan(M_PI * fl / sr);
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
struct ReaktorComb2 : public Unit {
    float* line;
    int mask, writePos;
    double s1, s2, sh;
};
static void ReaktorComb2_next(ReaktorComb2* unit, int inNumSamples);
static void ReaktorComb2_Ctor(ReaktorComb2* unit) {
    int len = 1;
    while (len < (int)(SAMPLERATE * 0.26) + 8) len <<= 1;   // down to 4 Hz
    unit->line = (float*)RTAlloc(unit->mWorld, len * sizeof(float));
    unit->mask = unit->line ? len - 1 : 0;
    if (unit->line) std::fill(unit->line, unit->line + len, 0.0f);
    unit->writePos = 0;
    unit->s1 = unit->s2 = unit->sh = 0.0;
    SETCALC(ReaktorComb2_next);
    OUT0(0) = 0.0f;
}
static void ReaktorComb2_Dtor(ReaktorComb2* unit) {
    if (unit->line) RTFree(unit->mWorld, unit->line);
}
static void ReaktorComb2_next(ReaktorComb2* unit, int inNumSamples) {
    const float* in = IN(0);
    float* out = OUT(0);
    if (!unit->line) { for (int i = 0; i < inNumSamples; ++i) out[i] = in[i]; return; }
    auto at = [&](int index, int i) -> double { return INRATE(index) == calc_FullRate ? IN(index)[i] : IN0(index); };
    float* b = unit->line;
    const int m = unit->mask;
    int w = unit->writePos;
    double s1 = unit->s1, s2 = unit->s2, sh = unit->sh;
    const double sr = SAMPLERATE, maxDelay = (double)(m - 4);
    for (int i = 0; i < inNumSamples; ++i) {
        const double fc = std::clamp(at(1, i), 1.0, sr * 0.45);
        const double g = std::clamp(at(2, i), -0.9999, 0.9999);
        const double fl = std::clamp(at(3, i), 10.0, sr * 0.49);
        const double fs = std::clamp(at(4, i), 1.0, sr * 0.45);
        const double shelf = std::pow(10.0, at(5, i) / 20.0) - 1.0;
        const double delay = std::clamp(sr / fc, 2.0, maxDelay);
        const double pos = w - delay;
        const int n0 = (int)std::floor(pos);
        const double t = pos - n0;
        const double y0 = b[(n0 - 1) & m], y1 = b[n0 & m], y2 = b[(n0 + 1) & m], y3 = b[(n0 + 2) & m];
        const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        const double d = ((c3 * t + c2) * t + c1) * t + y1;
        // 2-pole low-pass, Q 0.5 (k = 2), zero-delay state-variable form
        const double gg = std::tan(M_PI * fl / sr);
        const double a1 = 1.0 / (1.0 + gg * (gg + 2.0)), a2 = gg * a1, a3 = gg * a2;
        const double v3 = d - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        // first-order low shelf: v2 + (G - 1) * onepole(v2)
        const double gs = std::tan(M_PI * fs / sr), G = gs / (1.0 + gs);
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
    const bool fAudio = INRATE(1) == calc_FullRate, rAudio = INRATE(2) == calc_FullRate;
    const int sel = std::clamp((int)IN0(3), 0, 5);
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
        out[i] = (float)o;
    }
    // a blown-up state (a resonance at 1 driven hard) starts again from silence
    if (!std::isfinite(lp2) || !std::isfinite(lp1) || std::fabs(lp2) > 1e6) hp1 = bp1 = lp1 = hp2 = bp2 = lp2 = 0.0;
    unit->hp1 = hp1; unit->bp1 = bp1; unit->lp1 = lp1; unit->hp2 = hp2; unit->bp2 = bp2; unit->lp2 = lp2;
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
    for (int i = 0; i < inNumSamples; i++) {
        const double f = inAt(unit, 1, i);
        double x = in[i] + fb * (y / (1.0 + std::fabs(y)));   // soft clip in the loop (slope 1 at 0, bounded)
        for (int k = 0; k < stages; k++) {
            const double g = std::tan(M_PI * clampd(f * mult[k], 5.0, nyq) / SAMPLERATE);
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
    SETCALC(PhaserStages_next);
    PhaserStages_next(unit, 1);
    for (int k = 0; k < 16; k++) unit->s[k] = 0;
    unit->fbPrev = 0;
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
    DefineSimpleUnit(PhaserStages);
}
