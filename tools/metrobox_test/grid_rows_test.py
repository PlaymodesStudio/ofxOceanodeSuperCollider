#!/usr/bin/env python3
"""The timeline Drum Grid's MetroBox generator (src/ui/scDrumGridMetroRows.h) on the real timeline.

The tool's hooks and the composition assistant's set_generator kind "metro",
with OceanAudio's preset 68 (skipped when it is absent), in
ofxOceanodeTimeline's headless fixture:

- set_generator writes a row as a MetroBox lane in one undo step; an unknown
  name is reported; the row's hits are exactly what a MetroBox engine with
  that lane and seed plays in its first cycles.
- The next repeats go on from there (the engine's later cycles), through the
  timeline's own lookup of a repeat's rows; with Change at "new" they differ.
- Seed 0: new material for each clip start.
- A row edited by hand plays as written; another row can follow the first.
- Off for one row, off for all: the hits stay.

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
#include "ui/scDrumGridMetroRows.h"
#include <fstream>

static int failures = 0;
static void check(bool condition, const std::string& message) {
    if(!condition) { std::cerr << "FAIL: " << message << "\n"; ++failures; }
}
static bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
namespace assistant = ofxOceanodeTimelineAssistant;
using Json = nlohmann::json;

// A row's hits as (tick, length in ticks) against an engine's cycles from a beat on.
static bool sameAs(const std::vector<ofxOceanodeTimelineDrumStep>& steps, const metrobox::Engine& engine, int lane, double fromBeat, double content) {
    std::vector<std::pair<int64_t, float>> expected;
    const int64_t cycle = engine.layers[lane].cycleTicks(), from = std::llround(fromBeat * 48.0), to = from + std::llround(content * 48.0);
    for(int64_t c = from / cycle; c * cycle < to; ++c)
        for(const auto& onset : engine.realizeCycle(lane, c)) {
            const int64_t tick = c * cycle + onset.tick;
            if(tick >= from && tick < to) expected.push_back({tick - from, std::min(1.0f, std::max(0.0f, onset.amp))});
        }
    std::sort(expected.begin(), expected.end());
    if(expected.size() != steps.size()) return false;
    for(size_t n = 0; n < steps.size(); ++n)
        if(std::llround(steps[n].beat * 48.0) != expected[n].first) return false;
    return true;
}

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
    ofxOceanodeTimelineRegisterDrumTool(scDrumGridMetro::hooks());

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
    // The Drums track's Drum Grid.
    std::string trackId;
    for(const auto& track : sequence->tracks)
        for(const auto& clip : track.clips)
            if(trackId.empty() && !clip.lanes.empty() && clip.lanes.front().type == ofxOceanodeTimelineLaneType::DrumGrid) trackId = track.id;
    if(trackId.empty()) { std::cerr << "FAIL: no Drum Grid in the preset\n"; return 1; }
    const std::string trackName = sequence->findTrack(trackId)->name;
    auto clipOf = [&]() -> ofxOceanodeTimelineClip& { return sequence->findTrack(trackId)->clips.front(); };
    auto lane = [&]() -> ofxOceanodeTimelineLane& { return clipOf().lanes.front(); };
    const double content = std::min(64.0, ofxOceanodeTimelineClipTime::sourceDuration(clipOf()));
    const std::string original = model.sequenceToJson(*sequence).dump();
    const auto writtenBefore = lane().drumRows;
    check(lane().drumRows.size() >= 2, "The grid has rows");
    // The same lane in an engine of its own, as the tool sets one up.
    auto engineFor = [&](int seed) {
        auto engine = std::make_unique<metrobox::Engine>();
        scDrumGridMetro::configure(*engine, scDrumGridMetro::load(lane()), lane(), seed);
        return engine;
    };

    // ---- The assistant makes row 1 a lane: written at once, one undo step.
    auto text = run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "1"},
                     {"settings", "pattern=1; division=12; eucSteps=16; eucHits=5; cycleBeats=4; density=1; change=0; durTicks=6; globalSeed=3; bogus=1"}});
    {
        const auto st = scDrumGridMetro::load(lane());
        const auto& row = lane().drumRows[0];
        const auto found = st.rows.find(row.slot);
        check(st.on && !st.pending && st.seed == 3 && found != st.rows.end() && found->second.on && found->second.layer.pattern == metrobox::PAT_EUCLIDEAN &&
              found->second.layer.eucHits == 5 && found->second.layer.division == 12, "The lane's settings are read: " + text);
        check(!row.steps.empty() && std::abs(row.length - content) < 1e-9, "The row is written over the clip's content (" + std::to_string(row.steps.size()) + " hits)");
        check(sameAs(row.steps, *engineFor(3), 0, 0.0, content), "Its hits are what a MetroBox engine with that lane and seed plays from the start");
        check(has(text, "ignored") && has(text, "bogus"), "The unknown name is reported: " + text);
        check(lane().drumRows[1].steps.size() == writtenBefore[1].steps.size(), "The other rows are untouched");
        std::ostringstream state;
        assistant::describeDrumLane(state, clipOf(), lane(), context.songInfo(), clipOf().startBeat, clipOf().startBeat + clipOf().durationBeats, false, "");
        check(has(state.str(), "written by its MetroBox generator"), "The song's state says who writes the row");
    }
    check(model.undoTimelineEdit(*sequence) && model.sequenceToJson(*sequence).dump() == original, "One undo step puts the grid back");
    edits.beginRequest(&model, sequence, {});

    // ---- The next repeats go on from there; with Change at "new" they differ.
    run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "1"},
         {"settings", "pattern=2; division=12; cycleBeats=4; density=0.7; change=1; complexity=0.7; phraseLen=1; globalSeed=5"}});
    {
        check(&ofxOceanodeTimelineDrumRowsPlayed(lane(), 0, 0, content) == &lane().drumRows, "The first repeat plays the written rows");
        const auto& second = ofxOceanodeTimelineDrumRowsPlayed(lane(), 1, 0, content);
        const auto& third = ofxOceanodeTimelineDrumRowsPlayed(lane(), 2, 0, content);
        check(&second != &lane().drumRows && second.size() == lane().drumRows.size(), "A later repeat has rows of its own");
        const auto engine = engineFor(5);
        check(sameAs(second[0].steps, *engine, 0, content, content) && sameAs(third[0].steps, *engine, 0, 2.0 * content, content),
              "Each repeat is the engine's cycles at that place");
        auto beats = [](const ofxOceanodeTimelineDrumRow& row) { std::vector<long long> b; for(const auto& s : row.steps) b.push_back(std::llround(s.beat * 48.0)); return b; };
        check(beats(second[0]) != beats(lane().drumRows[0]) || beats(third[0]) != beats(lane().drumRows[0]), "With Change at new, repeats differ from the first");
        check(beats(ofxOceanodeTimelineDrumRowsPlayed(lane(), 1, 77, content)[0]) == beats(second[0]), "With a seed, another clip start plays the same");
        check(second[1].steps.size() == lane().drumRows[1].steps.size(), "Rows without a generator play as written in every repeat");
    }

    // ---- Seed 0: new material for each clip start.
    run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "1"}, {"settings", "globalSeed=0"}});
    {
        auto beats = [](const ofxOceanodeTimelineDrumRow& row) { std::vector<long long> b; for(const auto& s : row.steps) b.push_back(std::llround(s.beat * 48.0)); return b; };
        std::set<std::vector<long long>> takes;
        for(uint64_t epoch = 1; epoch <= 8; ++epoch) takes.insert(beats(ofxOceanodeTimelineDrumRowsPlayed(lane(), 0, epoch * 1000003ULL, content)[0]));
        check(takes.size() > 1, "Seed 0: clip starts play different material (" + std::to_string(takes.size()) + " takes in 8 starts)");
    }

    // ---- A second row follows the first; a row edited by hand plays as written.
    run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "1"}, {"settings", "globalSeed=5; pattern=1; eucSteps=16; eucHits=5; density=1; change=0"}});
    run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "2"}, {"settings", "pattern=0; division=12; density=1; change=0; relMode=1; relLane=1; relAmount=1"}});
    {
        auto beats = [](const ofxOceanodeTimelineDrumRow& row) { std::set<long long> b; for(const auto& s : row.steps) b.insert(std::llround(s.beat * 48.0)); return b; };
        const auto first = beats(lane().drumRows[0]), follower = beats(lane().drumRows[1]);
        bool within = !follower.empty();
        for(long long b : follower) within &= first.count(b) > 0;
        check(within, "Row 2 follows row 1: it plays only where row 1 plays");
        lane().drumRows[1].steps.erase(lane().drumRows[1].steps.begin());   // by hand
        const auto edited = lane().drumRows[1].steps.size();
        check(ofxOceanodeTimelineDrumRowsPlayed(lane(), 1, 0, content)[1].steps.size() == edited, "A row edited by hand plays as written in every repeat");
        edits.beginRequest(&model, sequence, {});
    }

    // ---- A lane carried over whole: its mutations, its kept phrase and its id, as get_node prints a MetroBox's.
    run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "1"}, {"settings", "change=0.3; ops=2:2062462208|7:3458247168|3:547264000; keepPhrase=4935; id=3"}});
    {
        const auto st = scDrumGridMetro::load(lane());
        const auto found = st.rows.find(lane().drumRows[0].slot);
        check(found != st.rows.end() && found->second.layer.ops.size() == 3 && found->second.layer.ops[1].type == 7 && found->second.layer.ops[1].seed == 3458247168u &&
              found->second.layer.keepPhrase == 4935 && found->second.layer.id == 3, "The lane's mutations, kept phrase and id are taken");
        edits.beginRequest(&model, sequence, {});
    }

    // ---- Refusals; off for a row; off for all.
    run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", ""}, {"settings", ""}}, true);
    check(has(run({{"track", trackName}, {"clip", "1"}, {"kind", "metro"}, {"row", "No Such Row"}, {"settings", ""}}), "No Such Row"), "An unknown row is reported");
    const size_t kept = lane().drumRows[0].steps.size();
    run({{"track", trackName}, {"clip", "1"}, {"kind", "off"}, {"row", "2"}, {"settings", ""}});
    {
        const auto st = scDrumGridMetro::load(lane());
        check(st.on && st.rows.count(lane().drumRows[0].slot) && !st.rows.count(lane().drumRows[1].slot), "Off for row 2: row 1 is still generated");
    }
    text = run({{"track", trackName}, {"clip", "1"}, {"kind", "off"}, {"row", ""}, {"settings", ""}});
    check(!scDrumGridMetro::present(lane()) && lane().drumRows[0].steps.size() == kept && kept > 0 && has(text, "ordinary hits"), "Off: the hits stay, the generator is gone");
    check(&ofxOceanodeTimelineDrumRowsPlayed(lane(), 3, 0, content) == &lane().drumRows, "Without a generator every repeat plays the written rows");

    if(failures > 0) { std::cerr << failures << " failure(s)\n"; return 1; }
    std::cout << "Drum Grid MetroBox passed: set_generator in one undo step, the engine's own hits, repeats moving on, seed 0, a following row, hand edits kept, off.\n";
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
