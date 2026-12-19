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
#include "../scNode.h"
#include "../nodes/routing/scMixerPro.h"
#include "../nodes/synthdefs/scSynthdef.h"
#include "../nodes/timeline/timelineWaveTrack.h"
#include "../nodes/timeline/scPianoRollNode.h"
#include <algorithm>
#include <functional>
#include <map>
#include <set>

class scTimelineChannels : public ofxOceanodeTimelineAudioGraphProvider {
public:
    static scTimelineChannels& get() {
        static scTimelineChannels channels;
        return channels;
    }
    static void install() { ofxOceanodeTimelineAudioGraph::setProvider(&get()); }

    // A SynthDef node was (re)registered under `nodeName`: what it is, from
    // its description. Not offered (an LFO, a router...): forgotten.
    void noteSynthdef(const std::string& nodeName, const synthdefDesc& desc) {
        const std::string family = desc.category.substr(0, desc.category.find('/'));
        bool audioIn = false, gate = false, pitch = false, voice = false;
        for(const auto& param : desc.params) {
            const auto units = param.second.find("units");
            const std::string unit = units == param.second.end() ? std::string() : units->second;
            const std::string name = ofToLower(param.first);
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
            return a.category != b.category ? a.category < b.category : ofToLower(a.label) < ofToLower(b.label);
        });
        models.insert(models.end(), defs.begin(), defs.end());
        return models;
    }

    ofxOceanodeNodeModel* createChannel(ofxOceanodeContainer& canvas, const std::string& model, const std::string& name,
                                        const ofColor& color, int channels, std::string& error) override {
        channels = std::max(1, channels);
        auto* song = songMacro(canvas, true);
        auto inner = song == nullptr ? nullptr : song->getContainer();
        if(inner == nullptr) {
            error = "The Song macro could not be made.";
            return nullptr;
        }
        // Every change to the Song's canvas in one canvas edit: creating a node
        // with none open would clear the canvas history.
        inner->beginCanvasEdit();
        scMixerPro* mixer = songMixer(*inner, channels);
        ofxOceanodeNode* node = mixer == nullptr ? nullptr : inner->createNodeFromName(model);
        if(node == nullptr) {
            inner->endCanvasEdit();
            error = mixer == nullptr ? "The Song's Mixer Pro could not be made." : "No node is called \"" + model + "\".";
            return nullptr;
        }
        auto& instrument = node->getNodeModel();
        prepareInstrument(instrument, channels);
        // The notes go in through a Piano Roll node cabled to the synth's
        // note inputs (timestamps pass through it). Kits, and note inputs that
        // are not float vectors, are played directly as before.
        ofxOceanodeNodeModel* played = &instrument;
        ofxOceanodeNode* playedNode = nullptr;
        ofxOceanodeTimelineInstrument notes;
        if(instrument.getTimelineInstrument(notes) && !notes.kit && floatVector(notes.pitch) && floatVector(notes.gate) &&
           (notes.velocity == nullptr || floatVector(notes.velocity))) {
            if(auto* rollNode = inner->createNodeFromName("Timeline Piano Roll")) {
                auto* roll = dynamic_cast<scPianoRollNode*>(&rollNode->getNodeModel());
                // Another model under that name: not ours, not left behind.
                if(roll == nullptr) rollNode->deleteSelf();
                else {
                    inner->createConnection(*roll->pitchOutput(), *notes.pitch);
                    inner->createConnection(*roll->gateOutput(), *notes.gate);
                    if(notes.velocity != nullptr) inner->createConnection(*roll->velocityOutput(), *notes.velocity);
                    played = roll;
                    playedNode = rollNode;
                }
            }
        }

        const int strip = mixer->claimStrip(name, color);
        node->getNodeGui().setPosition(glm::vec2(0.0f, 40.0f + 160.0f * std::max(0, strip)));
        // Its notes' node on its left, on the same row.
        if(playedNode != nullptr) playedNode->getNodeGui().setPosition(node->getNodeGui().getPosition() + glm::vec2(-320.0f, 0.0f));
        auto* input = mixer->stripInput(strip);
        auto* output = firstAudioOutput(instrument);
        if(input != nullptr && output != nullptr) inner->createConnection(*output, *input);
        else ofLogWarning("scTimelineChannels") << name << ": not routed to the mixer (no audio output, or the mixer is full).";
        inner->endCanvasEdit();
        return played;
    }

    ofxOceanodeNodeModel* soundSource(ofxOceanodeNodeModel& node) override {
        if(auto* roll = dynamic_cast<scPianoRollNode*>(&node)) return roll->synthBehind();
        return &node;
    }

    bool setChannelStrip(ofxOceanodeNodeModel& source, const std::string& name, const ofColor& color) override {
        int strip = -1;
        if(auto* mixer = mixerOf(source, strip)) return mixer->setStripLook(strip, name, color);
        return false;
    }

    std::vector<ofxOceanodeNodeModel*> channelChain(ofxOceanodeNodeModel& source) override {
        std::vector<ofxOceanodeNodeModel*> chain;
        int strip = -1;
        mixerOf(source, strip, &chain);
        if(chain.empty()) chain.push_back(&source);
        return chain;
    }
    ofxOceanodeNodeModel* channelMixer(ofxOceanodeNodeModel& source) override {
        int strip = -1;
        return mixerOf(source, strip);
    }
    float channelLevel(ofxOceanodeNodeModel& source) override {
        int strip = -1;
        auto* mixer = mixerOf(source, strip);
        return mixer == nullptr ? -1.0f : mixer->stripLevel(strip);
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
        inner->beginCanvasEdit();
        scMixerPro* mixer = songMixer(*inner, std::max(1, channels));
        auto* node = mixer == nullptr ? nullptr : inner->createNodeFromName("SC Timeline Wave Track");
        auto* wave = node == nullptr ? nullptr : dynamic_cast<timelineWaveTrack*>(&node->getNodeModel());
        if(wave == nullptr) {
            if(node != nullptr) node->deleteSelf();
            inner->endCanvasEdit();
            error = "The wave track's node could not be made.";
            return nullptr;
        }
        wave->bindChannelTrack(waveTrackKey);
        const int strip = mixer->claimStrip(name, color);
        node->getNodeGui().setPosition(glm::vec2(0.0f, 40.0f + 160.0f * std::max(0, strip)));
        auto* input = mixer->stripInput(strip);
        auto* output = firstAudioOutput(*wave);
        if(input != nullptr && output != nullptr) inner->createConnection(*output, *input);
        inner->endCanvasEdit();
        return wave;
    }

    ofxOceanodeNodeModel* replaceNode(ofxOceanodeNodeModel& old, const std::string& model, int channels,
            const std::function<void(ofxOceanodeAbstractParameter&, ofxOceanodeAbstractParameter&)>& moved,
            std::string& error) override {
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
        auto* node = container->createNodeFromName(model);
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
        // Where an old parameter goes: its role (a synth's notes, the first
        // audio input and output), else the parameter of the same name.
        auto counterpart = [&](ofxOceanodeAbstractParameter& p) -> ofxOceanodeAbstractParameter* {
            if(&p == oldNotes.pitch) return newNotes.pitch;
            if(&p == oldNotes.gate) return newNotes.gate;
            if(&p == oldNotes.velocity) return newNotes.velocity;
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
        if(synth && oldNotes.velocity == nullptr && newNotes.velocity != nullptr && oldNotes.gate != nullptr)
            for(auto& c : cables)
                if(c.sink == oldNotes.gate)
                    if(auto* roll = dynamic_cast<scPianoRollNode*>(c.source->getNodeModel()))
                        container->createConnection(*roll->velocityOutput(), *newNotes.velocity);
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
        auto* node = container->createNodeFromName(model);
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

    // The mixer strip `source`'s audio reaches, following its first audio
    // output through any effects in a line; nullptr when it reaches none.
    // chain (optional): the nodes passed on the way, `source` first.
    static scMixerPro* mixerOf(ofxOceanodeNodeModel& source, int& strip,
                               std::vector<ofxOceanodeNodeModel*>* chain = nullptr) {
        auto* container = source.getHostContainer();
        if(container == nullptr) return nullptr;
        ofxOceanodeNodeModel* at = &source;
        std::set<ofxOceanodeNodeModel*> seen;
        while(at != nullptr && seen.insert(at).second) {
            if(chain != nullptr) chain->push_back(at);
            auto* output = firstAudioOutput(*at);
            if(output == nullptr) return nullptr;
            ofxOceanodeNodeModel* next = nullptr;
            for(const auto& cable : container->getAllConnections()) {
                if(&cable->getSourceParameter() != output) continue;
                auto& sink = cable->getSinkParameter();
                if(auto* mixer = dynamic_cast<scMixerPro*>(sink.getNodeModel())) {
                    strip = mixer->stripOfInput(sink);
                    if(strip >= 0) return mixer;
                }
                if(next == nullptr) next = sink.getNodeModel();
            }
            at = next;
        }
        return nullptr;
    }

private:
    std::map<std::string, ofxOceanodeTimelineAudioModel> synthdefs;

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
    static ofxOceanodeAbstractParameter* firstAudioOutput(ofxOceanodeNodeModel& model) {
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
            const std::string name = ofToLower(parameter->getName());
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
    static ofxOceanodeNodeMacro* songMacro(ofxOceanodeContainer& canvas, bool make) {
        float right = 0.0f;
        for(auto* node : canvas.getAllModules()) {
            right = std::max(right, node->getNodeGui().getPosition().x);
            auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&node->getNodeModel());
            if(macro == nullptr || !macro->getInspectorParameterGroup().contains("Local Name")) continue;
            if(macro->getInspectorParameter<std::string>("Local Name").get() == "Song") return macro;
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
        return macro;
    }

    // The Song's Mixer Pro, with an Output after it; both made the first time,
    // the mixer `channels` wide. An existing one keeps its width (its strips
    // adapt a source of another width).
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
