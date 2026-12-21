//
//  ofxOceanodeSuperColliderControllerNRT.inl
//  ofxOceanodeSuperCollider
//
//  ofxOceanodeSuperColliderController: Bake and NRT capture (arm, record, render jobs, progress).
//  Part of ofxOceanodeSuperColliderController.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void ofxOceanodeSuperColliderController::joinFinishedNRTThread(){
    if(nrtRenderThread.joinable() && !nrtRendering.load()){
        nrtRenderThread.join();
        nrtStatus = nrtRenderResult == 0 ? "NRT render complete" : "NRT render failed";
        if(bakeState == BakeState::Rendering){
            // scsynth can crash on its way out (VSTPlugin loaded twice) with
            // the file already complete: judge the files, not the exit code.
            const long long expected = nrtRenderExpectedBytes.load();
            bool complete = !bakeFiles.empty();
            for(const auto& file : bakeFiles){
                std::ifstream in(file, std::ios::binary | std::ios::ate);
                if(!in || (long long)in.tellg() < expected - 64 * 1024) complete = false;
            }
            if(complete) finishNRTBake(true, "Rendered");
            else finishNRTBake(false, "scsynth could not render the bake (see the .log beside it)");
        }
        if(timelineRenderState == TimelineRenderState::Rendering) completeTimelineRender();
    }
}

bool ofxOceanodeSuperColliderController::requestNRTBake(const NRTBakeRequest& request){
    if(request.node == nullptr || request.outputPath.empty()) return false;
    if(isNRTBusy()){
        nrtStatus = "Another offline capture or render is running";
        return false;
    }
    joinFinishedNRTThread();
    // The recorder's choices would add stems, masters and DC removal to the
    // bake's render: set aside, put back by finishNRTBake().
    bakeSavedSourceLabels = nrtSourceLabels;
    bakeSavedRecordStems = nrtRecordStems;
    bakeSavedServerMasters = nrtServerMasters;
    bakeSavedRemoveDC = nrtRemoveDC;
    bakeSavedDuration = nrtDuration;
    nrtSourceLabels.clear();
    nrtRecordStems = false;
    nrtServerMasters = false;
    nrtRemoveDC = false;

    bake = request;
    bake.channels = std::max(1, std::min(64, request.channels));
    bakeManager = nullptr;
    bakeBus = -1;
    bakeState = BakeState::Arming;
    ofDirectory::createDirectory(ofFilePath::getEnclosingDirectory(bake.outputPath), false, true);
    if(!armNRTRecording(0, bake.channels, bake.outputPath)){
        // finishNRTBake() would call `done` from inside the caller's request
        bake.done = nullptr;
        finishNRTBake(false, nrtStatus);
        return false;
    }
    return true;
}

void ofxOceanodeSuperColliderController::updateNRTBake(){
    if(bakeState == BakeState::Capturing && bake.node == nullptr && nrtCaptureActive){
        completeNRTCapture(true);   // finishes the bake
        return;
    }
    if(bakeState != BakeState::Arming) return;
    if(isNRTSettling()) return;
    if(bake.node == nullptr){
        disarmNRTRecording();
        finishNRTBake(false, "cancelled");
        return;
    }
    if(!isNRTArmed()){
        // Disarmed under us: the patch changed while it settled
        finishNRTBake(false, "The patch changed while the bake was arming");
        return;
    }
    nrtDuration = (float)std::max(0.1, bake.seconds);
    bakeState = BakeState::Capturing;
    if(!beginNRTRecording(0, bake.channels, bake.outputPath, false)){
        disarmNRTRecording();
        finishNRTBake(false, nrtStatus.empty() ? "Could not start the capture" : nrtStatus);
    }
}

void ofxOceanodeSuperColliderController::resolveBakeBus(){
    bakeManager = nullptr;
    bakeBus = -1;
    if(bake.node == nullptr) return;
    for(int index : nrtServers){
        serverManager* manager = outputServers[index];
        if(manager == nullptr || manager->getServer() == nullptr || !manager->hasNode(bake.node)) continue;
        const int bus = bake.node->getOutputBusIndex(manager->getServer(), bake.outputIndex);
        if(bus < 0) continue;
        bakeManager = manager;
        bakeBus = bus;
        return;
    }
}

void ofxOceanodeSuperColliderController::cancelNRTBake(const scNode* node){
    if(bakeState == BakeState::Idle || node == nullptr || bake.node != node) return;
    // Often called from a node's destructor, where rebuilding the graph is
    // not safe: only forget the node here; updateNRTBake() stops the capture
    // on the next frame, and a render under way just finishes unheard.
    bake.node = nullptr;
    bake.done = nullptr;
}

