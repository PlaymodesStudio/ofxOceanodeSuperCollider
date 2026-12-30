//
//  scTimelineAssistant.h
//  ofxOceanodeSuperCollider
//
//  What the timeline's composition assistant learns from this addon
//  (ofxOceanodeTimeline's Assistant/ofxOceanodeTimelineAssistantProvider.h,
//  docs/assistant.md there): the node notes in assistant/ (knowledge files),
//  Mixer Pro as text, the sample libraries to search, and the sound sources
//  the sample browser has (the user's Splice library, freesound.org) through
//  the same code (scSplice.h, scFreesound.h).
//
//  The mixer text itself is scAssistantMixer.h (a pure function, shared
//  with the tests).
//
//  Only ofxOceanodeSuperCollider.cpp includes this (header only).
//

#pragma once

#include "../nodes/boxSynths/metroBox/scMetroBoxJson.h"
#include "scAssistantMixer.h"
#include "scAssistantNode.h"
#include "scAssistantMixerEdit.h"
#include "scAssistantControls.h"

#include "../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "ofxOceanodeTimeline.h"
#include "Assistant/ofxOceanodeTimelineAssistantProvider.h"
#include "../nodes/routing/scMixerPro.h"
#include "../ofxOceanodeSuperColliderController.h"
#include "../samples/scFreesound.h"
#include "../samples/scSplice.h"
#include <cstdlib>
#include <filesystem>
#include <thread>

class scTimelineAssistant : public ofxOceanodeTimelineAssistantProvider {
public:
    static scTimelineAssistant& get() {
        static scTimelineAssistant assistant;
        return assistant;
    }
    static void install(ofxOceanodeSuperColliderController* controller = nullptr) {
        get().controller = controller;
        ofxOceanodeTimelineAssistantProviders::setProvider(&get());
    }
    // Render Audio is the controller's (the assistant's renders go through it).
    ofxOceanodeSuperColliderController* controller = nullptr;
    bool startRender(const std::string& timelineName, double inBeat, double outBeat, double beatsPerBar, float bpm, bool stems,
                     const std::string& path, std::string& error) override {
        if(controller == nullptr) { error = "The SuperCollider controller is not available."; return false; }
        return controller->startAssistantRender(timelineName, inBeat, outBeat, beatsPerBar, bpm, stems, path, error);
    }
    void cancelRender() override { if(controller != nullptr) controller->cancelAssistantRender(); }
    bool renderEnded(bool& ok, std::string& message) override {
        if(controller == nullptr) { ok = false; message = "No controller."; return true; }
        if(controller->assistantRenderRunning()) return false;
        ok = !controller->lastTimelineRenderFailed();
        message = controller->lastTimelineRenderMessage();
        return true;
    }

    // assistant/ in this addon, beside src/ (found from this header, as the
    // synthdefs folder is: a development build reads the addon itself).
    static std::string notesFolder() {
        return (std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "assistant").string();
    }

    std::vector<std::string> knowledgeFiles() override {
        std::vector<std::string> files;
        std::error_code error;
        const std::filesystem::path folder = notesFolder();
        for(const char* sub : {"nodes", "library"}) {
            std::vector<std::string> found;
            for(std::filesystem::directory_iterator it(folder / sub, error), end; !error && it != end; it.increment(error))
                if(it->path().extension() == ".md") found.push_back(it->path().string());
            std::sort(found.begin(), found.end());
            files.insert(files.end(), found.begin(), found.end());
        }
        return files;
    }

    std::string describeMixer(ofxOceanodeNodeModel& node, const std::map<int, std::string>& trackOfStrip) override {
        auto* mixer = dynamic_cast<scMixerPro*>(&node);
        if(mixer == nullptr) return "";
        ofJson saved;
        mixer->presetSave(saved);
        return scAssistantMixer::describe(saved.contains("mixerPro") ? saved["mixerPro"] : ofJson(), trackOfStrip,
                                          "Mixer Pro \"" + node.getParameterGroup().getName() + "\"");
    }

