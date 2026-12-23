// scSynthdefOutputs::width over a folder of compiled SynthDefs: prints
// "<width>\t<file>" per file for the control "out" (-1 = cannot tell), so a
// script can compare it with what the SynthDef really plays.
//
// clang++ -std=c++17 -g -fsanitize=address,undefined -Isrc tools/tests/synthdef_outputs_test.cpp -o /tmp/t && /tmp/t <Synthdefs folder>
#include "synthdefs/scSynthdefOutputs.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
int main(int argc, char** argv){
    assert(scSynthdefOutputs::width("/nonexistent.scsyndef", "out") == -1);
    assert(scSynthdefOutputs::width("", "out") == -1);
    if(argc < 2) return 0;
    for(auto& entry : std::filesystem::recursive_directory_iterator(argv[1])){
        if(entry.path().extension() != ".scsyndef") continue;
        std::printf("%d\t%s\n", scSynthdefOutputs::width(entry.path().string(), argc > 2 ? argv[2] : "out"), entry.path().string().c_str());
    }
}
