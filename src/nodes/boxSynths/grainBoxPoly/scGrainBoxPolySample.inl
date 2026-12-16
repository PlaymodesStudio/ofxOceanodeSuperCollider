//
//  scGrainBoxPolySample.inl
//  ofxOceanodeSuperCollider
//
//  scGrainBoxPoly: the sample and the live input (buffers, recorder, waveform peaks).
//  Part of scGrainBoxPoly.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scGrainBoxPoly::ensureLiveResources(Playhead& ph, ofxSCServer* srv) {
    if(!srv) return;
    auto& l = ph.liveSC[srv];
    for(auto*& b : l.bufs) if(b && !scLive::buffer(srv, b)) { delete b; b = nullptr; }   // server rebooted
    if(l.phaseBus && !scLive::bus(srv, l.phaseBus)) { delete l.phaseBus; l.phaseBus = nullptr; }
    int srI = serverManager::getSampleRateForServer(srv);
    if(srI < 8000) srI = 48000;            // not reported yet (server booting)
    const float sr = (float)srI;
    const int frames = std::max(64, (int)std::lround(liveLenSec(ph) * sr));
    // one mono buffer per recorded channel (GrainBuf reads mono buffers)
    if(l.bufs.empty()) l.bufs.resize(liveChannels(ph), nullptr);
    for(auto*& b : l.bufs)
        if(!b) {
            b = new ofxSCBuffer(frames, 1, srv);
            b->alloc();                     // zeroed: reads silence until recorded
        }
    if(!l.phaseBus) l.phaseBus = new ofxSCBus(RATE_AUDIO, 1, srv);
    if(l.fbBus && (!scLive::bus(srv, l.fbBus) || l.fbBus->channels != MAX_CHANNELS)) {   // server rebooted
        if(scLive::bus(srv, l.fbBus)) l.fbBus->free();
        delete l.fbBus; l.fbBus = nullptr;
    }
    if(!l.fbBus) l.fbBus = new ofxSCBus(RATE_AUDIO, MAX_CHANNELS, srv);
    ph.live.bufs[srv] = l.bufs;
    ph.live.numChannels  = (int)l.bufs.size();
    ph.live.durationSecs = (float)l.bufs[0]->frames / sr;
    if((int)ph.live.peaks.size() != WAVEFORM_BINS) {
        ph.live.peaks.assign(WAVEFORM_BINS, 0.0f);
        ph.livePeaksDirty = true;
    }
    if((int)ph.liveRing.size() != WAVEFORM_BINS) {
        ph.liveRing.assign(WAVEFORM_BINS, 0.0f);
        ph.livePeaksDirty = true;
    }
}

void scGrainBoxPoly::setRecArgs(Playhead& ph, ofxSCSynth* rec, ofxSCServer* srv) {
    if(!rec) return;
    auto& l = ph.liveSC[srv];
    rec->set("in",       inputBuses.count(srv) ? inputBuses[srv] : 0);
    if(l.bufs.size() == 1 && l.bufs[0]) rec->set("bufnum", l.bufs[0]->index);
    else if(l.bufs.size() > 1) {
        std::vector<float> idx;
        for(auto* b : l.bufs) idx.push_back(b ? (float)b->index : 0.0f);
        rec->set("bufs", idx);
    }
    if(l.phaseBus) rec->set("phasebus", l.phaseBus->index);
    // Freeze on Gate: controller's recording flag (+97)
    auto eb = ph.ebus.find(srv);
    rec->set("gatefreeze", eb != ph.ebus.end() && eb->second.ctl ? (float)(eb->second.ctl->index + 97) : -1.0f);
    rec->set("freeze",   ph.freeze.get() ? 1.0f : 0.0f);
    rec->set("vis",      visOn ? 1.0f : 0.0f);
    rec->set("fbbus",    l.fbBus ? l.fbBus->index : -1);
    rec->set("fbamt",    std::max(0.0f, ph.feedback.get()));
    rec->set("fbtone",   ph.fbTone.get());
}

int scGrainBoxPoly::fbBusFor(Playhead& ph, ofxSCServer* srv) {
    if(!ph.liveInput) return -1;
    auto it = ph.liveSC.find(srv);
    return (it != ph.liveSC.end() && it->second.fbBus) ? it->second.fbBus->index : -1;
}

void scGrainBoxPoly::setOutFb(Playhead& ph, ofxSCServer* srv) {
    auto o = ph.outSynths.find(srv);
    if(o != ph.outSynths.end() && o->second) o->second->set("fbbus", fbBusFor(ph, srv));
}

