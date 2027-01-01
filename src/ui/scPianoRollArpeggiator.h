//
//  scPianoRollArpeggiator.h
//  ofxOceanodeSuperCollider
//
//  The timeline piano roll's Arpeggiator, in the roll's "Arp" tab
//  (ofxOceanodeTimelinePianoTool): the roll's notes become the arpeggio of the
//  chords drawn in it, as ordinary notes
//  (nodes/boxSynths/arpeggiatorBox/scArpeggiatorNotes.h, on the
//  ArpeggiatorBox engine).
//
//  It lives in the lane (ofxOceanodeTimelineLane::pianoToolState): while it
//  is on, the lane keeps the chords and the settings, saved with the clip,
//  and its notes are always their arpeggio. Every control writes them again,
//  so while the timeline plays the change is heard at once, as any edit of
//  the roll. Edit chords shows the chords in the roll to change them; Bake
//  keeps the notes and lets go of the chords; Off puts the chords back. One
//  undo step per gesture, like any edit in the roll.
//

#pragma once

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimelineModel.h"   // (the data and the tool hooks: no manager)
#include "ofxOceanodeTimelineHarmony.h"   // (the harmony track's chords, read as data)
#include "imgui.h"
#include "../nodes/boxSynths/arpeggiatorBox/scArpeggiatorNotes.h"
#include <random>
#include <cstring>
#include <functional>

