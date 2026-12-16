#pragma once
//
//  scRootedBox.h
//  ofxOceanodeSuperCollider
//
//  The server side of a Box built from small synths under one root group per
//  server (the gen-2 Boxes: Aliasing, FM, Abyss, SteamPipe, Physical, Anima).
//  The root holds one group per part in running order; the node's place in
//  the graph is the root's, so moving it moves everything, pausing it pauses
//  everything, and its head (the root) is what upstream nodes go before.
//
//  This base holds what every such Box did the same way: making the root,
//  freeing, placing, the output bus, running / pausing (On, Mute Pauses
//  Sources) and a rebuild in the old root's place. The Box keeps what is its
//  own: what it creates under the root (createSynth, starting with
//  createRoot), what it frees (release), its routing (routeChain) and its
//  inputs. It names this base a friend and keeps, per server, a State with
//  root, groups, created and out:
//
//      class scFMBox : public scRootedBox<scFMBox> {
//          friend class scRootedBox<scFMBox>;
//          std::map<ofxSCServer*, State> states;
//          void release(ofxSCServer*, State&);
//          void routeChain(State&);
//          void refreshOutputs();
//      };
//
//  Header-only, so the app projects need no new file.
//

#include "../../../scNode.h"
#include "ofxSCGroup.h"

template<class Box>
class scRootedBox : public scNode {
public:
    using scNode::scNode;

    // a fresh root (created by createSynth), after freeing what was there
    void buildSynth(ofxSCServer* server) override {
        if(!server) return;
        auto& st = box().states[server]; box().release(server, st); st.root = new ofxSCGroup(server);
    }
    void free(ofxSCServer* s) override {
        auto it = box().states.find(s);
        if(it != box().states.end()) { box().release(s, it->second); it->second.out = -1; }
    }
    void moveSynthBefore(ofxSCServer* s, int id) override {
        auto it = box().states.find(s);
        if(it != box().states.end() && it->second.created) it->second.root->moveBefore(id);
    }
    // the head of the node's chain: its root (-1 when not built)
    int getLastSynthID(ofxSCServer* s) override {
        auto it = box().states.find(s);
        return it != box().states.end() && it->second.created ? it->second.root->nodeID : -1;
    }
    void setOutputBus(ofxSCServer* s, int, int bus) override {
        auto& st = box().states[s]; st.out = bus; if(st.created) box().routeChain(st);
    }
    int getOutputBusIndex(ofxSCServer* s, int) override {
        auto it = box().states.find(s); return it == box().states.end() ? -1 : it->second.out;
    }
    void activate() override { for(auto& [s, st] : box().states) if(st.created) st.root->run(runsOn(s)); }
    void deactivate() override { for(auto& [s, st] : box().states) if(st.created) st.root->run(false); }
    void applyGraphSuspended(ofxSCServer* server, bool suspended) override {
        setGraphSuspendedFlag(server, suspended);
        const auto it = box().states.find(server);
        if(it != box().states.end() && it->second.created && it->second.root) it->second.root->run(runsOn(server));
    }

protected:
    int placeBefore = -1;   // rebuild: the old root the new one goes before

    // createSynth's start: the root in place (before the old one on a
    // rebuild, else at the head of the default group) and its part groups
    template<class State>
    void createRoot(ofxSCServer* server, State& st) {
        if(placeBefore >= 0) st.root->create(2, placeBefore); else st.root->create(0, 1);
        for(auto*& g : st.groups) { g = new ofxSCGroup(server); g->create(1, st.root->nodeID); }
    }

    // A new voice / speaker count: everything again, but in the old root's
    // place. The graph is not recomputed (same topology), so a root at the
    // head of the default group would run before the nodes feeding Gate /
    // Pitch / In by cable, read silent buses and stay quiet until a reconnection.
    void rebuildInPlace() {
        for(auto& [s, st] : box().states) if(st.created) {
            const bool wasLatency = s->getBLatency(); s->setBLatency(true);
            ofxSCGroup* old = st.root; st.root = nullptr;
            box().release(s, st);            // the old synths go with their root below
            st.root = new ofxSCGroup(s);
            placeBefore = old->nodeID; box().createSynth(s); placeBefore = -1;
            old->free(); delete old;
            s->setBLatency(wasLatency);
        }
        box().refreshOutputs();
    }

private:
    Box& box() { return static_cast<Box&>(*this); }
};