    // A Box keeps most of its sound in its window, not on the node: what it
    // saves, summarized (scAssistantNode.h). Mixer Pro is get_node "mixer".
    std::string describeNode(ofxOceanodeNodeModel& node) override {
        if(dynamic_cast<scMixerPro*>(&node) != nullptr) return "";
        if(auto* described = dynamic_cast<scAssistantDescribed*>(&node)) return described->assistantDescription();
        ofJson saved;
        node.presetSave(saved);
        // A MetroBox: its lanes, each with what differs from a new lane (the
        // names set_generator's "metro" takes: a lane carries over as it is).
        if(saved.contains("MetroBoxLayers") && saved["MetroBoxLayers"].is_array()) {
            const ofJson fresh = metrobox::layerToJson(metrobox::Layer());
            // Which lanes play: the node's Layers; its Seed is the rows' globalSeed.
            int layers = 8, seed = 1;
            auto numberOf = [&](const char* key, int fallback) {
                if(!saved.contains(key)) return fallback;
                const auto& v = saved[key];
                if(v.is_number()) return static_cast<int>(v.get<double>());
                if(v.is_string()) return std::atoi(v.get<std::string>().c_str());
                return fallback;
            };
            layers = numberOf("Layers", 8);
            seed = numberOf("Seed", 1);
            std::string out = "  MetroBox: Layers " + std::to_string(layers) + " (only lanes 1.." + std::to_string(layers) + " play; channel n of its Gates output is lane n), Seed " +
                              std::to_string(seed) + " (the rows' globalSeed).\n  Its lanes (times in ticks, 48 to a beat; each is what set_generator kind metro takes for a Drum Grid row):\n";
            int number = 0;
            for(const auto& lane : saved["MetroBoxLayers"]) {
                ++number;
                if(!lane.is_object()) continue;
                ofJson differs = ofJson::object();
                for(auto it = lane.begin(); it != lane.end(); ++it)
                    if(it.key() != "advanced" && it.key() != "id" && it.key() != "ops" && (!fresh.contains(it.key()) || fresh[it.key()] != it.value()))
                        differs[it.key()] = it.value();
                // Its mutations as text set_generator takes back ("ops=type:seed|type:seed").
                std::string ops;
                if(lane.contains("ops") && lane["ops"].is_array())
                    for(const auto& op : lane["ops"])
                        if(op.is_array() && op.size() >= 2) ops += (ops.empty() ? "" : "|") + std::to_string(op[0].get<int>()) + ":" + std::to_string(op[1].get<uint32_t>());
                if(!ops.empty()) differs["ops"] = ops;
                std::string text = differs.dump();
                text.erase(std::remove(text.begin(), text.end(), '"'), text.end());
                out += "    lane " + std::to_string(number) + (number > layers ? " (not playing: beyond Layers)" : lane.value("mute", false) ? " (muted)" : "") + ": " + text +
"\n";
            }
            return out;
        }
        std::vector<std::string> targets;
        std::string name = node.nodeName();
        for(auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if(name.find("analogbox") != std::string::npos)
            targets = {"Pitch", "Slave Pitch", "Width", "Skew", "Round", "FM", "Noise", "Cutoff", "Reso", "Drive", "Filter Fb",
                       "Amp", "Pan", "Cutoff 2", "Reso 2", "Cutoff 3", "Reso 3", "Cutoff 4", "Reso 4"};
        return scAssistantNode::describe(saved, "", targets);
    }

    // ---- Building sound: the Boxes' window controls, pads, routes; Mixer Pro ----
    ofAbstractParameter* soundControl(ofxOceanodeNodeModel& node, const std::string& key, int pad) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantControl(key, pad) : nullptr;
    }
    std::vector<std::string> soundControlKeys(ofxOceanodeNodeModel& node, int pad) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantControlKeys(pad) : std::vector<std::string>{};
    }
    int kitPads(ofxOceanodeNodeModel& node) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantPads() : 0;
    }
    bool setStepPattern(ofxOceanodeNodeModel& node, const nlohmann::json& request, std::string& result, std::string& error,
                        std::function<void()>& undo) override {
        auto* box = dynamic_cast<scAssistantPattern*>(&node);
        return box != nullptr && box->assistantSetPattern(request, result, error, undo);
    }
    int kitPadLimit(ofxOceanodeNodeModel& node) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantPadLimit() : 0;
    }
    bool loadSample(ofxOceanodeNodeModel& node, int pad, const std::string& path, std::string& previous, std::string& error) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        if(box == nullptr) { error = "This node loads no samples."; return false; }
        return box->assistantLoadSample(pad, path, previous, error);
    }
    std::vector<std::string> routeTargets(ofxOceanodeNodeModel& node) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr ? box->assistantRouteTargets() : std::vector<std::string>{};
    }
    bool setRoute(ofxOceanodeNodeModel& node, int source, int target, float amount, float& previous) override {
        auto* box = dynamic_cast<scAssistantControls*>(&node);
        return box != nullptr && box->assistantRoute(source, target, amount, previous);
    }
    // The saved block edited (scAssistantMixerEdit.h), then applied through
    // the mixer's own state path, which clamps each value to its parameter.
    bool editMixer(ofxOceanodeNodeModel& node, const std::string& strip, const std::vector<std::pair<std::string, std::string>>& settings,
                   std::function<void()>& undo, std::string& result, std::string& error) override {
        auto* mixer = dynamic_cast<scMixerPro*>(&node);
        if(mixer == nullptr) { error = "Not a Mixer Pro."; return false; }
        ofJson before;
        mixer->presetSave(before);
        ofJson after = before;
        if(!after.contains("mixerPro") || !scAssistantMixer::edit(after["mixerPro"], strip, settings, result, error)) {
            if(error.empty()) error = "The mixer has no state to edit.";
            return false;
        }
        if(!applyState(*mixer, after, error)) return false;
        undo = [mixer, before]() { std::string ignored; applyState(*mixer, before, ignored); };
        return true;
    }
    static bool applyState(scMixerPro& mixer, const ofJson& state, std::string& error) {
        if(!mixer.morphCheck(state, error) || !mixer.morphBegin(state, error)) return false;
        mixer.morphApply(1.0f, true);
        mixer.morphEnd(true);
        return true;
    }

    std::vector<LibraryRoot> sampleRoots() override {
        std::vector<LibraryRoot> roots;
        const char* home = std::getenv("HOME");
        if(home != nullptr) {
            const std::filesystem::path samples = std::filesystem::path(home) / "Documents" / "SAMPLES";
            // The best one-shots first: Splice percussion, then the whole library.
            roots.push_back({(samples / "PERCUSSION" / "SPLICE").string(), "SAMPLES/PERCUSSION/SPLICE", 0});
            roots.push_back({samples.string(), "SAMPLES", 1});
        }
        roots.push_back({ofToDataPath("Supercollider/Samples", true), "app Samples", 2});
        return roots;
    }

    // ---- Splice and Freesound (search_sounds, get_sound) ----
    std::vector<std::string> soundSources() override {
        std::vector<std::string> names;
        if(!scSplice::detail::userFolder().empty()) names.push_back("splice");
        names.push_back("freesound");   // without a key, a search says how to get one
        return names;
    }

    std::shared_ptr<SoundJob> searchSounds(const std::string& source, const nlohmann::json& query) override {
        auto job = std::make_shared<SoundJob>();
        const std::string text = query.value("text", std::string()), type = query.value("type", std::string()), key = query.value("key", std::string());
        const float bpm = query.value("bpm", 0.0f), maxSeconds = query.value("max_seconds", 0.0f);
        const int page = std::max(1, query.value("page", 1));
        if(source == "splice") {
            std::thread([job, state = sources, text, type, key, bpm, maxSeconds, page]() {
                job->text = spliceSearch(*state, text, type, key, bpm, maxSeconds, page, job->error);
                job->done.store(true, std::memory_order_release);
            }).detach();
            return job;
        }
        if(source == "freesound") {
            // The key and the login are read here (the data path is the main thread's).
            const std::string apiKey = scFreesound::loadKey();
            if(apiKey.empty()) {
                job->error = "No Freesound API key. The user gets one free at https://freesound.org/apiv2/apply and enters it once in a "
                             "sample browser's Freesound side (or as \"api_key: ...\" in data/config/freesound.md).";
                job->done = true;
                return job;
            }
            scFreesound::Query q;
            q.text = text;
            q.maxDuration = maxSeconds;
            q.oneShot = type == "oneshot";
            q.loopable = type == "loop";
            q.bpm = static_cast<int>(std::lround(bpm));
            q.note = pitchClass(key);
            q.page = page;
            q.pageSize = 20;
            std::thread([job, state = sources, apiKey, q]() {
                const auto result = scFreesound::search(apiKey, q);
                if(!result.error.empty()) job->error = result.error + (result.keyRejected ? " The user can enter a new key in a sample browser's Freesound side." : "");
                else job->text = freesoundListing(*state, q, result);
                job->done.store(true, std::memory_order_release);
            }).detach();
            return job;
        }
        return nullptr;
    }

    std::shared_ptr<SoundJob> fetchSound(const std::string& id) override {
        const auto colon = id.find(':');
        if(colon == std::string::npos) return nullptr;
        const std::string source = ofToLower(id.substr(0, colon));
        long long number = 0;
        try { number = std::stoll(id.substr(colon + 1)); } catch(...) { return nullptr; }
        const std::string samplesDir = ofToDataPath("Supercollider/Samples", true);
        auto job = std::make_shared<SoundJob>();
        if(source == "splice") {
            scSplice::Sound sound;
            {
                std::lock_guard<std::mutex> lock(sources->mutex);
                const auto it = sources->splice.find(number);
                if(it == sources->splice.end()) return nullptr;
                sound = it->second;
            }
            if(sound.path.empty()) {
                job->error = sound.fileName + " is in the user's Splice library but not on this disk: they download it in the Splice app, then search again.";
                job->done = true;
                return job;
            }
            std::thread([job, sound, samplesDir]() {
                job->text = scSplice::keepCopy(sound.path, samplesDir);
                job->note = "From the user's Splice library: " + sound.fileName + (sound.pack.empty() ? "" : " (" + sound.pack + ")") + ".";
                job->done.store(true, std::memory_order_release);
            }).detach();
            return job;
        }
        if(source == "freesound") {
            scFreesound::Sound sound;
            {
                std::lock_guard<std::mutex> lock(sources->mutex);
                const auto it = sources->freesound.find(static_cast<int>(number));
                if(it == sources->freesound.end()) return nullptr;
                sound = it->second;
            }
            if(sound.duration > 300) {
                job->error = "\"" + sound.name + "\" is " + ofToString(sound.duration / 60.0f, 1) + " minutes long: longer than 5 minutes is not downloaded.";
                job->done = true;
                return job;
            }
            auto auth = scFreesound::sharedAuth();
            scFreesound::loadAuth(*auth, scFreesound::loadKey());
            bool loggedIn = false;
            { std::lock_guard<std::mutex> lock(auth->mutex); loggedIn = !auth->refreshToken.empty(); }
            const std::string keepDir = (std::filesystem::path(samplesDir) / "Freesound").string();
            std::thread([job, sound, auth, loggedIn, keepDir]() {
                namespace fs = std::filesystem;
                std::error_code ec;
                // Logged in: the uploaded original; else (or if that fails) the preview.
                bool original = scFreesound::originalWanted(sound, loggedIn);
                std::string file = scFreesound::cacheFileName(sound, original);
                std::string error;
                if(!fs::exists(keepDir + "/" + file, ec)) {
                    std::string cached = scFreesound::defaultCacheDir() + "/" + file;
                    if(!fs::exists(cached, ec)) error = original ? scFreesound::fetchOriginal(sound, cached, *auth) : scFreesound::fetchPreview(sound, cached);
                    if(!error.empty() && original) {
                        original = false;
                        file = scFreesound::cacheFileName(sound, false);
                        cached = scFreesound::defaultCacheDir() + "/" + file;
                        error = fs::exists(cached, ec) ? std::string() : scFreesound::fetchPreview(sound, cached);
                    }
                    if(error.empty() && !scFreesound::keepFile(sound, cached, keepDir, file)) error = "The sound could not be copied into " + keepDir + ".";
                }
                if(!error.empty()) job->error = "\"" + sound.name + "\": " + error;
                else {
                    job->text = keepDir + "/" + file;
                    const std::string label = scFreesound::licenseLabel(sound.license);
                    job->note = "Freesound \"" + sound.name + "\" by " + sound.username + ", licence " + label + " (" + sound.license +
                                "), https://freesound.org/s/" + ofToString(sound.id) + "/" + (original ? ", the original file" : ", preview quality (~128 kbps)") + ". " +
                                (label == "CC0" ? std::string("No credit needed.")
                                 : label == "BY-NC" ? std::string("Needs a credit, and no commercial use: tell the user.")
                                 : std::string("Needs a credit when the music is published: tell the user.")) +
                                " Its credit line is in " + keepDir + "/credits.txt.";
                }
                job->done.store(true, std::memory_order_release);
            }).detach();
            return job;
        }
        return nullptr;
    }

