//
//  ofxOceanodeSuperColliderControllerRender.inl
//  ofxOceanodeSuperCollider
//
//  ofxOceanodeSuperColliderController: Timeline Render Audio.
//  Part of ofxOceanodeSuperColliderController.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

#include "ofxSCBuffer.h"
#include "ofxSCNode.h"

int ofxOceanodeSuperColliderController::maxNRTChannels() const{
    // Every server renders the same width, so the narrowest one sets it.
    int channels = std::numeric_limits<int>::max();
    for(auto s : outputServers){
        if(s != nullptr) channels = std::min(channels, std::max(1, s->preferences.numOutputBusChannels));
    }
    return channels == std::numeric_limits<int>::max() ? 128 : channels;
}

int ofxOceanodeSuperColliderController::patchOutputChannels() const{
    // The servers' bus count is a ceiling (128 by default), not what the
    // patch plays: a stereo mixer into an Output on Chan 0 uses two. A render
    // that wide is mostly silence, and its downmix spread two channels over
    // 128 positions, left of centre.
    const int ceiling = maxNRTChannels();
    int used = 0;
    for(auto s : outputServers){
        if(s == nullptr) continue;
        for(scOutput* output : s->getOutputNodes()){
            if(output == nullptr) continue;
            const int width = output->getInputNumChannels();
            if(width == 0) continue;            // nothing wired in
            if(width < 0) return ceiling;       // the source does not say
            used = std::max(used, output->getOutputChannel() + width);
        }
    }
    return used > 0 ? std::min(used, ceiling) : ceiling;
}

void ofxOceanodeSuperColliderController::openTimelineRender(const TimelineRenderSettings& settings){
    timelineRenderWindowOpen = true;
    if(isTimelineRendering()) return;
    timelineRender = settings;
    timelineRender.channels = timelineRender.channelsFollowProject ? patchOutputChannels()
        : std::max(1, std::min(timelineRender.channels, maxNRTChannels()));
    timelineRenderMessage.clear();
    timelineRenderFailed = false;
}

void ofxOceanodeSuperColliderController::startTimelineRender(){
#if SC_HAS_TIMELINE_RENDER
    auto& host = ofxOceanodeTimelineRender::host();
    timelineRenderFailed = true;
    // A project without a timeline (or whose timeline window was never drawn) has nobody to fill the host's
    // hooks: the root transport is all a free-running patch needs.
    if(!host.globalBeat)
        host.globalBeat = [](){ auto* root = ofxOceanodeShared::getRootContainer(); return root != nullptr ? root->getTransportState().beatPosition : 0.0; };
    if(!host.suspendLoops) host.suspendLoops = [](bool){};
    if(!host.seekGlobalBeat)
        host.seekGlobalBeat = [](double beat){
            auto* root = ofxOceanodeShared::getRootContainer();
            if(root == nullptr) return;
            if(auto transport = root->getTransport()) transport->seekToBeat(std::max(0.0, beat));
        };
    if(isNRTBusy()){ timelineRenderMessage = "Another offline capture, render or bake is running"; return; }
    const auto& s = timelineRender;
    if(!s.onGlobalClock){ timelineRenderMessage = "This timeline runs on a clock of its own"; return; }
    if(s.outBeat <= s.inBeat + 1e-6){ timelineRenderMessage = "Out must come after In"; return; }
    if(s.path.empty()){ timelineRenderMessage = "Choose a file to render to"; return; }
    joinFinishedNRTThread();

    timelineRenderRun = s;
    timelineRenderRun.cycles = std::max(1, s.cycles);
    if(timelineRenderRun.cycles > 1){
        timelineRenderRun.outBeat = s.inBeat + (s.outBeat - s.inBeat) * timelineRenderRun.cycles;
        timelineRenderRun.loopable = false;
    }
    if(timelineRenderRun.loopable){
        // The tail is the loop ringing into its own start: no new notes in it
        timelineRenderRun.stopAtOut = true;
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
        // Whatever rang into In from before it would be in the loop twice,
        // once from before In and once folded from the tail.
        timelineRenderRun.fromStart = false;
        timelineRenderRun.prerollBars = 0.0f;
#endif
    }
    timelineRenderRun.channels = std::max(1, std::min(s.channels, maxNRTChannels()));
    // Folding needs more than two channels to fold
    timelineRenderRun.stereoDownmix = s.stereoDownmix && timelineRenderRun.channels > 2;
    ofDirectory::createDirectory(ofFilePath::getEnclosingDirectory(timelineRenderRun.path, false), false, true);
    timelineRenderTempPath = ofFilePath::removeExt(timelineRenderRun.path) + "_fullrender.wav";

    // The recorder's own choices are set aside for the window's.
    timelineRenderSavedSourceLabels = nrtSourceLabels;
    timelineRenderSavedRecordStems = nrtRecordStems;
    timelineRenderSavedServerMasters = nrtServerMasters;
    timelineRenderSavedRemoveDC = nrtRemoveDC;
    timelineRenderSavedDuration = nrtDuration;
    // One label per server, by server index; the master unless stems alone
    // were asked for (it is still written if none of them is found).
    nrtSourceLabels = timelineRenderRun.stemSources;
    nrtSourceLabels.resize(outputServers.size());
    nrtRecordStems = timelineRenderRun.withMaster;
    nrtServerMasters = false;
    // A stems-only render does not write this file, and one left by a
    // failed cut would be taken for this render's master.
    std::remove(timelineRenderTempPath.c_str());
    // Over the whole render, before the cut: the filter has settled by In.
    nrtRemoveDC = timelineRenderRun.removeDC;

    // Before arming: the timelines schedule ahead, across a loop's wrap too.
    // Several cycles: the loops stay on and play In..Out again each time
    // (the live pass plays the same way).
    host.suspendLoops(timelineRenderRun.cycles <= 1);
    // The capture starts at the transport's start, beat 0 at time 0, or a
    // pre-roll before In, that beat at time 0.
    timelineRenderStartBeat = 0.0;
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
    if(!timelineRenderRun.fromStart && host.seekGlobalBeat)
        timelineRenderStartBeat = std::max(0.0, timelineRenderRun.inBeat -
            std::max(0.0f, timelineRenderRun.prerollBars) * std::max(0.25, timelineRenderRun.beatsPerBar));
#endif
    timelineRenderArmedAt = ofGetElapsedTimeMillis();
    // What only exists live is recorded first, in real time, from the same
    // start, with the same loops: file time is transport time.
    if(timelineRenderRun.recordLive && collectLiveSources()){
        beginLivePass();
        return;
    }
    armTimelineRender();
#endif
}

