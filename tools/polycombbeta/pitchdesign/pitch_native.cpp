// The node's pitch model (src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h, the single law, and its
// migration from scPolycombBetaPitchV1.h), run natively for the tests and the bank converter: onelaw_test.py,
// mapbanks.py, nullrender / the CPU tools (the arrays the node sends).
//
//   pitch_native < records      (built by pitchlib.py with the app's clang and its flags)
//
// A record, one item a line:
//   begin <id>
//   c <sc name> <value>          an old control (missing: its default, from scPolycombBetaBoxData.h)
//   box <incoming> <userA> <userB>
//   m <key> <value>              a version-1 map parameter (scPolycombBetaPitchV1.h fields(): Law, Rules ...): the
//                                record is a sound saved with a version-1 map (missing ones: the version-1 defaults)
//   n <key> <value>              a map parameter of the single law (fields()): the record is a sound saved with it
//   nv <key> <24 values>         its Custom lists (vectorFields())
//   inc <24 notes>               Played notes: each voice's note
//   fold                         the map with its fold-aways (foldKeyStart: the resonators' random key that is never
//                                drawn, in Shift), as the node loads a sound
//   played <note>                the played note (default 60)
//   arrays                       -> "arrays <id>" then pgeo / poff / pset / pseq / ptab / played / oscdet / combdet lines
//   static <u>                   -> "notes <id> osc <n values> comb <n values>", the static draws with u for every voice
//   ulist <24 osc u> <24 comb u> -> the same, with these random indexes
//   draws <24 u osc> <24 u comb> <24 oct osc> <24 oct comb> <key osc> <key comb> <transpose> <step osc> <step comb> [<mod transpose>]
//                                (transpose: the oscillators' random transpose as it plays; mod transpose: the Transpose
//                                target's degrees, 0 when left out)
//   params                       -> "params <id>" then "<key> <value>" lines and "<key> v <24 values>" for the lists:
//                                the single law's map of the record (migrated when it is older), then
//                                "report <custom sets> <ramp sets> <offset voices> <unmatched voices>"
//   compare <u> ...              -> "compare <id> <largest |new - old|> <notes that differ in any bit> <notes>
//                                <largest at the other played notes> <notes that differ there>": the older law's notes
//                                (version-1 model) against the single law's (migrated), at rest, for each u (the random
//                                index), at the record's played note (60) and, apart, at 48 and 67
//   oldnotes <u>                 -> "notes <id> ...": the version-1 model's notes (a record with c / m lines)
//   fields                       -> one line per map parameter: key kind min max default label
//   v1fields / vfields           -> the version-1 map's parameters (key kind min max default) / the Custom lists (key min max)
//   end
// With the Transpose of a saved map (m or n records), the older Global Pitch Knob is inside: whole part to \gpitch,
// the rest to \transpose (as the node sends it).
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
    std::map<std::string, float> values, v1Values, v2Values;
    std::map<std::string, std::vector<float>> v2Vectors;
    int incoming = 0, userA = 2741, userB = 137;
    bool fold = false;
    float played = 60;
    std::array<float, NV> inc{};
    auto oldDefault = [&](const char* k) { auto it = defs.find(k); return it == defs.end() ? 0.0f : it->second; };
    const pcbPitchV1::Map initialV1 = pcbPitchV1::migrate(oldDefault);
    const Map initialMap = migrate(initialV1, oldDefault("voices"), lib);
    while(std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string what;
        in >> what;
        if(what == "begin") { in >> id; values = defs; incoming = 0; userA = 2741; userB = 137; played = 60; inc.fill(60.0f); v1Values.clear(); v2Values.clear(); v2Vectors.clear(); fold = false; continue; }
        if(what == "fold") { fold = true; continue; }
        if(what == "m") { std::string k; float v; in >> k >> v; v1Values[k] = v; continue; }
        if(what == "n") { std::string k; float v; in >> k >> v; v2Values[k] = v; continue; }
        if(what == "nv") { std::string k; in >> k; std::vector<float> v(NV); for(auto& x : v) in >> x; v2Vectors[k] = v; continue; }
        if(what == "fields") {
            for(const auto& f : fields())
                std::printf("%s %d %.9g %.9g %.9g %s\n", f.key.c_str(), f.kind, f.min, f.max, f.get(initialMap), f.label.c_str());
            std::fflush(stdout);
            continue;
        }
        if(what == "v1fields") {   // the version-1 map's parameters (what an older saved map's keys are)
            for(const auto& f : pcbPitchV1::fields()) std::printf("%s %d %.9g %.9g %.9g\n", f.key.c_str(), f.kind, f.min, f.max, f.get(initialV1));
            std::fflush(stdout);
            continue;
        }
        if(what == "vfields") {    // the Custom lists: key min max
            for(const auto& f : vectorFields()) std::printf("%s %.9g %.9g\n", f.key.c_str(), f.min, f.max);
            std::fflush(stdout);
            continue;
        }
        if(what == "c") { std::string k; float v; in >> k >> v; values[k] = v; continue; }
        if(what == "box") { in >> incoming >> userA >> userB; continue; }
        if(what == "played") { in >> played; continue; }
        if(what == "inc") { for(auto& x : inc) in >> x; continue; }
        if(what == "end" || what.empty()) continue;
        auto old = [&](const char* k) { auto it = values.find(k); return it == values.end() ? 0.0f : it->second; };
        const float voices = old("voices");
        const bool savedV1 = !v1Values.empty(), savedV2 = !v2Values.empty() || !v2Vectors.empty();
        // the version-1 map of an older record (a saved version-1 map, or the controls before the map)
        const pcbPitchV1::Map oldMap = savedV1
            ? pcbPitchV1::fromParams([&](const std::string& k, float& v) { auto it = v1Values.find(k); if(it == v1Values.end()) return false; v = it->second; return true; }, initialV1)
            : pcbPitchV1::migrate(old, incoming, userA, userB);
        MigrationReport report;
        Map m = savedV2
            ? fromParams([&](const std::string& k, float& v) { auto it = v2Values.find(k); if(it == v2Values.end()) return false; v = it->second; return true; }, initialMap,
                         [&](const std::string& k, std::vector<float>& v) { auto it = v2Vectors.find(k); if(it == v2Vectors.end()) return false; v = it->second; return true; })
            : migrate(oldMap, voices, lib, &report, std::lround(old("mono1dest")) == 5 || std::lround(old("mono2dest")) == 5);
        if(fold) foldKeyStart(m);
        if(what == "params") {
            std::printf("params %s\n", id.c_str());
            for(const auto& f : fields()) std::printf("%s %.9g\n", f.key.c_str(), f.get(m));
            for(const auto& f : vectorFields()) {
                std::printf("%s v", f.key.c_str());
                for(float x : f.of(m)) std::printf(" %.9g", x);
                std::printf("\n");
            }
            std::printf("report %d %d %d %d\n", report.customSets, report.rampSets, report.offsetVoices, report.unmatched);
            std::fflush(stdout);
            continue;
        }
        // the tuning after the law
        Tuning tu;
        tu.played = played; tu.incoming = inc;
        tu.transpose = old("transpose"); tu.gpitch = old("gpitch");
        if(savedV1 || savedV2) { tu.gpitch = std::round(tu.transpose); tu.transpose = tu.transpose - tu.gpitch; }   // (as the node sends a saved map's Transpose)
        tu.fine = old("fine"); tu.bend = old("bend");
        tu.pitch = {old("oscpitch"), old("combpitch")}; tu.octave8 = {old("oscoct8"), old("comboct8")}; tu.setFine = {old("oscfine"), old("combfine")};
        pcbPitchV1::Tuning otu;
        otu.played = tu.played; otu.incoming = tu.incoming; otu.transpose = tu.transpose; otu.gpitch = tu.gpitch; otu.fine = tu.fine; otu.bend = tu.bend;
        otu.pitch = tu.pitch; otu.octave8 = tu.octave8; otu.setFine = tu.setFine;
        const Arrays a = pitchArrays(m, voices, lib);
        if(what == "arrays") {
            std::printf("arrays %s\n", id.c_str());
            print("pgeo", a.geo.data(), GEO_SIZE);
            print("poff", a.off.data(), OFF_SIZE);
            print("pset", a.set.data(), SET_SIZE);
            print("pseq", a.seq.data(), SEQ_SIZE);
            print("ptab", a.tab.data(), TAB_SIZE);
            std::printf("played %d\n", a.played);
            std::printf("oscdet %.9g\ncombdet %.9g\n", old("oscdet"), old("combdet"));   // (Detune Wide: in \pset)
            std::fflush(stdout);
            continue;
        }
        if(what == "compare") {
            const auto oa = pcbPitchV1::pitchArrays(oldMap, voices, lib);
            float worst = 0, worstOther = 0; int differ = 0, count = 0, differOther = 0;
            float u;
            std::vector<float> us;
            while(in >> u) us.push_back(u);
            for(float note : {played, 48.0f, 67.0f})
                for(float uu : us) {
                    const bool rest = note == played;
                    Tuning t2 = tu; t2.played = note;
                    pcbPitchV1::Tuning o2 = otu; o2.played = note;
                    const auto oldN = pcbPitchV1::notes(oa, voices, lib, o2, pcbPitchV1::staticDraws(oa, uu));
                    const auto newN = notes(a, voices, lib, t2, staticDraws(a, uu));
                    for(int s = 0; s < 2; ++s)
                        for(size_t v = 0; v < oldN[s].size(); ++v) {
                            ++count;
                            const float d = std::fabs(newN[s][v] - oldN[s][v]);
                            if(rest) { worst = std::max(worst, d); if(newN[s][v] != oldN[s][v]) ++differ; }
                            else { worstOther = std::max(worstOther, d); if(newN[s][v] != oldN[s][v]) ++differOther; }
                        }
                }
            std::printf("compare %s %.9g %d %d %.9g %d\n", id.c_str(), worst, differ, count, worstOther, differOther);
            std::fflush(stdout);
            continue;
        }
        if(what == "oldnotes") {
            float uu; in >> uu;
            const auto oa = pcbPitchV1::pitchArrays(oldMap, voices, lib);
            const auto r = pcbPitchV1::notes(oa, voices, lib, otu, pcbPitchV1::staticDraws(oa, uu));
            std::printf("notes %s osc", id.c_str());
            for(float x : r[0]) std::printf(" %.9g", x);
            std::printf(" comb");
            for(float x : r[1]) std::printf(" %.9g", x);
            std::printf("\n");
            continue;
        }
        Draws d;
        if(what == "static") { float uu; in >> uu; d = staticDraws(a, uu); }
        else if(what == "ulist") { d = staticDraws(a); for(int s = 0; s < 2; ++s) for(auto& x : d.u[s]) in >> x; }
        else if(what == "draws") {
            for(int s = 0; s < 2; ++s) for(auto& x : d.u[s]) in >> x;
            for(int s = 0; s < 2; ++s) for(auto& x : d.octave[s]) in >> x;
            in >> d.key[0] >> d.key[1] >> d.transpose >> d.step[0] >> d.step[1];
            if(!(in >> d.modTranspose)) d.modTranspose = 0;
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
