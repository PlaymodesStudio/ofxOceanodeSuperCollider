// The node's pitch model (src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h), run natively for the tests:
// notes_test.py (proofs 1a / 1b), probe.py (1c), the null tests (the arrays the node sends).
//
//   pitch_native < records      (built by pitchlib.py with the app's clang and its flags)
//
// A record, one item a line:
//   begin <id>
//   c <sc name> <value>          an old control (missing: its default, from scPolycombBetaBoxData.h)
//   box <incoming> <userA> <userB>
//   inc <24 notes>               Played notes: each voice's note
//   played <note>                the played note (default 60)
//   arrays                       -> "arrays <id>" then pgeo / pset / pseq / ptab / played / oscdet / combdet lines
//   static <u>                   -> "notes <id> osc <n values> comb <n values>", the static draws with u for every voice
//   ulist <24 osc u> <24 comb u> -> the same, with these random indexes
//   draws <24 u osc> <24 u comb> <24 oct osc> <24 oct comb> <key osc> <key comb> <transpose> <step osc> <step comb>
//   m <key> <value>              a map parameter (scPolycombBetaPitch.h fields()): the record is a sound saved with the
//                                pitch map (missing map parameters: the migrated defaults); its Transpose holds the
//                                older Global Pitch Knob: whole part to \gpitch, the rest to \transpose (as the node).
//                                A global-bank table: m Osc_Map_Scale 63 + m Osc_Map_Bank <bits> (BANK_TABLE, bankBits)
//   params                       -> "params <id>" then "<key> <value>" lines: migrate() of the old controls as parameters
//   fields                       -> one line per map parameter: key kind min max default label
//   end
#include "scPolycombBetaBoxData.h"
#include "scPolycombBetaPitch.h"
#include <iostream>
#include <map>
#include <sstream>

using namespace pcbPitch;

// the old controls' defaults: "sc" and "def" of every object in polycombBetaBoxData::controls
static std::map<std::string, float> defaults() {
    std::map<std::string, float> d;
    std::string text = std::string(polycombBetaBoxData::controls) + polycombBetaBoxData::legacyPitch;   // (the older pitch controls too)
    size_t at = 0;
    while((at = text.find("\"sc\":\"", at)) != std::string::npos) {
        at += 6;
        const size_t end = text.find('"', at);
        const std::string sc = text.substr(at, end - at);
        const size_t def = text.find("\"def\":", end);
        d[sc] = std::strtof(text.c_str() + def + 6, nullptr);
        at = end;
    }
    return d;
}

static void print(const char* name, const float* v, int n) {
    std::printf("%s", name);
    for(int i = 0; i < n; ++i) std::printf(" %.9g", v[i]);
    std::printf("\n");
}

int main() {
    const Library lib = makeLibrary(polycombBetaBoxData::scales);
    const auto defs = defaults();
    std::string line, id;
    std::map<std::string, float> values;
    int incoming = 0, userA = 2741, userB = 137;
    Tuning tu;
    std::map<std::string, float> mapValues;
    auto oldDefault = [&](const char* k) { auto it = defs.find(k); return it == defs.end() ? 0.0f : it->second; };
    const Map initialMap = migrate(oldDefault);
    while(std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string what;
        in >> what;
        if(what == "begin") { in >> id; values = defs; incoming = 0; userA = 2741; userB = 137; tu = Tuning(); mapValues.clear(); continue; }
        if(what == "m") { std::string k; float v; in >> k >> v; mapValues[k] = v; continue; }
        if(what == "fields") {
            for(const auto& f : fields())
                std::printf("%s %d %.9g %.9g %.9g %s\n", f.key.c_str(), f.kind, f.min, f.max, f.get(initialMap), f.label.c_str());
            std::fflush(stdout);
            continue;
        }
        if(what == "c") { std::string k; float v; in >> k >> v; values[k] = v; continue; }
        if(what == "box") { in >> incoming >> userA >> userB; continue; }
        if(what == "played") { in >> tu.played; continue; }
        if(what == "inc") { for(auto& x : tu.incoming) in >> x; continue; }
        if(what == "end" || what.empty()) continue;
        auto old = [&](const char* k) { auto it = values.find(k); return it == values.end() ? 0.0f : it->second; };
        const bool saved = !mapValues.empty();
        const Map m = saved ? fromParams([&](const std::string& k, float& v) { auto it = mapValues.find(k); if(it == mapValues.end()) return false; v = it->second; return true; }, initialMap)
                            : migrate(old, incoming, userA, userB);
        if(what == "params") {
            std::printf("params %s\n", id.c_str());
            for(const auto& f : fields()) std::printf("%s %.9g\n", f.key.c_str(), f.get(m));
            std::fflush(stdout);
            continue;
        }
        const float voices = old("voices");
        const Arrays a = pitchArrays(m, voices, lib);
        tu.transpose = old("transpose"); tu.gpitch = old("gpitch");
        if(saved) { tu.gpitch = std::round(tu.transpose); tu.transpose = tu.transpose - tu.gpitch; }   // (as the node sends a saved map's Transpose)
        tu.fine = old("fine"); tu.bend = old("bend");
        tu.pitch = {old("oscpitch"), old("combpitch")}; tu.octave8 = {old("oscoct8"), old("comboct8")}; tu.setFine = {old("oscfine"), old("combfine")};
        if(what == "arrays") {
            std::printf("arrays %s\n", id.c_str());
            print("pgeo", a.geo.data(), GEO_SIZE);
            print("pset", a.set.data(), SET_SIZE);
            print("pseq", a.seq.data(), SEQ_SIZE);
            print("ptab", a.tab.data(), TAB_SIZE);
            std::printf("played %d\n", a.played);
            const float oscdet = old("oscdet"), combdet = old("combdet");   // (Detune Wide: in \pset)
            std::printf("oscdet %.9g\ncombdet %.9g\n", oscdet, combdet);
            std::fflush(stdout);
            continue;
        }
        Draws d;
        if(what == "static") { float u; in >> u; d = staticDraws(a, u); }
        else if(what == "ulist") { d = staticDraws(a); for(int s = 0; s < 2; ++s) for(auto& x : d.u[s]) in >> x; }
        else if(what == "draws") {
            for(int s = 0; s < 2; ++s) for(auto& x : d.u[s]) in >> x;
            for(int s = 0; s < 2; ++s) for(auto& x : d.octave[s]) in >> x;
            in >> d.key[0] >> d.key[1] >> d.transpose >> d.step[0] >> d.step[1];
        } else continue;
        const auto r = notes(a, voices, lib, tu, d);
        std::printf("notes %s osc", id.c_str());
        for(float x : r[0]) std::printf(" %.9g", x);
        std::printf(" comb");
        for(float x : r[1]) std::printf(" %.9g", x);
        std::printf("\n");
    }
    return 0;
}