void ofxOceanodeSuperColliderController::armTimelineRender(){
#if SC_HAS_TIMELINE_RENDER
    auto& host = ofxOceanodeTimelineRender::host();
    (void)host;
    const int fileChannels = timelineRenderRun.stereoDownmix ? 2 : timelineRenderRun.channels;
    // Stopped while arming, the timeline shuts its gates (and nothing new
    // opens one), so the state the capture writes at time zero has them
    // closed and what opens on beat 0 is an edge (see beginNRTRecording).
    // Parked where the capture starts, its curves hold their values there:
    // that state is the start's, not wherever the playhead was paused.
    ofxOceanodeTime::getInstance()->setIsPlaying(false);
    ofxOceanodeTime::getInstance()->resetTransportToStart();
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
    if(timelineRenderStartBeat > 0.0) host.seekGlobalBeat(timelineRenderStartBeat);
#endif
    timelineRenderArmFrame = ofGetFrameNum();
    timelineRenderState = TimelineRenderState::Arming;
    timelineRenderMessage.clear();
    timelineRenderFailed = false;
    // Before arming, which builds the output synths the score is made of.
    setTimelineRenderStereoMix(true);
    if(!armNRTRecording(0, fileChannels, timelineRenderTempPath))
        finishTimelineRender(false, nrtStatus.empty() ? "Could not prepare the render" : nrtStatus);
#endif
}

// Debug hook: a render started from a file instead of the timeline menu, so
// Render Audio can be run unattended. The file is removed when read.
// {"path": "/abs/out.wav", "in": 0, "out": 32, "bpm": 52, "beatsPerBar": 4,
//  "tail": 2, "keepScore": true, "timeline": "Timeline 1"}
void ofxOceanodeSuperColliderController::pollAutoRender(){
#if SC_HAS_TIMELINE_RENDER
    if(ofGetFrameNum() % 60 != 0 || isTimelineRendering()) return;
    const std::string file = ofToDataPath("Supercollider/NRT/autorender.json", true);
    if(!ofFile::doesFileExist(file, false)) return;
    ofJson json;
    try { json = ofLoadJson(file); } catch(...) {}
    std::remove(file.c_str());
    if(!json.is_object() || !json.contains("path")) { ofLogError("Render") << "autorender.json: no path"; return; }
    TimelineRenderSettings settings = timelineRender;
    settings.path = json["path"].get<std::string>();
    settings.timelineName = json.value("timeline", std::string("Timeline 1"));
    settings.inBeat = json.value("in", 0.0);
    settings.outBeat = json.value("out", 16.0);
    settings.bpm = json.value("bpm", 120.0f);
    settings.beatsPerBar = json.value("beatsPerBar", 4.0);
    settings.tailSeconds = json.value("tail", 2.0f);
    settings.keepScore = json.value("keepScore", true);
    settings.cycles = json.value("cycles", 1);
    settings.recordLive = json.value("live", true);
    // ("free": true, or no timeline at all: the patch runs free from the top for `out` beats.)
    settings.freeRun = json.value("free", false);
    settings.liveTestNodes.clear();
    if(json.contains("liveNodes") && json["liveNodes"].is_array())
        for(const auto& name : json["liveNodes"]) if(name.is_string()) settings.liveTestNodes.push_back(name.get<std::string>());
    settings.onGlobalClock = true;
    ofLogNotice("Render") << "autorender.json: rendering " << settings.inBeat << ".." << settings.outBeat << " to " << settings.path;
    openTimelineRender(settings);
    startTimelineRender();
#endif
}

// ---- Live sources: recorded in real time before the offline capture ----

