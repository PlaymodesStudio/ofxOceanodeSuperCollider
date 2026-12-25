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
//  A SynthDef that a load replaces is not given back either, at any pace:
//  free it first, then load it (serverManager::reloadDefs).
//  So: /d_free only paced, and never a load of what the server already has.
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
        "SteamPipeBox", "WavetableBox", "PolycombBetaBox",
        // shared by several Boxes (see foldersFor)
        "Modulation", "MixerPro", "PolyComb",
        // SC VST's Matrix Mode (256 small SynthDefs)
        "VSTMatrix"
    };
    return folders;
}

// The lazy folders a node needs, by its nodeName() ("SC PulsarBox": scNode
// puts "SC " before the name its class gives)
inline const std::vector<std::string>& foldersFor(const std::string& nodeName){
    static const std::vector<std::string> none;
    // What each node's code names (checked against the sources on
    // 2026-12-14, and against each Box's own requireSynthdefs() list):
    //   Modulation  scModulation.h, scPulseGate.h, or a Mod* SynthDef
    //   MixerPro    scFxRouting.h's stages, or a mixerPro* SynthDef
    //   PolyComb    PolyCombSpread, PCBlur, or PolyComb itself
    // A node that starts using one of them must get it here.
    static const std::map<std::string, std::vector<std::string>> table = {
        {"abyssBox",          {"AbyssBox", "Modulation", "MixerPro"}},
        {"AdditiveBox",       {"AdditiveBox", "Modulation", "MixerPro"}},
        {"aliasingBox",       {"Modulation", "MixerPro", "PolyComb"}},
        {"analogBox",         {"AnalogBox", "Modulation", "MixerPro", "PolyComb"}},
        {"animaBox",          {"AnimaBox", "Modulation", "MixerPro"}},
        {"DrumKitBox",        {"DrumKitBox", "Modulation", "MixerPro"}},
        {"EchoBox",           {"EchoBox", "Modulation", "MixerPro"}},
        {"fmBox",             {"FMBox", "Modulation", "MixerPro", "PolyComb"}},
        {"GrainBox",          {"GrainBox", "Modulation", "MixerPro", "PolyComb"}},
        {"GrainFxBox",        {"GrainBox", "Modulation", "MixerPro", "PolyComb"}},
        {"physicalBox",       {"PhysicalBox", "Modulation", "MixerPro"}},
        {"polycombBox",       {"Modulation", "MixerPro", "PolyComb"}},
        // its own builds one Channels count at a time (Defaults/PolycombBetaBox: shared, voice, out),
        // and of PolyComb one build (PCEchoR, Echo Model 1): both in scPolycombBetaBox::requiredSynthdefFiles
        {"polycombBetaBox",   {"Modulation", "MixerPro"}},
        // its own builds one Outputs count at a time: scPulsarBox::requiredSynthdefFiles
        {"PulsarBox",         {"Modulation"}},
        {"SampleBox",         {"SampleBox", "Modulation"}},
        {"SlicerBox",         {"MixerPro"}},
        {"steampipeBox",      {"SteamPipeBox", "Modulation", "MixerPro"}},
        {"WavetableBox",      {"WavetableBox", "Modulation", "MixerPro", "PolyComb"}},
        {"SpectralFilterBox", {"SpectralFilterBox"}},
        {"EuclideanBox",      {"EuclideanBox"}},
        {"SuperFM",           {"FM7"}},
        {"SuperFMDrone",      {"FM7"}},
        {"Mixer Pro",         {"MixerPro"}},
        {"VST",               {"VSTMatrix"}}
    };
    const auto found = table.find(nodeName.rfind("SC ", 0) == 0 ? nodeName.substr(3) : nodeName);
    return found == table.end() ? none : found->second;
}

}
