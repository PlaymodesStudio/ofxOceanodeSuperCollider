#pragma once
//
//  scLive.h
//  ofxOceanodeSuperCollider
//
//  Whether a bus or buffer still owns its range on a server. After a server
//  reboot (or a free) the wrapper keeps its old index, but the server's table
//  no longer points back at it: using it then would write into someone
//  else's range, and freeing it would free someone else's. Every node asks
//  here before it sets, maps or frees one.
//
//  Header-only, so the app projects need no new file.
//

#include "ofxSCServer.h"
#include "ofxSCBus.h"
#include "ofxSCBuffer.h"

namespace scLive {

// The bus is the one its server's table holds at its index (audio or control,
// by the bus's own rate)
inline bool bus(ofxSCServer* server, const ofxSCBus* b) {
    if(!server || !b || b->index < 0) return false;
    const auto& table = b->rate == RATE_CONTROL ? server->controlBusses : server->audioBusses;
    return b->index < (int)table.size() && table[b->index] == b;
}

inline bool buffer(ofxSCServer* server, const ofxSCBuffer* b) {
    if(!server || !b || b->index < 0) return false;
    return b->index < (int)server->buffers.size() && server->buffers[b->index] == b;
}

// Gives its range back if it still owns it, deletes it, nulls the pointer
inline void dropBus(ofxSCServer* server, ofxSCBus*& b) {
    if(!b) return;
    if(bus(server, b)) b->free();
    delete b;
    b = nullptr;
}

// A live bus of `channels` channels at `rate`: kept when it already is one,
// else made again. Null when the server has no range left.
inline void ensureBus(ofxSCServer* server, ofxSCBus*& b, int rate, int channels) {
    if(bus(server, b) && b->rate == rate && b->channels == channels) return;
    dropBus(server, b);
    b = new ofxSCBus(rate, channels, server);
    if(!bus(server, b)) { b->free(); delete b; b = nullptr; }
}

}
