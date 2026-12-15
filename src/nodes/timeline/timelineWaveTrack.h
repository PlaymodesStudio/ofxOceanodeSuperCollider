#ifndef timelineWaveTrack_h
#define timelineWaveTrack_h

#include "../../ofxOceanodeSuperColliderConfig.h"

#if OFXOCEANODESC_HAS_TIMELINE

#include "../../scNode.h"
#include "ofxOceanodeTimeline.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeTime.h"
#include "ofxSuperCollider.h"
#include "../../serverManager.h"

#include <map>
#include <set>
#include <algorithm>
#include <cmath>

// Audio source for the new timeline Wave-track type. The timeline owns the
// clips and transport mapping; this node only turns the selected clips into
// SC synths and exposes their mixed audio through one regular scNode output.
class timelineWaveTrack : public scNode, public ofxOceanodeTimelineWaveAudioProvider {
public:
    explicit timelineWaveTrack(std::vector<serverManager*> outputServers)
    : scNode("Timeline Wave Track"), servers(std::move(outputServers)) {
        color = ofColor(180, 120, 255);
    }

    ~timelineWaveTrack() override {
        // Only this node steps down: the timeline keeps reporting its clips
        // to the other Wave Track nodes.
        if(getHostContainer() != nullptr && getHostContainer()->getAutomationExtension())
            getHostContainer()->getTimelineManager().removeWaveAudioProvider(this);
        for(auto& serverVoices : voices) {
            for(auto& entry : serverVoices.second) freeVoice(entry.second);
        }
        destroyedNode.notify();
    }

    void setup() override {
        scNode::addOutput("Out");
        refreshTrackOptions();
        trackSelectorParameter = addParameterDropdown(trackSelector, "Wave Track", 0, trackOptions);
        addParameter(volume.set("Volume", 1.0f, 0.0f, 4.0f));
        addParameter(playbackRate.set("Playback Rate", 1.0f, 0.1f, 4.0f));
        if(getHostContainer() != nullptr && getHostContainer()->getAutomationExtension())
            getHostContainer()->getTimelineManager().addWaveAudioProvider(this);
    }

    void update(ofEventArgs&) override {
        refreshTrackOptions();
    }

    void buildSynth(ofxSCServer* server) override {
        if(server == nullptr) return;
        syncVoicesFromTimeline(server);
    }

    void createSynth(ofxSCServer* server) override {
        if(server == nullptr) return;
        serverReady[server] = true;
        syncVoicesFromTimeline(server);
        for(auto& entry : voices[server]) createVoice(server, entry.first, entry.second);
    }

    void moveSynthBefore(ofxSCServer* server, int nodeID) override {
        auto it = voices.find(server);
        if(it == voices.end()) return;
        for(auto& entry : it->second)
            if(entry.second.synth != nullptr && entry.second.created) entry.second.synth->moveBefore(nodeID);
    }

    void free(ofxSCServer* server) override {
        auto it = voices.find(server);
        if(it != voices.end()) {
            for(auto& entry : it->second) freeVoice(entry.second);
            voices.erase(it);
        }
        serverReady.erase(server);
    }

    void activate() override {
        for(auto& serverVoices : voices)
            for(auto& entry : serverVoices.second)
                if(entry.second.synth != nullptr && !entry.second.paused) entry.second.synth->run(true);
    }

    void deactivate() override {
        for(auto& serverVoices : voices)
            for(auto& entry : serverVoices.second)
                if(entry.second.synth != nullptr) entry.second.synth->run(false);
    }

    void setOutputBus(ofxSCServer* server, int index, int bus) override {
        if(index != 0) return;
        outputBuses[server] = bus;
        auto it = voices.find(server);
        if(it != voices.end()) {
            for(auto& entry : it->second)
                if(entry.second.synth != nullptr) entry.second.synth->set("out", bus);
        }
    }

    int getOutputBusIndex(ofxSCServer* server, int index) override {
        if(index != 0) return -1;
        auto it = outputBuses.find(server);
        return it == outputBuses.end() ? -1 : it->second;
    }

