//
//  scTimelineChannels.h
//  ofxOceanodeSuperCollider
//
//  The timeline's channel tracks, built from SuperCollider nodes
//  (ofxOceanodeTimeline's ofxOceanodeTimelineAudioGraph.h and the plan in
//  its docs/daw-channels-plan.md). "+ Track > Instrument" on a timeline asks
//  for a node; this makes it inside the canvas's Song macro and plays it into
//  a strip of the Song's Mixer Pro, which goes to an Output.
//
//  What a SynthDef is, is read from its description when it is registered
//  (noteSynthdef): a Source with a gate or a voice mark is an instrument (a
//  drum when it has no MIDI pitch); voice SynthDefs are made with Voice Mode
//  on. Box synths are named here.
//
//  Only ofxOceanodeSuperCollider.cpp includes this (header only: nothing to
//  add to an app's project), and only with the timeline in the build.
//

#pragma once

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimeline.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeNodeRegistry.h"
#include "ofxOceanodeNodeMacro.h"
#include "Timeline/ofxOceanodeTimelineHarmony.h"
#include "timelineHarmony.h"
#include "../nodes/boxSynths/shared/scChordLink.h"
#include "../nodes/boxSynths/harmonyBox/scHarmonyBoxEngine.h"
#include "../nodes/boxSynths/chordBox/scChordBoxHarmony.h"
#include "ofxOceanodeChordNames.h"
#include "../scNode.h"
#include "../nodes/routing/scMixerPro.h"
#include "../nodes/synthdefs/scSynthdef.h"
#include "../nodes/timeline/timelineWaveTrack.h"
#include "../nodes/timeline/scPianoRollNode.h"
#include "../nodes/timeline/scMacroPins.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <map>
#include <set>

class scTimelineChannels : public ofxOceanodeTimelineAudioGraphProvider {
public:
    static scTimelineChannels& get() {
        static scTimelineChannels channels;
        return channels;
    }
    static void install() {
        ofxOceanodeTimelineAudioGraph::setProvider(&get());
        // A Timeline Harmony node's Chord output is a chord link: an
        // ArpeggiatorBox reading it gets the chords at any beat, on the beat.
        timelineHarmony::lifecycle() = [](timelineHarmony& node, bool made) {
            auto* key = &node.notesOutput();
            if(!made) { chordlink::registry().erase(key); return; }
            chordlink::Provider provider;
            provider.timed = []() { return true; };
            provider.notesAt = [&node](double beat) { return node.notesAt(beat); };
            provider.rootAt = [&node](double beat) { return node.rootAt(beat); };
            provider.chordStartAt = [&node](double beat) { return node.chordStartAt(beat); };
            provider.revision = [&node]() { return node.revision(); };
            chordlink::registry()[key] = provider;
        };
        // ChordBox's chord and scale libraries, for whatever reads typed
        // names with no libraries of its own (the timeline's Harmony track).
        if(!ofxOceanodeChordNames::shared().loaded())
            ofxOceanodeChordNames::shared().loadNames(ofToDataPath("Supercollider/Pitchclass/", true));
        // The timeline's Harmony track generates with HarmonyBox's engine.
        ofxOceanodeTimelineHarmonyTheory::generator() = [](const ofxOceanodeTimelineHarmonyTheory::GenerateRequest& request) {
            harmonybox::Engine engine;
            engine.s.style = std::clamp(request.style, 0, harmonybox::NUM_STYLES - 1);
            engine.s.key = harmonybox::pc(request.key);
            engine.s.mode = std::clamp(request.mode, 0, harmonybox::NUM_MODES - 1);
            engine.s.numChords = std::clamp(request.count, 1, harmonybox::MAX_CHORDS);
            engine.s.color = request.color;
            engine.s.extensions = request.extensions;
            engine.s.tension = request.tension;
            engine.generate(request.seed);
            std::vector<harmonybox::Chord> chords;
            for(const auto& slot : engine.slots) chords.push_back(slot.chord);
            if(static_cast<int>(chords.size()) > engine.s.numChords) chords.resize(engine.s.numChords);
            return chords;
        };
        // ...and loads ChordBox's saved progressions: its snapshots, banks and
        // presets (data/nodeSnapshots/ChordBox), each a ChordBox "state".
        ofxOceanodeTimelineHarmonyTheory::progressionSources() = []() {
            namespace theory = ofxOceanodeTimelineHarmonyTheory;
            std::vector<theory::ProgressionSource> sources;
            const std::filesystem::path dir = ofToDataPath("nodeSnapshots/ChordBox", true);
            auto add = [&](const std::string& group, const std::string& name, const std::filesystem::path& file, int slot) {
                theory::ProgressionSource source;
                source.group = group;
                source.name = name;
                source.load = [file, slot](std::vector<theory::ProgressionItem>& items, harmonybox::Key& key, std::string& note) {
                    ofJson j;
                    try { j = ofLoadJson(file.string()); } catch(...) { return false; }
                    if(slot >= 0) j = j.contains("slots") && j["slots"].is_array() && slot < (int)j["slots"].size() ? j["slots"][slot] : ofJson();
                    if(!j.is_object() || !j.contains("state") || !j["state"].is_object()) return false;
                    // One engine with the libraries, read once (its state is replaced each time).
                    static std::unique_ptr<chordbox::Engine> engine;
                    if(engine == nullptr) {
                        engine = std::make_unique<chordbox::Engine>();
                        engine->loadLibraries(ofToDataPath("Supercollider/Pitchclass/", true));
                    }
                    engine->fromJson(j["state"]);
                    engine->invalidate();
                    engine->seed = 1;
                    engine->originBeat = 0.0;
                    items = chordbox::harmonyItems(*engine, std::max(16.0, engine->lapBeats()));
                    key = chordbox::keyOf(*engine);
                    note.clear();
                    switch(engine->progressionOrder) {
                        case chordbox::ORDER_INDEX: note = "Played by index: each step once, a bar each."; break;
                        case chordbox::ORDER_RANDOM: note = "Random order: one take of it (seed 1)."; break;
                        case chordbox::ORDER_MARKOV: note = "Markov order: one take of it (seed 1)."; break;
                        default: break;
                    }
                    if(engine->useExternalScale) note += std::string(note.empty() ? "" : " ") + "Its scale came from its Scale input: read as major.";
                    if(std::none_of(engine->outputs.begin(), engine->outputs.end(), [](const auto& o) { return o.sourceMode == chordbox::SOURCE_CHORD; }))
                        note += std::string(note.empty() ? "" : " ") + "No output plays the chord.";
                    return true;
                };
                sources.push_back(std::move(source));
            };
            auto nameIn = [](const std::filesystem::path& file, const std::string& fallback) {
                try { const auto j = ofLoadJson(file.string()); if(j.is_object() && j.contains("name") && j["name"].is_string()) return j["name"].get<std::string>(); } catch(...) {}
                return fallback;
            };
            std::error_code ec;
            // Snapshots, by slot.
            for(int k = 0; k < 128; ++k) {
                const auto file = dir / ("snapshot_" + std::to_string(k) + ".json");
                if(std::filesystem::exists(file, ec)) add("ChordBox snapshots", std::to_string(k + 1) + ": " + nameIn(file, "Snapshot"), file, -1);
            }
            // Banks, each its slots.
            std::vector<std::filesystem::path> files;
            for(const auto& e : std::filesystem::directory_iterator(dir / "banks", ec))
                if(e.is_regular_file(ec) && e.path().extension() == ".json") files.push_back(e.path());
            std::sort(files.begin(), files.end());
            for(const auto& file : files) {
                ofJson j;
                try { j = ofLoadJson(file.string()); } catch(...) { continue; }
                if(!j.contains("slots") || !j["slots"].is_array()) continue;
                for(int k = 0; k < (int)j["slots"].size(); ++k) {
                    const auto& slot = j["slots"][k];
                    if(!slot.is_object() || !slot.contains("state")) continue;
                    add("ChordBox bank " + file.stem().string(), std::to_string(k + 1) + ": " + slot.value("name", std::string("Snapshot")), file, k);
                }
            }
            // Named presets.
            files.clear();
            for(const auto& e : std::filesystem::directory_iterator(dir / "Presets", ec))
                if(e.is_regular_file(ec) && e.path().extension() == ".json") files.push_back(e.path());
            std::sort(files.begin(), files.end());
            for(const auto& file : files) add("ChordBox presets", file.stem().string(), file, -1);
            return sources;
        };
    }

    // A SynthDef node was (re)registered under `nodeName`: what it is, from
    // its description. Not offered (an LFO, a router...): forgotten.
    void noteSynthdef(const std::string& nodeName, const synthdefDesc& desc) {
        const std::string family = desc.category.substr(0, desc.category.find('/'));
        bool audioIn = false, gate = false, pitch = false, voice = false;
        for(const auto& param : desc.params) {
            const auto units = param.second.find("units");
            const std::string unit = units == param.second.end() ? std::string() : units->second;
            const std::string name = lowerAscii(param.first);
            if(unit == "input") audioIn = true;
            if(unit == "voice") voice = true;
            if(name == "gate") gate = true;
            if(name == "pitch" || name == "note" || name == "midinote") pitch = true;
        }
        ofxOceanodeTimelineAudioModel model;
        model.name = nodeName;
        model.label = desc.name;
        if(family == "Source" && (gate || voice)) {
            model.role = pitch ? ofxOceanodeTimelineAudioModel::Role::Instrument : ofxOceanodeTimelineAudioModel::Role::Drum;
            model.category = desc.category.size() > 7 ? desc.category.substr(7) : std::string();
        } else if((family == "Effect" || family == "Effects" || family == "Spatial") && audioIn) {
            model.role = ofxOceanodeTimelineAudioModel::Role::Effect;
            model.category = desc.category;
        } else {
            synthdefs.erase(nodeName);
            return;
        }
        synthdefs[nodeName] = model;
    }

    std::vector<ofxOceanodeTimelineAudioModel> audioModels(ofxOceanodeContainer& canvas) override {
        std::vector<ofxOceanodeTimelineAudioModel> models;
        auto registry = canvas.getRegistry();
        if(registry == nullptr) return models;
        const auto& registered = registry->getRegisteredModels();
        using Role = ofxOceanodeTimelineAudioModel::Role;
        // Box synths first: the ones that take notes (getTimelineInstrument).
        // A name this list has wrong is simply not offered.
        static const std::vector<std::pair<const char*, Role>> boxes = {
            {"SC analogBox", Role::Instrument}, {"SC fmBox", Role::Instrument},
            {"SC WavetableBox", Role::Instrument}, {"SC AdditiveBox", Role::Instrument},
            {"SC PulsarBox", Role::Instrument}, {"SC GrainBox", Role::Instrument},
            {"SC physicalBox", Role::Instrument}, {"SC abyssBox", Role::Instrument},
            {"SC aliasingBox", Role::Instrument}, {"SC steampipeBox", Role::Instrument},
            {"SC animaBox", Role::Instrument}, {"SC polycombBox", Role::Instrument},
            {"SC polycombBetaBox", Role::Instrument},
            {"SC DrumKitBox", Role::Drum}, {"SC SampleBox", Role::Drum}, {"SC synthPercBox", Role::Drum},
        };
        for(const auto& box : boxes) {
            if(registered.count(box.first) == 0) continue;
            ofxOceanodeTimelineAudioModel model;
            model.name = box.first;
            model.label = std::string(box.first).substr(3);
            model.category = "Box Synths";
            model.role = box.second;
            models.push_back(model);
        }
        // Effects that are nodes of their own (not SynthDefs).
        static const std::vector<const char*> effectNodes = {
            "SC VelvetReverb", "SC Graphic EQ", "SC Convolution", "SC BeatRepeat Pro",
            "SC EchoBox", "SC SpectralFilterBox", "SC GrainFxBox", "SC VST"};
        for(const char* name : effectNodes) {
            if(registered.count(name) == 0) continue;
            ofxOceanodeTimelineAudioModel model;
            model.name = name;
            model.label = std::string(name).substr(3);
            model.category = "Effect Nodes";
            model.role = Role::Effect;
            models.push_back(model);
        }
        std::vector<ofxOceanodeTimelineAudioModel> defs;
        for(const auto& entry : synthdefs)
            if(registered.count(entry.first) != 0) defs.push_back(entry.second);
        std::sort(defs.begin(), defs.end(), [](const auto& a, const auto& b) {
            return a.category != b.category ? a.category < b.category : lowerAscii(a.label) < lowerAscii(b.label);
        });
        models.insert(models.end(), defs.begin(), defs.end());
        // Macros from the library that play notes (a pitch and a gate pin and
        // an audio out) or that are effects (audio in and out).
        const auto& macros = libraryMacros();
        models.insert(models.end(), macros.begin(), macros.end());
        return models;
    }

