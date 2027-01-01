//
//  serverManagerNRT.inl
//  ofxOceanodeSuperCollider
//
//  serverManager: NRT capture and render.
//  Part of serverManager.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

bool serverManager::beginNRTCapture(){
    if(server == nullptr || !initialized) return false;

    // Must happen first: some nodes hold their real state inside the server
    // rather than in their own parameters, and pulling it back needs a reply.
    // Once capture starts nothing is transmitted, so no reply can arrive.
    prepareNodesForNRTCapture();

    // Capture, but keep transmitting. A patch whose visuals are driven by
    // audio analysis coming back from the server -- an envelope follower
    // polling a control bus, say -- depends on those replies: in capture-only
    // mode the requests never leave, nothing answers, the analysis freezes,
    // and every texture and trigger derived from it freezes with it. The
    // score stays correct either way, because event times come from the
    // frame-stepped transport rather than from when a message went out.
    server->beginNRTCapture(false);
    teardownGraphForPresetLoad();
    server->clearNRTScore();
    server->setNRTTime(0.0);

    ofxOscMessage group;
    group.setAddress("/g_new");
    group.addIntArg(1);
    group.addIntArg(0);
    group.addIntArg(0);
    server->sendMsg(group);

    loadNRTSynthdefs();
    // Samples are read once when a preset loads, so a capture that starts
    // later never sees the command. Replay them here, while the score is
    // still at time zero and before any synth exists to read them.
    // Buffer replay exists only to initialise the fresh scsynth used by the
    // offline render. Do not also send those /b_alloc* commands to the live
    // server: disk reads are asynchronous and would replace buffers which the
    // realtime graph is already using. GrainBoxPoly in particular can then be
    // rebuilt while its sample is unavailable and stay silent until another
    // graph rebuild. Resume live transmission for the graph itself below.
    const bool wasCaptureOnly = server->isNRTCaptureOnly();
    server->setNRTCaptureOnly(true);
    const int unrecoverableBuffers = server->replayBuffersForNRT();
    server->setNRTCaptureOnly(wasCaptureOnly);
    if(unrecoverableBuffers > 0){
        ofLogWarning("serverManager")
            << "NRT capture: " << unrecoverableBuffers
            << " buffer(s) hold audio that was recorded or generated into the"
            << " server rather than read from a file; those will be silent in"
            << " the render";
    }
    recomputeGraph();
    return true;
}

void serverManager::prepareNodesForNRTCapture(){
    if(server == nullptr) return;

    bool anyPending = false;
    for(auto node : nodesList){
        if(node == nullptr) continue;
        node->prepareForNRTCapture();
        anyPending = anyPending || node->isNRTCapturePreparationPending();
    }
    if(!anyPending) return;

    // Pump the server so the replies that complete those pulls arrive. The
    // timeout keeps a plugin that never answers from blocking the render; the
    // capture then simply falls back to the last state the node had cached.
    const uint64_t deadline = ofGetElapsedTimeMillis() + 2000;
    while(ofGetElapsedTimeMillis() < deadline){
        server->process();
        anyPending = false;
        for(auto node : nodesList){
            if(node != nullptr && node->isNRTCapturePreparationPending()){
                anyPending = true;
                break;
            }
        }
        if(!anyPending) return;
        ofSleepMillis(5);
    }
    ofLogWarning("serverManager") << "NRT capture: some nodes did not finish saving their state in time";
}

