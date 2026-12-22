//
//  scDrumGridMetroRows.h
//  ofxOceanodeSuperCollider
//
//  The timeline Drum Grid's MetroBox generator, without its tab
//  (ui/scDrumGridMetro.h draws that): rows of a Drum Grid written by MetroBox
//  lanes, on the MetroBox engine itself (metroBox/scMetroBoxEngine). What the
//  Box does as a node, as rows of a clip.
//
//  - Row n of the grid is lane n of one engine (the first eight rows), so a
//    lane can follow, avoid, answer, choke or duck under another row's lane
//    as in the Box. A row whose generator is off keeps its hand-written hits
//    and is silent to the others.
//  - The clip is the transport: its first repeat plays cycles 0.., the next
//    repeat goes on from there, so phrases, fills, Change and the genome
//    move on from repeat to repeat as the Box's do. The grid shows the first
//    repeat.
//  - Seed above 0: every repeat of every pass plays what that seed gives at
//    that place (a render repeats). Seed 0: new material each time the clip
//    starts.
//  - A row edited by hand is left alone (its hits no longer match what was
//    written) until its generator is used again.
//
//  The lane keeps it all (ofxOceanodeTimelineLane::pianoToolState, the lane's
//  tool state): {"on", "seed", "take", "rev", "content", "rows": {"<slot>":
//  {"on", "rendered", "layer": <a MetroBox lane, as the Box saves it>}}}.
//  Something that only sets values (the composition assistant) appends
//  {"row": "<name, number or slot>", "settings": {...}} to "requests" and sets
//  "pending": the next refresh applies them and writes the rows. Pure of GUI.
//

#pragma once

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimelineModel.h"
#include "../nodes/boxSynths/metroBox/scMetroBoxJson.h"
#include <cctype>
#include <cstdlib>
#include <list>
#include <map>
#include <memory>
#include <random>
#include <sstream>