    // A channel: its graph (the synth, then the effects added later) in a
    // macro of its own in the Song, named after the track, whose audio comes
    // out of its "Out" pin into the track's Mixer Pro strip. The notes enter
    // through a Timeline Piano Roll beside the macro, cabled to its Pitch,
    // Gate and Velocity pins: routers inside take them to the synth, and
    // timestamped notes go through them as through any cable (scMacroPins.h).
    // Kits, and synths whose note inputs are not float vectors, are played
    // directly as before (the track binds the synth inside the macro).
    ofxOceanodeNodeModel* createChannel(ofxOceanodeContainer& canvas, const std::string& model, const std::string& name,
                                        const ofColor& color, int channels, std::string& error) override {
        channels = std::max(1, channels);
        if(isLibraryMacro(model)) return createMacroChannel(canvas, model, name, color, channels, error);
        auto* song = songMacro(canvas, true);
        auto inner = song == nullptr ? nullptr : song->getContainer();
        if(inner == nullptr) {
            error = "The Song macro could not be made.";
            return nullptr;
        }
        // Every change to a canvas in one canvas edit: creating a node with
        // none open would clear the canvas history.
        inner->beginCanvasEdit();
        scMixerPro* mixer = songMixer(*inner, channels);
        channels = mixerWidth(mixer, channels);   // (as wide as the mixer there: a wider synth would lose channels into its strip)
        auto* trackNode = mixer == nullptr ? nullptr : inner->createNodeFromName("Macro");
        auto* track = trackNode == nullptr ? nullptr : dynamic_cast<ofxOceanodeNodeMacro*>(&trackNode->getNodeModel());
        auto graph = track == nullptr ? nullptr : track->getContainer();
        if(graph == nullptr) {
            if(trackNode != nullptr) trackNode->deleteSelf();
            inner->endCanvasEdit();
            error = mixer == nullptr ? "The Song's Mixer Pro could not be made." : "The track's macro could not be made.";
            return nullptr;
        }
        if(track->getInspectorParameterGroup().contains("Local Name"))
            track->getInspectorParameter<std::string>("Local Name").set(name);
        graph->beginCanvasEdit();
        ofxOceanodeNode* node = graph->createNodeFromName(model);
        if(node == nullptr) {
            graph->endCanvasEdit();
            trackNode->deleteSelf();
            inner->endCanvasEdit();
            error = "No node is called \"" + model + "\".";
            return nullptr;
        }
        auto& instrument = node->getNodeModel();
        prepareInstrument(instrument, channels);
        node->getNodeGui().setPosition(glm::vec2(0.0f, 40.0f));
        nChanPin(*graph, *track, instrument, channels);

        ofxOceanodeNodeModel* played = &instrument;
        ofxOceanodeNode* playedNode = nullptr;
        if(auto* roll = notesNodeFor(*inner, *graph, *track, instrument, glm::vec2(-260.0f, 40.0f), playedNode)) played = roll;
        // The audio out of the macro.
        auto* outPin = makeRouter(*graph, *track, "Router ScBus", "Out", glm::vec2(420.0f, 40.0f));
        if(auto* output = firstAudioOutput(instrument); output != nullptr && outPin != nullptr)
            if(auto* value = scMacroPins::valueBehindPin(*outPin)) graph->createConnection(*output, *value);
        graph->endCanvasEdit();

        const int strip = mixer->claimStrip(name, color);
        trackNode->getNodeGui().setPosition(glm::vec2(0.0f, freeRowY(*inner, {trackNode, playedNode})));
        // Its notes' node on its left, on the same row.
        if(playedNode != nullptr) playedNode->getNodeGui().setPosition(trackNode->getNodeGui().getPosition() + glm::vec2(-320.0f, 0.0f));
        auto* input = mixer->stripInput(strip);
        if(input != nullptr && outPin != nullptr) inner->createConnection(*outPin, *input);
        else ofLogWarning("scTimelineChannels") << name << ": not routed to the mixer (no audio output, or the mixer is full).";
        inner->endCanvasEdit();
        return played;
    }

    // A Timeline Piano Roll beside a track macro, cabled to the instrument
    // inside it through Pitch, Gate and Velocity pins (Velocity too when the
    // synth takes none: one that takes it later, by Replace, finds it there).
    // nullptr for what takes no such notes (a kit, inputs that are not lists).
    // In canvas edits the caller has open in `inner` and `graph`.
    scPianoRollNode* notesNodeFor(ofxOceanodeContainer& inner, ofxOceanodeContainer& graph, ofxOceanodeNodeMacro& track,
                                  ofxOceanodeNodeModel& instrument, glm::vec2 pinsAt, ofxOceanodeNode*& rollNodeOut) {
        rollNodeOut = nullptr;
        ofxOceanodeTimelineInstrument notes;
        if(!instrument.getTimelineInstrument(notes) || notes.kit || !floatVector(notes.pitch) || !floatVector(notes.gate) ||
           (notes.velocity != nullptr && !floatVector(notes.velocity))) return nullptr;
        auto* rollNode = inner.createNodeFromName("Timeline Piano Roll");
        auto* roll = rollNode == nullptr ? nullptr : dynamic_cast<scPianoRollNode*>(&rollNode->getNodeModel());
        // Another model under that name: not ours, not left behind.
        if(rollNode != nullptr && roll == nullptr) rollNode->deleteSelf();
        if(roll == nullptr) return nullptr;
        int row = 0;
        auto notePin = [&](const char* pinName, ofxOceanodeAbstractParameter* output, ofxOceanodeAbstractParameter* input) {
            auto* pin = makeRouter(graph, track, "Router v_f", pinName, pinsAt + glm::vec2(0.0f, 70.0f * row++));
            if(pin == nullptr) return;
            // As wide as the synth's input (a Router v_f is 0..1: a pitch
            // would be clamped), and kept out of the macro's snapshots
            // (one must never recall a held gate).
            if(auto* r = dynamic_cast<::router<std::vector<float>>*>(scMacroPins::routerBehindPin(*pin))) {
                if(input != nullptr) {
                    auto& range = input->cast<std::vector<float>>().getParameter();
                    r->getMin().set(range.getMin());
                    r->getMax().set(range.getMax());
                } else if(std::string(pinName) == "Pitch") {
                    r->getMin().set({0.0f});
                    r->getMax().set({127.0f});
                }
                r->getSnapshotExcludeParam().set(true);
            }
            if(input != nullptr)
                if(auto* value = scMacroPins::valueBehindPin(*pin)) graph.createConnection(*value, *input);
            inner.createConnection(*output, *pin);
        };
        notePin("Pitch", roll->pitchOutput(), notes.pitch);
        notePin("Gate", roll->gateOutput(), notes.gate);
        notePin("Velocity", roll->velocityOutput(), notes.velocity);
        rollNodeOut = rollNode;
        return roll;
    }

    // An adopted instrument, wrapped into a track macro and played by the
    // timeline directly: its notes through a Timeline Piano Roll beside the
    // macro, as createChannel makes a new track's.
    ofxOceanodeNodeModel* feedNotesThroughNode(ofxOceanodeNodeModel& instrument, std::string& error) override {
        auto* track = trackMacroOf(instrument);
        auto* graph = instrument.getHostContainer();
        auto* inner = track == nullptr ? nullptr : track->getHostContainer();
        if(track == nullptr || graph == nullptr || inner == nullptr) { error = "its instrument is not in a macro of its own."; return nullptr; }
        ofxOceanodeTimelineInstrument notes;
        if(!instrument.getTimelineInstrument(notes) || notes.kit) return nullptr;   // (a kit plays from the Drum Grid as it is)
        for(auto* input : {notes.pitch, notes.gate, notes.velocity})
            if(input != nullptr && input->hasInConnection()) { error = "its " + input->getName() + " input is already fed by a cable."; return nullptr; }
        // Beside what is there: the pins left of the instrument, the roll left of the macro.
        glm::vec2 at(0.0f, 0.0f), macroAt(0.0f, 0.0f);
        ofxOceanodeNode* macroNode = nullptr;
        for(auto* node : graph->getAllModules()) if(&node->getNodeModel() == &instrument) at = node->getNodeGui().getPosition();
        for(auto* node : inner->getAllModules()) if(&node->getNodeModel() == track) { macroNode = node; macroAt = node->getNodeGui().getPosition(); }
        inner->beginCanvasEdit();
        graph->beginCanvasEdit();
        ofxOceanodeNode* rollNode = nullptr;
        auto* roll = notesNodeFor(*inner, *graph, *track, instrument, at + glm::vec2(-300.0f, 0.0f), rollNode);
        graph->endCanvasEdit();
        if(rollNode != nullptr) rollNode->getNodeGui().setPosition(macroAt + glm::vec2(-320.0f, 0.0f));
        inner->endCanvasEdit();
        if(roll == nullptr) { error = "a Timeline Piano Roll could not be made for it."; return nullptr; }
        return roll;
    }

