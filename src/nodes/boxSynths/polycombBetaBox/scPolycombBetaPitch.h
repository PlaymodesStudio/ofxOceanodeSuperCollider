#pragma once
//
//  scPolycombBetaPitch.h
//  ofxOceanodeSuperCollider
//
//  polycombBetaBox's pitch: one PITCH MAP per set (the oscillators, the
//  resonators), as tools/polycombbeta/pitchdesign/DESIGN.md describes it, and
//  the arrays the SynthDef reads (polycombbetabox.scd, PITCH block):
//
//      Map            what a person edits: per set the Notes law and its table,
//                     Root, Shift, Octave; which step each voice plays (Shape,
//                     Step, Waves, Reverse, Group, Bend); what moves (random
//                     index / octave / key / transpose, glide between scale
//                     notes, redraws on the clock); and for the instrument the
//                     Law (the PolyComb version whose rules play), the Harmony
//                     steps and their clocks.
//      migrate()      the older controls (Tonal Mode, Mapping, Sequence, Legacy
//                     sequencer ...) -> a Map, value for value: a preset plays
//                     the same notes afterwards.
//      pitchArrays()  a Map -> \pgeo \pset \pseq \ptab: the static part (each
//                     voice's place over the voices, the tables, the settings),
//                     computed here at frame rate. The SynthDef keeps every
//                     moving part (random draws, clocks, steps, glides, Mono LFO
//                     to pitch) and the laws' arithmetic, unchanged.
//      notes()        the SynthDef's PITCH block again, here (float32, the same
//                     operations): each voice's note for given draws. The
//                     window draws it; tools/polycombbeta/pitchdesign/notes_test
//                     checks it against the ensembles' laws for every bank
//                     preset (tools/polycomb/ensemble_pitch.py) and against the
//                     SynthDef itself (an NRT probe build).
//
//  Plain C++ (no openFrameworks): the native test compiles it alone.
//
//  The arrays (all plain NamedControls of the SynthDef, sent only when they
//  change; at synth creation they are /s_new arguments):
//    \pgeo  48   each voice's place before Step: [0..23] oscillators, [24..47]
//                resonators. Mapping (index chain 0): the wave over the voices
//                rounded (Saw / Triangle / Sinus, Waves). Legacy chains: 1
//                (1.7) (place / voices) ^ Bend; 2 (PolyComb 6 / 7 oscillators)
//                round(voices x ((place - from0) / voices) ^ Bend / Repeat);
//                3 (PolyComb 6 / 7 resonators) voices x (place / voices) ^ Bend.
//                The SynthDef multiplies by Step (+ Mono LFO Interval) as before.
//    \pset  64   32 settings per set (SetSlot below), oscillators at 0.
//    \pseq  80   the clocks, Gate Trans, and per step and set the table's
//                address and size, the step's inversion and root (SeqSlot).
//    \ptab  396  12 tables x (size, 32 values): tables that are not rows of the
//                SynthDef's constant library (user tables, the global bank's scales
//                and chords: at most 9 at once, see pitchArrays). A table's address:
//                a library row r at 12 r, a \ptab table t at 744 + 33 t + 1.
//    \ext   42   per note (the node, with the note's timetag): [0] Played notes
//                (1 the oscillators, 2 the resonators, 3 both), [16..39] each
//                voice's played note (ExtSlot).
//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace pcbPitch {

constexpr int NV = 24;
constexpr int LIB_ROWS = 62, LIB_SIZE = LIB_ROWS * 12;     // the SynthDef's constant tables: 62 rows of 12
constexpr int USER_A_ROW = 60, USER_B_ROW = 61;            // (their last two rows: what User A / B held before)
constexpr int DYN_TABLES = 12, DYN_STRIDE = 33, DYN_BASE = LIB_SIZE;
constexpr int GEO_SIZE = 2 * NV, SET_STRIDE = 32, SET_SIZE = 2 * SET_STRIDE, SEQ_SIZE = 80;
constexpr int TAB_SIZE = DYN_TABLES * DYN_STRIDE, EXT_SIZE = 42, MAX_STEPS = 8;

// \pset, per set (oscillators at 0, resonators at SET_STRIDE)
enum SetSlot {
    S_MODE,          // the law as the SynthDef computes it (its Tonal Modes: 0 Sequence, 1 Harmonic, 2 Manual 1.7, 3 Scales 1.7, 4 Harmonic 1.7, 5 Scales Chords 6, 6 Sequence 7)
    S_CHAIN,         // the index: 0 Mapping (mod 128, rounded, Group), 1 Step x voices x place, 2 Step x place, 3 round(Step x place)
    S_STEP, S_RANDOM, S_REVERSE, S_GROUP,
    S_RANDOM_CLOCK,  // the random index drawn again on the oscillators' clock
    S_SHIFT,         // degrees (scale steps), semitones (harmonics, key map)
    S_OCTAVE,        // octaves after the table (and, of the resonators, the harmonics' base octave)
    S_BASE,          // Harmonics 1.7: the pitch of harmonic 1
    S_ROUND,         // round pitch: the law + detune rounded to a multiple of this (0: off)
    S_FIRST_LOWER,   // scale steps: the first voice this many octaves lower
    S_OCT_RANGE, S_OCT_START, S_OCT_CLOCK, S_OCT_EACH,
    S_ON_NOTE,       // the random octave (and the oscillators' random transpose) drawn again on every note
    S_KEY_RANGE, S_KEY_START, S_KEY_CLOCK,
    S_TR_RANGE, S_TR_Q, S_TR_CLOCK,
    S_GLIDE,         // seconds: the scale note's glide (scale steps)
    S_DETUNE_CLOCK,  // the detune drawn again on the oscillators' clock
    S_STEPS,         // how many Harmony steps this set walks through (1: stays on its own scale)
    S_DETUNE_WIDE,   // semitones added to the set's Detune (the older "rndm" detune; the window shows the sum)
    SET_SLOTS_USED
};
// \pseq
enum SeqSlot { Q_STEP_BEATS, Q_REDRAW_BEATS, Q_GATE_TRANS, Q_STEPS0 = 6 };
enum StepField { F_ADDRESS, F_SIZE, F_INVERSION, F_ROOT };
inline int seqAt(int step, int set, int field) { return Q_STEPS0 + 8 * step + 4 * set + field; }
// \ext
enum ExtSlot { E_PLAYED, E_EXTRA, E_HELD_SIZE, E_HELD0 = 3, E_HELD_ROOT = 15, E_VOICES = 16 };