void serverManager::loadNRTSynthdefs(){
    // The renderer is a separate scsynth process with an empty SynthDef
    // table, so it needs everything the realtime server has -- which it got
    // in two stages: loadDefs() at boot, then the preset's own definitions.
    // Both are replayed here, in that order.
    //
    // The preset pass alone is not enough. It derives SynthDef names from the
    // module names in modules.json, which only maps for the generic
    // scSynthdef-driven nodes (the ones whose names carry a '*'). A
    // hand-written node's SynthDef -- vstStereo for SC VST, a2k1 for SC A2k,
    // polyMixerTrack2 for SC PolyMixerTrack -- has no such mapping and was
    // silently skipped, so those /s_new calls failed with "SynthDef not
    // found", every later command addressed to those nodes failed too, and
    // the render came out silent.
    loadDefs();

    const std::string presetPath = ofxOceanodeShared::getCurrentPresetPath();
    const std::string absolutePresetPath = ofToDataPath(presetPath, true);
    if(!presetPath.empty() && ofDirectory::doesDirectoryExist(absolutePresetPath)){
        loadSynthdefsFromPreset(presetPath, true);
    }else{
        ofLogWarning("serverManager") << "NRT capture has no valid current preset;"
                                      << " only the boot-time SynthDefs were loaded";
    }

    // Output is a legacy SynthDef without a .txarcmeta descriptor. Synced
    // data folders keep it with its source's folder (Defaults/Core).
    std::string outputSynthDef = ofToDataPath(
        std::string(SYNTHDEF_DIRECTORY) + "/Defaults/Core/output.scsyndef", true);
    if(!ofFile::doesFileExist(outputSynthDef)) outputSynthDef = ofToDataPath(
        std::string(SYNTHDEF_DIRECTORY) + "/Defaults/output.scsyndef", true);
    if(ofFile::doesFileExist(outputSynthDef)){
        ofxOscMessage message;
        message.setAddress("/d_load");
        message.addStringArg(outputSynthDef);
        server->sendMsg(message);
    }
}

void serverManager::endNRTCapture(double endTime){
    if(server == nullptr) return;
    server->endNRTCapture(endTime);

    // The model graph was rebuilt for the score. Rebuild it once more against
    // the realtime server so normal playback continues without stale node
    // handles or bus allocations.
    teardownGraphForPresetLoad();
    recomputeGraph();
}

std::vector<serverManager::NRTStem> serverManager::getNRTStems() const{
    // Walk upstream while the chain is unambiguous. The node feeding a mixer
    // is usually the last effect in a chain -- a panner, say -- which says
    // nothing useful; the node at the head of that chain is the layer, and is
    // what a stem should be called.
    auto originOf = [this](scNode* node) -> scNode* {
        scNode* current = node;
        for(int depth = 0; depth < 64 && current != nullptr; depth++){
            scNode* single = nullptr;
            int count = 0;
            for(const auto& link : nodeLinks){
                if(link.destination != current) continue;
                count++;
                single = link.source;
            }
            // No source: the head of the chain. More than one: a sub-mix,
            // where the chain's identity is the node itself.
            if(count != 1) return current;
            current = single;
        }
        return current;
    };

    // The busses feeding the file-writing synths are the master, which the
    // main render already covers.
    std::set<int> masterBusses;
    for(const auto& link : nodeLinks){
        if(link.destination == nullptr) continue;
        for(auto output : outputs){
            if((scNode*)output == link.destination) masterBusses.insert(link.bus);
        }
    }

    // Mixer labels are what the Source dropdown groups by, so they have to be
    // stable and unique even when two mixers carry the same node name.
    std::vector<NRTStem> stems;
    std::map<std::string, int> used;
    std::map<const scNode*, std::string> mixerNames;
    std::map<std::string, int> usedMixerNames;
    std::set<int> takenBusses;
    for(const auto& link : nodeLinks){
        if(link.destination == nullptr || !link.destination->isNRTStemPoint()) continue;
        if(link.source == nullptr || link.bus < 0) continue;
        if(masterBusses.count(link.bus) != 0) continue;
        // Several sources can share one bus; that bus is a single stem.
        if(!takenBusses.insert(link.bus).second) continue;

        scNode* origin = originOf(link.source);
        std::string name = origin != nullptr ? origin->getParameterGroup().getName()
                                             : link.source->getParameterGroup().getName();
        // Into a Mixer Pro strip: the strip's name (a timeline channel's track name).
        if(auto* mixer = dynamic_cast<const scMixerPro*>(link.destination)) {
            const std::string strip = mixer->stripNameForBus(link.bus);
            if(!strip.empty()) name = strip;
        }
        ofStringReplace(name, "*", "");
        ofStringReplace(name, " ", "_");
        ofStringReplace(name, "/", "_");
        name = ofTrim(name);
        if(name.empty()) name = "stem";

        // Two tracks can share an origin; keep both, distinguished.
        const int seen = used[name]++;
        if(seen > 0) name += "_" + ofToString(seen + 1);

        auto mixerEntry = mixerNames.find(link.destination);
        if(mixerEntry == mixerNames.end()){
            std::string mixerName = link.destination->getParameterGroup().getName();
            ofStringReplace(mixerName, "*", "");
            mixerName = ofTrim(mixerName);
            if(mixerName.empty()) mixerName = "Mixer";
            const int mixerSeen = usedMixerNames[mixerName]++;
            if(mixerSeen > 0) mixerName += " " + ofToString(mixerSeen + 1);
            mixerEntry = mixerNames.emplace(link.destination, mixerName).first;
        }

        stems.push_back({name, link.bus, mixerEntry->second});
    }
    return stems;
}

