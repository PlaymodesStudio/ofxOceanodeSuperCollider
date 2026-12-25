#!/usr/bin/env python3
"""AnalogBox oscillator def swap (ABOsc <-> ABOscMorph) and cached control batches.

Real scAnalogBox + OF parameters, captured OSC (no server, no audio device).
Runs on the native gate-mode fixture (tools/tests/box_gate_mode_test.py),
restricted to AnalogBox.
  - oscillators start as ABOsc (one MorphOsc); osc 1 never morphs
  - a morph frame with nothing changed sends no oscillator / filter controls
  - Sync at a fractional activation swaps oscillator 2 to ABOscMorph (the old
    synth faded by presence, freed later), and back to ABOsc once it settles
  - default patch (Env1 -> Amp, gated): oscillators / filter get \\sleep 1 and
    ABAmp's gate / Amp buses (silent voices sleep)
  - Detune Copies: 3 copies on 8 channels (each copy's level x sqrt(8/3)),
    0 = one per channel, clamped to 2..channels, older presets recall 0, not
    part of snapshots
Run with python3.14 and, for the oscpack sanitizer noise,
UBSAN_OPTIONS=suppressions=<file with alignment:NetworkingUtils.cpp and
vptr:unique_ptr.h>:halt_on_error=0 ASAN_OPTIONS=detect_leaks=0
"""
from pathlib import Path
import os,runpy,sys
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root.parent/'ofxOceanode/tests'))
import macro_mixer_regression as native
original=native.main
extra=r'''
 {
    // (leaked: oscpack's receive thread races the socket's teardown under ASan)
    auto& capture=*new ofxSCServer("127.0.0.1",9,0);capture.beginNRTCapture(true);
    auto ack=[&](){auto nodes=capture.nodeFeedbackFunctions;for(const auto&e:nodes)
        if(e.first->nodeID>0 && !e.first->isCreated() && !e.first->hasEnded()){
            ofxOscMessage go;go.setAddress("/n_go");go.addIntArg(e.first->nodeID);e.first->feedbackListener(go);
        }};
    auto each=[&](size_t from,auto f){
        for(size_t i=from;i<capture.nrtEvents.size();++i){const auto&b=capture.nrtEvents[i].bundle;
            for(int m=0;m<b.getMessageCount();++m)f(b.getMessageAt(m));}
    };
    auto controls=[&](size_t from,const std::set<int>& ids){
        size_t n=0;each(from,[&](const ofxOscMessage&m){
            if((m.getAddress()=="/n_set"||m.getAddress()=="/n_setn") && m.getNumArgs() && ids.count(m.getArgAsInt(0)))++n;});
        return n;
    };
    auto created=[&](size_t from,const std::string& prefix){
        std::vector<std::string> out;each(from,[&](const ofxOscMessage&m){
            if(m.getAddress()=="/s_new" && m.getArgAsString(0).rfind(prefix,0)==0)out.push_back(m.getArgAsString(0));});
        return out;
    };
    auto freed=[&](size_t from,int id){
        bool f=false;each(from,[&](const ofxOscMessage&m){if(m.getAddress()=="/n_free" && m.getArgAsInt(0)==id)f=true;});
        return f;
    };
    ofEventArgs args;
    scAnalogBox box(servers);box.setup();box.oscCount=2;
    box.buildSynth(&capture);box.setOutputBus(&capture,0,0);box.createSynth(&capture);ack();
    auto& st=box.states.at(&capture);
    assert(st.banks[0].osc[0] && st.banks[0].osc[1] && !st.banks[0].oscMorph[0] && !st.banks[0].oscMorph[1]);
    assert(created(0,"ABOscMorph").empty() && created(0,"ABOsc").size()==2);
    {   // default patch (Env1 -> Amp, gated): the oscillators / filter told to sleep, on ABAmp's gate / Amp buses
        auto& bk=st.banks[0];
        assert(box.vcaOn() && bk.sleep==1.0f);
        auto last=[&](int id,const std::string& key,float& v){bool got=false;each(0,[&](const ofxOscMessage&m){
            if((m.getAddress()=="/s_new"||m.getAddress()=="/n_set") ){int start=m.getAddress()=="/s_new"?4:1;
                int node=m.getAddress()=="/s_new"?m.getArgAsInt(1):m.getArgAsInt(0); if(node!=id)return;
                for(int a=start;a+1<m.getNumArgs();a+=2) if(m.getArgType(a)==OFXOSC_TYPE_STRING && m.getArgAsString(a)==key){
                    v=m.getArgType(a+1)==OFXOSC_TYPE_INT32?(float)m.getArgAsInt(a+1):m.getArgAsFloat(a+1);got=true;}}});return got;};
        float s0=-1,s1=-1,sf=-1,g0=-1,ga=-2,m0=-1,ma=-2;
        assert(last(bk.osc[0]->nodeID,"sleep",s0) && last(bk.osc[1]->nodeID,"sleep",s1) && last(bk.filter->nodeID,"sleep",sf));
        assert(s0==1 && s1==1 && sf==1);
        assert(last(bk.osc[0]->nodeID,"gate",g0) && last(bk.amp->nodeID,"gate",ga) && g0==ga && ga>0);
        assert(last(bk.filter->nodeID,"mamp",m0) && last(bk.amp->nodeID,"mamp",ma) && m0==ma && ma>=0);
        std::cout<<"PASS: sleep 1, gate bus "<<ga<<", Amp bus "<<ma<<" on oscillators and filter\n";
    }
    {   // Detune Copies: 8 channels, Ch Detune 12 ct on oscillator 1
        box.outChannels=8; box.osc[0].channelDetune=12.f; box.update(args);ack();box.update(args);ack();
        // a control's last value sent to a node: /s_new pairs, /n_set pairs, /n_setn (name, count, values: the first)
        auto lastv=[&](int id,const std::string& key){float v=-999;each(0,[&](const ofxOscMessage&m){
            const std::string ad=m.getAddress(); auto num=[&](int a){return m.getArgType(a)==OFXOSC_TYPE_INT32?(float)m.getArgAsInt(a):m.getArgAsFloat(a);};
            if(ad=="/s_new"||ad=="/n_set"){ bool sn=ad=="/s_new"; if((sn?m.getArgAsInt(1):m.getArgAsInt(0))!=id)return;
                for(int a=sn?4:1;a+1<m.getNumArgs();a+=2) if(m.getArgType(a)==OFXOSC_TYPE_STRING && m.getArgAsString(a)==key) v=num(a+1); }
            else if(ad=="/n_setn"){ if(m.getArgAsInt(0)!=id)return;
                for(int a=1;a+1<m.getNumArgs();){ if(m.getArgType(a)!=OFXOSC_TYPE_STRING){++a;continue;}
                    const int cnt=m.getArgAsInt(a+1); if(m.getArgAsString(a)==key && cnt>0) v=num(a+2); a+=2+cnt; } }
        });return v;};
        assert(box.detuneCopies.get()==3 && st.banks.size()==3);
        const float master=box.master.get();
        for(auto& bk:st.banks){ float lv=lastv(bk.amp->nodeID,"level"); assert(std::abs(lv-master*std::sqrt(8.f/3.f))<1e-4f); }
        float f0=lastv(st.banks[0].osc[0]->nodeID,"fine");
                assert(std::abs(f0+6.f)<1e-3f && std::abs(st.banks[0].offset+.5f)<1e-6f && std::abs(st.banks[1].offset)<1e-6f && std::abs(st.banks[2].offset-.5f)<1e-6f);
        box.detuneCopies=0; box.update(args);ack();box.update(args);ack();
        assert(st.banks.size()==8);
        for(auto& bk:st.banks) assert(std::abs(lastv(bk.amp->nodeID,"level")-master)<1e-4f);
        box.detuneCopies=1; box.update(args);ack();box.update(args);ack(); assert(st.banks.size()==2);
        box.detuneCopies=16; box.update(args);ack();box.update(args);ack(); assert(st.banks.size()==8);
        // an older preset (no Detune Copies saved): one copy per channel
        ofJson pj; box.presetSave(pj); pj["analogBox"].erase(box.detuneCopies.getEscapedName()); box.detuneCopies=3;
        box.presetRecallAfterSettingParameters(pj); assert(box.detuneCopies.get()==0);
        // not part of snapshots
        auto snap=box.snaps.captureForExternalMorph(); assert(!snap["controls"].contains(box.detuneCopies.getEscapedName()));
        box.detuneCopies=3; box.osc[0].channelDetune=0.f; box.outChannels=2; box.update(args);ack();box.update(args);ack();
        assert(st.banks.size()==1);
        std::cout<<"PASS: Detune Copies 3 of 8 channels (level sqrt(8/3)), 0 = all, clamps 2..channels, older presets recall all, not in snapshots\n";
    }
    // cached batches: an unchanged morph frame sends nothing to the oscillators / filter
    auto a=box.snaps.captureForExternalMorph(),b=a;
    box.snaps.applyExternalMorph(a,a,.5f,false);ack();
    std::set<int> ids{st.banks[0].osc[0]->nodeID,st.banks[0].osc[1]->nodeID,st.banks[0].filter->nodeID};
    auto from=capture.nrtEvents.size();
    box.snaps.applyExternalMorph(a,a,.6f,false);
    assert(controls(from,ids)==0);
    std::set<int> sources;
    for(auto& v : box.modulation.states.at(&capture).lfo) for(auto* s : v) if(s) sources.insert(s->nodeID);
    for(auto& v : box.modulation.states.at(&capture).env) for(auto* s : v) if(s) sources.insert(s->nodeID);
    assert(!sources.empty() && controls(from,sources)==0);
    // a change goes out alone
    b["controls"][box.osc[1].skew.getEscapedName()]=.5f;
    from=capture.nrtEvents.size();box.snaps.applyExternalMorph(a,b,.5f,false);
    assert(controls(from,ids)>0);
    // Sync morph: oscillator 2 swapped to ABOscMorph at the first fractional value
    b=a;b["controls"][box.osc[1].sync.getEscapedName()]=true;
    const int oldId=st.banks[0].osc[1]->nodeID;
    from=capture.nrtEvents.size();box.snaps.applyExternalMorph(a,b,.3f,false);ack();
    assert(st.banks[0].oscMorph[1] && !st.banks[0].oscMorph[0] && st.banks[0].osc[1]->nodeID!=oldId && st.banks[0].retiring.size()==1);
    assert(created(from,"ABOscMorph").size()==1);
    from=capture.nrtEvents.size();box.snaps.applyExternalMorph(a,b,.7f,false);ack();
    assert(created(from,"ABOsc").empty());                                  // no swap while it morphs
    // settled at 1: still ABOscMorph until the lag lands, then back to ABOsc
    box.snaps.applyExternalMorph(a,b,1.f,true);box.update(args);ack();
    assert(st.banks[0].oscMorph[1]);
    const int morphId=st.banks[0].osc[1]->nodeID;
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    from=capture.nrtEvents.size();box.update(args);ack();
    assert(!st.banks[0].oscMorph[1] && st.banks[0].osc[1]->nodeID!=morphId);
    auto back=created(from,"ABOsc");assert(back.size()==1 && back[0].rfind("ABOscMorph",0)!=0);
    assert(freed(from,oldId));                                              // the first one, faded out
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    from=capture.nrtEvents.size();box.update(args);
    assert(freed(from,morphId) && st.banks[0].retiring.empty());
    // a full resend (preset recall / NRT) sends everything again
    from=capture.nrtEvents.size();box.resendParametersForNRT();
    assert(controls(from,{st.banks[0].osc[0]->nodeID,st.banks[0].osc[1]->nodeID,st.banks[0].filter->nodeID})>=3);
    box.free(&capture);assert(st.banks.empty() || st.banks[0].retiring.empty());
    capture.endNRTCapture();
    std::cout<<"PASS: AnalogBox runs ABOsc, swaps to ABOscMorph only during a fractional Sync and back once settled; cached batches send only changes\n";
 }
'''
def main(*args,**kwargs):
    native.CASES=native.CASES.replace('std::cout << "PASS: Box synths',extra+'\nstd::cout << "PASS: Box synths',1)
    return original(*args,**kwargs)
native.main=main
native.PRELUDE+='#include <thread>\n#include <chrono>\n#include <set>\n'
native.STUBS=r'''
// link stubs (the fixture predates these)
#include "nodes/recording/scBake.h"
bool scBake::drawNodeMenu(scNode&){return false;}
ofxOceanodeNode* ofxOceanodeContainer::getNodeFromParameter(ofxOceanodeAbstractParameter&){return nullptr;}
'''
os.environ['OCEANODE_TEST_BOX']='analogBox'
_orig=main
def main2(*a,**k):
    native.PRELUDE+='\n#include "ofxOceanodeContainer.h"\n'+native.STUBS
    return _orig(*a,**k)
native.main=main2
runpy.run_path(str(root/'tools/tests/box_gate_mode_test.py'),run_name='__main__')