namespace scDrumGridMetro {

constexpr const char* kKey = "MetroBox";
constexpr double kMaxContentBeats = 64.0;   // a Drum Grid row's longest pattern

struct RowState {
    bool on = false;
    metrobox::Layer layer;
    uint64_t rendered = 0;   // the hits it wrote last (hash)
};
struct State {
    bool on = false, pending = false;
    int seed = 1;            // the engine's global seed; 0: new material each time the clip starts
    uint64_t take = 1;       // seed 0: what the written rows show
    uint64_t rev = 0;        // changes whenever the settings do (what the played rows are cached by)
    double content = 0.0;    // the beats the rows were written over
    std::map<int, RowState> rows;   // by the row's slot
};

inline bool present(const ofxOceanodeTimelineLane& lane) {
    return lane.pianoToolState.is_object() && lane.pianoToolState.contains(kKey) && lane.pianoToolState[kKey].is_object();
}
inline bool isOn(const ofxOceanodeTimelineLane& lane) { return present(lane) && lane.pianoToolState[kKey].value("on", false); }
inline State load(const ofxOceanodeTimelineLane& lane) {
    State st;
    if(!present(lane)) return st;
    const auto& j = lane.pianoToolState[kKey];
    st.on = j.value("on", false);
    st.pending = j.value("pending", false);
    st.seed = std::clamp(j.value("seed", 1), 0, 99999);
    st.take = j.value("take", uint64_t(1));
    st.rev = j.value("rev", uint64_t(0));
    st.content = j.value("content", 0.0);
    if(j.contains("rows") && j["rows"].is_object())
        for(auto it = j["rows"].begin(); it != j["rows"].end(); ++it) {
            if(!it.value().is_object()) continue;
            RowState row;
            row.on = it.value().value("on", false);
            row.rendered = it.value().value("rendered", uint64_t(0));
            if(it.value().contains("layer")) row.layer = metrobox::layerFromJson(it.value()["layer"]);
            st.rows[std::atoi(it.key().c_str())] = std::move(row);
        }
    return st;
}
inline void store(ofxOceanodeTimelineLane& lane, State& st, const std::vector<std::string>& unknown = {}) {
    static std::mt19937_64 generator{std::random_device{}()};
    st.rev = generator() | 1ULL;
    st.on = false;
    ofJson rows = ofJson::object();
    for(const auto& [slot, row] : st.rows) {
        st.on = st.on || row.on;
        rows[std::to_string(slot)] = {{"on", row.on}, {"rendered", row.rendered}, {"layer", metrobox::layerToJson(row.layer)}};
    }
    if(!lane.pianoToolState.is_object()) lane.pianoToolState = ofJson::object();
    if(st.rows.empty()) {   // nothing left of it
        lane.pianoToolState.erase(kKey);
        if(lane.pianoToolState.empty()) lane.pianoToolState = ofJson();
        return;
    }
    lane.pianoToolState[kKey] = {{"on", st.on}, {"seed", st.seed}, {"take", st.take}, {"rev", st.rev}, {"content", st.content}, {"rows", rows}};
    if(!unknown.empty()) lane.pianoToolState[kKey]["unknown"] = unknown;   // (for whoever wrote the requests to read back)
}

inline uint64_t hashRow(const ofxOceanodeTimelineDrumRow& row) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    mix(static_cast<uint64_t>(std::llround(row.length * 96000.0)));
    for(const auto& step : row.steps) {
        mix(static_cast<uint64_t>(std::llround(step.beat * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(step.length * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(step.velocity * 10000.0f)));
    }
    return h;
}

// ---- The engine ----

// The engine's seed for a clip: its own, or with seed 0 one from `salt` (the
// take the grid shows, or a clip start), never 0.
inline int engineSeed(const State& st, uint64_t salt) {
    if(st.seed != 0) return st.seed;
    return 1 + static_cast<int>(metrobox::hashOf(salt, 0x5EEDULL) % 99998ULL);
}
// Row n of the lane is lane n of the engine (the first eight); a row whose
// generator is off plays nothing there.
inline void configure(metrobox::Engine& engine, const State& st, const ofxOceanodeTimelineLane& lane, int seed) {
    engine.numLayers = std::min<int>(metrobox::MAX_LAYERS, static_cast<int>(lane.drumRows.size()));
    engine.globalSeed = seed;
    for(int i = 0; i < metrobox::MAX_LAYERS; ++i) {
        metrobox::Layer layer;
        layer.density = 0.0f;
        layer.mute = true;
        if(i < engine.numLayers) {
            const auto it = st.rows.find(lane.drumRows[static_cast<size_t>(i)].slot);
            if(it != st.rows.end() && it->second.on) { layer = it->second.layer; layer.mute = false; }
        }
        engine.layers[static_cast<size_t>(i)] = layer;
    }
    engine.changedAll();
}
// One lane's hits over `contentBeats` from beat `fromBeat` of the engine's time.
inline std::vector<ofxOceanodeTimelineDrumStep> stepsOf(const metrobox::Engine& engine, int lane, double fromBeat, double contentBeats) {
    std::vector<ofxOceanodeTimelineDrumStep> steps;
    const auto& layer = engine.layers[static_cast<size_t>(lane)];
    const int64_t cycle = std::max(1, layer.cycleTicks());
    const int64_t from = static_cast<int64_t>(std::llround(fromBeat * metrobox::TICKS_PER_BEAT));
    const int64_t to = from + static_cast<int64_t>(std::llround(contentBeats * metrobox::TICKS_PER_BEAT));
    for(int64_t c = metrobox::floorDiv(from, cycle); c * cycle < to; ++c)
        for(const auto& onset : engine.realizeCycle(lane, c)) {
            const int64_t tick = c * cycle + onset.tick;
            if(tick < from || tick >= to) continue;
            ofxOceanodeTimelineDrumStep step;
            step.beat = static_cast<double>(tick - from) / metrobox::TICKS_PER_BEAT;
            step.length = std::max(1.0 / 96.0, static_cast<double>(onset.dur) / metrobox::TICKS_PER_BEAT);
            step.gate = 1.0f;
            step.velocity = std::clamp(onset.amp, 0.0f, 1.0f);
            steps.push_back(step);
            if(static_cast<int>(steps.size()) >= ofxOceanodeTimelineDrumGrid::kMaxHitsPerRow) break;
        }
    std::sort(steps.begin(), steps.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    return steps;
}

// ---- The tool's hooks ----

// Settings from JSON over a lane (the Box's own names; a value may be a
// number as text). `unknown`: the names that are not settings.
inline void applySettings(metrobox::Layer& layer, const ofJson& settings, std::vector<std::string>& unknown) {
    ofJson merged = metrobox::layerToJson(layer);
    for(auto it = settings.begin(); it != settings.end(); ++it) {
        if(!merged.contains(it.key())) { unknown.push_back(it.key()); continue; }
        ofJson value = it.value();
        // A lane's mutations as text, "type:seed,type:seed" (as get_node prints a MetroBox's).
        if(it.key() == "ops" && value.is_string()) {
            ofJson ops = ofJson::array();
            std::string text = value.get<std::string>();
            for(auto& c : text) if(c == ',' || c == '|') c = ' ';
            std::istringstream in(text);
            for(std::string pair; in >> pair;) {
                const auto colon = pair.find(':');
                if(colon == std::string::npos) continue;
                ops.push_back({std::atoi(pair.substr(0, colon).c_str()), static_cast<uint32_t>(std::strtoul(pair.substr(colon + 1).c_str(), nullptr, 10))});
            }
            merged["ops"] = ops;
            continue;
        }
        if(value.is_string() && !merged[it.key()].is_string()) {
            const auto text = value.get<std::string>();
            char* end = nullptr;
            const double d = std::strtod(text.c_str(), &end);
            if(text == "on" || text == "true") value = true;
            else if(text == "off" || text == "false") value = false;
            else if(!text.empty() && end != nullptr && *end == '\0') value = d;
            else { unknown.push_back(it.key() + "=" + text); continue; }
        }
        if(merged[it.key()].is_boolean() && value.is_number()) value = value.get<double>() != 0.0;
        if(merged[it.key()].is_number_integer() && value.is_number()) value = static_cast<long long>(std::llround(value.get<double>()));
        if(merged[it.key()].is_number() && value.is_boolean()) value = value.get<bool>() ? 1 : 0;
        merged[it.key()] = value;
    }
    layer = metrobox::layerFromJson(merged);
}
// The row a request names: its name, its 1-based number, or "slot N".
inline int requestedRow(const ofxOceanodeTimelineLane& lane, const std::string& text) {
    auto key = [](std::string s) { std::string k; for(char c : s) if(!std::isspace(static_cast<unsigned char>(c))) k += static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return k; };
    const auto wanted = key(text);
    for(size_t i = 0; i < lane.drumRows.size(); ++i) if(key(lane.drumRows[i].name) == wanted) return static_cast<int>(i);
    char* end = nullptr;
    const long number = std::strtol(text.c_str(), &end, 10);
    if(!text.empty() && end != nullptr && *end == '\0' && number >= 1 && number <= static_cast<long>(lane.drumRows.size())) return static_cast<int>(number - 1);
    return -1;
}

// Writes the rows whose generator is on (the first repeat). Rows edited by
// hand are left, unless `force`.
inline void render(State& st, ofxOceanodeTimelineLane& lane, double contentBeats, bool force = true) {
    const double content = std::min(contentBeats, kMaxContentBeats);
    metrobox::Engine engine;
    configure(engine, st, lane, engineSeed(st, st.take));
    for(int i = 0; i < engine.numLayers; ++i) {
        auto& row = lane.drumRows[static_cast<size_t>(i)];
        const auto it = st.rows.find(row.slot);
        if(it == st.rows.end() || !it->second.on) continue;
        if(!force && hashRow(row) != it->second.rendered) continue;
        row.length = std::max(ofxOceanodeTimelineDrumGrid::kMinLength, content);
        row.steps = stepsOf(engine, i, 0.0, content);
        it->second.rendered = hashRow(row);
    }
    st.content = content;
    st.pending = false;
}
// Whether refresh would write now: requests waiting, or the clip's length changed.
inline bool stale(ofxOceanodeTimelineDrumToolContext& context) {
    const auto& lane = context.lane;
    if(!present(lane)) return false;
    const auto& j = lane.pianoToolState[kKey];
    if(j.value("pending", false)) return true;
    if(!j.value("on", false)) return false;
    return std::abs(j.value("content", 0.0) - std::min(context.contentBeats, kMaxContentBeats)) > 1e-9;
}
inline void refresh(ofxOceanodeTimelineDrumToolContext& context) {
    if(!stale(context)) return;
    auto& lane = context.lane;
    State st = load(lane);
    std::vector<std::string> unknown;
    const ofJson requests = lane.pianoToolState[kKey].value("requests", ofJson::array());
    const bool requested = st.pending;
    for(const auto& request : requests) {
        if(!request.is_object()) continue;
        if(request.contains("seed") && request["seed"].is_number()) st.seed = std::clamp(static_cast<int>(std::llround(request["seed"].get<double>())), 0, 99999);
        if(!request.contains("row")) continue;
        const std::string name = request["row"].is_string() ? request["row"].get<std::string>() : request["row"].dump();
        const int index = requestedRow(lane, name);
        if(index < 0) { unknown.push_back("row \"" + name + "\""); continue; }
        if(index >= metrobox::MAX_LAYERS) { unknown.push_back("row \"" + name + "\" (only the first eight rows can be generated)"); continue; }
        auto& row = st.rows[lane.drumRows[static_cast<size_t>(index)].slot];
        if(!row.on && row.layer.name == "Lane") row.layer.name = lane.drumRows[static_cast<size_t>(index)].name;
        row.on = request.value("on", true);
        row.rendered = row.on ? hashRow(lane.drumRows[static_cast<size_t>(index)]) : 0;   // (what is there is the generator's to replace)
        if(request.contains("settings") && request["settings"].is_object()) applySettings(row.layer, request["settings"], unknown);
        if(!row.on) st.rows.erase(lane.drumRows[static_cast<size_t>(index)].slot);
    }
    // Requests: every row they left on is written. A new length: the rows still the generator's.
    render(st, lane, context.contentBeats, requested);
    store(lane, st, unknown);
}

// The rows of one repeat. epoch: the clip start (seed 0 draws from it).
inline const std::vector<ofxOceanodeTimelineDrumRow>* repeatRows(const ofxOceanodeTimelineLane& lane, int64_t repeat, uint64_t epoch,
                                                                 double contentBeats) {
    if(!isOn(lane)) return nullptr;
    const auto& j = lane.pianoToolState[kKey];
    const int seed = j.value("seed", 1);
    if(seed != 0 && repeat == 0) return nullptr;   // (the written rows are that repeat)
    const uint64_t rev = j.value("rev", uint64_t(0));
    uint64_t rowsHash = 1469598103934665603ULL;
    for(const auto& row : lane.drumRows) { rowsHash ^= hashRow(row) + (row.mute ? 3 : 0) + (row.solo ? 5 : 0) + static_cast<uint64_t>(row.slot) * 131; rowsHash *= 1099511628211ULL; }
    const uint64_t salt = seed != 0 ? 0 : epoch;
    struct Played { std::string lane; uint64_t rev, rowsHash, salt; int64_t repeat; std::vector<ofxOceanodeTimelineDrumRow> rows; };
    thread_local std::list<Played> played;
    for(const auto& entry : played)
        if(entry.repeat == repeat && entry.rev == rev && entry.rowsHash == rowsHash && entry.salt == salt && entry.lane == lane.id) return &entry.rows;
    // The engine of these settings (kept: it remembers the cycles it made).
    struct Built { uint64_t rev; int seed; size_t rows; std::unique_ptr<metrobox::Engine> engine; };
    thread_local std::list<Built> engines;
    const State st = load(lane);
    const int globalSeed = engineSeed(st, salt ^ 0xC11FULL);
    metrobox::Engine* engine = nullptr;
    for(auto& built : engines) if(built.rev == rev && built.seed == globalSeed && built.rows == lane.drumRows.size()) engine = built.engine.get();
    if(engine == nullptr) {
        engines.push_back({rev, globalSeed, lane.drumRows.size(), std::make_unique<metrobox::Engine>()});
        if(engines.size() > 6) engines.pop_front();
        engine = engines.back().engine.get();
        configure(*engine, st, lane, globalSeed);
    }
    const double content = std::min(contentBeats, kMaxContentBeats);
    Played out{lane.id, rev, rowsHash, salt, repeat, lane.drumRows};
    for(int i = 0; i < engine->numLayers; ++i) {
        auto& row = out.rows[static_cast<size_t>(i)];
        const auto it = st.rows.find(row.slot);
        if(it == st.rows.end() || !it->second.on || hashRow(row) != it->second.rendered) continue;   // by hand: as written
        row.steps = stepsOf(*engine, i, static_cast<double>(repeat) * content, content);
    }
    played.push_back(std::move(out));
    if(played.size() > 24) played.pop_front();
    return &played.back().rows;
}

// The hooks without the tab (for the tab's registration, and for tests).
inline ofxOceanodeTimelineDrumTool hooks() {
    ofxOceanodeTimelineDrumTool tool;
    tool.name = kKey;
    tool.tab = "Metro";
    tool.description = "Rows written by MetroBox lanes: a rhythm that goes on changing from repeat to repeat, as the Box's.";
    tool.refresh = [](ofxOceanodeTimelineDrumToolContext& context) { refresh(context); };
    tool.stale = [](ofxOceanodeTimelineDrumToolContext& context) { return stale(context); };
    tool.repeatRows = [](const ofxOceanodeTimelineLane& lane, int64_t repeat, uint64_t epoch, double contentBeats) {
        return repeatRows(lane, repeat, epoch, contentBeats);
    };
    return tool;
}

}  // namespace scDrumGridMetro

#endif