void serverManager::resendAllParametersForNRT(){
    for(auto node : nodesList){
        if(node != nullptr) node->resendParametersForNRT();
    }
}

// One block of an NRT render (renderNRT passes the same block size and rate)
double serverManager::nrtBlockSeconds() const{
    return preferences.hardwareSampleRate > 0 ? (double)std::max(1, preferences.blockSize) / preferences.hardwareSampleRate : 0.0;
}

// The output synth fades in when it is created (output.scd, softStart), which
// hides a click when the live graph is rebuilt. A score builds the graph at
// time zero together with the take: the fade muted its first 0.35 s, beat-0
// hits included (2026-12-16). Score only: the live server keeps its fade.
// An output.scsyndef from before softStart ignores the control.
static void appendHardStart(const ofxSCServer* server, std::vector<ofxOscMessage>& extras){
    const int outputNode = scOutput::findInScore(server);
    if(outputNode <= 0) return;
    ofxOscMessage hard;
    hard.setAddress("/n_set");
    hard.addIntArg(outputNode);
    hard.addStringArg("softStart");
    hard.addFloatArg(0.0f);
    extras.push_back(hard);
}

// A probe after every VST synth the score sends notes to (built at time
// zero): OceanodeNRTProbe prints to scsynth's log whether anything came out
// of it, which renderNRT reads. Effects are not probed: silence can be right
// for them.
static std::vector<int> appendVSTProbes(const ofxSCServer* server, std::vector<ofxOscMessage>& extras){
    struct Vst { bool atZero = false, mono = false, notes = false; int out = -1; };
    std::map<int, Vst> vsts;
    auto number = [](const ofxOscMessage& m, int i, double& v){
        if(i >= (int)m.getNumArgs()) return false;
        switch(m.getArgType(i)){
            case OFXOSC_TYPE_INT32: v = m.getArgAsInt32(i); return true;
            case OFXOSC_TYPE_INT64: v = (double)m.getArgAsInt64(i); return true;
            case OFXOSC_TYPE_FLOAT: v = m.getArgAsFloat(i); return true;
            case OFXOSC_TYPE_DOUBLE: v = m.getArgAsDouble(i); return true;
            default: return false;
        }
    };
    auto outIn = [&](const ofxOscMessage& m, int from, Vst& vst){
        for(int i = from; i + 1 < (int)m.getNumArgs(); i++){
            double v = 0.0;
            if(m.getArgType(i) == OFXOSC_TYPE_STRING && m.getArgAsString(i) == "out" && number(m, i + 1, v)) vst.out = (int)std::lround(v);
        }
    };
    server->forEachNRTMessage([&](double time, const ofxOscMessage& m){
        const std::string& address = m.getAddress();
        double id = 0.0;
        if(address == "/s_new" && m.getNumArgs() > 1 && m.getArgType(0) == OFXOSC_TYPE_STRING && number(m, 1, id)){
            std::string def = m.getArgAsString(0);
            std::string lower = ofToLower(def);
            if(lower.rfind("vst", 0) != 0) return;
            auto& vst = vsts[(int)id];
            vst.atZero = time <= 1e-9;
            vst.mono = lower == "vstmono";
            outIn(m, 4, vst);
        }else if(address == "/n_set" && number(m, 0, id)){
            auto it = vsts.find((int)id);
            if(it != vsts.end() && time <= 1e-9) outIn(m, 1, it->second);
        }else if(address == "/u_cmd" && number(m, 0, id)){
            auto it = vsts.find((int)id);
            if(it == vsts.end() || it->second.notes || m.getNumArgs() < 4) return;
            if(m.getArgType(2) != OFXOSC_TYPE_STRING || m.getArgAsString(2) != "/midi_msg" || m.getArgType(3) != OFXOSC_TYPE_BLOB) return;
            const ofBuffer blob = m.getArgAsBlob(3);
            if(blob.size() >= 3){
                const auto* b = reinterpret_cast<const unsigned char*>(blob.getData());
                if((b[0] & 0xF0) == 0x90 && b[2] > 0) it->second.notes = true;
            }
        }
    });
    std::vector<int> ids;
    for(const auto& [id, vst] : vsts){
        if(!vst.atZero || !vst.notes || vst.out < 0) continue;
        ofxOscMessage probe;
        probe.setAddress("/s_new");
        probe.addStringArg("OceanodeNRTProbe");
        probe.addIntArg(-1);
        probe.addIntArg(3);           // after the VST synth
        probe.addIntArg(id);
        probe.addStringArg("bus"); probe.addFloatArg((float)vst.out);
        probe.addStringArg("stereo"); probe.addFloatArg(vst.mono ? 0.0f : 1.0f);
        probe.addStringArg("id"); probe.addFloatArg((float)id);
        extras.push_back(probe);
        ids.push_back(id);
    }
    return ids;
}