std::string ofxOceanodeSuperColliderController::getNRTBakeStage() const{
    switch(bakeState){
        case BakeState::Arming: return "Arming";
        case BakeState::Capturing: return "Capturing";
        case BakeState::Rendering: return "Rendering";
        case BakeState::Idle: break;
    }
    return {};
}

void ofxOceanodeSuperColliderController::finishNRTBake(bool ok, const std::string& message){
    nrtSourceLabels = bakeSavedSourceLabels;
    nrtRecordStems = bakeSavedRecordStems;
    nrtServerMasters = bakeSavedServerMasters;
    nrtRemoveDC = bakeSavedRemoveDC;
    nrtDuration = bakeSavedDuration;
    auto done = std::move(bake.done);
    if(!ok){
        for(const auto& file : bakeFiles){
            std::remove(file.c_str());
            std::remove((file + ".osc").c_str());
        }
    }
    const std::vector<std::string> files = ok ? bakeFiles : std::vector<std::string>();
    const int filesChannels = bakeFilesChannels;
    bake = NRTBakeRequest();
    bakeManager = nullptr;
    bakeBus = -1;
    bakeFiles.clear();
    bakeFilesChannels = 0;
    bakeState = BakeState::Idle;
    if(done) done(ok, message, files, filesChannels);
}

void ofxOceanodeSuperColliderController::startNRTRender(){
    // Every server with a connected Output is captured; the index is unused.
    beginNRTRecording(0, nrtOutputChannels, nrtOutputPath, false);
}

std::vector<std::string> ofxOceanodeSuperColliderController::getNRTSourceNames(int serverIndex) const{
    std::vector<std::string> names;
    for(const auto& source : getNRTSources(serverIndex)) names.push_back(source.label);
    return names;
}

std::vector<int> ofxOceanodeSuperColliderController::findNRTServers() const{
    // A server with nothing patched into an Output sends nothing to the
    // device, so it has nothing to add to the render. One that does is
    // included even if it is not booted, so that arming fails and says so
    // rather than quietly rendering without it.
    std::vector<int> found;
    for(int i = 0; i < (int)outputServers.size(); i++){
        if(outputServers[i] != nullptr && outputServers[i]->hasConnectedOutput()) found.push_back(i);
    }
    return found;
}

