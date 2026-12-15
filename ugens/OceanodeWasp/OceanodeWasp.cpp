// WaspBox. One unit per piano voice. Tables are generated at plugin load,
// with no DLL, samples, heap allocation or locks in the audio callback.
#include "SC_PlugIn.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <new>
static InterfaceTable *ft;
namespace {
constexpr int N = 2048;
using Table = float[N + 1];
Table saw[10], squareWave[10], sineWave, noise;
struct Coeff {
    float pole, feedback, g, hp, bp, b1, b2, notch, n1, n2;
};
Coeff banks[4][1024];
constexpr int rates[] = {44100, 48000, 88200, 96000};
float clamp1(float x) { return std::clamp(x, 0.f, 1.f); }
float sq(float x) { return x * x; }
Coeff makeCoeff(int i, double sr) {
    double f = sr / pi * atan(pi * 45 * exp(.0065 * i) / sr);
    double r = f / sr, p = 1.8 * r - .8 * r * r, w = 2 * pi * r;
    double z = w * w + 4 + .3 * w;
    double a = 2 * pi * 10 * pow(4000., i / 1024.) / sr;
    double s = 2.5 * sin(a), d = 1 / (1 + s);
    return {float(p),
            float(.85 * exp(1.386249 * (1 - p))),
            float(w / (w + 2)),
            float(2 / (2 + w)),
            float(.3 * w / z),
            float((2 * w * w - 8) / z),
            float((w * w + 4 - .3 * w) / z),
            float(d),
            float(-2 * cos(a) * d),
            float((1 - s) * d)};
}
void initialize() {
    uint32_t random = 1;
    for (int i = 0; i <= N; i++) {
        double t = 2 * pi * i / N;
        sineWave[i] = .999 * sin(t);
        random = random * 214013u + 2531011u;
        noise[i] = (32767 - int(((random >> 16) & 32767) * 65535u / 32768u)) / 32768.f;
        // Fourier saw and odd-harmonic sub, one band per octave.
        double a = 0, b = 0;
        for (int k = 1; k <= 1024; k++) {
            double v = -.50511 * sin(k * t) / k;
            a += v;
            if (k & 1)
                b += v;
            if (k >= 2 && !(k & (k - 1))) {
                int band = 10 - int(std::log2(k));
                saw[band][i] = a;
                squareWave[band][i] = b;
            }
        }
    }
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 1024; i++)
            banks[j][i] = makeCoeff(i, rates[j]);
}
int band(float freq, float sr) {
    int i = 0;
    while (i < 9 && int(freq) > int(sr / 2) / (1024 >> i))
        ++i;
    return i;
}
float read(const float *table, uint32_t ph) {
    unsigned k = ph >> 21;
    return table[k] + (table[k + 1] - table[k]) * ((ph >> 13 & 255) * (1.f / 256));
}
struct Envelope {
    float level = 0;
    int stage = 0;
    float tick(const float *c, bool held) {
        float out = level;
        if (!held)
            level *= c[3];
        else if (stage == 0) {
            level = 1 - (1 - level) * c[0];
            if (level >= .9f)
                stage = 1;
        } else if (stage == 1) {
            level *= c[1];
            if (level <= c[2])
                stage = 2;
        }
        return out;
    }
};
struct Biquad {
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    float run(float x, float b, float a1, float a2, bool notch = false, float limit = 4) {
        float y = (notch ? b * (x + x2) + a1 * x1 : b * (x - x2)) - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        return y1 = std::clamp(y, -limit, limit);
    }
};
struct Filter {
    float prev[4] = {}, state[4] = {};
    Biquad res[2], pair[2];
    float run(float x, int mode, float q, const Coeff &c, const Coeff &half) {
        float p = c.g;
        int stages = 4;
        if (mode == 2) {
            x -= q * c.feedback * state[3];
            p = c.pole;
        }
        float extra = 0;
        if (mode != 2 && q > 0) {
            extra = res[0].run(x, c.bp, c.b1, c.b2, false, mode == 5 ? .17f : .15f);
            extra = res[1].run(extra, c.bp, c.b1, c.b2, false, mode >= 4 ? .16f : .14f);
        }
        if (mode == 1 || mode == 3) {
            x = pair[0].run(x, c.notch, c.n1, c.n2, true);
            if (mode == 3)
                x = pair[1].run(x, half.notch, half.n1, half.n2, true);
            stages = mode == 1 ? 2 : 0;
        } else if (mode == 4) {
            float w = 2 * c.g / (1 - c.g), d = w * w + 2 * w + 4;
            for (auto &b : pair)
                x = b.run(x, 2 * w / d, (2 * w * w - 8) / d, (w * w - 2 * w + 4) / d);
            stages = 0;
        }
        for (int j = 0; j < stages; j++) {
            float y = mode == 5 ? c.hp * (x - prev[j]) + (2 * c.hp - 1) * state[j]
                                : p * (x + prev[j]) + (1 - 2 * p) * state[j];
            prev[j] = x;
            state[j] = x = std::clamp(y, -4.f, 4.f);
        }
        if (mode == 2) {
            x = std::clamp(x, -2.f, 2.f);
            return 2 * (state[3] = x - x * x * x / 6);
        }
        return (1.5f - q) * x + 10 * q * extra;
    }
};
struct Voice {
    uint32_t ph[3] = {}, lfo[2] = {};
    uint32_t last[3] = {}; // phase steps of the last block, for the dual slip
    Envelope amp, env;
    Filter filter;
    float hx[2] = {}, hy[2] = {}, tx = 0, ty = 0;
};
struct Engine {
    Voice voice[2];
    bool pressed = false, active = false;
    float velocity = 0, noteCut = 0, noteRes = 0;
    uint32_t freePhase[2] = {};
    const Coeff *bank = nullptr;
};
float mod(int shape, uint32_t phase) {
    switch (shape) {
    case 0:
        return 1.f - float(phase) * (1.f / 2147483648.f);
    case 1:
        return phase < 0x80000000u ? -.916f : .916f;
    case 2:
        return sineWave[phase >> 21];
    default:
        return noise[phase >> 21];
    }
}
} // namespace
struct WaspVoice : Unit {
    Engine engine;
};
static void WaspVoice_next(WaspVoice *unit, int count) {
    auto &e = unit->engine;
    // Two outputs: the dual voices, one each. A single voice goes to both.
    float *out = OUT(0), *out2 = OUT(1);
    float gate = IN0(0), sr = SAMPLERATE;
    const bool held = gate > 0;
    // Skip oscillator, filter and envelope setup on idle channels.
    if (!held && !e.active) {
        for (int j = 0; j < 2; j++) {
            float speed = std::clamp(IN0(30 + j * 6), 0.f, 128.f);
            float hz = IN0(31 + j * 6) ? std::clamp(IN0(43), 10.f, 400.f) / 60 * (1 << int(speed / 10)) / 32.f
                                       : .1f * std::exp2(.07785769f * speed);
            e.freePhase[j] += uint32_t(std::min(4294967295., hz * 4294967296. / sr)) * count;
        }
        ClearUnitOutputs(unit, count);
        return;
    }
    float u[41];
    for (int j = 0; j < 41; j++)
        u[j] = std::clamp(std::round(IN0(2 + j)), 0.f, j == 22 ? 512.f : 128.f);
    float bpm = std::clamp(IN0(43), 10.f, 400.f);
    uint32_t step[2];
    double scale = 4294967296. / sr;
    for (int j = 0; j < 2; j++) {
        int i = 25 + j * 6;
        float rate =
            u[i + 4] ? bpm / 60 * (1 << int(u[i + 3] / 10)) / 32.f : .1f * std::exp2(.07785769f * u[i + 3]);
        step[j] = uint32_t(std::min(4294967295., rate * scale));
        if (held && !e.pressed) {
            for (auto &v : e.voice)
                v.lfo[j] = u[i + 5] ? 0 : e.freePhase[j];
        }
        e.freePhase[j] += step[j] * count;
    }
    if (held && !e.pressed) {
        e.active = true;
        e.velocity = gate;
        for (auto &v : e.voice) {
            v.amp.stage = v.env.stage = 0;
        }
    }
    // The note's own cutoff and resonance are read while the key is down, as
    // Wasp_Eng reads its voice levels: a slide in the piano roll moves them.
    // They stay where they were through the release.
    if (held) {
        e.velocity = gate; // the gate is a level: a slide may move it too
        e.noteCut = IN0(44);
        e.noteRes = IN0(45);
    }
    e.pressed = held;
    std::fill_n(out, count, 0.f);
    std::fill_n(out2, count, 0.f);
    if (!e.active)
        return;
    float midi = std::clamp(IN0(1), 0.f, 127.f);
    float adsr[8];
    for (int i = 0; i < 8; i++) {
        float x = u[12 + i] / 128;
        adsr[i] = (i % 4 == 2) ? x * x : float(std::exp(-1151.2925465 / (sr * std::exp2(13.28771238 * x))));
    }
    const int mode = std::clamp(int(u[21]), 0, 5);
    float base = 1250.f * clamp1((u[22] + e.noteCut) / 512.f) + (u[20] ? 6.25f * int(midi - 60) : 0);
    float q = clamp1((u[23] + e.noteRes) / 128);
    float gain = 1 + 50 * std::pow(u[38] / 128, 3.f);
    float boost = std::pow(10.f, u[39] / 128 - .5f), w = 2 * pi * 2000 / sr;
    float den = w + 2 / std::min(1.f, boost);
    float t0 = (w + 2 * std::max(1.f, boost)) / den, t1 = (w - 2 * std::max(1.f, boost)) / den,
          t2 = (w - 2 / std::min(1.f, boost)) / den;
    float hp[2] = {float(1 / (1 + pi * (u[37] ? 100 : 20) / sr)),
                   float(1 / (1 + pi * (u[37] ? 50 : 15) / sr))};
    const float depth1 = sq(u[27] / 128), depth2 = sq(u[33] / 128);
    // Dual mirrors both fine tunings. At zero detune the two paths coincide.
    // Keep the second state synchronized so a later fine edit can split them.
    const bool unison = u[40] && u[2] == 64 && u[5] == 64 && e.voice[0].ph[0] == e.voice[1].ph[0] &&
                        e.voice[0].ph[1] == e.voice[1].ph[1] && e.voice[0].ph[2] == e.voice[1].ph[2] &&
                        e.voice[0].amp.level == e.voice[1].amp.level;
    const int voices = u[40] && !unison ? 2 : 1;
    if (voices == 2 && !e.voice[1].amp.level && e.voice[0].amp.level > 0)
        e.voice[1] = e.voice[0];
    for (int j = 0; j < voices; j++) {
        auto &v = e.voice[j];
        double hz[2];
        const float *tab[3];
        for (int k = 0; k < 2; k++) {
            float key =
                midi + (int(u[k * 3 + 1] * 72 / 128) - 36) + (u[k * 3 + 2] - 64) * (j ? -1.f : 1.f) / 128;
            hz[k] = 440 * std::exp2((std::clamp(key, 12.f, 131.99f) - 69.) / 12.);
            tab[k] = u[k * 3] == 3 ? noise : u[k * 3] == 2 ? sineWave : saw[band(hz[k], sr)];
        }
        tab[2] = u[6] ? squareWave[band(hz[0] * .5, sr)] : saw[band(hz[0] * .5, sr)];
        uint32_t delta[2] = {}, shift = 0;
        float fade = 0;
        Coeff fallback{}, half{};
        int last = -1;
        for (int i = 0; i < count; i++) {
            float a = depth1 ? mod(int(u[25]), v.lfo[0]) * depth1 : 0;
            float b = depth2 ? mod(int(u[31]), v.lfo[1]) * depth2 : 0;
            v.lfo[0] += step[0];
            v.lfo[1] += step[1];
            if (!(i & 15)) {
                double ratio = scale * (u[26] == 0 ? 1 + a : 1);
                delta[0] = uint32_t(std::min(4294967295., hz[0] * ratio * (u[32] == 0 ? 1 + b : 1)));
                delta[1] = uint32_t(std::min(4294967295., hz[1] * ratio));
                shift = uint32_t(8388608u * std::max(1, 256 - int(2 * u[9] + (u[26] == 2 ? 128 * a : 0))));
                fade = clamp1(u[8] / 128 + (u[32] == 1 ? .5f * b : 0));
            }
            float x = read(tab[0], v.ph[0]), y = read(tab[1], v.ph[1]);
            if (u[0] == 1)
                x -= read(tab[0], v.ph[0] + shift);
            if (u[3] == 1)
                y -= read(tab[1], v.ph[1] + shift);
            v.ph[0] += delta[0];
            v.ph[1] +=
                u[10] ? uint32_t(std::clamp(delta[1] * (1. + x * u[10] / 32.), 1., 4294967295.)) : delta[1];
            x = u[11] ? x * y : x + (y - x) * fade;
            if (u[7])
                x += read(tab[2], v.ph[2]) * u[7] / 128;
            v.ph[2] += delta[0] >> 1;
            float fe = v.env.tick(adsr + 4, held);
            int index = std::clamp(int(base + (fe - .5f) * 8 * u[24] + (u[26] == 1 ? 1024 * a : 0)), 1, 1023);
            if (!e.bank && last != index) {
                fallback = makeCoeff(index, sr);
                if (mode == 3)
                    half = makeCoeff(index / 2, sr);
                last = index;
            }
            x = v.filter.run(x, mode, q, e.bank ? e.bank[index] : fallback,
                             e.bank ? e.bank[index / 2] : half);
            for (int k = 0; k < 2; k++) {
                float h = hp[k] * (x - v.hx[k]) + (2 * hp[k] - 1) * v.hy[k];
                v.hx[k] = x;
                v.hy[k] = x = h;
            }
            x *= v.amp.tick(adsr, held) * (u[32] == 2 ? 1 + b : 1);
            if (u[37]) {
                float z = 1 - clamp1(std::abs(x) * gain);
                x = std::copysign(1 - sq(sq(z)), x);
                v.ty = t0 * x + t1 * v.tx - t2 * v.ty;
                v.tx = x;
                x = .5f * v.ty;
            }
            x *= e.velocity;
            if (voices == 2)
                (j ? out2 : out)[i] = x;
            else
                out[i] = out2[i] = unison ? x : .5f * x; // (the two sum as before)
        }
        v.last[0] = delta[0];
        v.last[1] = delta[1];
        v.last[2] = delta[0] >> 1;
    }
    if (unison)
        e.voice[1] = e.voice[0];
    if (!held && e.voice[0].amp.level < 1.e-7f) {
        e.active = false;
        // Keep phase for independent oscillators. Start fresh FM carriers together.
        // Dual: Wasp_Eng runs one of the two voices for one host block more
        // than the other after every note, so their oscillators slip apart by
        // that block at the note's pitch and the next note sounds combed.
        // Measured on the DLL at block sizes 256 and 600; 256 is used here.
        const bool slip = u[40] != 0;
        for (int j = 0; j < 2; j++) {
            auto &v = e.voice[j];
            uint32_t ph[3] = {v.ph[0], v.ph[1], v.ph[2]};
            if (j == 0 && slip)
                for (int k = 0; k < 3; k++)
                    ph[k] += 256u * v.last[k];
            v = Voice{};
            if (!u[10])
                std::copy(ph, ph + 3, v.ph);
        }
    }
}
static void WaspVoice_Ctor(WaspVoice *unit) {
    new (&unit->engine) Engine{};
    for (int i = 0; i < 4; i++)
        if (SAMPLERATE == rates[i])
            unit->engine.bank = banks[i];
    SETCALC(WaspVoice_next);
    ClearUnitOutputs(unit, 1);
}
PluginLoad(OceanodeWasp) {
    ft = inTable;
    initialize();
    DefineSimpleUnit(WaspVoice);
}
