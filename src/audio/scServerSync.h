//
//  scServerSync.h
//  ofxOceanodeSuperCollider
//
//  Waiting for the server instead of guessing how long it takes.
//
//  /b_alloc, /b_allocRead and /b_gen are asynchronous: scsynth queues them
//  behind whatever else it is loading. At start-up that is every SynthDef and
//  sample of the preset, for seconds. A node that waited a fixed time and then
//  wrote into its new buffer wrote into nothing (the data is dropped without a
//  word), and one that made its synth before the buffer was filled got a synth
//  that stays silent: the convolution reverbs came up dry.
//
//  One of these per server, per thing waited for:
//
//      s.sync.listen(server);                    // once, e.g. in buildSynth
//      ...send the asynchronous commands...
//      s.sync.reset();
//      if(s.sync.caughtUp(server, dt)) { ...the server has done them all... }
//

#ifndef scServerSync_h
#define scServerSync_h

#include "ofxSCServer.h"
#include "ofxOscMessage.h"

class scServerSync {
public:
    scServerSync() = default;
    scServerSync(const scServerSync&) = delete;             // the listener holds this
    scServerSync& operator=(const scServerSync&) = delete;

    // Hears the server's /synced. Call before the first caughtUp(); again for
    // the same server does nothing.
    void listen(ofxSCServer* server) {
        if(server == nullptr || server == heard) return;
        heard = server;
        listener = server->newFeedbackMessage.newListener([this](ofxOscMessage& msg) {
            if(id < 0 || msg.getAddress() != "/synced" || msg.getNumArgs() < 1) return;
            if(msg.getArgAsInt(0) == id) synced = true;
        });
    }

    // Forget the question: the next caughtUp() asks again.
    void reset() { id = -1; synced = false; waited = 0.0f; }

    // True once the server has finished every asynchronous command sent
    // before the first call after reset(). Call it every frame with the
    // frame's time; it asks again if no answer came (a lost reply).
    bool caughtUp(ofxSCServer* server, float dt) {
        if(server == nullptr) return false;
        // Recording a score only: nothing reaches the live server, and the
        // offline one runs each command to its end before the next.
        if(server->isNRTCaptureOnly()) return true;
        if(synced) return true;
        waited += dt;
        if(id < 0 || waited > kRetrySec) {
            id     = server->requestSync();
            waited = 0.0f;
        }
        return false;
    }

private:
    static constexpr float kRetrySec = 5.0f;
    ofxSCServer*    heard  = nullptr;
    ofEventListener listener;
    int             id     = -1;     // asked, not answered yet
    bool            synced = false;  // answered
    float           waited = 0.0f;   // seconds since asked
};

#endif /* scServerSync_h */