    int getLastSynthID(ofxSCServer* server) override {
        int last = -1;
        auto it = voices.find(server);
        if(it == voices.end()) return last;
        for(auto& entry : it->second)
            if(entry.second.synth != nullptr) last = std::max(last, entry.second.synth->nodeID);
        return last;
    }

    // Arrives before the clip's updateWaveClip: which of the two players it uses.
    void setWaveClipTimestretch(const std::string& trackId, const std::string& clipId, bool timestretch) override {
        states[makeKey(trackId, clipId)].timestretch = timestretch;
    }

    // Arrives before the clip's updateWaveClip: the semitones it is transposed by.
    void setWaveClipTranspose(const std::string& trackId, const std::string& clipId, float semitones) override {
        states[makeKey(trackId, clipId)].transposeSemitones = semitones;
    }

    // Arrives before the clip's updateWaveClip: how a clip that repeats its
    // slice plays it (0 played beats: the slice once).
    void setWaveClipRepeat(const std::string& trackId, const std::string& clipId,
                           double playedSourceBeats, double loopOffsetBeats) override {
        DesiredState& state = states[makeKey(trackId, clipId)];
        state.playedSourceBeats = std::max(0.0, playedSourceBeats);
        state.loopOffsetBeats = loopOffsetBeats;
    }

    // Arrives before the clip's updateWaveClip: its track's filter.
    void setWaveClipFilter(const std::string& trackId, const std::string& clipId,
                           int type, float cutoffHz, float resonance) override {
        DesiredState& state = states[makeKey(trackId, clipId)];
        state.filterType = type;
        state.filterFreq = cutoffHz;
        state.filterRes = resonance;
    }

    void updateWaveClip(const std::string& trackId, const std::string& clipId,
                        const std::string& filePath, float gain, float trackVolume,
                        int numChannels, double sourceBeat, double contentDurationBeats,
                        double sourceStartBeat, double sourceFileDurationBeats,
                        float clipPlaybackRate, bool reverse, float bpm, bool isPlaying, bool active,
                        bool forceTransportSync) override {
        const std::string key = makeKey(trackId, clipId);
        DesiredState& state = states[key];
        const bool selected = selectedTrack(trackId);
        state.filePath = filePath;
        state.numChannels = numChannels;
        state.sourceBeat = sourceBeat;
        state.contentDurationBeats = std::max(1.0 / 24.0, contentDurationBeats);
        state.sourceStartBeat = std::max(0.0, sourceStartBeat);
        state.sourceFileDurationBeats = std::max(1.0 / 24.0, sourceFileDurationBeats);
        state.gain = gain * trackVolume * volume.get();
        state.clipPlaybackRate = std::max(0.0f, clipPlaybackRate);
        state.playbackRate = clipPlaybackRate * playbackRate.get();
        state.reverse = reverse;
        state.bpm = bpm > 0.0f ? bpm : 120.0f;
        state.transportPlaying = isPlaying;
        state.audible = selected && state.gain > 0.0f;
        state.playing = isPlaying && active && state.audible;
        // The synthdef owns an audio-rate read head. The transport is used
        // only for one-shot phase correction at discontinuities.
        state.forceTransportSync = forceTransportSync;

        for(auto* manager : servers) {
            if(manager == nullptr || manager->getServer() == nullptr) continue;
            auto* server = manager->getServer();
            if(serverReady[server]) ensureVoice(server, key, state);
            auto it = voices.find(server);
            if(it == voices.end()) continue;
            auto voiceIt = it->second.find(key);
            if(voiceIt == it->second.end() || voiceIt->second.synth == nullptr) continue;
            applyState(voiceIt->second, state);
        }
    }

    void releaseWaveClip(const std::string& trackId, const std::string& clipId) override {
        const std::string key = makeKey(trackId, clipId);
        states.erase(key);
        for(auto& serverVoices : voices) {
            auto it = serverVoices.second.find(key);
            if(it != serverVoices.second.end()) {
                freeVoice(it->second);
                serverVoices.second.erase(it);
            }
        }
    }

