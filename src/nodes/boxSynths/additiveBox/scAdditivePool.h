#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// AdditiveBox's "Extra Voices" pool, allocated here in C++ (2026-12-18).
//
// Not the shared server allocator (scVoicePool / ModGateAlloc): AdditiveBox
// computes each voice's partial arrays in C++ from its pitch (Nyquist fade,
// Shift in Hz, keytracked filter curve) and resumes paused voices by index, so
// C++ must know which voice plays which note. The cost: it works from the Gate
// and Pitch values only; with a Gate or Pitch cable (audio) the node turns the
// pool off.
//
// Voice k belongs to input k % N (its per-voice controls and random draws stay
// the input's): with K = 2N each input alternates between its two voices, so
// a new note never restarts its own releasing one. Where K < 2N (more than 8
// inputs) an input with a single voice borrows the free voice released longest
// ago.
//
// Each change is stamped with the OSC timetag it was sent at (0: now), so a
// send not from that scheduled event (a control edited meanwhile) still reads
// what the voice holds now: prevGate / prevPitch until the stamp.
//
// The release keeps the pitch the voice played just before its gate closed:
// a pitch that moved within RECENT before the close (a sequencer's next note
// arriving a little ahead of its gates, or in the same frame) is undone, as
// ModGateAlloc does (10 ms). Times are OSC timetags (2^32 per second).
struct scAdditivePool {
    struct Slot {
        bool held = false;              // its input's gate is open on it
        float gate = 0, pitch = 48;     // the note (level, MIDI)
        float prevGate = 0, prevPitch = 48;
        uint64_t due = 0;               // timetag the note takes effect at (0: in effect)
        uint64_t released = 0;          // when its gate closed (allocation order)
        float beforeMove = 48;          // its pitch before the last recent move
        uint64_t movedAt = 0;           // when its pitch last moved while held (0: not since the note)
    };
    static constexpr uint64_t RECENT = 42949673;   // 10 ms in timetag units
    bool reverted = false;              // the last noteOff undid a recent pitch move
    int inputs = 0, size = 0;
    std::vector<Slot> slots;
    std::vector<int> voiceOf;           // per input: the voice it plays or last played (-1: none yet)
    uint64_t clock = 0;

    // Voice k = input k for k < N, as the node without the pool
    void reset(int n, int k, const std::vector<float>& gates, const std::vector<float>& pitches) {
        inputs = std::max(1, n); size = std::max(inputs, k); clock = 0;
        slots.assign(size, Slot());
        voiceOf.assign(inputs, 0);
        for(int v = 0; v < size; ++v) {
            auto& s = slots[v];
            const int in = v % inputs;
            s.pitch = s.prevPitch = pitches.empty() ? 48.0f : pitches[in % pitches.size()];
            const float g = v < inputs && !gates.empty() ? std::max(0.0f, gates[in % gates.size()]) : 0.0f;
            s.gate = s.prevGate = g;
            s.held = g > 0;
        }
        for(int i = 0; i < inputs; ++i) voiceOf[i] = slots[i].held ? i : -1;
    }

    bool pending(int v, uint64_t now) const { return slots[v].due != 0 && now < slots[v].due; }
    float gateAt(int v, uint64_t now) const { return pending(v, now) ? slots[v].prevGate : slots[v].gate; }
    float pitchAt(int v, uint64_t now) const { return pending(v, now) ? slots[v].prevPitch : slots[v].pitch; }

    // A gate rises on input i: the voice that takes it
    int noteOn(int i, float gate, float pitch, uint64_t due) {
        if(i < 0 || i >= inputs || size <= 0) return -1;
        const int last = voiceOf[i];
        int pick = -1;
        auto better = [&](int v) { return pick < 0 || slots[v].released < slots[pick].released; };
        for(int v = i; v < size; v += inputs)           // its own voices, the oldest release
            if(v != last && !slots[v].held && better(v)) pick = v;
        if(pick < 0)                                    // a single voice of its own: borrow a free one
            for(int v = 0; v < size; ++v)
                if(v != last && !slots[v].held && better(v)) pick = v;
        if(pick < 0) pick = last >= 0 ? last : i;       // nothing free: as without the pool
        stamp(pick, due);
        auto& s = slots[pick];
        s.gate = std::max(0.0f, gate); s.pitch = pitch; s.held = true; s.movedAt = 0;
        voiceOf[i] = pick;
        return pick;
    }
    // A gate falls on input i at `now`: its voice releases at its own pitch
    // (`reverted`: a pitch move just before was undone, the voice to resend)
    int noteOff(int i, uint64_t due, uint64_t now) {
        reverted = false;
        if(i < 0 || i >= inputs) return -1;
        const int v = voiceOf[i];
        if(v < 0 || v >= size || !slots[v].held) return -1;
        stamp(v, due);
        auto& s = slots[v];
        if(s.movedAt != 0 && now >= s.movedAt && now - s.movedAt <= RECENT && s.pitch != s.beforeMove){
            s.pitch = s.beforeMove; reverted = true;
        }
        s.gate = 0; s.held = false; s.released = ++clock; s.movedAt = 0;
        return v;
    }
    // Input i's pitch moves at `now`: its voice follows only while the gate is open
    int movePitch(int i, float pitch, uint64_t due, uint64_t now) {
        if(i < 0 || i >= inputs) return -1;
        const int v = voiceOf[i];
        if(v < 0 || v >= size || !slots[v].held || slots[v].pitch == pitch) return -1;
        stamp(v, due);
        auto& s = slots[v];
        if(s.movedAt == 0 || now < s.movedAt || now - s.movedAt > RECENT) s.beforeMove = s.pitch;   // (moves in a row: the first)
        s.movedAt = now == 0 ? 1 : now;
        s.pitch = pitch;
        return v;
    }
    int voiceFor(int i) const { return i >= 0 && i < inputs ? (voiceOf[i] >= 0 ? voiceOf[i] : i) : -1; }

private:
    void stamp(int v, uint64_t due) {
        auto& s = slots[v];
        s.prevGate = gateAt(v, due == 0 ? UINT64_MAX : due);   // what it holds just before
        s.prevPitch = pitchAt(v, due == 0 ? UINT64_MAX : due);
        s.due = due;
    }
};