static std::string timelineLiveNodeName(scNode* node){
    std::string name = node->nodeName() + "_" + ofToString(node->getNumIdentifier());
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

bool ofxOceanodeSuperColliderController::collectLiveSources(){
    // (A failed render's recordings stay on disk beside it.)
    releaseLiveCapture(false);
    timelineLive.clear();
    const std::string base = ofFilePath::removeExt(timelineRenderTempPath);
    for(auto manager : outputServers){
        if(manager == nullptr || manager->getServer() == nullptr) continue;
        for(scNode* node : manager->getGraphNodes()){
            if(node == nullptr) continue;
            const std::string name = timelineLiveNodeName(node);
            int channels = node->getLiveSourceChannels();
            if(channels <= 0){
                const auto& test = timelineRenderRun.liveTestNodes;
                if(std::find(test.begin(), test.end(), name) == test.end()) continue;
                channels = node->getOutputNumChannels(0) > 0 ? node->getOutputNumChannels(0) : 2;
            }
            const int bus = node->getOutputBusIndex(manager->getServer(), 0);
            if(bus < 0) continue;
            TimelineLiveCapture live;
            live.manager = manager;
            live.node = node;
            live.name = name;
            live.channels = std::clamp(channels, 1, 8);
            live.bus = bus;
            live.path = base + "_live" + ofToString((int)timelineLive.size() + 1) + ".wav";
            timelineLive.push_back(live);
        }
    }
    return !timelineLive.empty();
}

void ofxOceanodeSuperColliderController::beginLivePass(){
#if SC_HAS_TIMELINE_RENDER
    // Parked at the capture's start, stopped for a frame first, as arming does.
    ofxOceanodeTime::getInstance()->setIsPlaying(false);
    ofxOceanodeTime::getInstance()->resetTransportToStart();
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
    if(timelineRenderStartBeat > 0.0) ofxOceanodeTimelineRender::host().seekGlobalBeat(timelineRenderStartBeat);
#endif
    timelineRenderArmFrame = ofGetFrameNum();
    timelineLiveStep = 0;
    timelineRenderState = TimelineRenderState::LiveArming;
    timelineRenderMessage.clear();
    timelineRenderFailed = false;
#endif
}

void ofxOceanodeSuperColliderController::updateLivePass(){
#if SC_HAS_TIMELINE_RENDER
    auto& host = ofxOceanodeTimelineRender::host();
    const uint64_t now = ofGetElapsedTimeMillis();
    if(timelineRenderState == TimelineRenderState::LiveArming){
        if(timelineLiveStep == 0){
            if(ofGetFrameNum() < timelineRenderArmFrame + 2) return;
            // A file per source, written as it plays (DiskOut).
            for(auto& live : timelineLive){
                ofxSCServer* server = live.manager->getServer();
                live.buffer = new ofxSCBuffer(65536, live.channels, server);
                if(live.buffer->index < 0){
                    finishTimelineRender(false, "No free buffer to record " + live.name + " live");
                    return;
                }
                live.buffer->alloc();
                ofxOscMessage write;
                write.setAddress("/b_write");
                write.addIntArg(live.buffer->index);
                write.addStringArg(live.path);
                write.addStringArg("wav");
                write.addStringArg("float");
                write.addIntArg(0);
                write.addIntArg(0);
                write.addIntArg(1);     // left open for DiskOut
                server->sendMsg(write);
                live.recorder = ofxSCNode::id_base++;   // node ids are one counter for every server
            }
            timelineLiveStep = 1;
            timelineLiveStepFrame = ofGetFrameNum();
            return;
        }
        // A few frames for the files to open.
        if(ofGetFrameNum() < timelineLiveStepFrame + 8) return;
        // Each recorder at the tail of the tree (after its source, wherever
        // the graph moves it), started now: the transport's first events are
        // due a few ms after the frame that starts it (measured: recorders
        // timetagged with the server latency, 0.2 s, began that much late).
        for(auto& live : timelineLive){
            ofxSCServer* server = live.manager->getServer();
            ofxOscMessage rec;
            rec.setAddress("/s_new");
            rec.addStringArg("OceanodeLiveRec" + ofToString(live.channels));
            rec.addIntArg(live.recorder);
            rec.addIntArg(1);
            rec.addIntArg(0);
            rec.addStringArg("bus"); rec.addFloatArg((float)live.bus);
            rec.addStringArg("buf"); rec.addFloatArg((float)live.buffer->index);
            server->sendMsg(rec);
        }
        ofxOceanodeTime::getInstance()->setIsPlaying(true);
        timelineLiveStartMs = timelineLiveLastMoveMs = now;
        timelineLiveOutMs = -1;
        timelineLivePrevBeat = timelineRenderStartBeat;
        timelineRenderState = TimelineRenderState::LiveRecording;
        return;
    }
    if(timelineRenderState == TimelineRenderState::LiveRecording){
        const double beat = host.globalBeat ? host.globalBeat() : 0.0;
        if(beat > timelineLivePrevBeat + 1e-9) timelineLiveLastMoveMs = now;
        timelineLivePrevBeat = beat;
        if(timelineLiveOutMs < 0 && beat >= timelineRenderRun.outBeat){
            timelineLiveOutMs = (int64_t)now;
            if(timelineRenderRun.stopAtOut) ofxOceanodeTime::getInstance()->setIsPlaying(false);
        }
        if(timelineLiveOutMs < 0 && now - timelineLiveLastMoveMs > 5000){
            ofxOceanodeTime::getInstance()->setIsPlaying(false);
            finishTimelineRender(false, "The transport stopped before Out while recording the live sources");
            return;
        }
        if(timelineLiveOutMs < 0) return;
        // The tail too, and the latency the transport's last events carry.
        const float latency = timelineLive.empty() ? 0.0f : timelineLive.front().manager->getServer()->getLatency();
        if(now < (uint64_t)timelineLiveOutMs + (uint64_t)((timelineRenderRun.tailSeconds + latency) * 1000.0f) + 250) return;
        ofxOceanodeTime::getInstance()->setIsPlaying(false);
        for(auto& live : timelineLive){
            ofxSCServer* server = live.manager->getServer();
            ofxOscMessage stop;
            stop.setAddress("/n_free");
            stop.addIntArg(live.recorder);
            server->sendMsg(stop);
            ofxOscMessage close;
            close.setAddress("/b_close");
            close.addIntArg(live.buffer->index);
            server->sendMsg(close);
        }
        timelineLiveCloseMs = now;
        timelineRenderState = TimelineRenderState::LiveClosing;
        return;
    }
    // LiveClosing: the files finished, then the offline render as usual.
    if(now < timelineLiveCloseMs + 750) return;
    for(auto& live : timelineLive){
        if(live.buffer != nullptr){ live.buffer->free(); delete live.buffer; live.buffer = nullptr; }
        live.recorder = -1;
        std::ifstream in(live.path, std::ios::binary | std::ios::ate);
        if(!in || (long long)in.tellg() <= 4096){
            finishTimelineRender(false, "Recording " + live.name + " live did not write " + live.path);
            return;
        }
    }
    ofLogNotice("ofxOceanodeSuperColliderController") << "Render Audio: " << timelineLive.size()
        << " live source(s) recorded in " << (now - timelineLiveStartMs) / 1000.0 << " s";
    armTimelineRender();
#endif
}

// Frees what the live pass holds on the servers; the files too, if asked.
void ofxOceanodeSuperColliderController::releaseLiveCapture(bool removeFiles){
    for(auto& live : timelineLive){
        ofxSCServer* server = live.manager != nullptr ? live.manager->getServer() : nullptr;
        if(server != nullptr && live.recorder >= 0){
            ofxOscMessage stop;
            stop.setAddress("/n_free");
            stop.addIntArg(live.recorder);
            server->sendMsg(stop);
        }
        live.recorder = -1;
        if(live.buffer != nullptr){
            if(server != nullptr){
                ofxOscMessage close;
                close.setAddress("/b_close");
                close.addIntArg(live.buffer->index);
                server->sendMsg(close);
            }
            live.buffer->free();
            delete live.buffer;
            live.buffer = nullptr;
        }
        if(removeFiles) std::remove(live.path.c_str());
    }
    if(removeFiles) timelineLive.clear();
}

void ofxOceanodeSuperColliderController::updateTimelineRender(){
#if SC_HAS_TIMELINE_RENDER
    if(timelineRenderState == TimelineRenderState::LiveArming || timelineRenderState == TimelineRenderState::LiveRecording ||
       timelineRenderState == TimelineRenderState::LiveClosing){
        updateLivePass();
        return;
    }
    if(timelineRenderState == TimelineRenderState::Arming){
        if(isNRTSettling()) return;
        // At least one whole frame stopped (see startTimelineRender)
        if(ofGetFrameNum() < timelineRenderArmFrame + 2) return;
        if(!isNRTArmed()){
            finishTimelineRender(false, "The patch changed while the render was being prepared");
            return;
        }
        // timelineRenderStartBeat: set by startTimelineRender
        auto& renderHost = ofxOceanodeTimelineRender::host();
        timelineRenderPrevTime = 0.0;
        timelineRenderPrevBeat = timelineRenderStartBeat;
        timelineRenderInTime = timelineRenderRun.inBeat <= timelineRenderStartBeat + 1e-9 ? 0.0 : -1.0;
        timelineRenderOutTime = -1.0;
        timelineRenderLastMoveTime = 0.0;
        timelineRenderState = TimelineRenderState::Capturing;
        timelineRenderCaptureAt = ofGetElapsedTimeMillis();
        // The transport starts a little into the score, after the graph is
        // there: a step on beat 0 is not lost to its synth's first blocks.
        // The cut below starts that much later.
        timelineRenderLead = nrtStartLeadSeconds();
        nrtClockLead = timelineRenderLead;
        nrtStateBeforeFirstFrame = true;
        if(!beginNRTRecording(0, timelineRenderRun.stereoDownmix ? 2 : timelineRenderRun.channels,
                              timelineRenderTempPath, true)){
            nrtClockLead = 0.0;
            nrtStateBeforeFirstFrame = false;
            disarmNRTRecording();
            finishTimelineRender(false, nrtStatus.empty() ? "Could not start the capture" : nrtStatus);
            return;
        }
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
        // After the reset to the start that begins a capture.
        if(timelineRenderStartBeat > 0.0) renderHost.seekGlobalBeat(timelineRenderStartBeat);
#endif
        // The live recordings, each after its source's synth as the capture
        // has it now (the graph the score starts from).
        for(auto manager : outputServers){
            if(manager == nullptr) continue;
            std::vector<serverManager::NRTLiveTake> takes;
            for(const auto& live : timelineLive){
                if(live.manager != manager || live.node == nullptr || manager->getServer() == nullptr) continue;
                takes.push_back({live.node->getLastSynthID(manager->getServer()), live.channels, live.path,
                                 live.node->getOutputBusIndex(manager->getServer(), 0)});
            }
            manager->setNRTLiveTakes(takes, timelineRenderLead);
        }
        setTimelineRenderUnthrottled(timelineRenderRun.fastCapture);
        return;
    }
    if(timelineRenderState != TimelineRenderState::Capturing) return;
    if(!nrtCaptureActive){
        finishTimelineRender(false, "The capture was stopped");
        return;
    }
    auto& host = ofxOceanodeTimelineRender::host();
    const double time = ofxOceanodeTime::getInstance()->getGlobalTimeState().time;
    const double beat = host.globalBeat ? host.globalBeat() : 0.0;
    // Where the transport crossed a beat, inside this frame: the cut is not
    // held to the frame rate, and a tempo curve is followed as it plays.
    auto crossing = [&](double target, double& at){
        if(at >= 0.0 || beat < target) return;
        if(beat > timelineRenderPrevBeat + 1e-12 && timelineRenderPrevBeat < target)
            at = timelineRenderPrevTime + (target - timelineRenderPrevBeat) / (beat - timelineRenderPrevBeat)
                                        * (time - timelineRenderPrevTime);
        else at = time;
    };
    const bool reachedOut = timelineRenderOutTime >= 0.0;
    crossing(timelineRenderRun.inBeat, timelineRenderInTime);
    crossing(timelineRenderRun.outBeat, timelineRenderOutTime);
    if(beat > timelineRenderPrevBeat + 1e-9) timelineRenderLastMoveTime = time;
    timelineRenderPrevTime = time;
    timelineRenderPrevBeat = beat;
    // The offline clock runs on with the transport stopped: the tail is the
    // patch ringing out, with no new notes and the automation held.
    if(!reachedOut && timelineRenderOutTime >= 0.0 && timelineRenderRun.stopAtOut)
        ofxOceanodeTime::getInstance()->setIsPlaying(false);

    if(timelineRenderOutTime >= 0.0 && time >= timelineRenderOutTime + timelineRenderRun.tailSeconds + 0.05){
        endNRTRecording(false);
        // The scores are written: what is heard goes back to the controller's.
        setTimelineRenderStereoMix(false);
        setTimelineRenderUnthrottled(false);
        timelineRenderScsynthAt = ofGetElapsedTimeMillis();
        if(nrtRenderThread.joinable()) timelineRenderState = TimelineRenderState::Rendering;
        else finishTimelineRender(false, nrtStatus.empty() ? "Nothing was rendered" : nrtStatus);
        return;
    }
    // A transport that stopped or never moved before Out (an external clock
    // that is not running, a node stopping it) would capture forever.
    if(timelineRenderOutTime < 0.0 && time - timelineRenderLastMoveTime > 5.0){
        endNRTRecording(true);
        finishTimelineRender(false, "The transport stopped before Out (stopped by the patch, or following an external clock?)");
    }
#endif
}

void ofxOceanodeSuperColliderController::completeTimelineRender(){
    // scsynth can crash on its way out (VSTPlugin loaded twice) with the
    // file already complete: judge the files, not the exit code.
    const long long expected = nrtRenderExpectedBytes.load();
    auto complete = [&](const std::string& path){
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        return in && (long long)in.tellg() >= expected - 64 * 1024;
    };
    const bool master = nrtLastMasterWritten;
    const std::vector<std::string> stems = nrtLastStemOutputs;
    const bool stemsAsked = std::any_of(timelineRenderRun.stemSources.begin(), timelineRenderRun.stemSources.end(),
                                        [](const std::string& label){ return !label.empty() && label != "None"; });
    // In and Out are transport times; the transport began timelineRenderLead
    // into the file.
    const double start = std::max(0.0, timelineRenderInTime) + timelineRenderLead;
    // Loopable: In..Out exactly, the tail added onto the start (trimFloatWav)
    const bool loop = timelineRenderRun.loopable;
    const double fold = loop ? (double)timelineRenderRun.tailSeconds : 0.0;
    const double length = timelineRenderOutTime + (loop ? 0.0 : (double)timelineRenderRun.tailSeconds)
                          - std::max(0.0, timelineRenderInTime);
    if(timelineRenderInTime < 0.0 || length <= 0.0){
        finishTimelineRender(false, "Could not cut the render to In..Out; the whole render is in " +
                             (master ? timelineRenderTempPath : ofFilePath::getEnclosingDirectory(timelineRenderTempPath, false)));
        return;
    }
    // A master that failed does not take the stems with it: they are cut
    // first, and the failure is reported with what was written.
    double peak = 0.0;
    std::string masterError;
    // With several servers, each rendered its own master from its own score
    // and they were summed: one that stopped short is the one to look at.
    const std::string tempStem = ofFilePath::removeExt(timelineRenderTempPath);
    auto serverMaster = [&](std::size_t i){ return tempStem + "_S" + ofToString((int)i) + "_MasterMix.wav"; };
    if(master){
        if(!complete(timelineRenderTempPath)){
            std::string which;
            for(std::size_t i = 0; i < outputServers.size(); i++){
                const std::string path = serverMaster(i);
                if(!ofFile::doesFileExist(path, false) || complete(path)) continue;
                which += (which.empty() ? "" : ", ") + ofFilePath::getFileName(path) + ".log";
            }
            masterError = which.empty()
                ? "scsynth could not render the master (see the .log beside " +
                  ofFilePath::getFileName(timelineRenderTempPath) + "; its score, .osc, is kept there too)"
                : "scsynth stopped before the end on a server: see " + which + " beside the file (the scores, "
                  ".osc, are kept there too)";
        }else if(!trimFloatWav(timelineRenderTempPath, timelineRenderRun.path, start, length, peak, fold)){
            masterError = "Could not cut the master to In..Out; the whole render is in " + timelineRenderTempPath;
        }else{
            std::remove(timelineRenderTempPath.c_str());
        }
    }
    // The scores go once their render is good; a failed one is what there
    // is to find out why from.
    if(masterError.empty() && !timelineRenderRun.keepScore){
        std::remove((timelineRenderTempPath + ".osc").c_str());
        for(std::size_t i = 0; i < outputServers.size(); i++) std::remove((serverMaster(i) + ".osc").c_str());
    }

    // The stems: <temp>_<stem>.wav, cut the same and named after the file.
    // One that failed keeps its whole render and does not take the others.
    const std::string tempBase = ofFilePath::removeExt(timelineRenderTempPath);
    const std::string finalBase = ofFilePath::removeExt(timelineRenderRun.path);
    int stemsDone = 0;
    double stemPeak = 0.0;
    std::string firstStem;
    std::vector<std::string> failedStems;
    for(const auto& rendered : stems){
        const std::string target = rendered.compare(0, tempBase.size(), tempBase) == 0
            ? finalBase + rendered.substr(tempBase.size()) : rendered;
        double thisPeak = 0.0;
        if(target == rendered || !complete(rendered) || !trimFloatWav(rendered, target, start, length, thisPeak, fold)){
            failedStems.push_back(ofFilePath::getFileName(rendered));
            continue;
        }
        std::remove(rendered.c_str());
        if(!timelineRenderRun.keepScore) std::remove((rendered + ".osc").c_str());
        stemPeak = std::max(stemPeak, thisPeak);
        if(firstStem.empty()) firstStem = target;
        stemsDone++;
    }
    if(!masterError.empty()){
        if(stemsDone > 0) masterError += ". " + ofToString(stemsDone) + (stemsDone == 1 ? " stem was" : " stems were") +
                                         " written beside it";
        finishTimelineRender(false, masterError);
        return;
    }
    if(!master && stemsDone == 0){
        finishTimelineRender(false, "scsynth could not render the stems (see the .log files beside " +
                             ofFilePath::getFileName(timelineRenderTempPath) + ")");
        return;
    }
    timelineRenderShowPath = master ? timelineRenderRun.path : firstStem;

    std::string message = "Rendered " + clockText(length) + (loop ? " as a loop (the tail folded onto its start)" : "");
    if(!timelineLive.empty()){
        int missing = 0;
        for(auto manager : outputServers) if(manager != nullptr) missing += manager->getNRTLiveTakesMissing();
        message += ", " + ofToString((int)timelineLive.size()) + (timelineLive.size() == 1 ? " live source" : " live sources") +
                   " recorded first" + (missing > 0 ? " (" + ofToString(missing) + " not found in the render: not heard)" : "");
    }
    if(master) message += " to " + timelineRenderRun.path;
    if(stemsDone > 0){
        message += std::string(master ? " and " : " as ") + ofToString(stemsDone) + (stemsDone == 1 ? " stem" : " stems") +
                   " beside it (" + ofFilePath::getBaseName(timelineRenderRun.path) + "_<stem>.wav)";
    }else if(stemsAsked && stems.empty()){
        message += " -- the stems chosen are not in the patch any more, so only the master was written";
    }
    if(!master) peak = stemPeak;
    if(peak > 0.0){
        char db[64];
        std::snprintf(db, sizeof(db), ", %speak %.1f dBFS", master ? "" : "loudest stem's ", 20.0 * std::log10(peak));
        message += db;
        if(peak > 1.0) message += " (32-bit float keeps it; fixed point would clip)";
    }else{
        message += " -- it is silent";
    }
    if(!failedStems.empty()){
        message += ". Not rendered or not cut (left whole beside it): ";
        for(std::size_t i = 0; i < failedStems.size(); i++) message += (i ? ", " : "") + failedStems[i];
    }
    // In and Out as measured, beside where the starting tempo would put them
    const double secondsPerBeat = 60.0 / std::max(1.0f, timelineRenderRun.bpm);
    ofLogNotice("ofxOceanodeSuperColliderController") << "Render Audio: In at " << timelineRenderInTime
        << " s (" << timelineRenderRun.inBeat * secondsPerBeat << " s at the starting tempo), Out at "
        << timelineRenderOutTime << " s (" << timelineRenderRun.outBeat * secondsPerBeat << " s)";
    // Where the time went: arming, the capture, scsynth.
    {
        const uint64_t now = ofGetElapsedTimeMillis();
        char stages[112];
        std::snprintf(stages, sizeof(stages), ". Took %.1f s: %.1f preparing, %.1f capturing, %.1f in scsynth",
                      (now - timelineRenderArmedAt) / 1000.0,
                      (timelineRenderCaptureAt - timelineRenderArmedAt) / 1000.0,
                      (timelineRenderScsynthAt - timelineRenderCaptureAt) / 1000.0,
                      (now - timelineRenderScsynthAt) / 1000.0);
        message += stages;
    }
    finishTimelineRender(true, message);
}

void ofxOceanodeSuperColliderController::setTimelineRenderStereoMix(bool forRender){
    // The controller's StereoMix is a monitoring choice, and it lives in the
    // output synth every file is rendered through: left alone, a render of
    // the project's channels would be that stereo mix in the first two and
    // silence in the rest. So a render sets it itself -- off for the
    // channels as they are, on over all of them for the stereo downmix --
    // and puts the controller's back afterwards.
    if(forRender == timelineRenderStereoMixApplied) return;
    timelineRenderStereoMixApplied = forRender;
    const bool mix = forRender ? timelineRenderRun.stereoDownmix : stereomix;
    const int size = forRender && timelineRenderRun.stereoDownmix ? timelineRenderRun.channels : stereomixSize;
    for(auto server : outputServers){
        if(server == nullptr) continue;
        server->setStereoMix(mix);
        server->setStereoMixSize(size);
    }
}

void ofxOceanodeSuperColliderController::setTimelineRenderUnthrottled(bool unthrottled){
    if(unthrottled == timelineRenderUnthrottled) return;
    timelineRenderUnthrottled = unthrottled;
    if(unthrottled){
        // The frame-stepped clock advances 1 / target rate per frame, and
        // the target stays what it was: only the wait for it is lifted.
        timelineRenderSavedFrameRate = ofGetTargetFrameRate();
        ofSetFrameRate(0);
        ofSetVerticalSync(false);
    }else{
        if(timelineRenderSavedFrameRate > 0.0f) ofSetFrameRate((int)std::lround(timelineRenderSavedFrameRate));
#ifdef OFXOCEANODE_APP_CONFIG_HAS_VSYNC
        ofSetVerticalSync(ofxOceanodeAppConfig::getVerticalSync());
#else
        ofSetVerticalSync(true);
#endif
    }
}

void ofxOceanodeSuperColliderController::finishTimelineRender(bool ok, const std::string& message){
    for(auto manager : outputServers) if(manager != nullptr) manager->setNRTLiveTakes({}, 0.0);
    // The recordings go with the scores: kept when those are, or to look into a failure.
    releaseLiveCapture(ok && !timelineRenderRun.keepScore);
    nrtSourceLabels = timelineRenderSavedSourceLabels;
    nrtRecordStems = timelineRenderSavedRecordStems;
    nrtServerMasters = timelineRenderSavedServerMasters;
    nrtRemoveDC = timelineRenderSavedRemoveDC;
    nrtDuration = timelineRenderSavedDuration;
#if SC_HAS_TIMELINE_RENDER
    if(ofxOceanodeTimelineRender::host().suspendLoops) ofxOceanodeTimelineRender::host().suspendLoops(false);
#endif
    setTimelineRenderStereoMix(false);
    setTimelineRenderUnthrottled(false);
    timelineRenderState = TimelineRenderState::Idle;
    timelineRenderMessage = message;
    timelineRenderFailed = !ok;
    timelineRenderWindowOpen = true;
    if(ok) ofLogNotice("ofxOceanodeSuperColliderController") << "Render Audio: " << message;
    else ofLogWarning("ofxOceanodeSuperColliderController") << "Render Audio: " << message;
}

void ofxOceanodeSuperColliderController::cancelTimelineRender(){
    if(timelineRenderState == TimelineRenderState::LiveArming || timelineRenderState == TimelineRenderState::LiveRecording ||
       timelineRenderState == TimelineRenderState::LiveClosing){
        ofxOceanodeTime::getInstance()->setIsPlaying(false);
        finishTimelineRender(false, "Cancelled");
        return;
    }
    if(timelineRenderState == TimelineRenderState::Arming){
        disarmNRTRecording();
        finishTimelineRender(false, "Cancelled");
    }else if(timelineRenderState == TimelineRenderState::Capturing){
        endNRTRecording(true);
        finishTimelineRender(false, "Cancelled");
    }
}

void ofxOceanodeSuperColliderController::drawTimelineRenderWindow(){
#if SC_HAS_TIMELINE_RENDER
    if(!timelineRenderWindowOpen) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 30.0f, 0.0f), ImGuiCond_Appearing);
    if(!ImGui::Begin("Render Audio##scTimelineRender", &timelineRenderWindowOpen,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::End();
        return;
    }
    const ImVec4 warn(1.0f, 0.75f, 0.3f, 1.0f);
    auto& s = timelineRender;
    const bool idle = timelineRenderState == TimelineRenderState::Idle;
    const auto& shown = idle ? s : timelineRenderRun;
    if(shown.freeRun) ImGui::TextUnformatted("No timeline: the patch as it runs free");
    else ImGui::Text("Timeline: %s", shown.timelineName.empty() ? "(main)" : shown.timelineName.c_str());

    if(idle){
        const double bpb = std::max(0.25, s.beatsPerBar);
        float inBar = (float)(s.inBeat / bpb + 1.0);
        float outBar = (float)(s.outBeat / bpb + 1.0);
        ImGui::PushItemWidth(em * 8.0f);
        if(s.freeRun){
            // How long, in seconds: the transport starts at the top and runs that long at the project's tempo.
            const double secondsPerBeat = 60.0 / std::max(1.0f, s.bpm);
            float seconds = (float)((s.outBeat - s.inBeat) * secondsPerBeat);
            if(ImGui::InputFloat("Length (s)", &seconds, 10.0f, 60.0f, "%.1f")){
                s.inBeat = 0.0;
                s.outBeat = std::max(1.0f, std::min(seconds, 4.0f * 3600.0f)) / secondsPerBeat;
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("How much of the free-running patch is rendered, from the moment the transport starts\n"
                                  "at its top. Clocks and random generators run as they do live, so each render is a new take.");
            ImGui::SameLine();
            ImGui::TextDisabled("%.1f bars at %.0f BPM", (s.outBeat - s.inBeat) / bpb, s.bpm);
        }else{
        if(ImGui::InputFloat("In (bar)", &inBar, 1.0f, 4.0f, "%.2f"))
            s.inBeat = std::max(0.0, ((double)inBar - 1.0) * bpb);
        ImGui::SameLine();
        if(ImGui::InputFloat("Out (bar)", &outBar, 1.0f, 4.0f, "%.2f"))
            s.outBeat = std::max(0.0, ((double)outBar - 1.0) * bpb);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Filled from the timeline's loop range. The tail runs past Out\n"
                              "for releases and reverbs (see Stop at Out, and Loopable).");
        }
        ImGui::InputFloat("Tail (s)", &s.tailSeconds, 0.5f, 2.0f, "%.1f");
        s.tailSeconds = std::max(0.0f, std::min(120.0f, s.tailSeconds));
        ImGui::SameLine();
        {
            // As wide as the patch plays unless another width is asked for
            const int patchChannels = patchOutputChannels();
            const int maxChannels = maxNRTChannels();
            if(s.channelsFollowProject) s.channels = patchChannels;
            if(ImGui::InputInt("Channels", &s.channels)) s.channelsFollowProject = s.channels == patchChannels;
            s.channels = std::max(1, std::min(s.channels, maxChannels));
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("How many output channels are rendered, from the first. By default\n"
                                  "as many as the patch's Outputs write to (%d); the servers have %d.",
                                  patchChannels, maxChannels);
            // What the patch plays, beside the field: the default to go back to
            ImGui::SameLine();
            ImGui::TextDisabled("Project: %d ch", patchChannels);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("The patch's Outputs write to %d channels (their Chan plus the width\n"
                                  "of what is wired into them); the servers have %d.%s",
                                  patchChannels, maxChannels,
                                  patchChannels == maxChannels ? "\nA node wired into an Output that does not say how wide it is\n"
                                                                 "counts as all of them." : "");
            if(!s.channelsFollowProject){
                ImGui::SameLine();
                if(ImGui::SmallButton("Use")) s.channelsFollowProject = true;
            }
        }
        ImGui::PopItemWidth();
        if(s.channels > 2){
            ImGui::Checkbox("Stereo downmix", &s.stereoDownmix);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("The master and every stem as a stereo file: the %d channels spread from\n"
                                  "left to right, as the controller's StereoMix does over that many.\n"
                                  "Off: the channels as they are. Either way the render does not follow\n"
                                  "the controller's own StereoMix, which is for listening.", s.channels);
        }
        const double secondsPerBeat = 60.0 / std::max(1.0f, s.bpm);
        ImGui::TextDisabled("%s to %s at %.1f BPM (a tempo curve is followed as it plays)",
                            clockText(s.inBeat * secondsPerBeat).c_str(),
                            clockText(s.outBeat * secondsPerBeat).c_str(), s.bpm);

        std::array<char, 1024> pathBuffer{};
        std::strncpy(pathBuffer.data(), s.path.c_str(), pathBuffer.size() - 1);
        ImGui::SetNextItemWidth(em * 22.0f);
        if(ImGui::InputText("##renderPath", pathBuffer.data(), pathBuffer.size())) s.path = pathBuffer.data();
        ImGui::SameLine();
        if(ImGui::Button("Choose...")){
            ofFileDialogResult result = ofSystemSaveDialog(ofFilePath::getFileName(s.path), "Render audio as");
            if(result.bSuccess){
                s.path = result.getPath();
                if(ofToLower(ofFilePath::getFileExt(s.path)) != "wav") s.path += ".wav";
            }
        }
        ImGui::Checkbox("Loopable", &s.loopable);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("A file that loops seamlessly: exactly In to Out long, with the tail\n"
                              "(what rings on past Out) added back onto its start, as it would\n"
                              "ring into the next time round. Stops at Out%s.",
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
                              ", and the capture starts at In\n(no pre-roll), so nothing from before In rings into the loop"
#else
                              ""
#endif
                              );
        ImGui::SameLine();
        ImGui::BeginDisabled(s.loopable);
        bool stopAtOut = s.stopAtOut || s.loopable;
        if(ImGui::Checkbox("Stop at Out", &stopAtOut)) s.stopAtOut = stopAtOut;
        ImGui::EndDisabled();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("On: the transport stops at Out and the tail is only releases and\n"
                              "reverbs ringing out. Off: the project plays on through the tail.%s",
                              s.loopable ? "\nAlways on for a loopable file." : "");
        ImGui::SameLine();
        ImGui::Checkbox("Remove DC", &s.removeDC);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("A 3.5 Hz DC blocker over the render (LeakDC-style)");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
        if(ImGui::InputInt("Cycles", &s.cycles)) s.cycles = std::clamp(s.cycles, 1, 64);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Plays In..Out this many times with the timeline's loop on:\n"
                                                     "chances and mutations roll again each time");
        ImGui::SameLine();
        ImGui::Checkbox("Keep Score", &s.keepScore);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Leave the SuperCollider score (<name>_fullrender.wav.osc) and its\n"
                                                     "log beside the file, to find out why something did not render");

