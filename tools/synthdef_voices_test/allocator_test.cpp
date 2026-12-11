// scVoiceAllocatorEngine on its own:
//   c++ -std=c++17 -I src/nodes/sequencing tools/synthdef_voices_test/allocator_test.cpp -o /tmp/voice_allocator_test && /tmp/voice_allocator_test
#include "scVoiceAllocatorEngine.h"
#include <cstdio>

static int failures = 0;
#define CHECK(what) do{ if(!(what)){ std::printf("FAILED line %d: %s\n", __LINE__, #what); failures++; } }while(0)

using E = scVoiceAllocatorEngine;
using V = std::vector<float>;

int main(){
    {   // a lane rises: the first slot, at the gate's level and the lane's pitch; it falls: the slot's gate is 0, its pitch stays
        E e; e.setSlots(4);
        e.setValues(0, {48, 60}, false, 0.0);
        e.gate({0, 0.4f}, true, 1.0);
        CHECK(e.gates() == V({0.4f, 0, 0, 0}));
        CHECK(e.values(0)[0] == 60);
        CHECK(e.lanes() == std::vector<int>({1, -1, -1, -1}));
        e.gate({0, 0.9f}, true, 1.1);                     // a level change without passing 0: the same note
        CHECK(e.gates() == V({0.9f, 0, 0, 0}));
        e.gate({0, 0}, true, 1.2);
        CHECK(e.gates() == V({0, 0, 0, 0}) && e.values(0)[0] == 60 && e.held() == 0);
    }
    {   // the same lane again while the last note rings: the next slot, and the first is left alone until all were used
        E e; e.setSlots(3);
        double t = 1.0;
        for(int note = 0; note < 3; note++){
            e.setValues(0, {float(60 + note)}, false, t);
            e.gate({1}, true, t); t += 0.1;
            e.gate({0}, true, t); t += 0.1;
        }
        CHECK(e.values(0) == V({60, 61, 62}));            // each note on its own slot, pitches kept
        e.setValues(0, {70}, false, t);
        e.gate({1}, true, t);
        CHECK(e.gates() == V({1, 0, 0}) && e.values(0) == V({70, 61, 62}));   // the slot free for the longest
    }
    {   // a released note does not follow its lane's next pitch; a held one only with follow
        E e; e.setSlots(2);
        e.setValues(0, {60}, false, 1.0);
        e.gate({1}, true, 1.0);
        e.setValues(0, {62}, false, 1.02);                // within the onset window: still this note's
        CHECK(e.values(0)[0] == 62);
        e.setValues(0, {64}, false, 1.5);                 // later: not without follow
        CHECK(e.values(0)[0] == 62);
        e.setValues(0, {65}, true, 1.6);                  // follow
        CHECK(e.values(0)[0] == 65);
        e.gate({0}, true, 2.0);
        e.setValues(0, {72}, true, 2.1);                  // let go: it keeps its pitch, follow or not
        CHECK(e.values(0)[0] == 65);
    }
    {   // every slot held: the oldest is stolen, through a 0 that lasts
        E e; e.setSlots(2);
        e.setValues(0, {50, 51, 52}, false, 0.0);
        e.gate({1, 0, 0}, true, 1.0);
        e.gate({1, 1, 0}, true, 1.1);
        e.gate({1, 1, 0.5f}, true, 1.2);
        CHECK(e.gates() == V({0, 1}));                    // lane 0's slot goes to 0 first
        CHECK(e.values(0)[0] == 50);                      // and keeps its pitch until the new note starts
        CHECK(e.lanes() == std::vector<int>({2, 1}));
        e.tick(1.2 + E::kZeroTime / 2);
        CHECK(e.gates() == V({0, 1}));                    // not yet
        e.tick(1.2 + E::kZeroTime * 1.01);
        CHECK(e.gates() == V({0.5f, 1}) && e.values(0)[0] == 52);
        e.gate({0, 1, 0.5f}, true, 1.5);                  // lane 0 falls: its note was stolen, nothing changes
        CHECK(e.gates() == V({0.5f, 1}));
        e.gate({0, 1, 0}, true, 1.6);
        CHECK(e.gates() == V({0, 1}));
    }
    {   // a note stolen before it started, and one let go while it waited
        E e; e.setSlots(1);
        e.gate({1, 0, 0}, true, 1.0);
        e.gate({1, 0.3f, 0}, true, 1.1);                  // steals: waits
        e.gate({1, 0.3f, 0.7f}, true, 1.101);             // steals the waiting one
        e.tick(1.2);
        CHECK(e.gates() == V({0.7f}) && e.lanes() == std::vector<int>({2}));
        e.gate({1, 0.3f, 0}, true, 1.3);
        e.gate({1, 0.3f, 0.6f}, true, 1.301);             // its slot went to 0 a moment ago: waits
        CHECK(e.gates() == V({0}));
        e.gate({1, 0.3f, 0}, true, 1.302);                // let go before it sounded
        e.tick(1.4);
        CHECK(e.gates() == V({0}) && e.held() == 0);
    }
    {   // one slot, release and next note in the same instant: the 0 still lasts
        E e; e.setSlots(1);
        e.gate({1}, true, 1.0);
        e.gate({0}, true, 2.0);
        e.gate({1}, true, 2.0);
        CHECK(e.gates() == V({0}));
        e.tick(2.0 + E::kZeroTime * 1.01);
        CHECK(e.gates() == V({1}));
        e.gate({0}, true, 3.0);
        e.gate({1}, true, 3.5);                           // long after: at once
        CHECK(e.gates() == V({1}));
    }
    {   // no stealing: the note that finds no slot is not played, and its fall lets nothing go
        E e; e.setSlots(1);
        e.gate({1, 0}, false, 1.0);
        e.gate({1, 1}, false, 1.1);
        CHECK(e.gates() == V({1}) && e.lanes() == std::vector<int>({0}));
        e.gate({1, 0}, false, 1.2);
        CHECK(e.gates() == V({1}));
    }
    {   // fewer slots: the outputs shrink; more: new ones are free and used first
        E e; e.setSlots(3);
        e.gate({1, 1, 1}, true, 1.0);
        e.setSlots(2);
        CHECK(e.gates() == V({1, 1}));
        e.setSlots(4);
        e.gate({1, 1, 1, 1}, true, 2.0);
        CHECK(e.gates() == V({1, 1, 1, 0}));
        // a vector shorter than the lanes: its last entry serves the rest
        CHECK(E::laneValue({1, 2}, 5, 0) == 2 && E::laneValue({}, 5, 9) == 9);
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
