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
//  What a newly loaded preset does not use is unloaded
//  (serverManager::sweepUnusedSynthdefs). scsynth frees a SynthDef through a
//  queue of 512 (DeleteGraphDefsFifo, SC_HiddenWorld.h) that its audio thread
//  empties once per hardware buffer; one that does not fit is never freed.
//  Measured the same day: 1042 /d_free at once left 598 MB at 583 MB, and
//  loading folders it already has (each SynthDef replaced is one more for
//  that queue) grew it 587 -> 988 -> 1293 MB. At 16 names every 30 ms the
//  3403 Box SynthDefs loaded and unloaded four times stayed at 537..566 MB.
//  So: /d_free only through serverManager::sendSynthdefFrees, and never a
//  /d_loadDir for a big folder the server already has.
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
