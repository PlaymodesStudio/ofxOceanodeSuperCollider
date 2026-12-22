#!/usr/bin/env python3
"""One real conversation with the timeline's composition assistant, without the app.

A manual check, not a regression test: it calls the Anthropic API (costs a
few tens of cents) with the key in OceanAudio's data folder
(bin/data/anthropic_api_key.txt; never printed).

Everything the Composer panel uses runs here except its ImGui drawing and the
live SuperCollider patch: the real timeline model loaded from the future-garage
demo (preset 68), the real tools (get_state, get_track, get_node, list_library
over ~/Documents/SAMPLES), the prompt builders, the knowledge files of both
addons, the agent loop (streaming, tool rounds on the "main thread", prompt
caching, cost). The mixer comes from the preset's saved Mixer Pro through
scAssistantMixer (the live provider reads the same block from the node);
get_node on a track has no node to read headless and says so.

Asks two questions in one conversation and prints the chat, each request's
cost and whether the second read the cache. The transcript is written to
$TMPDIR/assistant_live_run.txt.

  python3 tools/assistant/live_run.py ["question 1" ["question 2"]]
"""
import json
import os
import sys
from pathlib import Path

ADDON = Path(__file__).resolve().parents[2]
OF = ADDON.parents[1]
TIMELINE_TESTS = ADDON.parent / 'ofxOceanodeTimeline/tests'
sys.path.insert(0, str(TIMELINE_TESTS))
import attachment_regression as native  # noqa: E402

DATA = OF / 'apps/Playmodes/OceanAudio/bin/data'
PRESET = Path(os.environ.get('OCEANODE_ASSISTANT_PRESET', DATA / 'Presets/DEBUG/68--FUTURE_GARAGE_revfix'))
KEY = DATA / 'anthropic_api_key.txt'
OUT = Path(os.environ.get('TMPDIR', '/tmp')) / 'assistant_live_run.txt'
QUESTIONS = sys.argv[1:3] or ['What is playing in bars 5-8?',
                              'In bars 1-2 add two quiet ghost snares that lead into the snare on beat 4 of each bar, '
                              'and make the three Bass notes there a little shorter. Small change, go ahead without a plan.']

