import re
src=open('/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxSantiNodes/src/formula.h').read().split('\n')
def find(pat,start=0):
    for i in range(start,len(src)):
        if pat in src[i]: return i
    raise SystemExit(pat)
a=find('static inline bool isConstantVector')
b=find('void onFormulaParamChanged',a); c=find('static PortKind parsePortIdentifier',b)
d=find('void addInputPort',c); e=find('// ===== Compiler pipeline =====',d)
f=find('// ===== Statement helpers =====',e)
end=find('return std::move(st.back());',f)+2
body=src[a:b]+src[c:d]+src[e:f]+src[f:end]
txt='\n'.join(body)
txt=txt.replace('std::string src = formulaString.get();','std::string src = src_;').replace('syncPorts(layout);','layout_ = layout;')
hdr=r'''
#include <string>
#include <vector>
#include <map>
#include <set>
#include <stack>
#include <cmath>
#include <functional>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <numeric>
#include <limits>
#include <optional>
#include <cfloat>
#include <stdexcept>
#include <cstring>
template<class T> std::string ofToString(const T& v){ std::ostringstream o; o<<v; return o.str(); }
struct NullLog { template<class T> NullLog& operator<<(const T& v){ std::cerr<<v; return *this; } ~NullLog(){ std::cerr<<"\n"; } };
inline NullLog ofLogError(const char*){ return NullLog(); }
struct FormulaEval {
  std::string src_;
'''
tail=r'''
  PortLayout layout_;
  std::map<int,std::vector<float>> in;
  std::map<int,std::vector<float>> out;
  void calc(){
    Env env; size_t N=1; for(auto&kv:in) N=std::max(N,kv.second.size());
    for(auto&kv:in){ auto&vec=kv.second; Value value = vec.size()<=1 ? (vec.empty()?Value::scalar(0.0f):Value::scalar(vec[0])) : Value::vector(vec);
      env["$"+ofToString(kv.first)]=value; env["$i"+ofToString(kv.first)]=value; }
    for(int o: layout_.outputs) env["$o"+ofToString(o)]=Value::scalar(0.0f);
    env["pi"]=Value::scalar(float(M_PI)); env["PI"]=env["pi"]; env["e"]=Value::scalar(float(M_E)); env["E"]=env["e"]; env["N"]=Value::scalar(float(N));
    for(const auto& stmt: program){ Value r=evalRPN(stmt.code, env); env[stmt.target]=std::move(r); }
    for(int o: layout_.outputs){ auto it=env.find("$o"+ofToString(o)); out[o]= it==env.end()? std::vector<float>{0.f} : (it->second.isVec ? (it->second.v.empty()?std::vector<float>{0.f}:it->second.v) : std::vector<float>{it->second.f}); }
  }
};
// usage: fe <formula file>   stdin: lines "i<num> v1 v2 ..." ; prints labels and outputs as JSON
#include <fstream>
int main(int argc,char**argv){
  FormulaEval F; std::ifstream f(argv[1]); std::stringstream ss; ss<<f.rdbuf(); F.src_=ss.str();
  F.rebuildEvaluator(); if(!F.formulaValid){ std::cout<<"{\"error\":\""<<F.lastError<<"\"}\n"; return 1; }
  std::string line; while(std::getline(std::cin,line)){ std::istringstream ls(line); std::string k; ls>>k; if(k.empty()) continue; int n=std::stoi(k.substr(1)); std::vector<float> v; float x; while(ls>>x) v.push_back(x); F.in[n]=v; }
  for(int i: F.layout_.inputs) if(!F.in.count(i)) F.in[i]={0.f};
  F.calc();
  std::cout.precision(9);
  std::cout<<"{\"inputs\":{"; bool first=true; for(int i: F.layout_.inputs){ std::cout<<(first?"":",")<<"\""<<i<<"\":\""<<(F.layout_.inputLabels.count(i)?F.layout_.inputLabels[i]:"")<<"\""; first=false; } std::cout<<"},\"outputs\":{";
  first=true; for(auto&kv:F.out){ std::cout<<(first?"":",")<<"\""<<kv.first<<"\":{\"label\":\""<<(F.layout_.outputLabels.count(kv.first)?F.layout_.outputLabels[kv.first]:"")<<"\",\"v\":["; for(size_t j=0;j<kv.second.size();++j) std::cout<<(j?",":"")<<kv.second[j]; std::cout<<"]}"; first=false; }
  std::cout<<"}}\n"; return 0;
}
'''
open('fe.cpp','w').write(hdr+txt+tail)
