#!/usr/bin/env python3
"""EuclideanBox plays what it played before its pattern moved to scEuclideanEngine.h.

The Box's own pattern code as it was in commit 0c14f8a (taken from git, its
ofParameters replaced by plain values) against the shared engine
(src/nodes/boxSynths/euclideanBox/scEuclideanEngine.h, fed as the Box feeds
it): 4000 random tracks (every control, seeded and with per-pass keys), every
onset over 64 beats compared field by field, and periodTicks / stepInfo.
Standard library only (a few seconds). Skipped when git has not that commit.
"""
import re, subprocess, sys, tempfile
from pathlib import Path

ADDON = Path(__file__).resolve().parents[2]
BOX = 'src/nodes/boxSynths/euclideanBox/scEuclideanBox.h'
COMMIT = '0c14f8a'

HARNESS = r'''
#include "scEuclideanEngine.h"
#include <array>
#include <climits>
#include <iostream>
#include <map>
#include <random>
template<typename T> struct P { T v{}; const T& get() const { return v; } operator const T&() const { return v; } };
static float ofClamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
struct Old {
    static constexpr int MAX_TRACKS = 1, MAX_VOICES = 16, MAX_STEPS = 64, TPB = metrobox::TICKS_PER_BEAT;
    static constexpr int64_t NO_CHUNK = INT64_MIN;
    P<int> numVoices, globalSeed; P<std::vector<float>> scale; double bpb = 4.0;
    std::array<std::map<int64_t, int>, MAX_TRACKS> passes; uint64_t sessionSalt = 0x1234ABCDULL;
OLD_REGION
    std::array<Track, MAX_TRACKS> tracks;
};
int main() {
    std::mt19937 rng(7);
    auto I = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
    auto F = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    auto B = [&](int oneIn = 2) { return I(0, oneIn - 1) == 0; };
    long compared = 0;
    for(int trial = 0; trial < 4000; ++trial) {
        Old old; auto& T = old.tracks[0];
        eucbox::Settings s;
#define SET(f, value) { auto v = value; T.f.v = v; s.f = v; }
        SET(steps, I(1, 64)) SET(hits, I(0, 64)) SET(rotate, I(0, 63)) SET(division, I(0, 7)) SET(voiceMode, I(0, 1))
        SET(accLen, I(1, 16)) SET(accents, I(0, 16)) SET(accRotate, I(0, 15)) SET(longLen, I(1, 16)) SET(longHits, I(0, 16)) SET(longRotate, I(0, 15))
        SET(pitchAdvance, I(0, 3)) SET(interval, I(-7, 7)) SET(range, I(1, 16)) SET(octave, I(-2, 2)) SET(pitchReset, I(0, 2))
        SET(every, I(1, 4)) SET(unit, I(0, 3)) SET(hitsMin, I(0, 8)) SET(hitsMax, I(0, 16)) SET(accMin, I(0, 4)) SET(accMax, I(0, 8))
        SET(longMin, I(0, 4)) SET(longMax, I(0, 8)) SET(stepsMin, I(1, 16)) SET(stepsMax, I(1, 32))
        SET(chance, B() ? 1.0f : F(0.0f, 1.0f)) SET(level, F(0.0f, 1.0f)) SET(accLevel, F(0.0f, 1.0f)) SET(gate, F(0.05f, 2.0f)) SET(longGate, F(0.05f, 4.0f))
        SET(swing, B() ? 0.0f : F(0.0f, 0.7f)) SET(root, F(0.0f, 100.0f)) SET(rndChance, F(0.0f, 1.0f))
        SET(restart, B()) SET(accByHit, B()) SET(longByHit, B()) SET(bounce, B())
        SET(rndHits, B(3)) SET(rndRotate, B(3)) SET(rndAccents, B(3)) SET(rndAccRotate, B(3)) SET(rndLong, B(3)) SET(rndLongRotate, B(3)) SET(rndSteps, B(4))
        T.seed.v = B(4) ? 0 : I(1, 99999);
        old.globalSeed.v = B(6) ? 0 : I(1, 99999);
        old.numVoices.v = I(1, 8);
        old.bpb = B() ? 4.0 : 3.0;
        static const std::vector<std::vector<float>> scales = {{}, {0, 2, 4, 5, 7, 9, 11}, {0, 3, 5, 7, 10}, {0, 4, 5, 9}};
        old.scale.v = scales[I(0, 3)];
        for(int k = 0; k < 4; ++k) if(B()) old.passes[0][I(-2, 12)] = I(1, 5);
        const eucbox::Track now{s, old.bpb, old.voices(), &old.scale.v, [&](int64_t period) { return old.periodKey(0, period); }};
        if(old.periodTicks(0) != now.periodTicks() || old.stepTicks(0) != now.stepTicks()) { std::cerr << "FAIL: period or step ticks, trial " << trial << "\n"; return 1; }
        const int64_t from = -4 * 48, to = 64 * 48;
        const auto a = old.onsets(0, from, to);
        const auto b = now.onsets(from, to);
        if(a.size() != b.size()) { std::cerr << "FAIL: " << a.size() << " onsets before, " << b.size() << " now, trial " << trial << "\n"; return 1; }
        for(size_t i = 0; i < a.size(); ++i) {
            if(a[i].tick != b[i].tick || a[i].amp != b[i].amp || a[i].dur != b[i].dur || a[i].accent != b[i].accent || a[i].isLong != b[i].isLong ||
               a[i].pitch != b[i].pitch || a[i].voice != b[i].voice) { std::cerr << "FAIL: onset " << i << " differs, trial " << trial << "\n"; return 1; }
            ++compared;
        }
        for(int64_t step = -8; step < 200; step += 7) {
            const auto x = old.stepInfo(0, step); const auto y = now.stepInfo(step);
            if(x.period != y.period || x.pos != y.pos || x.first != y.first || x.cycleStart != y.cycleStart || x.pattern.steps != y.pattern.steps ||
               x.pattern.hits != y.pattern.hits || x.pattern.rotate != y.pattern.rotate || x.pattern.randomized != y.pattern.randomized) {
                std::cerr << "FAIL: stepInfo, trial " << trial << "\n"; return 1; }
        }
    }
    // The other nodes' own formulas, as they were, against the shared rule (shared/scEuclid.h).
    auto wrap = [](int64_t v, int n) { const int64_t m = v % n; return (int)(m < 0 ? m + n : m); };
    for(int n = 1; n <= 64; ++n) for(int k = 0; k <= 70; ++k) {
        for(int off : {0, 1, 5, 63, -3}) {
            // ArpeggiatorBox (and RhythmBox with off 0): hit j on step floor(j * n / k) + off.
            std::vector<char> before(n, 0);
            const int hits = std::min(k, n);
            for(int j = 0; j < hits; ++j) before[wrap((int64_t)j * n / hits + off, n)] = 1;
            if(before != sceuclid::spread(n, k, off)) { std::cerr << "FAIL: spread " << n << " " << k << " " << off << "\n"; return 1; }
            // MetroBox's pattern (k clamped to n there): step i + rotation.
            const int kk = std::min(k, n);
            for(int i = 0; i < 2 * n; ++i)
                if(((wrap((int64_t)i + off, n) * (int64_t)kk) % n < kk) != sceuclid::hit((int64_t)i + off, kk, n)) { std::cerr << "FAIL: hit\n"; return 1; }
        }
        // MetroBox's accents and PulsarBox's sieve: (i * k) % n < k, k from 1.
        if(k >= 1 && k <= n) for(int i = 0; i < n; ++i)
            if((((int64_t)i * k) % n < k) != sceuclid::hit(i, k, n)) { std::cerr << "FAIL: plain rule\n"; return 1; }
    }
    std::cout << "Shared rule passed: ArpeggiatorBox, RhythmBox, MetroBox and PulsarBox patterns identical for every length to 64.\n";
    std::cout << "EuclideanBox engine passed: " << compared << " onsets of 4000 random tracks identical to the Box's code before.\n";
    return 0;
}
'''


