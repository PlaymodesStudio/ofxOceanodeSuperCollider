#pragma once
//
//  scPolycombBetaPitch.h
//  ofxOceanodeSuperCollider
//
//  polycombBetaBox's pitch: one PITCH MAP per set (the oscillators, the
//  resonators), all under ONE law (PolyComb 10's), and the arrays the SynthDef
//  reads (polycombbetabox.scd and polycombBetaParts.scd, PITCH block):
//
//      Map            what a person edits: per set the Notes law (Scale steps,
//                     Harmonic series, Key map, Incoming pitches) and its table,
//                     Root, Shift, Octave; which step each voice plays (Shape:
//                     Ramp / Triangle / Sine over the voices, or Custom: each
//                     voice's own step and its own offset in semitones); four
//                     general details (Lowest note, Key follow, Whole keys, Round
//                     pitch); what moves (random index / octave / key / transpose,
//                     glide between scale notes, redraws on the clock); the Harmony
//                     steps and their clocks.
//      migrate()      a sound saved before the single law -> a Map that plays the
//                     same notes: a version-1 map (Law + Rules, scPolycombBetaPitchV1.h)
//                     or the controls before the map. What those laws did with the
//                     voices at rest (1.7's places from 1, its circle and bend, PolyComb
//                     6 / 7's rounded places and Repeat, a first voice lower, 1.7's own
//                     harmonic base) is baked into the map: Shift, a Ramp where one gives
//                     the same numbers, else Custom (steps x Step, offsets).
//      pitchArrays()  a Map -> \pgeo \poff \pset \pseq \ptab: the static part, at
//                     frame rate. The SynthDef keeps every moving part (random draws,
//                     clocks, steps, glides, Mono LFO to pitch) and the law itself.
//      notes()        the SynthDef's PITCH block again, here (float32, the same
//                     operations): each voice's note for given draws (the window;
//                     tools/polycombbeta/pitchdesign/onelaw_test.py).
//
//  Plain C++ (no openFrameworks): the native test compiles it alone.
//
//  The arrays (plain NamedControls of the SynthDef, sent only when they change; at
//  synth creation they are /s_new arguments):
//    \pgeo  48   per voice, [0..23] oscillators, [24..47] resonators: the shape's place
//                before Step (Ramp / Triangle / Sine over the voices, rounded), or with
//                Custom the voice's own step (any number: added after the index's
//                rounding, so a fraction or a negative step plays as it is).
//    \poff  48   per voice, semitones added to the voice's note after the law (Custom).
//
//  Exactness: the C++ here rounds every product and sum on its own, as scsynth does (fp contract off below), so the
//  notes it computes are the SynthDef's to the bit; the migration compares them bit for bit.
//    \pset  64   32 settings per set (SetSlot below), oscillators at 0.
//    \pseq  80   the clocks, Gate Trans, the Transpose target on the resonators, and per step and set the table's
//                address and size, the step's inversion and root (SeqSlot).
//    \ptab  396  12 tables x (size, 32 values): user tables and the global bank's.
//                A table's address: a library row r at 12 r, a \ptab table t at
//                744 + 33 t + 1.
//    \ext   42   per note: [0] Played notes (1 the oscillators, 2 the resonators,
//                3 both), [16..39] each voice's played note (ExtSlot).
//

#include "scPolycombBetaPitchV1.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// (float32 as scsynth computes it: every product and sum rounded on its own, never fused into one)
#pragma float_control(push)
#pragma clang fp contract(off)
namespace pcbPitch {

constexpr int NV = 24;
constexpr int LIB_ROWS = 62, LIB_SIZE = LIB_ROWS * 12;     // the SynthDef's constant tables: 62 rows of 12
constexpr int USER_A_ROW = 60, USER_B_ROW = 61;            // (their last two rows: what User A / B held before)
constexpr int DYN_TABLES = 12, DYN_STRIDE = 33, DYN_BASE = LIB_SIZE;
constexpr int GEO_SIZE = 2 * NV, OFF_SIZE = 2 * NV, SET_STRIDE = 32, SET_SIZE = 2 * SET_STRIDE, SEQ_SIZE = 80;
constexpr int TAB_SIZE = DYN_TABLES * DYN_STRIDE, EXT_SIZE = 42, MAX_STEPS = 8;

// \pset, per set (oscillators at 0, resonators at SET_STRIDE)
enum SetSlot {
    S_MODE,          // the law: 0 scale steps, 1 harmonic series, 2 key map
    S_CUSTOM,        // 1: \pgeo holds each voice's own step (Custom), added after the index's rounding
    S_STEP, S_RANDOM, S_REVERSE, S_GROUP,
    S_RANDOM_CLOCK,  // the random index drawn again on the oscillators' clock
    S_SHIFT,         // degrees (scale steps), semitones (harmonics: on the base 60; key map: before the map)
    S_OCTAVE,        // octaves after the law (the harmonic series: of its base)
    S_LOWEST,        // the lowest note a voice plays (a lower one is held there): 0, or the older laws' -140 / -37
    S_KEY_EXTRA,     // scale steps: the played note added once more (Key follow - 1: PolyComb 6's Scales & Chords followed it twice)
    S_WHOLE_KEYS,    // key map: the index taken down to its whole key (a fraction dropped) before the map

