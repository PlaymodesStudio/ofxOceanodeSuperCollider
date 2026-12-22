//
//  scPianoRollEuclidean.h
//  ofxOceanodeSuperCollider
//
//  The timeline piano roll's Euclidean generator, in the roll's "Euclid" tab
//  (ofxOceanodeTimelinePianoTool): while it is on, the lane's notes are one
//  EuclideanBox track (nodes/boxSynths/euclideanBox/scEuclideanNotes.h, on
//  the Box's engine), written again whenever a control, the clip's length or
//  the harmony under it changes. What the Box does as a node, as a lane.
//
//  It lives in the lane (ofxOceanodeTimelineLane::pianoToolState): the
//  settings are saved with the clip and its notes are always their pattern.
//  Pitch walks the Harmony track's scale (or chord tones) where each note
//  falls, in Root's octave, or a named scale from Root. Seed above 0: every
//  repeat and render play the same. Seed 0: Chance is each note's own chance
//  (rolled in every repeat) and what is ticked under Randomize is drawn
//  again in every repeat (the roll shows one take). Freeze keeps the notes and lets go of
//  the settings. The pattern starts with the clip and restarts with each
//  repeat (the Box counts from the transport's start).
//
//  Something that only sets the settings (the composition assistant) writes
//  {"on": true, "pending": true, "settings": {...}}: the next refresh writes
//  the notes. Settings are read tolerantly (names for Step, Advance, Unit,
//  Reset and the scale; numbers as text).
//

#pragma once

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimelineModel.h"   // (the data and the tool hooks: no manager)
#include "ofxOceanodeTimelineHarmony.h"
#include "imgui.h"
#include "../nodes/boxSynths/euclideanBox/scEuclideanNotes.h"
#include <cctype>
#include <cstdlib>
#include <random>