bool ofxOceanodeSuperColliderController::armNRTRecording(int serverIndex, int outputChannels, const std::string& outputPath){
    if(nrtCaptureActive || nrtRendering.load() || outputServers.empty()) return false;
    if(nrtArmState != NRTArmState::Disarmed) return isNRTArmed();
    joinFinishedNRTThread();
    // Every server that plays is captured, whichever one the caller names.
    (void)serverIndex;

    const std::vector<int> found = findNRTServers();
    if(found.empty()){
        nrtStatus = "Nothing is connected to an Output";
        return false;
    }
    // The master is the servers' files added sample by sample, which only
    // lines up when they all run at one rate.
    const int rate = outputServers[found.front()]->getSampleRate();
    for(int index : found){
        if(outputServers[index]->getSampleRate() == rate) continue;
        nrtStatus = "Servers run at different sample rates; cannot mix them";
        return false;
    }

    // Any rebuild we cause ourselves is expected; a rebuild from anywhere else
    // means the patch changed and whatever we armed is stale.
    nrtGraphListeners.unsubscribeAll();
    nrtServers.clear();
    nrtSelfRebuild = true;
    int failed = -1;
    for(int index : found){
        if(!outputServers[index]->beginNRTCapture()){
            failed = index;
            break;
        }
        nrtServers.push_back(index);
    }
    if(failed >= 0){
        // A render missing one server is exactly the incomplete take this is
        // here to prevent, so put back the ones already started and stop.
        for(int index : nrtServers) outputServers[index]->endNRTCapture(-1.0);
        nrtServers.clear();
    }
    nrtSelfRebuild = false;
    if(failed >= 0){
        nrtStatus = found.size() > 1
            ? "Server " + ofToString(failed) + " must be booted and initialized before arming"
            : "Server must be booted and initialized before arming";
        return false;
    }

    // Every server renders the same channels, so the narrowest one sets them.
    int maxChannels = std::numeric_limits<int>::max();
    for(int index : nrtServers){
        maxChannels = std::min(maxChannels, std::max(1, outputServers[index]->preferences.numOutputBusChannels));
    }
    nrtCaptureOutputChannels = std::max(1, std::min(outputChannels, maxChannels));
    nrtCaptureOutputPath = outputPath.empty() ? nrtOutputPath : outputPath;

    // A repatch on any server makes the arm stale -- including one on a server
    // that was silent when arming and plays now, which the render would miss.
    for(auto manager : outputServers){
        if(manager == nullptr) continue;
        nrtGraphListeners.push(manager->graphComputed.newListener([this, manager](){
            if(nrtSelfRebuild) return;
            if(nrtArmState == NRTArmState::Disarmed || nrtCaptureActive) return;
            // While settling, a captured server's graph is still being built
            // into the score: the capture's own rebuild does not always finish
            // inside beginNRTCapture (SynthDefs loading put it off a frame; a
            // graph with a mixer is announced when the server answers /synced,
            // and may be announced again as its routing completes). That was
            // taken for a patch change, and no patch with a mixer could arm.
            // Whatever else changes the graph meanwhile is captured with it.
            // Once armed the score is closed, and any rebuild makes it stale;
            // so does one on a server that is not being captured.
            const bool captured = std::any_of(nrtServers.begin(), nrtServers.end(),
                [&](int index){ return outputServers[index] == manager; });
            if(nrtArmState == NRTArmState::Settling && captured) return;
            ofLogWarning("ofxOceanodeSuperColliderController")
                << "NRT: the patch changed after arming; disarming";
            disarmNRTRecording();
        }));
    }

    for(int index : nrtServers){
        ofxSCServer* server = outputServers[index]->getServer();
        // Ask the server to report when the setup has actually finished.
        // Loading the SynthDef tree alone takes seconds, and the parameter
        // state that follows it is the part that has to land at score time
        // zero.
        server->requestNRTSync();
        // Arming can take many seconds. Whatever the patch plays while it
        // waits belongs to before the recording, not to score time zero.
        server->setNRTEventsSuppressed(true);
    }

    nrtSettleDeadline = ofGetElapsedTimeMillis() + 60000;
    nrtArmState = NRTArmState::Settling;
    nrtStatus = "Arming: loading SynthDefs";
    return true;
}

void ofxOceanodeSuperColliderController::updateNRTArming(){
    if(nrtArmState != NRTArmState::Settling || nrtCaptureActive) return;
    if(nrtServers.empty()) return;

    const bool timedOut = ofGetElapsedTimeMillis() > nrtSettleDeadline;
    bool syncPending = false;
    for(int index : nrtServers){
        ofxSCServer* server = outputServers[index]->getServer();
        if(server != nullptr && server->isNRTSyncPending()) syncPending = true;
    }

    // The only thing that has to finish before arming is the servers' own
    // work. /sync is answered once every asynchronous command issued before it
    // has completed, which here means the SynthDef tree has finished loading
    // and the synths exist. With several servers, all of them.
    //
    // Waiting for the capture to also fall quiet does not work: a patch
    // resends some parameters every frame whether or not they changed, so the
    // score never stops growing and arming would never finish. It is not
    // needed either -- the complete parameter state is written explicitly at
    // score time zero when recording starts.
    if(syncPending && !timedOut){
        nrtStatus = "Arming: loading SynthDefs";
        return;
    }
    // The graph itself may still be on its way to the score (a rebuild put
    // off a frame, or waiting for /synced: see the graphComputed listener in
    // armNRTRecording): armed before it, the capture is suspended and the
    // render has no synths.
    bool rebuildPending = false;
    for(int index : nrtServers){
        if(outputServers[index] != nullptr && outputServers[index]->isGraphRebuildPending()) rebuildPending = true;
    }
    if(rebuildPending && !timedOut){
        nrtStatus = "Arming: building the graph";
        return;
    }
    if(syncPending){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "NRT: a server never answered /sync; arming anyway";
    }

    // From here until recording starts, every frame would otherwise stack more
    // messages onto score time zero.
    std::size_t events = 0;
    for(int index : nrtServers){
        serverManager* manager = outputServers[index];
        if(manager->getServer() != nullptr) manager->getServer()->setNRTCaptureSuspended(true);
        events += manager->getNRTEventCount();
    }
    nrtArmState = NRTArmState::Armed;
    nrtStatus = "Armed: " + ofToString((int)events) + " events at time zero";
    if(nrtServers.size() > 1) nrtStatus += " on " + ofToString((int)nrtServers.size()) + " servers";
    ofLogNotice("ofxOceanodeSuperColliderController") << "NRT: " << nrtStatus;
}