// ── the library: the SynthDef's constant tables (polycombBetaBoxData::scales) ─────────────────────────
struct Library {
    std::vector<std::vector<float>> rows;
    std::array<float, LIB_SIZE> flat{};   // as the SynthDef's LocalBuf: 12 values a row, unused ones 0
    int size(int row) const { return row >= 0 && row < (int)rows.size() ? std::max(1, (int)rows[row].size()) : 1; }
};
// "[[0.0,2.0,...],[...]]" -> rows (the generator's format: numbers only)
inline std::vector<std::vector<float>> parseRows(const char* text) {
    std::vector<std::vector<float>> rows;
    int depth = 0;
    const char* p = text;
    while(*p) {
        if(*p == '[') { if(++depth == 2) rows.emplace_back(); ++p; }
        else if(*p == ']') { --depth; ++p; }
        else if(depth == 2 && (std::isdigit((unsigned char)*p) || *p == '-' || *p == '.')) {
            char* end = nullptr;
            const float v = std::strtof(p, &end);
            rows.back().push_back(v);
            p = end > p ? end : p + 1;
        } else ++p;
    }
    return rows;
}
inline Library makeLibrary(const char* scalesJson) {
    Library lib;
    lib.rows = parseRows(scalesJson);
    for(int r = 0; r < std::min<int>(LIB_ROWS, (int)lib.rows.size()); ++r)
        for(int k = 0; k < std::min<int>(12, (int)lib.rows[r].size()); ++k) lib.flat[12 * r + k] = lib.rows[r][k];
    return lib;
}

// ── SuperCollider's float operations (scsynth: SC_InlineUnaryOp.h / SC_InlineBinaryOp.h) ─────────────
inline float scRound(float x, float q = 1.0f) { return q == 0.0f ? x : std::floor(x / q + 0.5f) * q; }
inline float scFrac(float x) { return x - std::floor(x); }
inline float scPow(float a, float b) { return a >= 0.0f ? std::pow(a, b) : -std::pow(-a, b); }
inline float scMod(float a, float b) { return b == 0.0f ? a : a - b * std::floor(a / b); }   // (b > 0 here)
inline float clip(float x, float lo, float hi) { return std::min(hi, std::max(lo, x)); }

// ── the map ────────────────────────────────────────────────────────────────────────────────────────────
enum Notes { ScaleSteps, Harmonics, KeyMap, PlayedNotes };
enum Shape { Ramp, Triangle, Sine, Circle };
enum Law { PolyComb10, PolyComb17, PolyComb6, PolyComb7 };

// The global bank's scales and chords (Supercollider/Pitchclass scales.txt / chords.txt, the files ChordBox and
// PolycombBox read) reach past the octave (m9: 0 3 7 10 14): a bank table keeps its notes as a set of semitones
// 0 .. 23, bit k = k semitones above the root (an exact whole number in a float and in the saved JSON). The table
// holds the notes themselves, not the line of the file: editing the files never changes a saved sound.
constexpr int BANK_BITS = 24, BANK_MAX = (1 << BANK_BITS) - 1;
inline std::vector<float> bankNotes(int bits) {
    std::vector<float> n;
    for(int k = 0; k < BANK_BITS; ++k) if((bits >> k) & 1) n.push_back(float(k));
    if(n.empty()) n.push_back(0.0f);
    return n;
}
// a bank entry's notes as such a set: 0 when they cannot be one (a fraction, below 0, above 23)
inline int bankBits(const std::vector<float>& notes) {
    int bits = 0;
    for(float n : notes) {
        if(n != std::floor(n) || n < 0 || n >= float(BANK_BITS)) return 0;
        bits |= 1 << int(n);
    }
    return bits;
}

// a table: a row of the library, a user table (bit k: semitone k), or a scale / chord of the global bank (its notes)
struct Table {
    enum { USER_ROW = -1, BANK_ROW = -2 };
    int row = 0;
    int mask = 0;
    int bank = 0;                          // BANK_ROW: the notes (bankNotes)
    bool user() const { return row == USER_ROW; }
    bool isBank() const { return row == BANK_ROW; }
    bool dynamic() const { return row < 0; }   // not a row of the SynthDef's library: travels in \ptab
    std::vector<float> notes() const {
        if(isBank()) return bankNotes(bank);
        std::vector<float> n;
        for(int k = 0; k < 12; ++k) if((mask >> k) & 1) n.push_back(float(k));
        if(n.empty()) n.push_back(0.0f);
        return n;
    }
    bool operator==(const Table& o) const { return row == o.row && (row >= 0 || (isBank() ? bank == o.bank : mask == o.mask)); }
};