    ofxOceanodeNodeModel* soundSource(ofxOceanodeNodeModel& node) override {
        auto* roll = dynamic_cast<scPianoRollNode*>(&node);
        if(roll == nullptr) return &node;
        // The synth behind its Gate, when its sound reaches a strip (a track
        // macro made here: the synth inside it); else the macro its Gate goes
        // into, when that is what plays into a strip (a library macro).
        auto* synth = roll->synthBehind();
        int strip = -1;
        if(synth != nullptr && mixerOf(*synth, strip) != nullptr) return synth;
        for(auto* cable : roll->gateOutput()->getOutConnections())
            if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(cable->getSinkParameter().getNodeModel()))
                if(mixerOf(*macro, strip) != nullptr) return macro;
        return synth;
    }

    bool routeToMixer(ofxOceanodeNodeModel& source, const std::string& name, const ofColor& color, int channels,
                      std::string& error) override {
        auto* canvas = source.getHostContainer();
        if(canvas == nullptr || firstAudioOutput(source) == nullptr) {
            error = "\"" + source.getParameterGroup().getName() + "\" has no audio output.";
            return false;
        }
        // The end of what it plays through by hand (synth -> effects): each
        // node whose first audio input takes the only cable from the one
        // before. That end goes to the mixer.
        ofxOceanodeNodeModel* end = &source;
        for(int guard = 0; guard < 64; ++guard) {
            auto* out = firstAudioOutput(*end);
            std::vector<ofxOceanodeAbstractConnection*> cables;
            for(const auto& cable : canvas->getAllConnections()) if(&cable->getSourceParameter() == out) cables.push_back(cable.get());
            if(cables.size() != 1) break;
            auto* next = cables.front()->getSinkParameter().getNodeModel();
            if(next == nullptr || next->getHostContainer() != canvas || next->nodeName() == "SC Output" ||
               &cables.front()->getSinkParameter() != firstAudioInput(*next) || firstAudioOutput(*next) == nullptr) break;
            end = next;
        }
        auto* out = firstAudioOutput(*end);
        auto nodeOf = [&](ofxOceanodeNodeModel* model) -> ofxOceanodeNode* {
            for(auto* node : canvas->getAllModules()) if(&node->getNodeModel() == model) return node;
            return nullptr;
        };
        bool hadMixer = false;
        for(auto* node : canvas->getAllModules()) if(dynamic_cast<scMixerPro*>(&node->getNodeModel()) != nullptr) hadMixer = true;
        canvas->beginCanvasEdit();
        scMixerPro* mixer = songMixer(*canvas, std::max(1, channels));
        const int strip = mixer == nullptr ? -1 : mixer->claimStrip(name, color);
        auto* input = strip < 0 ? nullptr : mixer->stripInput(strip);
        if(input == nullptr) {
            canvas->endCanvasEdit();
            error = mixer == nullptr ? "A Mixer Pro could not be made here." : "The Mixer Pro has no free strip.";
            return false;
        }
        // A new mixer (and its output) beside the end of the chain, not at a
        // fixed place over what is there.
        if(!hadMixer)
            if(auto* endNode = nodeOf(end); endNode != nullptr)
                if(auto* mixerNode = nodeOf(mixer)) {
                    const glm::vec2 at = endNode->getNodeGui().getPosition() + glm::vec2(340.0f, 0.0f);
                    const glm::vec2 shift = at - mixerNode->getNodeGui().getPosition();
                    mixerNode->getNodeGui().setPosition(at);
                    if(auto* mixerOut = parameterNamed(*mixer, "Out S1"))
                        for(auto* cable : mixerOut->getOutConnections())
                            if(auto* outputNode = nodeOf(cable->getSinkParameter().getNodeModel()))
                                outputNode->getNodeGui().setPosition(outputNode->getNodeGui().getPosition() + shift);
                }
        // Straight into an output node: the mixer's output plays it now.
        std::vector<ofxOceanodeAbstractConnection*> direct;
        for(const auto& cable : canvas->getAllConnections())
            if(&cable->getSourceParameter() == out)
                if(auto* sink = cable->getSinkParameter().getNodeModel(); sink != nullptr && sink->nodeName() == "SC Output")
                    direct.push_back(cable.get());
        for(auto* cable : direct) cable->deleteSelf();
        canvas->createConnection(*out, *input);
        canvas->endCanvasEdit();
        return true;
    }

    bool setChannelStrip(ofxOceanodeNodeModel& source, const std::string& name, const ofColor& color) override {
        int strip = -1;
        auto* mixer = mixerOf(source, strip);
        if(mixer == nullptr) return false;
        // A graph in a macro of its own (not the Song): the macro takes the name too.
        if(auto* track = trackMacroOf(source); track != nullptr && track->getContainer().get() != mixer->getHostContainer() &&
           track->getInspectorParameterGroup().contains("Local Name")) {
            auto& local = track->getInspectorParameter<std::string>("Local Name");
            if(local.get() != name) local.set(name);
        }
        return mixer->setStripLook(strip, name, color);
    }

    // A straight line from `source` to its strip: no node of the chain sends
    // its audio anywhere else too (a split), nor takes audio from elsewhere
    // on another input (a merge).
    bool channelPathPlain(ofxOceanodeNodeModel& source) override {
        std::vector<ofxOceanodeNodeModel*> chain;
        int strip = -1;
        if(mixerOf(source, strip, &chain) == nullptr) return true;
        for(size_t i = 0; i < chain.size(); ++i) {
            auto& node = *chain[i];
            if(auto* out = firstAudioOutput(node); out != nullptr && scMacroPins::sinksThrough(*out).size() > 1) return false;
            if(i == 0) continue;
            // A second audio input fed (the first is the chain's).
            bool first = true;
            for(auto& entry : node.getParameterGroup()) {
                auto* p = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
                if(p == nullptr || !isAudioPort(*p) || isOutput(*p)) continue;
                if(first) { first = false; continue; }
                if(p->hasInConnection()) return false;
            }
        }
        return true;
    }
    std::vector<ofxOceanodeNodeModel*> channelChain(ofxOceanodeNodeModel& source) override {
        std::vector<ofxOceanodeNodeModel*> chain;
        int strip = -1;
        mixerOf(source, strip, &chain);
        if(chain.empty()) chain.push_back(&source);
        return chain;
    }
    ofxOceanodeNodeModel* channelMixer(ofxOceanodeNodeModel& source) override {
        // Its strip is asked for right after (channelStrip): one walk for both
        int strip = -1;
        auto* mixer = mixerOf(source, strip);
        askedSource = &source;
        askedFrame = ofGetFrameNum();
        askedStrip = mixer != nullptr ? strip : -1;
        return mixer;
    }

    // A track macro's N Chan pin drives its synth and effects; nodes it does
    // not reach (a graph from before, an effect cabled by hand) are set one
    // by one, unless a cable sets theirs. The mixer too: it is the Song's.
    bool setChannelWidth(ofxOceanodeNodeModel& source, int channels) override {
        channels = std::clamp(channels, 1, 64);
        bool done = false;
        auto setFree = [&](ofxOceanodeNodeModel& model) {
            auto* nChan = parameterNamed(model, "N Chan");
            if(nChan == nullptr || nChan->valueType() != typeid(int).name() || nChan->hasInConnection()) return;
            auto& value = nChan->cast<int>().getParameter();
            if(value.get() != channels) value.set(channels);
            done = true;
        };
        if(auto* host = source.getHostContainer())
            if(auto* pin = nChanRouterIn(*host)) {
                auto& value = pin->cast<int>().getParameter();
                if(value.get() != channels) value.set(channels);
                done = true;
            }
        int strip = -1;
        std::vector<ofxOceanodeNodeModel*> chain;
        auto* mixer = mixerOf(source, strip, &chain);
        for(auto* model : chain) setFree(*model);
        if(mixer != nullptr) setFree(*mixer);
        return done;
    }

    ofxOceanodeNodeModel* createWaveChannel(ofxOceanodeContainer& canvas, const std::string& waveTrackKey,
                                            const std::string& name, const ofColor& color, int channels,
                                            std::string& error) override {
        // A Wave Track node already plays it (a hand-patched mix): leave it so.
        bool played = false;
        std::function<void(ofxOceanodeContainer&)> visit = [&](ofxOceanodeContainer& container) {
            for(auto* node : container.getAllModules()) {
                if(played) return;
                auto& model = node->getNodeModel();
                if(auto* wave = dynamic_cast<timelineWaveTrack*>(&model)) played = wave->playsTrack(waveTrackKey);
                else if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&model))
                    if(auto inner = macro->getContainer()) visit(*inner);
            }
        };
        visit(canvas);
        if(played) return nullptr;
        auto* song = songMacro(canvas, true);
        auto inner = song == nullptr ? nullptr : song->getContainer();
        if(inner == nullptr) {
            error = "The Song macro could not be made.";
            return nullptr;
        }
        // Its graph in a macro of its own, as an instrument channel's.
        inner->beginCanvasEdit();
        scMixerPro* mixer = songMixer(*inner, std::max(1, channels));
        channels = mixerWidth(mixer, channels);   // (as wide as the mixer there: a wider synth would lose channels into its strip)
        auto* trackNode = mixer == nullptr ? nullptr : inner->createNodeFromName("Macro");
        auto* track = trackNode == nullptr ? nullptr : dynamic_cast<ofxOceanodeNodeMacro*>(&trackNode->getNodeModel());
        auto graph = track == nullptr ? nullptr : track->getContainer();
        if(graph == nullptr) {
            if(trackNode != nullptr) trackNode->deleteSelf();
            inner->endCanvasEdit();
            error = "The wave track's macro could not be made.";
            return nullptr;
        }
        if(track->getInspectorParameterGroup().contains("Local Name"))
            track->getInspectorParameter<std::string>("Local Name").set(name);
        graph->beginCanvasEdit();
        auto* node = graph->createNodeFromName("SC Timeline Wave Track");
        auto* wave = node == nullptr ? nullptr : dynamic_cast<timelineWaveTrack*>(&node->getNodeModel());
        if(wave == nullptr) {
            if(node != nullptr) node->deleteSelf();
            graph->endCanvasEdit();
            trackNode->deleteSelf();
            inner->endCanvasEdit();
            error = "The wave track's node could not be made.";
            return nullptr;
        }
        wave->bindChannelTrack(waveTrackKey);
        node->getNodeGui().setPosition(glm::vec2(0.0f, 40.0f));
        nChanPin(*graph, *track, *wave, std::max(1, channels));
        auto* outPin = makeRouter(*graph, *track, "Router ScBus", "Out", glm::vec2(420.0f, 40.0f));
        if(auto* output = firstAudioOutput(*wave); output != nullptr && outPin != nullptr)
            if(auto* value = scMacroPins::valueBehindPin(*outPin)) graph->createConnection(*output, *value);
        graph->endCanvasEdit();
        const int strip = mixer->claimStrip(name, color);
        trackNode->getNodeGui().setPosition(glm::vec2(0.0f, freeRowY(*inner, {trackNode})));
        auto* input = mixer->stripInput(strip);
        if(input != nullptr && outPin != nullptr) inner->createConnection(*outPin, *input);
        inner->endCanvasEdit();
        return wave;
    }

    ofxOceanodeNodeModel* replaceNode(ofxOceanodeNodeModel& old, const std::string& model, int channels,
            const std::function<void(ofxOceanodeAbstractParameter&, ofxOceanodeAbstractParameter&)>& moved,
            std::string& error) override {
        channels = std::clamp(channels, 1, 64);   // (what it is sized to builds a SynthDef that wide)
        auto* container = old.getHostContainer();
        if(container == nullptr) { error = "Its node has no canvas."; return nullptr; }
        const auto& nodes = container->getParameterGroupNodesMap();
        const auto found = nodes.find(old.getParameterGroup().getEscapedName());
        if(found == nodes.end() || found->second == nullptr) { error = "Its node is gone."; return nullptr; }
        ofxOceanodeNode* oldNode = found->second;
        // A synth (it takes notes) or an effect (an audio input to pass on).
        ofxOceanodeTimelineInstrument oldNotes;
        const bool synth = old.getTimelineInstrument(oldNotes) && oldNotes.gate != nullptr;
        container->beginCanvasEdit();
        auto* node = createModel(*container, model);
        if(node == nullptr) {
            container->endCanvasEdit();
            error = "No node is called \"" + model + "\".";
            return nullptr;
        }
        auto& fresh = node->getNodeModel();
        if(synth) prepareInstrument(fresh, channels);
        else if(fresh.getParameterGroup().contains("N Chan") && old.getParameterGroup().contains("N Chan"))
            fresh.getParameter<int>("N Chan").set(old.getParameter<int>("N Chan").get());
        ofxOceanodeTimelineInstrument newNotes;
        fresh.getTimelineInstrument(newNotes);
        // A synth replaced by a macro from the library (no note roles): its
        // notes go to the macro's pitch and gate pins (a drone's level as the
        // gate), found by name as createMacroChannel finds them. A synth the
        // timeline played directly gets a Timeline Piano Roll beside the macro,
        // cabled to those pins, and the track's note bindings move to the roll
        // (a vector of notes cannot be bound straight to a macro's float pin).
        ofxOceanodeAbstractParameter* macroPitch = nullptr;
        ofxOceanodeAbstractParameter* macroGate = nullptr;
        ofxOceanodeAbstractParameter* macroVelocity = nullptr;
        scPianoRollNode* roll = nullptr;
        if(auto* freshMacro = dynamic_cast<ofxOceanodeNodeMacro*>(&fresh);
           synth && freshMacro != nullptr && newNotes.pitch == nullptr && newNotes.gate == nullptr) {
            macroPitch = macroPin(*freshMacro, pitchName, true);
            if(macroPitch == nullptr) macroPitch = macroPin(*freshMacro, pitchName);   // an int pitch
            macroGate = macroPin(*freshMacro, gateName);
            if(macroGate == nullptr) macroGate = macroPin(*freshMacro, levelName, true);
            macroVelocity = macroPin(*freshMacro, velocityName);
            const bool cabled = (oldNotes.pitch != nullptr && oldNotes.pitch->hasInConnection()) || oldNotes.gate->hasInConnection();
            if(!cabled && macroPitch != nullptr && macroGate != nullptr) {
                auto* rollNode = container->createNodeFromName("Timeline Piano Roll");
                roll = rollNode == nullptr ? nullptr : dynamic_cast<scPianoRollNode*>(&rollNode->getNodeModel());
                if(rollNode != nullptr && roll == nullptr) rollNode->deleteSelf();
                if(roll != nullptr) {
                    rollNode->getNodeGui().setPosition(oldNode->getNodeGui().getPosition() + glm::vec2(-320.0f, 0.0f));
                    container->createConnection(*roll->pitchOutput(), *macroPitch);
                    container->createConnection(*roll->gateOutput(), *macroGate);
                    if(macroVelocity != nullptr) container->createConnection(*roll->velocityOutput(), *macroVelocity);
                }
            }
            // Its channel count, where it has one and nothing sets it.
            if(auto* nChan = macroPin(*freshMacro, nChanName); nChan != nullptr && nChan->valueType() == typeid(int).name() && !nChan->hasInConnection())
                nChan->cast<int>().getParameter().set(channels);
        }
        // Where an old parameter goes: its role (a synth's notes, the first
        // audio input and output), else the parameter of the same name.
        // (A macro from the library has no note roles: its pins go by name.)
        const bool oldMacro = dynamic_cast<ofxOceanodeNodeMacro*>(&old) != nullptr;
        auto counterpart = [&](ofxOceanodeAbstractParameter& p) -> ofxOceanodeAbstractParameter* {
            if(&p == oldNotes.pitch) return newNotes.pitch != nullptr ? newNotes.pitch : roll != nullptr ? roll->pitchOutput() : macroPitch;
            if(&p == oldNotes.gate) return newNotes.gate != nullptr ? newNotes.gate : roll != nullptr ? roll->gateOutput() : macroGate;
            if(&p == oldNotes.velocity)
                return newNotes.velocity != nullptr ? newNotes.velocity
                     : roll != nullptr ? (macroVelocity != nullptr ? roll->velocityOutput() : nullptr) : macroVelocity;
            if(oldMacro && pitchName(p.getName()) && newNotes.pitch != nullptr) return newNotes.pitch;
            if(oldMacro && gateName(p.getName()) && newNotes.gate != nullptr) return newNotes.gate;
            if(oldMacro && velocityName(p.getName()) && newNotes.velocity != nullptr) return newNotes.velocity;
            if(&p == firstAudioInput(old)) return firstAudioInput(fresh);
            if(&p == firstAudioOutput(old)) return firstAudioOutput(fresh);
            auto* named = parameterNamed(fresh, p.getName());
            return named != nullptr && named->valueType() == p.valueType() ? named : nullptr;
        };
        // Its values, where the names match (not its ports, nor what a cable sets).
        for(auto& entry : old.getParameterGroup()) {
            auto* p = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
            if(p == nullptr || isAudioPort(*p) || isOutput(*p) || p->hasInConnection()) continue;
            if(p == oldNotes.pitch || p == oldNotes.gate || p == oldNotes.velocity) continue;
            auto* q = parameterNamed(fresh, p->getName());
            if(q == nullptr || q->valueType() != p->valueType() || isOutput(*q)) continue;
            const std::string type = p->valueType();
            if(type == typeid(float).name()) q->cast<float>().getParameter().set(p->cast<float>().getParameter().get());
            else if(type == typeid(int).name()) q->cast<int>().getParameter().set(p->cast<int>().getParameter().get());
            else if(type == typeid(bool).name()) q->cast<bool>().getParameter().set(p->cast<bool>().getParameter().get());
            else if(type == typeid(std::vector<float>).name())
                q->cast<std::vector<float>>().getParameter().set(p->cast<std::vector<float>>().getParameter().get());
            else if(type == typeid(std::vector<int>).name())
                q->cast<std::vector<int>>().getParameter().set(p->cast<std::vector<int>>().getParameter().get());
            else continue;
        }
        // Its cables, to the new node's counterparts.
        struct Cable { ofxOceanodeAbstractConnection* cable; ofxOceanodeAbstractParameter* source; ofxOceanodeAbstractParameter* sink; };
        std::vector<Cable> cables;
        for(const auto& cable : container->getAllConnections()) {
            auto& source = cable->getSourceParameter();
            auto& sink = cable->getSinkParameter();
            if(source.getNodeModel() == &old || sink.getNodeModel() == &old) cables.push_back({cable.get(), &source, &sink});
        }
        // Every parameter carried over, for the timeline (before the old one goes).
        std::set<ofxOceanodeAbstractParameter*> told;
        for(auto& entry : old.getParameterGroup())
            if(auto* p = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get()))
                if(auto* q = counterpart(*p)) { moved(*p, *q); told.insert(p); }
        for(auto& c : cables) c.cable->deleteSelf();
        for(auto& c : cables) {
            const bool fromOld = c.source->getNodeModel() == &old;
            auto* source = fromOld ? counterpart(*c.source) : c.source;
            auto* sink = fromOld ? c.sink : counterpart(*c.sink);
            if(source != nullptr && sink != nullptr) container->createConnection(*source, *sink);
        }
        // A Timeline Piano Roll before a synth that takes velocity now and
        // didn't: cabled too.
        // In a track macro: its Velocity pin's router.
        if(synth && oldNotes.velocity == nullptr && newNotes.velocity != nullptr && oldNotes.gate != nullptr)
            for(auto& c : cables)
                if(c.sink == oldNotes.gate) {
                    if(auto* roll = dynamic_cast<scPianoRollNode*>(c.source->getNodeModel()))
                        container->createConnection(*roll->velocityOutput(), *newNotes.velocity);
                    else if(dynamic_cast<abstractRouter*>(c.source->getNodeModel()) != nullptr)
                        for(auto* other : container->getAllModules())
                            if(auto* router = dynamic_cast<abstractRouter*>(&other->getNodeModel()))
                                if(router->getNameParam().get() == "Velocity")
                                    if(auto* value = scMacroPins::routerValue(*router); value != nullptr && floatVector(value))
                                        container->createConnection(*value, *newNotes.velocity);
                }
        node->getNodeGui().setPosition(oldNode->getNodeGui().getPosition());
        oldNode->deleteSelf();
        container->endCanvasEdit();
        return &fresh;
    }

    ofxOceanodeNodeModel* insertEffect(ofxOceanodeNodeModel& after, const std::string& model, std::string& error) override {
        auto* container = after.getHostContainer();
        auto* out = firstAudioOutput(after);
        if(container == nullptr || out == nullptr) {
            error = "\"" + after.getParameterGroup().getName() + "\" has no audio output to put an effect after.";
            return nullptr;
        }
        container->beginCanvasEdit();
        auto* node = createModel(*container, model);
        auto* effect = node == nullptr ? nullptr : &node->getNodeModel();
        auto* in = effect == nullptr ? nullptr : firstAudioInput(*effect);
        auto* effectOut = effect == nullptr ? nullptr : firstAudioOutput(*effect);
        if(in == nullptr || effectOut == nullptr) {
            if(node != nullptr) node->deleteSelf();
            container->endCanvasEdit();
            error = node == nullptr ? "No node is called \"" + model + "\"." : "\"" + model + "\" has no audio input and output.";
            return nullptr;
        }
        // As wide as what feeds it: a mono effect after a stereo synth would
        // drop a channel.
        auto& group = effect->getParameterGroup();
        if(group.contains("N Chan") && after.getParameterGroup().contains("N Chan"))
            effect->getParameter<int>("N Chan").set(after.getParameter<int>("N Chan").get());
        // A track macro's N Chan pin drives it, as it drives the synth.
        if(auto* nChan = parameterNamed(*effect, "N Chan"); nChan != nullptr && nChan->valueType() == typeid(int).name())
            if(auto* value = nChanRouterIn(*container)) container->createConnection(*value, *nChan);
        // The cable the chain follows (the first from that output), moved
        // after the effect.
        ofxOceanodeAbstractParameter* sink = nullptr;
        for(const auto& cable : container->getAllConnections())
            if(&cable->getSourceParameter() == out) { sink = &cable->getSinkParameter(); cable->deleteSelf(); break; }
        container->createConnection(*out, *in);
        if(sink != nullptr) container->createConnection(*effectOut, *sink);
        place(*container, after, *node);
        container->endCanvasEdit();
        return effect;
    }

    bool moveEffect(ofxOceanodeNodeModel& effect, ofxOceanodeNodeModel& after, std::string& error) override {
        // After itself: where it is (cabling it there would feed it its own output).
        if(&effect == &after) return true;
        auto* container = effect.getHostContainer();
        auto* in = firstAudioInput(effect);
        auto* out = firstAudioOutput(effect);
        auto* afterOut = firstAudioOutput(after);
        if(container == nullptr || after.getHostContainer() != container || in == nullptr || out == nullptr ||
           afterOut == nullptr || !in->hasInConnection()) {
            error = "\"" + effect.getParameterGroup().getName() + "\" can't move there.";
            return false;
        }
        // Already right after it: nothing to do.
        if(&in->getInConnection()->getSourceParameter() == afterOut) return true;
        const auto& nodes = container->getParameterGroupNodesMap();
        const auto found = nodes.find(effect.getParameterGroup().getEscapedName());
        if(found == nodes.end() || found->second == nullptr) { error = "Its node is gone."; return false; }
        container->beginCanvasEdit();
        // Out of its place: what fed it feeds what it fed.
        auto* source = &in->getInConnection()->getSourceParameter();
        std::vector<ofxOceanodeAbstractParameter*> sinks;
        std::vector<ofxOceanodeAbstractConnection*> outgoing;
        for(const auto& cable : container->getAllConnections())
            if(&cable->getSourceParameter() == out) { sinks.push_back(&cable->getSinkParameter()); outgoing.push_back(cable.get()); }
        for(auto* cable : outgoing) cable->deleteSelf();
        in->getInConnection()->deleteSelf();
        for(auto* sink : sinks) container->createConnection(*source, *sink);
        // In after `after`: it feeds the effect, the effect what `after` fed.
        ofxOceanodeAbstractParameter* next = nullptr;
        for(const auto& cable : container->getAllConnections())
            if(&cable->getSourceParameter() == afterOut) { next = &cable->getSinkParameter(); cable->deleteSelf(); break; }
        container->createConnection(*afterOut, *in);
        if(next != nullptr) container->createConnection(*out, *next);
        place(*container, after, *found->second);
        container->endCanvasEdit();
        return true;
    }

    bool removeEffect(ofxOceanodeNodeModel& effect, std::string& error) override {
        auto* container = effect.getHostContainer();
        auto* in = firstAudioInput(effect);
        auto* out = firstAudioOutput(effect);
        if(container == nullptr || in == nullptr || out == nullptr || !in->hasInConnection()) {
            error = "\"" + effect.getParameterGroup().getName() + "\" is not an effect in a chain.";
            return false;
        }
        const auto key = effect.getParameterGroup().getEscapedName();
        const auto& nodes = container->getParameterGroupNodesMap();
        const auto found = nodes.find(key);
        if(found == nodes.end() || found->second == nullptr) {
            error = "Its node is gone.";
            return false;
        }
        ofxOceanodeNode* node = found->second;
        auto* source = &in->getInConnection()->getSourceParameter();
        std::vector<ofxOceanodeAbstractParameter*> sinks;
        std::vector<ofxOceanodeAbstractConnection*> outgoing;
        for(const auto& cable : container->getAllConnections())
            if(&cable->getSourceParameter() == out) { sinks.push_back(&cable->getSinkParameter()); outgoing.push_back(cable.get()); }
        auto* incoming = in->getInConnection();
        container->beginCanvasEdit();
        for(auto* cable : outgoing) cable->deleteSelf();
        incoming->deleteSelf();
        for(auto* sink : sinks) container->createConnection(*source, *sink);
        node->deleteSelf();
        container->endCanvasEdit();
        return true;
    }

    // ── Strips, and whole channels (Delete / Duplicate track, and undo) ──
    int channelStrip(ofxOceanodeNodeModel& source) override {
        // (Only the ask that follows channelMixer's: nothing changed between.)
        if(askedSource == &source && askedFrame == ofGetFrameNum()) { askedSource = nullptr; return askedStrip; }
        askedSource = nullptr;
        int strip = -1;
        return mixerOf(source, strip) != nullptr ? strip : -1;
    }
    int stripCount(ofxOceanodeNodeModel& mixer) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro == nullptr ? 0 : pro->stripCount();
    }
    bool stripState(ofxOceanodeNodeModel& mixer, int index, ofJson& state) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        if(pro == nullptr) return false;
        state = pro->stripState(index);
        return !state.is_null();
    }
    bool removeStrip(ofxOceanodeNodeModel& mixer, int index) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->removeStrip(index);
    }
    bool insertStrip(ofxOceanodeNodeModel& mixer, int index, const ofJson& state) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->insertStrip(index, state);
    }

    // ── The mixer's structure (returns, groups, the master) ──
    SongControls songControls(ofxOceanodeContainer& canvas) override {
        SongControls controls;
        // Asked every update: the canvases are walked again only when one of
        // them gained or lost a node, when a Song loaded, and twice a second
        // besides (a macro or a router renamed).
        auto& seen = songsSeen[canvas.getCanvasID()];
        const uint64_t frame = ofGetFrameNum();
        if(seen.memoValid && !seen.check && frame < seen.lookAt && seen.rootRevision == canvas.getNodesRevision()) {
            const auto held = seen.song.lock();
            if(seen.memoNoSong ? true : (held != nullptr && held->getNodesRevision() == seen.innerRevision)) return seen.memo;
        }
        seen.memoValid = false;
        auto* song = songMacro(canvas, false);
        auto inner = song == nullptr ? nullptr : song->getContainer();
        if(inner == nullptr) {
            seen.memo = controls;
            seen.memoNoSong = true;
            seen.memoValid = true;
            seen.rootRevision = canvas.getNodesRevision();
            seen.lookAt = frame + 30;
            return controls;
        }
        // A Song just loaded (or seen for the first time: pasted) that lacks
        // controls (one made before them) gets them, once: one the user
        // deletes later stays deleted until the next track or load. An empty
        // Song is left alone (it gets them with its first track). Loads are
        // heard from the Song's own canvas, which a preset load keeps when
        // both presets have the macro.
        if(seen.song.lock() != inner) {
            seen.song = inner;
            seen.check = true;
            auto* flag = &seen.check;   // (a map's entries stay where they are)
            seen.loaded = inner->allNodesCreated.newListener([flag]() { *flag = true; });
        }
        if(seen.check) {
            seen.check = false;
            // Made now: handed over from the next ask on, so the timeline sees
            // them afresh (its own tempo and pattern stand, not their starting
            // values against what the Song before this one showed).
            if(!inner->getAllModules().empty() && songControlRouters(*song, canvas.getTransportState().bpm)) return controls;
        }
        for(auto* node : inner->getAllModules()) {
            auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel());
            if(router == nullptr) continue;
            const std::string& name = router->getNameParam().get();
            // (By name and type: a router of another type by that name is the user's.)
            if(name == kSongBpm && dynamic_cast<::router<float>*>(router) != nullptr) controls.bpm = scMacroPins::routerValue(*router);
            else if(name == kSongTranspose && dynamic_cast<::router<float>*>(router) != nullptr) controls.transpose = scMacroPins::routerValue(*router);
            else if(name == kSongTrackSwitch && dynamic_cast<::router<std::vector<int>>*>(router) != nullptr)
                controls.trackSwitch = scMacroPins::routerValue(*router);
            else if(name == kSongPattern && dynamic_cast<::router<int>*>(router) != nullptr)
                controls.pattern = scMacroPins::routerValue(*router);
        }
        seen.memo = controls;
        seen.memoNoSong = false;
        seen.memoValid = true;
        seen.rootRevision = canvas.getNodesRevision();
        seen.innerRevision = inner->getNodesRevision();
        seen.lookAt = frame + 30;
        return controls;
    }
    ofxOceanodeNodeModel* songMixer(ofxOceanodeContainer& canvas, bool make, int channels) override {
        auto* song = songMacro(canvas, make);
        auto inner = song == nullptr ? nullptr : song->getContainer();
        if(inner == nullptr) return nullptr;
        if(!make) {
            for(auto* node : inner->getAllModules())
                if(auto* mixer = dynamic_cast<scMixerPro*>(&node->getNodeModel())) return mixer;
            return nullptr;
        }
        inner->beginCanvasEdit();
        auto* mixer = songMixer(*inner, std::max(1, channels));
        inner->endCanvasEdit();
        return mixer;
    }
    int addMixerStrip(ofxOceanodeNodeModel& mixer, int kind, const std::string& name, const ofColor& color) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        if(pro == nullptr) return -1;
        return kind == 1 ? pro->addBusStrip(name, color) : kind == 2 ? pro->addReturnStrip(name, color) : -1;
    }
    void setHighlightedStrip(ofxOceanodeNodeModel& mixer, int index) override {
        if(auto* pro = dynamic_cast<scMixerPro*>(&mixer)) pro->setHighlightedStrip(index);
    }
    int takeClickedStrip(ofxOceanodeNodeModel& mixer) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro == nullptr ? -1 : pro->takeClickedStrip();
    }
    void setStripDisplayOrder(ofxOceanodeNodeModel& mixer, const std::vector<int>& order) override {
        if(auto* pro = dynamic_cast<scMixerPro*>(&mixer)) pro->setDisplayOrder(order);
    }
    int mixerStripCount(ofxOceanodeNodeModel& mixer, int kind) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        if(pro == nullptr) return 0;
        return kind == 0 ? pro->stripCount() : kind == 1 ? pro->busCount() : kind == 2 ? pro->returnCount() : 1;
    }
    bool removeLastMixerStrip(ofxOceanodeNodeModel& mixer, int kind) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->removeLastStrip(kind);
    }
    bool appendMixerStrip(ofxOceanodeNodeModel& mixer, int kind, const ofJson& state) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->appendStrip(kind, state);
    }
    bool mixerStripState(ofxOceanodeNodeModel& mixer, int kind, int index, ofJson& state) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        if(pro == nullptr) return false;
        state = pro->stripStateOf(kind, index);
        return !state.is_null();
    }
    int stripOutput(ofxOceanodeNodeModel& mixer, int strip) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro == nullptr ? 0 : pro->stripOutput(strip);
    }
    bool setStripOutput(ofxOceanodeNodeModel& mixer, int strip, int output) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->setStripOutput(strip, output);
    }
    bool stripControl(ofxOceanodeNodeModel& mixer, int kind, int index, const std::string& control, StripControl& out) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        if(pro == nullptr) return false;
        if(kind == 3) {
            if(control != "Level" || !pro->getParameterGroup().contains("Master Level")) return false;
            auto& level = pro->getParameter<std::vector<float>>("Master Level");
            out.value = level.get().empty() ? 1.0f : level.get().front();
            out.minimum = 0.0f; out.maximum = 2.0f; out.reset = 1.0f;
            return true;
        }
        if(auto* f = pro->stripFloatControl(kind, index, control)) {
            out.value = f->get(); out.minimum = f->getMin(); out.maximum = f->getMax();
            out.reset = control == "Level" ? 1.0f : control == "Pan" ? 0.0f : f->getMin();
            return true;
        }
        if(auto* b = pro->stripBoolControl(kind, index, control)) {
            out.value = b->get() ? 1.0f : 0.0f; out.toggle = true;
            return true;
        }
        return false;
    }
    bool setStripControl(ofxOceanodeNodeModel& mixer, int kind, int index, const std::string& control, float value) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        if(pro == nullptr) return false;
        if(kind == 3) {
            if(control != "Level" || !pro->getParameterGroup().contains("Master Level")) return false;
            auto& level = pro->getParameter<std::vector<float>>("Master Level");
            auto values = level.get();
            if(values.empty()) values.push_back(value);
            for(auto& v : values) v = value;
            level.set(values);
            return true;
        }
        if(auto* f = pro->stripFloatControl(kind, index, control)) { f->set(ofClamp(value, f->getMin(), f->getMax())); return true; }
        if(auto* b = pro->stripBoolControl(kind, index, control)) { b->set(value >= 0.5f); return true; }
        return false;
    }
    ofxOceanodeAbstractParameter* stripControlParameter(ofxOceanodeNodeModel& mixer, int kind, int index, const std::string& control) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro == nullptr ? nullptr : pro->timelineControl(kind, index, control).get();
    }
    ofxOceanodeAbstractParameter* stripMuteGate(ofxOceanodeNodeModel& mixer, int kind, int index) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro == nullptr ? nullptr : pro->muteGateParameter(kind, index).get();
    }
    bool setStripMuteGlide(ofxOceanodeNodeModel& mixer, int kind, int index, float milliseconds) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->setMuteGlide(kind, index, milliseconds);
    }
    // ── FX tracks (the timeline's ofxOceanodeTimelineFxTracks.inl) ──
    // FX output -> SC FeedbackNode* (InFeedback: one block, so it can play
    // back into the mixer that feeds it) -> the dry strip, and each effect
    // -> a strip of its own.
    static constexpr const char* kFxReturnModel = "SC FeedbackNode*";
    ofxOceanodeNodeModel* createFxReturn(ofxOceanodeNodeModel& mixerModel, int slot, const std::string& name,
                                         const ofColor& color, int channels, std::string& error) override {
        auto* mixer = dynamic_cast<scMixerPro*>(&mixerModel);
        auto* container = mixerModel.getHostContainer();
        if(mixer == nullptr || container == nullptr) { error = "No Mixer Pro to take the FX track."; return nullptr; }
        if(slot < 0 || slot >= scMixerPro::MAX_FX_SENDS) {
            error = "The mixer's FX outputs are all taken (" + ofToString(scMixerPro::MAX_FX_SENDS) + " FX tracks at most).";
            return nullptr;
        }
        container->beginCanvasEdit();
        mixer->ensureFxOutputs(slot + 1);
        auto* fxOut = mixer->fxOutput(slot);
        auto* node = container->createNodeFromName(kFxReturnModel);
        auto* bridge = node == nullptr ? nullptr : &node->getNodeModel();
        auto* in = bridge == nullptr ? nullptr : firstAudioInput(*bridge);
        auto* out = bridge == nullptr ? nullptr : firstAudioOutput(*bridge);
        const int strip = fxOut == nullptr || in == nullptr || out == nullptr ? -1 : mixer->claimStrip(name, color);
        auto* stripIn = strip < 0 ? nullptr : mixer->stripInput(strip);
        if(stripIn == nullptr) {
            if(node != nullptr) node->deleteSelf();
            container->endCanvasEdit();
            error = node == nullptr ? std::string("No \"") + kFxReturnModel + "\" node (its SynthDef, Utilities/Feedback, is not installed)."
                  : fxOut == nullptr ? "The mixer has no FX output." : "The Mixer Pro has no free strip.";
            return nullptr;
        }
        if(auto* nChan = parameterNamed(*bridge, "N Chan"); nChan != nullptr && nChan->valueType() == typeid(int).name())
            nChan->cast<int>().getParameter().set(std::max(1, mixerWidth(mixer, channels)));
        container->createConnection(*fxOut, *in);
        container->createConnection(*out, *stripIn);
        freshFxStrip(*mixer, strip, name, color);
        mixer->setFxRole(0, strip, 1);
        if(auto* mixerNode = nodeIn(*container, *mixer))
            node->getNodeGui().setPosition(glm::vec2(mixerNode->getNodeGui().getPosition().x - 760.0f, freeRowY(*container)));
        container->endCanvasEdit();
        return bridge;
    }
    ofxOceanodeNodeModel* addFxEffect(ofxOceanodeNodeModel& bridge, const std::string& model, const std::string& name,
                                      const ofColor& color, std::string& error) override {
        int dry = -1;
        auto* mixer = mixerOf(bridge, dry);
        auto* container = bridge.getHostContainer();
        auto* out = firstAudioOutput(bridge);
        if(mixer == nullptr || container == nullptr || out == nullptr || mixer->getHostContainer() != container) {
            error = "The FX return no longer plays into its mixer.";
            return nullptr;
        }
        container->beginCanvasEdit();
        auto* node = createModel(*container, model);
        auto* effect = node == nullptr ? nullptr : &node->getNodeModel();
        auto* in = effect == nullptr ? nullptr : firstAudioInput(*effect);
        auto* effectOut = effect == nullptr ? nullptr : firstAudioOutput(*effect);
        const int strip = in == nullptr || effectOut == nullptr ? -1 : mixer->claimStrip(name, color);
        auto* stripIn = strip < 0 ? nullptr : mixer->stripInput(strip);
        if(stripIn == nullptr) {
            if(node != nullptr) node->deleteSelf();
            container->endCanvasEdit();
            error = node == nullptr ? "No node is called \"" + model + "\"."
                  : in == nullptr || effectOut == nullptr ? "\"" + model + "\" has no audio input and output." : "The Mixer Pro has no free strip.";
            return nullptr;
        }
        auto& group = effect->getParameterGroup();
        if(group.contains("N Chan") && bridge.getParameterGroup().contains("N Chan"))
            effect->getParameter<int>("N Chan").set(bridge.getParameter<int>("N Chan").get());
        // BeatRepeat Pro's Limiter looks 10 ms ahead: on, everything it plays
        // (its repeats too) is 10 ms late against the dry it crossfades with
        // (tools/fx_track/beatrepeat_sync_test.py). The mixer's master guards the level.
        if(model == "SC BeatRepeat Pro")
            if(auto* limiter = parameterNamed(*effect, "Limiter"); limiter != nullptr && limiter->valueType() == typeid(bool).name())
                limiter->cast<bool>().getParameter().set(false);
        container->createConnection(*out, *in);
        container->createConnection(*effectOut, *stripIn);
        freshFxStrip(*mixer, strip, name, color);
        mixer->setFxRole(0, strip, 2);
        // Under the return, one row per effect.
        if(auto* bridgeNode = nodeIn(*container, bridge))
            node->getNodeGui().setPosition(glm::vec2(bridgeNode->getNodeGui().getPosition().x + 380.0f,
                                                     std::max(bridgeNode->getNodeGui().getPosition().y, freeRowY(*container))));
        container->endCanvasEdit();
        return effect;
    }
    bool removeFxEffect(ofxOceanodeNodeModel& first, std::string& error) override {
        int strip = -1;
        std::vector<ofxOceanodeNodeModel*> chain;
        auto* mixer = mixerOf(first, strip, &chain);
        auto* container = first.getHostContainer();
        if(container == nullptr) { error = "Its node is gone."; return false; }
        std::vector<ofxOceanodeNode*> nodes;
        // (Without a strip the walk ends wherever its cables do, on nodes
        // that are not the effect's: only the effect itself goes then.)
        if(mixer == nullptr) chain.assign(1, &first);
        for(auto* model : chain)
            if(model->getHostContainer() == container)
                if(auto* node = nodeIn(*container, *model)) nodes.push_back(node);
        if(nodes.empty()) { error = "Its node is gone."; return false; }
        container->beginCanvasEdit();
        for(auto* node : nodes) node->deleteSelf();
        if(mixer != nullptr && strip >= 0) mixer->setFxRole(0, strip, 0);
        container->endCanvasEdit();
        return true;
    }
    bool setFxRoutes(ofxOceanodeNodeModel& mixer, int slot, const std::vector<std::pair<int, int>>& strips) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->setFxRoutes(slot, strips);
    }
    uint64_t fxRouteEpoch(ofxOceanodeNodeModel& mixer) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr ? pro->fxRouteEpoch() : 0;
    }
    bool setFxStripRole(ofxOceanodeNodeModel& mixer, int kind, int index, int role) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->setFxRole(kind, index, role);
    }
    // A strip claimed for an FX track (perhaps one left unpatched, with its
    // old settings): unity, centred, nothing on, no sends.
    // A stereo strip's centred balance is -3 dB (equal-power law): the sound
    // already went through its own strip, so these take +3 dB back and the
    // dry path is the level it was (tools/fx_track/routing_test.py).
    static void freshFxStrip(scMixerPro& mixer, int strip, const std::string& name, const ofColor& color) {
        ofJson state;
        state["name"] = name;
        state["color"] = {color.r, color.g, color.b};
        state["level"] = mixerWidth(&mixer, 2) == 2 ? std::sqrt(2.0f) : 1.0f;
        state["balance"] = 0.0f;
        mixer.setStripState(strip, state);
    }
    static ofxOceanodeNode* nodeIn(ofxOceanodeContainer& container, ofxOceanodeNodeModel& model) {
        const auto& nodes = container.getParameterGroupNodesMap();
        const auto found = nodes.find(model.getParameterGroup().getEscapedName());
        return found == nodes.end() ? nullptr : found->second;
    }
    bool setMixerStripLook(ofxOceanodeNodeModel& mixer, int kind, int index, const std::string& name, const ofColor& color) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro != nullptr && pro->setStripLookOf(kind, index, name, color);
    }
    float mixerStripLevel(ofxOceanodeNodeModel& mixer, int kind, int index) override {
        auto* pro = dynamic_cast<scMixerPro*>(&mixer);
        return pro == nullptr ? -1.0f : pro->stripLevelOf(kind, index);
    }

    // The nodes beside the mixer that make a channel: its track macro (or,
    // for a graph still loose in the Song, its synth and effects), and the
    // notes' nodes feeding them (a Timeline Piano Roll). In the mixer's canvas.
    static std::vector<ofxOceanodeNode*> channelNodes(ofxOceanodeNodeModel& source, scMixerPro& mixer) {
        auto* host = mixer.getHostContainer();
        std::vector<ofxOceanodeNode*> nodes;
        if(host == nullptr) return nodes;
        const auto& byName = host->getParameterGroupNodesMap();
        auto add = [&](ofxOceanodeNodeModel* model) {
            if(model == nullptr || model->getHostContainer() != host) return;
            const auto found = byName.find(model->getParameterGroup().getEscapedName());
            if(found != byName.end() && found->second != nullptr &&
               std::find(nodes.begin(), nodes.end(), found->second) == nodes.end()) nodes.push_back(found->second);
        };
        std::vector<ofxOceanodeNodeModel*> graph;
        if(auto* track = trackMacroOf(source); track != nullptr && track->getContainer().get() != host) {
            // (A macro inside the track macro: climb to the one in the mixer's canvas.)
            ofxOceanodeNodeModel* top = track;
            while(top != nullptr && top->getHostContainer() != host) top = trackMacroOf(*top);
            graph.push_back(top);
        } else {
            int strip = -1;
            mixerOf(source, strip, &graph);
        }
        for(auto* model : graph) add(model);
        // What feeds them notes: a Piano Roll node cabled to them.
        for(const auto& cable : host->getAllConnections()) {
            auto* from = cable->getSourceParameter().getNodeModel();
            auto* to = cable->getSinkParameter().getNodeModel();
            if(dynamic_cast<scPianoRollNode*>(from) != nullptr && std::find(graph.begin(), graph.end(), to) != graph.end()) add(from);
        }
        return nodes;
    }

    bool removeChannel(ofxOceanodeNodeModel& source, std::string& error) override {
        int strip = -1;
        auto* mixer = mixerOf(source, strip);
        if(mixer == nullptr) { error = "Its sound reaches no mixer: delete its nodes on the canvas."; return false; }
        auto nodes = channelNodes(source, *mixer);
        auto* host = mixer->getHostContainer();
        if(nodes.empty() || host == nullptr) { error = "Nothing of its graph to delete."; return false; }
        host->beginCanvasEdit();
        for(auto* node : nodes) node->deleteSelf();
        host->endCanvasEdit();
        return true;
    }

    ofxOceanodeNodeModel* duplicateChannel(ofxOceanodeNodeModel& source, const std::string& name, const ofColor& color,
                                           std::vector<std::pair<ofxOceanodeNodeModel*, ofxOceanodeNodeModel*>>& copies,
                                           std::string& error) override {
        int strip = -1;
        auto* mixer = mixerOf(source, strip);
        auto* host = mixer == nullptr ? nullptr : mixer->getHostContainer();
        if(host == nullptr) { error = "Its sound reaches no mixer: copy its nodes on the canvas."; return nullptr; }
        const auto nodes = channelNodes(source, *mixer);
        if(nodes.empty()) { error = "Nothing of its graph to copy."; return nullptr; }
        // Copied and pasted with the cables between them, below everything.
        const float bottom = freeRowY(*host) - 160.0f;   // (pasted at bottom + 160: below everything)
        for(auto* node : host->getAllModules()) node->getNodeGui().setSelected(false);
        float left = nodes.front()->getNodeGui().getPosition().x;
        for(auto* node : nodes) {
            node->getNodeGui().setSelected(true);
            left = std::min(left, node->getNodeGui().getPosition().x);
        }
        const auto before = host->getAllModules();
        host->beginCanvasEdit();
        const bool pasted = host->copySelectedModulesWithConnections() &&
                            host->pasteModulesAndConnectionsInPosition(glm::vec2(left, bottom + 160.0f), false);
        std::vector<ofxOceanodeNode*> made;
        for(auto* node : host->getAllModules())
            if(std::find(before.begin(), before.end(), node) == before.end()) made.push_back(node);
        for(auto* node : host->getAllModules()) node->getNodeGui().setSelected(false);
        if(!pasted || made.size() != nodes.size()) {
            for(auto* node : made) node->deleteSelf();
            host->endCanvasEdit();
            error = "Its graph could not be copied.";
            return nullptr;
        }
        // Old -> copy: by type, in the order of their numbers (as pasting numbers them).
        auto byType = [](std::vector<ofxOceanodeNode*> list) {
            std::sort(list.begin(), list.end(), [](ofxOceanodeNode* a, ofxOceanodeNode* b) {
                auto& x = a->getNodeModel(); auto& y = b->getNodeModel();
                return x.nodeName() == y.nodeName() ? x.getNumIdentifier() < y.getNumIdentifier() : x.nodeName() < y.nodeName();
            });
            return list;
        };
        const auto olds = byType(nodes), news = byType(made);
        copies.clear();
        for(size_t i = 0; i < olds.size(); i++) copies.emplace_back(&olds[i]->getNodeModel(), &news[i]->getNodeModel());
        // The copy's sound source: the synth's copy (in the copied macro, by
        // its name there; else the copy of the loose synth).
        ofxOceanodeNodeModel* fresh = nullptr;
        ofxOceanodeAbstractParameter* out = nullptr;
        for(auto& [old, copy] : copies) {
            if(old == &source) { fresh = copy; }
            auto* oldMacro = dynamic_cast<ofxOceanodeNodeMacro*>(old);
            auto* newMacro = dynamic_cast<ofxOceanodeNodeMacro*>(copy);
            if(oldMacro != nullptr && newMacro != nullptr) {
                if(newMacro->getInspectorParameterGroup().contains("Local Name"))
                    newMacro->getInspectorParameter<std::string>("Local Name").set(name);
                if(source.getHostContainer() == oldMacro->getContainer().get() && newMacro->getContainer() != nullptr) {
                    const auto& inside = newMacro->getContainer()->getParameterGroupNodesMap();
                    const auto found = inside.find(source.getParameterGroup().getEscapedName());
                    if(found != inside.end() && found->second != nullptr) fresh = &found->second->getNodeModel();
                }
                out = macroAudioPin(*newMacro, true);
            }
        }
        // A loose graph: the copy of its last node plays into the strip.
        if(out == nullptr) {
            std::vector<ofxOceanodeNodeModel*> chain;
            int ignored = -1;
            mixerOf(source, ignored, &chain);
            for(auto& [old, copy] : copies) if(!chain.empty() && old == chain.back()) out = firstAudioOutput(*copy);
        }
        const ofJson state = mixer->stripState(strip);
        const int newStrip = mixer->claimStrip(name, color);
        if(newStrip >= 0 && state.is_object()) {
            auto look = state;
            look["name"] = name;
            look["color"] = {color.r, color.g, color.b};
            mixer->setStripState(newStrip, look);
        }
        if(auto* input = mixer->stripInput(newStrip); input != nullptr && out != nullptr) host->createConnection(*out, *input);
        else ofLogWarning("scTimelineChannels") << name << ": the copy is not routed to the mixer (no audio out, or the mixer is full).";
        host->endCanvasEdit();
        if(fresh == nullptr) error = "Its graph was copied, but its synth wasn't found in the copy.";
        return fresh;
    }

    // The mixer strip `source`'s audio reaches, through any effects on the
    // way (by whichever of a node's cables leads there); nullptr when it
    // reaches none.
    // chain (optional): the nodes passed on the way, `source` first.
    // The audio crosses macro edges on the way (a channel's synth and
    // effects in the track's macro, its strip outside): through the routers
    // and pins, which are not in the chain (scMacroPins.h).
    static scMixerPro* mixerOf(ofxOceanodeNodeModel& source, int& strip,
                               std::vector<ofxOceanodeNodeModel*>* chain = nullptr) {
        if(source.getHostContainer() == nullptr) return nullptr;
        // The path that reaches a strip, whichever cable of a node leads
        // there (one cabled first to a scope and then to its effects too).
        std::set<ofxOceanodeNodeModel*> seen;
        std::vector<ofxOceanodeNodeModel*> path;
        if(auto* mixer = mixerBehind(source, strip, seen, path)) {
            if(chain != nullptr) chain->insert(chain->end(), path.begin(), path.end());
            return mixer;
        }
        // No strip: the nodes down each node's first cable, as far as it goes.
        if(chain != nullptr) {
            seen.clear();
            ofxOceanodeNodeModel* at = &source;
            while(at != nullptr && seen.insert(at).second) {
                chain->push_back(at);
                ofxOceanodeNodeModel* next = nullptr;
                for(auto* output : audioOutputs(*at)) {
                    for(auto* sink : scMacroPins::sinksThrough(*output))
                        if(next == nullptr) next = sink->getNodeModel();
                }
                at = next;
            }
        }
        return nullptr;
    }
    static scMixerPro* mixerBehind(ofxOceanodeNodeModel& at, int& strip, std::set<ofxOceanodeNodeModel*>& seen,
                                   std::vector<ofxOceanodeNodeModel*>& path) {
        if(!seen.insert(&at).second) return nullptr;
        path.push_back(&at);
        // Every audio output, in order: a node's first one may be a side
        // output nothing is cabled to (a compressor's gain reduction), with
        // the sound leaving by the next.
        std::vector<ofxOceanodeNodeModel*> onward;
        for(auto* output : audioOutputs(at)) {
            for(auto* sink : scMacroPins::sinksThrough(*output)) {
                if(auto* mixer = dynamic_cast<scMixerPro*>(sink->getNodeModel())) {
                    const int found = mixer->stripOfInput(*sink);
                    if(found >= 0) { strip = found; return mixer; }
                }
                if(sink->getNodeModel() != nullptr) onward.push_back(sink->getNodeModel());
            }
        }
        for(auto* next : onward)
            if(auto* mixer = mixerBehind(*next, strip, seen, path)) return mixer;
        path.pop_back();
        return nullptr;
    }

