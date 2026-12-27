#include "../../../src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h"
#include <iostream>
int main(){ pcbPitch::Map m; std::cout<<"{"; bool first=true;
 for(auto&f: pcbPitch::fields()){ std::cout<<(first?"":",")<<"\""<<f.key<<"\":["<<f.get(m)<<","<<f.kind<<","<<f.min<<","<<f.max<<"]"; first=false;} std::cout<<"}\n";}
