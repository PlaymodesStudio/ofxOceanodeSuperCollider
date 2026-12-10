// scVoiceEngine on its own:
//   c++ -std=c++17 -I src/nodes/synthdefs tools/synthdef_voices_test/engine_test.cpp -o /tmp/voice_engine_test && /tmp/voice_engine_test
#include "scVoiceEngine.h"
#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(what) do{ if(!(what)){ std::printf("FAILED line %d: %s\n", __LINE__, #what); failures++; } }while(0)

using A = scVoiceEngine::Action;

static int count(const std::vector<A>& actions, A::Kind kind){
    int n = 0;
    for(auto& a : actions) if(a.kind == kind) n++;
    return n;
}

int main(){
    {   // a lane rises: one voice at the gate's level; it falls: that voice is released, not removed
        scVoiceEngine e;
        auto a = e.gate({0.4f}, 8, 0.0);
        CHECK(a.size() == 1 && a[0].kind == A::Start && a[0].lane == 0 && a[0].level == 0.4f);
        CHECK(e.gate({0.4f}, 8, 0.1).empty());            // nothing changed
        CHECK(e.gate({0.9f}, 8, 0.2).empty());            // a level change without passing 0 is no new note
        a = e.gate({0.0f}, 8, 0.3);
        CHECK(a.size() == 1 && a[0].kind == A::Release);
        CHECK(e.voices().size() == 1 && e.voices()[0].released);
    }
    {   // the same lane again while the last note still rings: a second voice, the first untouched
        scVoiceEngine e;
        const uint64_t first = e.gate({1.0f}, 8, 0.0)[0].id;
        e.gate({0.0f}, 8, 0.1);
        auto a = e.gate({0.5f}, 8, 0.2);
        CHECK(a.size() == 1 && a[0].kind == A::Start && a[0].id != first);
        CHECK(e.voices().size() == 2 && e.sounding() == 2);
        e.ended(first);                                   // its synth freed itself
        CHECK(e.voices().size() == 1 && e.voices()[0].id == a[0].id);
        a = e.gate({0.0f}, 8, 0.3);                       // lets go the second, and only it
        CHECK(a.size() == 1 && a[0].kind == A::Release && a[0].id == e.voices()[0].id);
    }
    {   // lanes are whatever size the vector is; a shorter vector lets the missing lanes go
        scVoiceEngine e;
        auto a = e.gate({1, 0, 1, 1, 0, 1}, 16, 0.0);
        CHECK(count(a, A::Start) == 4);
        a = e.gate({1, 1}, 16, 0.1);
        CHECK(count(a, A::Start) == 1 && count(a, A::Release) == 3);
        a = e.gate({}, 16, 0.2);
        CHECK(count(a, A::Release) == 2 && count(a, A::Start) == 0);
    }
    {   // at the cap: a released voice goes first, then the oldest; the steal comes before the start
        scVoiceEngine e;
        const uint64_t v0 = e.gate({1, 0, 0}, 2, 0.0)[0].id;
        const uint64_t v1 = e.gate({1, 1, 0}, 2, 1.0)[0].id;
        e.gate({1, 0, 0}, 2, 2.0);                        // v1 released, still ringing
        auto a = e.gate({1, 0, 1}, 2, 3.0);
        CHECK(a.size() == 2 && a[0].kind == A::Steal && a[0].id == v1 && a[1].kind == A::Start);
        CHECK(e.sounding() == 2);
        a = e.gate({1, 1, 1}, 2, 4.0);                    // none released now: the oldest held one
        CHECK(a.size() == 2 && a[0].kind == A::Steal && a[0].id == v0);
        // a stolen voice's lane falling later sends it nothing more
        a = e.gate({0, 1, 1}, 2, 5.0);
        CHECK(a.empty());
    }
    {   // cleared (the node's synths were all freed): gates still up play again
        scVoiceEngine e;
        e.gate({1, 0, 1}, 8, 0.0);
        e.clear();
        CHECK(e.voices().empty());
        CHECK(count(e.gate({1, 0, 1}, 8, 1.0), A::Start) == 2);
    }
    {   // a parameter shorter than the Gate vector: its last value serves the rest
        CHECK(scVoiceEngine::laneValue({60, 64, 67}, 1, 0) == 64);
        CHECK(scVoiceEngine::laneValue({60, 64, 67}, 7, 0) == 67);
        CHECK(scVoiceEngine::laneValue({60}, 5, 0) == 60);
        CHECK(scVoiceEngine::laneValue({}, 5, 42) == 42);
    }
    std::printf(failures ? "%d FAILED\n" : "voice engine: all passed\n", failures);
    return failures ? 1 : 0;
}