struct Set {
    int notes = ScaleSteps;
    int flavour = 0;          // Scale steps: 0 PolyComb 10, 1 Scales&Chords 6, 2 Sequence 7 | Harmonics: 0 PolyComb 10, 1 PolyComb 1.7 | Key map: 0 drop the fraction, 1 keep it
    Table table;              // the map's own scale (Harmony step 1)
    float root = 0;           // semitones after the table
    float inversion = 0;      // degrees added to the index while on step 1 of the Harmony steps (with the steps off it is part of Shift)
    float shift = -5, octave = 3, base = 60;
    int shape = Ramp;
    float step = 0, waves = 1, group = 0, bend = 1;
    bool reverse = false;
    float roundPitch = 0, firstLower = 0;
    // motion
    float randomIndex = 23; bool randomOnClock = false;
    float octRandom = 2, octStart = 1; bool octOnClock = false, octEachVoice = false, octOnNote = false;
    float keyRandom = 0, keyStart = 0; bool keyOnClock = false;
    float trRandom = 0, trQ = 3; bool trOnClock = true;
    float glide = 0.126f;
    bool detuneOnClock = true;
    float detuneWide = 0;     // (the set's Detune control holds the rest; the SynthDef adds them in its own order)
    bool follows = false;     // walks the Harmony steps
    // PolycombBox's motion (\pmot; 0: the ensemble's behaviour)
    float voiceGlide = 0;     // seconds: each voice glides to a new note (Lag, 60 dB time, at least 0.02 s); 0 none
    float vibRandom = 0;      // PolycombBox's vibrato law: each voice's rate Vib Rate x (1 + a random -this .. this)
};
struct Step { Table table; float inversion = 0, root = 0, oscRoot = 0; };   // oscRoot: the oscillators' root offset
struct Map {
    int law = PolyComb10;     // the PolyComb version's rules (1.7 / 6 / 7: the legacy index; 6 / 7 round it)
    std::array<Set, 2> set;
    float repeat = 1;         // PolyComb 6 / 7: the oscillators' index the same for this many voices
    bool gateTrans = false;   // the played note as scale steps (Global Trans) instead of a transposition
    int steps = 1;            // Harmony steps (1: off)
    float stepBeats = 16;     // the resonators' clock: their steps and draws
    float redrawBeats = 16;   // the oscillators' clock: their steps and draws, the random index and detune redraws
    std::array<Step, MAX_STEPS> step;   // [1 .. 7]: steps 2 .. 8 ([0] unused: step 1 is each map's own)
    int vibLaw = 0;           // 0 the ensemble's Tr-Poly vibrato (a random rate up to Vib Rate, smoothed), 1 PolycombBox's
    bool detuneOnce = false;  // the detune drawn once, when the synth starts (PolycombBox), not on every note
    int extraVoices = 0;      // Incoming pitches with more voices than notes: 0 repeat the notes, 1 the last note, 2 an octave up each round
};
// \pmot (the SynthDef's PolycombBox motion): [osc glide, comb glide, vibrato law, osc vib random, comb vib random, detune once, 0, 0]
inline std::array<float, 8> motionArray(const Map& m) {
    return {m.set[0].voiceGlide, m.set[1].voiceGlide, float(m.vibLaw), m.set[0].vibRandom, m.set[1].vibRandom, m.detuneOnce ? 1.0f : 0.0f, 0.0f, 0.0f};
}
// the played notes shared out over the voices by the Extra voices rule (Incoming pitches)
inline float voiceNote(const std::vector<float>& notes, int v, int rule) {
    if(notes.empty()) return 60.0f;
    const int n = (int)notes.size();
    if(rule == 1) return notes[std::min(v, n - 1)];
    if(rule == 2) return notes[v % n] + 12.0f * float(v / n);
    return notes[v % n];
}

// the SynthDef's law of a set
inline int modeOf(const Map& m, int s) {
    const Set& t = m.set[s];
    switch(t.notes) {
        case ScaleSteps: return t.flavour == 1 ? 5 : t.flavour == 2 ? 6 : 0;
        case Harmonics:  return t.flavour == 1 ? 4 : 1;
        case KeyMap:     return t.flavour == 1 ? 3 : 2;
        default:         return m.law == PolyComb10 ? 0 : 2;   // Played notes: the law only picks the detune draws
    }
}
inline int mapLawOf(const Map& m) { return m.law >= PolyComb6 ? m.law - 1 : 0; }   // the legacy index: 0 1.7, 1 PolyComb 6, 2 PolyComb 7
// the Tonal Modes that read Global Trans (the scale-step and key-map laws)
inline bool readsGlobalTrans(int mode) { return mode == 0 || mode == 2 || mode == 3 || mode == 5 || mode == 6; }