namespace scPianoRollEuclidean {

constexpr const char* kKey = "Euclidean";

struct State {
    eucroll::Roll roll;
    bool on = false;
    bool pending = false;     // settings written from outside: the notes are still to be written
    uint64_t rendered = 0;    // the notes it wrote last (hash)
    uint64_t inputs = 0;      // what they were written from (hash)
    uint64_t take = 1;        // seed 0: the draw the written notes show
    double content = 0.0;     // the beats they were written over
    // Following the Harmony track: what sounded under the clip when the notes
    // were written, as [beat, root, steps...] from each beat on (a repeat's
    // own draw is pitched from it: the hooks that roll a repeat see the lane alone).
    ofJson harmony;
};

#define SC_EUCLID_INT_FIELDS(X) X(steps) X(hits) X(rotate) X(division) X(accLen) X(accents) X(accRotate) X(longLen) X(longHits) X(longRotate) \
    X(pitchAdvance) X(interval) X(range) X(octave) X(pitchReset) X(every) X(unit) X(hitsMin) X(hitsMax) X(accMin) X(accMax) X(longMin) X(longMax) \
    X(stepsMin) X(stepsMax)
#define SC_EUCLID_FLOAT_FIELDS(X) X(chance) X(level) X(accLevel) X(gate) X(longGate) X(swing) X(root) X(rndChance)
#define SC_EUCLID_BOOL_FIELDS(X) X(restart) X(accByHit) X(longByHit) X(bounce) X(rndHits) X(rndRotate) X(rndAccents) X(rndAccRotate) X(rndLong) \
    X(rndLongRotate) X(rndSteps)

inline void clampRoll(eucroll::Roll& roll) {
    auto& t = roll.track;
    t.steps = std::clamp(t.steps, 1, eucbox::MAX_STEPS);
    t.hits = std::clamp(t.hits, 0, eucbox::MAX_STEPS);
    t.rotate = std::clamp(t.rotate, 0, eucbox::MAX_STEPS - 1);
    t.division = std::clamp(t.division, 0, (int)eucbox::divisions().size() - 1);
    t.accLen = std::clamp(t.accLen, 1, eucbox::MAX_STEPS);
    t.accents = std::clamp(t.accents, 0, eucbox::MAX_STEPS);
    t.accRotate = std::clamp(t.accRotate, 0, eucbox::MAX_STEPS - 1);
    t.longLen = std::clamp(t.longLen, 1, eucbox::MAX_STEPS);
    t.longHits = std::clamp(t.longHits, 0, eucbox::MAX_STEPS);
    t.longRotate = std::clamp(t.longRotate, 0, eucbox::MAX_STEPS - 1);
    t.pitchAdvance = std::clamp(t.pitchAdvance, 0, 3);
    t.interval = std::clamp(t.interval, -24, 24);
    t.range = std::clamp(t.range, 1, 64);
    t.octave = std::clamp(t.octave, -4, 4);
    t.pitchReset = std::clamp(t.pitchReset, 0, 2);
    t.every = std::clamp(t.every, 1, 64);
    t.unit = std::clamp(t.unit, 0, 3);
    t.chance = std::clamp(t.chance, 0.0f, 1.0f);
    t.level = std::clamp(t.level, 0.01f, 1.0f);
    t.accLevel = std::clamp(t.accLevel, 0.01f, 1.0f);
    t.gate = std::clamp(t.gate, 0.05f, 16.0f);
    t.longGate = std::clamp(t.longGate, 0.05f, 16.0f);
    t.swing = std::clamp(t.swing, 0.0f, 0.9f);
    t.root = std::clamp(std::round(t.root), 0.0f, 127.0f);
    t.rndChance = std::clamp(t.rndChance, 0.0f, 1.0f);
    t.voiceMode = 0;
    roll.scaleMode = std::clamp(roll.scaleMode, 0, 2);
    roll.seed = std::clamp(roll.seed, 0, 99999);
    if(ofxOceanodeTimelineHarmonyTheory::findScale(roll.scaleName) == nullptr) roll.scaleName = "major";
}

inline ofJson settingsToJson(const eucroll::Roll& roll) {
    ofJson json = ofJson::object();
    const auto& t = roll.track;
#define SC_EUCLID_WRITE(f) json[#f] = t.f;
    SC_EUCLID_INT_FIELDS(SC_EUCLID_WRITE) SC_EUCLID_FLOAT_FIELDS(SC_EUCLID_WRITE) SC_EUCLID_BOOL_FIELDS(SC_EUCLID_WRITE)
#undef SC_EUCLID_WRITE
    json["scaleMode"] = roll.scaleMode;
    json["scaleName"] = roll.scaleName;
    json["seed"] = roll.seed;
    return json;
}
// A value as a number: a number, a bool, a number as text, or one of `names` (its index).
inline bool readNumber(const ofJson& v, double& out, const std::vector<std::string>& names = {}) {
    if(v.is_boolean()) { out = v.get<bool>() ? 1.0 : 0.0; return true; }
    if(v.is_number()) { out = v.get<double>(); return true; }
    if(!v.is_string()) return false;
    auto text = v.get<std::string>();
    auto key = [](std::string s) {
        std::string k;
        for(char c : s) if(std::isalnum(static_cast<unsigned char>(c)) || c == '/') k += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return k;
    };
    const auto wanted = key(text);
    for(size_t i = 0; i < names.size(); ++i) if(key(names[i]) == wanted) { out = static_cast<double>(i); return true; }
    if(wanted == "on" || wanted == "true" || wanted == "yes") { out = 1.0; return true; }
    if(wanted == "off" || wanted == "false" || wanted == "no") { out = 0.0; return true; }
    char* end = nullptr;
    const double d = std::strtod(text.c_str(), &end);
    if(text.empty() || end == nullptr || *end != '\0') return false;
    out = d;
    return true;
}
// The settings from JSON over `roll` (a field missing or unreadable keeps
// what it had). `unknown`: the keys that are not settings.
inline void settingsFromJson(const ofJson& json, eucroll::Roll& roll, std::vector<std::string>* unknown = nullptr) {
    if(!json.is_object()) return;
    auto& t = roll.track;
    static const std::vector<std::string> advances = {"off", "step", "hit", "accent"}, resets = {"never", "period", "cycle"},
                                          units = {"cycles", "bars", "beats", "steps"};
    for(auto it = json.begin(); it != json.end(); ++it) {
        const auto& name = it.key();
        double v = 0.0;
        bool taken = false;
#define SC_EUCLID_READ_INT(f) if(!taken && name == #f) { taken = true; if(readNumber(it.value(), v, name == "division" ? eucbox::divisionLabels() : \
            name == "pitchAdvance" ? advances : name == "pitchReset" ? resets : name == "unit" ? units : std::vector<std::string>{})) t.f = (int)std::lround(v); }
