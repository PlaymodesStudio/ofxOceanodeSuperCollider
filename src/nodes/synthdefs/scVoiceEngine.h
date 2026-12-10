//
//  scVoiceEngine.h
//  ofxOceanodeSuperCollider
//
//  Which notes a voice SynthDef node plays (scSynthdefVoices): the lanes of a
//  Gate vector, the voice each rising lane starts, the one a falling lane
//  lets go, and the one that has to make room when there are too many.
//  No openFrameworks and no SuperCollider in here: tools/synthdef_voices_test
//  runs it on its own.
//
//  A gate is a level. A lane that rises from 0 starts a voice at that level;
//  one that falls to 0 releases the voice it started. A released voice keeps
//  sounding until its synth frees itself (ended()), so the next note on the
//  same lane does not cut it. A level that changes without passing 0 is not a
//  new note.
//

#ifndef scVoiceEngine_h
#define scVoiceEngine_h

#include <algorithm>
#include <cstdint>
#include <vector>

class scVoiceEngine {
public:
    static constexpr int MaxLanes = 256;

    struct Voice {
        uint64_t id = 0;
        int lane = 0;
        float level = 0;
        double started = 0;
        bool released = false;   // its gate went back to 0
        bool stolen = false;     // told to end at once, to make room
    };

    struct Action {
        enum Kind { Start, Release, Steal } kind;
        uint64_t id;
        int lane;
        float level;
    };

    // The Gate vector as it is now. `cap`: the most voices sounding at once.
    // Steals come before the start they make room for.
    std::vector<Action> gate(const std::vector<float>& values, int cap, double now){
        std::vector<Action> actions;
        const size_t lanes = std::min<size_t>(std::max(values.size(), lastGate.size()), MaxLanes);
        lastGate.resize(lanes, 0.0f);
        for(size_t lane = 0; lane < lanes; lane++){
            const float v = lane < values.size() ? values[lane] : 0.0f;
            const bool was = lastGate[lane] > 0, is = v > 0;
            lastGate[lane] = v;
            if(is && !was) start((int)lane, v, std::max(1, cap), now, actions);
            else if(!is && was) release((int)lane, actions);
        }
        return actions;
    }

    // The voice's synth is gone (it freed itself, or never started)
    void ended(uint64_t id){
        voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
            [id](const Voice& v){ return v.id == id; }), voices_.end());
    }

    // Every synth is gone (the node's group was freed). The lanes are
    // forgotten too, so gates that are still up play again on the next gate().
    void clear(){
        voices_.clear();
        lastGate.clear();
    }

    const std::vector<Voice>& voices() const { return voices_; }
    const std::vector<float>& lanes() const { return lastGate; }

    // Voices that still count against the cap
    int sounding() const {
        int n = 0;
        for(auto& v : voices_) if(!v.stolen) n++;
        return n;
    }

    // A parameter's value for a lane: its own entry, or the last one when the
    // vector is shorter (one value serves every lane)
    static float laneValue(const std::vector<float>& values, int lane, float fallback){
        if(values.empty()) return fallback;
        return values[std::min<size_t>(lane < 0 ? 0 : lane, values.size() - 1)];
    }

private:
    void start(int lane, float level, int cap, double now, std::vector<Action>& actions){
        // Too many: the oldest goes, one that was already let go first
        while(sounding() >= cap){
            Voice* victim = nullptr;
            for(auto& v : voices_){
                if(v.stolen) continue;
                if(!victim || (v.released && !victim->released) ||
                   (v.released == victim->released && v.started < victim->started)) victim = &v;
            }
            if(!victim) break;
            victim->stolen = true;
            actions.push_back({Action::Steal, victim->id, victim->lane, 0.0f});
        }
        Voice v;
        v.id = nextId++;
        v.lane = lane;
        v.level = level;
        v.started = now;
        voices_.push_back(v);
        actions.push_back({Action::Start, v.id, lane, level});
    }

    void release(int lane, std::vector<Action>& actions){
        for(auto& v : voices_){
            if(v.lane != lane || v.released || v.stolen) continue;
            v.released = true;
            actions.push_back({Action::Release, v.id, lane, 0.0f});
        }
    }

    std::vector<Voice> voices_;
    std::vector<float> lastGate;
    uint64_t nextId = 1;
};

#endif /* scVoiceEngine_h */
