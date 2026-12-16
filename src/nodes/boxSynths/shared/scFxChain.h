#pragma once
//
//  scFxChain.h
//  ofxOceanodeSuperCollider
//
//  A Box's effect stages after its voices (saturation, EQ, echo, reverb...),
//  one synth per stage in its own group, in running order. A stage that is on
//  gets a live input bus and its synth (made configured: its controls are in
//  the /s_new); a stage turned off gets \on 0 and runs until its tail has
//  rung out, then the Box frees it. The chain is routed from the last running
//  stage back: each one writes into the next one's input, the last into the
//  Box's output.
//
//      scFxChain::Stages h;
//      h.count = NumStages; h.channels = channels.get(); h.out = st.out;
//      h.on = [&](int s){ return stageOn(s); };
//      h.def = [&](int s){ return stageDef(s); };
//      h.send = [&](int s, ofxSCSynth* x){ sendStage(s, x, server); };
//      h.tail = [&](int s){ return stageTail(s); };
//      h.group = [&](int s){ return st.groups[SlFx + s]->nodeID; };
//      h.ready = [&]{ return scFxDefinitionsReady(servers, server); };
//      h.noOnControl = StEq;
//      scFxChain::update(server, st.fx, h);
//      const int head = scFxChain::route(st.fx, std::max(0, st.out));   // where the voices write
//
//  The stage struct needs synth, in, running and offAt; a `sent` send cache
//  (scSynthControlBatch::Cache) and an `outSent` int are used when present.
//  Header-only, so the app projects need no new file.
//

#include "ofxSCServer.h"
#include "ofxSCSynth.h"
#include "ofxSCBus.h"
#include "../../../audio/scLive.h"
#include "../../../audio/scFxRouting.h"

#include <functional>
#include <string>
#include <type_traits>
#include <utility>

namespace scFxChain {

struct Stages {
    int count = 0, channels = 2, out = 0;
    std::function<float(int)> on;                       // > 0: the stage runs
    std::function<std::string(int)> def;                // its SynthDef
    std::function<void(int, ofxSCSynth*)> send;         // its controls
    std::function<float(int)> tail;                     // seconds it rings after \on 0
    std::function<int(int)> group;                      // the group it runs in
    std::function<bool()> ready;                        // the effect SynthDefs are on the server
    int noOnControl = -1;                               // a stage without \on (the EQ)
};

namespace detail {
template<class F, class = void> struct hasSent : std::false_type {};
template<class F> struct hasSent<F, std::void_t<decltype(std::declval<F&>().sent)>> : std::true_type {};
template<class F, class = void> struct hasOutSent : std::false_type {};
template<class F> struct hasOutSent<F, std::void_t<decltype(std::declval<F&>().outSent)>> : std::true_type {};
}

// Starts, wakes and tails off the stages as they are turned on and off
template<class FxArray>
void update(ofxSCServer* server, FxArray& fx, const Stages& h) {
    for(int s = 0; s < h.count; s++){
        auto& f = fx[s];
        if(h.on(s) > 0){
            if(!f.synth && !h.ready()) continue;
            if(!scLive::bus(server, f.in)){
                delete f.in;
                f.in = new ofxSCBus(RATE_AUDIO, h.channels, server);
                if(!scLive::bus(server, f.in)){ f.in->free(); delete f.in; f.in = nullptr; continue; }
                if(f.synth) f.synth->set("in", f.in->index);
            }
            if(!f.synth){
                f.synth = new ofxSCSynth(h.def(s), server);
                f.synth->set("in", f.in->index);
                f.synth->set("out", std::max(0, h.out));
                h.send(s, f.synth);
                f.synth->createAndRun(1, h.group(s), true);
            }else{
                h.send(s, f.synth);
                if(!f.running) f.synth->run(true);
            }
            f.running = scFxCanRoute(f.synth, server);
            f.offAt = -1.0f;
        }else if(f.synth && f.running && f.offAt < 0.0f){
            if(s != h.noOnControl) f.synth->set("on", 0.0f);
            if constexpr(detail::hasSent<std::decay_t<decltype(f)>>::value)
                f.sent.erase("on");   // turned on again, \on must be sent again
            f.offAt = ofGetElapsedTimef() + h.tail(s);
        }
    }
}

// The running stages, last to first: each writes into the next one's input,
// the last into `out`. Returns the bus the voices (or the spreader) write to.
template<class FxArray>
int route(FxArray& fx, int out) {
    int next = out;
    for(int s = (int)std::size(fx) - 1; s >= 0; s--){
        auto& f = fx[s];
        if(!f.synth || !f.running || !f.in) continue;
        if constexpr(detail::hasOutSent<std::decay_t<decltype(f)>>::value){
            if(f.outSent != next){ f.synth->set("out", next); f.outSent = next; }
        }else{
            f.synth->set("out", next);
        }
        next = f.in->index;
    }
    return next;
}

}
