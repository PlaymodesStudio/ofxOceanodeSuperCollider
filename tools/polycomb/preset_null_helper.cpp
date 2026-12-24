// preset_null_test.py's helper: the node's own arithmetic for what it works out in C++ before it sends anything.
// stdin: [{"controls": {...}, "voices": n, "pitch": root}, ...]
// stdout: per job {"controls": migrated and snapped as on recall, "osc": [n], "res": [n], "scramble": [n]}
//   controls  pcmigration::controls (scPolyCombMigration.h), then pccontrol::normalize's snapping (scPolyCombControlSteps.h)
//   osc       scPolyComb::oscillatorPitches(): the Osc map (Pitch External off) or the played pitch on every voice
//   res       scPolyComb::resonatorPitches(): the Comb map (Comb Map On), else osc + the Comb map's Transpose / Fine Tune
//   scramble  scPolyComb::updateScramble(): the voice order of Scramble (the same generator and seed)
#include "nodes/boxSynths/polyComb/scPolyCombMigration.h"
#include "nodes/boxSynths/polyComb/scPolyCombControlSteps.h"
#include <iostream>
#include <numeric>
#include <random>

using Json = pcmigration::Json;

static void snap(Json& c) {
    // the ranges of the controls pccontrol::step() names (scPolyComb::setup)
    struct Range { const char* key; float lo, hi; };
    static const Range ranges[] = {
        {"Transpose", -48, 48}, {"Comb_Transpose", -48, 48}, {"Ring_Transpose", -48, 48}, {"Sub_Transpose", -96, 96},
        {"Osc_Map_Transpose", -72, 72}, {"Comb_Map_Transpose", -72, 72},
        {"Osc_Map_Num_Waves", 0, 16}, {"Comb_Map_Num_Waves", 0, 16}, {"Osc_Map_Octave_Jump", 0, 4}, {"Comb_Map_Octave_Jump", 0, 4},
        {"Osc_Map_Interval", -24, 24}, {"Comb_Map_Interval", -24, 24}, {"Osc_Map_First", 0, 32}, {"Comb_Map_First", 0, 32},
        {"Osc_Map_Degree_Offset", -256, 256}, {"Comb_Map_Degree_Offset", -256, 256},
        {"Osc_Map_Index_Quantize", 0, 16}, {"Comb_Map_Index_Quantize", 0, 16}};
    for(const auto& r : ranges){
        if(!c.contains(r.key)) continue;
        const float q = pccontrol::step(r.key);
        if(q <= 0) continue;
        auto& v = c[r.key];
        if(v.is_array()){ for(auto& x : v) if(x.is_number()) x = pccontrol::snap(x.get<float>(), q, r.lo, r.hi); }
        else if(v.is_number()) v = pccontrol::snap(v.get<float>(), q, r.lo, r.hi);
    }
}

static bool flag(const Json& c, const char* k, bool fallback) {
    if(!c.contains(k)) return fallback;
    return c[k].is_boolean() ? c[k].get<bool>() : pcmigration::scalar(c, k, fallback ? 1.f : 0.f) > .5f;
}

int main(){
    Json input; std::cin >> input;
    Json out = Json::array();
    for(auto& job : input){
        Json c = pcmigration::controls(job.at("controls"));
        snap(c);
        const int n = std::max(1, job.value("voices", 16));
        const float root = job.value("pitch", 60.0f);
        std::vector<int> order(n);
        std::iota(order.begin(), order.end(), 0);
        const bool scramble = flag(c, "Scramble", false);
        if(scramble && n > 1){ std::mt19937 rng(0x504f4c59 + n * 31); std::shuffle(order.begin(), order.end(), rng); }
        const bool internal = !flag(c, "Pitch_External", true);
        const bool inScale = (int)pcmigration::scalar(c, "Pitch_Shift", 0) == 1;
        auto mapPitches = [&](const std::string& p){
            auto m = pcmigration::map(c, p);
            m.morphGeometry = true;
            m.root = std::round(m.root);
            const std::vector<int> used = scramble ? order : std::vector<int>{};
            if(flag(c, (p + "Follow_Input").c_str(), false)){
                // one held note, the played pitch (scPolyComb::updateFollowNotes with every gate open)
                const std::vector<float> held{std::round(root)};
                pcmap::follow(m, held);
                if(m.mode != pcmap::ModeHarmonic) return pcmap::playedPitches(m, n, pcmap::followRoot(m, held), false, used);
            }
            return pcmap::playedPitches(m, n, root, inScale, used);
        };
        std::vector<float> osc = internal ? mapPitches("Osc_Map_") : std::vector<float>(n, root);
        std::vector<float> res;
        if(internal && flag(c, "Comb_Map_On", false)) res = mapPitches("Comb_Map_");
        else{
            res = osc;
            const float shift = pcmigration::scalar(c, "Comb_Map_Transpose") + pcmigration::scalar(c, "Comb_Map_Fine_Tune");
            for(auto& x : res) x = std::clamp(x + shift, 0.f, 135.f);
        }
        out.push_back({{"controls", c}, {"osc", osc}, {"res", res}, {"scramble", order}});
    }
    std::cout << out.dump();
}
