// The plugin catalogue of SC VST's picker (scVSTPluginCatalog.h).
//
//   clang++ -std=c++17 -I src tools/tests/vst_plugin_catalog_test.cpp -o /tmp/vst_catalog_test
//   /tmp/vst_catalog_test            the built-in cache
//   /tmp/vst_catalog_test --real     also lists this machine's own plugins
//
#include "nodes/effects/scVSTPluginCatalog.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace scVSTCatalog;
namespace fs = std::filesystem;

static const char* fixture = R"([version]
0.6.1
[ignore]
n=1
/P/VST/Broken.vst
[plugins]
n=7
[plugin]
path=/P/VST/Synthy.vst
id=1
name=Synthy
vendor=Acme GmbH
category=Synth
flags=117
[inputs]
n=1
0,0,
[outputs]
n=1
2,0,
[parameters]
n=3
Cutoff,,0,1
[plugin],,1,1
[keys],,2,1
[programs]
n=2
Init
[plugin]
[keys]
n=2
Synthy
/P/VST/Synthy.vst
[plugin]
path=/P/VST3/Synthy.vst3
id=2
name=Synthy
vendor=Acme
category=Instrument|Synth
flags=37
[inputs]
n=0
[outputs]
n=1
2,0,Main
[parameters]
n=0
[programs]
n=0
[keys]
n=2
Synthy.vst3
/P/VST3/Synthy.vst3
[plugin]
path=/P/VST/Synthy FX.vst
id=3
name=Synthy
vendor=Acme GmbH
category=Effect
flags=115
[inputs]
n=1
2,0,
[outputs]
n=1
2,0,
[parameters]
n=0
[programs]
n=0
[keys]
n=2
Synthy
/P/VST/Synthy FX.vst
[plugin]
path=/P/VST3/Duo.vst3
id=4
name=Duo FX
vendor=Two
category=Fx
flags=35
[inputs]
n=1
2,0,
[outputs]
n=1
2,0,
[parameters]
n=0
[programs]
n=0
[keys]
n=1
Duo FX.vst3
[plugin]
path=/P/VST3/Duo.vst3
id=5
name=Duo
vendor=Two
category=Instrument|Synth
flags=37
[inputs]
n=0
[outputs]
n=1
2,0,
[parameters]
n=0
[programs]
n=0
[keys]
n=1
Duo.vst3
[plugin]
path=/P/VST/Sub/Room Encoder.vst
id=6
name=RoomEncoder
vendor=IEM
category=SurroundFx
flags=5
[inputs]
n=1
64,0,
[outputs]
n=1
64,0,
[parameters]
n=0
[programs]
n=0
[keys]
n=2
RoomEncoder
/P/VST/Sub/Room Encoder.vst
[plugin]
path=/P/VST3/Gone.vst3
id=7
name=Gone
vendor=Nobody
category=Fx|Reverb
flags=5
[inputs]
n=0
[outputs]
n=0
[parameters]
n=0
[programs]
n=0
[keys]
n=2
Gone.vst3
/P/VST3/Gone.vst3
)";

static const Row* named(const std::vector<Row>& rows, const std::string& name) {
    for(const auto& r : rows) if(r.name == name) return &r;
    return nullptr;
}