// ── the old controls -> a map ───────────────────────────────────────────────────────────────────────────
// `old`: a SynthDef control's value by its name (\oscmode ...), its default when the sound does not store it.
// The Box's own: Incoming Pitches (0 off, 1 the oscillators, 2 the resonators, 3 both), User Scale A / B.
inline Map migrate(const std::function<float(const char*)>& old, int incoming = 0, int userA = 2741, int userB = 137) {
    Map m;
    auto i = [&](const char* k) { return int(std::lround(old(k))); };
    auto b = [&](const char* k) { return old(k) > 0.5f; };
    const int modes[2] = {i("oscmode"), i("combmode")};
    const int maplaw = std::clamp(i("maplaw"), 0, 2);
    const bool legacy = modes[0] >= 2 || modes[1] >= 2;
    m.law = legacy ? PolyComb17 + maplaw : PolyComb10;
    m.repeat = old("oscmaprept");
    m.gateTrans = b("gatetrns");
    const int oscSlots = std::clamp(i("oscslots"), 1, 4), combSlots = std::clamp(i("combslots"), 1, 4);
    m.steps = std::max(oscSlots, combSlots);
    m.stepBeats = old("combtick");
    m.redrawBeats = old("osctick");
    auto table = [&](int row) {
        Table t;
        if(row == USER_A_ROW || row == USER_B_ROW) { t.row = -1; t.mask = row == USER_A_ROW ? userA : userB; }
        else t.row = std::clamp(row, 0, LIB_ROWS - 1);
        return t;
    };
    const float gtrans = old("gtrans");
    for(int s = 0; s < 2; ++s) {
        const std::string p = s == 0 ? "osc" : "comb";
        auto v = [&](const char* k) { return old((p + k).c_str()); };
        auto vi = [&](const char* k) { return int(std::lround(v(k))); };
        Set& t = m.set[s];
        const int mode = std::clamp(modes[s], 0, 6);
        static const int notesOf[7] = {ScaleSteps, Harmonics, KeyMap, KeyMap, Harmonics, ScaleSteps, ScaleSteps};
        static const int flavourOf[7] = {0, 0, 0, 1, 1, 1, 2};
        t.notes = notesOf[mode]; t.flavour = flavourOf[mode];
        if(incoming == 3 || incoming == s + 1) t.notes = PlayedNotes;   // (Played notes keeps the flavour for when it is switched back)
        t.table = table(vi("scale"));
        t.root = v("scaletrans");
        t.follows = (s == 0 ? oscSlots : combSlots) > 1;
        // Shift: Trans (+ Global Trans where the law reads it; + the table's key while the set does not step:
        // a key of the first step otherwise). Whole numbers in every preset: the sums are exact.
        t.shift = v("trans");
        if(readsGlobalTrans(mode)) t.shift = t.shift + gtrans;
        if(t.follows) t.inversion = v("scalekey");
        else t.shift = t.shift + v("scalekey");
        t.octave = v("oct");
        t.base = v("base");
        const int wave = vi("mapwave");
        t.shape = mode <= 1 ? std::clamp(wave, 0, 2) : (wave == 1 ? Circle : Ramp);
        t.step = v("step"); t.waves = v("maplen"); t.group = v("mapq"); t.bend = v("mapbend");
        t.reverse = vi("inv") != 0;
        t.roundPitch = v("quant");
        t.firstLower = v("seqsub");
        t.randomIndex = v("rand"); t.randomOnClock = vi("randtick") != 0;
        t.octRandom = v("octrand"); t.octStart = v("octdraw"); t.octOnClock = vi("octstep") != 0; t.octEachVoice = vi("octpoly") != 0;
        t.octOnNote = old("seqnotedraw") > (s == 0 ? 0.5f : 1.5f);
        t.keyRandom = v("keyrand");
        t.keyStart = s == 1 ? old("combkeydraw") : 0.0f;
        t.keyOnClock = s == 0 ? i("osckeystep") != 0 : false;
        t.trRandom = s == 0 ? old("osctrrand") : 0.0f;
        t.trQ = s == 0 ? old("osctrq") : 3.0f;
        t.trOnClock = s == 0 ? i("osctrstep") != 0 : false;
        t.glide = v("gliss");
        t.detuneOnClock = vi("dettick") != 0;
        t.detuneWide = v("detrnd");
    }
    // steps 2 .. 4 (the older sequencers' Scale 2, Seq Scale 3 / 4)
    m.step[1].table = table(i("combscale2"));
    m.step[1].inversion = old("combscale2key");
    m.step[1].root = old("combscale2trans");
    m.step[1].oscRoot = old("oscscale2trans") - old("combscale2trans");
    m.step[2].table = table(i("seqscale3")); m.step[2].inversion = old("seqscale3key"); m.step[2].root = old("seqscale3trans");
    m.step[3].table = table(i("seqscale4")); m.step[3].inversion = old("seqscale4key"); m.step[3].root = old("seqscale4trans");
    return m;
}