void ofxOceanodeSuperColliderController::disarmNRTRecording(){
    if(nrtArmState == NRTArmState::Disarmed) return;
    nrtGraphListeners.unsubscribeAll();
    for(int index : nrtServers){
        serverManager* manager = outputServers[index];
        if(manager == nullptr) continue;
        if(manager->getServer() != nullptr){
            manager->getServer()->setNRTEventsSuppressed(false);
            manager->getServer()->setNRTCaptureSuspended(false);
            manager->getServer()->setNRTTimeProviderEnabled(false);
        }
        // Puts the graph back on the realtime server.
        nrtSelfRebuild = true;
        manager->endNRTCapture(-1.0);
        nrtSelfRebuild = false;
    }
    nrtServers.clear();
    nrtArmState = NRTArmState::Disarmed;
    nrtStatus = "Disarmed";
}

bool ofxOceanodeSuperColliderController::beginNRTRecording(int serverIndex, int outputChannels, const std::string& outputPath, bool manualStop){
    if(nrtCaptureActive || nrtRendering.load() || outputServers.empty()) return false;

    if(nrtArmState != NRTArmState::Armed){
        // Recording without arming still works, but the graph is settling while
        // the clock already runs, so the opening of the render arrives late.
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "NRT: recording was started before arming finished; the first"
            << " moments of the render may be missing their initial state";
        if(nrtArmState == NRTArmState::Disarmed &&
           !armNRTRecording(serverIndex, outputChannels, outputPath)) return false;
    }

    if(nrtServers.empty()){
        nrtStatus = "Selected server is not available";
        return false;
    }
    for(int index : nrtServers){
        if(outputServers[index] == nullptr || outputServers[index]->getServer() == nullptr){
            nrtStatus = "Selected server is not available";
            return false;
        }
    }
    nrtManualStop = manualStop;

    // Everything captured from here belongs on the transport's clock; what came
    // before it is the graph's opening state and is already at time zero.
    // Every server opens before any resend: a node playing on two servers
    // sends its parameters to both, and a server still muted would drop them.
    for(int index : nrtServers){
        outputServers[index]->getServer()->setNRTEventsSuppressed(false);
        outputServers[index]->getServer()->setNRTCaptureSuspended(false);
    }

    // The patch's complete state is written at score time zero, but not yet.
    // Parameters are only sent when they change, so one that nobody has
    // touched since the preset loaded has never been sent at all -- the render
    // would run on the SynthDef's default until its first change (a trigger
    // left at its default fires a note that was never played).
    //
    // Writing it here, though, writes what the patch held while it was still
    // playing live, before the transport is sent back to the start: a gate
    // that happened to be high at that instant lands at time zero and drops
    // on the first captured frame -- a note at the top of the render that
    // never happens in the take. So the state is written once the patch has
    // evaluated its first frame from the start (see update()), stamped at
    // time zero so it supersedes anything captured there before it.
    //
    // That in turn takes the edge away from what opens on beat 0: the first
    // frame sets a gate high, the burst writes it high at time zero too, so
    // the synth is built with it open and the frame's own note-on is no
    // change. A capture whose transport was stopped while arming (no gate
    // held live: the timeline shuts its gates when stopped) sets
    // nrtStateBeforeFirstFrame and gets the state written below instead.
    nrtStateResendPending = true;
    nrtStateResendAfterFrame = ofGetFrameNum();

    for(int index : nrtServers){
        ofxSCServer* server = outputServers[index]->getServer();
        // The transport's time zero lands nrtClockLead into the score.
        const double lead = std::max(0.0, nrtClockLead);
        server->setNRTTimeProvider([lead](){
            double time = ofxOceanodeTime::getInstance()->getGlobalTimeState().time + lead;
#ifdef OFXOCEANODE_HAS_SCHEDULING_BACKDATE
            // A timeline value set on this frame that changed inside it (a
            // swung or off-grid note): stamped where it changed, not on the
            // frame (up to a frame late). Only with a lead: back-dated to
            // score time 0, a beat-0 note would reach its synth inside the
            // first block and be lost (the floor below keeps it at the lead).
            if(lead > 0.0) time -= ofxOceanodeScheduling::frameBackdateSeconds();
#endif
            return time;
        });
        // Nothing the transport sends lands before its zero: a start anchor
        // back-dated past it (seen in a real render: 2 ms before) would reach
        // the synths inside their first block again.
        server->setNRTTimeFloor(lead);
        server->setNRTTimeProviderEnabled(true);
    }

    const std::string absoluteOutputPath = ofToDataPath(nrtCaptureOutputPath, true);
    ofDirectory::createDirectory(ofFilePath::getEnclosingDirectory(absoluteOutputPath), true, false);
    ofxOceanodeTime::getInstance()->setFrameMode(true);
    ofxOceanodeTime::getInstance()->resetTransportToStart();
    // Before any frame, and before the transport plays: the first frame's
    // changes (beat 0's note-ons) then land a frame later as changes from
    // this state.
    if(nrtStateBeforeFirstFrame) writeNRTStateAtZero();
    ofxOceanodeTime::getInstance()->setIsPlaying(true);
    nrtCaptureActive = true;
    nrtArmState = NRTArmState::Disarmed;
    nrtGraphListeners.unsubscribeAll();
    nrtStatus = "Capturing frame-stepped OSC score";
    return true;
}