#define SC_EUCLID_READ_FLOAT(f) if(!taken && name == #f) { taken = true; if(readNumber(it.value(), v)) t.f = (float)v; }
#define SC_EUCLID_READ_BOOL(f) if(!taken && name == #f) { taken = true; if(readNumber(it.value(), v)) t.f = v != 0.0; }
        SC_EUCLID_INT_FIELDS(SC_EUCLID_READ_INT) SC_EUCLID_FLOAT_FIELDS(SC_EUCLID_READ_FLOAT) SC_EUCLID_BOOL_FIELDS(SC_EUCLID_READ_BOOL)
#undef SC_EUCLID_READ_INT
#undef SC_EUCLID_READ_FLOAT
#undef SC_EUCLID_READ_BOOL
        if(taken) continue;
        if(name == "seed") { if(readNumber(it.value(), v)) roll.seed = (int)std::lround(v); }
        else if(name == "scaleMode") { if(readNumber(it.value(), v, {"harmony", "chord", "named"})) roll.scaleMode = (int)std::lround(v); }
        else if(name == "scaleName") { if(it.value().is_string()) roll.scaleName = it.value().get<std::string>(); }
        else if(name == "scale" && it.value().is_string()) {}   // (below: it wins over scaleMode / scaleName)
        else if(unknown != nullptr) unknown->push_back(name);
    }
    if(const auto it = json.find("scale"); it != json.end() && it->is_string()) {
        {
            // "harmony", "chord tones", or a scale's name ("minor pentatonic")
            std::string s = it->get<std::string>(), k;
            for(char c : s) if(std::isalpha(static_cast<unsigned char>(c))) k += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if(k == "harmony" || k == "harmonyscale") roll.scaleMode = eucroll::SCALE_HARMONY;
            else if(k == "chord" || k == "chordtones" || k == "harmonychord") roll.scaleMode = eucroll::SCALE_CHORD_TONES;
            else if(ofxOceanodeTimelineHarmonyTheory::findScale(s) != nullptr) { roll.scaleMode = eucroll::SCALE_NAMED; roll.scaleName = s; }
            else if(unknown != nullptr) unknown->push_back("scale \"" + s + "\"");
        }
    }
    clampRoll(roll);
}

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
    st.rendered = j.value("rendered", uint64_t(0));
    st.inputs = j.value("inputs", uint64_t(0));
    st.take = j.value("take", uint64_t(1));
    st.content = j.value("content", 0.0);
    if(j.contains("harmony")) st.harmony = j["harmony"];
    if(j.contains("settings")) {
        std::vector<std::string> unknown;
        settingsFromJson(j["settings"], st.roll, &unknown);
    }
    return st;
}
inline void store(ofxOceanodeTimelineLane& lane, const State& st, const std::vector<std::string>& unknown = {}) {
    if(!lane.pianoToolState.is_object()) lane.pianoToolState = ofJson::object();
    lane.pianoToolState[kKey] = {{"on", st.on}, {"rendered", st.rendered}, {"inputs", st.inputs}, {"take", st.take}, {"content", st.content},
                                 {"settings", settingsToJson(st.roll)}};
    if(st.harmony.is_array() && !st.harmony.empty()) lane.pianoToolState[kKey]["harmony"] = st.harmony;
    if(!unknown.empty()) lane.pianoToolState[kKey]["unknown"] = unknown;   // (for whoever wrote them to read back)
}
inline void forget(ofxOceanodeTimelineLane& lane) {
    if(lane.pianoToolState.is_object()) lane.pianoToolState.erase(kKey);
    if(lane.pianoToolState.is_object() && lane.pianoToolState.empty()) lane.pianoToolState = ofJson();
}
// Another tool (the Arp) writes this lane's notes: two would undo each other.
inline std::string otherToolOn(const ofxOceanodeTimelineLane& lane) {
    if(!lane.pianoToolState.is_object()) return {};
    for(const auto& [name, state] : lane.pianoToolState.items())
        if(name != kKey && state.is_object() && state.value("on", false)) return name;
    return {};
}