private:
    ofxOceanodeNodeModel* askedSource = nullptr;   // channelMixer's last ask and its strip
    int askedStrip = -1;
    uint64_t askedFrame = 0;
    std::map<std::string, ofxOceanodeTimelineAudioModel> synthdefs;

    // ── Macros from the library ──
    // Listed as "macro:<its folder>"; made as the canvas makes them.
    static constexpr const char* kMacroPrefix = "macro:";
    static bool isLibraryMacro(const std::string& model) { return model.rfind(kMacroPrefix, 0) == 0; }
    // Lower case, ASCII only (ofToLower builds a std::locale on every call:
    // too slow inside a sort's comparisons or a check made every frame).
    static std::string lowerAscii(std::string text) {
        for(char& ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return text;
    }
    // A channel preset: a track graph saved as a macro with its strip's
    // settings beside it (timeline_channel.json, written by the timeline's
    // Save track graph). The new strip takes its sound (level, pan, EQ,
    // dynamics, effects), not where it goes, its channel adapter nor its look.
    static void applyChannelPreset(scMixerPro& mixer, int strip, const std::string& macroFolder) {
        const std::string file = ofFilePath::join(macroFolder, "timeline_channel.json");
        if(strip < 0 || !ofFile::doesFileExist(file)) return;
        const ofJson preset = ofLoadJson(file);
        if(!preset.is_object() || !preset.contains("strip") || !preset["strip"].is_object()) return;
        ofJson state = mixer.stripState(strip);
        if(!state.is_object()) return;
        for(const auto& [key, value] : preset["strip"].items())
            if(key != "name" && key != "color" && key != "output" && key != "sidechain" && key != "sidechainMore" && key != "mute" && key != "solo" && key != "server" &&
               key != "adapt")   // (the channel adapter depends on the widths there)
                state[key] = value;
        mixer.setStripState(strip, state);
    }
    static ofxOceanodeNode* createModel(ofxOceanodeContainer& container, const std::string& model) {
        if(!isLibraryMacro(model)) return container.createNodeFromName(model);
        const std::string path = model.substr(std::strlen(kMacroPrefix));
        auto registry = container.getRegistry();
        auto created = registry == nullptr || !ofDirectory(path).exists() ? nullptr : registry->create("Macro");
        return created == nullptr ? nullptr : &container.createNode(std::move(created), path);
    }
    // A router's name as the matching reads it: lower case, letters only ("pitch[]" is "pitch").
    static std::string plainName(const std::string& name) {
        std::string out;
        for(char c : name) if(std::isalpha(static_cast<unsigned char>(c))) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    }
    static bool pitchName(const std::string& name) {
        static const std::set<std::string> names = {"pitch", "pitches", "pitchin", "note", "notes", "midinote"};
        return names.count(plainName(name)) > 0;
    }
    static bool gateName(const std::string& name) {
        static const std::set<std::string> names = {"gate", "gates", "gatein"};
        return names.count(plainName(name)) > 0;
    }
    // A drone's loudness (a macro with no gate: its level is played as one).
    static bool levelName(const std::string& name) {
        static const std::set<std::string> names = {"level", "levels", "amp", "amps", "amplitude", "gain", "volume", "vol"};
        return names.count(plainName(name)) > 0;
    }
    static bool velocityName(const std::string& name) {
        static const std::set<std::string> names = {"velocity", "velocities", "vel", "velocityin"};
        return names.count(plainName(name)) > 0;
    }
    static bool nChanName(const std::string& name) {
        static const std::set<std::string> names = {"nchan", "nch", "channels", "numchannels"};
        return names.count(plainName(name)) > 0;
    }
    static bool numberRouterType(const std::string& type) { return type == "v_f" || type == "f" || type == "v_i" || type == "i"; }

    // The library's macros that fit a channel, read from their files (the
    // routers' names and types, and which audio routers are fed from inside:
    // outs, or feed inside: ins). Once per reading of the library.
    static const std::vector<ofxOceanodeTimelineAudioModel>& libraryMacros() {
        static std::weak_ptr<macroCategory> read;
        static std::vector<ofxOceanodeTimelineAudioModel> found;
        const auto tree = ofxOceanodeShared::getMacroDirectoryStructure();
        if(read.lock() == tree) return found;
        read = tree;
        found.clear();
        std::function<void(const std::shared_ptr<macroCategory>&, const std::string&)> visit =
            [&](const std::shared_ptr<macroCategory>& category, const std::string& where) {
                if(category == nullptr) return;
                for(const auto& child : category->categories)
                    visit(child, where.empty() ? child->name : where + " / " + child->name);
                for(const auto& [macroName, folder] : category->macros) {
                    using Role = ofxOceanodeTimelineAudioModel::Role;
                    bool pitch = false, gate = false, level = false, audioIn = false, audioOut = false;
                    std::set<std::string> busRouters;
                    ofDirectory dir(folder);
                    dir.allowExt("json");
                    dir.listDir();
                    for(const auto& file : dir.getFiles()) {
                        const std::string base = file.getBaseName();
                        if(base.rfind("Router_", 0) != 0) continue;
                        const auto lastUnderscore = base.rfind('_');
                        if(lastUnderscore == std::string::npos || lastUnderscore <= 7) continue;
                        const std::string type = base.substr(7, lastUnderscore - 7);
                        if(type == "ScBus") { busRouters.insert(base); continue; }
                        if(!numberRouterType(type)) continue;
                        const ofJson json = ofLoadJson(file.getAbsolutePath());
                        const std::string name = json.is_object() && json.contains("Name") && json["Name"].is_string()
                                                     ? json["Name"].get<std::string>() : std::string();
                        // (An int pitch too: the roll's float pitch cables into it.)
                        if(pitchName(name) && (type == "v_f" || type == "f" || type == "v_i" || type == "i")) pitch = true;
                        if(gateName(name)) gate = true;
                        if(levelName(name) && (type == "v_f" || type == "f")) level = true;
                    }
                    if(busRouters.empty()) continue;
                    const ofJson connections = ofLoadJson(folder + "/connections.json");
                    if(connections.is_object())
                        for(const auto& [source, parameters] : connections.items()) {
                            if(busRouters.count(source) > 0) audioIn = true;
                            if(!parameters.is_object()) continue;
                            for(const auto& [parameter, sinks] : parameters.items()) {
                                if(!sinks.is_object()) continue;
                                for(const auto& [sink, sinkParameters] : sinks.items())
                                    if(busRouters.count(sink) > 0) audioOut = true;
                            }
                        }
                    if(!audioOut) continue;
                    ofxOceanodeTimelineAudioModel model;
                    model.name = kMacroPrefix + folder;
                    model.label = macroName;
                    model.category = "Macros" + (where.empty() ? std::string() : " / " + where);
                    // A drone (pitch and a level, no gate: SUPERSAW_BASS) plays
                    // too, its level opened by the notes (one at a time).
                    if(pitch && (gate || level)) model.role = Role::Instrument;
                    else if(audioIn && !gate) model.role = Role::Effect;
                    else continue;
                    found.push_back(model);
                }
            };
        visit(tree, "");
        return found;
    }
    // A macro's audio pin: its out (an audio router fed from inside), or its
    // in (one that feeds inside); nullptr when none.
    static ofxOceanodeAbstractParameter* macroAudioPin(ofxOceanodeNodeMacro& macro, bool out) {
        auto inside = macro.getContainer();
        if(inside == nullptr) return nullptr;
        for(auto* node : inside->getAllModules()) {
            auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel());
            auto* value = router == nullptr ? nullptr : scMacroPins::routerValue(*router);
            if(value == nullptr || !isAudioPort(*value)) continue;
            if(out ? !value->hasInConnection() : value->getOutConnections().empty()) continue;
            if(auto* pin = scMacroPins::pinNamed(macro, router->getNameParam().get())) return pin;
        }
        return nullptr;
    }
    // The pin of the first router inside `macro` whose name `named` takes.
    // floats: only a float or float vector router (a pitch).
    static ofxOceanodeAbstractParameter* macroPin(ofxOceanodeNodeMacro& macro, const std::function<bool(const std::string&)>& named,
                                                  bool floats = false) {
        auto inside = macro.getContainer();
        if(inside == nullptr) return nullptr;
        for(auto* node : inside->getAllModules())
            if(auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel()))
                if(named(router->getNameParam().get())) {
                    auto* value = scMacroPins::routerValue(*router);
                    if(floats && (value == nullptr || (value->valueType() != typeid(float).name() &&
                                                       value->valueType() != typeid(std::vector<float>).name()))) continue;
                    if(auto* pin = scMacroPins::pinNamed(macro, router->getNameParam().get())) return pin;
                }
        return nullptr;
    }

    // A channel from a library macro: the macro in the Song, named after the
    // track, its notes through a Timeline Piano Roll cabled to its pitch,
    // gate (and velocity) pins, its audio out into the track's strip.
    ofxOceanodeNodeModel* createMacroChannel(ofxOceanodeContainer& canvas, const std::string& model, const std::string& name,
                                             const ofColor& color, int channels, std::string& error) {
        auto* song = songMacro(canvas, true);
        auto inner = song == nullptr ? nullptr : song->getContainer();
        if(inner == nullptr) { error = "The Song macro could not be made."; return nullptr; }
        inner->beginCanvasEdit();
        scMixerPro* mixer = songMixer(*inner, channels);
        channels = mixerWidth(mixer, channels);   // (as wide as the mixer there: a wider synth would lose channels into its strip)
        auto* trackNode = mixer == nullptr ? nullptr : createModel(*inner, model);
        auto* track = trackNode == nullptr ? nullptr : dynamic_cast<ofxOceanodeNodeMacro*>(&trackNode->getNodeModel());
        if(track == nullptr) {
            if(trackNode != nullptr) trackNode->deleteSelf();
            inner->endCanvasEdit();
            error = mixer == nullptr ? "The Song's Mixer Pro could not be made." : "The macro could not be loaded.";
            return nullptr;
        }
        if(track->getInspectorParameterGroup().contains("Local Name"))
            track->getInspectorParameter<std::string>("Local Name").set(name);
        auto* pitchPin = macroPin(*track, pitchName, true);
        if(pitchPin == nullptr) pitchPin = macroPin(*track, pitchName);   // an int pitch
        auto* gatePin = macroPin(*track, gateName);
        // No gate: a drone, its level played as the gate.
        if(gatePin == nullptr) gatePin = macroPin(*track, levelName, true);
        auto* velocityPin = macroPin(*track, velocityName);
        auto* outPin = macroAudioPin(*track, true);
        auto* rollNode = inner->createNodeFromName("Timeline Piano Roll");
        auto* roll = rollNode == nullptr ? nullptr : dynamic_cast<scPianoRollNode*>(&rollNode->getNodeModel());
        auto fail = [&](const std::string& why) -> ofxOceanodeNodeModel* {
            if(rollNode != nullptr) rollNode->deleteSelf();
            trackNode->deleteSelf();
            inner->endCanvasEdit();
            error = why;
            return nullptr;
        };
        if(roll == nullptr) return fail("The Timeline Piano Roll node could not be made.");
        if(pitchPin == nullptr || gatePin == nullptr || outPin == nullptr)
            return fail("\"" + name + "\" has no pitch and gate pins, or no audio out.");
        // (An int pitch too: core cables floats into ints.)
        if(inner->createConnection(*roll->pitchOutput(), *pitchPin) == nullptr ||
           inner->createConnection(*roll->gateOutput(), *gatePin) == nullptr)
            return fail("\"" + name + "\": its pitch or gate pin takes no notes from the piano roll.");
        if(velocityPin != nullptr) inner->createConnection(*roll->velocityOutput(), *velocityPin);
        // Its controls of the notes' node (the arp's, saved as pins named
        // after them): cabled out to the new one again.
        for(auto& entry : track->getParameterGroup()) {
            auto* pin = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
            if(pin == nullptr || pin->hasOutConnections()) continue;
            auto* target = parameterNamed(*roll, pin->getName());
            if(target == nullptr || target->valueType() != pin->valueType() || isOutput(*target) || target->hasInConnection()) continue;
            inner->createConnection(*pin, *target);
        }
        // Its channel count, where it has one ("N Chan", "nCh"...) and nothing sets it.
        if(auto* nChan = macroPin(*track, nChanName); nChan != nullptr && nChan->valueType() == typeid(int).name() && !nChan->hasInConnection())
            nChan->cast<int>().getParameter().set(channels);
        const int strip = mixer->claimStrip(name, color);
        applyChannelPreset(*mixer, strip, model.substr(std::strlen(kMacroPrefix)));
        trackNode->getNodeGui().setPosition(glm::vec2(0.0f, freeRowY(*inner, {trackNode, rollNode})));
        rollNode->getNodeGui().setPosition(trackNode->getNodeGui().getPosition() + glm::vec2(-320.0f, 0.0f));
        if(auto* input = mixer->stripInput(strip)) inner->createConnection(*outPin, *input);
        else ofLogWarning("scTimelineChannels") << name << ": not routed to the mixer (the mixer is full).";
        inner->endCanvasEdit();
        return roll;
    }

    // Where a new track's nodes go in the Song: below every node already in
    // the tracks' columns (left of the mixer), by their drawn height (or an
    // estimate for one not drawn yet), so nothing lands on anything.
    static float freeRowY(ofxOceanodeContainer& song, const std::vector<ofxOceanodeNode*>& skip = {}) {
        float bottom = 0.0f;
        bool any = false;
        for(auto* node : song.getAllModules()) {
            if(std::find(skip.begin(), skip.end(), node) != skip.end()) continue;
            if(dynamic_cast<scMixerPro*>(&node->getNodeModel()) != nullptr) continue;
            auto& gui = node->getNodeGui();
            const glm::vec2 at = gui.getPosition();
            if(at.x >= 480.0f) continue;   // the mixer's and the output's column
            float height = gui.getRectangle().getHeight();
            if(height < 1.0f) height = 40.0f + 22.0f * static_cast<float>(node->getParameters().size());
            bottom = std::max(bottom, at.y + height);
            any = true;
        }
        return any ? bottom + 40.0f : 40.0f;
    }

    // A router of that type in a macro's canvas, named: its pin on the macro
    // (nullptr when it could not be made).
    static ofxOceanodeAbstractParameter* makeRouter(ofxOceanodeContainer& graph, ofxOceanodeNodeMacro& macro,
                                                    const std::string& type, const std::string& pinName, glm::vec2 at) {
        auto* node = graph.createNodeFromName(type);
        auto* router = node == nullptr ? nullptr : dynamic_cast<abstractRouter*>(&node->getNodeModel());
        if(router == nullptr) {
            if(node != nullptr) node->deleteSelf();
            return nullptr;
        }
        node->getNodeGui().setPosition(at);
        router->getNameParam().set(pinName);
        return scMacroPins::pinNamed(macro, router->getNameParam().get());
    }
    // One "N Chan" for a track's whole graph: a pin cabled inside to the
    // first node's (and to each effect's as they are added: insertEffect).
    // Made only when that node has one.
    static void nChanPin(ofxOceanodeContainer& graph, ofxOceanodeNodeMacro& track, ofxOceanodeNodeModel& first, int channels) {
        auto* nChan = parameterNamed(first, "N Chan");
        if(nChan == nullptr || nChan->valueType() != typeid(int).name()) return;
        auto* pin = makeRouter(graph, track, "Router i", "N Chan", glm::vec2(-260.0f, 250.0f));
        auto* count = pin == nullptr ? nullptr : dynamic_cast<::router<int>*>(scMacroPins::routerBehindPin(*pin));
        if(count == nullptr) return;
        count->getMin().set(1);
        count->getMax().set(64);
        count->getValue().set(channels);
        graph.createConnection(*scMacroPins::routerValue(*count), *nChan);
    }
    // The Value of the "N Chan" router in a canvas (a channel's track
    // macro); nullptr when none.
    static ofxOceanodeAbstractParameter* nChanRouterIn(ofxOceanodeContainer& canvas) {
        for(auto* node : canvas.getAllModules())
            if(auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel()))
                if(nChanName(router->getNameParam().get()) && dynamic_cast<::router<int>*>(router) != nullptr)
                    return scMacroPins::routerValue(*router);
        return nullptr;
    }
    // The macro a node's canvas is (a channel's track macro); nullptr at the top.
    static ofxOceanodeNodeMacro* trackMacroOf(ofxOceanodeNodeModel& node) {
        return scMacroPins::macroHolding(node.getHostContainer());
    }

    static bool floatVector(ofxOceanodeAbstractParameter* parameter) {
        return parameter != nullptr && parameter->valueType() == typeid(std::vector<float>).name();
    }
    static bool isAudioPort(ofxOceanodeAbstractParameter& parameter) {
        return parameter.valueType() == typeid(nodePort).name();
    }
    static bool isOutput(ofxOceanodeAbstractParameter& parameter) {
        const auto flags = parameter.getFlags();
        return (flags & ofxOceanodeParameterFlags_DisableInConnection) && !(flags & ofxOceanodeParameterFlags_DisableOutConnection);
    }
    static ofxOceanodeAbstractParameter* firstAudioInput(ofxOceanodeNodeModel& model) {
        if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&model)) return macroAudioPin(*macro, false);
        for(auto& entry : model.getParameterGroup()) {
            auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
            if(parameter != nullptr && isAudioPort(*parameter) && !isOutput(*parameter)) return parameter;
        }
        return nullptr;
    }
    // After an effect is inserted: its chain laid out again from its first
    // node, left to right by their drawn widths (a node not drawn yet takes
    // the widest known), and the mixer and output moved right of it.
    static void place(ofxOceanodeContainer& container, ofxOceanodeNodeModel& after, ofxOceanodeNode& effect) {
        constexpr float gap = 40.0f, fallbackWidth = 320.0f;
        const auto& nodes = container.getParameterGroupNodesMap();
        auto nodeOf = [&](ofxOceanodeNodeModel& model) -> ofxOceanodeNode* {
            const auto found = nodes.find(model.getParameterGroup().getEscapedName());
            return found == nodes.end() ? nullptr : found->second;
        };
        // The chain's first node: walk back up the audio inputs from `after`.
        ofxOceanodeNodeModel* first = &after;
        std::set<ofxOceanodeNodeModel*> seen{first};
        while(true) {
            auto* in = firstAudioInput(*first);
            if(in == nullptr || !in->hasInConnection()) break;
            auto* upstream = in->getInConnection()->getSourceParameter().getNodeModel();
            if(upstream == nullptr || !seen.insert(upstream).second) break;
            first = upstream;
        }
        int strip = -1;
        std::vector<ofxOceanodeNodeModel*> chain;
        mixerOf(*first, strip, &chain);
        // (Only this canvas's part: a chain may go on out of a track macro.)
        chain.erase(std::remove_if(chain.begin(), chain.end(),
                                   [&](ofxOceanodeNodeModel* model) { return model->getHostContainer() != &container; }), chain.end());
        float widest = 0.0f;
        for(auto* model : chain)
            if(auto* node = nodeOf(*model)) widest = std::max(widest, node->getNodeGui().getRectangle().width);
        if(widest <= 0.0f) widest = fallbackWidth;
        auto* firstNode = nodeOf(*first);
        glm::vec2 at = firstNode != nullptr ? firstNode->getNodeGui().getPosition() : glm::vec2(0.0f, 40.0f);
        for(auto* model : chain) {
            auto* node = model == &effect.getNodeModel() ? &effect : nodeOf(*model);
            if(node == nullptr) continue;
            node->getNodeGui().setPosition(at);
            const float width = node->getNodeGui().getRectangle().width;
            at.x += (width > 0.0f ? width : widest) + gap;
        }
        // In a track macro: its audio router stays right of the chain.
        for(auto* node : container.getAllModules())
            if(auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel()))
                if(firstAudioPortOf(*router) && node->getNodeGui().getPosition().x < at.x)
                    node->getNodeGui().setPosition(glm::vec2(at.x, node->getNodeGui().getPosition().y));
        // The mixer and the output stay right of every chain.
        for(auto* node : container.getAllModules()) {
            if(dynamic_cast<scMixerPro*>(&node->getNodeModel()) == nullptr) continue;
            const float shift = at.x - node->getNodeGui().getPosition().x;
            if(shift > 0.0f)
                for(auto* other : container.getAllModules())
                    if(dynamic_cast<scMixerPro*>(&other->getNodeModel()) != nullptr ||
                       other->getNodeModel().getParameterGroup().getName().rfind("SC Output", 0) == 0)
                        other->getNodeGui().setPosition(other->getNodeGui().getPosition() + glm::vec2(shift, 0.0f));
            break;
        }
    }
    static bool firstAudioPortOf(ofxOceanodeNodeModel& model) {
        auto* value = scMacroPins::routerValue(model);
        return value != nullptr && isAudioPort(*value);
    }
    static std::vector<ofxOceanodeAbstractParameter*> audioOutputs(ofxOceanodeNodeModel& model) {
        std::vector<ofxOceanodeAbstractParameter*> outputs;
        if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&model)) {
            if(auto* pin = macroAudioPin(*macro, true)) outputs.push_back(pin);
            return outputs;
        }
        for(auto& entry : model.getParameterGroup()) {
            auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
            if(parameter != nullptr && isAudioPort(*parameter) && isOutput(*parameter)) outputs.push_back(parameter);
        }
        return outputs;
    }
    static ofxOceanodeAbstractParameter* firstAudioOutput(ofxOceanodeNodeModel& model) {
        if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&model)) return macroAudioPin(*macro, true);
        for(auto& entry : model.getParameterGroup()) {
            auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
            if(parameter != nullptr && isAudioPort(*parameter) && isOutput(*parameter)) return parameter;
        }
        return nullptr;
    }
    // A new instrument as a channel plays it: a voice SynthDef as voices,
    // `channels` wide and centred; a level at 0 raised (audibleLevel).
    static void prepareInstrument(ofxOceanodeNodeModel& instrument, int channels) {
        // A voice SynthDef plays notes as voices, with its own envelope when
        // it has none (before anything reads its parameters: this makes them).
        auto& inspector = instrument.getInspectorParameterGroup();
        if(inspector.contains("Voice Mode")) {
            // As wide as the project (a voice plays the 1-channel build and is
            // panned across N Chan, so no other build is needed), then voices,
            // then centred: Pan 0 is the first speaker, and only PanX (a line,
            // not PanAz's ring) puts 0.5 between two.
            auto& group = instrument.getParameterGroup();
            if(group.contains("N Chan")) instrument.getParameter<int>("N Chan").set(channels);
            instrument.getInspectorParameter<bool>("Voice Mode").set(true);
            if(inspector.contains("Panner PanX")) instrument.getInspectorParameter<bool>("Panner PanX").set(true);
            if(group.contains("Pan")) {
                auto* pan = parameterNamed(instrument, "Pan");
                if(pan != nullptr && pan->valueType() == typeid(std::vector<float>).name())
                    pan->cast<std::vector<float>>().getParameter().set(std::vector<float>(1, 0.5f));
            }
        }
        audibleLevel(instrument);
    }

    // Many SynthDefs start with their output level at 0 (Analog's Levels),
    // safe on a canvas but silent on a new track: a level at 0 starts at
    // 0.5 (the mixer strip's fader sets the loudness from there). A level
    // already set is left alone.
    static void audibleLevel(ofxOceanodeNodeModel& model) {
        constexpr float start = 0.5f;
        for(auto& entry : model.getParameterGroup()) {
            auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get());
            if(parameter == nullptr || isOutput(*parameter)) continue;
            const std::string name = lowerAscii(parameter->getName());
            if(name != "levels" && name != "level" && name != "amp") continue;
            if(parameter->valueType() == typeid(float).name()) {
                auto& level = parameter->cast<float>().getParameter();
                if(level.get() == 0.0f) level.set(std::min(start, level.getMax()));
            } else if(parameter->valueType() == typeid(std::vector<float>).name()) {
                auto& levels = parameter->cast<std::vector<float>>().getParameter();
                auto values = levels.get();
                if(std::all_of(values.begin(), values.end(), [](float v) { return v == 0.0f; })) {
                    if(values.empty()) values.push_back(0.0f);
                    for(auto& v : values) v = start;
                    levels.set(values);
                }
            }
        }
    }
    static ofxOceanodeAbstractParameter* parameterNamed(ofxOceanodeNodeModel& model, const std::string& name) {
        auto& group = model.getParameterGroup();
        return group.contains(name) ? dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(name)) : nullptr;
    }

    // The canvas's Song macro (a macro whose Local Name is "Song"); made
    // when `make` and there is none.
    // When `make`, a Song without its controls (one made before them) gets
    // them (songControlRouters).
    static ofxOceanodeNodeMacro* songMacro(ofxOceanodeContainer& canvas, bool make) {
        float right = 0.0f;
        for(auto* node : canvas.getAllModules()) {
            right = std::max(right, node->getNodeGui().getPosition().x);
            auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&node->getNodeModel());
            if(macro == nullptr || !macro->getInspectorParameterGroup().contains("Local Name")) continue;
            if(macro->getInspectorParameter<std::string>("Local Name").get() == "Song") {
                if(make) songControlRouters(*macro, canvas.getTransportState().bpm);
                return macro;
            }
        }
        if(!make) return nullptr;
        canvas.beginCanvasEdit();
        auto* node = canvas.createNodeFromName("Macro");
        auto* macro = node == nullptr ? nullptr : dynamic_cast<ofxOceanodeNodeMacro*>(&node->getNodeModel());
        if(macro != nullptr) {
            node->getNodeGui().setPosition(glm::vec2(right + 260.0f, 40.0f));
            if(macro->getInspectorParameterGroup().contains("Local Name"))
                macro->getInspectorParameter<std::string>("Local Name").set("Song");
        }
        canvas.endCanvasEdit();
        if(macro != nullptr) songControlRouters(*macro, canvas.getTransportState().bpm);
        return macro;
    }

    // The Song's controls, pins on the Song macro (routers inside it, in a
    // column at its left): BPM, Transpose, Track Switch and Pattern (see the
    // provider's songControls). Each one missing is made, in one canvas edit
    // of the Song's canvas, with its range and starting value set before
    // anything reads it (a router starts at 0..1, value 0: a tempo of 0 and
    // the first track off). BPM starts at `bpm`, the tempo now.
    // True when any was made.
    static bool songControlRouters(ofxOceanodeNodeMacro& song, float bpm) {
        auto inner = song.getContainer();
        if(inner == nullptr) return false;
        auto present = [&](const std::string& name) {
            for(auto* node : inner->getAllModules())
                if(auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel()))
                    if(router->getNameParam().get() == name) return true;
            return false;
        };
        const bool bpmThere = present(kSongBpm), transposeThere = present(kSongTranspose), switchThere = present(kSongTrackSwitch),
                   patternThere = present(kSongPattern);
        if(bpmThere && transposeThere && switchThere && patternThere) return false;
        // Their column: where the Song's controls already are, else left of
        // everything in the Song (an older Song has its Piano Rolls there).
        float x = -320.0f;
        bool placed = false;
        for(auto* node : inner->getAllModules()) {
            auto* router = dynamic_cast<abstractRouter*>(&node->getNodeModel());
            const std::string name = router == nullptr ? std::string() : router->getNameParam().get();
            const float nodeX = node->getNodeGui().getPosition().x;
            if(name == kSongBpm || name == kSongTranspose || name == kSongTrackSwitch || name == kSongPattern) {
                x = nodeX;
                placed = true;
            } else if(!placed) x = std::min(x, nodeX - 360.0f);
        }
        inner->beginCanvasEdit();
        if(!bpmThere)
            if(auto* pin = makeRouter(*inner, song, "Router f", kSongBpm, glm::vec2(x, 40.0f)))
                if(auto* r = dynamic_cast<::router<float>*>(scMacroPins::routerBehindPin(*pin))) {
                    r->getMin().set(20.0f);
                    r->getMax().set(300.0f);
                    r->getValue().set(ofClamp(bpm > 0.0f ? bpm : 120.0f, 20.0f, 300.0f));
                }
        if(!transposeThere)
            if(auto* pin = makeRouter(*inner, song, "Router f", kSongTranspose, glm::vec2(x, 110.0f)))
                if(auto* r = dynamic_cast<::router<float>*>(scMacroPins::routerBehindPin(*pin))) {
                    r->getMin().set(-48.0f);
                    r->getMax().set(48.0f);
                    r->getValue().set(0.0f);
                }
        if(!switchThere)
            if(auto* pin = makeRouter(*inner, song, "Router v_i", kSongTrackSwitch, glm::vec2(x, 180.0f)))
                if(auto* r = dynamic_cast<::router<std::vector<int>>*>(scMacroPins::routerBehindPin(*pin))) {
                    r->getMin().set({0});
                    r->getMax().set({1});
                    r->getValue().set({1});
                }
        // Pattern: the pattern the Song's timeline plays, from 1 (the timeline
        // sets it to its own pattern on first sight).
        if(!patternThere)
            if(auto* pin = makeRouter(*inner, song, "Router i", kSongPattern, glm::vec2(x, 250.0f)))
                if(auto* r = dynamic_cast<::router<int>*>(scMacroPins::routerBehindPin(*pin))) {
                    r->getMin().set(1);
                    r->getMax().set(99);
                    r->getValue().set(1);
                }
        inner->endCanvasEdit();
        return true;
    }
    static constexpr const char* kSongBpm = "BPM";
    static constexpr const char* kSongTranspose = "Transpose";
    static constexpr const char* kSongTrackSwitch = "Track Switch";
    static constexpr const char* kSongPattern = "Pattern";
    // The Song (its canvas) last seen on each canvas, and whether it is to be
    // checked for its controls (just seen, or just loaded): songControls.
    struct SongSeen {
        std::weak_ptr<ofxOceanodeContainer> song;
        ofEventListener loaded;
        bool check = false;
        // songControls' last answer, and what it was read from
        SongControls memo;
        bool memoValid = false, memoNoSong = false;
        uint64_t rootRevision = 0, innerRevision = 0, lookAt = 0;
    };
    std::map<std::string, SongSeen> songsSeen;

    // The Song's Mixer Pro, with an Output after it; both made the first time,
    // the mixer `channels` wide. An existing one keeps its width (its strips
    // adapt a source of another width).
    // An existing mixer's width (its N Chan), else `fallback`.
    static int mixerWidth(scMixerPro* mixer, int fallback) {
        if(mixer == nullptr || !mixer->getParameterGroup().contains("N Chan")) return std::max(1, fallback);
        return std::max(1, mixer->getParameter<int>("N Chan").get());
    }
    static scMixerPro* songMixer(ofxOceanodeContainer& song, int channels) {
        for(auto* node : song.getAllModules())
            if(auto* mixer = dynamic_cast<scMixerPro*>(&node->getNodeModel())) return mixer;
        auto* mixerNode = song.createNodeFromName("SC Mixer Pro");
        auto* mixer = mixerNode == nullptr ? nullptr : dynamic_cast<scMixerPro*>(&mixerNode->getNodeModel());
        if(mixer == nullptr) return nullptr;
        mixerNode->getNodeGui().setPosition(glm::vec2(520.0f, 40.0f));
        // One strip to start with; each channel claims one, or adds one.
        mixer->getParameter<int>("Num Inputs").set(1);
        if(mixer->getParameterGroup().contains("N Chan")) mixer->getParameter<int>("N Chan").set(channels);
        if(auto* outputNode = song.createNodeFromName("SC Output")) {
            outputNode->getNodeGui().setPosition(glm::vec2(860.0f, 40.0f));
            auto* out = parameterNamed(*mixer, "Out S1");
            auto* in = parameterNamed(outputNode->getNodeModel(), "In");
            if(out != nullptr && in != nullptr) song.createConnection(*out, *in);
        }
        return mixer;
    }
};

#endif