private:
    // What the searches listed (get_sound takes their ids) and the Splice
    // library as last read. Shared with the workers, which may outlive a request.
    struct Sources {
        std::mutex mutex;                                  // splice, freesound
        std::map<long long, scSplice::Sound> splice;
        std::map<int, scFreesound::Sound> freesound;
        std::mutex readMutex;                              // the fields below: one read at a time
        std::vector<scSplice::Sound> library;
        std::string signature, status;
        std::unordered_map<std::string, std::string> files;
    };
    std::shared_ptr<Sources> sources = std::make_shared<Sources>();

    // "F#", "Gb3", "Am" -> 6, 6, 9; -1 for none.
    static int pitchClass(const std::string& key) {
        if(key.empty()) return -1;
        static const int base[] = {9, 11, 0, 2, 4, 5, 7};   // A..G
        const char letter = static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
        if(letter < 'A' || letter > 'G') return -1;
        int pc = base[letter - 'A'];
        if(key.size() > 1 && (key[1] == '#' || key[1] == 's')) ++pc;
        else if(key.size() > 1 && key[1] == 'b') --pc;
        return (pc + 12) % 12;
    }
    // Splice's key ("F#m", "A") against the one asked for: same note, and minor/major when the asker said.
    static bool keyMatches(const std::string& have, const std::string& wanted) {
        if(wanted.empty()) return true;
        if(have.empty() || pitchClass(have) != pitchClass(wanted)) return false;
        const std::string w = ofToLower(wanted);
        const bool wantMinor = w.find("min") != std::string::npos || (w.size() >= 2 && w.back() == 'm');
        const bool wantMajor = w.find("maj") != std::string::npos;
        const bool isMinor = have.back() == 'm';
        return wantMinor ? isMinor : wantMajor ? !isMinor : true;
    }

    // Any thread. The library is read again when Splice's database changed.
    static std::string spliceSearch(Sources& state, const std::string& text, const std::string& type, const std::string& key,
                                    float bpm, float maxSeconds, int page, std::string& error) {
        std::vector<scSplice::Sound> library;
        {
            std::lock_guard<std::mutex> one(state.readMutex);
            const std::string folder = scSplice::detail::userFolder();
            if(folder.empty()) { error = "Splice is not installed on this machine."; return ""; }
            const std::string signature = scSplice::detail::dbSignature(folder);
            if(signature != state.signature || state.library.empty()) {
                std::vector<scSplice::Sound> rows;
                std::string message, downloads;
                scSplice::detail::readLibrary(folder, scSplice::loadExtraFolders(), state.files, true, rows, message, downloads);
                state.library = std::move(rows);
                state.status = message;
                state.signature = signature;
            }
            if(state.library.empty()) { error = state.status; return ""; }
            library = state.library;
        }
        const auto words = ofSplitString(ofToLower(text), " ", true, true);
        const int typeFilter = type == "loop" ? 1 : type == "oneshot" ? 2 : 0;
        std::vector<const scSplice::Sound*> found;
        int notOnDisk = 0;
        for(const auto& s : library) {
            const std::string ext = ofToLower(std::filesystem::path(s.fileName).extension().string());
            if(ext != ".wav" && ext != ".aif" && ext != ".aiff" && ext != ".flac" && ext != ".mp3") continue;
            if(!scSplice::matches(s, words, typeFilter) || !keyMatches(s.key, key)) continue;
            if(bpm > 0 && (s.bpm <= 0 || std::abs(s.bpm - bpm) > 2.0f)) continue;
            if(maxSeconds > 0 && s.durationMs > maxSeconds * 1000.0f) continue;
            if(s.path.empty()) { ++notOnDisk; continue; }
            found.push_back(&s);
        }
        const size_t perPage = 25, first = static_cast<size_t>(page - 1) * perPage;
        std::string out = "SPLICE (the user's own library, newest bought first) matching \"" + text + "\"" +
                          (type.empty() ? "" : ", " + type) + (key.empty() ? "" : ", key " + key) +
                          (bpm > 0 ? ", " + ofToString(bpm) + " bpm" : "") + ": " + ofToString(found.size()) + " on this disk";
        if(found.size() > perPage) out += ", page " + ofToString(page) + " of " + ofToString((found.size() + perPage - 1) / perPage);
        out += "\n";
        std::lock_guard<std::mutex> lock(state.mutex);
        for(size_t i = first; i < found.size() && i < first + perPage; ++i) {
            const auto& s = *found[i];
            state.splice[s.id] = s;
            std::string tags = s.tags.size() > 70 ? s.tags.substr(0, 70) + "..." : s.tags;
            out += "  splice:" + ofToString(s.id) + "  " + s.fileName + " | " + (s.type == "oneshot" ? "one-shot" : s.type) +
                   (s.durationMs > 0 ? ", " + ofToString(s.durationMs / 1000.0f, 1) + " s" : "") +
                   (s.bpm > 0 ? ", " + ofToString(s.bpm) + " bpm" : "") + (s.key.empty() ? "" : ", " + s.key) +
                   (s.pack.empty() ? "" : " | " + s.pack) + (tags.empty() ? "" : " | " + tags) + "\n";
        }
        if(first >= found.size() && !found.empty()) out += "  (no page " + ofToString(page) + ")\n";
        if(notOnDisk > 0) out += ofToString(notOnDisk) + " more match in the library but are not downloaded: the user downloads them in the Splice app.\n";
        return out;
    }

    static std::string freesoundListing(Sources& state, const scFreesound::Query& q, const scFreesound::SearchResult& result) {
        std::string out = "FREESOUND matching \"" + q.text + "\"" + (q.oneShot ? ", one-shots" : q.loopable ? ", loops" : "") +
                          (q.note >= 0 ? std::string(", note ") + scFreesound::noteNames(q.note) : std::string()) +
                          (q.bpm > 0 ? ", " + ofToString(q.bpm) + " bpm" : "") + ": " + ofToString(result.count) + " sounds, page " +
                          ofToString(q.page) + (result.hasNext ? " (more: page " + ofToString(q.page + 1) + ")" : "") +
                          ". Licences: CC0 free, BY needs a credit, BY-NC also no commercial use. Note and bpm are Freesound's estimates.\n";
        std::lock_guard<std::mutex> lock(state.mutex);
        for(const auto& s : result.sounds) {
            state.freesound[s.id] = s;
            out += "  freesound:" + ofToString(s.id) + "  " + s.name + " | by " + s.username + ", " + scFreesound::licenseLabel(s.license) +
                   ", " + ofToString(s.duration, 1) + " s" + (s.note.empty() ? "" : ", note " + s.note) +
                   (s.bpm > 0 ? ", " + ofToString(s.bpm) + " bpm" : "") + "\n";
        }
        return out;
    }
};

#endif
