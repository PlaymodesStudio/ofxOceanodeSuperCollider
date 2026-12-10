//
//  scVSTPluginCatalog.h
//  ofxOceanodeSuperCollider
//
//  What the plugin picker of SC VST lists: the plugin files found on disk,
//  joined with what VSTPlugin learnt when it probed them (its scan cache,
//  cache_<arch>.ini: real name, vendor, category, instrument or effect).
//
//  One row per plugin, not per file: the VST2 and VST3 builds of a plugin
//  share a row, and a file that holds several plugins (an instrument and its
//  FX version) gives one row each, told apart by VSTPlugin's key.
//
//  Standard library only, so tools/tests can run it without the app.
//  Header-only, so the projects need no new file.
//

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <istream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace scVSTCatalog {

// ── Text helpers ────────────────────────────────────────────────────────────

inline std::string lower(std::string s) {
    for(auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while(a < b && std::isspace((unsigned char)s[a])) ++a;
    while(b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

// A plugin path as both lists spell it: no trailing separator
inline std::string normalPath(std::string p) {
    while(p.size() > 1 && (p.back() == '/' || p.back() == '\\')) p.pop_back();
    return p;
}

inline std::string fileName(const std::string& path) {
    const std::string p = normalPath(path);
    const size_t slash = p.find_last_of("/\\");
    return slash == std::string::npos ? p : p.substr(slash + 1);
}

inline std::string baseName(const std::string& path) {
    const std::string f = fileName(path);
    const size_t dot = f.rfind('.');
    return dot == std::string::npos || dot == 0 ? f : f.substr(0, dot);
}

inline std::string extension(const std::string& path) {
    const std::string f = fileName(path);
    const size_t dot = f.rfind('.');
    return dot == std::string::npos ? "" : lower(f.substr(dot + 1));
}

inline bool isVst3Path(const std::string& path) { return extension(path) == "vst3"; }

// ── The scan cache ──────────────────────────────────────────────────────────

// VSTPlugin's flags bitset (written in hex)
enum : unsigned {
    FlagEditor     = 0x001,
    FlagInstrument = 0x002,
    FlagMidiIn     = 0x010,
    FlagBridged    = 0x100
};

struct CachedPlugin {
    std::string path, name, vendor, category;
    unsigned flags = 0;
    int inChannels = 0, outChannels = 0;   // of the main busses
    int numParameters = 0;
    std::vector<std::string> keys;
};

struct Cache {
    std::vector<CachedPlugin> plugins;
    std::set<std::string> ignored;   // normalised paths whose probe failed
};

// The cache file. Sections are skipped by their n= counts, since a parameter
// or program name may itself look like a section header.
inline Cache parseCache(std::istream& in) {
    Cache cache;
    std::vector<std::string> lines;
    for(std::string line; std::getline(in, line);) {
        if(!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    size_t i = 0;
    // The n= line of a section, then that many lines; false when it is absent
    auto block = [&](std::vector<std::string>& out) {
        out.clear();
        if(i >= lines.size() || lines[i].compare(0, 2, "n=") != 0) return false;
        const long n = std::strtol(lines[i].c_str() + 2, nullptr, 10);
        ++i;
        for(long k = 0; k < n && i < lines.size(); ++k) out.push_back(lines[i++]);
        return true;
    };
    auto firstChannels = [](const std::vector<std::string>& busses) {
        return busses.empty() ? 0 : (int)std::strtol(busses[0].c_str(), nullptr, 10);
    };
    std::vector<std::string> body;
    CachedPlugin* current = nullptr;
    while(i < lines.size()) {
        const std::string line = lines[i++];
        if(line == "[version]") { if(i < lines.size()) ++i; current = nullptr; }
        else if(line == "[ignore]") {
            block(body);
            for(const auto& p : body) cache.ignored.insert(normalPath(p));
            current = nullptr;
        }
        else if(line == "[plugins]") { if(i < lines.size() && lines[i].compare(0, 2, "n=") == 0) ++i; current = nullptr; }
        else if(line == "[plugin]") { cache.plugins.emplace_back(); current = &cache.plugins.back(); }
        else if(!current) continue;
        else if(line == "[inputs]")     { block(body); current->inChannels = firstChannels(body); }
        else if(line == "[outputs]")    { block(body); current->outChannels = firstChannels(body); }
        else if(line == "[parameters]") { block(body); current->numParameters = (int)body.size(); }
        else if(line == "[programs]")   { block(body); }
        else if(line == "[keys]")       { block(body); current->keys = body; }
        else {
            const size_t eq = line.find('=');
            if(eq == std::string::npos) continue;
            const std::string field = line.substr(0, eq), value = line.substr(eq + 1);
            if(field == "path") current->path = value;
            else if(field == "name") current->name = value;
            else if(field == "vendor") current->vendor = value;
            else if(field == "category") current->category = value;
            else if(field == "flags") current->flags = (unsigned)std::strtoul(value.c_str(), nullptr, 16);
        }
    }
    return cache;
}

// ── Rows ────────────────────────────────────────────────────────────────────

enum class Kind { Instrument, Effect, Spatial, Unscanned, Failed };

inline const char* kindName(Kind k) {
    switch(k) {
        case Kind::Instrument: return "Instruments";
        case Kind::Effect:     return "Effects";
        case Kind::Spatial:    return "Spatial";
        case Kind::Unscanned:  return "Not scanned";
        default:               return "Failed to scan";
    }
}

// One loadable build of a plugin
struct Variant {
    std::string path;    // the file, as the node lists it
    std::string key;     // VSTPlugin's key, only where the file holds several plugins
    bool vst3 = false;
    bool scanned = false;
    bool failed = false;
};

struct Row {
    std::string id;        // stable across formats: the lower-case name
    std::string name;
    std::string vendor;
    Kind kind = Kind::Unscanned;
    std::vector<std::string> tags;   // from the plugin's category, else its name
    bool editor = false, midiIn = false;
    int inChannels = 0, outChannels = 0, numParameters = 0;
    std::vector<Variant> variants;

    const Variant* variant(bool vst3) const {
        for(const auto& v : variants) if(v.vst3 == vst3) return &v;
        return nullptr;
    }
    // Which build to load: the format asked for, else a scanned VST3, a
    // scanned VST2, one never scanned, one whose scan failed
    const Variant* preferred(const std::string& format = "") const {
        if(format == "VST3" || format == "VST2") {
            if(const Variant* v = variant(format == "VST3")) return v;
        }
        const Variant* best = nullptr;
        int bestScore = -1;
        for(const auto& v : variants) {
            const int score = (v.failed ? 0 : v.scanned ? 4 : 2) + (v.vst3 ? 1 : 0);
            if(score > bestScore) { bestScore = score; best = &v; }
        }
        return best;
    }
};

// What a plugin does, from its category ("Fx|Reverb"), else guessed from its
// name. The user's own tags replace these in the picker.
inline std::vector<std::string> tagsFor(const std::string& category, const std::string& name, Kind kind) {
    std::vector<std::string> tags;
    auto add = [&](const std::string& t) {
        if(!t.empty() && std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    };
    static const std::set<std::string> generic = {
        "fx", "effect", "instrument", "mono", "stereo", "undefined", "unknown", "other",
        "surroundfx", "surround", "spatial", "spatialfx", "roomfx", "shell", "offlineprocess",
        "onlyrt", "onlyofflineprocess", "nooffineprocess", "updownmix", "external"
    };
    std::stringstream ss(category);
    for(std::string token; std::getline(ss, token, '|');) {
        token = trim(token);
        if(token.empty() || generic.count(lower(token))) continue;
        if(lower(token) == "eq") token = "EQ";
        add(token);
    }
    if(kind == Kind::Spatial) add("Spatial");
    if(!tags.empty() || kind == Kind::Instrument) return tags;

    // First match wins, the more specific words first
    static const std::vector<std::pair<const char*, const char*>> words = {
        {"reverb", "Reverb"}, {"verb", "Reverb"},
        {"delay", "Delay"}, {"echo", "Delay"},
        {"compress", "Dynamics"}, {"limiter", "Dynamics"}, {"gate", "Dynamics"},
        {"dynamics", "Dynamics"}, {"transient", "Dynamics"}, {"loudmax", "Dynamics"},
        {"equalizer", "EQ"}, {" eq", "EQ"}, {"eq ", "EQ"},
        {"filter", "Filter"},
        {"pitch", "Pitch"}, {"shifter", "Pitch"},
        {"chorus", "Modulation"}, {"flanger", "Modulation"}, {"phaser", "Modulation"},
        {"ensemble", "Modulation"}, {"ring mod", "Modulation"}, {"tremolo", "Modulation"},
        {"distortion", "Distortion"}, {"bitcrush", "Distortion"}, {"clipper", "Distortion"},
        {"shaper", "Distortion"}, {"drive", "Distortion"}, {"satur", "Distortion"}
    };
    const std::string n = " " + lower(name) + " ";
    for(const auto& w : words) {
        if(n.find(w.first) != std::string::npos) { add(w.second); break; }
    }
    return tags;
}

inline bool isSpatialCategory(const std::string& category) {
    const std::string c = lower(category);
    return c.find("surround") != std::string::npos || c.find("spatial") != std::string::npos
        || c.find("ambison") != std::string::npos;
}

// The folder a plugin file sits in, where that is a maker's own folder and
// not the plug-ins folder itself ("…/VST/Kilohearts/kHs Delay.vst")
inline std::string makerFolder(const std::string& path) {
    const std::string p = normalPath(path);
    const size_t slash = p.find_last_of("/\\");
    if(slash == std::string::npos || slash == 0) return "";
    const std::string folder = fileName(p.substr(0, slash));
    const std::string f = lower(folder);
    static const std::set<std::string> roots = {
        "vst", "vst2", "vst3", "vstplugins", "plug-ins", "plugins", ".vst", ".vst3", "steinberg", "common files"
    };
    return roots.count(f) ? "" : folder;
}

// The rows of the picker. diskPaths are the plugin files the node found; a
// cached plugin whose file is gone is left out, since it cannot be loaded.
inline std::vector<Row> buildRows(const std::vector<std::string>& diskPaths, const Cache& cache) {
    std::map<std::string, std::string> onDisk;   // normalised → as the node spells it
    for(const auto& p : diskPaths) if(!p.empty()) onDisk.emplace(normalPath(p), p);

    std::map<std::string, int> pluginsInFile;
    for(const auto& p : cache.plugins) ++pluginsInFile[normalPath(p.path)];

    std::vector<Row> rows;
    std::map<std::string, size_t> byNameKind;    // lower name + kind → row
    std::set<std::string> covered;               // disk paths the cache describes

    for(const auto& p : cache.plugins) {
        const std::string path = normalPath(p.path);
        const auto disk = onDisk.find(path);
        if(disk == onDisk.end() || p.name.empty()) continue;
        covered.insert(path);

        const Kind kind = (p.flags & FlagInstrument) ? Kind::Instrument
                        : isSpatialCategory(p.category) ? Kind::Spatial : Kind::Effect;
        Variant v;
        v.path = disk->second;
        v.vst3 = isVst3Path(path);
        v.scanned = true;
        if(pluginsInFile[path] > 1) {
            // The key that is not the path names this plugin inside its file
            for(const auto& k : p.keys) if(normalPath(k) != path) { v.key = k; break; }
        }

        const std::string mergeKey = lower(p.name) + "\n" + std::to_string((int)kind);
        const auto found = byNameKind.find(mergeKey);
        if(found != byNameKind.end() && !rows[found->second].variant(v.vst3)) {
            Row& row = rows[found->second];
            row.variants.push_back(v);
            if(row.tags.empty()) row.tags = tagsFor(p.category, p.name, kind);
            if(v.vst3 && !p.vendor.empty()) row.vendor = p.vendor;   // the newer build's spelling
            continue;
        }
        Row row;
        row.name = p.name;
        row.vendor = p.vendor;
        row.kind = kind;
        row.tags = tagsFor(p.category, p.name, kind);
        row.editor = p.flags & FlagEditor;
        row.midiIn = p.flags & FlagMidiIn;
        row.inChannels = p.inChannels;
        row.outChannels = p.outChannels;
        row.numParameters = p.numParameters;
        row.variants.push_back(v);
        if(found == byNameKind.end()) byNameKind[mergeKey] = rows.size();
        rows.push_back(row);
    }

    // An effect that shares its name with an instrument (FM8 and its FX build)
    std::set<std::string> instrumentNames;
    for(const auto& r : rows) if(r.kind == Kind::Instrument) instrumentNames.insert(lower(r.name));
    for(auto& r : rows) {
        if(r.kind != Kind::Instrument && instrumentNames.count(lower(r.name))) r.name += " FX";
    }

    // Files the cache does not describe: never probed, or the probe failed
    for(const auto& disk : onDisk) {
        if(covered.count(disk.first)) continue;
        Variant v;
        v.path = disk.second;
        v.vst3 = isVst3Path(disk.first);
        v.failed = cache.ignored.count(disk.first) > 0;
        const std::string name = baseName(disk.first);
        Row* target = nullptr;
        for(auto& r : rows) {
            if(lower(r.name) == lower(name) && !r.variant(v.vst3)) { target = &r; break; }
        }
        if(target) { target->variants.push_back(v); continue; }
        Row row;
        row.name = name;
        row.kind = v.failed ? Kind::Failed : Kind::Unscanned;
        // All there is to go on: the file's name, and a maker's folder
        row.tags = tagsFor("", name, row.kind);
        row.vendor = makerFolder(disk.first);
        row.variants.push_back(v);
        rows.push_back(row);
    }

    // A row is "failed" only while none of its builds can be trusted
    for(auto& r : rows) {
        if(r.kind != Kind::Unscanned && r.kind != Kind::Failed) continue;
        bool anyFailed = false, anyOther = false;
        for(const auto& v : r.variants) (v.failed ? anyFailed : anyOther) = true;
        r.kind = anyFailed && !anyOther ? Kind::Failed : Kind::Unscanned;
    }

    // Ids: the lower-case name, made unique should two rows still collide
    std::set<std::string> ids;
    for(auto& r : rows) {
        std::string id = lower(r.name);
        for(int n = 2; ids.count(id); ++n) id = lower(r.name) + " #" + std::to_string(n);
        ids.insert(id);
        r.id = id;
    }

    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        const std::string x = lower(a.name), y = lower(b.name);
        return x != y ? x < y : a.id < b.id;
    });
    return rows;
}

// The row and build that a node's current plugin is; nullptr when unlisted
inline const Row* findRow(const std::vector<Row>& rows, const std::string& path, const std::string& key,
                          const Variant** variantOut = nullptr) {
    const std::string wanted = normalPath(path);
    const Row* loose = nullptr;
    const Variant* looseVariant = nullptr;
    for(const auto& r : rows) {
        for(const auto& v : r.variants) {
            if(normalPath(v.path) != wanted) continue;
            if(v.key == key) { if(variantOut) *variantOut = &v; return &r; }
            if(!loose) { loose = &r; looseVariant = &v; }
        }
    }
    // A patch saved before keys existed names only the file
    if(variantOut) *variantOut = looseVariant;
    return loose;
}

// ── Search ──────────────────────────────────────────────────────────────────

// Every word of the query must be in the name, vendor or a tag. The score
// ranks the hits: a name that starts with the query first. -1: no match.
inline int matchScore(const Row& row, const std::vector<std::string>& extraTags, const std::string& query) {
    const std::string name = lower(row.name);
    std::string hay = name + " " + lower(row.vendor);
    for(const auto& t : row.tags) hay += " " + lower(t);
    for(const auto& t : extraTags) hay += " " + lower(t);
    std::stringstream ss(lower(query));
    int score = 0;
    bool any = false;
    for(std::string word; ss >> word;) {
        any = true;
        if(hay.find(word) == std::string::npos) return -1;
        const size_t at = name.find(word);
        if(at == 0) score += 100;
        else if(at != std::string::npos && name[at - 1] == ' ') score += 60;
        else if(at != std::string::npos) score += 30;
        else score += 5;
    }
    if(!any) return 0;
    if(name == trim(lower(query))) score += 200;
    return score;
}

} // namespace scVSTCatalog