// Render Audio's live sources: after each source synth in the score, a
// player of what it played live (OceanodeLivePlay<n>, loaded whole), writing
// over its bus. Its out bus is read from the score, not the live node.
static void appendLivePlayers(const ofxSCServer* server, const std::vector<serverManager::NRTLiveTake>& nrtLiveTakes,
                              double nrtLiveDelay, int& nrtLiveMissing, std::vector<ofxOscMessage>& extras){
    nrtLiveMissing = 0;
    if(nrtLiveTakes.empty() || server == nullptr) return;
    std::map<int, int> outs;          // source synth -> out bus, as created
    int highestBuffer = -1;
    auto number = [](const ofxOscMessage& m, int i, double& v){
        if(i >= (int)m.getNumArgs()) return false;
        switch(m.getArgType(i)){
            case OFXOSC_TYPE_INT32: v = m.getArgAsInt32(i); return true;
            case OFXOSC_TYPE_INT64: v = (double)m.getArgAsInt64(i); return true;
            case OFXOSC_TYPE_FLOAT: v = m.getArgAsFloat(i); return true;
            case OFXOSC_TYPE_DOUBLE: v = m.getArgAsDouble(i); return true;
            default: return false;
        }
    };
    auto outOf = [&](const ofxOscMessage& m, int from, int& out){
        for(int i = from; i + 1 < (int)m.getNumArgs(); i++){
            double v = 0.0;
            if(m.getArgType(i) == OFXOSC_TYPE_STRING && m.getArgAsString(i) == "out" && number(m, i + 1, v)) out = (int)std::lround(v);
        }
    };
    std::set<int> wanted;
    for(const auto& take : nrtLiveTakes) wanted.insert(take.node);
    server->forEachNRTMessage([&](double time, const ofxOscMessage& m){
        const std::string& address = m.getAddress();
        double v = 0.0;
        if(address.rfind("/b_", 0) == 0 && number(m, 0, v)) highestBuffer = std::max(highestBuffer, (int)v);
        if(address == "/s_new" && m.getNumArgs() > 1 && number(m, 1, v) && wanted.count((int)v)){
            int out = -1;
            outOf(m, 4, out);
            outs[(int)v] = out;
        }else if(address == "/g_new"){
            // A node made of several synths names its group: the player goes after it
            for(int i = 0; number(m, i, v); i += 3) if(wanted.count((int)v)) outs.emplace((int)v, -1);
        }else if(address == "/n_set" && time <= 1e-9 && number(m, 0, v) && outs.count((int)v)){
            outOf(m, 1, outs[(int)v]);
        }
    });
    int buffer = std::max(highestBuffer + 1, 900);   // NRT renders run with -b 1024
    for(const auto& take : nrtLiveTakes){
        auto it = outs.find(take.node);
        if(it != outs.end() && it->second < 0) it->second = take.bus;
        if(it == outs.end() || it->second < 0 || take.channels < 1 || take.channels > 8){
            nrtLiveMissing++;
            ofLogWarning("serverManager") << "Render Audio: the live source " << take.node << " is not in the score; "
                                          << ofFilePath::getFileName(take.path) << " is not played";
            continue;
        }
        ofxOscMessage read;
        read.setAddress("/b_allocRead");
        read.addIntArg(buffer);
        read.addStringArg(take.path);
        extras.push_back(read);
        ofxOscMessage play;
        play.setAddress("/s_new");
        play.addStringArg("OceanodeLivePlay" + ofToString(take.channels));
        play.addIntArg(-1);
        play.addIntArg(3);           // right after the source synth
        play.addIntArg(take.node);
        play.addStringArg("out"); play.addFloatArg((float)it->second);
        play.addStringArg("buf"); play.addFloatArg((float)buffer);
        play.addStringArg("delay"); play.addFloatArg((float)nrtLiveDelay);
        extras.push_back(play);
        buffer++;
    }
}

