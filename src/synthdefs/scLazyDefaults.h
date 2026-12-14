#pragma once
//
//  scLazyDefaults.h
//  ofxOceanodeSuperCollider
//
//  "Load Only Used SynthDefs" (scPreferences::loadUsedOnly, with Load
//  Synthdefs On Preset): which folders of Synthdefs/Defaults are not loaded
//  when the server boots, and which nodes need them.
//
//  A folder may be in lazy() only if every node that creates synths from it
//  is in foldersFor(): serverManager::recomputeGraph() loads a node's folders
//  before it builds the graph the node is in, and waits for them. Everything
//  else in Defaults (Core, Analysis, VoiceOut, the sequencers...) is loaded at
//  boot as before, so a folder missing from lazy() only costs memory.
//  A SynthDef the server still does not find (a node missing from this
//  table) is loaded then, and the graph built again once it has been read
//  (serverManager::synthdefNotFound): the node plays a moment late instead of
//  staying silent.
//
//  Nothing is ever unloaded: scsynth does not give the memory back. Measured
//  the same day: /d_free of 1042 SynthDefs left its 598 MB at 583 MB, and
//  loading folders it already has adds their whole size again each time
//  (587 -> 988 -> 1293 MB). Only a server restart frees it, so never send a
//  /d_load or /d_loadDir for what is already there.
//
//  Measured on scsynth alone, 2026-12-14: all of Defaults (170 MB of files)
//  takes 523 MB and 3.5 s; without these folders 85 MB and 0.3 s.
//

#include <map>
#include <set>
#include <string>
#include <vector>

namespace scLazyDefaults {

// Folder names under Synthdefs/Defaults
inline const std::set<std::string>& lazy(){
    static const std::set<std::string> folders = {
        "AbyssBox", "AdditiveBox", "AnalogBox", "AnimaBox", "DrumKitBox", "EchoBox", "EuclideanBox",
        "FM7", "FMBox", "GrainBox", "PhysicalBox", "PulsarBox", "SampleBox", "SpectralFilterBox",
        "SteamPipeBox", "WavetableBox",
        // shared by the Boxes: scModulation, the standard effects (scFxRouting,
        // mixerProRvb...) and PolyComb's parts (PolyCombSpread, PCBlur)
        "Modulation", "MixerPro", "PolyComb"
    };
    return folders;
}

// The lazy folders a node needs, by its nodeName() ("SC PulsarBox": scNode
// puts "SC " before the name its class gives)
inline const std::vector<std::string>& foldersFor(const std::string& nodeName){
    static const std::vector<std::string> none;
    static const std::map<std::string, std::vector<std::string>> table = []{
        const std::vector<std::string> shared = {"Modulation", "MixerPro", "PolyComb"};
        std::map<std::string, std::vector<std::string>> t;
        // Boxes with scModulation and/or the standard effects: all three
        // shared folders (an unused one costs memory, a missing one sound)
        const std::map<std::string, std::string> boxes = {
            {"abyssBox", "AbyssBox"}, {"AdditiveBox", "AdditiveBox"}, {"aliasingBox", ""},
            {"analogBox", "AnalogBox"}, {"animaBox", "AnimaBox"}, {"DrumKitBox", "DrumKitBox"},
            {"EchoBox", "EchoBox"}, {"fmBox", "FMBox"}, {"GrainBox", "GrainBox"}, {"GrainFxBox", "GrainBox"},
            {"physicalBox", "PhysicalBox"}, {"polycombBox", ""}, {"PulsarBox", "PulsarBox"},
            {"SampleBox", "SampleBox"}, {"SlicerBox", ""}, {"steampipeBox", "SteamPipeBox"},
            {"synthPercBox", ""}, {"WavetableBox", "WavetableBox"}
        };
        for(const auto& [name, own] : boxes){
            t[name] = shared;
            if(!own.empty()) t[name].push_back(own);
        }
        // Nodes with a folder of their own only
        t["SpectralFilterBox"] = {"SpectralFilterBox"};
        t["EuclideanBox"] = {"EuclideanBox"};
        t["SuperFM"] = {"FM7"};
        t["SuperFMDrone"] = {"FM7"};
        t["Mixer Pro"] = {"MixerPro"};
        return t;
    }();
    const auto found = table.find(nodeName.rfind("SC ", 0) == 0 ? nodeName.substr(3) : nodeName);
    return found == table.end() ? none : found->second;
}

}