// ── the map as parameters (the node's controls, its snapshots, the bank files) ─────────────────────────
// One table for the node, the bank converter and the tests (pitch_native "fields"). Keys: Osc_Map_* / Comb_Map_*
// per set, Pitch_* for the instrument; a saved sound with them carries "Pitch_Map_Version" (MAP_VERSION). A sound
// without it is older: its Tonal Mode / Mapping / Sequence controls go through migrate().
constexpr int MAP_VERSION = 1;
constexpr const char* MAP_MARKER = "Pitch_Map_Version";
constexpr int USER_TABLE = LIB_ROWS;     // the Scale choice "User": the map's own notes (its User mask)
constexpr int BANK_TABLE = LIB_ROWS + 1; // the Scale choice "a scale or chord of the global bank": the notes in its _Bank field
// the Scale field's value of a table, and back (the bank's notes and the User mask are fields of their own)
inline float scaleValue(const Table& t) { return float(t.user() ? USER_TABLE : t.isBank() ? BANK_TABLE : t.row); }
inline void putScale(Table& t, float v) {
    const int r = int(std::lround(v));
    t.row = r == USER_TABLE ? Table::USER_ROW : r >= BANK_TABLE ? Table::BANK_ROW : std::clamp(r, 0, LIB_ROWS - 1);
}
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
        add(p + "Rules", who + " Rules", KInt, 0, 2, s, "Which PolyComb version's rules the law follows (Law chip)", PCB_I(flavour));
        add(p + "Scale", who + " Scale", KInt, 0, BANK_TABLE, s, "The scale or chord: User (the notes drawn on the keyboard), one of the global bank's scales and chords, or PolyComb's own tables",
            [s](const Map& m) { return scaleValue(m.set[s].table); }, [s](Map& m, float v) { putScale(m.set[s].table, v); });
        add(p + "User", who + " User Notes", KInt, 1, 4095, s, "The User scale's notes (bit k: k semitones above the root)",
            [s](const Map& m) { return float(std::max(1, m.set[s].table.mask)); }, [s](Map& m, float v) { m.set[s].table.mask = std::clamp(int(std::lround(v)), 1, 4095); });
        add(p + "Bank", who + " Bank Notes", KInt, 0, BANK_MAX, s, "The notes of the scale or chord picked from the global bank (bit k: k semitones above the root, up to 23)",
            [s](const Map& m) { return float(m.set[s].table.bank); }, [s](Map& m, float v) { m.set[s].table.bank = std::clamp(int(std::lround(v)), 0, BANK_MAX); });
        add(p + "Root", who + " Root", KFloat, -12, 12, s, "Semitones added after the scale: its key", PCB_F(root));
        add(p + "Shift", who + " Shift", KFloat, -48, 48, s, "Moves every voice along the map: scale degrees (Scale), semitones (Harmonic series, Key map)", PCB_F(shift));
        add(p + "Inversion", who + " Step 1 Inversion", KFloat, -12, 12, s, "Degrees added while the Harmony steps play step 1", PCB_F(inversion));
        add(p + "Octave", who + " Octave", KFloat, 0, 8, s, "Octaves added after the scale (the resonators' also lift the harmonic series)", PCB_F(octave));
        add(p + "Base", who + " Base Note", KFloat, 0, 127, s, "Harmonic series (PolyComb 1.7): the note of harmonic 1", PCB_F(base));
        add(p + "Shape", who + " Index Shape", KInt, 0, 3, s, "How the steps run across the voices: Ramp, Triangle, Sine, Circle (1.7)", PCB_I(shape));
        add(p + "Step", who + " Step", KFloat, -12, 12, s, "Steps of the scale (or harmonics) between neighbouring voices", PCB_F(step));
        add(p + "Waves", who + " Num Waves", KFloat, 0.1f, 16, s, "How many times the shape runs across the voices", PCB_F(waves));
        add(p + "Reverse", who + " Reverse", KBool, 0, 1, s, "The voices take the steps from the last one", PCB_B(reverse));
        add(p + "Group", who + " Group Size", KFloat, 0, 12, s, "Rounds every voice's step to a multiple of this (0: off)", PCB_F(group));
        add(p + "Bend", who + " Bend", KFloat, 1, 6, s, "PolyComb 1.7 / 6 / 7: the voices' places raised to this power (1: even)", PCB_F(bend));
        add(p + "Round", who + " Round Pitch", KFloat, 0, 12, s, "Rounds each note (with its detune) to a multiple of this many semitones (0: off)", PCB_F(roundPitch));
        add(p + "First_Lower", who + " First Voice Lower", KFloat, 0, 4, s, "The first voice this many octaves lower", PCB_F(firstLower));
        add(p + "Random", who + " Random Index", KFloat, 0, 127, s, "Each voice a random 0 .. this many steps higher, drawn again on every note", PCB_F(randomIndex));
        add(p + "Random_Clock", who + " Random Index On Clock", KBool, 0, 1, s, "The random index is also drawn again on every tick of the redraw clock", PCB_B(randomOnClock));
        add(p + "Oct_Random", who + " Random Octave", KFloat, 0, 4, s, "A random 0 .. this many octaves up", PCB_F(octRandom));
        add(p + "Oct_Start", who + " Random Octave Start", KFloat, 0, 4, s, "The random octave before its first draw", PCB_F(octStart));
        add(p + "Oct_Clock", who + " Random Octave On Clock", KBool, 0, 1, s, "The random octave is drawn again on every tick", PCB_B(octOnClock));
        add(p + "Oct_Each", who + " Random Octave Each Voice", KBool, 0, 1, s, "Every voice draws its own random octave", PCB_B(octEachVoice));
        add(p + "On_Note", who + " Redraw On Note", KBool, 0, 1, s, "The random octave (and transpose) are drawn again on every note", PCB_B(octOnNote));
        add(p + "Key_Random", who + " Random Key", KFloat, 0, 12, s, "A random -this .. this degrees for all voices", PCB_F(keyRandom));
        add(p + "Key_Start", who + " Random Key Start", KFloat, -12, 12, s, "The random key before its first draw", PCB_F(keyStart));
        add(p + "Key_Clock", who + " Random Key On Clock", KBool, 0, 1, s, "The random key is drawn again on every tick", PCB_B(keyOnClock));
        add(p + "Tr_Random", who + " Random Transpose", KFloat, 0, 12, s, "A random -this .. this semitones for all voices (also moves the resonators' steps)", PCB_F(trRandom));
        add(p + "Tr_Q", who + " Random Transpose Step", KFloat, 0, 12, s, "The random transpose rounded to a multiple of this", PCB_F(trQ));
        add(p + "Tr_Clock", who + " Random Transpose On Clock", KBool, 0, 1, s, "The random transpose is drawn again on every tick", PCB_B(trOnClock));
        add(p + "Glide", who + " Scale Glide", KFloat, 0.0001f, 8, s, "Seconds: how a voice glides to a new scale note", PCB_F(glide));
        add(p + "Detune_Clock", who + " Detune On Clock", KBool, 0, 1, s, "The detune is drawn again on every tick of the redraw clock", PCB_B(detuneOnClock));
        add(p + "Detune_Wide", who + " Detune Wide", KFloat, 0, 48, s, "Semitones added to Detune (the window shows the sum)", PCB_F(detuneWide));
        add(p + "Follows", who + " Follow Steps", KBool, 0, 1, s, "The map walks the Harmony steps", PCB_B(follows));
        add(p + "Voice_Glide", who + " Voice Glide", KFloat, 0, 10, s, "PolycombBox: seconds each voice takes to glide to a new note (0: none)", PCB_F(voiceGlide));
        add(p + "Vib_Random", who + " Vib Random", KFloat, 0, 1, s, "PolycombBox vibrato: each voice's rate Vib Rate x (1 +- a random part up to this)", PCB_F(vibRandom));