    // "Show source in canvas" on a Wave clip: this node, when it plays that track.
    ofxOceanodeAbstractParameter* waveTrackCanvasParameter(const std::string& trackId) override {
        return selectedTrack(trackId) ? trackSelectorParameter.get() : nullptr;
    }

private:
    struct DesiredState {
        std::string filePath;
        int numChannels = 0;
        double sourceBeat = 0.0;
        double contentDurationBeats = 4.0;
        double sourceStartBeat = 0.0;
        double sourceFileDurationBeats = 4.0;
        // A clip that repeats its slice: the source beats the whole clip
        // plays, every pass counted (0: the slice once), and where in the
        // slice the first pass starts. sourceBeat runs on through the passes.
        double playedSourceBeats = 0.0;
        double loopOffsetBeats = 0.0;
        // Where the clip's audio ends, in the beats sourceBeat counts.
        double endSourceBeat() const { return playedSourceBeats > 0.0 ? playedSourceBeats : contentDurationBeats; }
        float gain = 0.0f;
        // Source beats per timeline beat, as computed by the timeline. Used
        // to predict where the transport should be on the next frame.
        float clipPlaybackRate = 1.0f;
        // Effective synth rate (clip rate times this node's Playback Rate).
        float playbackRate = 1.0f;
        float bpm = 120.0f;
        bool reverse = false;
        // Stretched in time by grains (the pitch stays) instead of read at
        // another speed: a synthdef of its own, waveTrackStretchPlayerN.
        bool timestretch = false;
        // Semitones above its pitch. A transposed clip plays through the
        // grains as well, timestretched or not: they are what moves the
        // pitch without moving the speed.
        float transposeSemitones = 0.0f;
        bool grains() const { return timestretch || transposeSemitones != 0.0f; }
        // The track's filter (0 off, 1 low-pass, 2 high-pass, 3 band-pass).
        int filterType = 0;
        float filterFreq = 20000.0f;
        float filterRes = 0.0f;
        bool playing = false;
        bool transportPlaying = false;
        bool audible = false;
        bool forceTransportSync = false;
    };

    struct Voice {
        std::string filePath;
        int numChannels = 0;
        bool grains = false;   // waveTrackStretchPlayerN instead of waveTrackPlayerN
        std::vector<ofxSCBuffer*> buffers;
        ofxSCSynth* synth = nullptr;
        // Server this voice lives on (ofxSCNode::getServer() is protected).
        ofxSCServer* server = nullptr;
        double lastSourceBeat = -1.0;
        double lastUpdateTime = -1.0;
        // Reset requests are sent as a changing counter so two consecutive
        // resets can never collapse into one held flag.
        int jumpCounter = 0;
        // After the playhead leaves a clip at its natural end the synth keeps
        // its gate open until its own audio-rate read head has reached the
        // end of the slice (the synthdef closes the output there itself).
        bool tailing = false;
        double tailUntil = 0.0;
        bool created = false;
        // Inactive (play=0) values last sent with /n_set: an idle clip resends
        // nothing until one of them changes. Cleared on (re)creation and by
        // every active message.
        std::vector<float> inactiveSent;
        // When play=0 first went out, and the inactive frames since. Once the
        // synth's 3 ms release is long over it is paused (/n_run 0); the next
        // active message runs it again just before its reset.
        double playZeroSince = -1.0;
        int inactiveFrames = 0;
        bool paused = false;
        // After a resume /n_run 1 is repeated with each active message for a
        // moment, so a pause that reached the server late cannot stick.
        double resumeRepeatUntil = -1.0;
    };