def main():
    shown = subprocess.run(['git', '-C', str(ADDON), 'show', f'{COMMIT}:{BOX}'], capture_output=True, text=True)
    if shown.returncode != 0:
        print(f'SKIP: commit {COMMIT} is not in this repository')
        return 0
    lines = shown.stdout.split('\n')
    a = next(i for i, l in enumerate(lines) if l.strip().startswith('enum Unit : int'))
    b = next(i for i, l in enumerate(lines) if l.strip().startswith('// Note <n>: each voice'))
    region = '\n'.join(lines[a:b])
    # The Box's own state the old code read: plain values here.
    region = region.replace('ofParameter<', 'P<')
    region = re.sub(r'    struct NoteHistoryChunk.*?\n', '', region)
    region = re.sub(r'    std::array<std::array<NoteHistoryChunk.*?\n', '', region)
    region = re.sub(r'    std::string playerDef\(\).*?\n', '', region)
    start = region.index('    void advancePasses(){')
    end = region.index('    // E(k, n)', start)
    region = region[:start] + region[end:]   # (needs the transport: not pattern code)
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / 'main.cpp'
        source.write_text(HARNESS.replace('OLD_REGION', region))
        exe = Path(tmp) / 'test'
        engine = ADDON / 'src/nodes/boxSynths'
        subprocess.run(['clang++', '-std=c++17', '-O1', '-w', '-I' + str(engine / 'euclideanBox'), str(source),
                        str(engine / 'metroBox/scMetroBoxEngine.cpp'), '-o', str(exe)], check=True)
        return subprocess.run([str(exe)]).returncode


if __name__ == '__main__':
    sys.exit(main())