#undef PCB_F
#undef PCB_I
#undef PCB_B
    }
    add("Pitch_Law", "Pitch Law", KInt, 0, 3, -1, "The PolyComb version whose pitch rules play: 10, 1.7, 6 or 7 (older presets keep theirs; changing it changes the sound)",
        [](const Map& m) { return float(m.law); }, [](Map& m, float v) { m.law = std::clamp(int(std::lround(v)), 0, 3); });
    add("Pitch_Repeat", "Pitch Repeat", KFloat, 1, 6, -1, "PolyComb 6 / 7: the oscillators' step stays the same for this many voices",
        [](const Map& m) { return m.repeat; }, [](Map& m, float v) { m.repeat = v; });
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
// a map from its parameters (missing ones: the map `base`)
inline Map fromParams(const std::function<bool(const std::string&, float&)>& value, Map base = Map()) {
    for(const auto& f : fields()) { float v; if(value(f.key, v)) f.put(base, v); }
    return base;
}

// ── a map -> the SynthDef's arrays ─────────────────────────────────────────────────────────────────────
struct Arrays {
    std::array<float, GEO_SIZE> geo{};
    std::array<float, SET_SIZE> set{};
    std::array<float, SEQ_SIZE> seq{};
    std::array<float, TAB_SIZE> tab{};
    int played = 0;            // \ext[0]: 1 the oscillators, 2 the resonators play the played notes
};
inline int voicesOf(float voices) { return std::clamp(int(scRound(voices)), 1, NV); }