bool ofxOceanodeSuperColliderController::endNRTRecording(bool cancelled){
    if(!nrtCaptureActive || !nrtManualStop) return false;

    // An externally controlled recording uses the actual frame-stepped
    // transport time, so the WAV duration matches the texture sequence.
    const double duration = std::max(0.01, ofxOceanodeTime::getInstance()->getGlobalTimeState().time +
                                           std::max(0.0, nrtClockLead));
    completeNRTCapture(cancelled, duration);
    return true;
}

double ofxOceanodeSuperColliderController::nrtStartLeadSeconds() const{
    // scsynth constructs a synth's UGens on its first computed block, so a
    // control set before that block is no change to Changed / HPZ1 / any
    // trigger input: the transport-sync anchor of beat 0, written at the same
    // score time as the graph, never fired the step (2026-12-16). Measured in
    // an NRT render: an anchor one block in (its timetag rounds into block 0)
    // is still lost, two blocks in plays. Kept that short on purpose: the
    // state written at time zero (writeNRTStateAtZero) opens what is high on
    // beat 0 this much before the cut.
    double block = 0.0;
    for(int index : nrtServers){
        if(index >= 0 && index < (int)outputServers.size() && outputServers[index] != nullptr)
            block = std::max(block, outputServers[index]->nrtBlockSeconds());
    }
    return block > 0.0 ? 2.0 * block : 0.01;
}

void ofxOceanodeSuperColliderController::writeNRTStateAtZero(){
    nrtStateResendPending = false;
    for(int index : nrtServers){
        serverManager* manager = outputServers[index];
        if(manager == nullptr) continue;
        ofxSCServer* server = manager->getServer();
        if(server == nullptr) continue;
        // The score is stable-sorted by time, so this burst lands after
        // everything already captured at zero and wins over it, and before
        // the first frame's own changes (stamped one frame later), which it
        // already agrees with.
        server->setNRTTimeProviderEnabled(false);
        server->setNRTTime(0.0);
        manager->resendAllParametersForNRT();
        server->setNRTTimeProviderEnabled(true);
    }
}

