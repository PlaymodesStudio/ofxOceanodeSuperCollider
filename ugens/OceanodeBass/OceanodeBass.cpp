//
//  OceanodeBass.cpp — BassVoice, an acoustic double bass (DoubleBass's voice).
//
//  BassVoice.ar(freq, gate, ...): one output, the sound radiated by the body.
//
//    finger (pizz) -+                         +-> bridge -> body modes -> out
//                   +-> contact on the string-+
//    bow (arco)    -+   (two polarisations)   +-> nut
//
//  The string is a digital waveguide split at the contact point (where the finger
//  plucks or the bow bows): one delay line runs contact -> nut -> contact (a rigid
//  end), the other contact -> bridge -> contact, where all the losses sit in a
//  one-pole loop filter fitted to two ring times (at the note and at 600 Hz). The
//  pluck is a raised-cosine force as wide as the finger's contact, so a soft,
//  wide finger gives the dark, round jazz pizzicato; where it plucks combs the
//  spectrum. The bow is STK's friction table against the string's motion at the
//  contact, with rosin noise. The vertical polarisation can slap the fingerboard
//  (Buzz: the growl of a hard jazz pluck). The bridge drives a bank of body modes
//  (the air mode near 60 Hz, the wood modes above it, a denser set to 3 kHz),
//  mixed with the bridge's own force by Body.
//
//  Targets, measured on Freesound's CC0 "Standup_Bass_Normal" notes (E1..A3,
//  2026-12-25): fundamental first from B1 up, h2 first below (the body radiates
//  little under 60 Hz); partials -35 dB by 300..500 Hz, -55 dB by 1 kHz; ring
//  times about 8 s low, 3.5 s at 500 Hz, 2 s at 2 kHz.
//
//  The attack (measured on University of Iowa ff pizzicato, 2026-12-25): as the string slips off
//  the finger it snaps (a short sharp pulse, Snap, with the flesh's noise), so the first 15 ms
//  carry 1..12 kHz 10..20 dB above what is left at 40..100 ms; a second, steeper loss in the
//  loop (Hi Loss: ring time at 1.5 kHz) takes those highs away within tens of ms. A big swing
//  stretches the string: the note starts Glide cents sharp and settles over Glide Time
//  (negative: it scoops up into the note, as the jazz notes measured do).
//
//  gate is a level: rising, the finger plucks at that level (Pluck > 0); while up,
//  the bow draws at Bow x the level; falling, the finger mutes the string (Damp s).
//  freq may glide while the gate is up: a slide, no new pluck.
//

#include "SC_PlugIn.h"
#include <cmath>
#include <cstring>
#include <algorithm>

static InterfaceTable* ft;

