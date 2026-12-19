//
//  scHarmonyBoxEngine.h
//  ofxOceanodeSuperCollider
//
//  HarmonyBox's engine, free of openFrameworks so tools/harmonybox_test can
//  build it alone. It makes a bank of chords that work together; the node
//  plays one of them per Index.
//
//  • Chords: a root, intervals above it (extensions keep their octave: 14 is
//    a ninth, so voicing knows what to keep) and an optional slash bass.
//    Symbols parse and print ("Dm9", "F/C", "G7alt", "D(2,4,5)").
//  • Styles propose candidate progressions (seeded):
//      Functional   Markov walk over the degrees, secondary dominants and
//                   borrowed chords with Color
//      Jazz         phrases of the vocabulary (ii-V-I, turnarounds, diminished
//                   passing, backdoor, Lady Bird, Coltrane, chromatic ii-Vs,
//                   tritone chains, modal planing...) chained, keys moving
//                   with Color, a turnaround back to the first chord
//      Glass        a short cell (i-VI, i-bVII-bVI-V...) repeated with one
//                   change per pass, pedal bass and inversions
//      Reich        a modal field of seconds and fourths over a moving bass
//      Neo-Riemann  P / L / R walks (N, S, H with Color)
//      Neo-Soul     ninths and elevenths, IV-iii-ii-I, plagal minor, IV/V,
//                   backdoor, Dorian vamps, half-step slides
//      Modal Field  one mode's quartal / sus / seventh chords (no V7 pull)
//                   favouring its colour note, over a pedal or their roots;
//                   Color moves to a neighbouring mode or planes the field
//    Each candidate is scored (smoothness of the whole loop, variety, the
//    tension level and shape asked for, the style's own likelihood) and the
//    best of a few hundred wins. Locked slots stay as they are.
//  • Voicing: the inversion and octave that move least from the chord
//    before, in range, with a separate bass, in close / drop 2 / open / wide.
//

#pragma once

