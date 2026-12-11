//
//  scVoiceAllocatorEngine.h
//  ofxOceanodeSuperCollider
//
//  Which slot plays which note, for the Voice Allocator node
//  (scVoiceAllocator.h): gates of any number of lanes in, a fixed number of
//  slots out. No openFrameworks in here: tools/synthdef_voices_test runs it
//  on its own (allocator_test.cpp).
//
//  A gate is a level. A lane that rises takes a slot, at that level; when it
//  falls, the slot's gate goes to 0 and whatever plays the slot rings out.
//  The next note goes to the slot that has been free the longest, so a
//  release is left alone for as long as there is room. With every slot
//  held, the oldest held note is stolen (or the new note is dropped, with
//  stealing off).
//
//  A slot's gate never goes from one note to the next without a 0 that
//  lasts: a rise on a slot whose gate was up, or went to 0 less than
//  kZeroTime ago, waits (tick()) until the 0 has had that long. What plays
//  the slot would not see a new note otherwise: a node's values go to the
//  server untimed, and the server takes what arrived since its last hardware
//  buffer at once, so two values sent close together reach a synth as the
//  last of them. kZeroTime is longer than a large buffer (1024 samples).
//
//  Besides its gate a slot carries kValues values of its lane (the node's
//  Pitch, Pan and Aux). They are taken when the note starts, for kOnsetWindow
//  after (a sequencer's gate and pitch of one step arrive one after the
//  other, in either order), and for as long as the note is held with
//  `follow` on. A note that was let go keeps its values: its release must
//  not jump to the lane's next pitch.
//

#ifndef scVoiceAllocatorEngine_h
#define scVoiceAllocatorEngine_h

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

class scVoiceAllocatorEngine {
public:
    static constexpr int MaxSlots = 128;
    static constexpr int MaxLanes = 256;
    static constexpr int kValues = 3;
    static constexpr double kZeroTime = 0.03;
    static constexpr double kOnsetWindow = 0.05;

    // How many slots there are. A slot taken away lets its note go.
    void setSlots(int count){
        slots.resize((size_t)std::clamp(count, 1, MaxSlots));
    }
    int slotCount() const { return (int)slots.size(); }

    // The Gate vector as it is now
    void gate(const std::vector<float>& levels, bool steal, double now){
        const size_t lanes = std::min<size_t>(std::max(levels.size(), lastGate.size()), MaxLanes);
        lastGate.resize(lanes, 0.0f);
        for(size_t lane = 0; lane < lanes; lane++){
            const float v = lane < levels.size() ? levels[lane] : 0.0f;
            const float before = lastGate[lane];
            lastGate[lane] = v;
            if(v > 0 && !(before > 0)) start((int)lane, v, steal, now);
            else if(!(v > 0) && before > 0) release((int)lane, now);
            else if(v > 0 && v != before){
                // a level that changes without passing 0 is the same note, louder or softer
                for(auto& s : slots){
                    if(!s.held || s.lane != (int)lane) continue;
                    if(s.waiting) s.waitingLevel = v;
                    else s.gate = v;
                }
            }
        }
    }

    // One of the value vectors (0 .. kValues-1) as it is now
    void setValues(int which, const std::vector<float>& values, bool follow, double now){
        if(which < 0 || which >= kValues) return;
        inputs[which] = values;
        for(auto& s : slots){
            if(!s.held || s.waiting) continue;
            if(follow || now - s.startedAt <= kOnsetWindow) s.values[which] = laneValue(values, s.lane, s.values[which]);
        }
    }

    // Time has passed: the notes that waited for their slot's 0 start
    void tick(double now){
        for(auto& s : slots){
            if(!s.waiting || now - s.zeroedAt < kZeroTime) continue;
            s.waiting = false;
            sound(s, s.waitingLevel, now);
        }
    }

    // Nothing is playing any more (the node starts over)
    void clear(){
        const size_t count = slots.size();
        slots.assign(count, Slot());
        lastGate.clear();
    }

    // What the slots put out
    std::vector<float> gates() const {
        std::vector<float> out;
        for(auto& s : slots) out.push_back(s.gate);
        return out;
    }
    std::vector<float> values(int which) const {
        std::vector<float> out;
        for(auto& s : slots) out.push_back(s.values[which]);
        return out;
    }
    // The lane a slot is held by, -1 for none
    std::vector<int> lanes() const {
        std::vector<int> out;
        for(auto& s : slots) out.push_back(s.held ? s.lane : -1);
        return out;
    }
    int held() const {
        int n = 0;
        for(auto& s : slots) if(s.held) n++;
        return n;
    }

    // A lane's entry of a vector, or its last one when the vector is shorter
    static float laneValue(const std::vector<float>& values, int lane, float fallback){
        if(values.empty()) return fallback;
        return values[std::min<size_t>(lane < 0 ? 0 : lane, values.size() - 1)];
    }

private:
    struct Slot {
        int lane = -1;
        bool held = false;           // a lane's note is on it (sounding, or waiting to)
        bool waiting = false;        // its note waits for the slot's 0 to have lasted
        float waitingLevel = 0;
        float gate = 0;              // what the slot puts out
        uint64_t startedOrder = 0;
        uint64_t releasedOrder = 0;  // 0: never used
        double startedAt = 0;
        double zeroedAt = -1.0e9;    // when its gate last went to 0
        std::array<float, kValues> values{};
    };

    void sound(Slot& s, float level, double now){
        s.gate = level;
        s.startedAt = now;
        for(int which = 0; which < kValues; which++) s.values[which] = laneValue(inputs[which], s.lane, s.values[which]);
    }

    void start(int lane, float level, bool steal, double now){
        Slot* chosen = nullptr;
        // the slot free for the longest (one never used before any other)
        for(auto& s : slots){
            if(s.held) continue;
            if(!chosen || s.releasedOrder < chosen->releasedOrder) chosen = &s;
        }
        if(!chosen && steal){
            for(auto& s : slots) if(!chosen || s.startedOrder < chosen->startedOrder) chosen = &s;
        }
        if(!chosen) return;   // no room and no stealing: the note is not played
        Slot& s = *chosen;
        s.lane = lane;
        s.held = true;
        s.startedOrder = ++order;
        if(s.gate > 0){
            // stolen while sounding: its gate goes to 0 first
            s.gate = 0;
            s.zeroedAt = now;
        }
        if(now - s.zeroedAt < kZeroTime){
            s.waiting = true;
            s.waitingLevel = level;
        }else{
            s.waiting = false;
            sound(s, level, now);
        }
    }

    void release(int lane, double now){
        for(auto& s : slots){
            if(!s.held || s.lane != lane) continue;
            s.held = false;
            s.releasedOrder = ++order;
            if(s.waiting) s.waiting = false;   // let go before it sounded
            else{
                s.gate = 0;
                s.zeroedAt = now;
            }
        }
    }

    std::vector<Slot> slots = std::vector<Slot>(8);
    std::vector<float> lastGate;
    std::array<std::vector<float>, kValues> inputs;
    uint64_t order = 0;
};

#endif /* scVoiceAllocatorEngine_h */