bool serverManager::writeNRTScore(const std::string& path, double endTime) const{
    if(server == nullptr) return false;
    std::vector<ofxOscMessage> extras;
    appendHardStart(server, extras);
    appendLivePlayers(server, nrtLiveTakes, nrtLiveDelay, nrtLiveMissing, extras);
    {
        const auto ids = appendVSTProbes(server, extras);
        std::lock_guard<std::mutex> lock(nrtProbeMutex);
        nrtProbeIds[path] = ids;
    }
    return server->writeNRTScore(path, endTime, extras, nrtBlockSeconds());
}

bool serverManager::writeNRTStemScore(const std::string& path, double endTime, int bus) const{
    if(server == nullptr) return false;
    // The id has to come from the score, not from the live scOutput. The
    // server goes on allocating node ids after the capture, so by the time a
    // stem is written the output synth reports an id that does not exist
    // inside the score; scsynth then answers "Node not found" and renders the
    // untouched master, which looks exactly like a stem that failed to
    // isolate. Fail loudly instead of writing a score that silently produces
    // another copy of the mix.
    const int outputNode = scOutput::findInScore(server);
    if(outputNode <= 0){
        ofLogError("serverManager") << "NRT stems: the capture contains no '"
                                    << scOutput::getSynthDefName()
                                    << "' synth to redirect; cannot isolate a stem";
        return false;
    }
    ofxOscMessage redirect;
    redirect.setAddress("/n_set");
    redirect.addIntArg(outputNode);
    redirect.addStringArg("in");
    redirect.addFloatArg((float)bus);
    std::vector<ofxOscMessage> extras{redirect};
    appendHardStart(server, extras);
    appendLivePlayers(server, nrtLiveTakes, nrtLiveDelay, nrtLiveMissing, extras);
    {
        const auto ids = appendVSTProbes(server, extras);
        std::lock_guard<std::mutex> lock(nrtProbeMutex);
        nrtProbeIds[path] = ids;
    }
    return server->writeNRTScore(path, endTime, extras, nrtBlockSeconds());
}