void ofxOceanodeSuperColliderController::completeNRTCapture(bool cancelled, double durationOverride){
    if(!nrtCaptureActive) return;
    // Stopped before the first frame ran: still give the score its state.
    if(nrtStateResendPending && !cancelled) writeNRTStateAtZero();
    nrtStateResendPending = false;
    const double duration = durationOverride > 0.0 ? durationOverride : std::max(0.01f, nrtDuration);
    const int outputChannels = std::max(1, nrtCaptureOutputChannels);
    const std::string outputPath = ofToDataPath(nrtCaptureOutputPath.empty() ? nrtOutputPath : nrtCaptureOutputPath, true);

    // The bake's bus belongs to the capture's graph: read it before the graph
    // is rebuilt on the realtime server.
    if(bakeState == BakeState::Capturing) resolveBakeBus();

    const std::vector<int> captured = nrtServers;
    nrtServers.clear();
    for(int index : captured){
        serverManager* manager = outputServers[index];
        if(manager == nullptr || manager->getServer() == nullptr) continue;
        manager->getServer()->setNRTTimeProviderEnabled(false);
        manager->endNRTCapture(cancelled ? -1.0 : duration);
    }
    ofxOceanodeTime::getInstance()->setIsPlaying(false);
    ofxOceanodeTime::getInstance()->setFrameMode(false);
    nrtCaptureActive = false;
    nrtManualStop = false;
    nrtClockLead = 0.0;   // one capture's: the next one sets its own
    nrtStateBeforeFirstFrame = false;
    nrtCaptureOutputPath.clear();

    if(cancelled){
        nrtStatus = "NRT capture cancelled";
        if(bakeState != BakeState::Idle) finishNRTBake(false, "The bake was cancelled");
        return;
    }
    if(captured.empty()){
        nrtStatus = "Could not write NRT score";
        if(bakeState != BakeState::Idle) finishNRTBake(false, nrtStatus);
        return;
    }

    nrtLastStemOutputs.clear();
    nrtLastMasterWritten = false;

    if(bakeState == BakeState::Capturing){
        // One file: the node's bus, tapped raw (serverManager::writeNRTBakeScore)
        if(bakeManager == nullptr || bakeBus < 0){
            finishNRTBake(false, "The node was not playing during the render: connect it to an Output first");
            return;
        }
        // A render file has as many channels as the server has outputs:
        // a wider node is rendered in groups of that many, side by side.
        const int total = std::max(1, bake.channels);
        const int width = std::max(1, std::min(total, bakeManager->preferences.numOutputBusChannels));
        std::vector<NRTRenderJob> parts;
        bakeFiles.clear();
        for(int first = 0, part = 0; first < total; first += width, part++){
            const int channels = std::min(width, total - first);
            const std::string file = total <= width ? outputPath
                : ofFilePath::removeExt(outputPath) + "_part" + ofToString(part) + ".wav";
            const std::string scorePath = file + ".osc";
            if(!bakeManager->writeNRTBakeScore(scorePath, duration, bakeBus + first, channels, bake.tapSynthdefFolder)){
                finishNRTBake(false, "Could not write the bake's render score");
                return;
            }
            parts.push_back({bakeManager, scorePath, file, "bake " + ofToString(part)});
            bakeFiles.push_back(file);
        }
        bakeFilesChannels = width;
        nrtRemoveDC = false;
        bakeState = BakeState::Rendering;
        launchNRTRenderJobs(parts, width, duration,
                            bakeManager->preferences.hardwareSampleRate, {}, {}, false);
        return;
    }

    // One job per file. A stem only differs from its server's master by which
    // bus the file-writing synth reads, so no second capture is needed.
    using renderJob = NRTRenderJob;
    std::vector<renderJob> jobs;

    // With several servers, every file a server produces on its own carries
    // the server's number, since two servers can easily both have a mixer or
    // a track of the same name. A single server keeps the plain names.
    const bool multiServer = captured.size() > 1;
    const std::string base = ofFilePath::removeExt(outputPath);
    const std::string ext = "." + ofFilePath::getFileExt(outputPath);
    auto serverFile = [&](int index, const std::string& name){
        return base + (multiServer ? "_S" + ofToString(index) : std::string()) + "_" + name + ext;
    };

    // Stems first, server by server, each resolved against its own list.
    std::vector<renderJob> stemJobs;
    for(int index : captured){
        serverManager* manager = outputServers[index];
        if(manager == nullptr) continue;
        const auto stems = manager->getNRTStems();

        // Resolve the choice by label. This list is built from the graph as it
        // stands after arming rebuilt it, which is not necessarily in the same
        // order as the list the dropdown was filled from, so a position is not
        // a stable way to name a stem.
        const std::string label = index < (int)nrtSourceLabels.size() ? nrtSourceLabels[(std::size_t)index] : "";
        const auto sources = buildNRTSources(manager);
        const NRTSource* selected = nullptr;
        if(!label.empty() && !sources.empty() && label != sources.front().label){
            for(const auto& source : sources){
                if(source.label != label) continue;
                selected = &source;
                break;
            }
            if(selected == nullptr){
                ofLogWarning("ofxOceanodeSuperColliderController")
                    << "NRT: the selected source \"" << label << "\" on server " << index
                    << " is not in the graph any more; no stems from that server";
            }
        }
        if(selected == nullptr) continue;

        auto addStem = [&](const serverManager::NRTStem& stem){
            const std::string path = serverFile(index, stem.name);
            const std::string stemScore = path + ".osc";
            if(!manager->writeNRTStemScore(stemScore, duration, stem.bus)){
                ofLogWarning("ofxOceanodeSuperColliderController")
                    << "NRT: could not write the score for stem " << stem.name;
                return;
            }
            stemJobs.push_back({manager, stemScore, path, stem.name});
        };
        switch(selected->kind){
            case NRTSource::Kind::AllStems:
                for(const auto& stem : stems) addStem(stem);
                break;
            case NRTSource::Kind::Mixer:
                for(const auto& stem : stems){
                    if(stem.mixerName == selected->mixerName) addStem(stem);
                }
                break;
            case NRTSource::Kind::Stem:
                if(selected->stemIndex >= 0 && selected->stemIndex < (int)stems.size()){
                    addStem(stems[(std::size_t)selected->stemIndex]);
                }
                break;
            case NRTSource::Kind::None:
                break;
        }
    }

    // The master uses the requested path exactly. Besides making the Filename
    // parameter truthful, this lets downstream recorder nodes consume it
    // directly. It is written when asked for, and whenever there are no stems
    // at all, so a render never produces nothing.
    const bool withMaster = nrtRecordStems || stemJobs.empty();
    const bool keepServerMasters = multiServer && nrtServerMasters;
    const std::string masterPath = outputPath;
    // Per-server masters that are added up into masterPath once rendered.
    std::vector<std::string> serverMasters;

    if(!multiServer){
        if(withMaster){
            serverManager* manager = outputServers[captured.front()];
            const std::string scorePath = outputPath + ".osc";
            if(manager == nullptr || !manager->writeNRTScore(scorePath, duration)){
                nrtStatus = "Could not write NRT score";
                return;
            }
            jobs.push_back({manager, scorePath, masterPath, "master"});
        }
    }else if(withMaster || keepServerMasters){
        // The device plays every server into the same outputs, so what it
        // plays is their sum. Each server renders its own master and they are
        // added together afterwards; they share the transport's clock and the
        // rate, so they line up to the sample.
        for(int index : captured){
            serverManager* manager = outputServers[index];
            const std::string path = serverFile(index, "MasterMix");
            const std::string scorePath = path + ".osc";
            if(manager == nullptr || !manager->writeNRTScore(scorePath, duration)){
                nrtStatus = "Could not write NRT score";
                return;
            }
            jobs.push_back({manager, scorePath, path, "server " + ofToString(index) + " master"});
            serverMasters.push_back(path);
        }
    }
    jobs.insert(jobs.end(), stemJobs.begin(), stemJobs.end());
    const std::string mixInto = multiServer && withMaster ? masterPath : std::string();

    if(jobs.empty()){
        nrtStatus = "Nothing to render";
        return;
    }
    for(const auto& job : stemJobs) nrtLastStemOutputs.push_back(job.output);
    nrtLastMasterWritten = withMaster;
    launchNRTRenderJobs(jobs, outputChannels, duration,
                        outputServers[captured.front()]->preferences.hardwareSampleRate,
                        mixInto, serverMasters, keepServerMasters);
}