    std::vector<serverManager*> servers;
    ofParameter<int> trackSelector;
    ofParameter<float> volume;
    ofParameter<float> playbackRate;
    std::shared_ptr<ofxOceanodeParameter<int>> trackSelectorParameter;
    std::vector<std::string> trackOptions;
    std::map<std::string, DesiredState> states;
    std::map<ofxSCServer*, std::map<std::string, Voice>> voices;
    std::map<ofxSCServer*, int> outputBuses;
    std::map<ofxSCServer*, bool> serverReady;
    std::set<std::string> warnedMissingPaths;
    std::map<std::string, uint64_t> missingCheckedMs;   // file path -> last failed lookup
    // The timeline keys a Wave track's voices by its timeline and track id
    // (as its engine reports them to this provider), and a clip by its id.
    static std::string makeKey(const std::string& trackKey, const std::string& clipId) {
        return trackKey + "\n" + clipId;
    }
    static std::string trackKeyOf(const ofxOceanodeTimelineManager::TimelineRef& ref, const std::string& trackId) {
        return ofxOceanodeTimelineManager::timeSourceId(ref) + "|" + trackId;
    }
    // Every Wave track of every timeline, with its key and a name.
    struct WaveTrack { std::string key; std::string name; const ofxOceanodeTimelineTrack* track; };
    std::vector<WaveTrack> waveTracks() const {
        std::vector<WaveTrack> result;
        if(getHostContainer() == nullptr || !getHostContainer()->getAutomationExtension()) return result;
        const auto& timeline = getHostContainer()->getTimelineManager();
        const auto sequences = timeline.allTimelineSequences();
        for(const auto& [ref, sequence] : sequences)
            for(const auto& track : sequence->tracks) {
                if(!track.isWaveTrack) continue;
                const std::string name = sequences.size() > 1 ? timeline.timelineName(ref) + " / " + track.name : track.name;
                result.push_back({trackKeyOf(ref, track.id), name, &track});
            }
        return result;
    }

    bool selectedTrack(const std::string& trackKey) const {
        if(trackSelector.get() == 0) return true;
        int option = 1;
        for(const auto& wave : waveTracks())
            if(option++ == trackSelector.get()) return wave.key == trackKey;
        return false;
    }

    void refreshTrackOptions() {
        std::vector<std::string> next{"Mix"};
        for(const auto& wave : waveTracks()) next.push_back(wave.name);
        if(next == trackOptions) return;
        trackOptions = std::move(next);
        const int selected = ofClamp(trackSelector.get(), 0, static_cast<int>(trackOptions.size()) - 1);
        trackSelector.set("Wave Track", selected, 0, static_cast<int>(trackOptions.size()) - 1);
        if(trackSelectorParameter != nullptr) trackSelectorParameter->setDropdownOptions(trackOptions);
    }

    std::string resolvePath(const std::string& input) const {
        if(input.empty()) return {};
        if(input[0] == '/') return input;
        const std::string dataPath = ofToDataPath(input, true);
        if(ofFile::doesFileExist(dataPath)) return dataPath;
        return ofToDataPath("Supercollider/Samples/" + input, true);
    }

    void syncVoicesFromTimeline(ofxSCServer* server) {
        for(const auto& wave : waveTracks()) {
            const auto& track = *wave.track;
            for(const auto& clip : track.clips) {
                if(clip.waveFilePath.empty() || clip.waveNumChannels <= 0) continue;
                DesiredState state;
                const std::string key = makeKey(wave.key, clip.id);
                auto stateIt = states.find(key);
                if(stateIt != states.end()) state = stateIt->second;
                state.filePath = clip.waveFilePath;
                state.numChannels = clip.waveNumChannels;
                state.contentDurationBeats = std::max(1.0 / 24.0, clip.contentDurationBeats);
                state.sourceStartBeat = std::max(0.0, clip.waveSourceStartBeat);
                state.sourceFileDurationBeats = std::max(1.0 / 24.0,
                    clip.waveFileDurationBeats > 0.0
                        ? clip.waveFileDurationBeats
                        : clip.waveFileDurationMs * std::max(1.0f, state.bpm) / 60000.0);
                state.reverse = clip.waveReverse;
                states[key] = state;
                ensureVoice(server, key, state);
            }
        }
    }

