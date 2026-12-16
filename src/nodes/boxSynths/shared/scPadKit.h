#pragma once
//
//  scPadKit.h
//  ofxOceanodeSuperCollider
//
//  The pad-kit skeleton SampleBox and DrumKitBox share: a list of pads, each
//  with its own controls (parameter names ending in " n", saved by their base
//  name), a modulation and a sample that move with the pad.
//
//  A Box keeps its own addPad / removePad / movePad / applyPadState: what it
//  does between these steps (DrumKitBox's ducking and Style list, SampleBox's
//  Sample Gain default) and what it sends afterwards differ. These are the
//  steps themselves. A Box with a control index must invalidate it after
//  addModControl / eraseControlsOf (both change the list).
//
//  Pad needs: name, sample (unique_ptr: path, playPath, channels, buffers,
//  task), mod (scModulation). Control needs: key, base, pad, b, i, add, save,
//  load.
//
//  Header-only, so the app projects need no new file.
//

#include "ofJson.h"
#include "ofUtils.h"
#include "ofParameter.h"
#include "ofxOceanodeParameter.h"
#include "ofxSCBuffer.h"
#include "../../../audio/scLive.h"
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

class ofxSCServer;

namespace scPadKit {

// ── Order ───────────────────────────────────────────────────────────────────

// v[from] goes to to; the items between shift one place
template<typename V> void moveItem(V& v, int from, int to) {
    auto x = std::move(v[from]);
    if(from < to) for(int i = from; i < to; i++) v[i] = std::move(v[i + 1]);
    else for(int i = from; i > to; i--) v[i] = std::move(v[i - 1]);
    v[to] = std::move(x);
}

// the selected pad's place after the pad at from moved to to
inline int selectedAfterMove(int selected, int from, int to) {
    if(selected == from) return to;
    if(from < selected && to >= selected) return selected - 1;
    if(from > selected && to <= selected) return selected + 1;
    return selected;
}

// Every pad's state (padState), sample and name move from one place to the
// other; the pads themselves (parameters, outputs, synths) stay. applyState
// runs on each place in order. false: nothing to move.
template<typename Pads, typename State, typename Apply>
bool moveSettings(Pads& pads, int from, int to, State padState, Apply applyState) {
    const int n = (int)pads.size();
    if(from < 0 || to < 0 || from >= n || to >= n || from == to) return false;
    using SamplePtr = std::remove_reference_t<decltype(pads[0]->sample)>;
    std::vector<ofJson> states(n);
    std::vector<SamplePtr> samples(n);
    std::vector<std::string> names(n);
    for(int i = 0; i < n; i++) {
        states[i] = padState(i);
        samples[i] = std::move(pads[i]->sample);
        names[i] = pads[i]->name;
    }
    moveItem(states, from, to);
    moveItem(samples, from, to);
    moveItem(names, from, to);
    for(int i = 0; i < n; i++) {
        pads[i]->sample = std::move(samples[i]);
        pads[i]->name = names[i];
        applyState(i, states[i]);
    }
    return true;
}

// ── Controls ────────────────────────────────────────────────────────────────

// A control of a pad's modulation: publishable, saved, moved with the pad.
// Its base is its key without the pad's suffix ("_3").
template<typename Controls>
void addModControl(Controls& controls, int pad, ofAbstractParameter& param,
                   std::function<std::shared_ptr<ofxOceanodeAbstractParameter>()> add,
                   std::function<std::string()> save, std::function<void(const std::string&)> load) {
    typename Controls::value_type c;
    c.key = param.getEscapedName();
    c.base = c.key;
    const std::string sfx = pad == 0 ? std::string() : "_" + ofToString(pad + 1);
    if(!sfx.empty() && c.base.size() > sfx.size() && c.base.compare(c.base.size() - sfx.size(), sfx.size(), sfx) == 0)
        c.base = c.base.substr(0, c.base.size() - sfx.size());
    c.pad = pad;
    c.add = std::move(add);
    c.save = std::move(save);
    c.load = std::move(load);
    controls.push_back(std::move(c));
}

// A pad's controls leave the list: unpublish(key) first for each (it decides
// whether the key is published), and out of the morph
template<typename Controls, typename Unpublish, typename Morph>
void eraseControlsOf(Controls& controls, int pad, Unpublish unpublish, Morph& morph) {
    std::vector<std::string> keys;
    for(const auto& c : controls) if(c.pad == pad) keys.push_back(c.key);
    for(const auto& key : keys) unpublish(key);
    for(const auto& c : controls) if(c.pad == pad) {
        if(c.b) morph.erase(*c.b);
        if(c.i) morph.erase(*c.i);
    }
    controls.erase(std::remove_if(controls.begin(), controls.end(), [pad](const auto& c) { return c.pad == pad; }), controls.end());
}

// ── A pad's state: its settings by base name, its modulation with relative keys ──

// Every key of a modulation's json (its "Params" targets, its "Generators") through rewrite
template<typename Rewrite>
void rewriteModKeys(ofJson& m, Rewrite rewrite) {
    if(m.contains("Params") && m["Params"].is_array())
        for(auto& e : m["Params"])
            if(e.is_object() && e.contains("key") && e["key"].is_string())
                e["key"] = rewrite(e["key"].get<std::string>());
    if(m.contains("Generators") && m["Generators"].is_object()) {
        ofJson generators = ofJson::object();
        for(auto it = m["Generators"].begin(); it != m["Generators"].end(); ++it)
            generators[rewrite(it.key())] = it.value();
        m["Generators"] = std::move(generators);
    }
}

// name, path, controls (base -> value; a modulated control: its own value,
// the base), mod (toRelative rewrites its keys, see rewriteModKeys)
template<typename Pad, typename Controls, typename ToRelative>
ofJson padState(const Pad& p, int k, const Controls& controls, ToRelative toRelative) {
    ofJson j;
    j["name"] = p.name;
    j["path"] = p.sample->path;
    ofJson values = ofJson::object();
    for(const auto& c : controls) if(c.pad == k) values[c.key] = c.save();
    ofJson bases = ofJson::object();
    for(const auto& c : controls) if(c.pad == k && p.mod.isParamTarget(c.key)) bases[c.key] = 0.0f;
    p.mod.patchBases(bases);
    for(auto it = bases.begin(); it != bases.end(); ++it)
        if(it.value().is_number_integer()) values[it.key()] = ofToString(it.value().get<int>());
        else if(it.value().is_number()) values[it.key()] = ofToString(it.value().get<float>());
    ofJson rel = ofJson::object();
    for(const auto& c : controls) if(c.pad == k && values.contains(c.key)) rel[c.base] = values[c.key];
    j["controls"] = rel;
    ofJson m;
    p.mod.save(m, "");
    toRelative(m);
    j["mod"] = m;
    return j;
}

// A state's name and controls onto pad k (the Box holds its restoring flag)
template<typename Pad, typename Controls>
void loadNameAndControls(Pad& p, int k, Controls& controls, const ofJson& j) {
    if(j.contains("name") && j["name"].is_string()) p.name = j["name"].get<std::string>();
    if(j.contains("controls") && j["controls"].is_object()) {
        const auto& v = j["controls"];
        for(auto& c : controls) {
            const std::string& base = c.base;
            if(c.pad == k && v.contains(base) && v[base].is_string())
                try { c.load(v[base].get<std::string>()); } catch(...) {}
        }
    }
}

// A state's modulation onto mod (toAbsolute rewrites its keys for the pad)
template<typename Mod, typename ToAbsolute>
void loadMod(Mod& mod, const ofJson& j, ToAbsolute toAbsolute) {
    if(!j.contains("mod") || !j["mod"].is_object()) return;
    ofJson m = j["mod"];
    toAbsolute(m);
    mod.load(m, "");
    mod.refresh();
    mod.afterLoad();
}

// ── A pad's sample on the servers: one buffer per channel ───────────────────

template<typename Sample>
void releaseBuffers(Sample& s, ofxSCServer* srv) {
    auto it = s.buffers.find(srv);
    if(it == s.buffers.end()) return;
    for(auto* b : it->second) if(b) { if(scLive::buffer(srv, b)) b->free(); delete b; }
    s.buffers.erase(it);
}

// the sample's buffers on srv, read again unless they are all there and live
template<typename Sample>
void ensureBuffers(Sample& s, ofxSCServer* srv) {
    if(!srv || s.playPath.empty()) return;
    auto it = s.buffers.find(srv);
    if(it != s.buffers.end() && (int)it->second.size() == s.channels &&
       std::all_of(it->second.begin(), it->second.end(), [srv](ofxSCBuffer* b){ return scLive::buffer(srv, b); })) return;
    releaseBuffers(s, srv);
    for(int ch = 0; ch < s.channels; ++ch) {
        auto* b = new ofxSCBuffer(0, 0, srv);
        if(b->index < 0) { delete b; releaseBuffers(s, srv); return; }   // no free buffer
        b->readChannel(s.playPath, {ch});
        s.buffers[srv].push_back(b);
    }
}

// the decoding finished (or abandoned) and every server's buffers freed
template<typename Sample>
void releaseSample(Sample& s) {
    if(s.task.valid()) s.task.wait();
    while(!s.buffers.empty()) releaseBuffers(s, s.buffers.begin()->first);
}

}