bool serverManager::writeNRTBakeScore(const std::string& path, double endTime, int bus, int channels,
                                      const std::string& tapFolder) const{
    if(server == nullptr || bus < 0 || channels < 1) return false;
    const std::string tapName = "BakeTap" + ofToString(channels);
    const std::string tapFile = ofFilePath::join(tapFolder, tapName + ".scsyndef");
    if(!ofFile::doesFileExist(tapFile)){
        ofLogError("serverManager") << "Bake: " << tapFile << " is missing; compile synthdefs/Defaults/Bake";
        return false;
    }
    std::vector<ofxOscMessage> extras;
    // The mix must not reach the file: the output synth reads a bus nothing
    // writes, at level zero. Its id has to come from the score (see
    // writeNRTStemScore).
    const int outputNode = scOutput::findInScore(server);
    if(outputNode > 0){
        ofxOscMessage mute;
        mute.setAddress("/n_set");
        mute.addIntArg(outputNode);
        mute.addStringArg("in");
        mute.addFloatArg(busFromSilent != nullptr ? (float)busFromSilent->index : 0.0f);
        mute.addStringArg("levels");
        mute.addFloatArg(0.0f);
        extras.push_back(mute);
    }
    // NRT runs asynchronous commands in order, so the definition exists for
    // the /s_new that follows it in the same packet.
    ofxOscMessage load;
    load.setAddress("/d_load");
    load.addStringArg(tapFile);
    extras.push_back(load);
    ofxOscMessage tap;
    tap.setAddress("/s_new");
    tap.addStringArg(tapName);
    tap.addIntArg(-1);
    tap.addIntArg(1);   // tail of the root group: after every node
    tap.addIntArg(0);
    tap.addStringArg("in");
    tap.addFloatArg((float)bus);
    tap.addStringArg("out");
    tap.addFloatArg(0.0f);
    extras.push_back(tap);
    {   // a VST that opens silent is rendered again, as in the other scores
        const auto ids = appendVSTProbes(server, extras);
        std::lock_guard<std::mutex> lock(nrtProbeMutex);
        nrtProbeIds[path] = ids;
    }
    return server->writeNRTScore(path, endTime, extras, nrtBlockSeconds());
}

bool serverManager::hasConnectedOutput() const{
    for(auto output : outputs){
        if(output != nullptr && output->isInputConnected()) return true;
    }
    return false;
}

std::size_t serverManager::getNRTEventCount() const{
    return server != nullptr ? server->getNRTEventCount() : 0;
}

int serverManager::renderNRT(const std::string& scorePath, const std::string& outputPath, int outputChannels) const{
    std::vector<int> probed;
    {
        std::lock_guard<std::mutex> lock(nrtProbeMutex);
        const auto it = nrtProbeIds.find(scorePath);
        if(it != nrtProbeIds.end()) probed = it->second;
    }
    constexpr int attempts = 3;
    int result = -1;
    for(int attempt = 1; attempt <= attempts; ++attempt){
        result = renderNRTOnce(scorePath, outputPath, outputChannels);
        if(result != 0 || probed.empty()) return result;
        // What each probe printed last ("nrtprobe: <id * 2 + heard>").
        std::set<int> heard;
        std::ifstream log(outputPath + ".log");
        const std::string tag = "nrtprobe:";
        for(std::string line; std::getline(log, line); ){
            const size_t at = line.find(tag);
            if(at == std::string::npos) continue;
            const long value = std::lround(std::atof(line.c_str() + at + tag.size()));
            if(value % 2 == 1) heard.insert((int)(value / 2));
        }
        std::vector<int> silent;
        for(int id : probed) if(heard.count(id) == 0) silent.push_back(id);
        if(silent.empty()) return result;
        std::string which;
        for(int id : silent) which += (which.empty() ? "" : ", ") + ofToString(id);
        if(attempt < attempts){
            ofLogWarning("serverManager") << "NRT render: VST instrument node " << which
                                          << " made no sound (a plugin can open without an error and stay"
                                          << " silent); rendering again (" << attempt + 1 << "/" << attempts << ")";
        }else{
            ofLogError("serverManager") << "NRT render: VST instrument node " << which << " stayed silent in "
                                        << attempts << " renders of " << scorePath;
        }
    }
    return result;
}

