#!/usr/bin/env python3
"""Load the generated AnalogBox sounds through production C++, exercise hold
recall and migration, and capture production NRT sound-check scores."""
from pathlib import Path
import os,runpy,sys,json
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/'ofxOceanode/tests'))
import macro_mixer_regression as native
work=Path(os.environ.get('TRANSCENDANCE_CHECK_DIR','/tmp/transcendance/native')).resolve();work.mkdir(parents=True,exist_ok=True)
preset=ROOT/'output/TRANSCENDANCE/Presets/TRANSCENDANCE/1--TRANSCENDANCE'
for name,source in [('keys',preset/'SC_analogBox_1.json'),('pad',preset/'SC_analogBox_2.json')]:
 (work/(name+'.json')).write_text(source.read_text())
original=native.main
cases=r'''
#include "synthdefs/scSynthdefCompiler.h"
#include "nodes/recording/scBake.h"
// Unused UI/compiler services are unavailable in this headless sound fixture.
scSynthdefCompiler& scSynthdefCompiler::get(){ throw std::runtime_error("Unexpected compiler use"); }
bool scBake::drawNodeMenu(scNode&){ return false; }
int main(int argc,char**argv){
 assert(argc==3);std::filesystem::current_path(argv[2]);ofDisableDataPath();
 auto window=std::make_shared<ofAppNoWindow>();ofGetMainLoop()->setCurrentWindow(window);
 std::vector<serverManager*> servers;
 for(const std::string name:{"keys","pad"}){
  const std::string dir=WORK;
  auto state=ofLoadJson(dir+"/"+name+".json");
  scAnalogBox box(servers);box.setup();box.voices=(name=="pad"?6:3);box.outChannels=2;box.master=.3f;
  box.presetRecallAfterSettingParameters(state);
  auto sound=box.captureSnapshot();
  assert(std::abs(sound["controls"]["Env1_Hold"].get<float>()-(name=="pad"?.400647f:.387122f))<1e-5);
  if(name=="pad") assert(sound["controls"]["Osc1_Channel_Detune"]==-11.f);
  // Old named sounds and old snapshots must not inherit the previous hold.
  auto legacy=state;legacy["analogBox"].erase("Env1_Hold");legacy["analogBox"].erase("Env1_Delay");
  legacy["analogBox"].erase("Osc1_Channel_Detune");
  box.presetRecallAfterSettingParameters(legacy);
  assert(box.osc[0].channelDetune.get()==0.f);
  assert(box.captureSnapshot()["controls"]["Env1_Hold"]==0.0f);
  box.presetRecallAfterSettingParameters(state);
  auto old=sound;old["controls"].erase("Env1_Hold");old["controls"].erase("Env1_Delay");
  old["controls"].erase("Osc1_Channel_Detune");
  box.applyState(old,old,1,true);assert(box.osc[0].channelDetune.get()==0.f);assert(box.captureSnapshot()["controls"]["Env1_Hold"]==0.0f);
  box.presetRecallAfterSettingParameters(state);
  ofxSCServer capture("127.0.0.1",9,0);capture.beginNRTCapture(true);
  capture.setNRTTimeProvider([&](){return capture.nrtTime;});capture.setNRTTimeProviderEnabled(true);
  auto ack=[&](){auto nodes=capture.nodeFeedbackFunctions;for(auto&e:nodes)if(e.first->nodeID>0&&!e.first->isCreated()&&!e.first->hasEnded()){
    ofxOscMessage go;go.setAddress("/n_go");go.addIntArg(e.first->nodeID);e.first->feedbackListener(go);
  }};
  ofxOscMessage root;root.setAddress("/g_new");root.addIntArg(1);root.addIntArg(0);root.addIntArg(0);capture.sendMsg(root);
  capture.setNRTTime(.1);box.buildSynth(&capture);box.setOutputBus(&capture,0,0);box.createSynth(&capture);ack();box.resendParametersForNRT();
  assert(box.states.at(&capture).banks.size()==(name=="pad"?2:1));
  if(name=="keys"){
    box.osc[0].channelDetune=60.f;
    box.outChannels=4;
    assert(box.states.at(&capture).banks.size()==4);
    box.transpose=std::vector<float>{0};
    box.panP=std::vector<float>{.5f};
    box.filterOn=false;
    box.osc[0].fine=0.f;
    box.pitch=std::vector<float>{69,69,69};
    capture.setNRTTime(.3);box.gate=std::vector<float>{1,0,0};ack();
    capture.setNRTTime(2.4);box.osc[0].channelDetune=-60.f;
    capture.setNRTTime(4.5);box.osc[0].channelDetune=0.f;
    box.updateParts(&capture,box.states.at(&capture));
    assert(box.states.at(&capture).banks.size()==1);
    capture.setNRTTime(5.5);box.outChannels=1;box.osc[0].channelDetune=90.f;
    assert(box.bankCount()==1);
    capture.setNRTTime(6.5);box.gate=std::vector<float>{0};
  }else{
  capture.setNRTTime(.3);box.pitch=std::vector<float>{53,58,59};box.gate=std::vector<float>{.78f,.55f,.55f};ack();
  capture.setNRTTime(2.3);box.gate=std::vector<float>{0};
  }
  capture.setNRTTime(7.5);box.free(&capture);
  capture.endNRTCapture(8);assert(capture.writeNRTScore(dir+"/"+name+".osc",8));
 }
 std::cout<<"PASS: generated AnalogBox sounds recalled by production C++; hold preserved, legacy presets/snapshots reset hold; NRT scores captured\n";
}
'''.replace('WORK',json.dumps(str(work)))
def replacement(**kw):
 native.CASES=cases
 original(**kw)
native.main=replacement
os.environ['OCEANODE_TEST_BOX']='analogBox';os.environ['OCEANODE_TEST_BUILD_DIR']=str(work/'build');os.environ.setdefault('OCEANODE_TEST_JOBS','4')
runpy.run_path(str(ROOT/'tools/tests/box_gate_mode_test.py'),run_name='__main__')