    void ensureVoice(ofxSCServer* server, const std::string& key, const DesiredState& state) {
        if(server == nullptr || state.numChannels <= 0 || state.numChannels > 16 || state.filePath.empty()) return;
        auto& voice = voices[server][key];
        if(voice.synth != nullptr && (voice.filePath != state.filePath || voice.numChannels != state.numChannels ||
                                      voice.grains != state.grains()))
            freeVoice(voice);
        if(voice.synth != nullptr) return;
        // A missing file is looked for again every 2 s, not stat'ed per clip
        // per server on every frame.
        const uint64_t nowMs = ofGetElapsedTimeMillis();
        auto missing = missingCheckedMs.find(state.filePath);
        if(missing != missingCheckedMs.end() && nowMs - missing->second < 2000) return;
        const std::string path = resolvePath(state.filePath);
        if(!ofFile::doesFileExist(path)) {
            missingCheckedMs[state.filePath] = nowMs;
            if(warnedMissingPaths.insert(path).second)
                ofLogWarning("timelineWaveTrack") << "Wave file is unavailable to SuperCollider: " << path;
            return;
        }
        if(missing != missingCheckedMs.end()) missingCheckedMs.erase(missing);
        voice.filePath = state.filePath;
        voice.numChannels = state.numChannels;
        voice.grains = state.grains();
        for(int ch = 0; ch < state.numChannels; ++ch) {
            auto* buffer = new ofxSCBuffer(0, 0, server);
            buffer->readChannel(path, {ch});
            voice.buffers.push_back(buffer);
        }
        voice.synth = new ofxSCSynth((state.grains() ? "waveTrackStretchPlayer" : "waveTrackPlayer") +
                                     ofToString(state.numChannels), server);
        voice.server = server;
        for(int ch = 0; ch < state.numChannels; ++ch)
            voice.synth->set("buf" + ofToString(ch), voice.buffers[ch]->index);
        if(outputBuses.count(server)) voice.synth->set("out", outputBuses[server]);
        if(serverReady[server]) createVoice(server, key, voice);
    }

    void createVoice(ofxSCServer* server, const std::string& key, Voice& voice) {
        if(voice.synth == nullptr || voice.created) return;
        voice.synth->createAndRun(0, 1, getActive());
        voice.created = true;
        voice.paused = false;
        voice.resumeRepeatUntil = -1.0;
        voice.inactiveSent.clear();
        voice.playZeroSince = -1.0;
        voice.inactiveFrames = 0;
        auto stateIt = states.find(key);
        if(stateIt != states.end()) applyState(voice, stateIt->second);
    }

    // Seconds of GUI/OSC latency that a clip end may lag behind the audio
    // read head. The synth is silent after its own slice end, so holding the
    // gate slightly longer than needed is inaudible.
    static constexpr double kNaturalEndWindowSec = 0.25;
    static constexpr double kTailGraceSec = 0.25;
    // Maximum disagreement between the predicted and the reported transport
    // position before it is treated as a seek.
    static constexpr double kJumpToleranceSec = 0.1;

    // Delay after the first play=0 before a voice is paused: far past the
    // synth's 3 ms release, and at least two inactive frames later.
    static constexpr double kPauseAfterSec = 0.1;

    // True when the values went out as one /n_set to the created synth.
    // resume: run the paused synth again just before the values. Both go
    // through sendMsg, the path (and latency timetag) the values always took;
    // ofxSCServer::sendBundle would nest them in an immediate bundle instead.
    bool sendParams(Voice& voice, const std::vector<std::pair<std::string, float>>& params, bool resume = false) {
        if(voice.synth == nullptr) return false;
        auto* server = voice.server;
        if(voice.created && voice.synth->isCreated() && server != nullptr) {
            // One /n_set message: every value (in particular beatTransport
            // and the jump counter) is applied in the same control block,
            // so the reset latches the phase that belongs to this frame.
            ofxOscMessage m;
            m.setAddress("/n_set");
            m.addIntArg(voice.synth->nodeID);
            for(const auto& param : params) {
                m.addStringArg(param.first);
                m.addFloatArg(param.second);
            }
            if(resume) {
                ofxOscMessage runMsg;
                runMsg.setAddress("/n_run");
                runMsg.addIntArg(voice.synth->nodeID);
                runMsg.addIntArg(1);
                server->sendMsg(runMsg);
            }
            server->sendMsg(m);
            return true;
        }
        for(const auto& param : params)
            voice.synth->set(param.first, static_cast<double>(param.second));
        return false;
    }