namespace scPianoRollArpeggiator {

constexpr const char* kKey = "Arpeggiator";

// What the lane keeps while the arpeggio is on
struct State {
    arpbox::RollSettings settings;
    int rate = 0;                                           // 0: the lane's grid
    bool on = false;
    bool editing = false;                                   // the roll shows the chords
    std::vector<ofxOceanodeTimelinePianoNote> chords;       // (files before: the chords; now the lane's pianoSourceNotes)
    uint64_t rendered = 0;                                  // the notes it wrote last (hash)
    uint64_t inputs = 0;                                    // what they were written from (hash)
    int outside = 0;                                        // (not kept) notes left out of the roll's range
    // Chords from the timeline's Harmony track: the lane's chord notes only
    // set the register (each, the chord sounding there in the octave from
    // it); harmonyChords are those chords, as last derived.
    bool fromHarmony = false;
    std::vector<ofxOceanodeTimelinePianoNote> harmonyChords;
};

inline uint64_t hashNotes(const std::vector<ofxOceanodeTimelinePianoNote>& notes) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    for(const auto& n : notes) {
        mix(static_cast<uint64_t>(std::llround(n.startBeat * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(n.durationBeats * 96000.0)));
        mix(static_cast<uint64_t>(n.pitch));
        mix(static_cast<uint64_t>(std::llround(n.velocity * 10000.0f)));
        // A chance set by hand counts as an edit. Only when it is not the
        // default, so the hashes saved in clips before this still match.
        if(n.probability != 1.0f) mix(0x9e3779b97f4a7c15ULL ^ static_cast<uint64_t>(std::llround(n.probability * 10000.0f)));
    }
    return h;
}

inline ofJson notesToJson(const std::vector<ofxOceanodeTimelinePianoNote>& notes) {
    ofJson json = ofJson::array();
    for(const auto& n : notes) json.push_back({n.startBeat, n.durationBeats, n.pitch, n.velocity});
    return json;
}
inline std::vector<ofxOceanodeTimelinePianoNote> notesFromJson(const ofJson& json) {
    std::vector<ofxOceanodeTimelinePianoNote> notes;
    if(!json.is_array()) return notes;
    for(const auto& j : json) {
        if(!j.is_array() || j.size() < 4) continue;
        ofxOceanodeTimelinePianoNote n;
        n.startBeat = j[0].get<double>();
        n.durationBeats = j[1].get<double>();
        n.pitch = j[2].get<int>();
        n.velocity = j[3].get<float>();
        notes.push_back(n);
    }
    return notes;
}

// The settings, by name (a field missing keeps its default)
#define SC_ARP_FIELDS(X) X(pulseLen) X(pulseHits) X(pulseRotate) X(stepChance) X(swing) X(order) X(octaves) \
    X(restart) X(cycle) X(polyphony) X(interval) X(noteChance) X(strum) X(octaveChance) X(octaveRange) X(gate) \
    X(gateRandom) X(velocity) X(velocityRandom) X(accentLen) X(accentHits) X(accentRotate) X(accentStrength) \
    X(humanize) X(bass) X(bassEvery) X(bassOctave) X(bassVelocity) X(seed) X(reroll)
inline State load(const ofxOceanodeTimelineLane& lane) {
    State st;
    if(!lane.pianoToolState.is_object() || !lane.pianoToolState.contains(kKey)) return st;
    const auto& j = lane.pianoToolState[kKey];
    if(!j.is_object()) return st;
    st.on = j.value("on", false);
    st.editing = j.value("editing", false);
    st.rate = j.value("rate", 0);
    st.rendered = j.value("rendered", uint64_t(0));
    st.inputs = j.value("inputs", uint64_t(0));
    st.fromHarmony = j.value("fromHarmony", false);
    if(j.contains("harmonyChords")) st.harmonyChords = notesFromJson(j["harmonyChords"]);
    if(j.contains("chords")) st.chords = notesFromJson(j["chords"]);
    if(j.contains("settings") && j["settings"].is_object()) {
        const auto& in = j["settings"];
        auto& s = st.settings;
#define SC_ARP_READ(f) s.f = in.value(#f, s.f);
        SC_ARP_FIELDS(SC_ARP_READ)
#undef SC_ARP_READ
    }
    return st;
}
inline void store(ofxOceanodeTimelineLane& lane, const State& st) {
    ofJson settings = ofJson::object();
    const auto& s = st.settings;
#define SC_ARP_WRITE(f) settings[#f] = s.f;
    SC_ARP_FIELDS(SC_ARP_WRITE)
#undef SC_ARP_WRITE
    if(!lane.pianoToolState.is_object()) lane.pianoToolState = ofJson::object();
    lane.pianoToolState[kKey] = {{"on", st.on}, {"editing", st.editing}, {"rate", st.rate}, {"rendered", st.rendered},
                                 {"inputs", st.inputs}, {"settings", settings}};
    if(st.fromHarmony) {
        lane.pianoToolState[kKey]["fromHarmony"] = true;
        lane.pianoToolState[kKey]["harmonyChords"] = notesToJson(st.harmonyChords);   // (as load reads them)
    }
}
inline void forget(ofxOceanodeTimelineLane& lane) {
    if(lane.pianoToolState.is_object()) lane.pianoToolState.erase(kKey);
    if(lane.pianoToolState.is_object() && lane.pianoToolState.empty()) lane.pianoToolState = ofJson();
}

struct Rate { const char* label; double beats; };
inline const std::vector<Rate>& rates() {
    static const std::vector<Rate> r = {{"Lane grid", 0.0}, {"Quarter", 1.0}, {"QuarterT", 2.0 / 3.0}, {"8th", 0.5}, {"8thD", 0.75},
        {"8thT", 1.0 / 3.0}, {"16th", 0.25}, {"16thD", 0.375}, {"16thT", 1.0 / 6.0}, {"32nd", 0.125}, {"32ndT", 1.0 / 12.0}, {"64th", 0.0625}};
    return r;
}

// The controls a clip can automate (a curve over the roll, read per step:
// see arpbox::arpeggiate). Their curves are the lane's pianoToolCurves "arp.<field>".
struct Automatable {
    const char* field;
    const char* label;
    float low, high;
    float arpbox::RollSettings::* real = nullptr;
    int arpbox::RollSettings::* whole = nullptr;
};
inline const std::vector<Automatable>& automatable() {
    using S = arpbox::RollSettings;
    static const std::vector<Automatable> list = {
        {"gate", "Length", 0.05f, 8.0f, &S::gate}, {"gateRandom", "Len random", 0.0f, 4.0f, &S::gateRandom},
        {"velocity", "Velocity", 0.0f, 1.0f, &S::velocity}, {"velocityRandom", "Vel random", 0.0f, 1.0f, &S::velocityRandom},
        {"noteChance", "Note chance", 0.0f, 1.0f, &S::noteChance}, {"polyphony", "Polyphony", 1.0f, 8.0f, nullptr, &S::polyphony},
        {"interval", "Interval", 1.0f, 8.0f, nullptr, &S::interval}, {"strum", "Strum", 0.0f, 1.0f, &S::strum},
        {"octaveChance", "Octave jump", 0.0f, 1.0f, &S::octaveChance}, {"octaveRange", "Jump range", 1.0f, 4.0f, nullptr, &S::octaveRange},
        {"accentStrength", "Accent", -1.0f, 1.0f, &S::accentStrength}, {"humanize", "Humanize", 0.0f, 0.5f, &S::humanize},
        {"bassVelocity", "Bass velocity", 0.0f, 1.0f, &S::bassVelocity}};
    return list;
}
inline std::string curveKey(const char* field) { return std::string("arp.") + field; }
inline const Automatable* automatableField(const char* field) {
    for(const auto& a : automatable()) if(std::strcmp(a.field, field) == 0) return &a;
    return nullptr;
}
inline float settingValue(const arpbox::RollSettings& s, const Automatable& a) {
    return a.real != nullptr ? s.*(a.real) : static_cast<float>(s.*(a.whole));
}
inline void setSetting(arpbox::RollSettings& s, const Automatable& a, float value) {
    if(a.real != nullptr) s.*(a.real) = value;
    else s.*(a.whole) = static_cast<int>(std::lround(value));
}
inline void forgetCurves(ofxOceanodeTimelineLane& lane) {
    for(const auto& a : automatable()) ofxOceanodeTimelineRemovePianoToolCurve(lane, curveKey(a.field));
}

// The chords' arpeggio, as the lane's notes
inline std::vector<ofxOceanodeTimelinePianoNote> generate(const State& st, const ofxOceanodeTimelineLane& lane, int* outside = nullptr) {
    std::vector<arpbox::RollNote> chords;
    for(const auto& note : st.fromHarmony ? st.harmonyChords : lane.pianoSourceNotes)
        chords.push_back({note.startBeat, note.durationBeats, note.pitch, note.velocity});
    arpbox::RollSettings s = st.settings;
    const double chosen = rates()[std::clamp(st.rate, 0, (int)rates().size() - 1)].beats;
    s.stepBeats = chosen > 0.0 ? chosen : (lane.beatsPerStep > 0.0 ? lane.beatsPerStep : 0.25);
    s.mono = lane.pianoMonophonic;
    // Every note it makes (octaves up, the bass down): the roll widens to
    // show them (render), none is left out for being outside its range.
    s.low = 0;
    s.high = 127;
    // The clip's curves, per step.
    std::vector<std::pair<const Automatable*, const ofxOceanodeTimelineLane*>> curves;
    for(const auto& a : automatable())
        if(const auto* curve = ofxOceanodeTimelinePianoToolCurve(lane, curveKey(a.field)); curve != nullptr && !curve->curvePoints.empty())
            curves.emplace_back(&a, curve);
    std::function<void(double, arpbox::RollSettings&)> at;
    if(!curves.empty())
        at = [&curves](double beat, arpbox::RollSettings& here) {
            for(const auto& [a, curve] : curves) setSetting(here, *a, ofxOceanodeTimelinePianoToolCurveAt(*curve, beat));
        };
    std::vector<ofxOceanodeTimelinePianoNote> out;
    for(const auto& n : arpbox::arpeggiate(chords, s, outside, at)) {
        ofxOceanodeTimelinePianoNote note;
        note.startBeat = n.start;
        note.durationBeats = n.dur;
        note.pitch = n.pitch;
        note.velocity = n.vel;
        out.push_back(note);
    }
    return out;
}
// What the arpeggio is written from: the chords, the settings, the curves and
// the lane's grid, mono and range (a change to any: written again).
// (The settings are left out: they change only from the tab, which writes the
// notes again itself. This runs every frame the roll draws: no JSON in it.)
inline uint64_t hashInputs(const State&, const ofxOceanodeTimelineLane& lane) {
    uint64_t h = hashNotes(lane.pianoSourceNotes);
    auto mix = [&h](uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2); };
    mix(static_cast<uint64_t>(std::llround(lane.beatsPerStep * 96000.0)));
    mix(lane.pianoMonophonic ? 1 : 0);
    for(const auto& curve : lane.pianoToolCurves) {
        mix(std::hash<std::string>{}(curve.id + curve.curveInterpolation));
        for(const auto& point : curve.curvePoints) {
            mix(static_cast<uint64_t>(std::llround(point.beat * 96000.0)));
            mix(static_cast<uint64_t>(std::llround(point.value * 100000.0)));
        }
        for(const auto& tension : curve.curveTensions)
            mix(static_cast<uint64_t>(std::llround(tension.inflection * 10000.0)) * 7 + static_cast<uint64_t>(std::llround(tension.steepness * 10000.0)));
    }
    return h;
}
// Chords from the Harmony track: under each chord note of the lane (a
// register marker), the chords sounding over its time, each in the octave
// from it (its lowest the marker's pitch or the next chord tone above).
inline std::vector<ofxOceanodeTimelinePianoNote> harmonyChordsFor(const ofxOceanodeTimelineLane& lane,
                                                                  const ofxOceanodeTimelinePianoToolContext& context) {
    std::vector<ofxOceanodeTimelinePianoNote> out;
    if(context.harmony == nullptr || !context.toTimeline) return out;
    namespace theory = ofxOceanodeTimelineHarmonyTheory;
    // Timeline beats per beat of the notes (a stretched clip): what is found
    // on the timeline goes back into the notes' beats.
    const double perBeat = std::max(1e-6, context.toTimeline(1.0) - context.toTimeline(0.0));
    for(const auto& marker : lane.pianoSourceNotes) {
        const double from = context.toTimeline(marker.startBeat), to = context.toTimeline(marker.startBeat + marker.durationBeats);
        for(const auto& chord : context.harmony->chords) {
            const double a = std::max(from, chord.beat), b = std::min(to, chord.beat + chord.length);
            if(b <= a + 1e-6) continue;
            const auto c = theory::toChord(chord);
            for(int p : c.pcs()) {
                ofxOceanodeTimelinePianoNote note;
                note.startBeat = marker.startBeat + (a - from) / perBeat;
                note.durationBeats = (b - a) / perBeat;
                note.pitch = marker.pitch + harmonybox::pc(p - marker.pitch);
                note.velocity = marker.velocity;
                out.push_back(note);
            }
        }
    }
    return out;
}
inline uint64_t hashHarmony(const ofxOceanodeTimelinePianoToolContext* context) {
    if(context == nullptr || context->harmony == nullptr) return 0;
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2); };
    for(const auto& chord : context->harmony->chords) {
        mix(static_cast<uint64_t>(std::llround(chord.beat * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(chord.length * 96000.0)));
        mix(static_cast<uint64_t>(chord.root * 31 + chord.bass + 7));
        for(int v : chord.intervals) mix(static_cast<uint64_t>(v + 101));
        if(chord.scale) mix(0x5ca1eULL);   // (a scale's stack is not its steps)
    }
    // (Where the clip sits: the same chords fall elsewhere when it moves.)
    if(context->toTimeline) {
        mix(static_cast<uint64_t>(std::llround(context->toTimeline(0.0) * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(context->toTimeline(1.0) * 96000.0)));   // (its stretch)
    }
    return h;
}

// The lane's notes become the arpeggio
inline void render(State& st, ofxOceanodeTimelineLane& lane, const ofxOceanodeTimelinePianoToolContext* context = nullptr) {
    if(st.fromHarmony && context != nullptr) st.harmonyChords = harmonyChordsFor(lane, *context);
    lane.pianoNotes = generate(st, lane, &st.outside);
    // The roll's range takes in every note written (it never shrinks here).
    for(const auto& note : lane.pianoNotes) {
        lane.pianoLowPitch = std::min(lane.pianoLowPitch, note.pitch);
        lane.pianoHighPitch = std::max(lane.pianoHighPitch, note.pitch);
    }
    st.rendered = hashNotes(lane.pianoNotes);
    st.inputs = hashInputs(st, lane) ^ (st.fromHarmony ? hashHarmony(context) : 0);
}
// A file from before kept the chords in the tool's state: now the lane's.
inline void adoptChords(ofxOceanodeTimelineLane& lane, State& st) {
    if(!st.on || st.chords.empty()) return;
    if(lane.pianoSourceNotes.empty()) lane.pianoSourceNotes = st.chords;
    st.chords.clear();
    store(lane, st);
}
// Each time the roll draws the lane: written again when what it comes from
// changed (a curve dragged, the chords moved with the clip...), never over
// notes edited by hand nor while the chords are being edited.
inline void refresh(ofxOceanodeTimelinePianoToolContext& context) {
    auto& lane = context.lane;
    if(!lane.pianoToolState.is_object()) return;
    const auto found = lane.pianoToolState.find(kKey);
    if(found == lane.pianoToolState.end() || !found->is_object()) return;
    const auto& j = *found;
    // Settings written from outside (the composition assistant: {"on": true,
    // "pending": true, "settings": {...}}): the notes there are the chords,
    // and the arpeggio is written now. Values of another type than the
    // setting's, and names that are none, are left out (listed in "unknown").
    if(j.value("pending", false)) {
        ofJson clean = ofJson::object();
        std::vector<std::string> unknown;
        State defaults;
        ofJson known = ofJson::object();
        {
            const auto& s = defaults.settings;
#define SC_ARP_KNOWN(f) known[#f] = s.f;
            SC_ARP_FIELDS(SC_ARP_KNOWN)
#undef SC_ARP_KNOWN
        }
        if(j.contains("settings") && j["settings"].is_object())
            for(auto it = j["settings"].begin(); it != j["settings"].end(); ++it) {
                if(it.key() == "rate" || it.key() == "fromHarmony") continue;
                if(!known.contains(it.key())) { unknown.push_back(it.key()); continue; }
                const auto& like = known[it.key()];
                ofJson value = it.value();
                if(value.is_boolean() && like.is_number()) value = value.get<bool>() ? 1 : 0;
                if(value.is_number() && like.is_boolean()) value = value.get<double>() != 0.0;
                if(value.is_number() && like.is_number_integer()) value = static_cast<long long>(std::llround(value.get<double>()));
                if((like.is_boolean() && value.is_boolean()) || (like.is_number() && value.is_number())) clean[it.key()] = value;
                else unknown.push_back(it.key());
            }
        ofJson outside = j.contains("settings") && j["settings"].is_object() ? j["settings"] : ofJson::object();
        const bool wasOn = j.value("rendered", uint64_t(0)) != 0 && !lane.pianoSourceNotes.empty();
        lane.pianoToolState[kKey]["settings"] = clean;
        State st = load(lane);
        st.on = true;
        if(outside.contains("rate") && outside["rate"].is_number()) st.rate = std::clamp(static_cast<int>(std::llround(outside["rate"].get<double>())), 0, static_cast<int>(rates().size()) - 1);
        if(outside.contains("fromHarmony")) st.fromHarmony = outside["fromHarmony"].is_boolean() ? outside["fromHarmony"].get<bool>()
                                                             : outside["fromHarmony"].is_number() && outside["fromHarmony"].get<double>() != 0.0;
        if(!wasOn) lane.pianoSourceNotes = lane.pianoNotes;   // (the notes drawn are its chords)
        if(lane.pianoToolState.is_object()) lane.pianoToolState.erase("Euclidean");
        render(st, lane, &context);
        store(lane, st);
        if(!unknown.empty()) lane.pianoToolState[kKey]["unknown"] = unknown;
        return;
    }
    // (The flags only, read in place; the whole state only to write again.)
    if(!j.value("on", false) || j.value("editing", false)) return;
    if(j.contains("chords")) {   // a file from before: once
        State st = load(lane);
        adoptChords(lane, st);
    }
    if(hashNotes(lane.pianoNotes) != j.value("rendered", uint64_t(0))) return;
    State none;
    const uint64_t harmony = j.value("fromHarmony", false) ? hashHarmony(&context) : 0;
    if((hashInputs(none, lane) ^ harmony) == j.value("inputs", uint64_t(0))) return;
    State st = load(lane);
    render(st, lane, &context);
    store(lane, st);
}

// Whether refresh would write now: its checks, without writing.
inline bool stale(ofxOceanodeTimelinePianoToolContext& context) {
    auto& lane = context.lane;
    if(!lane.pianoToolState.is_object()) return false;
    const auto found = lane.pianoToolState.find(kKey);
    if(found == lane.pianoToolState.end() || !found->is_object()) return false;
    const auto& j = *found;
    if(j.value("pending", false)) return true;
    if(!j.value("on", false) || j.value("editing", false)) return false;
    if(j.contains("chords")) return true;
    if(hashNotes(lane.pianoNotes) != j.value("rendered", uint64_t(0))) return false;
    State none;
    const uint64_t harmony = j.value("fromHarmony", false) ? hashHarmony(&context) : 0;
    return (hashInputs(none, lane) ^ harmony) != j.value("inputs", uint64_t(0));
}

inline void draw(ofxOceanodeTimelinePianoToolContext& context) {
    auto& lane = context.lane;
    State st = load(lane);
    adoptChords(lane, st);
    auto& s = st.settings;
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;

    if(!st.on) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Draw chords in the roll, then arpeggiate: its notes become their arpeggio, "
                            "and the controls change it live, while it plays.");
        ImGui::PopTextWrapPos();
        ImGui::BeginDisabled(lane.pianoNotes.empty());
        if(ImGui::Button("Arpeggiate this roll", ImVec2(-FLT_MIN, 0.0f))) {
            lane.pianoSourceNotes = lane.pianoNotes;
            // (Another generator's pattern, the Euclid tab's: its notes are these chords now.)
            if(lane.pianoToolState.is_object()) lane.pianoToolState.erase("Euclidean");
            st.on = true;
            render(st, lane, &context);
            store(lane, st);
        }
        ImGui::EndDisabled();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Its notes are the chords: notes sounding together are a chord, and the chords may change along the way.\n"
                              "Edit chords brings them back to change them; Off puts them back for good.");
        return;
    }
    if(st.editing) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(0.95f, 0.8f, 0.4f, 1.0f), "Editing the chords: the roll shows them. Done arpeggiates them again.");
        ImGui::PopTextWrapPos();
        if(ImGui::Button("Done editing chords", ImVec2(-FLT_MIN, 0.0f))) {
            lane.pianoSourceNotes = lane.pianoNotes;
            st.editing = false;
            render(st, lane, &context);
            store(lane, st);
        }
        return;
    }
    if(ImGui::Button("Edit chords", ImVec2(half, 0.0f))) {
        lane.pianoNotes = lane.pianoSourceNotes;
        st.editing = true;
        store(lane, st);
        return;
    }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("The roll shows the chords to change them; Done arpeggiates them again");
    ImGui::SameLine();
    const float third = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if(ImGui::Button("Bake", ImVec2(third, 0.0f))) {
        lane.pianoSourceNotes.clear();
        forgetCurves(lane);
        forget(lane);
        return;
    }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the notes as they are and lets go of the chords: the arpeggio becomes ordinary notes");
    ImGui::SameLine();
    if(ImGui::Button("Off", ImVec2(-FLT_MIN, 0.0f))) {
        lane.pianoNotes = lane.pianoSourceNotes;
        lane.pianoSourceNotes.clear();
        forgetCurves(lane);
        forget(lane);
        return;
    }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Puts the chords back in the roll");
    const bool handEdited = hashNotes(lane.pianoNotes) != st.rendered;
    if(handEdited) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(0.95f, 0.7f, 0.3f, 1.0f),
                           "Notes changed by hand: a control change writes the arpeggio over them (Bake keeps them).");
        ImGui::PopTextWrapPos();
    } else {
        ImGui::TextDisabled("%d notes from %d chord notes", (int)lane.pianoNotes.size(), (int)lane.pianoSourceNotes.size());
    }
    // Chords from the timeline's Harmony track: the drawn chords only say
    // where (and in which register) it plays.
    // (Shown while it is on even with no chords left, so it can be turned off.)
    if(st.fromHarmony || (context.harmony != nullptr && !context.harmony->chords.empty())) {
        bool fromHarmony = st.fromHarmony;
        if(ImGui::Checkbox("Chords from the Harmony track", &fromHarmony)) {
            st.fromHarmony = fromHarmony;
            render(st, lane, &context);
            store(lane, st);
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Each note drawn (Edit chords) marks where it plays and from which note up:\n"
                              "the chord sounding there on the Harmony track, in the octave from it.\nChange a chord and the arpeggio follows.\n"
                              "Another octave: Edit chords, drag those notes up or down, Done editing chords.");
        if(st.fromHarmony && lane.pianoNotes.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "No chords on the Harmony track under these notes: nothing to play.");
    }

    bool changed = false;
    const float labelWidth = ImGui::CalcTextSize("Vel random").x + ImGui::GetStyle().ItemSpacing.x;
    auto row = [&](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    auto tip = [](const char* text) { if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text); };
    auto sliderI = [&](const char* label, const char* id, int& v, int lo, int hi, const char* fmt, const char* help) {
        row(label);
        if(ImGui::SliderInt(id, &v, lo, hi, fmt)) { v = std::clamp(v, lo, hi); changed = true; }
        tip(help);
    };
    auto percent = [&](const char* label, const char* id, float& v, const char* help, const char* zero = nullptr) {
        row(label);
        float value = v * 100.0f;
        if(ImGui::SliderFloat(id, &value, 0.0f, 100.0f, zero && value <= 0.0f ? zero : "%.0f%%")) {
            v = std::clamp(std::round(value) / 100.0f, 0.0f, 1.0f);
            changed = true;
        }
        tip(help);
    };
    auto steps = [&](const char* label, const char* id, float& v, float lo, float hi, const char* help, const char* zero = nullptr) {
        row(label);
        if(ImGui::SliderFloat(id, &v, lo, hi, zero && v <= 0.0f ? zero : "%.2f steps")) { v = std::clamp(v, lo, hi); changed = true; }
        tip(help);
    };
    // Length / hits / rotation of a Euclidean pattern, on one row
    auto euclid = [&](const char* label, const char* id, int& len, int& hits, int& rotate, const char* help) {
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
        if(ImGui::DragInt("##len", &len, 0.1f, 1, 32, "of %d")) changed = true;
        tip("The pattern's length in steps");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if(ImGui::DragInt("##rotate", &rotate, 0.1f, 0, 31, "rot %d")) changed = true;
        tip("Rotates the pattern");
        ImGui::PopID();
        len = std::clamp(len, 1, 32); hits = std::clamp(hits, 0, len); rotate = std::clamp(rotate, 0, 31);
    };

    // An automatable control: right-click to give it a curve in this clip;
    // while it has one, the curve sets it (the button shows the curve).
    auto control = [&](const char* field, const std::function<void()>& widget) {
        const auto* a = automatableField(field);
        const std::string key = curveKey(field);
        const auto* curve = ofxOceanodeTimelinePianoToolCurve(lane, key);
        if(a != nullptr && curve != nullptr) {
            row(a->label);
            if(ImGui::Button((std::string("~ follows its curve##") + field).c_str(), ImVec2(-FLT_MIN, 0.0f))) context.showCurve = key;
            tip("This clip's curve sets it, step by step: click to edit the curve over the roll's PROB strip.\nRight-click: remove the curve.");
        } else widget();
        // (Opened by hand: a greyed-out control takes the right-click too.)
        const std::string menuId = std::string("##automate") + field;
        if(a != nullptr && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
            ImGui::OpenPopup(menuId.c_str());
        if(a != nullptr && ImGui::BeginPopup(menuId.c_str())) {
            if(curve == nullptr && ImGui::MenuItem("Automate in this clip")) {
                ofxOceanodeTimelineEnsurePianoToolCurve(lane, key, a->label, a->low, a->high, settingValue(s, *a), context.contentBeats);
                context.showCurve = key;
                changed = true;
            }
            if(curve != nullptr && ImGui::MenuItem("Edit its curve")) context.showCurve = key;
            if(curve != nullptr && ImGui::MenuItem("Remove its curve")) {
                ofxOceanodeTimelineRemovePianoToolCurve(lane, key);
                changed = true;
            }
            ImGui::EndPopup();
        }
    };

    // A control the whole pattern is laid out from (once per clip): its
    // right-click says so, rather than nothing happening.
    auto fixed = [&](const char* id) {
        const std::string menuId = std::string("##fixed") + id;
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
            ImGui::OpenPopup(menuId.c_str());
        if(ImGui::BeginPopup(menuId.c_str())) {
            ImGui::MenuItem("Automate in this clip", nullptr, false, false);
            ImGui::TextDisabled("It lays out the whole pattern, so it can't change step by step.\n"
                                "Length, velocity, chances, polyphony, strum, accent, humanize\n"
                                "and bass velocity can: right-click those.");
            ImGui::EndPopup();
        }
    };

    ImGui::SeparatorText("Rhythm");
    row("Rate");
    st.rate = std::clamp(st.rate, 0, (int)rates().size() - 1);
    if(ImGui::BeginCombo("##arpRate", rates()[st.rate].label)) {
        for(int i = 0; i < (int)rates().size(); i++)
            if(ImGui::Selectable(rates()[i].label, i == st.rate)) { st.rate = i; changed = true; }
        ImGui::EndCombo();
    }
    tip("A step's length. Steps count from the first chord's start.");
    fixed("rate");
    euclid("Pulses", "arpPulses", s.pulseLen, s.pulseHits, s.pulseRotate, "Steps that play, spread evenly over the length (all of them: every step)");
    fixed("pulses");
    percent("Step chance", "##arpStepChance", s.stepChance, "The chance each step plays");
    fixed("stepChance");
    steps("Swing", "##arpSwing", s.swing, 0.0f, 1.0f, "Every other step starts this late", "Off");
    fixed("swing");

    ImGui::SeparatorText("Pattern");
    row("Order");
    static const char* const orders[] = {"Up", "Down", "Up and down", "Down and up", "Random", "As played"};
    if(ImGui::BeginCombo("##arpOrder", orders[std::clamp(s.order, 0, 5)])) {
        for(int i = 0; i < 6; i++) if(ImGui::Selectable(orders[i], i == s.order)) { s.order = i; changed = true; }
        ImGui::EndCombo();
    }
    tip("The order the chord's notes play in. As played: the order they start in the roll.");
    fixed("order");
    sliderI("Octaves", "##arpOctaves", s.octaves, 1, 6, "%d", "The chord, then again this many octaves up");
    fixed("octaves");
    sliderI("Cycle", "##arpCycle", s.cycle, 0, 64, s.cycle <= 0 ? "Off" : "%d steps", "The pattern (and its accents) start again after this many steps");
    fixed("cycle");
    row("");
    if(ImGui::Checkbox("Restart with each chord", &s.restart)) changed = true;
    tip("Each chord starts the pattern again. Off: it runs on over the chord changes.");

    ImGui::SeparatorText("Voices");
    control("polyphony", [&]() {sliderI("Polyphony", "##arpPoly", s.polyphony, 1, 8, "%d", "Notes per step"); });
    ImGui::BeginDisabled(s.polyphony <= 1 && ofxOceanodeTimelinePianoToolCurve(lane, curveKey("polyphony")) == nullptr);
    control("interval", [&]() {sliderI("Interval", "##arpInterval", s.interval, 1, 8, "%d", "How many chord notes apart a step's notes are"); });
    control("strum", [&]() {steps("Strum", "##arpStrum", s.strum, 0.0f, 1.0f, "A step's notes start this far apart", "Off"); });
    ImGui::EndDisabled();
    control("noteChance", [&]() {percent("Note chance", "##arpNoteChance", s.noteChance, "The chance each note of a step plays"); });
    control("octaveChance", [&]() {percent("Octave jump", "##arpOctaveChance", s.octaveChance, "The chance a note plays octaves up", "Off"); });
    ImGui::BeginDisabled(s.octaveChance <= 0.0f && ofxOceanodeTimelinePianoToolCurve(lane, curveKey("octaveChance")) == nullptr);
    control("octaveRange", [&]() {sliderI("Jump range", "##arpOctaveRange", s.octaveRange, 1, 4, "up to %d oct", "How many octaves up it may go"); });
    ImGui::EndDisabled();

    ImGui::SeparatorText("Notes");
    control("gate", [&]() {steps("Length", "##arpGate", s.gate, 0.05f, 8.0f, "How long each note is (1: up to the next step)"); });
    control("gateRandom", [&]() {steps("Len random", "##arpGateRandom", s.gateRandom, 0.0f, 4.0f, "Each step's notes are up to this much longer", "Off"); });
    control("velocity", [&]() {percent("Velocity", "##arpVelocity", s.velocity, "Every note's velocity"); });
    control("velocityRandom", [&]() {percent("Vel random", "##arpVelocityRandom", s.velocityRandom, "Each note is up to this much louder", "Off"); });
    control("accentStrength", [&]() {
        float value = s.accentStrength * 100.0f;
        row("Accent");
        if(ImGui::SliderFloat("##arpAccent", &value, -100.0f, 100.0f, std::abs(value) < 0.5f ? "Off" : "%+.0f%%")) {
            s.accentStrength = std::clamp(std::round(value) / 100.0f, -1.0f, 1.0f);
            changed = true;
        }
        tip("Velocity added to the accented steps");
    });
    ImGui::BeginDisabled(std::abs(s.accentStrength) < 0.005f && ofxOceanodeTimelinePianoToolCurve(lane, curveKey("accentStrength")) == nullptr);
    euclid("Accents", "arpAccents", s.accentLen, s.accentHits, s.accentRotate, "Accented steps, spread evenly over the length (counted in played steps)");
    ImGui::EndDisabled();
    control("humanize", [&]() {steps("Humanize", "##arpHumanize", s.humanize, 0.0f, 0.5f, "Each note starts up to this late", "Off"); });

    ImGui::SeparatorText("Bass");
    row("");
    if(ImGui::Checkbox("Add the chord's lowest note", &s.bass)) changed = true;
    ImGui::BeginDisabled(!s.bass);
    sliderI("Every", "##arpBassEvery", s.bassEvery, 1, 32, "%d steps", "Which steps get a bass note");
    fixed("bassEvery");
    sliderI("Octave", "##arpBassOctave", s.bassOctave, -4, 0, "%d", "Octaves under the chord's lowest note");
    fixed("bassOctave");
    control("bassVelocity", [&]() {percent("Velocity", "##arpBassVelocity", s.bassVelocity, "The bass notes' velocity"); });
    ImGui::EndDisabled();

    ImGui::SeparatorText("Each loop");
    {
        // Which random choices are rolled again in every repeat of the clip
        // (a loop pass, a repeat of its content) instead of playing the same
        // take each time. The roll shows the take as written; while it plays,
        // the repeat under the playhead is outlined where it differs.
        struct Box { const char* label; int bit; bool active; const char* help; };
        const auto automated = [&](const char* field) { return ofxOceanodeTimelinePianoToolCurve(lane, curveKey(field)) != nullptr; };
        const Box boxes[] = {
            {"Order", arpbox::REROLL_ORDER, s.order == arpbox::ROLL_RANDOM, "Random order: a new order every loop (Order: Random)"},
            {"Octave jump", arpbox::REROLL_OCTAVE, s.octaveChance > 0.0f || automated("octaveChance"), "Which notes jump octaves up, new every loop"},
            {"Velocity", arpbox::REROLL_VELOCITY, s.velocityRandom > 0.0f || automated("velocityRandom"), "Vel random: new velocities every loop"},
            {"Length", arpbox::REROLL_LENGTH, s.gateRandom > 0.0f || automated("gateRandom"), "Len random: new lengths every loop"},
            {"Humanize", arpbox::REROLL_HUMANIZE, s.humanize > 0.0f || automated("humanize"), "Humanize: new timing every loop"},
        };
        const float column = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        int shown = 0;
        for(const auto& box : boxes) {
            if(shown++ % 2 == 1) ImGui::SameLine(column + ImGui::GetStyle().ItemSpacing.x);
            ImGui::BeginDisabled(!box.active);
            bool on = (s.reroll & box.bit) != 0;
            if(ImGui::Checkbox((std::string(box.label) + "##arpReroll").c_str(), &on)) {
                s.reroll = on ? (s.reroll | box.bit) : (s.reroll & ~box.bit);
                changed = true;
            }
            ImGui::EndDisabled();
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s.\nOff: every loop plays the same take (the one the roll shows).%s", box.help,
                                  box.active ? "" : "\n(Nothing to roll: that control is off.)");
        }
    }
    ImGui::Separator();
    {
        const float button = ImGui::CalcTextSize("New").x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Seed");
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(-button);
        if(ImGui::DragInt("##arpSeed", &s.seed, 1.0f, 0, 99999)) { s.seed = std::clamp(s.seed, 0, 99999); changed = true; }
        tip("Every random choice above (chances, Random order, jumps...). Change it for another take.");
        ImGui::SameLine();
        if(ImGui::Button("New##arpSeed")) {
            static std::mt19937 generator{std::random_device{}()};
            s.seed = std::uniform_int_distribution<int>(1, 99999)(generator);
            changed = true;
        }
    }

    // (The lane's grid, Mono and range, and the curves: refresh writes it
    // again when they change.)
    if(changed) {
        render(st, lane, &context);
        store(lane, st);
    }
}