#include "ofxOceanodeHarmonyTheory.h"   // the chord theory (in ofxOceanode core)
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace harmonybox {

// ── Settings ────────────────────────────────────────────────────────────────
struct Settings {
    int style = STYLE_FUNCTIONAL, key = 0, mode = MODE_MAJOR, numChords = 4;
    float color = 0.3f, extensions = 0.4f, tension = 0.4f;
    int shape = SHAPE_FREE;
    int voices = 4, low = 40, high = 84, spread = SPREAD_CLOSE;
    bool bass = true, voiceLeading = true;

    nlohmann::json toJson() const {
        return {{"style", style}, {"key", key}, {"mode", mode}, {"numChords", numChords}, {"color", color},
                {"extensions", extensions}, {"tension", tension}, {"shape", shape}, {"voices", voices}, {"low", low},
                {"high", high}, {"spread", spread}, {"bass", bass}, {"voiceLeading", voiceLeading}};
    }
    void fromJson(const nlohmann::json& j){
        style = std::clamp(j.value("style", style), 0, NUM_STYLES - 1);
        key = pc(j.value("key", key));
        mode = std::clamp(j.value("mode", mode), 0, NUM_MODES - 1);
        numChords = std::clamp(j.value("numChords", numChords), 1, MAX_CHORDS);
        color = std::clamp(j.value("color", color), 0.0f, 1.0f);
        extensions = std::clamp(j.value("extensions", extensions), 0.0f, 1.0f);
        tension = std::clamp(j.value("tension", tension), 0.0f, 1.0f);
        shape = std::clamp(j.value("shape", shape), 0, NUM_SHAPES - 1);
        voices = std::clamp(j.value("voices", voices), 1, MAX_VOICES);
        low = std::clamp(j.value("low", low), 12, 96);
        high = std::clamp(j.value("high", high), 24, 120);
        spread = std::clamp(j.value("spread", spread), 0, NUM_SPREADS - 1);
        bass = j.value("bass", bass);
        voiceLeading = j.value("voiceLeading", voiceLeading);
    }
    // Each style's usual extensions / color, applied when the style is picked
    static Settings styleDefaults(int style){
        Settings s;
        s.style = style;
        switch(style){
            case STYLE_JAZZ:       s.extensions = 0.7f; s.color = 0.4f; s.tension = 0.5f; s.voices = 5; s.spread = SPREAD_DROP2; break;
            case STYLE_GLASS:      s.extensions = 0.15f; s.color = 0.3f; s.tension = 0.3f; s.mode = MODE_MINOR; break;
            case STYLE_REICH:      s.extensions = 0.5f; s.color = 0.3f; s.tension = 0.3f; s.mode = MODE_DORIAN; s.voices = 5; s.spread = SPREAD_OPEN; break;
            case STYLE_NEORIEMANN: s.extensions = 0.2f; s.color = 0.3f; s.tension = 0.5f; break;
            case STYLE_NEOSOUL:    s.extensions = 0.85f; s.color = 0.4f; s.tension = 0.45f; s.voices = 5; s.spread = SPREAD_DROP2; break;
            case STYLE_MODAL:      s.extensions = 0.5f; s.color = 0.3f; s.tension = 0.3f; s.mode = MODE_DORIAN; s.voices = 5; s.spread = SPREAD_OPEN; break;
            default: break;
        }
        return s;
    }
};

// ── Generation ──────────────────────────────────────────────────────────────
struct Candidate { std::vector<Chord> chords; float styleScore = 0.0f; };

class Generator {
public:
    Generator(const Settings& s, Rng& r) : st(s), rng(r) {
        key.tonic = s.key;
        key.mode = s.mode;
        rel = modeScale(s.mode);
        minor = minorMode(s.mode);
    }

    Candidate make(int n){
        switch(st.style){
            case STYLE_JAZZ: return jazz(n);
            case STYLE_GLASS: return glass(n);
            case STYLE_REICH: return reich(n);
            case STYLE_NEORIEMANN: return neoRiemann(n);
            case STYLE_NEOSOUL: return neoSoul(n);
            case STYLE_MODAL: return modalField(n);
            default: return functional(n);
        }
    }

    // 0 triads .. 3 elevenths / thirteenths, drawn from Extensions
    int extLevel(){
        const float e = st.extensions;
        int l = 0;
        if(rng.chance(e)){ l = 1;
            if(rng.chance((e - 0.35f) / 0.65f)){ l = 2;
                if(rng.chance((e - 0.7f) / 0.3f)) l = 3; } }
        return l;
    }

    // A triad (or sus) made richer, keeping to the key when the chord is in it
    Chord extend(const Chord& c, int level){
        if(level <= 0) return c;
        static const std::map<std::string, std::array<std::vector<std::string>, 3>> opts{
            {"",     {{{"maj7", "6", "7"}, {"maj9", "6/9", "9", "add9"}, {"maj7#11", "13", "maj13", "maj9#11"}}}},
            {"m",    {{{"m7", "m6"}, {"m9", "madd9", "m6/9"}, {"m11", "m13"}}}},
            {"dim",  {{{"m7b5", "dim7"}, {"m9b5"}, {"m9b5"}}}},
            {"sus4", {{{"7sus4"}, {"9sus4"}, {"9sus4"}}}},
            {"sus2", {{{"maj7sus2", "sus24"}, {"maj7sus2"}, {"maj7sus2"}}}}};
        auto it = opts.find(c.quality);
        if(it == opts.end()) return c;
        bool inKey = true;
        for(int p : c.pcs()) if(!key.contains(p)) inKey = false;
        for(int l = std::min(level, 3); l >= 1; l--){
            std::vector<Chord> ok;
            for(const auto& q : it->second[l - 1]){
                Chord x = makeChord(c.root, q, c.bass);
                bool fits = true;
                if(inKey) for(int p : x.pcs()) if(!key.contains(p)) fits = false;
                if(fits) ok.push_back(x);
            }
            if(!ok.empty()) return ok[rng.below((int)ok.size())];
        }
        return c;
    }

    Key key;
    std::array<int, 7> rel;

private:
    const Settings& st;
    Rng& rng;
    bool minor = false;

    int sizeFor(int level){ return level <= 0 ? 3 : level == 1 ? 4 : level == 2 ? 5 : 7; }

    // ── Functional: Markov over degrees, then Color's chromatic chords
    Candidate functional(int n){
        static const float W[7][7] = {
            {0.0f, 2.0f, 1.0f, 3.0f, 3.0f, 3.0f, 0.5f},
            {0.5f, 0.0f, 0.0f, 0.7f, 5.0f, 0.0f, 1.5f},
            {0.3f, 1.0f, 0.0f, 2.0f, 0.5f, 4.0f, 0.0f},
            {2.0f, 1.5f, 0.3f, 0.0f, 4.0f, 0.5f, 1.0f},
            {5.0f, 0.0f, 0.3f, 0.7f, 0.0f, 2.5f, 0.0f},
            {0.5f, 3.0f, 0.5f, 3.0f, 1.5f, 0.0f, 0.3f},
            {5.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.3f, 0.0f}};
        auto rowSum = [&](int r){ float s = 0; for(float x : W[r]) s += x; return s; };
        std::vector<int> deg(n, 0);
        float logp = 0.0f;
        for(int i = 1; i < n; i++){
            const int d = rng.weighted(std::vector<float>(W[deg[i - 1]], W[deg[i - 1]] + 7));
            logp += std::log(std::max(1e-3f, W[deg[i - 1]][d] / rowSum(deg[i - 1])));
            deg[i] = d;
        }
        if(n > 1) logp += std::log(std::max(0.02f, W[deg[n - 1]][0] / rowSum(deg[n - 1])));
        const bool tonalMinor = st.mode == MODE_MINOR || st.mode == MODE_HARMONIC || st.mode == MODE_MELODIC;
        const auto harm = modeScale(MODE_HARMONIC);
        Candidate c;
        for(int i = 0; i < n; i++){
            int level = extLevel();
            const int d = deg[i];
            if(d == 4 && level == 0 && rng.chance(0.5f)) level = 1;     // V7 is common enough
            auto scale = rel;
            if(tonalMinor && (d == 4 || (d == 6 && rng.chance(0.5f)))) scale = harm;
            c.chords.push_back(diatonic(st.key, scale, d, sizeFor(level)));
        }
        const float col = st.color;
        for(int i = 1; i < n; i++){
            const int t = (i + 1) % n;
            // a secondary dominant onto the next chord
            if(t != 0 && deg[t] >= 1 && deg[t] <= 5 && !(deg[t] == 4 && rng.chance(0.5f)) && rng.chance(col * 0.45f)){
                const Chord& target = c.chords[t];
                const std::string q = target.isMinor() && rng.chance(0.5f) ? "7b9" : (st.extensions > 0.6f ? "9" : "7");
                c.chords[i] = makeChord(target.root + 7, q);
                continue;
            }
            // borrowed from the parallel minor
            if(!minor && rng.chance(col * 0.3f)){
                const int r = st.key;
                switch(deg[i]){
                    case 3: c.chords[i] = makeChord(r + 5, st.extensions > 0.4f ? "m6" : "m"); break;
                    case 5: c.chords[i] = makeChord(r + 8, st.extensions > 0.4f ? "maj7" : ""); break;
                    case 2: c.chords[i] = makeChord(r + 3, ""); break;
                    case 4: c.chords[i] = makeChord(r + 10, ""); break;
                    case 1: c.chords[i] = makeChord(r + 2, "m7b5"); break;
                    default: break;
                }
            }
            // the Neapolitan in minor, in first inversion
            else if(minor && deg[i] == 1 && rng.chance(col * 0.35f)) c.chords[i] = makeChord(st.key + 1, "", st.key + 5);
        }
        c.styleScore = 0.35f * logp / (float)std::max(1, n);
        return c;
    }

    // ── Jazz: tonic, then targets approached by ii-V / V / subV / backdoor
    Chord jazzColor(Chord c){
        const int l = std::max(1, extLevel());
        const float col = st.color;
        auto pick = [&](std::initializer_list<const char*> q){ std::vector<const char*> v(q); return std::string(v[rng.below((int)v.size())]); };
        std::string q = c.quality;
        if(q == "maj7")      q = l >= 3 ? pick({"maj9", "maj7#11", "maj13", "6/9"}) : l == 2 ? pick({"maj9", "6/9"}) : pick({"maj7", "6"});
        else if(q == "m7")   q = l >= 3 ? pick({"m11", "m9"}) : l == 2 ? "m9" : "m7";
        else if(q == "7")    q = rng.chance(col * 0.5f) ? pick({"7b9", "7#9", "7alt", "13b9", "7#11"})
                                : l >= 3 ? pick({"13", "9"}) : l == 2 ? "9" : "7";
        else if(q == "7b9")  q = rng.chance(col * 0.5f) ? pick({"7alt", "7b9b13"}) : "7b9";
        else if(q == "m7b5") q = l >= 2 && rng.chance(0.5f) ? "m9b5" : "m7b5";
        return makeChord(c.root, q, c.bass);
    }
    // A phrase of vocabulary: chords as offsets from a centre. `shift` moves
    // the centre once the whole phrase is played, `toMinor` (0 / 1) sets its
    // mode then (-1 keeps it); `color` phrases grow with Color.
    struct Phrase {
        const char* name;
        float weight;
        bool color;
        std::vector<std::pair<int, const char*>> chords;
        int shift = 0, toMinor = -1;
    };
    static const std::vector<Phrase>& jazzMajor(){
        static const std::vector<Phrase> p{
            {"ii-V-I", 1.8f, false, {{2, "m7"}, {7, "7"}, {0, "maj7"}}},
            {"I-vi-ii-V", 1.4f, false, {{0, "maj7"}, {9, "m7"}, {2, "m7"}, {7, "7"}}},
            {"I-VI7-ii-V", 1.5f, false, {{0, "maj7"}, {9, "7"}, {2, "m7"}, {7, "7"}}},
            {"iii-VI7-ii-V", 1.5f, false, {{4, "m7"}, {9, "7"}, {2, "m7"}, {7, "7"}}},
            {"diminished passing", 1.2f, false, {{0, "maj7"}, {1, "dim7"}, {2, "m7"}, {3, "dim7"}, {4, "m7"}}},
            {"IV-iv-I", 1.5f, false, {{5, "maj7"}, {5, "m6"}, {0, "maj7"}}},
            {"backdoor", 1.2f, false, {{5, "m7"}, {10, "7"}, {0, "maj7"}}},
            {"deceptive", 1.0f, false, {{2, "m7"}, {7, "7"}, {9, "m7"}}},
            {"Autumn Leaves", 0.8f, false, {{2, "m7"}, {7, "7"}, {0, "maj7"}, {5, "maj7"}, {11, "m7b5"}, {4, "7b9"}, {9, "m7"}}, 9, 1},
            {"I-IV7", 0.8f, false, {{0, "maj7"}, {5, "7"}}},
            {"blues", 0.5f, false, {{0, "7"}, {5, "7"}, {0, "7"}, {7, "7"}}},
            {"Lady Bird", 1.0f, true, {{0, "maj7"}, {3, "maj7"}, {8, "maj7"}, {1, "maj7"}}},
            {"Coltrane", 0.8f, true, {{0, "maj7"}, {3, "7"}, {8, "maj7"}, {11, "7"}, {4, "maj7"}}, 4},
            {"chromatic ii-Vs", 1.2f, true, {{4, "m7"}, {9, "7"}, {3, "m7"}, {8, "7"}, {2, "m7"}, {7, "7"}}},
            {"tritone chain", 1.0f, true, {{4, "m7"}, {3, "7"}, {2, "m7"}, {1, "7"}, {0, "maj7"}}},
            {"modal plane", 0.8f, true, {{2, "m7"}, {3, "m7"}}},
            {"major thirds", 0.6f, true, {{0, "maj7"}, {8, "maj7"}, {4, "maj7"}}},
            {"bVII7-bIII", 0.8f, true, {{0, "maj7"}, {10, "7"}, {3, "maj7"}, {8, "7"}}}};
        return p;
    }
    static const std::vector<Phrase>& jazzMinor(){
        static const std::vector<Phrase> p{
            {"ii-V-i", 1.8f, false, {{2, "m7b5"}, {7, "7b9"}, {0, "m7"}}},
            {"line cliche", 1.5f, false, {{0, "m"}, {0, "mMaj7"}, {0, "m7"}, {0, "m6"}}},
            {"i-bVI-ii-V", 2.0f, false, {{0, "m7"}, {8, "maj7"}, {2, "m7b5"}, {7, "7b9"}}},
            {"to the relative major", 1.5f, false, {{0, "m7"}, {5, "m7"}, {10, "7"}, {3, "maj7"}}, 3, 0},
            {"iv-V-i", 1.2f, false, {{5, "m7"}, {7, "7b9"}, {0, "m6"}}},
            {"Dorian vamp", 1.0f, false, {{0, "m7"}, {5, "7"}}},
            {"bVI7-V7", 1.0f, false, {{8, "7"}, {7, "7b9"}, {0, "m7"}}},
            {"subV", 1.0f, true, {{1, "7"}, {0, "m6"}}},
            {"chromatic ii-Vs", 0.8f, true, {{3, "m7"}, {8, "7"}, {2, "m7b5"}, {7, "7b9"}}},
            {"modal plane", 0.8f, true, {{0, "m7"}, {1, "m7"}}},
            {"Phrygian", 0.6f, true, {{0, "m7"}, {1, "maj7"}}}};
        return p;
    }
    static const std::vector<Phrase>& neoSoulMajor(){
        static const std::vector<Phrase> p{
            {"IV-iii-ii-I", 3.0f, false, {{5, "maj9"}, {4, "m7"}, {2, "m9"}, {0, "maj9"}}},
            {"ii-V sus-I", 2.0f, false, {{2, "m9"}, {7, "9sus4"}, {0, "maj9"}}},
            {"I-vi-ii-IV/V", 2.0f, false, {{0, "maj9"}, {9, "m9"}, {2, "m11"}, {7, "IV/V"}}},
            {"IV-iv-I", 2.0f, false, {{5, "maj7"}, {5, "m9"}, {0, "maj9"}}},
            {"bVI-bVII-I", 1.5f, false, {{8, "maj7"}, {10, "9"}, {0, "maj9"}}},
            {"secondary chain", 1.2f, false, {{0, "maj9"}, {4, "7#9"}, {9, "m9"}, {2, "9"}, {2, "m9"}, {7, "13"}}},
            {"parallel minor", 1.2f, false, {{0, "maj7"}, {0, "m9"}, {5, "maj9"}, {5, "m6"}}},
            {"I-iii-IV", 1.5f, false, {{0, "maj9"}, {4, "m9"}, {5, "maj7#11"}}},
            {"chromatic descent", 1.2f, true, {{4, "m7"}, {3, "m7"}, {2, "m9"}, {1, "maj7#11"}, {0, "maj9"}}},
            {"bIII-IV", 1.0f, true, {{0, "maj9"}, {3, "maj7"}, {5, "maj9"}, {5, "m9"}}},
            {"Lydian float", 0.8f, true, {{0, "maj7#11"}, {2, "maj7#11"}}},
            {"to the relative minor", 1.0f, false, {{0, "maj9"}, {11, "m7b5"}, {4, "7#9"}, {9, "m11"}}, 9, 1}};
        return p;
    }
    static const std::vector<Phrase>& neoSoulMinor(){
        static const std::vector<Phrase> p{
            {"Dorian vamp", 3.0f, false, {{0, "m9"}, {5, "9"}}},
            {"i-bVII-bVI-V", 2.0f, false, {{0, "m11"}, {10, "maj9"}, {8, "maj7#11"}, {7, "7#9"}}},
            {"i-bVI-bVII", 2.0f, false, {{0, "m9"}, {8, "maj7"}, {10, "9"}}},
            {"iv-bVII-bIII-bVI", 1.5f, false, {{5, "m9"}, {10, "13"}, {3, "maj9"}, {8, "maj7"}}},
            {"i-iv", 1.5f, false, {{0, "m9"}, {5, "m11"}}},
            {"to the relative major", 1.2f, false, {{0, "m9"}, {5, "m9"}, {10, "9sus4"}, {3, "maj9"}}, 3, 0},
            {"minor ii-V", 1.0f, false, {{2, "m7b5"}, {7, "7#9"}, {0, "m9"}}},
            {"chromatic slide", 1.2f, true, {{1, "m9"}, {0, "m9"}}},
            {"bII-i", 0.8f, true, {{1, "maj7#11"}, {0, "m11"}}},
            {"planing up", 0.8f, true, {{0, "m11"}, {2, "m11"}, {3, "maj7#11"}}}};
        return p;
    }

    // A phrase's chord: "IV/V" is the soul dominant (Fmaj7/G)
    static Chord phraseChord(int centre, int off, const char* q){
        if(std::string(q) == "IV/V") return makeChord(centre + off + 10, "maj7", centre + off);
        return makeChord(centre + off, q);
    }

    // Phrases chained to fill n chords (the last cut short), keys moving with
    // Color; the last `reserve` chords lead back to the first
    Candidate phrases(int n, const std::vector<Phrase>& major, const std::vector<Phrase>& minorP, int reserve,
                      const std::function<void(const Chord&, int, std::vector<Chord>&)>& approach){
        int centre = st.key;
        bool cMinor = minor;
        Candidate c;
        std::set<const Phrase*> used;
        const Phrase* last = nullptr;
        bool first = true;
        while((int)c.chords.size() < n - reserve){
            if(!first && rng.chance(st.color * 0.25f)){   // a new key for the next phrase
                static const int offs[] = {5, 10, 3, 8, 2, 7, 9};
                static const float ow[] = {2.0f, 1.5f, 1.2f, 1.0f, 0.8f, 0.8f, 1.0f};
                const int o = rng.weighted(std::vector<float>(ow, ow + 7));
                centre = pc(centre + offs[o]);
                if(offs[o] == 9) cMinor = true;
                else if(offs[o] == 3 && cMinor) cMinor = false;
            }
            const auto& list = cMinor ? minorP : major;
            std::vector<float> w;
            for(const auto& ph : list){
                float x = ph.weight * (ph.color ? st.color * 2.0f : 1.0f);
                if(&ph == last) x *= 0.1f;
                if(used.count(&ph)) x *= 0.5f;
                if(first && ph.chords.front().first != 0) x *= 0.6f;
                w.push_back(x);
            }
            const Phrase& ph = list[rng.weighted(w)];
            const int room = n - reserve - (int)c.chords.size();
            const int take = std::min(room, (int)ph.chords.size());
            for(int k = 0; k < take; k++) c.chords.push_back(phraseChord(centre, ph.chords[k].first, ph.chords[k].second));
            if(take == (int)ph.chords.size()){
                centre = pc(centre + ph.shift);
                if(ph.toMinor >= 0) cMinor = ph.toMinor == 1;
            }
            used.insert(&ph);
            last = &ph;
            first = false;
        }
        const Chord target = c.chords.empty() ? makeChord(st.key, minor ? "m7" : "maj7") : c.chords[0];
        approach(target, reserve, c.chords);
        if(c.chords.empty()) c.chords.push_back(target);
        while((int)c.chords.size() < n) c.chords.push_back(c.chords.back());
        c.chords.resize(n);
        c.styleScore = 0.12f * (float)used.size();
        return c;
    }

    Candidate jazz(int n){
        const int reserve = n >= 4 ? 2 : n >= 2 ? 1 : 0;
        Candidate c = phrases(n, jazzMajor(), jazzMinor(), reserve, [&](const Chord& t, int len, std::vector<Chord>& out){
            const bool tm = t.isMinor();
            const float col = st.color;
            if(len >= 2){
                switch(rng.weighted({3.0f, col * 2.0f, tm ? 0.0f : col * 1.5f, 1.0f, col})){
                    case 0: out.push_back(makeChord(t.root + 2, tm ? "m7b5" : "m7")); out.push_back(makeChord(t.root + 7, tm ? "7b9" : "7")); break;
                    case 1: out.push_back(makeChord(t.root + 2, tm ? "m7b5" : "m7")); out.push_back(makeChord(t.root + 1, "7")); break;
                    case 2: out.push_back(makeChord(t.root + 5, "m7")); out.push_back(makeChord(t.root + 10, "7")); break;     // backdoor
                    case 3: out.push_back(makeChord(t.root + 9, tm ? "m7b5" : "m7")); out.push_back(makeChord(t.root + 7, "7")); break;
                    default: out.push_back(makeChord(t.root + 8, "7")); out.push_back(makeChord(t.root + 1, "7")); break;     // bVI7-bII7
                }
            }else if(len == 1){
                switch(rng.weighted({3.0f, col * 2.0f, tm ? 0.0f : col, col})){
                    case 0: out.push_back(makeChord(t.root + 7, tm ? "7b9" : "7")); break;
                    case 1: out.push_back(makeChord(t.root + 1, "7")); break;
                    case 2: out.push_back(makeChord(t.root + 10, "7")); break;
                    default: out.push_back(makeChord(t.root + 11, "dim7")); break;
                }
            }
        });
        for(auto& ch : c.chords) ch = jazzColor(ch);
        return c;
    }

    // ── Neo-soul: rich chords, plagal and backdoor motion, slides by a half step
    Chord simplify(const Chord& c){
        static const std::map<std::string, std::string> down{
            {"maj9", "maj7"}, {"m9", "m7"}, {"m11", "m7"}, {"9", "7"}, {"13", "7"}, {"maj7#11", "maj7"},
            {"9sus4", "7sus4"}, {"7#9", "7"}, {"maj9#11", "maj7"}};
        auto it = down.find(c.quality);
        return it == down.end() ? c : makeChord(c.root, it->second, c.bass);
    }
    Candidate neoSoul(int n){
        const int reserve = n >= 3 ? 1 : 0;
        Candidate c = phrases(n, neoSoulMajor(), neoSoulMinor(), reserve, [&](const Chord& t, int len, std::vector<Chord>& out){
            if(len < 1) return;
            switch(rng.weighted({2.0f, 1.5f, st.color * 2.0f, 1.0f})){
                case 0: out.push_back(makeChord(t.root + 7, "9sus4")); break;
                case 1: out.push_back(makeChord(t.root + 5, "m9")); break;                       // minor plagal
                case 2: out.push_back(makeChord(t.root + 1, t.quality, -1)); break;              // a half step above, same chord
                default: out.push_back(makeChord(t.root + 5, "maj7", t.root + 7)); break;        // IV/V
            }
        });
        const int len = (int)c.chords.size();
        for(int i = 1; i < len; i++){
            // slide into the next chord from a half step above
            const Chord next = c.chords[(i + 1) % len];
            if(rng.chance(st.color * 0.3f) && next.bass < 0) c.chords[i] = makeChord(next.root + 1, next.quality);
        }
        if(st.extensions < 0.35f) for(auto& ch : c.chords) ch = simplify(ch);
        return c;
    }

    // ── Modal field: chords of one mode (quartal, sus, sevenths without a
    // dominant pull) favouring its colour note, over a pedal or their roots;
    // Color moves the field to a neighbouring mode or planes it
    Candidate modalField(int n){
        static const int colour[NUM_MODES] = {11, 9, 1, 6, 10, 8, 6, 11, 9};
        static const std::vector<std::vector<int>> neighbours{
            {MODE_LYDIAN, MODE_MIXOLYDIAN}, {MODE_MINOR, MODE_MIXOLYDIAN}, {MODE_MINOR, MODE_LOCRIAN},
            {MODE_MAJOR, MODE_MIXOLYDIAN}, {MODE_DORIAN, MODE_MAJOR}, {MODE_DORIAN, MODE_PHRYGIAN},
            {MODE_PHRYGIAN}, {MODE_MINOR, MODE_MELODIC}, {MODE_DORIAN, MODE_LYDIAN}};
        int mode = st.mode, tonic = st.key;
        const int block = n <= 4 ? n : n % 4 == 0 ? 4 : n % 3 == 0 ? 3 : 2;
        const bool pedal = rng.chance(0.35f);
        Candidate c;
        float colourHits = 0.0f;
        for(int i = 0; i < n; i++){
            if(i > 0 && i % block == 0 && rng.chance(st.color * 0.8f)){
                if(rng.chance(0.6f)){ const auto& nb = neighbours[mode]; mode = nb[rng.below((int)nb.size())]; }
                else{ static const int planes[] = {1, -1, 2, -2, 3, -3, 5}; tonic = pc(tonic + planes[rng.below(7)]); }
            }
            const auto sc = modeScale(mode);
            auto note = [&](int step){ return pc(tonic + sc[((step % 7) + 7) % 7]); };
            int d = (i % block == 0 && rng.chance(0.5f)) ? 0 : rng.below(7);
            const float r = rng.uniform();
            const bool second = rng.chance(0.5f);
            const int size = 3 + (st.extensions > 0.4f ? 1 : 0) + (st.extensions > 0.75f ? 1 : 0);
            auto build = [&](int deg){
                std::vector<int> pcs;
                if(r < 0.45f) for(int k = 0; k < size; k++) pcs.push_back(note(deg + 3 * k));          // fourths
                else if(r < 0.75f){                                                                    // sus / add2
                    pcs = {note(deg), note(deg + (second ? 1 : 3)), note(deg + 4)};
                    if(size > 3) pcs.push_back(note(deg + 6));
                }else for(int k = 0; k < size; k++) pcs.push_back(note(deg + 2 * k));                 // thirds
                Chord ch = fromPcs(pcs, pedal ? tonic : pcs[0]);
                if(ch.isDominant() && mode != MODE_MIXOLYDIAN)                                         // no V7 pull
                    ch = fromPcs({note(deg), note(deg + 3), note(deg + 4), note(deg + 6)}, pedal ? tonic : note(deg));
                return ch;
            };
            // a degree whose chord has no name (a diminished fifth, mostly): the next one
            Chord ch = build(d);
            for(int k = 1; k < 7 && !ch.quality.empty() && ch.quality.front() == '('; k++) ch = build(d + k);
            for(int p : ch.pcs()) if(p == pc(tonic + colour[mode])){ colourHits += 1.0f; break; }
            c.chords.push_back(ch);
        }
        c.styleScore = 0.6f * colourHits / (float)std::max(1, n);
        return c;
    }

    // ── Glass: a cell repeated, one change per pass (additive), pedal / inversions
    Candidate glass(int n){
        struct E { int off; const char* q; };
        static const std::vector<std::vector<E>> minorCells{
            {{0, "m"}, {8, ""}}, {{0, "m"}, {10, ""}, {8, ""}, {7, ""}}, {{0, "m"}, {5, "m"}, {8, ""}, {7, ""}},
            {{0, "m"}, {10, ""}, {3, ""}}, {{0, "m"}, {3, ""}, {5, "m"}, {7, ""}}, {{0, "m"}, {8, ""}, {5, "m"}, {7, "7"}},
            {{0, "m"}, {1, ""}}, {{0, "m"}, {8, ""}, {3, ""}, {10, ""}}, {{0, "m"}, {7, ""}, {8, ""}, {5, "m"}}};
        static const std::vector<std::vector<E>> majorCells{
            {{0, ""}, {9, "m"}}, {{0, ""}, {7, ""}, {9, "m"}, {5, ""}}, {{0, ""}, {5, ""}, {0, ""}, {7, ""}},
            {{0, ""}, {10, ""}, {5, ""}}, {{0, ""}, {4, "m"}, {9, "m"}, {5, ""}}, {{0, ""}, {2, "m"}, {5, ""}, {7, ""}},
            {{0, ""}, {8, ""}}, {{0, ""}, {9, "m"}, {4, "m"}, {5, ""}}};
        const auto& cells = minor ? minorCells : majorCells;
        std::vector<float> w;
        for(const auto& cell : cells){
            const int len = (int)cell.size();
            w.push_back(len > n ? 0.1f : 1.0f + (n % len == 0 ? 1.0f : 0.0f));
        }
        const auto& cell = cells[rng.weighted(w)];
        std::vector<Chord> pattern;
        const bool pedal = rng.chance(0.2f + 0.3f * st.color);
        for(const auto& e : cell){
            Chord ch = makeChord(st.key + e.off, e.q);
            ch = extend(ch, extLevel());
            if(pedal && pc(ch.root) != pc(st.key)) ch.bass = pc(st.key);
            else if(rng.chance(st.color * 0.35f) && ch.iv.size() >= 2) ch.bass = pc(ch.root + ch.iv[1]);
            pattern.push_back(ch);
        }
        Candidate c;
        const int len = (int)pattern.size();
        for(int i = 0; i < n; i++){
            if(i > 0 && i % len == 0 && rng.chance(0.6f + 0.3f * st.color)){
                // one change per pass, kept from then on
                const int p = rng.below(len);
                Chord& m = pattern[p];
                switch(rng.below(st.color > 0.4f ? 5 : 4)){
                    case 0: m = extend(makeChord(m.root, m.quality.substr(0, m.isMinor() ? 1 : 0), m.bass), 1); break;
                    case 1: if(!m.isMinor()) m = makeChord(m.root, "sus4", m.bass); else m = makeChord(m.root, "madd9", m.bass); break;
                    case 2: m = makeChord(m.root, m.isMinor() ? "madd9" : "add9", m.bass); break;
                    case 3: m.bass = m.bass >= 0 ? -1 : (m.iv.size() >= 2 ? pc(m.root + m.iv[1]) : -1); break;
                    default: m = m.isMinor() ? makeChord(m.root + 3, "") : makeChord(m.root + 9, "m"); break;
                }
            }
            c.chords.push_back(pattern[i % len]);
        }
        c.styleScore = n % len == 0 ? 0.3f : 0.0f;
        return c;
    }

    // ── Reich: a field of seconds and fourths from the mode over a moving bass
    Candidate reich(int n){
        const int f = rng.below(7);
        std::vector<int> field;
        if(rng.chance(0.55f)) field = {f, f + 1, f + 3, f + 4};   // two seconds a fourth apart
        else field = {f, f + 3, f + 6};                           // fourths
        const int extra = st.extensions > 0.75f ? 2 : st.extensions > 0.4f ? 1 : 0;
        for(int e = 0; e < extra; e++) field.push_back(field.back() + (e % 2 ? 3 : 2));
        Candidate c;
        int b = 0;
        static const int moves[] = {0, 1, -1, 2, -2, 3, -3, 4, -4};
        static const float mw[] = {0.8f, 2.0f, 2.0f, 1.0f, 1.0f, 1.5f, 1.5f, 0.8f, 0.8f};
        for(int i = 0; i < n; i++){
            if(i > 0) b += moves[rng.weighted(std::vector<float>(mw, mw + 9))];
            std::vector<int> deg = field;
            if(rng.chance(0.35f + 0.4f * st.color)){   // one note of the field steps aside
                const int k = rng.below((int)deg.size());
                deg[k] += rng.chance(0.5f) ? 1 : -1;
            }
            const int bassPc = pc(st.key + rel[((b % 7) + 7) % 7]);
            std::vector<int> pcs;
            for(int d : deg){
                int p = pc(st.key + rel[((d % 7) + 7) % 7]);
                if(pc(p - bassPc) == 1) p = pc(st.key + rel[(((d + 1) % 7) + 7) % 7]);   // no b9 over the bass
                pcs.push_back(p);
            }
            c.chords.push_back(fromPcs(pcs, bassPc));
        }
        return c;
    }

    // ── Neo-Riemannian walk on triads
    Candidate neoRiemann(int n){
        int root = st.key;
        bool isMinor = minor;
        int last = -1;
        Candidate c;
        auto add = [&](){ c.chords.push_back(extend(makeChord(root, isMinor ? "m" : ""), extLevel())); };
        add();
        for(int i = 1; i < n; i++){
            const float cw = st.color * 0.8f;
            std::vector<float> w{1.0f, 1.0f, 1.0f, cw, cw, cw * 0.6f};
            if(last >= 0 && last <= 2) w[last] = 0.0f;   // P, L, R undo themselves
            const int op = rng.weighted(w);
            last = op;
            switch(op){
                case 0: isMinor = !isMinor; break;                                                 // P
                case 1: root = isMinor ? root + 8 : root + 4; isMinor = !isMinor; break;           // L
                case 2: root = isMinor ? root + 3 : root + 9; isMinor = !isMinor; break;           // R
                case 3: root = isMinor ? root + 7 : root + 5; isMinor = !isMinor; break;           // N
                case 4: root = isMinor ? root + 11 : root + 1; isMinor = !isMinor; break;          // S
                default: root = isMinor ? root + 4 : root + 8; isMinor = !isMinor; break;          // H
            }
            root = pc(root);
            add();
        }
        return c;
    }
};

// ── Scoring ─────────────────────────────────────────────────────────────────
inline float shapeAt(int shape, float x){
    switch(shape){
        case SHAPE_RISE: return x;
        case SHAPE_FALL: return 1.0f - x;
        case SHAPE_ARC: return std::sin(x * 3.14159265f);
        case SHAPE_WAVE: return 0.5f - 0.5f * std::cos(x * 2.0f * 6.2831853f);
        default: return 0.5f;
    }
}

inline float scoreProgression(const std::vector<Chord>& p, const Settings& s, float styleScore){
    const int n = (int)p.size();
    if(n == 0) return 0.0f;
    Key k{s.key, s.mode};
    static const float smoothW[NUM_STYLES] = {1.0f, 0.6f, 1.5f, 1.5f, 2.0f, 0.8f, 1.5f};
    static const float dupW[NUM_STYLES] = {3.0f, 3.0f, 2.0f, 0.7f, 3.0f, 3.0f, 1.5f};
    float smooth = 0.0f, dups = 0.0f, score_fifths = 0.0f;
    for(int i = 0; i < n && n > 1; i++){
        const Chord& a = p[i];
        const Chord& b = p[(i + 1) % n];
        smooth += pcDistance(a, b);
        if(n == 2 && i == 1) continue;
        if(a.same(b)) dups += 1.0f;
        else if(a.root == b.root && a.bassPc() == b.bassPc() && s.style != STYLE_REICH) dups += 0.35f;   // Am9 then Am7
    }
    smooth /= (float)n;
    // jazz and neo-soul: not only falling fifths (ii-V chains)
    if(n >= 4 && (s.style == STYLE_JAZZ || s.style == STYLE_NEOSOUL)){
        int fifths = 0;
        for(int i = 0; i < n; i++) if(pc(p[(i + 1) % n].root - p[i].root) == 5) fifths++;
        score_fifths = 5.0f * std::max(0.0f, (float)fifths / (float)n - 0.3f);
    }
    std::vector<Chord> distinct;
    for(const auto& c : p){
        bool seen = false;
        for(const auto& d : distinct) if(d.same(c)) seen = true;
        if(!seen) distinct.push_back(c);
    }
    const int wantDistinct = std::min(n, s.style == STYLE_REICH ? 2 : s.style == STYLE_GLASS ? 2 : s.style == STYLE_MODAL ? 3 : 4);
    int unnamed = 0;   // chords only nameable as "(2,b5,7)" are usually muddy
    for(const auto& c : p) if(!c.quality.empty() && c.quality.front() == '(') unnamed++;
    float score = -smoothW[s.style] * smooth - dupW[s.style] * dups - score_fifths
                - 1.5f * (float)std::max(0, wantDistinct - (int)distinct.size()) - 0.4f * (float)unnamed;
    std::vector<float> t(n);
    float mean = 0.0f;
    for(int i = 0; i < n; i++){ t[i] = tensionOf(p[i], k); mean += t[i]; }
    mean /= (float)n;
    score -= 4.0f * (mean - s.tension) * (mean - s.tension);
    if(n >= 3 && s.shape != SHAPE_FREE){
        if(s.shape == SHAPE_FLAT){
            float var = 0.0f;
            for(float x : t) var += (x - mean) * (x - mean);
            score -= 8.0f * var / (float)n;
        }else{
            std::vector<float> g(n);
            float gm = 0.0f;
            for(int i = 0; i < n; i++){ g[i] = shapeAt(s.shape, (float)i / (float)(n - 1)); gm += g[i]; }
            gm /= (float)n;
            float sxy = 0.0f, sxx = 0.0f, syy = 0.0f;
            for(int i = 0; i < n; i++){ sxy += (t[i] - mean) * (g[i] - gm); sxx += (t[i] - mean) * (t[i] - mean); syy += (g[i] - gm) * (g[i] - gm); }
            const float corr = sxx > 1e-6f && syy > 1e-6f ? sxy / std::sqrt(sxx * syy) : 0.0f;
            score -= 1.5f * (1.0f - corr);
        }
    }
    return score + styleScore;
}

// ── Voicing ─────────────────────────────────────────────────────────────────
struct Voicing { int bass = 48; std::vector<int> upper; };

// The notes to keep when there are fewer voices than notes, most important first
inline int notePriority(const Chord& c, int v, bool bassHasRoot){
    if(v == 0) return bassHasRoot ? 1 : 4;
    const bool hasThird = c.has(3) || c.has(4);
    switch(v){
        case 3: case 4: return 10;
        case 10: case 11: return 9;
        case 9: return 8;
        case 6: case 8: return 8;
        case 2: return hasThird ? 6 : 9;
        case 5: return hasThird ? 4 : 9;
        case 7: return 2;
        case 13: case 14: case 15: return 7;
        case 17: return 5;
        case 18: case 20: case 21: return 6;
        default: return 3;
    }
}

inline std::vector<int> upperPcs(const Chord& c, int count, bool separateBass){
    std::vector<std::pair<int, int>> pr;   // priority, interval
    const bool bassHasRoot = separateBass && c.bass < 0;
    const int slash = !separateBass && c.bass >= 0 ? pc(c.bass - c.root) : -1;
    for(int v : c.iv) pr.push_back({pc(v) == slash ? 11 : notePriority(c, v, bassHasRoot), v});
    if(slash >= 0 && !c.has(slash)) pr.push_back({11, slash});
    std::stable_sort(pr.begin(), pr.end(), [](auto& a, auto& b){ return a.first > b.first; });
    std::vector<int> out;
    for(int i = 0; i < count && i < (int)pr.size(); i++) out.push_back(pc(c.root + pr[i].second));
    // more voices than notes: double root, fifth, then by priority
    std::vector<int> dbl;
    for(int v : {0, 7}) if(c.has(v)) dbl.push_back(pc(c.root + v));
    for(auto& p : pr) dbl.push_back(pc(c.root + p.second));
    for(size_t i = 0; (int)out.size() < count && !dbl.empty(); i++) out.push_back(dbl[i % dbl.size()]);
    return out;
}

inline std::vector<std::vector<int>> voicingCandidates(std::vector<int> pcs, int spread, int lo, int hi){
    std::vector<std::vector<int>> out;
    const int k = (int)pcs.size();
    if(k == 0) return out;
    std::sort(pcs.begin(), pcs.end());
    for(int r = 0; r < k; r++){
        for(int oct = (lo / 12) - 2; oct <= (hi / 12) + 1; oct++){
            std::vector<int> v;
            int prev = -1000;
            for(int j = 0; j < k; j++){
                const int p = pcs[(r + j) % k];
                int note = oct * 12 + p;
                while(note <= prev) note += 12;
                if(j > 0 && note == prev) note += 12;
                v.push_back(note);
                prev = note;
            }
            if(spread == SPREAD_DROP2 && k >= 3) v[k - 2] -= 12;
            else if(spread == SPREAD_OPEN && k >= 3){ for(int j = k - 2; j >= 0; j -= 2) v[j] -= 12; }
            else if(spread == SPREAD_WIDE && k >= 2){ for(int j = 0; j < k; j++) v[j] += 12 * ((j * 2) / k); }
            std::sort(v.begin(), v.end());
            out.push_back(v);
        }
    }
    return out;
}

inline Voicing voiceChord(const Chord& c, const Settings& s, const Voicing* prev){
    Voicing out;
    const int lo = std::min(s.low, s.high - 12), hi = std::max(s.high, s.low + 12);
    const int count = std::max(1, s.bass ? s.voices - 1 : s.voices);
    // bass
    {
        const int bp = c.bassPc();
        int best = lo, bestCost = std::numeric_limits<int>::max();
        for(int note = lo; note < lo + 19 && note <= hi; note++){
            if(pc(note) != bp) continue;
            int cost = note - lo;
            if(prev && s.voiceLeading) cost = std::abs(note - prev->bass) * 2 + (note >= lo + 12 ? 3 : 0);
            if(cost < bestCost){ bestCost = cost; best = note; }
        }
        out.bass = best;
    }
    const int upLo = s.bass ? std::max(lo + 7, out.bass + 3) : lo;
    const auto pcs = upperPcs(c, count, s.bass);
    const auto cands = voicingCandidates(pcs, s.spread, upLo, hi);
    const float center = 0.5f * (float)(upLo + hi) - 2.0f;
    float bestCost = std::numeric_limits<float>::max();
    for(const auto& v : cands){
        float cost = 0.0f;
        // range
        for(int x : v){ if(x < upLo) cost += 4.0f * (float)(upLo - x); if(x > hi) cost += 4.0f * (float)(x - hi); }
        // spacing: wide gaps inside, mud low down
        for(size_t j = 1; j < v.size(); j++){
            const int gap = v[j] - v[j - 1];
            if(gap > 12 && s.spread != SPREAD_WIDE) cost += 2.0f;
            if(v[j - 1] < 52 && gap < 5) cost += 3.0f;
            else if(v[j - 1] < 60 && gap < 3) cost += 1.5f;
        }
        if(s.bass && !v.empty() && v[0] - out.bass < 7 && v[0] < 60) cost += 1.5f;
        if(!s.bass && c.bass >= 0 && pc(v[0]) != c.bass) cost += 100.0f;
        const bool lead = prev && s.voiceLeading && prev->upper.size() == v.size();
        if(lead){
            for(size_t j = 0; j < v.size(); j++) cost += (float)std::abs(v[j] - prev->upper[j]);
            cost += 0.5f * (float)std::abs(v.back() - prev->upper.back());
        }else{
            float mean = 0.0f;
            for(int x : v) mean += (float)x;
            mean /= (float)v.size();
            cost += 0.3f * std::abs(mean - center);
            if(!s.bass && c.bass < 0 && pc(v[0]) != c.root) cost += s.voiceLeading ? 0.5f : 3.0f;
        }
        if(cost < bestCost){ bestCost = cost; out.upper = v; }
    }
    if(!s.bass && !out.upper.empty()) out.bass = out.upper.front();
    return out;
}

// ── Engine ──────────────────────────────────────────────────────────────────
struct Slot { Chord chord; bool locked = false; };

class Engine {
public:
    Settings s;
    std::vector<Slot> slots;
    std::vector<Voicing> voicings;
    std::vector<float> tensions;
    uint64_t revision = 1;

    Engine(){
        // I vi IV V until the first Generate
        for(auto [r, q] : std::vector<std::pair<int, const char*>>{{0, ""}, {9, "m"}, {5, ""}, {7, ""}})
            slots.push_back({makeChord(r, q), false});
        revoice();
    }

    Key key() const { return Key{s.key, s.mode}; }
    int size() const { return (int)slots.size(); }

    // New chords for the slots in `which` (empty: every unlocked one); the
    // others stay and the new ones are chosen to fit them
    void generate(uint64_t seed, std::vector<bool> which = {}){
        const int n = s.numChords;
        resizeSlots(n);
        if(which.empty()){ which.assign(n, false); for(int i = 0; i < n; i++) which[i] = !slots[i].locked; }
        which.resize(n, false);
        bool any = false;
        for(bool w : which) any = any || w;
        if(!any) return;
        const int single = std::count(which.begin(), which.end(), true) == 1 && n > 1
                         ? (int)(std::find(which.begin(), which.end(), true) - which.begin()) : -1;
        Rng rng(seed);
        Generator g(s, rng);
        // the good ones win, not always the same best one: each candidate is
        // drawn by exp(score / temperature)
        std::vector<std::vector<Chord>> cands;
        std::vector<float> scores;
        float top = -std::numeric_limits<float>::max();
        for(int k = 0; k < CANDIDATES; k++){
            Candidate c = g.make(n);
            for(int i = 0; i < n; i++) if(!which[i]) c.chords[i] = slots[i].chord;
            float sc = scoreProgression(c.chords, s, c.styleScore);
            if(single >= 0 && c.chords[single].same(slots[single].chord)) sc -= 5.0f;   // a dice roll gives a new one
            top = std::max(top, sc);
            cands.push_back(std::move(c.chords));
            scores.push_back(sc);
        }
        std::vector<float> w(scores.size());
        for(size_t k = 0; k < scores.size(); k++) w[k] = std::exp((scores[k] - top) / temperature(s.style));
        const auto& best = cands[rng.weighted(w)];
        for(int i = 0; i < n; i++) if(which[i]) slots[i].chord = best[i];
        changed();
    }

    void regenerateSlot(int i, uint64_t seed){
        if(i < 0 || i >= size()) return;
        std::vector<bool> w(size(), false);
        w[i] = true;
        generate(seed, w);
    }

    // NumChords: keeps the chords there are; new ones are generated to fit
    void setNumChords(int n, uint64_t seed){
        n = std::clamp(n, 1, MAX_CHORDS);
        const int old = size();
        s.numChords = n;
        resizeSlots(n);
        if(n > old){
            std::vector<bool> w(n, false);
            for(int i = old; i < n; i++) w[i] = true;
            generate(seed, w);
        }else changed();
    }

    bool setChordText(int i, const std::string& text){
        Chord c;
        if(i < 0 || i >= size() || !parseChord(text, c)) return false;
        slots[i].chord = c;
        slots[i].locked = true;
        changed();
        return true;
    }

    // Replace the bank with chords (from text or the AI)
    void setChords(const std::vector<Chord>& chords){
        if(chords.empty()) return;
        s.numChords = std::min((int)chords.size(), MAX_CHORDS);
        slots.clear();
        for(int i = 0; i < s.numChords; i++) slots.push_back({chords[i], false});
        changed();
    }

    // A new key moves the chords with it
    void setKey(int k){
        k = pc(k);
        const int d = k - s.key;
        s.key = k;
        if(d == 0) return;
        for(auto& sl : slots){
            sl.chord.root = pc(sl.chord.root + d);
            if(sl.chord.bass >= 0) sl.chord.bass = pc(sl.chord.bass + d);
        }
        changed();
    }

    void move(int from, int to){
        if(from < 0 || to < 0 || from >= size() || to >= size() || from == to) return;
        Slot sl = slots[from];
        slots.erase(slots.begin() + from);
        slots.insert(slots.begin() + to, sl);
        changed();
    }

    void erase(int i){
        if(i < 0 || i >= size() || size() <= 1) return;
        slots.erase(slots.begin() + i);
        s.numChords = size();
        changed();
    }
    void duplicate(int i){
        if(i < 0 || i >= size() || size() >= MAX_CHORDS) return;
        slots.insert(slots.begin() + i + 1, slots[i]);
        s.numChords = size();
        changed();
    }

    void revoice(){
        const int n = size();
        voicings.assign(n, Voicing{});
        tensions.assign(n, 0.0f);
        const Key k = key();
        for(int i = 0; i < n; i++) tensions[i] = tensionOf(slots[i].chord, k);
        if(n == 0) return;
        // twice around the loop, so the first chord follows the last
        Voicing prev;
        bool have = false;
        for(int pass = 0; pass < (s.voiceLeading && n > 1 ? 2 : 1); pass++)
            for(int i = 0; i < n; i++){
                voicings[i] = voiceChord(slots[i].chord, s, have ? &prev : nullptr);
                prev = voicings[i];
                have = true;
            }
    }

    void changed(){ revoice(); revision++; }

    // ── Outputs for slot i (Transpose added by the node)
    int wrap(int i) const { const int n = size(); return n == 0 ? 0 : ((i % n) + n) % n; }
    std::vector<float> pitch(int i) const {
        std::vector<float> v;
        if(voicings.empty()) return v;
        const auto& vo = voicings[wrap(i)];
        if(s.bass) v.push_back((float)vo.bass);
        for(int x : vo.upper) v.push_back((float)x);
        return v;
    }
    float bass(int i) const { return voicings.empty() ? 0.0f : (float)voicings[wrap(i)].bass; }
    float root(int i) const { return slots.empty() ? 0.0f : (float)slots[wrap(i)].chord.root; }
    std::vector<float> scale(int i) const { return slots.empty() ? std::vector<float>{} : chordScale(slots[wrap(i)].chord, key()); }
    float tension(int i) const { return tensions.empty() ? 0.0f : tensions[wrap(i)]; }
    std::string name(int i) const {
        if(slots.empty()) return "";
        const Chord& c = slots[wrap(i)].chord;
        return c.name(spellFlats(c, key()));
    }
    std::string romanAt(int i) const { return slots.empty() ? "" : roman(slots[wrap(i)].chord, key()); }

    std::string progressionText() const {
        std::string t;
        for(int i = 0; i < size(); i++) t += (i ? " " : "") + name(i);
        return t;
    }

    // ── State
    nlohmann::json toJson() const {
        nlohmann::json j;
        j["settings"] = s.toJson();
        j["slots"] = nlohmann::json::array();
        for(const auto& sl : slots)
            j["slots"].push_back({{"root", sl.chord.root}, {"bass", sl.chord.bass}, {"iv", sl.chord.iv},
                                  {"quality", sl.chord.quality}, {"locked", sl.locked}});
        return j;
    }
    void fromJson(const nlohmann::json& j){
        if(j.contains("settings") && j["settings"].is_object()) s.fromJson(j["settings"]);
        if(j.contains("slots") && j["slots"].is_array() && !j["slots"].empty()){
            slots.clear();
            for(const auto& o : j["slots"]){
                if((int)slots.size() >= MAX_CHORDS) break;
                Slot sl;
                sl.chord.root = pc(o.value("root", 0));
                sl.chord.bass = o.value("bass", -1);
                sl.chord.quality = o.value("quality", std::string());
                if(o.contains("iv") && o["iv"].is_array() && !o["iv"].empty()) sl.chord.iv = o["iv"].get<std::vector<int>>();
                sl.locked = o.value("locked", false);
                slots.push_back(sl);
            }
            s.numChords = (int)slots.size();
        }
        changed();
    }

private:
    void resizeSlots(int n){
        while((int)slots.size() < n) slots.push_back({slots.empty() ? makeChord(s.key, "") : slots.back().chord, false});
        if((int)slots.size() > n) slots.resize(n);
    }
};

} // namespace harmonybox