#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
        ImGui::BeginDisabled(s.loopable);
        bool fromStart = s.fromStart && !s.loopable;
        if(ImGui::Checkbox("From the start of the project", &fromStart)) s.fromStart = fromStart;
        ImGui::EndDisabled();
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("On: the project plays from bar 1, so everything reaches In as it would\n"
                              "playing; a late In takes as long to get to. Off: it plays from a pre-roll\n"
                              "before In, much quicker, but what was set or started before the pre-roll\n"
                              "(a held note, a free LFO's phase, a long reverb) is not in the render.");
        if(s.loopable){
            ImGui::SameLine();
            ImGui::TextDisabled("(Loopable: from In)");
        }else if(!s.fromStart){
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 7.0f);
            ImGui::InputFloat("Pre-roll (bars)", &s.prerollBars, 1.0f, 4.0f, "%.1f");
            s.prerollBars = std::max(0.0f, std::min(999.0f, s.prerollBars));
        }
#endif
        // Stems: one Source per server that has any (every connected input
        // of a mixer or an Output), the lists as in SC NRT Recorder.
        {
            const uint64_t nowMs = ofGetElapsedTimeMillis();
            if(timelineRenderSourceNames.size() != outputServers.size() || nowMs - timelineRenderSourcesAt > 250){
                timelineRenderSourcesAt = nowMs;
                timelineRenderSourceNames.resize(outputServers.size());
                for(std::size_t i = 0; i < outputServers.size(); i++)
                    timelineRenderSourceNames[i] = getNRTSourceNames((int)i);
                timelineLiveNames.clear();
                for(auto manager : outputServers){
                    if(manager == nullptr) continue;
                    for(scNode* node : manager->getGraphNodes())
                        if(node != nullptr && node->getLiveSourceChannels() > 0) timelineLiveNames.push_back(timelineLiveNodeName(node));
                }
            }
            s.stemSources.resize(outputServers.size());
        }
        bool anyStems = false, missingStems = false;
        for(std::size_t i = 0; i < outputServers.size(); i++){
            const auto& names = timelineRenderSourceNames[i];
            std::string& chosen = s.stemSources[i];
            if(chosen.empty()) chosen = "None";
            const bool known = std::find(names.begin(), names.end(), chosen) != names.end();
            if(names.size() <= 1 && chosen == "None") continue;   // nothing to pick on this server
            const std::string label = outputServers.size() > 1 ? "Stems (server " + ofToString((int)i) + ")" : std::string("Stems");
            ImGui::SetNextItemWidth(em * 16.0f);
            if(ImGui::BeginCombo(label.c_str(), known ? chosen.c_str() : (chosen + " (missing)").c_str())){
                for(const auto& name : names){
                    if(ImGui::Selectable(name.c_str(), name == chosen)) chosen = name;
                }
                ImGui::EndCombo();
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Also render the inputs of a mixer or an Output each to a file of its own,\n"
                                  "cut to In..Out like the master and written beside it as <name>_<stem>.wav.\n"
                                  "Stems are taken before the mixer's faders, so they do not add up to the master.");
            if(chosen != "None"){
                anyStems = true;
                if(!known) missingStems = true;
            }
        }
        if(anyStems){
            ImGui::SameLine();
            ImGui::Checkbox("With Master", &s.withMaster);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: only the stems are written");
            if(missingStems)
                ImGui::TextColored(warn, "A chosen stem source is not in the patch any more: pick another.");
        }
        if(!timelineLiveNames.empty()){
            std::string names;
            for(const auto& name : timelineLiveNames) names += (names.empty() ? "" : ", ") + name;
            ImGui::Checkbox("Record live sources first", &s.recordLive);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("%s only exist%s live (a radio stream): the offline render cannot\n"
                                  "play %s. On: the span is first played in real time (you hear it) with its\n"
                                  "automation, %s recorded, then the offline render plays the recording in\n"
                                  "%s place. Off: %s silent in the render.",
                                  names.c_str(), timelineLiveNames.size() == 1 ? "s" : "",
                                  timelineLiveNames.size() == 1 ? "it" : "them",
                                  timelineLiveNames.size() == 1 ? "its bus" : "their buses",
                                  timelineLiveNames.size() == 1 ? "its" : "their",
                                  timelineLiveNames.size() == 1 ? "it is" : "they are");
            if(s.recordLive){
                const double secondsPerBeat = 60.0 / std::max(1.0f, s.bpm);
                double start = 0.0;
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
                if(!s.fromStart || s.loopable) start = s.loopable ? s.inBeat
                    : std::max(0.0, s.inBeat - std::max(0.0f, s.prerollBars) * std::max(0.25, s.beatsPerBar));
#endif
                const double beats = s.inBeat + (s.outBeat - s.inBeat) * std::max(1, s.cycles) - start;
                ImGui::SameLine();
                ImGui::TextDisabled("(%s, about %s in real time)", names.c_str(),
                                    clockText(beats * secondsPerBeat + s.tailSeconds).c_str());
            }
        }
        ImGui::Checkbox("Capture as fast as possible", &s.fastCapture);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("On: frames are not held to the display or the frame rate while capturing\n"
                              "(each still steps the clock by one frame), so the capture runs as fast as\n"
                              "the app can update and draw. Off: at the app's frame rate, as it plays.\n"
                              "Turn it off if a node that times things by the wall clock renders differently.");
        const bool writesMaster = !anyStems || s.withMaster;
        if(writesMaster && !s.path.empty() && ofFile::doesFileExist(s.path, false))
            ImGui::TextColored(warn, "The file exists and will be replaced.");
        if(anyStems)
            ImGui::TextColored(warn, "Stem files of the same names beside it are replaced.");
        ImGui::TextDisabled("Offline, frame by frame, then rendered by scsynth. Every track is\n"
                            "rendered, heard or not. 32-bit float WAV, the master after the\n"
                            "master volume%s", anyStems ? ", the stems before their mixer's faders." : ".");
        bool blocked = missingStems;
        if(!s.onGlobalClock){
            ImGui::TextColored(warn, "This timeline runs on a clock of its own (Free, or placed on\n"
                                     "another timeline). Render from a timeline on the global transport.");
            blocked = true;
        }
        if(mute){
            ImGui::TextColored(warn, "Master Mute is on: the render would be silent.");
            blocked = true;
        }else if(volume < 0.999f){
            ImGui::TextColored(warn, "Master volume is at %d%%: the render follows it.", (int)std::lround(volume * 100.0f));
        }
        if(s.outBeat <= s.inBeat + 1e-6){
            ImGui::TextColored(warn, "Out must come after In.");
            blocked = true;
        }
        const bool busy = isNRTBusy();
        if(busy) ImGui::TextColored(warn, "Another offline capture, render or bake is running.");
        ImGui::BeginDisabled(blocked || busy || s.path.empty());
        if(ImGui::Button("Render")) startTimelineRender();
        ImGui::EndDisabled();
    }else{
        const double total = std::max(1e-6, timelineRenderRun.outBeat - timelineRenderStartBeat);
        float fraction = 0.0f;
        std::string stage;
        if(timelineRenderState == TimelineRenderState::LiveArming){
            stage = "Preparing to record the live sources...";
        }else if(timelineRenderState == TimelineRenderState::LiveRecording){
            const double beat = ofxOceanodeTimelineRender::host().globalBeat
                ? ofxOceanodeTimelineRender::host().globalBeat() : 0.0;
            const double bpb = std::max(0.25, timelineRenderRun.beatsPerBar);
            fraction = (float)std::min(1.0, std::max(0.0, (beat - timelineRenderStartBeat) / total));
            char text[128];
            if(timelineLiveOutMs < 0)
                std::snprintf(text, sizeof(text), "Recording the live sources in real time: bar %.1f of %.1f",
                              beat / bpb + 1.0, timelineRenderRun.outBeat / bpb + 1.0);
            else std::snprintf(text, sizeof(text), "Recording the live sources: the tail");
            stage = text;
        }else if(timelineRenderState == TimelineRenderState::LiveClosing){
            stage = "Closing the live recordings...";
        }else if(timelineRenderState == TimelineRenderState::Arming){
            stage = "Preparing the patch...";
        }else if(timelineRenderState == TimelineRenderState::Capturing){
            const double beat = ofxOceanodeTimelineRender::host().globalBeat
                ? ofxOceanodeTimelineRender::host().globalBeat() : 0.0;
            const double bpb = std::max(0.25, timelineRenderRun.beatsPerBar);
            fraction = (float)std::min(1.0, std::max(0.0, (beat - timelineRenderStartBeat) / total));
            char text[96];
            if(timelineRenderOutTime < 0.0)
                std::snprintf(text, sizeof(text), "Capturing: bar %.1f of %.1f%s", beat / bpb + 1.0,
                              timelineRenderRun.outBeat / bpb + 1.0, timelineRenderInTime < 0.0 ? " (before In)" : "");
            else std::snprintf(text, sizeof(text), "Capturing the tail");
            stage = text;
        }else{
            stage = "Rendering with scsynth...";
            fraction = std::max(0.0f, getNRTRenderProgress());
        }
        ImGui::TextUnformatted(stage.c_str());
        ImGui::ProgressBar(fraction, ImVec2(em * 26.0f, 0.0f));
        if(timelineRenderState != TimelineRenderState::Rendering && ImGui::Button("Cancel")) cancelTimelineRender();
    }

    if(!timelineRenderMessage.empty()){
        ImGui::Separator();
        if(timelineRenderFailed) ImGui::TextColored(warn, "%s", timelineRenderMessage.c_str());
        else ImGui::TextWrapped("%s", timelineRenderMessage.c_str());
#ifdef TARGET_OSX
        if(!timelineRenderFailed && idle && !timelineRenderShowPath.empty() &&
           ofFile::doesFileExist(timelineRenderShowPath, false) && ImGui::Button("Show in Finder")){
            std::string quoted = "'";
            for(char c : timelineRenderShowPath){
                if(c == '\'') quoted += "'\\''";
                else quoted += c;
            }
            quoted += "'";
            ofSystem("open -R " + quoted);
        }
#endif
    }
    ImGui::End();
#endif
}
