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

#include "ofxOceanodeTimeline.h"
#include "imgui.h"
#include "../nodes/boxSynths/arpeggiatorBox/scArpeggiatorNotes.h"
#include <random>

namespace scPianoRollArpeggiator {

constexpr const char* kKey = "Arpeggiator";

// What the lane keeps while the arpeggio is on
struct State {
    arpbox::RollSettings settings;
    int rate = 0;                                           // 0: the lane's grid
    bool on = false;
    bool editing = false;                                   // the roll shows the chords
    std::vector<ofxOceanodeTimelinePianoNote> chords;       // what is arpeggiated
    uint64_t rendered = 0;                                  // the notes it wrote last (hash)
    int outside = 0;                                        // (not kept) notes left out of the roll's range
};

inline uint64_t hashNotes(const std::vector<ofxOceanodeTimelinePianoNote>& notes) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    for(const auto& n : notes) {
        mix(static_cast<uint64_t>(std::llround(n.startBeat * 96000.0)));
        mix(static_cast<uint64_t>(std::llround(n.durationBeats * 96000.0)));
        mix(static_cast<uint64_t>(n.pitch));
        mix(static_cast<uint64_t>(std::llround(n.velocity * 10000.0f)));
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
    X(humanize) X(bass) X(bassEvery) X(bassOctave) X(bassVelocity) X(seed)
inline State load(const ofxOceanodeTimelineLane& lane) {
    State st;
    if(!lane.pianoToolState.is_object() || !lane.pianoToolState.contains(kKey)) return st;
    const auto& j = lane.pianoToolState[kKey];
    if(!j.is_object()) return st;
    st.on = j.value("on", false);
    st.editing = j.value("editing", false);
    st.rate = j.value("rate", 0);
    st.rendered = j.value("rendered", uint64_t(0));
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
                                 {"chords", notesToJson(st.chords)}, {"settings", settings}};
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

// The chords' arpeggio, as the lane's notes
inline std::vector<ofxOceanodeTimelinePianoNote> generate(const State& st, const ofxOceanodeTimelineLane& lane, int* outside = nullptr) {
    std::vector<arpbox::RollNote> chords;
    for(const auto& note : st.chords) chords.push_back({note.startBeat, note.durationBeats, note.pitch, note.velocity});
    arpbox::RollSettings s = st.settings;
    const double chosen = rates()[std::clamp(st.rate, 0, (int)rates().size() - 1)].beats;
    s.stepBeats = chosen > 0.0 ? chosen : (lane.beatsPerStep > 0.0 ? lane.beatsPerStep : 0.25);
    s.mono = lane.pianoMonophonic;
    s.low = lane.pianoLowPitch;
    s.high = lane.pianoHighPitch;
    std::vector<ofxOceanodeTimelinePianoNote> out;
    for(const auto& n : arpbox::arpeggiate(chords, s, outside)) {
        ofxOceanodeTimelinePianoNote note;
        note.startBeat = n.start;
        note.durationBeats = n.dur;
        note.pitch = n.pitch;
        note.velocity = n.vel;
        out.push_back(note);
    }
    return out;
}
// The lane's notes become the arpeggio
inline void render(State& st, ofxOceanodeTimelineLane& lane) {
    lane.pianoNotes = generate(st, lane, &st.outside);
    st.rendered = hashNotes(lane.pianoNotes);
}

inline void draw(ofxOceanodeTimelinePianoToolContext& context) {
    auto& lane = context.lane;
    State st = load(lane);
    auto& s = st.settings;
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;

    if(!st.on) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Draw chords in the roll, then arpeggiate: its notes become their arpeggio, "
                            "and the controls change it live, while it plays.");
        ImGui::PopTextWrapPos();
        ImGui::BeginDisabled(lane.pianoNotes.empty());
        if(ImGui::Button("Arpeggiate this roll", ImVec2(-FLT_MIN, 0.0f))) {
            st.chords = lane.pianoNotes;
            st.on = true;
            render(st, lane);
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
            st.chords = lane.pianoNotes;
            st.editing = false;
            render(st, lane);
            store(lane, st);
        }
        return;
    }
    if(ImGui::Button("Edit chords", ImVec2(half, 0.0f))) {
        lane.pianoNotes = st.chords;
        st.editing = true;
        store(lane, st);
        return;
    }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("The roll shows the chords to change them; Done arpeggiates them again");
    ImGui::SameLine();
    const float third = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if(ImGui::Button("Bake", ImVec2(third, 0.0f))) { forget(lane); return; }
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Keeps the notes as they are and lets go of the chords: the arpeggio becomes ordinary notes");
    ImGui::SameLine();
    if(ImGui::Button("Off", ImVec2(-FLT_MIN, 0.0f))) {
        lane.pianoNotes = st.chords;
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
        ImGui::TextDisabled("%d notes from %d chord notes", (int)lane.pianoNotes.size(), (int)st.chords.size());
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

    ImGui::SeparatorText("Rhythm");
    row("Rate");
    st.rate = std::clamp(st.rate, 0, (int)rates().size() - 1);
    if(ImGui::BeginCombo("##arpRate", rates()[st.rate].label)) {
        for(int i = 0; i < (int)rates().size(); i++)
            if(ImGui::Selectable(rates()[i].label, i == st.rate)) { st.rate = i; changed = true; }
        ImGui::EndCombo();
    }
    tip("A step's length. Steps count from the first chord's start.");
    euclid("Pulses", "arpPulses", s.pulseLen, s.pulseHits, s.pulseRotate, "Steps that play, spread evenly over the length (all of them: every step)");
    percent("Step chance", "##arpStepChance", s.stepChance, "The chance each step plays");
    steps("Swing", "##arpSwing", s.swing, 0.0f, 1.0f, "Every other step starts this late", "Off");

    ImGui::SeparatorText("Pattern");
    row("Order");
    static const char* const orders[] = {"Up", "Down", "Up and down", "Down and up", "Random", "As played"};
    if(ImGui::BeginCombo("##arpOrder", orders[std::clamp(s.order, 0, 5)])) {
        for(int i = 0; i < 6; i++) if(ImGui::Selectable(orders[i], i == s.order)) { s.order = i; changed = true; }
        ImGui::EndCombo();
    }
    tip("The order the chord's notes play in. As played: the order they start in the roll.");
    sliderI("Octaves", "##arpOctaves", s.octaves, 1, 6, "%d", "The chord, then again this many octaves up");
    sliderI("Cycle", "##arpCycle", s.cycle, 0, 64, s.cycle <= 0 ? "Off" : "%d steps", "The pattern (and its accents) start again after this many steps");
    row("");
    if(ImGui::Checkbox("Restart with each chord", &s.restart)) changed = true;
    tip("Each chord starts the pattern again. Off: it runs on over the chord changes.");

    ImGui::SeparatorText("Voices");
    sliderI("Polyphony", "##arpPoly", s.polyphony, 1, 8, "%d", "Notes per step");
    ImGui::BeginDisabled(s.polyphony <= 1);
    sliderI("Interval", "##arpInterval", s.interval, 1, 8, "%d", "How many chord notes apart a step's notes are");
    steps("Strum", "##arpStrum", s.strum, 0.0f, 1.0f, "A step's notes start this far apart", "Off");
    ImGui::EndDisabled();
    percent("Note chance", "##arpNoteChance", s.noteChance, "The chance each note of a step plays");
    percent("Octave jump", "##arpOctaveChance", s.octaveChance, "The chance a note plays octaves up", "Off");
    ImGui::BeginDisabled(s.octaveChance <= 0.0f);
    sliderI("Jump range", "##arpOctaveRange", s.octaveRange, 1, 4, "up to %d oct", "How many octaves up it may go");
    ImGui::EndDisabled();

    ImGui::SeparatorText("Notes");
    steps("Length", "##arpGate", s.gate, 0.05f, 8.0f, "How long each note is (1: up to the next step)");
    steps("Len random", "##arpGateRandom", s.gateRandom, 0.0f, 4.0f, "Each step's notes are up to this much longer", "Off");
    percent("Velocity", "##arpVelocity", s.velocity, "Every note's velocity");
    percent("Vel random", "##arpVelocityRandom", s.velocityRandom, "Each note is up to this much louder", "Off");
    {
        float value = s.accentStrength * 100.0f;
        row("Accent");
        if(ImGui::SliderFloat("##arpAccent", &value, -100.0f, 100.0f, std::abs(value) < 0.5f ? "Off" : "%+.0f%%")) {
            s.accentStrength = std::clamp(std::round(value) / 100.0f, -1.0f, 1.0f);
            changed = true;
        }
        tip("Velocity added to the accented steps");
    }
    ImGui::BeginDisabled(std::abs(s.accentStrength) < 0.005f);
    euclid("Accents", "arpAccents", s.accentLen, s.accentHits, s.accentRotate, "Accented steps, spread evenly over the length (counted in played steps)");
    ImGui::EndDisabled();
    steps("Humanize", "##arpHumanize", s.humanize, 0.0f, 0.5f, "Each note starts up to this late", "Off");

    ImGui::SeparatorText("Bass");
    row("");
    if(ImGui::Checkbox("Add the chord's lowest note", &s.bass)) changed = true;
    ImGui::BeginDisabled(!s.bass);
    sliderI("Every", "##arpBassEvery", s.bassEvery, 1, 32, "%d steps", "Which steps get a bass note");
    sliderI("Octave", "##arpBassOctave", s.bassOctave, -4, 0, "%d", "Octaves under the chord's lowest note");
    percent("Velocity", "##arpBassVelocity", s.bassVelocity, "The bass notes' velocity");
    ImGui::EndDisabled();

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

    // The lane's own settings count too (its grid as the rate, Mono, its range)
    if(!changed && !handEdited) changed = hashNotes(generate(st, lane)) != st.rendered;
    if(changed) {
        render(st, lane);
        store(lane, st);
    }
}

// Once, when the addon registers its nodes
inline void registerTool() {
    ofxOceanodeTimelinePianoTool tool;
    tool.name = kKey;
    tool.tab = "Arp";
    tool.description = "The roll's notes become the arpeggio of its chords, changed live by the controls.";
    tool.draw = [](ofxOceanodeTimelinePianoToolContext& context) { draw(context); };
    ofxOceanodeTimelineRegisterPianoTool(std::move(tool));
}

} // namespace scPianoRollArpeggiator

#else

namespace scPianoRollArpeggiator { inline void registerTool() {} }

#endif