CASES = r'''
#include "ofxOceanodeTimeline.h"
#include "Assistant/ofxOceanodeTimelineAssistantAgent.h"
#include "Assistant/ofxOceanodeTimelineAssistantPrompt.h"
#include "Assistant/ofxOceanodeTimelineAssistantEdits.h"
#include "Assistant/ofxOceanodeTimelineAssistantHear.h"
#include "Assistant/ofxOceanodeTimelineAssistantConvert.h"
#include "scAssistantMixer.h"
#include <chrono>
#include <fstream>
#include <thread>

namespace assistant = ofxOceanodeTimelineAssistant;

// The SC addon's provider, as far as it works without a patch.
class TestProvider : public ofxOceanodeTimelineAssistantProvider {
public:
    std::vector<std::string> knowledgeFiles() override {
        std::vector<std::string> files;
        for(const char* sub : {"nodes", "library"}) {
            std::vector<std::string> found;
            std::error_code error;
            for(std::filesystem::directory_iterator it(std::filesystem::path(SC_ASSISTANT) / sub, error), end; !error && it != end; it.increment(error))
                if(it->path().extension() == ".md") found.push_back(it->path().string());
            std::sort(found.begin(), found.end());
            files.insert(files.end(), found.begin(), found.end());
        }
        return files;
    }
    std::vector<LibraryRoot> sampleRoots() override {
        const std::string home = std::getenv("HOME");
        return {{home + "/Documents/SAMPLES/PERCUSSION/SPLICE", "SAMPLES/PERCUSSION/SPLICE", 0},
                {home + "/Documents/SAMPLES", "SAMPLES", 1}};
    }
};

int main(int, char**) {
    ofDisableDataPath(); ofSeedRandom();
    auto window = std::make_shared<ofAppNoWindow>(); ofGetMainLoop()->setCurrentWindow(window);
    auto registry = std::make_shared<ofxOceanodeNodeRegistry>();
    auto types = std::make_shared<ofxOceanodeTypesRegistry>();
    auto owner = std::make_shared<ofxOceanodeContainer>(registry, types); owner->setCanvasID("Canvas");
    auto& model = ofxOceanodeTimeline::attach(*owner);
    model.setSchedulingEnabled(false);
    { std::ifstream file(PRESET_TIMELINE); model.fromJson(ofJson::parse(file)); }
    owner->setBpm(132.0f);
    TestProvider provider;
    ofxOceanodeTimelineAssistantProviders::setProvider(&provider);

    assistant::LibraryIndex library;
    {
        std::vector<assistant::LibraryIndex::Root> roots;
        for(const auto& root : provider.sampleRoots()) roots.push_back({root.path, root.label, root.rank});
        library.scan(roots);
    }
    assistant::LiveContext context;
    context.manager = &model;
    context.root = owner.get();
    context.ref = model.allTimelines().front();
    context.library = &library;
    context.knowledgeFiles = assistant::knowledgeFiles();
    ofJson mixer;
    { std::ifstream file(PRESET_MIXER); mixer = ofJson::parse(file); }
    context.mixerOverride = [&]() { return scAssistantMixer::describe(mixer["mixerPro"], {}); };

    assistant::Agent agent;
    assistant::Agent::Config config;
    config.apiKey = ofxOceanodeAnthropic::readKey(KEY_PATH);
    if(config.apiKey.empty()) { std::cerr << "No key\n"; return 1; }
    config.system = assistant::systemPrompt(context.knowledgeFiles, TASTE_PATH, true, false, false, true);
    // The app's whole tool list (with the audio addon's), so the request the API checks here is the one the Composer sends.
    config.tools = assistant::allToolDefinitions(true);
    config.maxRounds = 24;
    agent.reset(config);
    assistant::HearSession hear;
    assistant::SoundSession sound;
    int deferredPolls = 0;
    agent.toolSummary = [](const std::string& name, const std::string& result) {
        return assistant::isEditTool(name) ? result.substr(0, std::min<size_t>(result.find('\n'), 220)) : std::string();
    };
    assistant::EditSession edits;
    auto* sequence = model.findTimeline(context.ref);
    const std::string before = model.sequenceToJson(*sequence).dump();
    auto runner = [&](const std::string& name, const nlohmann::json& input, bool& isError) {
        if(assistant::isHearTool(name)) {
            // (As a tool that finishes later would: its result comes through a poll, three frames on.)
            const std::string text = assistant::runHearTool(name, input, context, hear, [](assistant::Poll) {}, isError);
            auto frames = std::make_shared<int>(0);
            const bool failed = isError;
            agent.defer([text, failed, frames, &deferredPolls](std::string& out, bool& error) {
                ++deferredPolls;
                if(++*frames < 3) return false;
                out = text; error = failed;
                return true;
            });
            return std::string();
        }
        if(!assistant::isEditTool(name)) return assistant::runTool(name, input, context, isError);
        auto text = assistant::runEditTool(name, input, context, edits, isError);
        if(!isError) agent.markChanged();
        return text;
    };

    std::ofstream transcript(TRANSCRIPT);
    transcript << "=== system prompt: " << config.system.size() << " characters, " << context.knowledgeFiles.size() << " knowledge files\n";
    for(const auto& f : context.knowledgeFiles) transcript << "  " << f << "\n";
    // For the token count: the first message as sent.
    const auto firstBlock = assistant::contextBlock(context, "nothing selected (the whole song)", 0.0, false, true);
    { std::ofstream out(std::string(TRANSCRIPT) + ".system.txt"); out << config.system; }
    { std::ofstream out(std::string(TRANSCRIPT) + ".first.txt"); out << firstBlock; }

    const std::vector<std::string> questions = QUESTIONS;
    size_t shown = 0;
    std::vector<assistant::Usage> costs;
    for(size_t q = 0; q < questions.size(); ++q) {
        const auto block = assistant::contextBlock(context, "nothing selected (the whole song)", 0.0, false, q == 0);
        const std::string effort = q == 0 ? "medium" : "high";
        edits.beginRequest(&model, sequence, {});
        agent.send(questions[q], block + questions[q], effort);
        const auto start = std::chrono::steady_clock::now();
        while(agent.busy()) {
            edits.tick();
            agent.update(runner);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            if(std::chrono::steady_clock::now() - start > std::chrono::seconds(600)) { agent.stop(); }
        }
        agent.update(runner);
        costs.push_back(agent.requestCost());
        const auto items = agent.chat();
        for(; shown < items.size(); ++shown) {
            static const char* kinds[] = {"USER", "ASSISTANT", "PROGRESS", "TOOL", "ERROR", "INFO"};
            const auto& item = items[shown];
            const std::string line = std::string("[") + kinds[static_cast<int>(item.kind)] + "] " + item.text + "\n";
            std::cout << line;
            transcript << line;
        }
        std::cout << "-- effort " << effort << "\n" << std::flush;
    }
    { std::ofstream out(std::string(TRANSCRIPT) + ".history.json"); out << agent.history().dump(1); }
    bool ok = costs.size() == questions.size();
    for(const auto& c : costs) ok = ok && c.rounds > 0;
    if(costs.size() >= 2) {
        std::cout << "second request read " << costs[1].cacheRead << " cached tokens\n";
        ok = ok && costs[1].cacheRead > 0;
    }
    // What the edits left, and that one undo takes the last request back whole.
    const std::string after = model.sequenceToJson(*sequence).dump();
    std::cout << "timeline " << (after == before ? "unchanged" : "changed") << "; steps recorded " << assistant::recordedSteps().size() << "\n";
    if(after != before) {
        std::cout << assistant::trackDetail(*sequence, *assistant::findTrack(*sequence, "Bass"), context.songInfo(), 0.0, 8.0);
        std::cout << assistant::trackDetail(*sequence, *assistant::findTrack(*sequence, "Drums"), context.songInfo(), 0.0, 8.0);
        const bool undone = model.undoTimelineEdit(*sequence);
        std::cout << "undo: " << (undone && model.sequenceToJson(*sequence).dump() == before ? "restored exactly in one step" : "NOT restored in one step") << "\n";
    }
    std::cout << "proposals: " << hear.proposals.size() << " (deferred polls " << deferredPolls << ")\n";
    for(const auto& p : hear.proposals) std::cout << "  " << (p.kind == assistant::Proposal::Kind::Taste ? "taste: " : "note (" + p.subject + "): ") << p.text << "\n";
    std::cout << "session " << assistant::dollarsText(agent.sessionCost().dollars) << "\n";
    std::cout << (ok ? "LIVE RUN OK\n" : "LIVE RUN FAILED\n");
    return ok ? 0 : 1;
}
'''

