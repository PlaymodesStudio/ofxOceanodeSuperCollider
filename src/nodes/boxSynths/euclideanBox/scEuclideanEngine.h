//
//  scEuclideanEngine.h
//  ofxOceanodeSuperCollider
//
//  The euclidean pattern of one track, as pure code: what EuclideanBox plays
//  and what the timeline piano roll's Euclid tab writes as notes
//  (ui/scPianoRollEuclidean.h) come from here, so both follow the same rules.
//
//  A track spreads Hits over Steps (E(k, n)), turned by Rotate; accents and
//  long notes follow euclidean rules of their own, by hit or by step; the
//  pitch walks a scale by Interval within Range; every period (N cycles,
//  bars, beats or steps) it can draw new values from ranges. Positions are
//  ticks (metrobox::TICKS_PER_BEAT per beat) from the start; a step is
//  `stepTicks` long. Every random draw comes from `periodKey(period)`, which
//  the caller gives: the Box's seeds (or its per-pass salt), a clip's take.
//
//  No node, no parameters, no GUI: plain values in, onsets out. Header only.
//

#pragma once

#include "../shared/scEuclid.h"
#include "../metroBox/scMetroBoxEngine.h"     // hashOf, unit, floorDiv, positiveMod64
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace eucbox {

constexpr int MAX_STEPS = 64;
constexpr int TPB = metrobox::TICKS_PER_BEAT;

enum Unit : int { UNIT_CYCLES = 0, UNIT_BARS, UNIT_BEATS, UNIT_STEPS };
enum Advance : int { ADV_OFF = 0, ADV_STEP, ADV_HIT, ADV_ACCENT };
enum Reset : int { RESET_NEVER = 0, RESET_PERIOD, RESET_CYCLE };

struct Division { int ticks; const char* label; };
inline const std::vector<Division>& divisions(){
    static const std::vector<Division> d = {{192, "1 bar"}, {96, "1/2"}, {48, "1/4"}, {24, "1/8"},
                                            {16, "1/8 T"}, {12, "1/16"}, {8, "1/16 T"}, {6, "1/32"}};
    return d;
}
inline const std::vector<std::string>& divisionLabels(){
    static std::vector<std::string> l;
    if(l.empty()) for(const auto& d : divisions()) l.push_back(d.label);
    return l;
}
inline const std::vector<std::string>& unitNames(){
    static const std::vector<std::string> n = {"Cycles", "Bars", "Beats", "Steps"};
    return n;
}
inline const std::vector<std::string>& advanceNames(){ static const std::vector<std::string> n = {"Off", "Every step", "Every hit", "Every accent"}; return n; }
inline const std::vector<std::string>& resetNames(){ static const std::vector<std::string> n = {"Never", "Each period", "Each cycle"}; return n; }
inline int divisionTicks(int division){ return divisions()[std::clamp(division, 0, (int)divisions().size() - 1)].ticks; }

// A track's values (the Box's "T<n> ..." controls, the Euclid tab's settings)
struct Settings {
    int steps = 16, hits = 4, rotate = 0, division = 5, voiceMode = 0;
    int accLen = 8, accents = 0, accRotate = 0, longLen = 8, longHits = 0, longRotate = 0;
    int pitchAdvance = ADV_HIT, interval = 0, range = 8, octave = 0, pitchReset = RESET_NEVER;
    int every = 1, unit = UNIT_BARS, hitsMin = 1, hitsMax = 8, accMin = 0, accMax = 3, longMin = 0, longMax = 2, stepsMin = 8, stepsMax = 16;
    float chance = 1.0f, level = 0.6f, accLevel = 1.0f, gate = 0.5f, longGate = 2.0f, swing = 0.0f, root = 48.0f, rndChance = 1.0f;
    bool restart = false, accByHit = true, longByHit = true, bounce = false;
    bool rndHits = false, rndRotate = false, rndAccents = false, rndAccRotate = false, rndLong = false, rndLongRotate = false, rndSteps = false;
    bool anyRandom() const { return rndHits || rndRotate || rndAccents || rndAccRotate || rndLong || rndLongRotate || rndSteps; }
};

// What a track plays in one period (base values, or the period's draw)
struct Pattern {
    int steps = 16, hits = 4, rotate = 0, accents = 0, accRotate = 0, longHits = 0, longRotate = 0;
    bool randomized = false;
};
// `degree`: the scale degree the walk stands on (0 with Advance off); pitch is it on `scale` from Root
struct Onset { int64_t tick; float amp; int dur; bool accent, isLong; float pitch; int voice; int64_t degree = 0; };
// A step's place: its period, the pattern, the position, and where its period and cycle start
struct StepInfo { int64_t period; Pattern pattern; int pos; int64_t first, cycleStart; };
struct Counters { int64_t steps[3], hits[3]; };       // [never, period, cycle]

// E(k, n): hit at i when (i * k) mod n < k (the first on step 0)
inline bool euclid(int64_t i, int k, int n){ return sceuclid::hit(i, k, n); }
// a step of the pattern (after Rotate) is a hit?
inline bool isHit(const Pattern& p, int64_t pos){ return euclid(pos - p.rotate, p.hits, p.steps); }
// hits among n steps from position a of the pattern
inline int64_t hitsIn(const Pattern& p, int64_t a, int64_t n){
    if(n <= 0 || p.hits <= 0) return 0;
    int64_t count = (n / p.steps) * p.hits;
    for(int64_t k = 0; k < n % p.steps; k++) if(isHit(p, a + k)) count++;
    return count;
}
// accents of a rule E(k, len) among its first n indices (rotated)
inline int64_t ruleCount(int64_t n, int k, int len, int rot){
    if(n <= 0 || k <= 0 || len <= 0) return 0;
    int64_t count = (n / len) * k;
    for(int64_t i = 0; i < n % len; i++) if(euclid(i - rot, k, len)) count++;
    return count;
}
inline int randIn(int a, int b, uint64_t h){
    if(a > b) std::swap(a, b);
    return a + std::min(b - a, (int)(metrobox::unit(h) * (b - a + 1)));
}

// One track, where it plays: its values, the bar, the voices, the scale
// (semitones from Root; empty: semitones), and the key of each period's draws
struct Track {
    const Settings& T;
    double bpb = 4.0;
    int voices = 1;
    const std::vector<float>* scale = nullptr;
    std::function<uint64_t(int64_t)> periodKey;

    int stepTicks() const { return divisionTicks(T.division); }
    int64_t periodTicks() const {
        int64_t u = TPB;
        switch(T.unit){
            case UNIT_CYCLES: u = (int64_t)T.steps * stepTicks(); break;
            case UNIT_BARS:   u = std::max<int64_t>(1, std::llround(bpb * TPB)); break;
            case UNIT_BEATS:  u = TPB; break;
            default:          u = stepTicks(); break;
        }
        return std::max<int64_t>(1, u * std::max(1, T.every));
    }
    Pattern patternAt(int64_t period) const {
        Pattern p;
        p.steps = std::clamp(T.steps, 1, MAX_STEPS);
        p.hits = T.hits;
        p.rotate = T.rotate;
        p.accents = T.accents;
        p.accRotate = T.accRotate;
        p.longHits = T.longHits;
        p.longRotate = T.longRotate;
        if(T.anyRandom()){
            const uint64_t key = periodKey(period);
            auto h = [&](uint64_t salt){ return metrobox::hashOf(key, (uint64_t)period, salt, 0xE0C11Du); };
            if(metrobox::unit(h(1)) < T.rndChance){
                p.randomized = true;
                if(T.rndSteps) p.steps = std::clamp(randIn(T.stepsMin, T.stepsMax, h(2)), 1, MAX_STEPS);
                if(T.rndHits) p.hits = randIn(T.hitsMin, T.hitsMax, h(3));
                if(T.rndRotate) p.rotate = randIn(0, p.steps - 1, h(4));
                if(T.rndAccents) p.accents = randIn(T.accMin, T.accMax, h(5));
                if(T.rndAccRotate) p.accRotate = randIn(0, std::max(0, T.accLen - 1), h(6));
                if(T.rndLong) p.longHits = randIn(T.longMin, T.longMax, h(7));
                if(T.rndLongRotate) p.longRotate = randIn(0, std::max(0, T.longLen - 1), h(8));
            }
        }
        p.hits = std::clamp(p.hits, 0, p.steps);
        p.accents = std::clamp(p.accents, 0, std::max(1, T.accLen));
        p.longHits = std::clamp(p.longHits, 0, std::max(1, T.longLen));
        return p;
    }
    StepInfo stepInfo(int64_t s) const {
        const int st = stepTicks();
        const int64_t pl = periodTicks();
        StepInfo info;
        info.period = metrobox::floorDiv(s * st, pl);
        info.pattern = patternAt(info.period);
        info.first = metrobox::floorDiv(info.period * pl + st - 1, st);   // the period's first step
        const int64_t rel = T.restart ? s - info.first : s;
        info.pos = (int)metrobox::positiveMod64(rel, info.pattern.steps);
        info.cycleStart = s - info.pos;
        return info;
    }
    Counters counters(int64_t s, const StepInfo& info) const {
        const Pattern& p = info.pattern;
        Counters c;
        c.steps[RESET_NEVER] = s;
        c.steps[RESET_PERIOD] = s - info.first;
        c.steps[RESET_CYCLE] = info.pos;
        c.hits[RESET_CYCLE] = hitsIn(p, 0, info.pos);            // hits before it in its cycle
        const int64_t firstPos = T.restart ? 0 : metrobox::positiveMod64(info.first, p.steps);
        c.hits[RESET_PERIOD] = hitsIn(p, firstPos, s - info.first);
        // from the start: exact while the pattern never changes; with random
        // draws (or Restart), counted from the period's start
        if(T.anyRandom() || T.restart) c.hits[RESET_NEVER] = c.hits[RESET_PERIOD];
        else c.hits[RESET_NEVER] = metrobox::floorDiv(s, p.steps) * p.hits + c.hits[RESET_CYCLE];
        return c;
    }
    // the degree `count` advances of the walk stand on
    int64_t walkDegree(int64_t count) const {
        const int R = std::max(1, T.range);
        int64_t d = count * T.interval;
        if(T.bounce && R > 1){
            const int64_t m = metrobox::positiveMod64(d, 2 * (R - 1));
            d = m < R ? m : 2 * (R - 1) - m;
        }else d = metrobox::positiveMod64(d, R);
        return d;
    }
    float degreePitch(int64_t count) const {
        const int64_t d = walkDegree(count);
        static const std::vector<float> none;
        const auto& sc = scale != nullptr ? *scale : none;
        const int n = (int)sc.size();
        const float semis = n == 0 ? (float)d : sc[d % n] + 12.0f * (float)(d / n);
        return std::clamp(T.root + 12.0f * T.octave + semis, 0.0f, 135.0f);
    }
    // Every onset with its tick in [from, to)
    std::vector<Onset> onsets(int64_t from, int64_t to) const {
        std::vector<Onset> out;
        const int st = stepTicks();
        const int swingTicks = (int)std::lround(T.swing * st);
        const int64_t s0 = metrobox::floorDiv(from - swingTicks, st) - 1, s1 = metrobox::floorDiv(to, st) + 1;
        const int V = voices;
        for(int64_t s = s0; s <= s1; s++){
            const int64_t tick = s * st + ((s & 1) ? swingTicks : 0);
            if(tick < from || tick >= to) continue;
            const StepInfo info = stepInfo(s);
            const Pattern& p = info.pattern;
            if(!isHit(p, info.pos)) continue;
            const Counters c = counters(s, info);
            const int reset = std::clamp(T.pitchReset, 0, 2);
            // accents and long notes: their own euclidean rules, by hit or by step
            const int64_t accIdx = T.accByHit ? c.hits[RESET_NEVER] : c.steps[RESET_NEVER];
            const int64_t longIdx = T.longByHit ? c.hits[RESET_NEVER] : c.steps[RESET_NEVER];
            const bool acc = euclid(accIdx - p.accRotate, p.accents, T.accLen);
            const bool lng = euclid(longIdx - p.longRotate, p.longHits, T.longLen);
            if(T.chance < 1.0f){
                const uint64_t h = metrobox::hashOf(periodKey(info.period), (uint64_t)s, 0xC4A2CEu);
                if(metrobox::unit(h) >= T.chance) continue;
            }
            Onset o;
            o.tick = tick;
            o.accent = acc;
            o.isLong = lng;
            o.amp = std::max(0.001f, acc ? T.accLevel : T.level);   // 0 would be "no onset"
            o.dur = std::max(1, (int)std::lround((lng ? T.longGate : T.gate) * st));
            // pitch: the advances before this hit
            int64_t advances = 0;
            switch(T.pitchAdvance){
                case ADV_STEP: advances = c.steps[reset]; break;
                case ADV_HIT: advances = c.hits[reset]; break;
                case ADV_ACCENT: {
                    const int64_t base = T.accByHit ? c.hits[reset] : c.steps[reset];
                    advances = ruleCount(base, p.accents, T.accLen, p.accRotate);
                    break;
                }
                default: break;
            }
            o.degree = T.pitchAdvance == ADV_OFF ? 0 : walkDegree(advances);
            o.pitch = T.pitchAdvance == ADV_OFF ? std::clamp(T.root + 12.0f * T.octave, 0.0f, 135.0f)
                                                : degreePitch(advances);
            o.voice = (T.voiceMode == 1 || V == 1) ? -1 : (int)metrobox::positiveMod64(c.hits[RESET_NEVER], V);
            out.push_back(o);
        }
        return out;
    }
};

}  // namespace eucbox