void scGrainBoxPoly::setLiveArgs(Playhead& ph, ofxSCSynth* s) {
    if(!s) return;
    ofxSCServer* srv = nullptr;
    for(auto& [sv, sy] : ph.synths) if(sy == s) srv = sv;
    int bus = 0;
    if(srv && ph.liveInput && ph.liveSC.count(srv) && ph.liveSC[srv].phaseBus) bus = ph.liveSC[srv].phaseBus->index;
    s->set("live",     ph.liveInput ? 1.0f : 0.0f);
    s->set("phasebus", bus);
}

// Recorder right before the earliest grain synth of this node
void scGrainBoxPoly::createLiveRecorder(Playhead& ph, ofxSCServer* srv) {
    ensureLiveResources(ph, srv);
    auto& l = ph.liveSC[srv];
    if(l.rec) return;
    // before every other synth of this node: the earliest recorder, or the
    // earliest grain synth
    ofxSCSynth* before = earliestRecorder(srv);
    if(!before) before = earliestSynth(srv, (int)playheads.size());
    if(!before) return;
    l.rec = new ofxSCSynth(l.bufs.size() > 1 ? "GrainBoxPolyRecC_" + ofToString(l.bufs.size()) : std::string("GrainBoxPolyRec"), srv);
    setRecArgs(ph, l.rec, srv);
    Playhead* p = &ph;
    // /grainRec [nodeID, replyID, max, min, position 0..1] every 8 ms: rolling
    // min / max display (a few bins written per message)
    l.recListener = l.rec->newFeedbackMessage.newListener([this, p, srv](ofxOscMessage& msg) {
        if(msg.getAddress() != "/grainRec" || msg.getNumArgs() < 5) return;
        if(!p->liveSC.count(srv) || !p->liveSC[srv].rec || msg.getArgAsInt(0) != p->liveSC[srv].rec->nodeID) return;
        const int bins = WAVEFORM_BINS;
        if((int)p->liveRing.size()    != bins) p->liveRing.assign(bins, 0.0f);
        if((int)p->liveRingMin.size() != bins) p->liveRingMin.assign(bins, 0.0f);
        const float hi  = std::max(-1.0f, std::min(1.0f, msg.getArgAsFloat(2)));
        const float lo  = std::max(-1.0f, std::min(1.0f, msg.getArgAsFloat(3)));
        const float pos = std::max(0.0f, std::min(0.999999f, msg.getArgAsFloat(4)));
        // fill the bins written since the previous report
        int from = (int)(p->liveHead * bins), to = (int)(pos * bins);
        int count = (to - from + bins) % bins;
        if(count > bins / 4) count = 1;     // a jump (freeze, re-alloc): mark one bin
        for(int k = 1; k <= std::max(1, count); k++) {
            const int b = (from + k) % bins;
            p->liveRing[b] = hi;
            p->liveRingMin[b] = lo;
        }
        p->liveHead = pos;
        p->livePeaksDirty = true;
    });
    l.rec->createAndRun(2, before->nodeID, runsOn(srv));   // addBefore
    recOrder[srv].push_front(l.rec);
}

void scGrainBoxPoly::freeLiveRecorder(Playhead& ph, ofxSCServer* srv) {
    auto it = ph.liveSC.find(srv);
    if(it == ph.liveSC.end()) return;
    if(it->second.rec) {
        auto& order = recOrder[srv];
        order.erase(std::remove(order.begin(), order.end(), it->second.rec), order.end());
        it->second.rec->free(); delete it->second.rec; it->second.rec = nullptr;
    }
}

void scGrainBoxPoly::freeLiveResources(Playhead& ph, ofxSCServer* srv) {
    freeLiveRecorder(ph, srv);
    auto it = ph.liveSC.find(srv);
    if(it == ph.liveSC.end()) return;
    for(auto* b : it->second.bufs) if(b) { if(scLive::buffer(srv, b)) b->free(); delete b; }
    if(it->second.phaseBus) { if(scLive::bus(srv, it->second.phaseBus)) it->second.phaseBus->free(); delete it->second.phaseBus; }
    if(it->second.fbBus) { if(scLive::bus(srv, it->second.fbBus)) it->second.fbBus->free(); delete it->second.fbBus; }
    ph.liveSC.erase(it);
    setOutFb(ph, srv);   // the output synth stops writing it
    ph.live.bufs.erase(srv);
}