if __name__ == '__main__':
    if not (PRESET / 'timeline.json').exists() or not KEY.exists():
        print('SKIP: preset 68 or the API key is not here')
        sys.exit(0)
    cases = CASES
    for name, value in {'PRESET_TIMELINE': str(PRESET / 'timeline.json'),
                        'PRESET_MIXER': str(PRESET / 'Macro_1/SC_Mixer_Pro_1.json'),
                        'SC_ASSISTANT': str(ADDON / 'assistant'),
                        'KEY_PATH': str(KEY),
                        'TASTE_PATH': str(ADDON.parent / 'ofxOceanodeTimeline/assistant/taste_profile_default.md'),
                        'TRANSCRIPT': str(OUT)}.items():
        cases = cases.replace(name, json.dumps(value))
    cases = cases.replace('QUESTIONS', '{' + ', '.join(json.dumps(q) for q in QUESTIONS) + '}')
    native.fixture.CASES = cases
    sources = [str(p) for p in (native.ADDON / 'src').rglob('*.cpp')]
    sources += ['src/Managers/ofxOceanodeScheduling.cpp', 'src/Controls/ofxOceanodeBaseController.cpp']
    includes = [native.ADDON / 'src', *sorted({p.parent for p in (native.ADDON / 'src').rglob('*.h')}),
                ADDON / 'src/integration']
    native.fixture.main(extra_sources=sources, extra_includes=includes)