// Whether the lane's arpeggio rolls some choices again in each repeat (asked
// as playback is laid out: the flags only, read in place)
inline bool rerolls(const ofxOceanodeTimelineLane& lane) {
    if(!lane.pianoToolState.is_object()) return false;
    const auto found = lane.pianoToolState.find(kKey);
    if(found == lane.pianoToolState.end() || !found->is_object()) return false;
    const auto& j = *found;
    if(!j.value("on", false) || j.value("editing", false)) return false;
    const auto settings = j.find("settings");
    return settings != j.end() && settings->is_object() && settings->value("reroll", 0) != 0;
}
// One repeat's arpeggio: the written one with the ticked choices drawn again
// (salt: the repeat and pass). Notes edited by hand play as written.
// (Remembered per thread: the roll's preview asks for the repeat under the
// playhead every frame. A changed setting writes the notes again, so their
// hash keys it; the ticked boxes are read in place.)
inline bool repeatNotes(const ofxOceanodeTimelineLane& lane, uint64_t salt, std::vector<ofxOceanodeTimelinePianoNote>& out) {
    if(!rerolls(lane)) return false;
    const auto& j = lane.pianoToolState[kKey];
    const int boxes = j["settings"].value("reroll", 0);
    const uint64_t written = hashNotes(lane.pianoNotes);
    struct Entry { const ofxOceanodeTimelineLane* lane; uint64_t salt, written; int boxes; bool rolled; std::vector<ofxOceanodeTimelinePianoNote> notes; };
    thread_local std::vector<Entry> known;
    for(const auto& entry : known)
        if(entry.lane == &lane && entry.salt == salt && entry.written == written && entry.boxes == boxes) {
            if(entry.rolled) out = entry.notes;
            return entry.rolled;
        }
    State st = load(lane);
    Entry entry{&lane, salt, written, boxes, written == st.rendered, {}};
    if(entry.rolled) {
        st.settings.rerollSalt = salt;
        entry.notes = generate(st, lane);
        out = entry.notes;
    }
    if(known.size() >= 16) known.erase(known.begin());
    known.push_back(std::move(entry));
    return known.back().rolled;
}

// Once, when the addon registers its nodes
inline void registerTool() {
    ofxOceanodeTimelinePianoTool tool;
    tool.name = kKey;
    tool.tab = "Arp";
    tool.description = "The roll's notes become the arpeggio of its chords, changed live by the controls.";
    tool.draw = [](ofxOceanodeTimelinePianoToolContext& context) { draw(context); };
    tool.refresh = [](ofxOceanodeTimelinePianoToolContext& context) { refresh(context); };
    tool.stale = [](ofxOceanodeTimelinePianoToolContext& context) { return stale(context); };
    tool.rerolls = [](const ofxOceanodeTimelineLane& lane) { return rerolls(lane); };
    tool.repeatNotes = [](const ofxOceanodeTimelineLane& lane, uint64_t salt, std::vector<ofxOceanodeTimelinePianoNote>& out) {
        return repeatNotes(lane, salt, out);
    };
    ofxOceanodeTimelineRegisterPianoTool(std::move(tool));
}

} // namespace scPianoRollArpeggiator

#else

namespace scPianoRollArpeggiator { inline void registerTool() {} }

#endif