// Live on / off: resources first (the grain synth then reads the new buffer),
// then the synth (K = 1 variant, live args), then the recorder.
void scGrainBoxPoly::setLiveInput(Playhead& ph, bool on) {
    if(ph.liveInput == on) return;
    timeDirty = true;
    ph.liveInput = on;
    for(auto* sm : allServers) {
        if(!sm || !sm->getServer()) continue;
        ofxSCServer* srv = sm->getServer();
        const bool running = ph.synths.count(srv) && ph.synths[srv];
        if(on) {
            ensureLiveResources(ph, srv);
            if(running) {
                refreshPlayheadSynth(ph, srv);
                setLiveArgs(ph, ph.synths[srv]);
                createLiveRecorder(ph, srv);
            }
            setOutFb(ph, srv);
        } else {
            if(running) {
                refreshPlayheadSynth(ph, srv);
                setLiveArgs(ph, ph.synths[srv]);
            }
            freeLiveResources(ph, srv);
        }
        if(ph.synths.count(srv) && ph.synths[srv]) setPositionModArgs(ph, ph.synths[srv], srv);   // Live only
    }
}

// New length: new buffer + recorder (the old recording is dropped)
void scGrainBoxPoly::resizeLiveBuffers(Playhead& ph) {
    timeDirty = true;
    for(auto* sm : allServers) {
        if(!sm || !sm->getServer()) continue;
        ofxSCServer* srv = sm->getServer();
        const bool running = ph.synths.count(srv) && ph.synths[srv];
        freeLiveResources(ph, srv);
        ensureLiveResources(ph, srv);
        setOutFb(ph, srv);   // the new feedback bus
        if(running) {
            setBufnums(ph, ph.synths[srv], srv);
            setLiveArgs(ph, ph.synths[srv]);
            setPositionModArgs(ph, ph.synths[srv], srv);   // Live Length
            createLiveRecorder(ph, srv);
        }
    }
    refreshPlayheadSynths(ph);   // another width: the voices' variant
    std::fill(ph.liveRing.begin(), ph.liveRing.end(), 0.0f);
    std::fill(ph.liveRingMin.begin(), ph.liveRingMin.end(), 0.0f);
    ph.liveHead = 0.0f;
    ph.livePeaksDirty = true;
}

void scGrainBoxPoly::loadSample(const std::string& path) {
    loadSampleInto(mainSample, path);
}

// The browser loads into the selected playhead: its own sample in "Own"
// mode, otherwise the shared one (playhead 1's).
void scGrainBoxPoly::loadSampleForPlayhead(Playhead& ph, const std::string& path) {
    if(ph.index > 0 && ph.ownSample) loadSampleInto(ph.own, path);
    else                             loadSample(path);
}

void scGrainBoxPoly::loadSampleInto(SampleData& sd, const std::string& path) {
    if(path.empty()) return;
    timeDirty = true;        // absolute time units depend on the length
    sd.path = path;

    loadWaveformData(sd, path);   // sets numChannels and durationSecs from WAV header
    if(&sd == &mainSample)
        sampleMsP.set(std::max(0.0f, (ph0().outPoint.get() - ph0().inPoint.get()) * mainSample.durationSecs * 1000.0f));

    for(auto* sm : allServers) {
        if(!sm || !sm->getServer()) continue;
        auto* srv = sm->getServer();

        // Free old per-channel buffers
        releaseSampleBuffers(sd, srv);
        // A server this node is not built on gets them if a graph with the
        // node is ever built there (loadResourcesForGraph)
        if(!builtOn(srv)) continue;

        // Allocate one mono buffer per sample channel
        for(int ch = 0; ch < sd.numChannels; ch++) {
            auto* buf = new ofxSCBuffer(0, 0, srv);
            // readChannel records path + channel on the buffer, so an NRT capture
            // can replay the load at score time zero (replayBuffersForNRT).
            buf->readChannel(path, {ch});
            sd.bufs[srv].push_back(buf);
        }

        // Every playhead playing this sample: new bufnums, or a new synth
        // when the sample-channel count (SynthDef variant) changed.
        for(auto& ph : playheads)
            if(&sampleOf(*ph) == &sd) refreshPlayheadSynth(*ph, srv);
    }
}

bool scGrainBoxPoly::builtOn(ofxSCServer* srv) const {
    for(const auto& ph : playheads){
        const auto synth = ph->synths.find(srv);
        if(synth != ph->synths.end() && synth->second) return true;
    }
    return false;
}

bool scGrainBoxPoly::loadResourcesForGraph(ofxSCServer* srv) {
    if(!srv) return false;
    bool loaded = false;
    const auto ensure = [&](SampleData& sd){
        if(sd.path.empty()) return;
        const auto before = sd.bufs.count(srv) ? sd.bufs[srv] : std::vector<ofxSCBuffer*>();
        reloadSampleBuffersForServer(sd, srv);   // nothing if they are all there
        const auto after = sd.bufs.find(srv);
        if(after != sd.bufs.end() && !after->second.empty() && after->second != before) loaded = true;
    };
    ensure(mainSample);
    for(auto& ph : playheads) if(ph->index > 0 && ph->ownSample) ensure(ph->own);
    return loaded;
}

