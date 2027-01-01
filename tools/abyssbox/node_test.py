#!/usr/bin/env python3
"""AbyssBox, the real node on the native test host (no server): setup, every factory sound applied.

Checks, per factory sound: its controls arrive, the LFO count, Env 1 -> Amp as the VCA, the routes'
amounts and polarity as make_data.py wrote them; and the placement of one voice (centred).
The build is tools/snapshot_morph_test/dropdown_test.py's (same sources and flags).
"""
from pathlib import Path
import json,os,re,sys,tempfile
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/'ofxOceanode/tests'))
import macro_mixer_regression as native
native.PRELUDE+=native.block((native.ROOT/'src/Nodes/ofxOceanodeNodeModel.cpp').read_text(),'void ofxOceanodeNodeModel::removeSeparator(')+'\n'
native.PRELUDE+='#include "'+str(ROOT/'src/nodes/recording/scBake.h')+'"\n#include "'+str(ROOT/'src/nodes/boxSynths/abyssBox/scAbyssBox.h')+'"\n#include "'+str(ROOT/'src/nodes/boxSynths/abyssBox/scAbyssBoxData.h')+'"\n'
native.PRELUDE+='#include "ofxOceanodeContainer.h"\n'
native.CASES=r'''
// (the node menu's Bake entry is not under test: its source needs the whole bake node)
bool scBake::drawNodeMenu(scNode&){return false;}
// (nor scBoxSwap's menu, the only use of the container's getNodeFromParameter)
ofxOceanodeNode* ofxOceanodeContainer::getNodeFromParameter(ofxOceanodeAbstractParameter&){return nullptr;}
int main(int argc,char**argv){
 std::filesystem::current_path(argv[2]);ofDisableDataPath();ofSeedRandom();auto window=std::make_shared<ofAppNoWindow>();ofGetMainLoop()->setCurrentWindow(window);std::vector<serverManager*> servers;
 auto near=[](float a,float b){if(std::abs(a-b)>1e-4)std::cerr<<a<<" != "<<b<<"\n";assert(std::abs(a-b)<1e-4);};
 scAbyssBox b(servers);b.setup();
 const int NT=scAbyssBox::NUM_TARGETS;
 assert(b.mod.envCount==1);near(b.mod.matrix[scModulation::SRC_ENV*NT+scAbyssBox::Amp],1);assert(b.liveVca());
 const auto data=ofJson::parse(abyssBoxData::factory);
 const auto sounds=b.factory();assert(sounds.size()==21 && data.size()==21);
 int routes=0,bipolar=0,lfos=0;
 for(size_t k=0;k<sounds.size();++k){
  b.snaps.applyExternal(sounds[k]);
  const auto& x=data[k]["extras"];const auto& v=data[k]["values"];
  for(const auto& c:b.sound) near(c->p.get(),v[c->p.getName()].get<float>());
  assert(b.mod.lfoCount==x["abyssModLfos"].get<int>());assert(b.mod.envCount==1);assert(b.liveVca());lfos+=b.mod.lfoCount;
  const auto matrix=x["abyssModMatrix"].get<std::vector<float>>();
  assert(matrix.size()==b.mod.matrix.size());
  std::vector<int> cells;for(const auto& e:x["abyssModParams"])if(e["key"]=="@routes")cells=e["bipolar"].get<std::vector<int>>();
  for(size_t i=0;i<matrix.size();++i){near(b.mod.matrix[i],matrix[i]);if(std::abs(matrix[i])>1e-4f)++routes;
   const bool want=std::find(cells.begin(),cells.end(),(int)i)!=cells.end();
   assert(b.mod.cellBipolar(int(i)/NT,int(i)%NT)==want);bipolar+=want;}
  near(b.driveAmount.get(),x["Drive"].get<float>());assert(b.driveType.get()==x["Drive_Type"].get<int>());
  assert(b.delaysOn.get()==x["Delays_On"].get<bool>());near(b.delayTime[1].get(),x["Delay_2_Time"].get<float>());
  near(b.delayFb[0].get(),x["Delay_1_Feedback"].get<float>());assert(b.rvbOn.get()==x["Reverb_On"].get<bool>());
  for(int li=0;li<b.mod.lfoCount;++li){const auto L="LFO"+ofToString(li+1)+"_";
   assert(b.mod.lfoSync[li].get()==false);near(b.mod.lfoHz[li].get()[0],x[L+"Hz"][0].get<float>());
   assert(b.mod.effectiveRandom(li)==(x[L+"Model"].get<int>()==3?1:0));near(b.mod.lfoRound[li].get()[0],x[L+"Round"][0].get<float>());
   near(b.mod.lfoNWaves[li].get(),0);}
  near(b.mod.envs[0].a.get(),x["Env1_Attack"].get<float>());near(b.mod.envs[0].cd.get(),-6.9f);near(b.mod.envs[0].s.get(),x["Env1_Sustain"].get<float>());
 }
 // Harsh Wall: RANDOM -> DRIVE is a parameter route on the Drive control
 b.snaps.applyExternal(sounds[19]);assert(b.mod.params.size()==1 && b.mod.params[0].key=="Drive");
 // one voice sits in the middle of two speakers; Spread is the default placement
 b.snaps.applyExternal(sounds[20]);b.voices=1;b.channels=2;assert(b.placement.get()==1);{auto p=b.panPositions();assert(p.size()==1);near(p[0],.5f);}
 b.voices=4;{auto p=b.panPositions();near(p[0],0);near(p[3],1);}
 b.placement=0;{auto p=b.panPositions();assert(p.size()==4);}
 ofJson preset;b.presetSave(preset);assert(preset.contains("abyssBox"));
 std::cout<<"PASS: 21 factory sounds applied on the real node: "<<lfos<<" LFOs, "<<routes<<" routes ("<<bipolar<<" bipolar), controls, drive, delays and envelopes as converted\n";
}
'''
reference=(ROOT/'tools/snapshot_morph_test/dropdown_test.py').read_text()
listed=eval(re.search(r"sources\+=\[str\(ROOT/'src'/p\)for p in (\[.*?\])\]",reference).group(1))
SC=ROOT.parent/'ofxSuperCollider';OSC=ROOT.parent/'ofxOsc'
sources=[str(native.ROOT/'src/Managers/ofxOceanodeScheduling.cpp')]
sources+=[str(ROOT/'src'/p)for p in listed+['nodes/boxSynths/abyssBox/scAbyssBox.cpp']]
sources+=[str(p)for p in sorted((SC/'src').glob('*.cpp'))]+[str(p)for p in sorted((OSC/'src').glob('*.cpp'))]
sources+=[str(p)for p in sorted((OSC/'libs/oscpack/src').rglob('*.cpp'))if 'win32'not in str(p)]
includes=[ROOT/'src',*sorted({p.parent for p in(ROOT/'src').rglob('*.h')}),SC/'src',OSC/'src',OSC/'libs/oscpack/src',*sorted({p.parent for p in(OSC/'libs/oscpack/src').rglob('*.h')})]
with tempfile.TemporaryDirectory(prefix='abyssbox-node-build-')as directory:
 wrapper=Path(directory)/'cxx'
 wrapper.write_text('#!/bin/sh\nfor arg in "$@"; do\n case "$arg" in */regression.cpp) exec clang++ -fno-access-control "$@";; esac\ndone\nexec clang++ "$@"\n')
 wrapper.chmod(0o755);os.environ['CXX']=str(wrapper)
 native.main(extra_sources=sources,extra_includes=includes,std='c++20')