int main(int argc, char** argv) {
    std::istringstream in(fixture);
    const Cache cache = parseCache(in);
    assert(cache.plugins.size() == 7);
    assert(cache.ignored.count("/P/VST/Broken.vst"));
    // Parameter and program names that look like headers do not derail it
    assert(cache.plugins[0].name == "Synthy" && cache.plugins[0].numParameters == 3);
    assert(cache.plugins[0].flags == 0x117 && cache.plugins[0].outChannels == 2);
    assert(cache.plugins[0].keys.size() == 2);

    const std::vector<std::string> disk = {
        "/P/VST/Synthy.vst", "/P/VST3/Synthy.vst3/", "/P/VST/Synthy FX.vst", "/P/VST3/Duo.vst3",
        "/P/VST/Sub/Room Encoder.vst", "/P/VST/Broken.vst", "/P/VST3/New One.vst3", "/P/VST/Duo.vst", ""
    };
    const auto rows = buildRows(disk, cache);

    // VST2 + VST3 of one plugin: one row, VST3 preferred, the node's spelling kept
    const Row* synthy = named(rows, "Synthy");
    assert(synthy && synthy->kind == Kind::Instrument && synthy->variants.size() == 2);
    assert(synthy->preferred()->path == "/P/VST3/Synthy.vst3/" && synthy->preferred()->key.empty());
    assert(synthy->preferred("VST2")->path == "/P/VST/Synthy.vst");
    assert(synthy->vendor == "Acme");
    assert(synthy->tags == std::vector<std::string>{"Synth"});

    // The effect of the same name is its own row
    const Row* fx = named(rows, "Synthy FX");
    assert(fx && fx->kind == Kind::Effect && fx->variants.size() == 1 && fx->id == "synthy fx");

    // One file, two plugins: a row each, loaded by key; the unscanned VST2 joins
    const Row* duo = named(rows, "Duo");
    const Row* duoFx = named(rows, "Duo FX");
    assert(duo && duoFx && duo->kind == Kind::Instrument && duoFx->kind == Kind::Effect);
    assert(duo->variant(true)->key == "Duo.vst3" && duoFx->variant(true)->key == "Duo FX.vst3");
    assert(duo->variants.size() == 2 && !duo->variant(false)->scanned);
    assert(duo->preferred()->vst3);

    const Row* room = named(rows, "RoomEncoder");
    assert(room && room->kind == Kind::Spatial && room->tags == std::vector<std::string>{"Spatial"});

    assert(named(rows, "Broken") && named(rows, "Broken")->kind == Kind::Failed);
    assert(named(rows, "New One") && named(rows, "New One")->kind == Kind::Unscanned);
    assert(makerFolder("/P/VST/Kilohearts/kHs Delay.vst") == "Kilohearts" && makerFolder("/P/VST3/New One.vst3").empty());
    assert(tagsFor("", "Fame Studio Reverb v6", Kind::Unscanned) == std::vector<std::string>{"Reverb"});
    assert(!named(rows, "Gone"));   // not on disk
    assert(rows.size() == 7);

    // Current plugin → row: by key, and a path alone (older patches)
    const Variant* v = nullptr;
    assert(findRow(rows, "/P/VST3/Duo.vst3", "Duo FX.vst3", &v) == duoFx && v->key == "Duo FX.vst3");
    assert(findRow(rows, "/P/VST3/Duo.vst3", "", &v) != nullptr);
    assert(findRow(rows, "/P/VST3/Synthy.vst3", "") == synthy);
    assert(!findRow(rows, "/nowhere.vst", ""));

    // Tags guessed from names where the category says nothing
    assert(tagsFor("Effect", "kHs Transient Shaper", Kind::Effect) == std::vector<std::string>{"Dynamics"});
    assert(tagsFor("Effect", "kHs 3-Band EQ", Kind::Effect) == std::vector<std::string>{"EQ"});
    assert(tagsFor("Fx", "ValhallaSupermassive", Kind::Effect).empty());
    assert(tagsFor("Fx|Reverb", "ValhallaShimmer", Kind::Effect) == std::vector<std::string>{"Reverb"});
    assert(tagsFor("Effect", "kHs Reverser", Kind::Effect).empty());
    assert(tagsFor("Instrument", "SWAM Violin 3", Kind::Instrument).empty());

    // Search
    assert(matchScore(*synthy, {}, "syn") > matchScore(*fx, {}, "fx syn") - 1000);
    assert(matchScore(*synthy, {}, "acme syn") > 0);
    assert(matchScore(*synthy, {}, "reverb") == -1);
    assert(matchScore(*room, {"Favourite Verb"}, "verb") > 0);
    assert(matchScore(*duo, {}, "duo") > matchScore(*duoFx, {}, "duo"));

    if(argc > 1 && std::string(argv[1]) == "--real") {
        const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
        std::ifstream real(home + "/Library/Application Support/vstplugin/sc/cache_aarch64.ini");
        if(!real) { std::cout << "no scan cache on this machine\n"; return 0; }
        const Cache rc = parseCache(real);
        std::vector<std::string> found;
        for(const std::string& root : std::vector<std::string>{"/Library/Audio/Plug-Ins/VST", "/Library/Audio/Plug-Ins/VST3",
                                      home + "/Library/Audio/Plug-Ins/VST", home + "/Library/Audio/Plug-Ins/VST3"}) {
            if(!fs::exists(root)) continue;
            std::error_code ec;   // a folder it may not read is skipped
            for(auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
                !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                const std::string ext = it->path().extension().string();
                if(ext == ".vst" || ext == ".vst3") { found.push_back(it->path().string()); it.disable_recursion_pending(); }
            }
        }
        const auto rr = buildRows(found, rc);
        std::map<std::string, int> perKind;
        for(const auto& r : rr) {
            ++perKind[kindName(r.kind)];
            std::string tags, builds;
            for(const auto& t : r.tags) tags += (tags.empty() ? "" : ",") + t;
            for(const auto& b : r.variants) builds += std::string(b.vst3 ? "3" : "2") + (b.key.empty() ? "" : "k") + (b.scanned ? "" : b.failed ? "!" : "?");
            std::cout << kindName(r.kind) << "\t" << r.name << "\t" << r.vendor << "\t[" << tags << "]\t" << builds << "\n";
        }
        std::cout << "cache " << rc.plugins.size() << " plugins, disk " << found.size() << " files, rows " << rr.size() << "\n";
        for(const auto& k : perKind) std::cout << "  " << k.first << ": " << k.second << "\n";
    }
    std::cout << "vst_plugin_catalog_test: ok\n";
    return 0;
}