void scGrainBoxPoly::releaseSampleBuffers(SampleData& sd, ofxSCServer* srv) {
    auto it = sd.bufs.find(srv);
    if(it == sd.bufs.end()) return;
    for(auto* b : it->second) {
        if(b) { if(scLive::buffer(srv, b)) b->free(); delete b; }
    }
    it->second.clear();
}

// Shared <-> Own. Own starts from its last own sample, or a copy (same file,
// own buffers) of the shared one; back to Shared frees the own buffers (the
// path is kept for the next switch).
void scGrainBoxPoly::setOwnSample(Playhead& ph, bool own) {
    timeDirty = true;
    if(ph.index == 0 || ph.ownSample == own) return;
    ph.ownSample = own;
    if(own) {
        const std::string path = ph.own.path.empty() ? mainSample.path : ph.own.path;
        if(!path.empty()) loadSampleInto(ph.own, path);   // refreshes ph's synths
        else              refreshPlayheadSynths(ph);
    } else {
        refreshPlayheadSynths(ph);                         // back on the shared buffers first
        for(auto* sm : allServers)
            if(sm && sm->getServer()) releaseSampleBuffers(ph.own, sm->getServer());
    }
}

void scGrainBoxPoly::reloadSampleBuffersForServer(SampleData& sd, ofxSCServer* srv) {
    if(!srv) return;

    // Graph rebuilds (including NRT arming) only replace synths and audio
    // buses. Disk-backed sample buffers deliberately survive those rebuilds:
    // reloading them here would schedule /b_free, /b_allocReadChannel and the
    // new /s_new at the same b_latency timestamp. The read is asynchronous,
    // so the new GrainBox synth can start against an unavailable buffer and
    // remain silent. Only recreate buffers after a server reboot (where the
    // allocator no longer owns these objects), or when the cached set is
    // genuinely incomplete.
    auto existing = sd.bufs.find(srv);
    if(existing != sd.bufs.end() &&
       (int)existing->second.size() == sd.numChannels &&
       std::all_of(existing->second.begin(), existing->second.end(),
                   [srv](ofxSCBuffer* buffer){ return scLive::buffer(srv, buffer); })){
        return;
    }

    releaseSampleBuffers(sd, srv);

    if(sd.path.empty()) return;

    if(!std::filesystem::exists(sd.path)) {
        ofLogWarning("scGrainBoxPoly") << "Cannot reload sample after server rebuild: " << sd.path;
        return;
    }

    for(int ch = 0; ch < sd.numChannels; ch++) {
        auto* buf = new ofxSCBuffer(0, 0, srv);
        // readChannel records path + channel on the buffer, so an NRT capture
        // can replay the load at score time zero (replayBuffersForNRT).
        buf->readChannel(sd.path, {ch});
        sd.bufs[srv].push_back(buf);
        ofLogNotice("scGrainBoxPoly") << "Reloaded sample channel " << ch
                                  << " for rebuilt server: " << sd.path
                                  << " bufnum=" << buf->index;
    }
}

void scGrainBoxPoly::loadWaveformData(SampleData& sd, const std::string& path) {
    if(path.empty()) return;
    ++sd.waveformRevision;
    sd.peaks.assign(WAVEFORM_BINS, 0.0f);
    // The header now: the buffers and the SynthDef variant depend on it
    const gbpWavScan header = gbpScanWav(path, false, WAVEFORM_BINS, MAX_SAMPLE_CHANNELS);
    sd.durationSecs = header.durationSecs;
    if(header.numChannels > 0) sd.numChannels = header.numChannels;
    // The peaks (a read of the whole file) on a worker: update() collects them
    sd.peaksPendingPath = path;
    pumpWaveformPeaks(sd);
}

void scGrainBoxPoly::pumpWaveformPeaks(SampleData& sd) {
    if(sd.peaksTask && sd.peaksTask->valid() &&
       sd.peaksTask->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::vector<float> peaks = sd.peaksTask->get();
        sd.peaksTask.reset();
        // A newer file asked for meanwhile: its own scan follows, this one is stale
        if(sd.peaksPendingPath.empty()) {
            sd.peaks = std::move(peaks);
            ++sd.waveformRevision;
        }
    }
    // Never replace a running future (that would wait for it): the next one starts once it is done.
    // A SampleData destroyed mid-scan waits for it (the worker holds only its path).
    if(!sd.peaksTask && !sd.peaksPendingPath.empty()) {
        const std::string path = std::move(sd.peaksPendingPath);
        sd.peaksPendingPath.clear();
        sd.peaksTask = std::make_shared<std::future<std::vector<float>>>(std::async(std::launch::async, [path](){
            return gbpScanWav(path, true, WAVEFORM_BINS, MAX_SAMPLE_CHANNELS).peaks;
        }));
    }
}