namespace {

enum In { I_FREQ, I_GATE, I_PLUCK, I_BOW, I_PPOS, I_PWIDTH, I_BFORCE, I_BSPEED, I_BPOS, I_ROSIN,
          I_T60LO, I_T60HI, I_BUZZ, I_BODY, I_BODYSIZE, I_DAMP, I_POL, I_THUMP,
          I_SNAP, I_GLIDE, I_GLIDET, I_HILOSS, I_COUNT };
const double kDefaults[I_COUNT] = {55, 0, 1, 0, 0.42, 3.5, 0.5, 0.5, 0.13, 0.3,
                                   8, 3.5, 0.2, 0.7, 1, 0.25, 1.5, 0.3,
                                   0.5, 20, 0.08, 0.18};

constexpr int NL = 8192;          // each delay line (25 Hz at 96 kHz fits)
constexpr int NBODY = 36;

inline double clip(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline double sat(double x) { const double c = clip(x, -3, 3); return c * (27 + c * c) / (27 + 9 * c * c); }
// phase delay of the one-pole lowpass y = (1-a) x + a y1 at w (samples)
inline double lppd(double a, double w) { return std::atan2(a * std::sin(w), 1 - a * std::cos(w)) / w; }
// d samples behind the write position wp: third-order Lagrange, read between its middle two
// points (a delay of 1..2 past the nearest), where its gain stays at or under 1 (a loop's
// interpolation must not lift any frequency)
inline double rdc(const float* b, int wp, double d) {
    double p = wp - d; while (p < 0) p += NL;
    const int i = int(p); const double x = p - i;
    const int i0 = (i - 1 + NL) % NL, i1 = i % NL, i2 = (i + 1) % NL, i3 = (i + 2) % NL;
    const double y0 = b[i0], y1 = b[i1], y2 = b[i2], y3 = b[i3];
    const double xm1 = x - 1, xm2 = x - 2, xp1 = x + 1;
    return -x * xm1 * xm2 / 6 * y0 + xp1 * xm1 * xm2 / 2 * y1 - xp1 * x * xm2 / 2 * y2 + xp1 * x * xm1 / 6 * y3;
}
inline float clean(double v) { return std::fabs(v) < 1e-18 ? 0.f : float(v); }

// The body: low modes after published double-bass measurements (air mode A0, the
// main wood modes), then a denser set to 3 kHz whose levels fall with frequency.
struct BodyMode { double f, q, g; };
const BodyMode* bodyModes() {
    static BodyMode m[NBODY];
    static bool done = false;
    if (!done) {
        // (broad: a narrow mode between two notes made them 15 dB apart; measured per semitone E1..G3)
        const BodyMode low[] = {{58, 4, 1.0}, {76, 4, 0.9}, {98, 5, 0.9}, {120, 6, 0.8}, {148, 6, 0.7},
                                {182, 7, 0.6}, {224, 8, 0.5}, {268, 8, 0.45}, {320, 9, 0.4}, {380, 9, 0.35},
                                {440, 10, 0.3}, {500, 10, 0.27}};
        const int nl = sizeof(low) / sizeof(low[0]);
        for (int k = 0; k < nl; ++k) m[k] = low[k];
        for (int k = nl; k < NBODY; ++k) {
            const double u = double(k - nl) / (NBODY - nl - 1);
            const double h = std::sin(k * 12.9898 + 4.1) * 43758.5453; const double j = h - std::floor(h);
            const double f = 560 * std::pow(3000.0 / 560, u) * (0.94 + 0.12 * j);
            m[k] = {f, 10 + 6 * j, 0.25 * std::pow(560 / f, 0.6)};
        }
        done = true;
    }
    return m;
}

}  // namespace

struct BassVoice : public Unit {
    float* mem;                 // per polarisation: nut line, bridge line
    float* ln[2]; float* lb[2];
    int w;                      // shared write position
    double lp[2];               // bridge loss filters
    double y[2];                // displacement at the contact (for the fingerboard)
    double prevg, vel, damping, bowEnv;
    int armed, armCount; double armPrev;   // a pluck waits for the gate to settle
    double pt, pw, pamp;        // the pluck pulse: time, width (samples), amount
    double sn, snw, snamp, fnz, fnzlp, glide;   // the snap, the flesh noise, the tension glide
    double h2[2];               // the loop's second, steeper loss (the highs)
    double thump;               // finger noise burst level
    double by1[NBODY], by2[NBODY], bb0[NBODY], ba1[NBODY], ba2[NBODY], bx1, bx2;
    double bsize;
    double dc1, dc2, olp, olp2;
    double hx1, hx2, hy1, hy2;   // the bridge's direct path, high-passed under the air mode
    double last[I_COUNT];
    bool first;
};

static void BassVoice_next(BassVoice* unit, int inNumSamples);

static void setBody(BassVoice* u, double size, double sr) {
    const BodyMode* m = bodyModes();
    for (int k = 0; k < NBODY; ++k) {
        const double f = std::min(m[k].f / size, sr * 0.45);
        const double w = 2 * M_PI * f / sr, al = std::sin(w) / (2 * m[k].q), a0 = 1 + al;
        u->bb0[k] = m[k].g * al / a0;          // bandpass, unit peak gain times g
        u->ba1[k] = -2 * std::cos(w) / a0;
        u->ba2[k] = (1 - al) / a0;
    }
    u->bsize = size;
}

static void BassVoice_Ctor(BassVoice* unit) {
    unit->mem = (float*)RTAlloc(unit->mWorld, sizeof(float) * 4 * NL);
    if (!unit->mem) {
        Print("BassVoice: could not allocate its delay lines\n");
        SETCALC(ft->fClearUnitOutputs); ClearUnitOutputs(unit, 1); return;
    }
    std::memset(unit->mem, 0, sizeof(float) * 4 * NL);
    for (int p = 0; p < 2; ++p) { unit->ln[p] = unit->mem + (2 * p) * NL; unit->lb[p] = unit->mem + (2 * p + 1) * NL; unit->lp[p] = unit->y[p] = 0; }
    unit->w = 0;
    unit->prevg = 0; unit->vel = 0; unit->damping = 0; unit->bowEnv = 0;
    unit->armed = 0; unit->armCount = 0; unit->armPrev = 0;
    unit->pt = 1e9; unit->pw = 100; unit->pamp = 0; unit->thump = 0;
    unit->sn = 1e9; unit->snw = 10; unit->snamp = 0; unit->fnz = unit->fnzlp = 0; unit->glide = 0;
    unit->h2[0] = unit->h2[1] = 0;
    for (int k = 0; k < NBODY; ++k) unit->by1[k] = unit->by2[k] = 0;
    unit->bx1 = unit->bx2 = 0; unit->bsize = -1;
    unit->dc1 = unit->dc2 = unit->olp = unit->olp2 = 0;
    unit->hx1 = unit->hx2 = unit->hy1 = unit->hy2 = 0;
    unit->first = true;
    SETCALC(BassVoice_next);
    OUT0(0) = 0;
}

static void BassVoice_Dtor(BassVoice* unit) { if (unit->mem) RTFree(unit->mWorld, unit->mem); }

static void BassVoice_next(BassVoice* u, int n) {
    BassVoice* unit = u;
    const double sr = SAMPLERATE;
    RGET
    auto rnd2 = [&]() { return double(frand2(s1, s2, s3)); };
    const int nin = int(unit->mNumInputs);
    double cur[I_COUNT];
    for (int p = 0; p < I_COUNT; ++p) cur[p] = p < nin ? double(IN0(p)) : kDefaults[p];
    if (u->first) { std::copy(cur, cur + I_COUNT, u->last); u->first = false; }
    const bool gateAr = INRATE(I_GATE) == calc_FullRate;
    const bool freqAr = INRATE(I_FREQ) == calc_FullRate;

    // ── block ──
    const double size = clip(cur[I_BODYSIZE], 0.5, 2);
    if (std::fabs(size - u->bsize) > 1e-6) setBody(u, size, sr);
    const double body = clip(cur[I_BODY], 0, 1);
    const double buzz = clip(cur[I_BUZZ], 0, 1);
    const double pluck = clip(cur[I_PLUCK], 0, 1), bow = clip(cur[I_BOW], 0, 1);
    const double rosin = clip(cur[I_ROSIN], 0, 1);
    // STK's bow table at the pluck's scale: the bow velocity / kBow (a bowed note as loud as a
    // plucked one) and the table's slope x 6, the fastest-speaking of those tried (measured: full
    // level after 0.25 s on D3, 0.5 s on A1; a real bass also speaks slowly in the low register)
    constexpr double kBow = 24;
    const double slope = std::max(5 - 4.5 * clip(cur[I_BFORCE], 0, 1), 0.3) * 6;
    const double vbowMax = (0.03 + 0.25 * clip(cur[I_BSPEED], 0, 1)) / kBow;
    const double polc = std::pow(2, clip(cur[I_POL], 0, 20) / 1200);
    const double thumpAmt = clip(cur[I_THUMP], 0, 1);
    const double dampT = std::max(cur[I_DAMP], 0.01);
    const double bowAtk = std::exp(-1 / (0.06 * sr)), bowRel = std::exp(-1 / (0.03 * sr));
    const double outLp = std::exp(-2 * M_PI * 2500 / sr), outLp2 = std::exp(-2 * M_PI * 6000 / sr);
    const double dcC = 1 - 2 * M_PI * 20 / sr;
    const double snap = clip(cur[I_SNAP], 0, 1);
    const double glideAmt = clip(cur[I_GLIDE], -100, 100) * (M_LN2 / 1200);   // cents, as a ratio - 1
    const double glideD = std::exp(-1 / (std::max(cur[I_GLIDET], 0.005) * sr));
    const double fnzC = 1 - std::exp(-2 * M_PI * 1000 / sr), fnzD = std::exp(-1 / (0.008 * sr));
    // a body radiates little below its air mode: the bridge's own force is high-passed there (Butterworth)
    double hb0, hb1, hb2, ha1, ha2;
    {
        const double w = 2 * M_PI * 65 / size / sr, al = std::sin(w) / (2 * 0.7071), a0 = 1 + al, c = std::cos(w);
        hb0 = (1 + c) / 2 / a0; hb1 = -(1 + c) / a0; hb2 = hb0; ha1 = -2 * c / a0; ha2 = (1 - al) / a0;
    }

    // the loop filter of each polarisation, fitted to the two ring times at this note
    double a[2], g0[2], L[2], xc[2], b2[2];
    const double t3 = clip(cur[I_HILOSS], 0.02, 20);
    const double f0 = clip(cur[I_FREQ], 20, sr * 0.2);
    const double t1 = std::max(cur[I_T60LO], 0.05), t2 = clip(cur[I_T60HI], 0.02, t1);
    for (int p = 0; p < 2; ++p) {
        const double f = p ? f0 * polc : f0;
        const double tl = p ? t1 * 0.75 : t1, th = p ? t2 * 0.75 : t2;
        const double N = sr / f;
        const double w1 = 2 * M_PI * f / sr, fh = std::max(600.0, 4 * f), w2 = 2 * M_PI * std::min(fh, sr * 0.4) / sr;
        // per-period gains at the note and at fh: |H| = g0 (1 - a) / |1 - a e^-jw|
        const double gl = std::pow(0.001, N / (sr * tl)), gh = std::pow(0.001, N / (sr * th));
        const double R = (gh / gl) * (gh / gl), c1 = std::cos(w1), c2 = std::cos(w2);
        double aa = 0;
        if (R < 0.999999) {
            // (R - 1) a^2 + 2 (c1 - R c2) a + (R - 1) = 0, the root in (0, 1)
            const double A = R - 1, B = 2 * (c1 - R * c2);
            const double disc = B * B - 4 * A * A;
            if (disc >= 0) { aa = (-B + std::sqrt(disc)) / (2 * A); if (aa < 0 || aa >= 1) aa = (-B - std::sqrt(disc)) / (2 * A); }
            aa = clip(aa, 0, 0.95);
        }
        a[p] = aa;
        // the second loss: a one-pole whose cut makes 1.5 kHz ring Hi Loss s (when the first one
        // leaves it ringing longer); |Hb|^2 = (1-b)^2 / (1 - 2 b c + b^2) = gx^2
        double bb = 0;
        {
            const double w3 = 2 * M_PI * std::min(1500.0, sr * 0.4) / sr, c3 = std::cos(w3);
            const double g3 = std::pow(0.001, N / (sr * (p ? t3 * 0.75 : t3)));
            const double m3 = gl / ((1 - aa) / std::sqrt(1 - 2 * aa * c1 + aa * aa)) * (1 - aa) / std::sqrt(1 - 2 * aa * c3 + aa * aa);
            const double gx = g3 / std::max(m3, 1e-9);
            if (gx < 0.999999) {
                const double G = gx * gx, A = 1 - G, B = 1 - G * c3;
                bb = clip((B - std::sqrt(std::max(B * B - A * A, 0.0))) / A, 0, 0.95);
            }
        }
        b2[p] = bb;
        const double mag1 = (1 - aa) / std::sqrt(1 - 2 * aa * c1 + aa * aa) * (1 - bb) / std::sqrt(1 - 2 * bb * c1 + bb * bb);
        g0[p] = std::min(gl / mag1, 0.99999);
        // the contact: plucked at Pluck Pos, bowed at Bow Pos (when bowing)
        const double x = clip(bow > 0.001 ? cur[I_BPOS] : cur[I_PPOS], 0.02, 0.5);
        xc[p] = x;
        L[p] = N - lppd(aa, w1) - lppd(bb, w1);
    }

    // ── samples ──
    float* out = OUT(0);
    const double dfreq = (cur[I_FREQ] - u->last[I_FREQ]) / n;
    double fr = u->last[I_FREQ];
    for (int i = 0; i < n; ++i) {
        fr += dfreq;
        const double g = gateAr ? IN(I_GATE)[i] : cur[I_GATE];
        const double fi = freqAr ? IN(I_FREQ)[i] : fr;
        const double tune = clip(fi, 20, sr * 0.2) / f0;     // a glide inside the block

        // the gate: a rising edge arms the finger, which plucks once the gate has settled
        // (an Oceanode level ramps over a block, from 0), at that level; falling, the finger mutes
        if (g > 0.0001 && u->prevg <= 0.0001) { u->armed = 1; u->armCount = 0; u->vel = g; u->damping = 0; }
        if (u->armed) {
            if (std::fabs(g - u->armPrev) > 1e-7 && u->armCount < 128) ++u->armCount;
            else {
                u->armed = 0;
                if (pluck > 0 && g > 0.0001) {
                    // (Finger is its width at A2; the thick low strings take a wider, darker pluck: measured)
                    u->pt = 0; u->pw = std::max(clip(cur[I_PWIDTH], 0.3, 20) * std::pow(110 / f0, 0.6) * 0.001 * sr * (1.15 - 0.3 * g), 4.0);
                    u->pamp = pluck * g; u->thump = thumpAmt * g;
                    u->glide = g * g;                  // the swing's stretch (its square)
                    u->sn = -1;                        // the snap waits for the release
                }
            }
        }
        u->armPrev = g;
        if (g > 0.0001 && g > u->vel) u->vel = g;   // a level settling over a block
        const bool on = g > 0.0001;
        u->prevg = g;
        u->damping += ((on ? 0.0 : 1.0) - u->damping) * 0.002;
        u->bowEnv = (on ? bow * u->vel : 0.0) + (on ? bowAtk : bowRel) * (u->bowEnv - (on ? bow * u->vel : 0.0));

        // the finger's force: a raised cosine as wide as the contact, unit area
        double fp = 0;
        if (u->pt < u->pw) {
            fp = u->pamp * (1 - std::cos(2 * M_PI * u->pt / u->pw)) / u->pw * 2.5;
            u->pt += 1;
            // released: the string slips off the fingertip (a 0.1..0.4 ms snap) and the flesh rubs
            if (u->pt >= u->pw && u->sn < 0 && snap > 0) {
                u->sn = 0; u->snw = std::max((0.0001 + 0.0003 * (1 - snap)) * sr, 2.0);
                // (a harder pluck snaps relatively brighter: the snap goes with the level squared)
                u->snamp = snap * u->pamp * std::min(u->vel * 1.25, 1.25); u->fnz = snap * u->pamp * std::min(u->vel * 1.25, 1.25);
            }
        }
        if (u->sn >= 0 && u->sn < u->snw) {
            fp += u->snamp * std::sin(M_PI * u->sn / u->snw) * (M_PI / (2 * u->snw)) * 0.9;
            u->sn += 1;
        }
        const double noise = rnd2();
        u->thump *= 0.9985;
        // the flesh's noise, above 1 kHz, about 10 ms
        u->fnzlp += (noise - u->fnzlp) * fnzC;
        fp += (noise - u->fnzlp) * u->fnz * 0.04;
        u->fnz *= fnzD;
        const double gtune = 1 + glideAmt * u->glide;
        u->glide *= glideD;
        // the bow's velocity, with the rosin's grain
        const double vb = vbowMax * u->bowEnv * (1 + rosin * 0.35 * noise);

        double bridgeSum = 0;
        for (int p = 0; p < 2; ++p) {
            const double Lp = L[p] / (tune * gtune);
            const double Lb = std::max(xc[p] * Lp, 2.0), Ln = std::max(Lp - Lb, 2.0);
            // waves arriving at the contact: from the nut (inverted at the rigid end), from the bridge (through the loop filter)
            const double vn = -rdc(u->ln[p], u->w, Ln);
            const double braw = rdc(u->lb[p], u->w, Lb);
            u->lp[p] = (1 - a[p]) * braw + a[p] * u->lp[p];
            u->h2[p] = (1 - b2[p]) * u->lp[p] + b2[p] * u->h2[p];
            // the finger muting after release: the loop gain falls to ring Damp s
            // (not damped, the gate held: gl is g0 whatever gd is, so its pow is left out)
            const double gd = u->damping == 0.0 ? 1.0 : std::pow(0.001, Lp / (sr * dampT));
            const double gl = g0[p] * (1 - u->damping * (1 - gd));
            const double vbr = -gl * u->h2[p];
            const double vs = vn + vbr;                        // string velocity at the contact

            // excitation at the contact: the finger (split by polarisation: 70 % across, 30 % towards the board)
            double inj = fp * (p ? 0.55 : 0.83);
            if (u->bowEnv > 1e-5) {
                const double dv = vb - vs;
                const double tbl = std::min(std::pow(std::fabs(dv * slope) + 0.75, -4.0), 1.0);
                inj += dv * tbl * (p ? 0.1 : 1.0);   // (the bow moves across: mostly the horizontal polarisation)
            }
            // the fingerboard: the vertical polarisation's swing towards it is stopped (a slap, the growl)
            u->y[p] = u->y[p] * 0.9995 + vs * 0.05;
            // (one-sided and dissipative: past the board it only resists moving further in, so it
            // rattles and can never add energy; the board sits where a hard pluck reaches)
            if (p == 1 && buzz > 0) {
                const double th = 0.11 * (1.05 - buzz);
                if (u->y[p] < -th && vs < 0) inj -= vs * 0.8 * buzz;
            }
            u->ln[p][u->w] = clean(sat(vbr + inj));
            u->lb[p][u->w] = clean(sat(vn + inj));
            // the bridge feels the wave arriving from the contact
            bridgeSum += braw * (p ? 0.6 : 1.0);   // (the wave arriving: the snap's highs still in it)
        }
        if (++u->w >= NL) u->w = 0;

        // the body: its modes, driven by the bridge, and the bridge itself
        const double xb = bridgeSum + u->thump * noise * 0.02;
        double yb = 0;
        for (int k = 0; k < NBODY; ++k) {
            const double ym = u->bb0[k] * (xb - u->bx2) - u->ba1[k] * u->by1[k] - u->ba2[k] * u->by2[k];
            u->by2[k] = u->by1[k]; u->by1[k] = ym; yb += ym;
        }
        u->bx2 = u->bx1; u->bx1 = xb;
        const double hp = hb0 * xb + hb1 * u->hx1 + hb2 * u->hx2 - ha1 * u->hy1 - ha2 * u->hy2;
        u->hx2 = u->hx1; u->hx1 = xb; u->hy2 = u->hy1; u->hy1 = hp;
        double o = body * yb * 6 + (1 - body) * hp;
        // what the bridge passes on: dark above 2.5 kHz, more so above 6 kHz; no DC
        u->olp = (1 - outLp) * o + outLp * u->olp;
        u->olp2 = (1 - outLp2) * u->olp + outLp2 * u->olp2;
        const double d = u->olp2 - u->dc1 + dcC * u->dc2; u->dc1 = u->olp2; u->dc2 = d;
        double s = d * 6;   // (a full pluck peaks near 0.5: headroom under the soft clip)
        if (!std::isfinite(s) || std::fabs(s) > 100) {
            std::memset(u->mem, 0, sizeof(float) * 4 * NL);
            for (int k = 0; k < NBODY; ++k) u->by1[k] = u->by2[k] = 0;
            u->lp[0] = u->lp[1] = u->y[0] = u->y[1] = u->olp = u->olp2 = u->dc1 = u->dc2 = 0;
            u->h2[0] = u->h2[1] = 0;
            u->hx1 = u->hx2 = u->hy1 = u->hy2 = 0; s = 0;
        }
        out[i] = float(sat(s));
    }
    std::copy(cur, cur + I_COUNT, u->last);
    RPUT
}

PluginLoad(OceanodeBass) {
    ft = inTable;
    DefineDtorUnit(BassVoice);
}