inline uint64_t hashNotes(const std::vector<ofxOceanodeTimelinePianoNote>& notes) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    for(const auto& n : notes) {
        mix(static_cast<uint64_t>(std::llround(n.startBeat * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(n.durationBeats * 96000.0)));
        mix(static_cast<uint64_t>(n.pitch));
        mix(static_cast<uint64_t>(std::llround(n.velocity * 10000.0f)));
        mix(static_cast<uint64_t>(std::llround(n.probability * 10000.0f)));
    }
    return h;
}
inline bool readsHarmony(const eucroll::Roll& roll, const ofxOceanodeTimelineHarmony* harmony) {
    return roll.scaleMode != eucroll::SCALE_NAMED && harmony != nullptr && (!harmony->chords.empty() || !harmony->keys.empty());
}
inline uint64_t hashInputs(const State& st, const ofxOceanodeTimelinePianoToolContext& context) {
    uint64_t h = metrobox::hashOf(std::hash<std::string>{}(settingsToJson(st.roll).dump()), st.take,
                                  static_cast<uint64_t>(std::llround(context.contentBeats * 96000.0)));
    if(!readsHarmony(st.roll, context.harmony)) return h;
    auto mix = [&h](uint64_t v) { h = metrobox::hashOf(h, v); };
    for(const auto& chord : context.harmony->chords) {
        mix(static_cast<uint64_t>(std::llround(chord.beat * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(chord.length * 96000.0)));
        mix(static_cast<uint64_t>(chord.root * 31 + chord.bass + 7));
        for(int v : chord.intervals) mix(static_cast<uint64_t>(v + 101));
        if(chord.scale) mix(0x5ca1eULL);
    }
    for(const auto& key : context.harmony->keys) {
        mix(static_cast<uint64_t>(std::llround(key.beat * 96000.0)));
        mix(static_cast<uint64_t>(key.tonic * 13 + key.mode + 3));
    }
    if(context.toTimeline) {   // (where the clip sits, and its stretch)
        mix(static_cast<uint64_t>(std::llround(context.toTimeline(0.0) * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(context.toTimeline(1.0) * 96000.0)));
    }
    return h;
}

// What sounds on the Harmony track under each stretch of the clip's content,
// for the scale mode in use: [[beat, root, step, step...], ...].
inline ofJson harmonySnapshot(const eucroll::Roll& roll, double contentBeats, const ofxOceanodeTimelineHarmony* harmony,
                              const std::function<double(double)>& toTimeline) {
    namespace theory = ofxOceanodeTimelineHarmonyTheory;
    ofJson out = ofJson::array();
    if(!readsHarmony(roll, harmony)) return out;
    const double step = eucbox::divisionTicks(roll.track.division) / (double)eucbox::TPB;
    std::vector<int> last;
    int lastRoot = -1;
    for(double beat = 0.0; beat < contentBeats - 1e-9 && out.size() < 4096; beat += step) {
        int root = 0;
        const auto steps = theory::followSteps(*harmony, toTimeline ? toTimeline(beat) : beat, roll.scaleMode == eucroll::SCALE_CHORD_TONES ? 0 : 1, root);
        if(root == lastRoot && steps == last) continue;
        ofJson region = ofJson::array({beat, root});
        for(int s : steps) region.push_back(s);
        out.push_back(std::move(region));
        last = steps;
        lastRoot = root;
    }
    return out;
}
// A degree's pitch from such a snapshot (as ofxOceanodeTimelineHarmonyTheory::pitchOf places it).
inline int snapshotPitch(const ofJson& snapshot, double beat, int degree, int octave) {
    const ofJson* region = nullptr;
    for(const auto& r : snapshot) {
        if(!r.is_array() || r.size() < 3) continue;
        if(region != nullptr && r[0].get<double>() > beat + 1e-9) break;
        region = &r;
    }
    if(region == nullptr) return std::clamp(12 * octave + degree, 0, 127);
    const int root = (*region)[1].get<int>(), n = static_cast<int>(region->size()) - 2;
    const int carry = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
    return std::clamp(root + 12 * (octave + carry) + (*region)[2 + degree - carry * n].get<int>(), 0, 127);
}

// The pattern as the lane's notes. harmony: read where each note falls on
// the timeline; else `snapshot` (what it was when the notes were written);
// else the named scale. salt: the take, or a repeat's.
inline std::vector<ofxOceanodeTimelinePianoNote> generate(const eucroll::Roll& roll, double contentBeats, const ofxOceanodeTimelineHarmony* harmony,
                                                           const std::function<double(double)>& toTimeline, uint64_t salt,
                                                           const ofJson* snapshot = nullptr) {
    namespace theory = ofxOceanodeTimelineHarmonyTheory;
    std::vector<float> scale;
    const auto* named = theory::findScale(roll.scaleName);
    if(named != nullptr) for(int step : named->steps) scale.push_back(static_cast<float>(step));
    const bool follow = readsHarmony(roll, harmony);
    std::vector<ofxOceanodeTimelinePianoNote> out;
    for(const auto& n : eucroll::notes(roll, contentBeats, scale, salt)) {
        ofxOceanodeTimelinePianoNote note;
        note.startBeat = n.startBeat;
        if(note.startBeat >= contentBeats - 1e-9) continue;
        note.durationBeats = n.durationBeats;
        note.velocity = std::clamp(n.velocity, 0.0f, 1.0f);
        note.probability = n.chance;
        if(follow) {
            const double at = toTimeline ? toTimeline(note.startBeat) : note.startBeat;
            note.pitch = theory::pitchOf(*harmony, at, roll.scaleMode == eucroll::SCALE_CHORD_TONES ? 0 : 1, static_cast<int>(n.degree),
                                         static_cast<int>(roll.track.root) / 12 + roll.track.octave, 0);
        } else if(snapshot != nullptr && snapshot->is_array() && !snapshot->empty() && roll.scaleMode != eucroll::SCALE_NAMED) {
            note.pitch = snapshotPitch(*snapshot, note.startBeat, static_cast<int>(n.degree), static_cast<int>(roll.track.root) / 12 + roll.track.octave);
        } else {
            note.pitch = std::clamp(static_cast<int>(std::lround(n.pitch)), 0, 127);
        }
        out.push_back(note);
    }
    return out;
}
// The lane's notes become the pattern
inline void render(State& st, ofxOceanodeTimelinePianoToolContext& context) {
    auto& lane = context.lane;
    clampRoll(st.roll);
    lane.pianoNotes = generate(st.roll, context.contentBeats, context.harmony, context.toTimeline, st.take);
    for(const auto& note : lane.pianoNotes) {
        lane.pianoLowPitch = std::min(lane.pianoLowPitch, note.pitch);
        lane.pianoHighPitch = std::max(lane.pianoHighPitch, note.pitch);
    }
    context.selection.clear();
    st.pending = false;
    st.content = context.contentBeats;
    st.harmony = harmonySnapshot(st.roll, context.contentBeats, context.harmony, context.toTimeline);
    st.rendered = hashNotes(lane.pianoNotes);
    st.inputs = hashInputs(st, context);
}
// Whether refresh would write now: settings written from outside, or its
// notes untouched by hand and what they come from changed (the clip's
// length, the harmony under it).
inline bool stale(ofxOceanodeTimelinePianoToolContext& context) {
    const auto& lane = context.lane;
    if(!isOn(lane)) return false;
    const auto& j = lane.pianoToolState[kKey];
    if(j.value("pending", false)) return true;
    if(hashNotes(lane.pianoNotes) != j.value("rendered", uint64_t(0))) return false;
    return hashInputs(load(lane), context) != j.value("inputs", uint64_t(0));
}
inline void refresh(ofxOceanodeTimelinePianoToolContext& context) {
    if(!stale(context)) return;
    auto& lane = context.lane;
    State st;
    std::vector<std::string> unknown;
    {
        const auto& j = lane.pianoToolState[kKey];
        st.on = true;
        st.take = j.value("take", uint64_t(1));
        if(j.contains("settings")) settingsFromJson(j["settings"], st.roll, &unknown);
        if(!j.value("pending", false)) unknown.clear();
    }
    render(st, context);
    store(lane, st, unknown);
}

inline bool rerolls(const ofxOceanodeTimelineLane& lane) {
    if(!isOn(lane)) return false;
    const auto& j = lane.pianoToolState[kKey];
    const auto settings = j.find("settings");
    if(settings == j.end() || !settings->is_object() || settings->value("seed", 1) != 0) return false;
    auto on = [&](const char* name) { const auto it = settings->find(name); return it != settings->end() && it->is_boolean() && it->get<bool>(); };
    return on("rndHits") || on("rndSteps") || on("rndRotate") || on("rndAccents") || on("rndAccRotate") || on("rndLong") || on("rndLongRotate");
}
// One repeat's notes (seed 0): the ticked draws made again, with as many
// notes as that draw has. Pitches that follow the harmony come from what
// sounded when the notes were written. Notes edited by hand play as written.
inline bool repeatNotes(const ofxOceanodeTimelineLane& lane, uint64_t salt, std::vector<ofxOceanodeTimelinePianoNote>& out) {
    if(!rerolls(lane) || lane.pianoNotes.empty()) return false;
    const State st = load(lane);
    if(hashNotes(lane.pianoNotes) != st.rendered) return false;
    out = generate(st.roll, st.content, nullptr, {}, salt, &st.harmony);
    return true;
}

// ---- The tab ----

inline void draw(ofxOceanodeTimelinePianoToolContext& context) {
    auto& lane = context.lane;
    State st = load(lane);
    auto& roll = st.roll;
    auto& t = roll.track;
    namespace theory = ofxOceanodeTimelineHarmonyTheory;

    if(!st.on) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("The roll's notes become a euclidean pattern (one EuclideanBox track): hits spread over steps, "
                            "accents, long notes, a walk over the scale. The controls change it live, while it plays.");
        ImGui::PopTextWrapPos();
        const auto other = otherToolOn(lane);
        ImGui::BeginDisabled(!other.empty());
        if(ImGui::Button("Generate this roll", ImVec2(-FLT_MIN, 0.0f))) {
            st.on = true;
            render(st, context);
            store(lane, st);
        }
        ImGui::EndDisabled();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(other.empty() ? "Replaces the roll's notes with the pattern (one undo step).\nFreeze keeps the notes as ordinary notes."
                                            : "The %s writes this roll's notes: switch it off first.", other.c_str());
        return;
    }

    bool changed = false;
    if(ImGui::Button("Freeze to notes")) { forget(lane); return; }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the notes as ordinary notes and lets go of the pattern's settings");
    ImGui::SameLine();
    const bool handEdited = hashNotes(lane.pianoNotes) != st.rendered;
    if(handEdited) ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.3f, 1.0f), "Notes changed by hand: a control writes the pattern over them");
    else ImGui::TextDisabled("%d notes", (int)lane.pianoNotes.size());

    const float labelWidth = ImGui::CalcTextSize("Accent level").x + ImGui::GetStyle().ItemSpacing.x;
    auto row = [&](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    auto tip = [](const char* text) { if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text); };
    // hits / length / rotation of a euclidean rule, on one row
    auto rule = [&](const char* label, const char* id, int& hits, int& len, int& rotate, int maxLen, const char* help) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelWidth);
        const float w = (ImGui::GetContentRegionAvail().x - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
        ImGui::PushID(id);
        ImGui::SetNextItemWidth(w);
        if(ImGui::DragInt("##hits", &hits, 0.1f, 0, len, "%d hits")) changed = true;
        tip(help);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(w);
        if(ImGui::DragInt("##len", &len, 0.1f, 1, maxLen, "of %d")) changed = true;
        tip("The rule's length");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if(ImGui::DragInt("##rotate", &rotate, 0.1f, 0, maxLen - 1, "rot %d")) changed = true;
        tip("Turns it by this many");
        ImGui::PopID();
    };
    auto combo = [&](const char* label, const char* id, int& value, const std::vector<std::string>& names, const char* help) {
        row(label);
        value = std::clamp(value, 0, (int)names.size() - 1);
        if(ImGui::BeginCombo(id, names[value].c_str())) {
            for(int i = 0; i < (int)names.size(); ++i)
                if(ImGui::Selectable(names[i].c_str(), i == value)) { value = i; changed = true; }
            ImGui::EndCombo();
        }
        tip(help);
    };
    auto sliderF = [&](const char* label, const char* id, float& v, float lo, float hi, const char* fmt, const char* help) {
        row(label);
        if(ImGui::SliderFloat(id, &v, lo, hi, fmt)) { v = std::clamp(v, lo, hi); changed = true; }
        tip(help);
    };
    auto sliderI = [&](const char* label, const char* id, int& v, int lo, int hi, const char* fmt, const char* help) {
        row(label);
        if(ImGui::SliderInt(id, &v, lo, hi, fmt)) { v = std::clamp(v, lo, hi); changed = true; }
        tip(help);
    };
    auto check = [&](const char* label, bool& v, const char* help) {
        if(ImGui::Checkbox(label, &v)) changed = true;
        tip(help);
    };

    ImGui::SeparatorText("Pattern");
    rule("Hits", "pattern", t.hits, t.steps, t.rotate, eucbox::MAX_STEPS, "Hits spread over the steps as evenly as possible");
    combo("Step", "##eucStep", t.division, eucbox::divisionLabels(), "One step's length");
    sliderF("Swing", "##eucSwing", t.swing, 0.0f, 0.9f, "%.2f", "Delays every second step by this part of a step");
    sliderF("Chance", "##eucChance", t.chance, 0.0f, 1.0f, "%.2f",
            "The chance each hit plays. With a seed: the same hits in every repeat.\nSeed 0: each note's own chance, rolled in every repeat.");

    ImGui::SeparatorText("Accents and lengths");
    rule("Accents", "accents", t.accents, t.accLen, t.accRotate, eucbox::MAX_STEPS, "Accented hits: a euclidean rule of their own");
    check("By hit##eucAccBy", t.accByHit, "The accent rule counts hits (off: steps)");
    sliderF("Level", "##eucLevel", t.level, 0.01f, 1.0f, "%.2f", "Velocity of the hits without accent");
    sliderF("Accent level", "##eucAccLevel", t.accLevel, 0.01f, 1.0f, "%.2f", "Velocity of the accented hits");
    rule("Long hits", "long", t.longHits, t.longLen, t.longRotate, eucbox::MAX_STEPS, "Long hits: a euclidean rule of their own");
    check("By hit##eucLongBy", t.longByHit, "The long rule counts hits (off: steps)");
    sliderF("Length", "##eucGate", t.gate, 0.05f, 4.0f, "%.2f steps", "How long a hit lasts");
    sliderF("Long length", "##eucLongGate", t.longGate, 0.05f, 8.0f, "%.2f steps", "How long a long hit lasts");

    ImGui::SeparatorText("Pitch");
    {
        // The Harmony track's scale or chord tones, or a named scale from Root
        std::vector<std::string> scales = {"Harmony track: scale", "Harmony track: chord tones"};
        for(const auto& type : theory::scaleTypes()) scales.push_back(type.name);
        int index = roll.scaleMode;
        if(roll.scaleMode == eucroll::SCALE_NAMED) {
            index = 2;
            for(size_t i = 0; i < theory::scaleTypes().size(); ++i) if(roll.scaleName == theory::scaleTypes()[i].name) index = 2 + (int)i;
        }
        const int before = index;
        combo("Scale", "##eucScale", index, scales,
              "Where the walk's degrees come from: the scale (or the chord's tones) sounding on the Harmony track\n"
              "under each note, in Root's octave; or a named scale counted from Root.");
        if(index != before) {
            roll.scaleMode = std::min(index, 2);
            if(index >= 2) roll.scaleName = theory::scaleTypes()[index - 2].name;
        }
        if(roll.scaleMode != eucroll::SCALE_NAMED && !readsHarmony(roll, context.harmony))
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "The Harmony track is empty: %s from Root plays.", roll.scaleName.c_str());
    }
    {
        int root = (int)std::lround(t.root);
        static const char* const names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        char format[24];
        std::snprintf(format, sizeof(format), "%s%d (%%d)", names[((root % 12) + 12) % 12], root / 12 - 1);
        row("Root");
        if(ImGui::SliderInt("##eucRoot", &root, 0, 127, format)) { t.root = (float)std::clamp(root, 0, 127); changed = true; }
        tip("The first degree's note. Following the Harmony track: only its octave counts.");
    }
    combo("Advance", "##eucAdvance", t.pitchAdvance, eucbox::advanceNames(), "When the pitch moves on: never, or every step, hit or accent");
    ImGui::BeginDisabled(t.pitchAdvance == eucbox::ADV_OFF);
    sliderI("Interval", "##eucInterval", t.interval, -12, 12, "%d degrees", "How many degrees it moves each time (negative: down)");
    sliderI("Range", "##eucRange", t.range, 1, 32, "%d degrees", "It stays within this many degrees");
    check("Bounce##eucBounce", t.bounce, "At the end of the range it turns back (off: it starts again)");
    combo("Reset", "##eucReset", t.pitchReset, eucbox::resetNames(), "Where the walk starts again");
    ImGui::EndDisabled();
    sliderI("Octave", "##eucOctave", t.octave, -4, 4, "%d", "Octaves up or down");

    ImGui::SeparatorText("Randomize");
    {
        row("Every");
        const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        ImGui::SetNextItemWidth(w);
        if(ImGui::DragInt("##eucEvery", &t.every, 0.1f, 1, 64, "%d")) changed = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        t.unit = std::clamp(t.unit, 0, 3);
        if(ImGui::BeginCombo("##eucUnit", eucbox::unitNames()[t.unit].c_str())) {
            for(int i = 0; i < 4; ++i) if(ImGui::Selectable(eucbox::unitNames()[i].c_str(), i == t.unit)) { t.unit = i; changed = true; }
            ImGui::EndCombo();
        }
        tip("A period: every so many cycles, bars (of 4 beats), beats or steps, the ticked values are drawn again");
        sliderF("Draw chance", "##eucRndChance", t.rndChance, 0.0f, 1.0f, "%.2f", "The chance a period draws (else the values above play)");
        auto ranged = [&](const char* label, bool& on, int* lo, int* hi, int limit, const char* help) {
            ImGui::PushID(label);
            if(ImGui::Checkbox(label, &on)) changed = true;
            tip(help);
            if(lo != nullptr && on) {
                ImGui::SameLine(labelWidth);
                const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
                ImGui::SetNextItemWidth(half);
                if(ImGui::DragInt("##lo", lo, 0.1f, 0, limit, "from %d")) changed = true;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(-FLT_MIN);
                if(ImGui::DragInt("##hi", hi, 0.1f, 0, limit, "to %d")) changed = true;
            }
            ImGui::PopID();
        };
        ranged("Hits", t.rndHits, &t.hitsMin, &t.hitsMax, eucbox::MAX_STEPS, "New Hits each period, within the range");
        ranged("Steps", t.rndSteps, &t.stepsMin, &t.stepsMax, eucbox::MAX_STEPS, "New Steps each period, within the range");
        ranged("Rotate", t.rndRotate, nullptr, nullptr, 0, "A new rotation each period");
        ranged("Accents", t.rndAccents, &t.accMin, &t.accMax, eucbox::MAX_STEPS, "New Accents each period, within the range");
        ranged("Accent rotate", t.rndAccRotate, nullptr, nullptr, 0, "A new accent rotation each period");
        ranged("Long hits", t.rndLong, &t.longMin, &t.longMax, eucbox::MAX_STEPS, "New Long hits each period, within the range");
        ranged("Long rotate", t.rndLongRotate, nullptr, nullptr, 0, "A new long rotation each period");
        check("Restart each period##eucRestart", t.restart, "The pattern starts again at every period (else it runs on)");
    }

    ImGui::Separator();
    {
        const float button = ImGui::CalcTextSize("New take").x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
        row("Seed");
        ImGui::SetNextItemWidth(-button);
        if(ImGui::DragInt("##eucSeed", &roll.seed, 1.0f, 0, 99999, roll.seed == 0 ? "0 (new draws)" : "%d")) { roll.seed = std::clamp(roll.seed, 0, 99999); changed = true; }
        tip("Above 0: every random choice comes from it, so each repeat and each render play the same.\n"
            "0: no seed. Chance is rolled per note in every repeat, and what is ticked under Randomize is drawn again in every repeat.");
        ImGui::SameLine();
        if(ImGui::Button("New take##eucTake")) {
            static std::mt19937_64 generator{std::random_device{}()};
            if(roll.seed == 0) st.take = generator() | 1ULL;
            else roll.seed = std::uniform_int_distribution<int>(1, 99999)(generator);
            changed = true;
        }
        tip("Another take: a new seed, or with seed 0 new draws for the notes shown");
        if(roll.rollsPerRepeat()) ImGui::TextDisabled("Each repeat draws again: the roll shows one take.");
    }

    if(changed) {
        render(st, context);
        store(lane, st);
    }
}

// Once, when the addon registers its nodes
inline void registerTool() {
    ofxOceanodeTimelinePianoTool tool;
    tool.name = kKey;
    tool.tab = "Euclid";
    tool.description = "The roll's notes as a euclidean pattern (one EuclideanBox track): hits over steps, accents, long notes, a walk over the scale.";
    tool.draw = [](ofxOceanodeTimelinePianoToolContext& context) { draw(context); };
    tool.refresh = [](ofxOceanodeTimelinePianoToolContext& context) { refresh(context); };
    tool.stale = [](ofxOceanodeTimelinePianoToolContext& context) { return stale(context); };
    tool.rerolls = [](const ofxOceanodeTimelineLane& lane) { return rerolls(lane); };
    tool.repeatNotes = [](const ofxOceanodeTimelineLane& lane, uint64_t salt, std::vector<ofxOceanodeTimelinePianoNote>& out) {
        return repeatNotes(lane, salt, out);
    };
    ofxOceanodeTimelineRegisterPianoTool(std::move(tool));
}

}  // namespace scPianoRollEuclidean

#else

namespace scPianoRollEuclidean { inline void registerTool() {} }

#endif