void ofxOceanodeSuperColliderController::launchNRTRenderJobs(const std::vector<NRTRenderJob>& jobs, int outputChannels,
                                                             double duration, int sampleRate,
                                                             const std::string& mixInto,
                                                             const std::vector<std::string>& serverMasters,
                                                             bool keepServerMasters){

    // What the progress bar reads while the render runs. scsynth reports no
    // progress of its own, so the only live signal is the output files
    // growing: every job renders the same span at the same rate and width, so
    // one expected size covers them all.
    nrtRenderOutputs.clear();
    for(const auto& job : jobs) nrtRenderOutputs.push_back(job.output);
    nrtRenderJobsDone = 0;

    // Empty each target before any worker starts. A file left by an earlier
    // render is exactly the size a finished one will be, so progress measured
    // from file size would count it as complete the moment the render begins
    // -- with four stale stems and one real job the bar jumps straight to 80%
    // and then barely moves. Truncating also means a failed render leaves an
    // empty file rather than the previous take wearing the new take's name.
    // The summed master is not a job, but the same goes for it.
    for(const auto& path : nrtRenderOutputs){
        std::ofstream truncate(path, std::ios::binary | std::ios::trunc);
    }
    if(!mixInto.empty()){
        std::ofstream truncate(mixInto, std::ios::binary | std::ios::trunc);
    }
    const long long frames = (long long)std::llround(duration * (double)sampleRate);
    // 44-byte canonical WAVE header, 32-bit float samples.
    nrtRenderExpectedBytes = 44 + frames * (long long)std::max(1, outputChannels) * 4;

    nrtRendering = true;
    // ofClamp() is float-only; keep this integral so std::min deduces.
    const int allowedParallel = std::max(1, std::min(8, nrtMaxParallelRenders));
    const int workerCount = std::max(1, std::min((int)jobs.size(), allowedParallel));
    nrtStatus = "Rendering " + ofToString((int)jobs.size()) + " file(s) with scsynth -N";
    const bool removeDC = nrtRemoveDC;
    nrtRenderThread = std::thread([this, jobs, outputChannels, workerCount, removeDC,
                                   mixInto, serverMasters, keepServerMasters](){
        nrtRenderResult = 0;
        const uint64_t startedAt = ofGetElapsedTimeMillis();
        // Every job is an independent scsynth process over its own score, so
        // they can run side by side; sequentially, a set of stems costs one
        // full pass over the patch per file.
        std::atomic<std::size_t> nextJob{0};
        std::vector<std::thread> workers;
        workers.reserve(workerCount);
        for(int worker = 0; worker < workerCount; worker++){
            workers.emplace_back([this, &jobs, outputChannels, &nextJob, removeDC](){
                for(;;){
                    const std::size_t i = nextJob.fetch_add(1);
                    if(i >= jobs.size()) return;
                    const int result = jobs[i].manager->renderNRT(jobs[i].score, jobs[i].output, outputChannels);
                    if(result != 0){
                        nrtRenderResult = result;
                        ofLogError("ofxOceanodeSuperColliderController")
                            << "NRT: render failed for " << jobs[i].label;
                    }else if(removeDC){
                        // The filter is linear and starts from rest, so
                        // filtering each server's master and then adding
                        // them is the same as filtering their sum.
                        removeDCOffsetInPlace(jobs[i].output);
                    }
                    nrtRenderJobsDone.fetch_add(1);
                }
            });
        }
        for(auto& worker : workers) worker.join();

        if(!mixInto.empty()){
            if(nrtRenderResult != 0){
                ofLogError("ofxOceanodeSuperColliderController")
                    << "NRT: a server's render failed, so the servers were not mixed into "
                    << mixInto << "; their own masters are left beside it";
            }else if(!sumFloatWavs(serverMasters, mixInto)){
                nrtRenderResult = -1;
                ofLogError("ofxOceanodeSuperColliderController")
                    << "NRT: could not mix the servers' masters into " << mixInto;
            }else if(!keepServerMasters){
                for(const auto& path : serverMasters) std::remove(path.c_str());
            }
        }

        // Each job logs its own duration. If the total is close to their sum
        // the jobs did not overlap, whatever the worker count says; if it is
        // close to the longest one, they did.
        const double seconds = (ofGetElapsedTimeMillis() - startedAt) / 1000.0;
        ofLogNotice("ofxOceanodeSuperColliderController")
            << "NRT: rendered " << jobs.size() << " file(s) in " << seconds
            << " s, up to " << workerCount << " at a time";
        nrtRendering = false;
    });
}