    S_OCT_RANGE, S_OCT_START, S_OCT_CLOCK, S_OCT_EACH,
    S_ON_NOTE,       // the random octave (and the oscillators' random transpose) drawn again on every note
    S_KEY_RANGE, S_KEY_START, S_KEY_CLOCK,
    S_TR_RANGE, S_TR_Q, S_TR_CLOCK,
    S_GLIDE,         // seconds: the scale note's glide (scale steps)
    S_DETUNE_CLOCK,  // the detune drawn again on the oscillators' clock
    S_STEPS,         // how many Harmony steps this set walks through (1: stays on its own scale)
    S_DETUNE_WIDE,   // semitones added to the set's Detune (the older "rndm" detune; the window shows the sum)
    S_ROUND,         // round pitch: the law + offset + detune rounded to a multiple of this (0: off)
    S_FOLLOW_OSC,    // (the resonators' set) 1: each resonator voice plays its oscillator voice's note: the oscillators' law,
                     // steps, draws, scale glide, voice glide, Round pitch and Lowest note; its own tuning after it
    S_OCT_SKIP,      // 1 - the chance that a voice takes a drawn random octave (0: every voice takes it, as before; so a
                     // SynthDef or an older node that never sends it plays as before)
    S_OCT_DIR,       // the random octave's direction: 0 up (as before), 1 down, 2 up or down
    S_TR_DIR,        // (the oscillators' set) the random transpose's direction: 0 up or down (as before), 1 up only (|x|: POLYCOMB
                     // 2025's "abs"), 2 down only
    SET_SLOTS_USED
};
// (the same slot of the resonators' set) 1: the oscillators' random transpose moves the resonators in semitones, after their
// scale (as it moves the oscillators: POLYCOMB 2025); 0: in scale degrees of their index (as before)
constexpr int S_TR_SEMITONES = S_TR_DIR;
// \pseq
// (Q_AUDITION: a held step + 1, the window's; Q_COMB_TRANSPOSE: 1 the Transpose modulation target moves the resonators' index
// too, as it moves the oscillators'; 0 the oscillators' only, as before)
enum SeqSlot { Q_STEP_BEATS, Q_REDRAW_BEATS, Q_GATE_TRANS, Q_AUDITION, Q_COMB_TRANSPOSE, Q_STEPS0 = 6 };
enum StepField { F_ADDRESS, F_SIZE, F_INVERSION, F_ROOT };
inline int seqAt(int step, int set, int field) { return Q_STEPS0 + 8 * step + 4 * set + field; }
// \ext
enum ExtSlot { E_PLAYED, E_EXTRA, E_HELD_SIZE, E_HELD0 = 3, E_HELD_ROOT = 15, E_VOICES = 16 };

// ── the library: the SynthDef's constant tables (polycombBetaBoxData::scales) ─────────────────────────
using pcbPitchV1::Library;
using pcbPitchV1::parseRows;
using pcbPitchV1::makeLibrary;
using pcbPitchV1::parseNames;
using pcbPitchV1::maskOf;
using pcbPitchV1::bankNotes;
using pcbPitchV1::bankBits;
using pcbPitchV1::BANK_BITS;
using pcbPitchV1::BANK_MAX;
using pcbPitchV1::Table;

// ── SuperCollider's float operations (scsynth: SC_InlineUnaryOp.h / SC_InlineBinaryOp.h) ─────────────
inline float scRound(float x, float q = 1.0f) { return q == 0.0f ? x : std::floor(x / q + 0.5f) * q; }
inline float scFrac(float x) { return x - std::floor(x); }
inline float scMod(float a, float b) { return b == 0.0f ? a : a - b * std::floor(a / b); }   // (b > 0 here)
inline float scSign(float x) { return x > 0.0f ? 1.0f : x < 0.0f ? -1.0f : 0.0f; }
inline float clip(float x, float lo, float hi) { return std::min(hi, std::max(lo, x)); }

// ── the map ────────────────────────────────────────────────────────────────────────────────────────────
enum Notes { ScaleSteps, Harmonics, KeyMap, PlayedNotes };
enum Shape { Ramp, Triangle, Sine, Custom };

struct Set {
    int notes = ScaleSteps;
    Table table;              // the map's own scale (Harmony step 1)
    float root = 0;           // semitones after the table (scale steps)
    float inversion = 0;      // degrees added to the index while on step 1 of the Harmony steps (with the steps off it is part of Shift)
    float shift = -5, octave = 3;
    int shape = Ramp;
    float step = 0, waves = 1, group = 0;
    bool reverse = false;
    std::array<float, NV> custom{};   // Custom: each voice's own step (any number)
    std::array<float, NV> offsets{};  // Custom: each voice's offset, semitones, after the law
    float lowest = 0;         // the lowest note a voice plays (older presets: -140 the oscillators, -37 the resonators)
    float keyFollow = 1;      // scale steps: semitones the voices move per semitone of the played note (PolyComb 6's Scales & Chords: 2)
    bool wholeKeys = false;   // key map: a fraction of the index dropped (the key below) instead of kept (PolyComb 1.7's Manual tables)
    float roundPitch = 0;     // the note (with its detune) rounded to a multiple of this many semitones (0: off)
    // motion
    float randomIndex = 23; bool randomOnClock = false;
    float octRandom = 2, octStart = 1; bool octOnClock = false, octEachVoice = false, octOnNote = false;
    float octChance = 1;      // the chance a voice takes a drawn octave (PolyComb 8's Chance); 1: all of them
    int octDir = 0;           // the drawn octave: 0 up, 1 down, 2 either way
    float keyRandom = 0, keyStart = 0; bool keyOnClock = false;
    float trRandom = 0, trQ = 3; bool trOnClock = true;
    int trDir = 0;            // (the oscillators') the random transpose: 0 up or down, 1 up only, 2 down only
    bool trSemitones = false; // (the resonators') the oscillators' random transpose moves them in semitones, not scale degrees
    float glide = 0.126f;
    bool detuneOnClock = true;
    float detuneWide = 0;     // (the set's Detune control holds the rest; the SynthDef adds them in its own order)
    bool follows = false;     // walks the Harmony steps
    // PolycombBox's motion (\pmot; 0: the ensemble's behaviour)
    float voiceGlide = 0;     // seconds: each voice glides to a new note (Lag, 60 dB time, at least 0.02 s); 0 none
    float vibRandom = 0;      // PolycombBox's vibrato law: each voice's rate Vib Rate x (1 + a random -this .. this)
    bool followInput = false; // PolycombBox's Follow Input (scale steps): the table is the held notes' pitch classes from the lowest,
                              // the voices on the lowest held note (the node: applyFollow, before pitchArrays)
    Set() { for(int v = 0; v < NV; ++v) custom[v] = float(v); }
};
struct Step { Table table; float inversion = 0, root = 0, oscRoot = 0; };   // oscRoot: the oscillators' root offset
struct Map {
    std::array<Set, 2> set;
    bool gateTrans = false;   // the played note as scale steps (Global Trans) instead of a transposition
    int steps = 1;            // Harmony steps (1: off)
    float stepBeats = 16;     // the resonators' clock: their steps and draws
    float redrawBeats = 16;   // the oscillators' clock: their steps and draws, the random index and detune redraws
    std::array<Step, MAX_STEPS> step;   // [1 .. 7]: steps 2 .. 8 ([0] unused: step 1 is each map's own)
    int vibLaw = 0;           // 0 the ensemble's Tr-Poly vibrato (a random rate up to Vib Rate, smoothed), 1 PolycombBox's
    bool detuneOnce = false;  // the detune drawn once, when the synth starts (PolycombBox), not on every note
    int extraVoices = 0;      // Incoming pitches with more voices than notes: 0 repeat the notes, 1 the last note, 2 an octave up each round
    bool voicePool = false;   // Incoming pitches + Voice Gates: each new note takes the voice silent longest; a releasing voice keeps its note
    bool combFollowsOsc = false;   // the resonators play the oscillators' notes (PolycombBox's "own map" off): \pset S_FOLLOW_OSC
    bool combTranspose = false;    // the Transpose modulation target moves the resonators' index too: \pseq Q_COMB_TRANSPOSE
    int audition = 0;         // not a setting (never saved): the Harmony step the window holds to be heard, 1 .. 8; 0 the steps run
};
enum OctDir { OctUp, OctDown, OctBoth };
enum TrDir { TrBoth, TrUp, TrDown };
// a random transpose draw as the SynthDef takes it: either way, |x| (up only) or -|x| (down only)
inline float trDirected(float x, int dir) { return dir == TrUp ? std::fabs(x) : dir == TrDown ? -std::fabs(x) : x; }
// \pmot (the SynthDef's PolycombBox motion): [osc glide, comb glide, vibrato law, osc vib random, comb vib random, detune once, 0, 0]
inline std::array<float, 8> motionArray(const Map& m) {
    return {m.set[0].voiceGlide, m.set[1].voiceGlide, float(m.vibLaw), m.set[0].vibRandom, m.set[1].vibRandom, m.detuneOnce ? 1.0f : 0.0f, 0.0f, 0.0f};
}
// Voice Pool (Incoming pitches + Voice Gates): the Pitch / Gate slots are notes, the voices a pool. A slot whose gate
// opens (or whose pitch changes while open) is a new note: it takes the voice silent longest (one never used first; all
// sounding: the one started longest ago). A closed slot releases its voice, which keeps its note and so its tail. Same
// input twice: nothing changes (the node asks from more than one place per send).
struct VoicePool {
    std::vector<int> slotOf, voiceOf;        // voice -> its slot (-1 none); slot -> its voice (-1 none)
    std::vector<float> note, slotPitch;      // each voice's note; each slot's pitch when it took its voice
    std::vector<long> since;                 // when the voice started (sounding) or was released (silent)
    std::vector<float> lastP, lastG;
    long clock = 0;
    int voices = 0;
    void reset(int n) { voices = n; slotOf.assign(n, -1); note.assign(n, 60.0f); since.assign(n, 0); voiceOf.clear(); slotPitch.clear(); lastP.clear(); lastG.clear(); clock = 0; }
    // n voices; p / g the Pitch and Gate vectors (a short Gate repeats its last value). Out: each voice's note and level.
    void update(int n, const std::vector<float>& p, const std::vector<float>& g, std::vector<float>& notes, std::vector<float>& levels) {
        if(n != voices) reset(n);
        auto at = [](const std::vector<float>& v, size_t i, float d) { return v.empty() ? d : v[std::min(i, v.size() - 1)]; };
        if(p != lastP || g != lastG) {
            lastP = p; lastG = g;
            const size_t k = p.size();
            if(voiceOf.size() < k) { voiceOf.resize(k, -1); slotPitch.resize(k, 0.0f); }
            // releases first (a closed slot, or a new pitch on an open one), so their voices can be taken by what starts now
            for(size_t i = 0; i < voiceOf.size(); ++i) {
                const int v = voiceOf[i];
                if(v < 0) continue;
                const bool open = i < k && at(g, i, 0.0f) > 0.0f;
                if(!open || p[i] != slotPitch[i]) { slotOf[v] = -1; since[v] = ++clock; voiceOf[i] = -1; }
            }
            for(size_t i = 0; i < k; ++i) {
                if(voiceOf[i] >= 0 || at(g, i, 0.0f) <= 0.0f) continue;
                int best = -1;
                for(int v = 0; v < n; ++v)    // silent longest
                    if(slotOf[v] < 0 && (best < 0 || since[v] < since[best])) best = v;
                if(best < 0)                  // all sounding: steal the oldest note
                    for(int v = 0; v < n; ++v) if(best < 0 || since[v] < since[best]) best = v;
                if(best < 0) continue;
                if(slotOf[best] >= 0) voiceOf[slotOf[best]] = -1;
                slotOf[best] = int(i); voiceOf[i] = best; slotPitch[i] = p[i]; note[best] = p[i]; since[best] = ++clock;
            }
        }
        notes.assign(n, 60.0f); levels.assign(n, 0.0f);
        for(int v = 0; v < n; ++v) {
            notes[v] = note[v];
            if(slotOf[v] >= 0) levels[v] = std::max(0.0f, at(g, size_t(slotOf[v]), 0.0f));
        }
    }
};
// the played notes shared out over the voices by the Extra voices rule (Incoming pitches)
inline float voiceNote(const std::vector<float>& notes, int v, int rule) {
    if(notes.empty()) return 60.0f;
    const int n = (int)notes.size();
    if(rule == 1) return notes[std::min(v, n - 1)];
    if(rule == 2) return notes[v % n] + 12.0f * float(v / n);
    return notes[v % n];
}
// PolycombBox's Follow Input (scPolyCombPitchMap.h follow / followRoot): the held notes (sorted, each once) -> each following
// set (scale steps) plays a User table of their pitch classes counted from the lowest one's; the node then sends the lowest held
// note as the played note (its own pitch classes and octave: PolycombBox's root + followRoot come to exactly that note).
// Returns whether any set follows (with notes held).
inline bool applyFollow(Map& m, const std::vector<float>& held) {
    if(held.empty()) return false;
    bool any = false;
    for(auto& t : m.set) {
        if(!t.followInput || t.notes != ScaleSteps) continue;
        const float low = held.front();
        int mask = 0;
        for(float n : held) { float pc = std::fmod(n - low, 12.0f); if(pc < 0) pc += 12.0f; mask |= 1 << (int(std::lround(pc)) % 12); }
        t.table.row = Table::USER_ROW; t.table.mask = mask;
        any = true;
    }
    return any;
}
// the SynthDef's law of a set (Played notes: replaced by the voices' notes; the law under it does not matter)
inline int modeOf(const Map& m, int s) {
    const int n = m.set[s].notes;
    return n == Harmonics ? 1 : n == KeyMap ? 2 : 0;
}

// ── the map as parameters (the node's controls, its snapshots, the bank files) ─────────────────────────
// One table for the node, the bank converter and the tests (pitch_native "fields"). Keys: Osc_Map_* / Comb_Map_*
// per set, Pitch_* for the instrument; a saved sound with them carries "Pitch_Map_Version" (MAP_VERSION). A sound
// with version 1 (Law and Rules) or without the marker (the older controls) goes through migrate().
constexpr int MAP_VERSION = 2;
constexpr const char* MAP_MARKER = "Pitch_Map_Version";
constexpr int USER_TABLE = LIB_ROWS;     // the Scale choice "User": the map's own notes (its User mask)
constexpr int BANK_TABLE = LIB_ROWS + 1; // the Scale choice "a scale or chord of the global bank": the notes in its _Bank field
using pcbPitchV1::scaleValue;
using pcbPitchV1::putScale;
enum FieldKind { KFloat, KInt, KBool };
struct Field {
    std::string key, label, tip;
    int kind = KFloat;
    float min = 0, max = 1;
    int set = -1;                         // 0 the oscillators, 1 the resonators, -1 the instrument
    std::function<float(const Map&)> get;
    std::function<void(Map&, float)> put;
};
inline const std::vector<Field>& fields() {
    static std::vector<Field> f;
    if(!f.empty()) return f;
    auto add = [&](const std::string& key, const std::string& label, int kind, float lo, float hi, int set, const std::string& tip,
                   std::function<float(const Map&)> get, std::function<void(Map&, float)> put) {
        Field x; x.key = key; x.label = label; x.kind = kind; x.min = lo; x.max = hi; x.set = set; x.tip = tip; x.get = get; x.put = put;
        f.push_back(x);
    };
    auto onoff = [](float v) { return v > 0.5f; };
    for(int s = 0; s < 2; ++s) {
        const std::string p = s == 0 ? "Osc_Map_" : "Comb_Map_";
        const std::string who = s == 0 ? "Oscillators" : "Resonators";
#define PCB_F(member) [s](const Map& m) { return float(m.set[s].member); }, [s](Map& m, float v) { m.set[s].member = v; }
#define PCB_I(member) [s](const Map& m) { return float(m.set[s].member); }, [s](Map& m, float v) { m.set[s].member = int(std::lround(v)); }
#define PCB_B(member) [s](const Map& m) { return m.set[s].member ? 1.0f : 0.0f; }, [s, onoff](Map& m, float v) { m.set[s].member = onoff(v); }
        add(p + "Notes", who + " Map", KInt, 0, 3, s, "What a voice's step means: a scale degree, a harmonic number, a key of the 12 (key map), or the notes played on the Pitch input", PCB_I(notes));
        add(p + "Scale", who + " Scale", KInt, 0, BANK_TABLE, s, "The scale or chord: User (the notes drawn on the keyboard), one of the global bank's scales and chords, or PolyComb's own tables",
            [s](const Map& m) { return scaleValue(m.set[s].table); }, [s](Map& m, float v) { putScale(m.set[s].table, v); });
        add(p + "User", who + " User Notes", KInt, 1, 4095, s, "The User scale's notes (bit k: k semitones above the root)",
            [s](const Map& m) { return float(std::max(1, m.set[s].table.mask)); }, [s](Map& m, float v) { m.set[s].table.mask = std::clamp(int(std::lround(v)), 1, 4095); });
        add(p + "Bank", who + " Bank Notes", KInt, 0, BANK_MAX, s, "The notes of the scale or chord picked from the global bank (bit k: k semitones above the root, up to 23)",
            [s](const Map& m) { return float(m.set[s].table.bank); }, [s](Map& m, float v) { m.set[s].table.bank = std::clamp(int(std::lround(v)), 0, BANK_MAX); });
        add(p + "Root", who + " Root", KFloat, -12, 12, s, "Semitones added after the scale: its key", PCB_F(root));
        add(p + "Shift", who + " Shift", KFloat, -127, 127, s, "Moves every voice along the map: scale degrees (Scale), semitones (Harmonic series: on its base, 60; Key map: before the map)", PCB_F(shift));
        add(p + "Inversion", who + " Step 1 Inversion", KFloat, -12, 12, s, "Degrees added while the Harmony steps play step 1", PCB_F(inversion));
        add(p + "Octave", who + " Octave", KFloat, -8, 8, s, "Octaves added after the scale or key map (the resonators' also lift the harmonic series)", PCB_F(octave));
        add(p + "Shape", who + " Index Shape", KInt, 0, 3, s, "How the steps run across the voices: Ramp, Triangle, Sine, or Custom (each voice's own step and offset, drawn)", PCB_I(shape));
        add(p + "Step", who + " Step", KFloat, -12, 12, s, "Steps of the scale (or harmonics) between neighbouring voices; Custom: the drawn steps times this", PCB_F(step));
        add(p + "Waves", who + " Num Waves", KFloat, 0.1f, 16, s, "How many times the shape runs across the voices", PCB_F(waves));
        add(p + "Reverse", who + " Reverse", KBool, 0, 1, s, "The voices take the steps from the last one", PCB_B(reverse));
        add(p + "Group", who + " Group Size", KFloat, 0, 12, s, "Rounds every voice's step to a multiple of this (0: off)", PCB_F(group));
        add(p + "Lowest", who + " Lowest Note", KFloat, -140, 60, s, "A voice never plays below this note: a lower one is held here (0: 8.2 Hz; PolyComb 1.7 .. 7 let the oscillators fall to -140, the resonators to -37)", PCB_F(lowest));
        add(p + "Round", who + " Round Pitch", KFloat, 0, 12, s, "Rounds each note, with its detune and what moves it, to a multiple of this many semitones (0: off)", PCB_F(roundPitch));
        add(p + "Whole_Keys", who + " Whole Keys", KBool, 0, 1, s, "Key map: between two keys, take the key below and drop the fraction (PolyComb 1.7's Manual tables) instead of the nearest key with the fraction kept", PCB_B(wholeKeys));
        add(p + "Key_Follow", who + " Key Follow", KFloat, 0, 2, s, "Scale steps: how many semitones the voices move for each semitone of the played note (1; PolyComb 6's Scales & Chords: 2)", PCB_F(keyFollow));
        add(p + "Random", who + " Random Index", KFloat, 0, 127, s, "Each voice a random 0 .. this many steps higher, drawn again on every note", PCB_F(randomIndex));
        add(p + "Random_Clock", who + " Random Index On Clock", KBool, 0, 1, s, "The random index is also drawn again on every tick of the redraw clock", PCB_B(randomOnClock));
        add(p + "Oct_Random", who + " Random Octave", KFloat, 0, 4, s, "A random 0 .. this many octaves up", PCB_F(octRandom));
        add(p + "Oct_Start", who + " Random Octave Start", KFloat, 0, 4, s, "The random octave before its first draw", PCB_F(octStart));
        add(p + "Oct_Clock", who + " Random Octave On Clock", KBool, 0, 1, s, "The random octave is drawn again on every tick", PCB_B(octOnClock));
        add(p + "Oct_Each", who + " Random Octave Each Voice", KBool, 0, 1, s, "Every voice draws its own random octave", PCB_B(octEachVoice));
        add(p + "On_Note", who + " Redraw On Note", KBool, 0, 1, s, "The random octave (and transpose) are drawn again on every note", PCB_B(octOnNote));
        add(p + "Key_Random", who + " Random Key", KFloat, 0, 12, s, "A random -this .. this degrees for all voices", PCB_F(keyRandom));
        // (the SynthDef reads the random key's start value only for the resonators and the random transpose only for the
        // oscillators: Osc_Map_Key_Start and Comb_Map_Tr_* are no parameters; a saved sound's copies of them are ignored)
        if(s == 1) add(p + "Key_Start", who + " Random Key Start", KFloat, -12, 12, s, "The random key before its first draw", PCB_F(keyStart));
        add(p + "Key_Clock", who + " Random Key On Clock", KBool, 0, 1, s, "The random key is drawn again on every tick (the resonators: of the steps' clock)", PCB_B(keyOnClock));
        if(s == 0) {
            add(p + "Tr_Random", who + " Random Transpose", KFloat, 0, 12, s, "A random -this .. this semitones for all voices (also moves the resonators' steps)", PCB_F(trRandom));
            add(p + "Tr_Q", who + " Random Transpose Step", KFloat, 0, 12, s, "The random transpose rounded to a multiple of this", PCB_F(trQ));
            add(p + "Tr_Clock", who + " Random Transpose On Clock", KBool, 0, 1, s, "The random transpose is drawn again on every tick", PCB_B(trOnClock));
        }
        add(p + "Glide", who + " Scale Glide", KFloat, 0.0001f, 8, s, "Seconds: how a voice glides to a new scale note", PCB_F(glide));
        add(p + "Detune_Clock", who + " Detune On Clock", KBool, 0, 1, s, "The detune is drawn again on every tick of the redraw clock", PCB_B(detuneOnClock));
        add(p + "Detune_Wide", who + " Detune Wide", KFloat, 0, 48, s, "Semitones added to Detune (the window shows the sum)", PCB_F(detuneWide));
        add(p + "Follows", who + " Follow Steps", KBool, 0, 1, s, "The map walks the Harmony steps", PCB_B(follows));
        add(p + "Oct_Chance", who + " Random Octave Chance", KFloat, 0, 1, s, "The chance that a voice takes a drawn random octave (PolyComb 8's Chance; 1: every voice)", PCB_F(octChance));
        add(p + "Oct_Dir", who + " Random Octave Direction", KInt, 0, 2, s, "Where a drawn random octave goes: up, down, or either way", PCB_I(octDir));
        add(p + "Voice_Glide", who + " Voice Glide", KFloat, 0, 10, s, "PolycombBox: seconds each voice takes to glide to a new note (0: none)", PCB_F(voiceGlide));
        add(p + "Vib_Random", who + " Vib Random", KFloat, 0, 1, s, "PolycombBox vibrato: each voice's rate Vib Rate x (1 +- a random part up to this)", PCB_F(vibRandom));
        // (2026-12-26, added last: a saved sound without them plays as before)
        if(s == 0) add(p + "Tr_Dir", who + " Random Transpose Direction", KInt, 0, 2, s, "Where the random transpose goes: up or down, up only (POLYCOMB 2025's |x|), or down only", PCB_I(trDir));
        else add(p + "Tr_Semitones", who + " Random Transpose In Semitones", KBool, 0, 1, s,
                 "The oscillators' random transpose moves the resonators by the same semitones, after their scale (as it moves the oscillators), instead of by scale degrees of their index", PCB_B(trSemitones));
        // (2026-12-26, added last) PolycombBox's Follow Input
        add(p + "Follow_Input", who + " Follow Input", KBool, 0, 1, s,
            "Scale steps: the scale is the notes held on the Pitch input (from the lowest held note), and the voices sit on the lowest held note (PolycombBox)", PCB_B(followInput));
#undef PCB_F
#undef PCB_I
#undef PCB_B
    }
    add("Comb_Map_Follow_Osc", "Resonators Follow The Oscillators", KBool, 0, 1, 1,
        "Each resonator voice plays its oscillator voice's note (the oscillators' map, steps, random draws and glides); the resonators' own Transpose, Fine, Detune and Vibrato on top",
        [](const Map& m) { return m.combFollowsOsc ? 1.0f : 0.0f; }, [](Map& m, float v) { m.combFollowsOsc = v > 0.5f; });
    add("Comb_Map_Transpose_Target", "Transpose Target Moves The Resonators", KBool, 0, 1, 1,
        "The Transpose modulation target (an LFO routed to Transpose in the matrix) moves the resonators' index too, by the same degrees (key map: semitones), as it moves the oscillators'",
        [](const Map& m) { return m.combTranspose ? 1.0f : 0.0f; }, [](Map& m, float v) { m.combTranspose = v > 0.5f; });
    add("Pitch_Gate_Trans", "Played Note As Steps", KBool, 0, 1, -1, "The played note moves the voices through the scale instead of transposing them",
        [](const Map& m) { return m.gateTrans ? 1.0f : 0.0f; }, [](Map& m, float v) { m.gateTrans = v > 0.5f; });
    add("Pitch_Steps", "Harmony Steps", KInt, 1, MAX_STEPS, -1, "How many Harmony steps (1: off)",
        [](const Map& m) { return float(m.steps); }, [](Map& m, float v) { m.steps = std::clamp(int(std::lround(v)), 1, MAX_STEPS); });
    add("Pitch_Step_Beats", "Steps Every", KFloat, 0.04f, 64, -1, "Beats per step (the resonators' clock: their steps and random draws)",
        [](const Map& m) { return m.stepBeats; }, [](Map& m, float v) { m.stepBeats = v; });
    add("Pitch_Redraw_Beats", "Redraw Every", KFloat, 0.04f, 64, -1, "Beats per tick of the oscillators' clock: their steps, random draws, random index and detune redraws",
        [](const Map& m) { return m.redrawBeats; }, [](Map& m, float v) { m.redrawBeats = v; });
    add("Pitch_Vibrato_Law", "Vibrato Law", KInt, 0, 1, -1, "The voices' own vibrato: the ensemble's (a random rate up to Vib Rate, smoothed) or PolycombBox's (Vib Rate x (1 +- Vib Random))",
        [](const Map& m) { return float(m.vibLaw); }, [](Map& m, float v) { m.vibLaw = std::clamp(int(std::lround(v)), 0, 1); });
    add("Pitch_Detune_Once", "Detune Once", KBool, 0, 1, -1, "The voices' detune is drawn once, when the synth starts (PolycombBox), instead of on every note",
        [](const Map& m) { return m.detuneOnce ? 1.0f : 0.0f; }, [](Map& m, float v) { m.detuneOnce = v > 0.5f; });
    add("Pitch_Extra_Voices", "Extra Voices", KInt, 0, 2, -1, "Incoming pitches with more voices than notes: repeat the notes, the last note (PolycombBox), or an octave up each round",
        [](const Map& m) { return float(m.extraVoices); }, [](Map& m, float v) { m.extraVoices = std::clamp(int(std::lround(v)), 0, 2); });
    add("Pitch_Voice_Pool", "Voice Pool", KBool, 0, 1, -1, "Incoming pitches with Voice Gates: each new note takes the voice that has been silent longest, and a releasing voice keeps its note until its tail ends (the voice count is the pool: more voices than notes leave room for the tails)",
        [](const Map& m) { return m.voicePool ? 1.0f : 0.0f; }, [](Map& m, float v) { m.voicePool = v > 0.5f; });
    for(int k = 1; k < MAX_STEPS; ++k) {
        const std::string p = "Pitch_Step_" + std::to_string(k + 1) + "_";
        const std::string n = "Step " + std::to_string(k + 1);
        add(p + "Scale", n + " Scale", KInt, 0, BANK_TABLE, -1, "The scale or chord of this step; User: its own notes",
            [k](const Map& m) { return scaleValue(m.step[k].table); }, [k](Map& m, float v) { putScale(m.step[k].table, v); });
        add(p + "User", n + " User Notes", KInt, 1, 4095, -1, "This step's User notes (bit k: k semitones)",
            [k](const Map& m) { return float(std::max(1, m.step[k].table.mask)); }, [k](Map& m, float v) { m.step[k].table.mask = std::clamp(int(std::lround(v)), 1, 4095); });
        add(p + "Bank", n + " Bank Notes", KInt, 0, BANK_MAX, -1, "The notes of this step's scale or chord from the global bank (bit k: k semitones, up to 23)",
            [k](const Map& m) { return float(m.step[k].table.bank); }, [k](Map& m, float v) { m.step[k].table.bank = std::clamp(int(std::lround(v)), 0, BANK_MAX); });
        add(p + "Inversion", n + " Inversion", KFloat, -12, 12, -1, "Degrees added on this step",
            [k](const Map& m) { return m.step[k].inversion; }, [k](Map& m, float v) { m.step[k].inversion = v; });
        add(p + "Root", n + " Root", KFloat, -12, 12, -1, "Semitones added on this step",
            [k](const Map& m) { return m.step[k].root; }, [k](Map& m, float v) { m.step[k].root = v; });
        add(p + "Osc_Root", n + " Oscillators Root", KFloat, -24, 24, -1, "Semitones the oscillators add to this step's root",
            [k](const Map& m) { return m.step[k].oscRoot; }, [k](Map& m, float v) { m.step[k].oscRoot = v; });
    }
    return f;
}
// The Custom shape's two lists per set: 24 values each (a vector parameter of the node, saved as a JSON array)
struct VectorField {
    std::string key, label, tip;
    int set = 0;
    bool offsets = false;            // false: the voices' steps, true: their offsets (semitones)
    float min = -256, max = 256;
    std::array<float, NV>& of(Map& m) const { return offsets ? m.set[set].offsets : m.set[set].custom; }
    const std::array<float, NV>& of(const Map& m) const { return offsets ? m.set[set].offsets : m.set[set].custom; }
};
inline const std::vector<VectorField>& vectorFields() {
    static const std::vector<VectorField> f = [] {
        std::vector<VectorField> out;
        for(int s = 0; s < 2; ++s) {
            const std::string p = s == 0 ? "Osc_Map_" : "Comb_Map_";
            const std::string who = s == 0 ? "Oscillators" : "Resonators";
            out.push_back({p + "Custom", who + " Custom Steps", "Custom: each voice's own step (scale degrees, harmonic numbers or keys), times Step", s, false, -256, 256});
            out.push_back({p + "Offsets", who + " Custom Offsets", "Custom: each voice's offset after the law, semitones (12 = an octave)", s, true, -96, 96});
        }
        return out;
    }();
    return f;
}
// a map from its parameters (missing ones: the map `base`); vectors: a list of 24 by key
inline Map fromParams(const std::function<bool(const std::string&, float&)>& value, Map base = Map(),
                      const std::function<bool(const std::string&, std::vector<float>&)>& vector = nullptr) {
    for(const auto& f : fields()) { float v; if(value(f.key, v)) f.put(base, v); }
    if(vector)
        for(const auto& f : vectorFields()) {
            std::vector<float> v;
            if(!vector(f.key, v)) continue;
            auto& to = f.of(base);
            for(int i = 0; i < NV; ++i) if(i < (int)v.size()) to[i] = v[i];
        }
    return base;
}

// ── a map -> the SynthDef's arrays ─────────────────────────────────────────────────────────────────────
struct Arrays {
    std::array<float, GEO_SIZE> geo{};
    std::array<float, OFF_SIZE> off{};
    std::array<float, SET_SIZE> set{};
    std::array<float, SEQ_SIZE> seq{};
    std::array<float, TAB_SIZE> tab{};
    int played = 0;            // \ext[0]: 1 the oscillators, 2 the resonators play the played notes
};
inline int voicesOf(float voices) { return std::clamp(int(scRound(voices)), 1, NV); }

// each voice's place before Step: the shape over the voices, rounded (float32, the SynthDef's operations), or Custom's
// own steps (Reverse: taken from the last sounding voice)
inline void geometry(const Map& m, int s, float voices, float* out) {
    const Set& t = m.set[s];
    const int nv = voicesOf(voices);
    const float n = float(nv);
    if(t.shape == Custom) {
        for(int v = 0; v < NV; ++v) out[v] = t.reverse && v < nv ? t.custom[nv - 1 - v] : t.custom[v];
        return;
    }
    const float half = n * 0.5f;
    const float l = std::max(t.waves, 0.1f);
    const float k = n / (2.0f * l);
    const int shape = std::clamp(t.shape, 0, 2);
    for(int v = 1; v <= NV; ++v) {
        const float p = scFrac((float(v - 1) / n) * l);
        const float saw = (2.0f * p) - 1.0f;
        const float sel = shape == Ramp ? saw : shape == Triangle ? std::fabs(saw) : std::sin(6.2831855f * p) * 0.5f;
        out[v - 1] = s == 1 ? scRound((sel * k) + half) : scRound((sel + 1.0f) * k);
    }
}
inline Arrays pitchArrays(const Map& m, float voices, const Library& lib) {
    Arrays a;
    const int nv = voicesOf(voices);
    int dynamic = 0;
    auto place = [&](const Table& t, float& address, float& size) {
        if(!t.dynamic()) { address = float(12 * std::clamp(t.row, 0, LIB_ROWS - 1)); size = float(lib.size(t.row)); return; }
        const int slot = std::min(dynamic++, DYN_TABLES - 1);
        const auto notes = t.notes();
        a.tab[DYN_STRIDE * slot] = float(notes.size());
        for(size_t k = 0; k < notes.size() && k < 32; ++k) a.tab[DYN_STRIDE * slot + 1 + k] = notes[k];
        address = float(DYN_BASE + DYN_STRIDE * slot + 1);
        size = float(notes.size());
    };
    for(int s = 0; s < 2; ++s) {
        const Set& t = m.set[s];
        const bool custom = t.shape == Custom;
        float* p = a.set.data() + SET_STRIDE * s;
        geometry(m, s, voices, a.geo.data() + NV * s);
        for(int v = 0; v < NV; ++v) a.off[NV * s + v] = custom ? (t.reverse && v < nv ? t.offsets[nv - 1 - v] : t.offsets[v]) : 0.0f;
        p[S_MODE] = float(modeOf(m, s));
        p[S_CUSTOM] = custom ? 1.0f : 0.0f;
        p[S_STEP] = t.step; p[S_RANDOM] = t.randomIndex; p[S_REVERSE] = (t.reverse && !custom) ? 1.0f : 0.0f; p[S_GROUP] = t.group;
        p[S_RANDOM_CLOCK] = t.randomOnClock ? 1.0f : 0.0f;
        p[S_SHIFT] = t.shift; p[S_OCTAVE] = t.octave; p[S_LOWEST] = t.lowest; p[S_KEY_EXTRA] = t.keyFollow - 1.0f;
        p[S_WHOLE_KEYS] = t.wholeKeys ? 1.0f : 0.0f;
        p[S_ROUND] = t.roundPitch;
        p[S_OCT_RANGE] = t.octRandom; p[S_OCT_START] = t.octStart; p[S_OCT_CLOCK] = t.octOnClock ? 1.0f : 0.0f;
        p[S_OCT_EACH] = t.octEachVoice ? 1.0f : 0.0f; p[S_ON_NOTE] = t.octOnNote ? 1.0f : 0.0f;
        p[S_KEY_RANGE] = t.keyRandom; p[S_KEY_START] = t.keyStart; p[S_KEY_CLOCK] = t.keyOnClock ? 1.0f : 0.0f;
        p[S_TR_RANGE] = t.trRandom; p[S_TR_Q] = t.trQ; p[S_TR_CLOCK] = t.trOnClock ? 1.0f : 0.0f;
        p[S_GLIDE] = t.glide; p[S_DETUNE_CLOCK] = t.detuneOnClock ? 1.0f : 0.0f;
        p[S_STEPS] = float(t.follows ? std::clamp(m.steps, 1, MAX_STEPS) : 1);
        p[S_DETUNE_WIDE] = t.detuneWide;
        p[S_OCT_SKIP] = 1.0f - std::clamp(t.octChance, 0.0f, 1.0f); p[S_OCT_DIR] = float(std::clamp(t.octDir, 0, 2));
        if(s == 1) p[S_FOLLOW_OSC] = m.combFollowsOsc ? 1.0f : 0.0f;
        p[S_TR_DIR] = s == 0 ? float(std::clamp(t.trDir, 0, 2)) : (t.trSemitones ? 1.0f : 0.0f);   // (S_TR_SEMITONES on the resonators)
        if(t.notes == PlayedNotes) a.played |= 1 << s;
    }
    a.seq[Q_STEP_BEATS] = m.stepBeats;
    a.seq[Q_REDRAW_BEATS] = m.redrawBeats;
    a.seq[Q_GATE_TRANS] = m.gateTrans ? 1.0f : 0.0f;
    a.seq[Q_AUDITION] = float(std::clamp(m.audition, 0, MAX_STEPS));
    a.seq[Q_COMB_TRANSPOSE] = m.combTranspose ? 1.0f : 0.0f;
    // the steps' tables: a user or bank table gets a \ptab slot (each map's own first, then the steps'). A step's table
    // is one slot for both sets, so at most 2 + 7 = 9 of the 12 slots are ever used: \ptab cannot overflow.
    for(int k = 0; k < MAX_STEPS; ++k)
        for(int s = 0; s < 2; ++s) {
            float* q = a.seq.data();
            const Table& t = k == 0 ? m.set[s].table : m.step[k].table;
            if(k > 0 && s == 1 && t == m.step[k].table && t.dynamic()) {   // a user / bank step table: one slot for both sets
                q[seqAt(k, 1, F_ADDRESS)] = q[seqAt(k, 0, F_ADDRESS)]; q[seqAt(k, 1, F_SIZE)] = q[seqAt(k, 0, F_SIZE)];
            } else place(t, q[seqAt(k, s, F_ADDRESS)], q[seqAt(k, s, F_SIZE)]);
            q[seqAt(k, s, F_INVERSION)] = k == 0 ? m.set[s].inversion : m.step[k].inversion;
            q[seqAt(k, s, F_ROOT)] = k == 0 ? m.set[s].root : (s == 0 ? m.step[k].root + m.step[k].oscRoot : m.step[k].root);
        }
    return a;
}

// ── the PITCH block of the SynthDef, here ─────────────────────────────────────────────────────────────
// What it draws at random, given: the random index per voice (0..1), the random octave per voice (whole octaves),
// the random key of each set and the oscillators' random transpose (as it plays: its direction taken, trDirected), the step
// each set is on; and the Transpose modulation target's value (degrees: the routed LFOs x 24; the first modulation voice's).
struct Draws {
    std::array<std::array<float, NV>, 2> u{}, octave{};
    std::array<float, 2> key{};
    float transpose = 0;
    std::array<int, 2> step{};
    float modTranspose = 0;
};
// The controls added after the law: Transpose, Global Pitch Knob, Fine, Bend; per set Pitch, Octave ("8"), Fine.
struct Tuning {
    float played = 60;
    float transpose = 0, gpitch = 0, fine = 0.5f, bend = 0.5f;
    std::array<float, 2> pitch{}, octave8{}, setFine{};
    std::array<float, NV> incoming{};   // Played notes: each voice's
};
// The draws the window assumes: before the clocks draw, the start values; once a clock (or a note) draws them, the
// most likely octave and key / transpose 0
inline Draws staticDraws(const Arrays& a, float u = 0.5f) {
    Draws d;
    for(int s = 0; s < 2; ++s) {
        const float* p = a.set.data() + SET_STRIDE * s;
        const bool stepping = p[S_STEPS] > 1.5f;
        const bool drawn = p[S_OCT_CLOCK] > 0.5f || stepping || p[S_ON_NOTE] > 0.5f;
        // (the most likely draw: up |round(U(-R, R))|, down its negative, either way 0; a voice that takes it at most half
        // the time stays where it is)
        const int dir = int(std::lround(p[S_OCT_DIR]));
        const float up = std::floor(p[S_OCT_RANGE] / 2.0f + 0.5f);
        const float likely = p[S_OCT_SKIP] > 0.5f || dir == OctBoth ? 0.0f : dir == OctDown ? -up : up;
        for(int v = 0; v < NV; ++v) { d.u[s][v] = u; d.octave[s][v] = drawn ? (p[S_OCT_RANGE] > 0 ? likely : 0.0f) : p[S_OCT_START]; }
        d.key[s] = 0.0f;
    }
    const float* c = a.set.data() + SET_STRIDE;
    d.key[1] = (c[S_STEPS] > 1.5f || c[S_KEY_CLOCK] > 0.5f) ? 0.0f : c[S_KEY_START];
    return d;
}
// Index.kr on the table a set reads: the library's buffer, or \ptab's for an address from 744 on (read at
// address - 744); (int) truncation of base + index, held in the buffer
inline float tableAt(const Library& lib, const Arrays& a, float address, float index) {
    const bool dyn = address > float(DYN_BASE) - 0.5f;
    const float base = address - (dyn ? float(DYN_BASE) : 0.0f);
    const int i = int(base + index);
    return dyn ? a.tab[std::clamp(i, 0, TAB_SIZE - 1)] : lib.flat[std::clamp(i, 0, LIB_SIZE - 1)];
}
// each voice's index (the step it plays), as the SynthDef computes it: the shape's place x Step (at least 0) through
// the index's chain (+ the random index, reversed, modulo 128, rounded, rounded to Group), then + Custom's own step x
// Step (any sign). (The SynthDef adds the Mono LFO's Interval to the oscillators' Step: 0 here.)
inline float indexAt(const Arrays& a, float nf, int s, int v, float u) {
    const float* p = a.set.data() + SET_STRIDE * s;
    const float cu = p[S_CUSTOM] > 0.5f ? 1.0f : 0.0f;
    const float step = p[S_STEP] + 0.0f;
    const float stp = std::max(step, 0.0f);
    const float pd = stp * nf;
    const float g = a.geo[NV * s + v];
    const float ws = g * stp;
    float xm = (u * p[S_RANDOM]) + (ws * (1.0f - cu));
    if(p[S_REVERSE] > 0.5f) xm = pd - xm;
    return scRound(scRound(scMod(xm, 128.0f)), p[S_GROUP]) + ((g * step) * cu);
}
// every voice's oscillator and resonator note, as the SynthDef's PITCH block makes it with these draws: the law, the
// voice's offset, the tuning; without detune, vibratos, LFO 2, DELTA, glides (settled) and the Mono LFOs
inline std::array<std::vector<float>, 2> notes(const Arrays& a, float voices, const Library& lib, const Tuning& tu, const Draws& d) {
    std::array<std::vector<float>, 2> out;
    const int n = voicesOf(voices);
    const float nf = float(n);
    const float gateTrans = a.seq[Q_GATE_TRANS];
    const float noteRel = tu.played - 60.0f;
    const float noteRaw = tu.played - 60.0f;
    const float gtr = noteRel * gateTrans;
    const float gp = (noteRel * (1.0f - gateTrans)) + tu.transpose + 0.0f + tu.gpitch + 0.0f + ((tu.fine - 0.5f) * 2.0f) + ((tu.bend - 0.5f) * 24.0f);
    std::array<std::array<float, NV>, 2> octs;
    std::array<float, NV> oscLaw{};      // each oscillator voice's note before Round pitch and the tuning (Follow the oscillators)
    const bool follow = a.set[SET_STRIDE + S_FOLLOW_OSC] > 0.5f;
    // the random transpose on the resonators: scale degrees on their index (as before) or semitones after their scale; the
    // Transpose target on their index too (SynthDef: Select of the same terms, so the sums keep their order)
    const bool combSemis = a.set[SET_STRIDE + S_TR_SEMITONES] > 0.5f;
    const float combShiftT = a.seq[Q_COMB_TRANSPOSE] > 0.5f ? a.set[SET_STRIDE + S_SHIFT] + d.modTranspose : a.set[SET_STRIDE + S_SHIFT];
    for(int s = 0; s < 2; ++s) {
        const float* p = a.set.data() + SET_STRIDE * s;
        for(int v = 0; v < NV; ++v) octs[s][v] = (12.0f * d.octave[s][v]) + (12.0f * p[S_OCTAVE]);
    }
    for(int s = 0; s < 2; ++s) {
        const float* p = a.set.data() + SET_STRIDE * s;
        const int mode = std::clamp(int(std::lround(p[S_MODE])), 0, 2);
        const int st = std::clamp(d.step[s], 0, MAX_STEPS - 1);
        const float address = a.seq[seqAt(st, s, F_ADDRESS)], size = a.seq[seqAt(st, s, F_SIZE)];
        const float inversion = a.seq[seqAt(st, s, F_INVERSION)], root = a.seq[seqAt(st, s, F_ROOT)];
        out[s].resize(n);
        for(int v = 0; v < n; ++v) {
            const float x = indexAt(a, nf, s, v, d.u[s][v]);
            float tm;
            if(mode == 1) {                                        // harmonic series over 60 + Shift + the set's octaves
                const float p0 = octs[s][v] + (60.0f + p[S_SHIFT]);
                tm = clip(p0 + ((12.0f * std::log2(std::max(std::fabs(x), 1e-9f))) * scSign(x)), -127.0f, 127.0f);
            } else if(mode == 0) {                                 // scale steps
                const float add = s == 0 ? d.key[s] + p[S_SHIFT] + gtr + d.modTranspose + inversion
                                         : d.key[s] + combShiftT + gtr + 0.0f + inversion + (combSemis ? 0.0f : d.transpose);
                const float xi = x + add;
                const float o = std::floor(xi / size);
                const float post = s == 0 ? root + d.transpose + (noteRaw * p[S_KEY_EXTRA])
                                          : root + 0.0f + (noteRaw * p[S_KEY_EXTRA]) + (combSemis ? d.transpose : 0.0f);
                tm = (12.0f * o) + tableAt(lib, a, address, xi - (size * o)) + octs[s][v] + post;
            } else {                                               // key map: the nearest key's note, a fraction kept (or the key below)
                const float x0 = x + (60.0f + (s == 0 ? p[S_SHIFT] + d.modTranspose : combShiftT) + gtr);
                const float xi = p[S_WHOLE_KEYS] > 0.5f ? std::floor(x0 + 0.0001f) : x0;
                const float lo = std::floor(xi);
                const float xr = std::fabs((xi - lo) - 0.5f) < 0.0002f ? 2.0f * std::floor((lo + 1.0f) * 0.5f) : std::floor(xi + 0.5f);
                const float c = clip(xr - (12.0f * std::floor(xr / 12.0f)), 0.0f, 11.0f);
                tm = ((xi + tableAt(lib, a, address, c)) - c) + octs[s][v];
            }
            tm = tm + a.off[NV * s + v];
            if((a.played >> s) & 1) tm = tu.incoming[v] - (noteRel * (1.0f - gateTrans));
            if(s == 0) oscLaw[v] = tm;
            else if(follow) tm = oscLaw[v];
            const float q = (s == 1 && follow) ? a.set[S_ROUND] : p[S_ROUND];
            const float tq = q > 0.0f ? scRound(tm / std::max(q, 0.01f)) * q : tm;
            out[s][v] = tq + (gp + tu.pitch[s] + (12.0f * tu.octave8[s]) + tu.setFine[s]);
        }
    }
    return out;
}
// every sounding voice's index (the step it plays) for a random index u: the map's picture
inline std::vector<float> indexOf(const Arrays& a, float voices, int s, float u = 0.0f) {
    const int n = voicesOf(voices);
    std::vector<float> out(n);
    for(int v = 0; v < n; ++v) out[v] = indexAt(a, float(n), s, v, u);
    return out;
}

// the lowest note a set's voices play (the resonators following the oscillators: theirs)
inline float lowestOf(const Arrays& a, int s) {
    return (s == 1 && a.set[SET_STRIDE + S_FOLLOW_OSC] > 0.5f) ? a.set[S_LOWEST] : a.set[SET_STRIDE * s + S_LOWEST];
}

// ── fold-aways: settings that play the same as a simpler one ───────────────────────────────────────────
// The resonators' random key never drawn (no Harmony steps for them, not on their clock) stays at its start value for
// good: the SynthDef adds it to Shift (key + Shift: the same float sum either way round, and 0 + that sum is that sum),
// so it is Shift. Only under scale steps (the other laws read Shift, not the key). Bit for bit the same notes
// (tools/polycombbeta/pitchdesign/fold_test.py).
inline bool keyStartFolds(const Map& m) {
    const Set& c = m.set[1];
    const bool stepping = c.follows && std::clamp(m.steps, 1, MAX_STEPS) > 1;
    return c.notes == ScaleSteps && !c.keyOnClock && !stepping && c.keyStart != 0.0f;
}
inline bool foldKeyStart(Map& m) {
    if(!keyStartFolds(m)) return false;
    Set& c = m.set[1];
    c.shift = c.keyStart + c.shift;
    c.keyStart = 0.0f;
    return true;
}

// ── older sounds -> the single law ─────────────────────────────────────────────────────────────────────
// What a version-1 set played at rest (scPolycombBetaPitchV1.h: the law of its Law and Rules, held note C3, the
// draws at their start values), for every voice, without the tuning after the law.
struct MigrationReport { int customSets = 0, rampSets = 0, offsetVoices = 0, unmatched = 0; };
namespace detail {
inline std::array<float, NV> legacyIndex(const pcbPitchV1::Map& m, int s, float voices, const Library& lib) {
    using namespace pcbPitchV1;
    const auto a = pcbPitchV1::pitchArrays(m, voices, lib);
    const float* p = a.set.data() + SET_STRIDE * s;
    const float nf = float(pcbPitchV1::voicesOf(voices));
    const int chain = int(std::lround(p[S_CHAIN]));
    std::array<float, NV> idx{};
    for(int v = 0; v < NV; ++v) {
        const float g = a.geo[NV * s + v];
        const float stp = p[S_STEP];
        idx[v] = chain == 1 ? stp * nf * g : chain == 2 ? stp * g : pcbPitchV1::scRound(stp * g);
    }
    return idx;
}
inline Tuning neutral() { return Tuning(); }
}

// A version-1 map -> the single law, for a sound of `voices` voices. A set under PolyComb 10's rules keeps its
// settings (a harmonic oscillator set takes the resonators' octave settings: PolyComb 10 lifted it by those). A set
// under the older rules plays, at rest, the notes it played: its law becomes the single law's (Scales&Chords 6 /
// Sequence 7 -> Scale steps, Scales&Chords 6 with Key follow 2 and the resonators' random key on their clock;
// Harmonic 1.7 -> Harmonic series with its base in Shift; Manual 1.7 -> Key map with Whole keys, Scales 1.7 -> Key
// map), its voices' steps a Ramp where one gives exactly the same steps, else Custom (the steps the older index law
// gave each voice, as places x the older Step where the products are exact), and what is left over (a first voice
// lower, a step the older sequencers cut) the voices' offsets. Its random index is 0 (the older index had none), its
// octaves 0 where the older law had none, the detune no longer drawn on the clock (1.7 never did), its Lowest note
// the older laws' -140 / -37, its Round pitch kept. Not kept: PolyComb 6's octaves added after the scale glide, the
// 1.7 detune draw sequence (the detune is drawn per note as in PolyComb 10).
// `interval`: a Mono LFO moves the oscillators' Step (Interval): their steps are kept as Custom x Step, so the LFO
// still scales them as before.
inline Map migrate(const pcbPitchV1::Map& old, float voices, const Library& lib, MigrationReport* report = nullptr, bool interval = false) {
    Map m;
    m.gateTrans = old.gateTrans; m.steps = old.steps; m.stepBeats = old.stepBeats; m.redrawBeats = old.redrawBeats;
    for(int k = 0; k < MAX_STEPS; ++k) { m.step[k].table = old.step[k].table; m.step[k].inversion = old.step[k].inversion; m.step[k].root = old.step[k].root; m.step[k].oscRoot = old.step[k].oscRoot; }
    m.vibLaw = old.vibLaw; m.detuneOnce = old.detuneOnce; m.extraVoices = old.extraVoices;
    int modes[2];
    bool legacy[2];
    for(int s = 0; s < 2; ++s) {
        const auto& o = old.set[s];
        Set& t = m.set[s];
        t.table = o.table; t.root = o.root; t.inversion = o.inversion; t.shift = o.shift; t.octave = o.octave;
        t.step = o.step; t.waves = o.waves; t.group = o.group; t.reverse = o.reverse;
        t.randomIndex = o.randomIndex; t.randomOnClock = o.randomOnClock;
        t.octRandom = o.octRandom; t.octStart = o.octStart; t.octOnClock = o.octOnClock; t.octEachVoice = o.octEachVoice; t.octOnNote = o.octOnNote;
        t.keyRandom = o.keyRandom; t.keyStart = o.keyStart; t.keyOnClock = o.keyOnClock;
        t.trRandom = o.trRandom; t.trQ = o.trQ; t.trOnClock = o.trOnClock;
        t.glide = o.glide; t.detuneOnClock = o.detuneOnClock; t.detuneWide = o.detuneWide; t.follows = o.follows;
        t.voiceGlide = o.voiceGlide; t.vibRandom = o.vibRandom;
        modes[s] = pcbPitchV1::modeOf(old, s);
        legacy[s] = o.notes != pcbPitchV1::PlayedNotes && (modes[s] >= 2 || pcbPitchV1::chainOf(old, s) != 0);
        t.notes = o.notes == pcbPitchV1::PlayedNotes ? PlayedNotes : (modes[s] == 1 || modes[s] == 4) ? Harmonics : (modes[s] == 2 || modes[s] == 3) ? KeyMap : ScaleSteps;
        // PolyComb 10's shapes (its Circle was its Triangle); a played-notes set keeps a plain shape
        t.shape = o.shape == pcbPitchV1::Circle ? (o.notes == pcbPitchV1::PlayedNotes || modes[s] >= 2 ? Ramp : Triangle) : std::clamp(o.shape, 0, 2);
        // Scales&Chords 6 drew the resonators' random key on every tick of their clock (the general switch) and added the
        // played note once more inside its scale (Key follow 2)
        if(s == 1 && modes[s] == 5) t.keyOnClock = true;
        if(modes[s] == 5) t.keyFollow = 2;
        // Manual 1.7 took the key below (a fraction dropped): Whole keys
        t.wholeKeys = modes[s] == 2;
        t.roundPitch = o.roundPitch;
        if(legacy[s]) { t.randomIndex = 0; t.randomOnClock = false; t.detuneOnClock = false; }
        // the older laws let a voice fall below note 0 (the 1.7 detune draws and this were their only other marks)
        t.lowest = modes[s] > 1 ? (s == 0 ? -140.0f : -37.0f) : 0.0f;
        // the older key map and harmonic laws added no octaves of the set's own
        if(legacy[s] && t.notes != ScaleSteps) { t.octave = 0; t.octRandom = 0; t.octStart = 0; }
    }
    // PolyComb 10's harmonic series over the RESONATORS' octaves (both sets): a harmonic oscillator set takes the
    // resonators' octave settings as its own (its own were not used by that law)
    if(!legacy[0] && m.set[0].notes == Harmonics) {
        Set& o = m.set[0]; const Set& c = m.set[1];
        o.octave = c.octave; o.octRandom = c.octRandom; o.octStart = c.octStart; o.octOnClock = c.octOnClock; o.octEachVoice = c.octEachVoice;
        o.octOnNote = c.octOnNote;
        // (a resonator clock that draws the octave: the oscillators' clock draws theirs now; the steps' tick when both follow)
    }
    const float n = float(voicesOf(voices));
    for(int s = 0; s < 2; ++s) {
        if(!legacy[s]) continue;
        Set& t = m.set[s];
        if(report) report->customSets++;
        const auto idx = detail::legacyIndex(old, s, voices, lib);
        // the notes the older law played at rest
        const auto oa = pcbPitchV1::pitchArrays(old, voices, lib);
        pcbPitchV1::Tuning otu;
        const auto target = pcbPitchV1::notes(oa, voices, lib, otu, pcbPitchV1::staticDraws(oa))[s];
        // Harmonic 1.7: its own base (Base) -> Shift (the set's octaves are 0)
        if(modes[s] == 4) t.shift = old.set[s].base - 60.0f;
        const float oldStep = old.set[s].step;
        t.step = 1; t.group = 0; t.reverse = false; t.waves = 1;
        t.shape = Custom;
        for(int v = 0; v < NV; ++v) {
            float c = idx[v];
            if(modes[s] == 5 || modes[s] == 6) {    // the older sequencers cut a fraction off (with their hair)
                if(c != std::floor(c)) c = std::floor(c + 0.0001f);
            }
            t.custom[v] = c;
            t.offsets[v] = 0.0f;
        }
        // a Ramp where it gives the same steps (scale steps and key maps: from 0, the first voice's step in Shift; not
        // under a Mono LFO's Interval: a Ramp counts its places from 0, the older laws from 1)
        if(t.notes != Harmonics && !(interval && s == 0)) {
            const float first = t.custom[0], k = t.custom[1] - t.custom[0];
            bool ramp = k >= 0 && k == std::floor(k) && first == std::floor(first) && k * 23.0f < 127.5f;
            for(int v = 0; v < NV && ramp; ++v) ramp = t.custom[v] == first + k * float(v);
            if(ramp) {
                Map probe = m;
                Set& r = probe.set[s];
                r.shape = Ramp; r.step = k; r.shift = t.shift + first;
                const auto pa = pitchArrays(probe, voices, lib);
                const auto got = notes(pa, voices, lib, detail::neutral(), staticDraws(pa))[s];
                for(int v = 0; v < (int)n && ramp; ++v) ramp = got[v] == target[v];
                if(ramp) { t = r; if(report) { report->customSets--; report->rampSets++; } continue; }
            }
        }
        // Custom x the older Step where the products give the very same steps: the bars are then the voices' places
        // and Step keeps its meaning. Under a Mono LFO's Interval (the oscillators) always, so the LFO still scales the
        // steps as before: a voice whose step no product gives exactly keeps the nearest, its offset makes up the rest.
        const bool keepStep = interval && s == 0;
        if(oldStep != 0.0f && oldStep != 1.0f) {
            std::array<float, NV> places{};
            bool exact = true;
            for(int v = 0; v < NV; ++v) {
                const float want = t.custom[v];
                const float c = want / oldStep;
                places[v] = c;
                bool found = false;
                for(int k = 0; k <= 8 && !found; ++k) {
                    for(float dir : {1.0f, -1.0f}) {
                        float y = c;
                        for(int j = 0; j < k; ++j) y = std::nextafter(y, dir * INFINITY);
                        if(y * oldStep == want) { places[v] = y; found = true; break; }
                    }
                }
                exact = exact && found;
            }
            if(exact || keepStep) { t.custom = places; t.step = oldStep; }
        } else if(oldStep == 0.0f && keepStep) {
            // Step 0: every voice on the first step at rest, the LFO's Interval spreads them: the bars are the places
            const auto oa2 = pcbPitchV1::pitchArrays(old, voices, lib);
            const float* q = oa2.set.data() + pcbPitchV1::SET_STRIDE * s;
            const int chain = int(std::lround(q[pcbPitchV1::S_CHAIN]));
            for(int v = 0; v < NV; ++v) {
                const float g = oa2.geo[NV * s + v];
                t.custom[v] = chain == 1 ? n * g : g;
            }
            t.step = 0.0f;
        }
        // what is left (a first voice lower, round pitch, ...): the voices' offsets
        auto pa = pitchArrays(m, voices, lib);
        auto got = notes(pa, voices, lib, detail::neutral(), staticDraws(pa))[s];
        for(int v = 0; v < (int)n; ++v)
            if(got[v] != target[v]) { t.offsets[v] = target[v] - got[v]; if(report) report->offsetVoices++; }
        pa = pitchArrays(m, voices, lib);
        got = notes(pa, voices, lib, detail::neutral(), staticDraws(pa))[s];
        for(int v = 0; v < (int)n; ++v) if(got[v] != target[v] && report) report->unmatched++;
    }
    return m;
}
// The controls before the map (Tonal Mode, Mapping, Sequence ...: an old sound) -> the single law
inline Map migrateControls(const std::function<float(const char*)>& old, int incoming, int userA, int userB, float voices, const Library& lib,
                           MigrationReport* report = nullptr, bool interval = false) {
    return migrate(pcbPitchV1::migrate(old, incoming, userA, userB), voices, lib, report, interval);
}

} // namespace pcbPitch
#pragma float_control(pop)
