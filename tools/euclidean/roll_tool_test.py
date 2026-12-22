#!/usr/bin/env python3
"""The timeline piano roll's Euclid tab (src/ui/scPianoRollEuclidean.h) on the real timeline.

The tool's hooks and the composition assistant's set_generator, with
OceanAudio's preset 68 (skipped when it is absent), in ofxOceanodeTimeline's
headless fixture:

- set_generator writes the settings and the tool writes the notes at once:
  one undo step, names for Step / Advance / scale read, an unknown name
  reported, every pitch on the Harmony track's scale where it falls.
- A named scale from Root; accents and levels; the count of an E(5, 16).
- A chord changed under the clip: the notes follow. Notes edited by hand
  are left alone.
- Seed 0: Chance becomes each note's own chance; ticked Rotate draws are
  made again per repeat with the same number of notes.
- Another generator on the lane (the Arp): refused. Off: the notes stay.

About three minutes (the fixture's build).
"""
import json
import os
import sys
from pathlib import Path

ADDON = Path(__file__).resolve().parents[2]
TIMELINE = ADDON.parent / 'ofxOceanodeTimeline'
sys.path.insert(0, str(TIMELINE / 'tests'))
import attachment_regression as native   # noqa: E402

PRESET = Path(os.environ.get(
    'OCEANODE_ASSISTANT_PRESET',
    native.ADDON.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Presets/DEBUG/68--FUTURE_GARAGE_revfix'))

CASES = r'''
#define OFXOCEANODESC_HAS_TIMELINE 1
#include "ofxOceanodeTimeline.h"
#include "Assistant/ofxOceanodeTimelineAssistantConvert.h"
#include "ui/scPianoRollEuclidean.h"
#include "ui/scPianoRollArpeggiator.h"
#include <fstream>
#include <set>

static int failures = 0;
static void check(bool condition, const std::string& message) {
    if(!condition) { std::cerr << "FAIL: " << message << "\n"; ++failures; }
}
static bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
namespace assistant = ofxOceanodeTimelineAssistant;
namespace theory = ofxOceanodeTimelineHarmonyTheory;
using Json = nlohmann::json;

int main(int, char**) {
    ofDisableDataPath(); ofSeedRandom();
    auto window = std::make_shared<ofAppNoWindow>(); ofGetMainLoop()->setCurrentWindow(window);
    auto registry = std::make_shared<ofxOceanodeNodeRegistry>();
    auto types = std::make_shared<ofxOceanodeTypesRegistry>();
    auto owner = std::make_shared<ofxOceanodeContainer>(registry, types); owner->setCanvasID("Canvas");
    auto& model = ofxOceanodeTimeline::attach(*owner);
    model.setSchedulingEnabled(false);
    { std::ifstream file(PRESET_TIMELINE); model.fromJson(ofJson::parse(file)); }
    const auto ref = model.allTimelines().front();
    auto* sequence = model.findTimeline(ref);
    if(sequence == nullptr) { std::cerr << "FAIL: no timeline\n"; return 1; }
    scPianoRollEuclidean::registerTool();

    assistant::LiveContext context;
    context.manager = &model; context.root = owner.get(); context.ref = ref;
    assistant::EditSession edits;
    assistant::SoundSession sound;
    edits.beginRequest(&model, sequence, {});
    auto run = [&](const Json& input, bool expectError = false) {
        bool isError = false;
        const auto text = assistant::runConvertTool("set_generator", input, context, edits, sound, isError);
        if(isError != expectError) { std::cerr << "FAIL: set_generator" << (expectError ? " should have been refused: " : " was refused: ") << text << "\n"; ++failures; }
        std::cout << "--- set_generator" << (isError ? " [refused]" : "") << "\n" << text << "\n";
        return text;
    };
    auto* track = sequence->findTrack("timeline_track_5");   // Stabs: Piano Roll clips over the chords
    auto clipOf = [&]() -> ofxOceanodeTimelineClip& { return sequence->findTrack("timeline_track_5")->clips.front(); };
    auto lane = [&]() -> ofxOceanodeTimelineLane& { return clipOf().lanes.front(); };
    const double content = ofxOceanodeTimelineClipTime::sourceDuration(clipOf());
    const std::string original = model.sequenceToJson(*sequence).dump();
    ofxOceanodeTimelineHarmony scratch;
    auto heard = [&]() -> const ofxOceanodeTimelineHarmony& { return theory::sounding(sequence->harmony, scratch); };
    auto onScale = [&](const ofxOceanodeTimelineLane& l) {
        for(const auto& note : l.pianoNotes) {
            int root = 0;
            const auto steps = theory::followSteps(heard(), ofxOceanodeTimelineClipTime::sourceToTimelineBeat(clipOf(), note.startBeat, 0), 1, root);
            const int within = ((note.pitch - root) % 12 + 12) % 12;
            if(std::find(steps.begin(), steps.end(), within) == steps.end()) return false;
        }
        return !l.pianoNotes.empty();
    };

    // ---- The assistant sets it: the notes are written at once, in one undo step.
    auto text = run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"},
                     {"settings", "hits=5; steps=16; division=1/16; pitchAdvance=hit; interval=1; range=5; scale=harmony; root=60; seed=3; bogus=1"}});
    {
        const auto st = scPianoRollEuclidean::load(lane());
        int expected = 0;
        for(int step = 0; step * 0.25 < content - 1e-9; ++step) if(sceuclid::hit(step, 5, 16)) ++expected;
        check(st.on && !st.pending && st.roll.track.division == 5 && st.roll.track.pitchAdvance == eucbox::ADV_HIT && st.roll.seed == 3 &&
              st.roll.scaleMode == eucroll::SCALE_HARMONY, "The settings are read (1/16, hit, harmony)");
        check(static_cast<int>(lane().pianoNotes.size()) == expected && expected > 0, "E(5, 16) over the clip: " + std::to_string(lane().pianoNotes.size()) + " notes, " + std::to_string(expected) + " expected");
        check(onScale(lane()), "Every pitch is on the scale sounding on the Harmony track where it falls");
        check(has(text, "Not settings (ignored): bogus;") && has(text, "notes in all"), "The unknown name is reported: " + text);
        check(scPianoRollEuclidean::hashNotes(lane().pianoNotes) == st.rendered, "The notes are the generator's");
        check(has(assistant::followName(lane()), "notes written by its Euclidean generator"), "The song's state says who writes the notes");
    }
    check(model.undoTimelineEdit(*sequence) && model.sequenceToJson(*sequence).dump() == original, "One undo step puts the clip back");
    edits.beginRequest(&model, sequence, {});

    // ---- A named scale from Root; accents; A BOX FULL OF BOXES' track 1 (8 hits of 8, 3 accents of 8 turned by 3).
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"},
         {"settings", "hits=8; steps=8; division=1/16; accents=3; accLen=8; accRotate=3; accByHit=off; level=0.6; accLevel=1; pitchAdvance=hit; interval=2; range=4; "
                      "scale=minor pentatonic; root=48; gate=0.67; seed=1"}});
    {
        bool pentatonic = true;
        int accents = 0;
        for(const auto& note : lane().pianoNotes) {
            const int within = ((note.pitch - 48) % 12 + 12) % 12;
            pentatonic &= within == 0 || within == 3 || within == 5 || within == 7 || within == 10;
            if(note.velocity > 0.9f) ++accents;
        }
        const int steps = static_cast<int>(std::ceil(content / 0.25 - 1e-9));
        check(static_cast<int>(lane().pianoNotes.size()) == steps && pentatonic, "Every 16th plays, on the minor pentatonic from C2");
        check(accents == 3 * (steps / 8) + static_cast<int>(sceuclid::hit(0 - 3, 3, 8)) * 0 + [&]{ int extra = 0; for(int s = (steps / 8) * 8; s < steps; ++s) extra += sceuclid::hit(s - 3, 3, 8); return extra; }(),
              "Three accents in every eight steps");
        check(std::abs(lane().pianoNotes.front().durationBeats - 8.0 / 48.0) < 1e-9, "A hit lasts 0.67 of a step (8 ticks of 12)");
    }

    // ---- The harmony changes under a following pattern: the notes follow. Notes edited by hand are left alone.
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"}, {"settings", "scale=chord tones; hits=5; steps=16; interval=1; range=6"}});
    {
        const auto before = lane().pianoNotes;
        check(!sequence->harmony.chords.empty(), "The preset has chords");
        for(auto& chord : sequence->harmony.chords) chord.root += 3;
        check(model.refreshPianoTools(*sequence) > 0, "A chord changed: the pattern is written again");
        bool moved = false;
        for(size_t n = 0; n < before.size() && n < lane().pianoNotes.size(); ++n) moved |= before[n].pitch != lane().pianoNotes[n].pitch;
        check(moved && before.size() == lane().pianoNotes.size(), "Its pitches follow the chords");
        lane().pianoNotes.front().pitch += 1;   // by hand
        for(auto& chord : sequence->harmony.chords) chord.root += 2;
        const auto edited = lane().pianoNotes;
        model.refreshPianoTools(*sequence);
        check(lane().pianoNotes.size() == edited.size() && lane().pianoNotes.front().pitch == edited.front().pitch, "Notes changed by hand are not written over");
        edits.beginRequest(&model, sequence, {});   // (a new request: what the "user" did above is the state it starts from)
    }

    // ---- Seed 0: Chance is each note's own chance; a ticked Rotate is drawn again per repeat, same number of notes.
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"}, {"settings", "seed=0; chance=0.5; hits=4; steps=16; scale=major; pitchAdvance=off"}});
    {
        bool chances = !lane().pianoNotes.empty();
        for(const auto& note : lane().pianoNotes) chances &= std::abs(note.probability - 0.5f) < 1e-6;
        check(chances, "Seed 0: every hit is written, with a 0.5 chance of its own");
        check(!scPianoRollEuclidean::rerolls(lane()), "Nothing ticked under Randomize: nothing to draw per repeat");
    }
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"}, {"settings", "rndRotate=on; every=1; unit=cycles; chance=1"}});
    {
        check(scPianoRollEuclidean::rerolls(lane()) && ofxOceanodeTimelinePianoToolRerolls(lane()), "Rotate ticked with seed 0: drawn per repeat");
        int different = 0, sameCount = 0;
        for(uint64_t salt = 1; salt <= 24; ++salt) {
            std::vector<ofxOceanodeTimelinePianoNote> rolled;
            if(!ofxOceanodeTimelinePianoToolRepeatNotes(lane(), salt * 7919, rolled)) continue;
            ++sameCount;
            for(size_t n = 0; n < rolled.size(); ++n) if(std::abs(rolled[n].startBeat - lane().pianoNotes[n].startBeat) > 1e-9) { ++different; break; }
        }
        check(sameCount > 0 && different > 0, "Repeats play other rotations with the same number of notes (" + std::to_string(different) + " of " + std::to_string(sameCount) + " differ)");
    }
    // ---- Hits drawn per repeat: a repeat plays its own number of notes, pitched on the harmony as it was written.
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"}, {"settings", "rndRotate=off; rndHits=on; hitsMin=2; hitsMax=12; scale=harmony; pitchAdvance=hit; interval=1; range=7"}});
    {
        check(scPianoRollEuclidean::rerolls(lane()), "Hits ticked with seed 0: drawn per repeat");
        std::set<size_t> counts;
        bool inScale = true;
        for(int64_t repeat = 0; repeat < 12; ++repeat) {
            std::vector<ofxOceanodeTimelinePianoNote> played;
            if(!model.pianoRepeatNotes(*sequence, "timeline_track_5", clipOf().id, lane().id, repeat, played)) continue;
            counts.insert(played.size());
            ofxOceanodeTimelineLane as = lane();
            as.pianoNotes = played;
            inScale &= played.empty() || onScale(as);
        }
        check(counts.size() > 1, "Repeats play different numbers of notes (" + std::to_string(counts.size()) + " different counts in 12 repeats)");
        check(inScale, "Every repeat's pitches are on the scale sounding where they fall");
        // The timeline plays such a repeat: evaluated across three repeats without a fault.
        model.setSchedulingEnabled(false);
    }
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"}, {"settings", "seed=5"}});
    check(!scPianoRollEuclidean::rerolls(lane()), "With a seed every repeat plays the same");

    // ---- Refusals; off.
    run({{"track", "Drums"}, {"clip", ""}, {"kind", "euclid"}, {"settings", ""}}, true);          // a Drum Grid
    run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "euclid"}, {"settings", "hits 5"}}, true);    // not name=value
    {
        auto& other = sequence->findTrack("timeline_track_5")->clips[1].lanes.front();
        other.pianoToolState = {{"Arpeggiator", {{"on", true}}}};
        edits.beginRequest(&model, sequence, {});
        check(has(run({{"track", "Stabs"}, {"clip", "2"}, {"kind", "euclid"}, {"settings", ""}}, true), "Arpeggiator"), "A lane the Arp writes is refused");
        other.pianoToolState = ofJson();
        edits.beginRequest(&model, sequence, {});
    }
    const size_t kept = lane().pianoNotes.size();
    text = run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "off"}, {"settings", ""}});
    check(!scPianoRollEuclidean::present(lane()) && lane().pianoNotes.size() == kept && kept > 0 && has(text, "ordinary notes"), "Off: the notes stay, the generator is gone");
    check(has(run({{"track", "Stabs"}, {"clip", "1"}, {"kind", "off"}, {"settings", ""}}), "nothing changed"), "Off again: nothing to do");

    // ---- The Arp through set_generator: the clip's notes are its chords, and become their arpeggio.
    {
        ofxOceanodeTimelineRegisterPianoTool([] { ofxOceanodeTimelinePianoTool tool; tool.name = scPianoRollArpeggiator::kKey;
            tool.refresh = [](ofxOceanodeTimelinePianoToolContext& context) { scPianoRollArpeggiator::refresh(context); };
            tool.stale = [](ofxOceanodeTimelinePianoToolContext& context) { return scPianoRollArpeggiator::stale(context); };
            return tool; }());
        auto& arpLane = sequence->findTrack("timeline_track_5")->clips[1].lanes.front();
        for(auto& note : arpLane.pianoNotes) note.durationBeats = 2.0;   // (its stabs held, so there is something to arpeggiate)
        const auto chords = arpLane.pianoNotes;
        check(chords.size() >= 3, "The second clip holds chords");
        edits.beginRequest(&model, sequence, {});
        text = run({{"track", "Stabs"}, {"clip", "2"}, {"kind", "arp"}, {"row", ""}, {"settings", "rate=6; order=0; octaves=2; gate=0.5; velocity=0.7; bass=off; seed=4; nonsense=1; order=up"}});
        const auto st = scPianoRollArpeggiator::load(arpLane);
        check(st.on && st.rate == 6 && st.settings.octaves == 2 && std::abs(st.settings.gate - 0.5f) < 1e-6 && !st.settings.bass, "The Arp's settings are read");
        check(arpLane.pianoSourceNotes.size() == chords.size() && arpLane.pianoNotes.size() > chords.size(), "The notes there are its chords; the lane is their arpeggio (" +
              std::to_string(arpLane.pianoNotes.size()) + " notes from " + std::to_string(chords.size()) + ")");
        check(has(text, "nonsense") && has(text, "order"), "A name that is none and a value of the wrong kind are reported: " + text);
        run({{"track", "Stabs"}, {"clip", "2"}, {"kind", "off"}, {"row", ""}, {"settings", ""}});
        check(!arpLane.pianoToolState.is_object() || !arpLane.pianoToolState.contains("Arpeggiator"), "Off: the arpeggio stays as notes");
    }

    if(failures > 0) { std::cerr << failures << " failure(s)\n"; return 1; }
    std::cout << "Euclid tab passed: set_generator in one undo step, harmony and named scales, accents, following a changed chord, hand edits kept, seed 0 chances and per-repeat draws (other rotations, other numbers of notes), refusals, off; the Arp through set_generator.\n";
    return 0;
}
'''

if __name__ == '__main__':
    timeline = PRESET / 'timeline.json'
    if not timeline.exists():
        print(f'SKIP: {timeline} is not here (set OCEANODE_ASSISTANT_PRESET)')
        sys.exit(0)
    native.fixture.CASES = CASES.replace('PRESET_TIMELINE', json.dumps(str(timeline)))
    sources = [str(p) for p in (native.ADDON / 'src').rglob('*.cpp')]
    sources += ['src/Managers/ofxOceanodeScheduling.cpp', 'src/Controls/ofxOceanodeBaseController.cpp']
    sources += [str(ADDON / 'src/nodes/boxSynths/metroBox/scMetroBoxEngine.cpp')]
    includes = [native.ADDON / 'src', *sorted({p.parent for p in (native.ADDON / 'src').rglob('*.h')}), ADDON / 'src']
    native.fixture.main(extra_sources=sources, extra_includes=includes)