float ofxOceanodeSuperColliderController::getNRTRenderProgress() const{
    if(!nrtRendering.load()) return -1.0f;
    const int count = (int)nrtRenderOutputs.size();
    if(count <= 0) return -1.0f;
    const long long expected = nrtRenderExpectedBytes.load();
    if(expected <= 0) return ofClamp((float)nrtRenderJobsDone.load() / (float)count, 0.0f, 1.0f);

    const float now = ofGetElapsedTimef();
    if(nrtProgressCachedAt >= 0.0f && now - nrtProgressCachedAt < 0.2f && now >= nrtProgressCachedAt &&
       nrtProgressCachedExpected == expected && nrtProgressCachedFirst == nrtRenderOutputs.front())
        return nrtProgressCached;

    // Summing every file's own fraction works whether the jobs run one after
    // another or side by side; a file not started yet simply contributes zero.
    float total = 0.0f;
    for(const auto& path : nrtRenderOutputs){
        ofFile file(path);
        if(!file.exists()) continue;
        total += ofClamp((float)((double)file.getSize() / (double)expected), 0.0f, 1.0f);
    }
    nrtProgressCached = ofClamp(total / (float)count, 0.0f, 1.0f);
    nrtProgressCachedAt = now;
    nrtProgressCachedExpected = expected;
    nrtProgressCachedFirst = nrtRenderOutputs.front();
    return nrtProgressCached;
}

float ofxOceanodeSuperColliderController::getNRTCaptureProgress() const{
    // An externally stopped capture has no known end, so there is nothing
    // honest to show; the bar falls back to an indeterminate sweep.
    if(!nrtCaptureActive || nrtManualStop) return -1.0f;
    const float total = std::max(0.01f, nrtDuration);
    const double now = ofxOceanodeTime::getInstance()->getGlobalTimeState().time;
    return ofClamp((float)(now / (double)total), 0.0f, 1.0f);
}