    void applyState(Voice& voice, const DesiredState& state) {
        if(voice.synth == nullptr) return;
        // An offline capture is frame-stepped: its frames come faster (or
        // slower) than the time they stand for, so everything timed here
        // goes by the capture's clock, as the transport does.
        const double now = voice.server != nullptr && voice.server->isNRTCapturing()
            ? ofxOceanodeTime::getInstance()->getGlobalTimeState().time
            : ofGetElapsedTimeMillis() / 1000.0;
        const double dt = voice.lastUpdateTime < 0.0 || now < voice.lastUpdateTime ? 1.0 / 60.0 : now - voice.lastUpdateTime;
        voice.lastUpdateTime = now;
        const double sourceBeatsPerSecond =
            std::max(1e-6, static_cast<double>(state.clipPlaybackRate)) * state.bpm / 60.0;

        if(!state.playing) {
            // The clip became inactive. If that happened because the playhead
            // simply ran past the clip end, the audio read head may still be
            // a few milliseconds (one GUI frame plus OSC latency) away from
            // the slice end. Cutting the gate here was what dropped the end
            // of the last slice, so let the synth finish on its own.
            if(voice.lastSourceBeat >= 0.0 && state.transportPlaying && state.audible) {
                const double remainingSec =
                    (state.endSourceBeat() - voice.lastSourceBeat) / sourceBeatsPerSecond;
                if(remainingSec < kNaturalEndWindowSec) {
                    voice.tailing = true;
                    // Remaining time at the synth's actual rate (which
                    // includes this node's Playback Rate multiplier).
                    const double audioBeatsPerSecond =
                        std::max(1e-3, static_cast<double>(state.playbackRate)) * state.bpm / 60.0;
                    const double remainingAudioSec = std::max(0.0,
                        (state.endSourceBeat() - voice.lastSourceBeat) / audioBeatsPerSecond);
                    voice.tailUntil = now + std::min(remainingAudioSec, kNaturalEndWindowSec) + kTailGraceSec;
                }
            }
            voice.lastSourceBeat = -1.0;
            if(voice.tailing && state.transportPlaying && state.audible && now < voice.tailUntil) {
                return; // leave play=1; the synth's own end fade closes it
            }
            voice.tailing = false;
            const std::vector<std::pair<std::string, float>> params{
                {"clipStartBeat", 0.0f},
                {"clipLenBeats", static_cast<float>(state.contentDurationBeats)},
                {"sourceStartBeat", static_cast<float>(state.sourceStartBeat)},
                {"sourceFileDurationBeats", static_cast<float>(state.sourceFileDurationBeats)},
                {"playedBeats", static_cast<float>(state.playedSourceBeats)},
                {"loopOffsetBeats", static_cast<float>(state.loopOffsetBeats)},
                {"bpm", state.bpm},
                {"playbackRate", state.playbackRate},
                {"reverse", state.reverse ? 1.0f : 0.0f},
                {"gain", state.gain},
                // (Not the filter: an idle clip under a filter curve would
                // resend every frame; it arrives with the next active message.)
                {"play", 0.0f}
            };
            bool same = voice.inactiveSent.size() == params.size();
            for(size_t i = 0; same && i < params.size(); ++i)
                same = voice.inactiveSent[i] == params[i].second;
            if(!same) {
                voice.inactiveSent.clear();
                if(sendParams(voice, params)) {
                    for(const auto& param : params) voice.inactiveSent.push_back(param.second);
                    if(voice.playZeroSince < 0.0) {
                        voice.playZeroSince = now;
                        voice.inactiveFrames = 0;
                    }
                }
            }
            // Not while an offline render is captured: its score time is
            // frame-stepped, not the wall clock this delay is measured in.
            // Not the stretch player either: Warp1's grains in flight would be
            // frozen and heard again at the next entry (the plain player reads
            // its buffer statelessly, so a paused voice resumes identically).
            if(!voice.grains &&
               !voice.paused && voice.playZeroSince >= 0.0 && ++voice.inactiveFrames >= 2 &&
               now - voice.playZeroSince >= kPauseAfterSec &&
               voice.server != nullptr && !voice.server->isNRTCapturing()) {
                voice.synth->run(false);
                voice.paused = true;
            }
            return;
        }

        // A reset is required when the voice (re)starts, the timeline reports
        // a discontinuity (loop wrap), or the reported source position does
        // not follow from the previous one (a seek, even inside the clip).
        bool jumped = voice.tailing || state.forceTransportSync || voice.lastSourceBeat < 0.0;
        if(!jumped) {
            const double expected = voice.lastSourceBeat + dt * sourceBeatsPerSecond;
            const double tolerance = std::max(kJumpToleranceSec, dt * 0.5) * sourceBeatsPerSecond;
            jumped = std::abs(state.sourceBeat - expected) > tolerance;
        }
        voice.tailing = false;
        if(jumped) voice.jumpCounter = (voice.jumpCounter + 1) % (1 << 20);

        // The first GUI frame after a clip entry or loop wrap can arrive
        // partway into its attack. Start at source zero if that position is
        // within a frame of the boundary; an established seek uses its exact
        // reported position. Cap long GUI stalls to avoid replaying old audio.
        const double entryWindowBeats =
            (std::min(dt, 1.0 / 30.0) + 1.0 / 240.0) * sourceBeatsPerSecond;
        const bool enteredAtStart = jumped && state.sourceBeat <= entryWindowBeats;
        const double resetSourceBeat = enteredAtStart ? 0.0 : state.sourceBeat;

        // beatTransport is sent in the same message as the reset request;
        // otherwise it only feeds the legacy in-range gate.
        // A paused voice always arrives here with jumped set (play=0 cleared
        // lastSourceBeat), so the reset below goes out right behind its /n_run 1.
        // A deactivated node stays paused; activate() runs the voice again.
        if(voice.paused && getActive()) voice.resumeRepeatUntil = now + 0.5;
        const bool resume = (voice.paused || now < voice.resumeRepeatUntil) && getActive();
        voice.paused = false;
        voice.inactiveSent.clear();
        voice.playZeroSince = -1.0;
        voice.inactiveFrames = 0;
        std::vector<std::pair<std::string, float>> params{
            {"clipStartBeat", 0.0f},
            {"clipLenBeats", static_cast<float>(state.contentDurationBeats)},
            {"sourceStartBeat", static_cast<float>(state.sourceStartBeat)},
            {"sourceFileDurationBeats", static_cast<float>(state.sourceFileDurationBeats)},
            {"playedBeats", static_cast<float>(state.playedSourceBeats)},
            {"loopOffsetBeats", static_cast<float>(state.loopOffsetBeats)},
            {"bpm", state.bpm},
            {"playbackRate", state.playbackRate},
            {"reverse", state.reverse ? 1.0f : 0.0f},
            {"gain", state.gain},
            {"filterType", static_cast<float>(state.filterType)},
            {"filterFreq", state.filterFreq},
            {"filterRes", state.filterRes},
            {"beatTransport", static_cast<float>(resetSourceBeat)},
            {"jump", static_cast<float>(voice.jumpCounter)},
            {"play", 1.0f}
        };
        // The grain player alone has a pitch apart from its speed.
        if(voice.grains) {
            params.push_back({"pitchRate", std::pow(2.0f, state.transposeSemitones / 12.0f)});
            params.push_back({"keepPitch", state.timestretch ? 1.0f : 0.0f});
        }
        sendParams(voice, params, resume);
        voice.lastSourceBeat = state.sourceBeat;
    }

    static void freeVoice(Voice& voice) {
        if(voice.synth != nullptr) {
            voice.synth->free();
            delete voice.synth;
            voice.synth = nullptr;
        }
        for(auto* buffer : voice.buffers) {
            if(buffer != nullptr) {
                buffer->free();
                delete buffer;
            }
        }
        voice.buffers.clear();
        voice.created = false;
        voice.lastSourceBeat = -1.0;
        voice.lastUpdateTime = -1.0;
        voice.tailing = false;
        voice.inactiveSent.clear();
        voice.playZeroSince = -1.0;
        voice.inactiveFrames = 0;
        voice.paused = false;
        voice.resumeRepeatUntil = -1.0;
    }
};

#endif // OFXOCEANODESC_HAS_TIMELINE

#endif