// each voice's place before Step, as the PITCH block made it from the Mapping / legacy controls (float32, the same operations)
inline int chainOf(const Map& m, int s) {
    const int mode = modeOf(m, s);
    if(mode <= 1) return 0;
    if(s == 1 && mode == 4) return 1;                    // the resonators' Harmonic 1.7 reads the unrounded index
    return mapLawOf(m) == 0 ? 1 : (s == 0 ? 2 : 3);
}
inline void geometry(const Map& m, int s, float voices, float* out) {
    const Set& t = m.set[s];
    const float n = float(voicesOf(voices));
    const int chain = chainOf(m, s);
    const float half = n * 0.5f;
    if(chain == 0) {
        const float l = std::max(t.waves, 0.1f);
        const float k = n / (2.0f * l);
        for(int v = 1; v <= NV; ++v) {
            const float p = scFrac((float(v - 1) / n) * l);
            const float saw = (2.0f * p) - 1.0f;
            const int shape = t.shape == Circle ? Triangle : t.shape;
            const float sel = shape == Ramp ? saw : shape == Triangle ? std::fabs(saw) : std::sin(6.2831855f * p) * 0.5f;
            out[v - 1] = s == 1 ? scRound((sel * k) + half) : scRound((sel + 1.0f) * k);
        }
        return;
    }
    const bool circ = t.shape == Circle || t.shape == Triangle;   // (the legacy laws: Map Wave "Triangle" = 1.7's circular)
    const float from0 = (s == 0 && mapLawOf(m) == 2) ? 1.0f : 0.0f;
    const float r = std::max(m.repeat, 1.0f);
    for(int v = 1; v <= NV; ++v) {
        const float w = circ ? (1.0f + half) - std::fabs(float(v) - half) : float(v);
        if(chain == 1) out[v - 1] = scPow(w / n, t.bend);
        else if(chain == 2) out[v - 1] = scRound((n * scPow((w - from0) / n, t.bend)) / r);
        else out[v - 1] = n * scPow(w / n, t.bend);
    }
}
inline Arrays pitchArrays(const Map& m, float voices, const Library& lib) {
    Arrays a;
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
        float* p = a.set.data() + SET_STRIDE * s;
        geometry(m, s, voices, a.geo.data() + NV * s);
        p[S_MODE] = float(modeOf(m, s));
        p[S_CHAIN] = float(chainOf(m, s));
        p[S_STEP] = t.step; p[S_RANDOM] = t.randomIndex; p[S_REVERSE] = t.reverse ? 1.0f : 0.0f; p[S_GROUP] = t.group;
        p[S_RANDOM_CLOCK] = t.randomOnClock ? 1.0f : 0.0f;
        p[S_SHIFT] = t.shift; p[S_OCTAVE] = t.octave; p[S_BASE] = t.base; p[S_ROUND] = t.roundPitch; p[S_FIRST_LOWER] = t.firstLower;
        p[S_OCT_RANGE] = t.octRandom; p[S_OCT_START] = t.octStart; p[S_OCT_CLOCK] = t.octOnClock ? 1.0f : 0.0f;
        p[S_OCT_EACH] = t.octEachVoice ? 1.0f : 0.0f; p[S_ON_NOTE] = t.octOnNote ? 1.0f : 0.0f;
        p[S_KEY_RANGE] = t.keyRandom; p[S_KEY_START] = t.keyStart; p[S_KEY_CLOCK] = t.keyOnClock ? 1.0f : 0.0f;
        p[S_TR_RANGE] = t.trRandom; p[S_TR_Q] = t.trQ; p[S_TR_CLOCK] = t.trOnClock ? 1.0f : 0.0f;
        p[S_GLIDE] = t.glide; p[S_DETUNE_CLOCK] = t.detuneOnClock ? 1.0f : 0.0f;
        p[S_STEPS] = float(t.follows ? std::clamp(m.steps, 1, MAX_STEPS) : 1);
        p[S_DETUNE_WIDE] = t.detuneWide;
        if(t.notes == PlayedNotes) a.played |= 1 << s;
    }
    a.seq[Q_STEP_BEATS] = m.stepBeats;
    a.seq[Q_REDRAW_BEATS] = m.redrawBeats;
    a.seq[Q_GATE_TRANS] = m.gateTrans ? 1.0f : 0.0f;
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
// the random key of each set and the oscillators' random transpose, the step each set is on.
struct Draws {
    std::array<std::array<float, NV>, 2> u{}, octave{};
    std::array<float, 2> key{};
    float transpose = 0;
    std::array<int, 2> step{};
};
// The controls added after the law: Transpose, Global Pitch Knob, Fine, Bend; per set Pitch, Octave ("8"), Fine.
struct Tuning {
    float played = 60;
    float transpose = 0, gpitch = 0, fine = 0.5f, bend = 0.5f;
    std::array<float, 2> pitch{}, octave8{}, setFine{};
    std::array<float, NV> incoming{};   // Played notes: each voice's
};
// The draws the window and ensemble_pitch.py assume: before the clocks draw, the start values; once a clock (or a
// note) draws them, the most likely octave and key / transpose 0
inline Draws staticDraws(const Arrays& a, float u = 0.5f) {
    Draws d;
    for(int s = 0; s < 2; ++s) {
        const float* p = a.set.data() + SET_STRIDE * s;
        const bool stepping = p[S_STEPS] > 1.5f;
        const bool drawn = p[S_OCT_CLOCK] > 0.5f || stepping || p[S_ON_NOTE] > 0.5f;
        const float likely = std::floor(p[S_OCT_RANGE] / 2.0f + 0.5f);
        for(int v = 0; v < NV; ++v) { d.u[s][v] = u; d.octave[s][v] = drawn ? (p[S_OCT_RANGE] > 0 ? likely : 0.0f) : p[S_OCT_START]; }
        d.key[s] = 0.0f;
    }
    const float* c = a.set.data() + SET_STRIDE;
    const bool comb5 = std::lround(c[S_MODE]) == 5;
    d.key[1] = (c[S_STEPS] > 1.5f || comb5) ? 0.0f : c[S_KEY_START];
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
// every voice's oscillator and resonator note, as the SynthDef's PITCH block makes it with these draws: the law,
// round pitch, the tuning; without detune, vibratos, LFO 2, DELTA, glides (settled) and the Mono LFOs
inline std::array<std::vector<float>, 2> notes(const Arrays& a, float voices, const Library& lib, const Tuning& tu, const Draws& d) {
    std::array<std::vector<float>, 2> out;
    const int n = voicesOf(voices);
    const float nf = float(n);
    const float gateTrans = a.seq[Q_GATE_TRANS];
    const float noteRel = tu.played - 60.0f;
    const float gtr = noteRel * gateTrans;
    const float noteRaw = tu.played - 60.0f;
    const float gp = (noteRel * (1.0f - gateTrans)) + tu.transpose + 0.0f + tu.gpitch + 0.0f + ((tu.fine - 0.5f) * 2.0f) + ((tu.bend - 0.5f) * 24.0f);
    std::array<std::array<float, NV>, 2> octs;
    for(int s = 0; s < 2; ++s) {
        const float* p = a.set.data() + SET_STRIDE * s;
        for(int v = 0; v < NV; ++v) octs[s][v] = (12.0f * d.octave[s][v]) + (12.0f * p[S_OCTAVE]);
    }
    for(int s = 0; s < 2; ++s) {
        const float* p = a.set.data() + SET_STRIDE * s;
        const int mode = int(std::lround(p[S_MODE]));
        const int chain = int(std::lround(p[S_CHAIN]));
        const bool legSeq = mode > 4, x5 = mode == 5;
        const int st = std::clamp(d.step[s], 0, MAX_STEPS - 1);
        const float address = a.seq[seqAt(st, s, F_ADDRESS)], size = a.seq[seqAt(st, s, F_SIZE)];
        const float inversion = a.seq[seqAt(st, s, F_INVERSION)], root = a.seq[seqAt(st, s, F_ROOT)];
        const float address0 = a.seq[seqAt(0, s, F_ADDRESS)];   // (the 1.7 laws read the map's own table)
        out[s].resize(n);
        for(int v = 0; v < n; ++v) {
            const float g = a.geo[NV * s + v];
            // the index
            float x;
            if(chain == 0) {
                const float stp = std::max(p[S_STEP] + 0.0f, 0.0f);
                const float pd = stp * nf;
                float xm = (d.u[s][v] * p[S_RANDOM]) + (g * stp);
                if(p[S_REVERSE] > 0.5f) xm = pd - xm;
                x = scRound(scRound(scMod(xm, 128.0f)), p[S_GROUP]);
            } else {
                const float stp = p[S_STEP];
                x = chain == 1 ? stp * nf * g : chain == 2 ? stp * g : scRound(stp * g);
            }
            float tm;
            if(mode == 1) {                                        // Harmonic: over 60 + Shift + the resonators' octaves
                const float p0 = octs[1][v] + (60.0f + p[S_SHIFT]);
                tm = x > 0.0f ? clip(p0 + (12.0f * std::log2(std::max(x, 1.0f))), -127.0f, 127.0f) : p0;
            } else if(mode == 0 || legSeq) {                       // scale steps
                const float key = d.key[s];
                const float mt = 0.0f;
                const float add = key + p[S_SHIFT] + gtr + mt + inversion + (legSeq ? 0.0001f : 0.0f) + (s == 1 ? d.transpose : 0.0f);
                const float xi = x + add;
                const float o = std::floor(xi / size);
                float oc = octs[s][v];
                if(v == 0) oc = oc - (12.0f * p[S_FIRST_LOWER]);
                const float post = root + (s == 0 ? d.transpose : 0.0f) + (noteRaw * (x5 ? 1.0f : 0.0f));
                const float value = (12.0f * o) + tableAt(lib, a, address, xi - (size * o));
                tm = x5 ? (value + post) + oc : value + oc + post;
            } else {                                               // the 1.7 laws (2 Manual, 3 Scales, 4 Harmonic)
                const float addv = 60.0f + p[S_SHIFT] + gtr;
                const float xi = x + addv;
                if(mode == 2) {
                    const float xe = xi + 0.0001f, o = std::floor(xe / 12.0f);
                    tm = (12.0f * o) + tableAt(lib, a, address0, clip(std::floor(xe - (12.0f * o)), 0.0f, 11.0f));
                } else if(mode == 3) {
                    const float lo = std::floor(xi);
                    const float xr = std::fabs((xi - lo) - 0.5f) < 0.0002f ? 2.0f * std::floor((lo + 1.0f) * 0.5f) : std::floor(xi + 0.5f);
                    const float c = clip(xr - (12.0f * std::floor(xr / 12.0f)), 0.0f, 11.0f);
                    tm = xi + tableAt(lib, a, address0, c) - c;
                } else {
                    const float h = x;
                    const float sign = h > 0.0f ? 1.0f : h < 0.0f ? -1.0f : 0.0f;
                    tm = clip(p[S_BASE] + (12.0f * std::log2(std::max(std::fabs(h), 1e-9f)) * sign), -127.0f, 127.0f);
                }
            }
            if((a.played >> s) & 1) tm = tu.incoming[v] - (noteRel * (1.0f - gateTrans));
            const float q = p[S_ROUND];
            const float tq = q > 0.0f ? scRound(tm / std::max(q, 0.01f)) * q : tm;
            out[s][v] = tq + (gp + tu.pitch[s] + (12.0f * tu.octave8[s]) + tu.setFine[s]);
        }
    }
    return out;
}

// every sounding voice's index (the step it plays) for a random index u, as the SynthDef computes it: the map's picture
inline std::vector<float> indexOf(const Arrays& a, float voices, int s, float u = 0.0f) {
    const int n = voicesOf(voices);
    const float nf = float(n);
    const float* p = a.set.data() + SET_STRIDE * s;
    const int chain = int(std::lround(p[S_CHAIN]));
    std::vector<float> out(n);
    for(int v = 0; v < n; ++v) {
        const float g = a.geo[NV * s + v];
        if(chain == 0) {
            const float stp = std::max(p[S_STEP], 0.0f), pd = stp * nf;
            float xm = (u * p[S_RANDOM]) + (g * stp);
            if(p[S_REVERSE] > 0.5f) xm = pd - xm;
            out[v] = scRound(scRound(scMod(xm, 128.0f)), p[S_GROUP]);
        } else out[v] = chain == 1 ? p[S_STEP] * nf * g : chain == 2 ? p[S_STEP] * g : scRound(p[S_STEP] * g);
    }
    return out;
}
// "[\"Hirajoshi\", ...]" -> names (the generator's format)
inline std::vector<std::string> parseNames(const char* text) {
    std::vector<std::string> out;
    for(const char* p = text; *p; ++p) {
        if(*p != '"') continue;
        std::string s;
        for(++p; *p && *p != '"'; ++p) s += *p;
        out.push_back(s);
        if(!*p) break;
    }
    return out;
}
// a table's pitch classes as a User mask, when it is one (sorted, distinct whole notes 0..11): 0 otherwise
inline int maskOf(const std::vector<float>& notes) {
    int mask = 0; float last = -1;
    for(float n : notes) {
        if(n != std::floor(n) || n < 0 || n > 11 || n <= last) return 0;
        mask |= 1 << int(n); last = n;
    }
    return mask;
}

} // namespace pcbPitch