int serverManager::renderNRTOnce(const std::string& scorePath, const std::string& outputPath, int outputChannels) const{
    if(server == nullptr) return -1;

    std::string scPath = ofToDataPath("Supercollider/Scsynth/bin/scsynth", true);
    if(!ofFile::doesFileExist(scPath)) scPath = "/Applications/SuperCollider.app/Contents/Resources/scsynth";

    const auto &p = preferences;
    outputChannels = std::max(1, std::min(outputChannels, p.numOutputBusChannels));

    std::vector<std::string> args{
        scPath, "-N", scorePath, "_", outputPath,
        ofToString(p.hardwareSampleRate), "WAVE", "float",
        "-o", ofToString(outputChannels),
        "-i", ofToString(p.numInputBusChannels),
        "-a", ofToString(p.numAudioBusChannels),
        "-c", ofToString(p.numControlBusChannels),
        "-b", ofToString(p.numBuffers),
        "-n", ofToString(p.maxNodes),
        "-d", ofToString(p.maxSynthDefs),
        "-m", ofToString(p.memSize),
        "-w", ofToString(p.numWireBufs),
        "-r", ofToString(p.numRGens),
        "-l", ofToString(p.maxLogins),
        "-z", ofToString(p.blockSize),
        "-D", "0"
    };
    const std::string ugenPaths = scUgenPluginPaths(p.ugensPlugins, scPath, p.excludedExtensions);
    if(!ugenPaths.empty()){
        args.push_back("-U");
        args.push_back(ugenPaths);
    }

    // scsynth prints one progress line per score packet in NRT mode, which
    // would bury the console -- but its failures ("SynthDef not found", bus
    // and node errors) go to the same stream, and those are exactly what is
    // needed when a render comes out silent. Keep the lot in a log beside the
    // audio rather than discarding it.
    const std::string logPath = outputPath + ".log";

    ofLogNotice("serverManager") << "Rendering SuperCollider NRT score: " << outputPath;
    const uint64_t startedAt = ofGetElapsedTimeMillis();
    int result = -1;

#if defined(_WIN32)
    std::ostringstream command;
    for(const auto& arg : args) command << shellQuote(arg) << " ";
    command << " > " << shellQuote(logPath) << " 2>&1";
    result = std::system(command.str().c_str());
#else
    // Deliberately not std::system(): on macOS it is serialised by a global
    // lock inside libc, so several render threads calling it queue up one
    // behind another and parallel rendering quietly becomes sequential --
    // four files finishing exactly one render apart rather than together.
    // posix_spawn has no such lock, and skipping the shell means no quoting
    // and no argument whose spacing can be misread.
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for(auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);

    // The command line this scsynth is started with, beside its log, so a kept
    // score can be rendered again by hand. Only the arguments: the environment
    // holds tokens and other private values that must not land beside a render.
    {
        std::ofstream info(outputPath + ".spawn.txt");
        for(const auto& arg : args) info << "arg " << arg << "\n";
    }
    posix_spawn_file_actions_t actions;
    if(posix_spawn_file_actions_init(&actions) != 0){
        ofLogError("serverManager") << "NRT render: cannot prepare the child process";
        return -1;
    }
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, logPath.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);

    pid_t pid = -1;
    scChildEnvironment childEnvironment;   // without a debugger's injections (scChildEnvironment.h)
    const int spawned = posix_spawn(&pid, scPath.c_str(), &actions, nullptr, argv.data(), childEnvironment.data());
    posix_spawn_file_actions_destroy(&actions);
    if(spawned != 0){
        ofLogError("serverManager") << "NRT render: could not start " << scPath
                                    << " (" << strerror(spawned) << ")";
        return -1;
    }

    int status = 0;
    while(waitpid(pid, &status, 0) < 0){
        if(errno != EINTR){
            ofLogError("serverManager") << "NRT render: lost track of scsynth (" << strerror(errno) << ")";
            return -1;
        }
    }
    result = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif

    const double seconds = (ofGetElapsedTimeMillis() - startedAt) / 1000.0;
    ofLogNotice("serverManager") << "NRT render finished in " << seconds << " s: " << outputPath
                                 << " (real-time memory " << (p.memSize / 1024) << " MB)";

    // Surface anything that looks like a failure, so a silent render explains
    // itself in the console instead of only in the log.
    std::ifstream log(logPath);
    if(log.is_open()){
        int reported = 0;
        for(std::string line; std::getline(log, line); ){
            if(line.find("FAILURE") == std::string::npos &&
               line.find("ERROR") == std::string::npos &&
               line.find("exception") == std::string::npos) continue;
            if(++reported > 20){
                ofLogError("serverManager") << "NRT render: further errors in " << logPath;
                break;
            }
            ofLogError("serverManager") << "NRT render: " << line;
        }
        if(reported == 0 && result != 0){
            ofLogError("serverManager") << "NRT render: scsynth exited with " << result
                                        << "; see " << logPath;
        }
    }
    return result;
}
