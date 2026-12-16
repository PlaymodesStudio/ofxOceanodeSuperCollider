//
//  fullStepSequencer.cpp
//  ofxOceanodeSuperCollider
//

#include "scRhythmBox.h"
#include "scBoxWindow.h"
#include "../../../samples/scSampleEmbedding.h"
#include "../../../ui/scTypedValue.h"
#include "../../../audio/scSynthControlBatch.h"
#include "ofxSuperCollider.h"
#include <algorithm>
#include <cmath>

static const char* rhythmBoxSynthName(scRhythmBox::TrackType type) {
    switch(type) {
        case scRhythmBox::TrackType::Slice: return "RhythmBoxSliceTrack";
        case scRhythmBox::TrackType::Kick:  return "RhythmBoxKickTrack";
        case scRhythmBox::TrackType::Noise: return "RhythmBoxNoiseTrack";
        case scRhythmBox::TrackType::Snare: return "RhythmBoxSnareTrack";
        case scRhythmBox::TrackType::Click: return "RhythmBoxClickTrack";
        case scRhythmBox::TrackType::Sub:   return "RhythmBoxSubTrack";
        case scRhythmBox::TrackType::Sample:
        default: return "RhythmBoxSampleTrack";
    }
}

static const char* rhythmBoxTrackTypeName(scRhythmBox::TrackType type) {
    switch(type) {
        case scRhythmBox::TrackType::Slice: return "Slice";
        case scRhythmBox::TrackType::Kick:  return "Synth Kick";
        case scRhythmBox::TrackType::Noise: return "Noise";
        case scRhythmBox::TrackType::Snare: return "Synth Snare";
        case scRhythmBox::TrackType::Click: return "Click";
        case scRhythmBox::TrackType::Sub:   return "Sub";
        case scRhythmBox::TrackType::Sample:
        default: return "Sample";
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Constructor / Destructor
// ════════════════════════════════════════════════════════════════════════════

scRhythmBox::scRhythmBox(vector<serverManager*> servers)
    : scNode("Rhythm Box"), allServers(servers)
{
    memset(nameEditBuf, 0, sizeof(nameEditBuf));

    for(int i = 0; i < MAX_TRACKS; i++) {
        waveZoom[i] = 1.0f; waveScroll[i] = 0.0f;
        slicePreviewSynths[i] = nullptr;
        slicePreviewIdx[i]    = -1;
    }

    // Cache the first available server for preview playback
    for(auto* sm : allServers) {
        if(sm && sm->getServer()) {
            previewServer = sm->getServer();
            break;
        }
    }
    browser.setPreviewServer(previewServer);

    // Pre-allocate per-track storage (active tracks are 0..numTracks-1)
    trackBufs.resize(MAX_TRACKS);
    samplePaths.resize(MAX_TRACKS);
    waveformPeaks.resize(MAX_TRACKS);
    currentStep.assign(MAX_TRACKS, 0);
    stepClocks.assign(MAX_TRACKS, scTransportSync::StepClock{});
    syncSpb.assign(MAX_TRACKS, -1);
    syncNs.assign(MAX_TRACKS, -1);
    hardCounters.assign(MAX_TRACKS, 0.0);
    needHard.assign(MAX_TRACKS, true);
}

scRhythmBox::~scRhythmBox() {
    try {
        nodeListeners.unsubscribeAll();
        stopPreview();
        for(int i = 0; i < MAX_TRACKS; i++) stopSlicePreview(i);
        freeAllSamples();

        for(auto& [srv, synths] : trackSynths) {
            for(auto* s : synths) {
                if(s) { s->free(); delete s; }
            }
        }
        trackSynths.clear();
        trackSent.clear();

        for(auto& [srv, buses] : privateBuses) {
            for(auto* b : buses) { if(b) { b->free(); delete b; } }
        }
        privateBuses.clear();

        for(auto& [srv, buses] : stepBuses) {
            for(auto* b : buses) { if(b) { b->free(); delete b; } }
        }
        stepBuses.clear();

        for(auto& [srv, buses] : gateBuses) {
            for(auto* b : buses) { if(b) { b->free(); delete b; } }
        }
        gateBuses.clear();

        for(auto& [srv, mb] : mixBuses) { if(mb) { mb->free(); delete mb; } }
        mixBuses.clear();
        for(auto& item : silentBuffers) if(item.second) { item.second->free(); delete item.second; }
        silentBuffers.clear();
    } catch(const std::exception& e) {
        ofLogError("scRhythmBox") << "Destructor: " << e.what();
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Setup
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::setup() {
    addOnToggle();   // On switch in the node bar (scNode.h)
    // "Mix" is not one of scNode's outputs: it asks for the graph update itself
    listeners.push(nodeOn.newListener([this](bool&){ mixOutParam = mixOutParam; }));
    // Minimal node: Show and outputs; window controls publish on demand.
    addParameter(showWindow.set("Show",  false));
    registerControl(resetSeq.set("Reset", 0, 0, 1));
    registerControl(playSeq.set("Play", false));
    registerControl(numTracksP.set("Tracks", 0, 0, MAX_TRACKS));
    registerControl(currentSlotP.set("Slot", 0, 0, MAX_SLOTS - 1));
    // Keep the legacy name so an old preset's Embed connection still resolves.
    addInspectorParameter(embedInProject.set("Embed", true));
    registerControl(embedInProject, true, false);

    registerControl(masterVolP.set("MasterVol", 1.0f, 0.0f, 2.0f));
    registerControl(globalVolP .set("Vol",        vector<float>{},  {0.0f},   {1.0f}));

    registerControl(globalProbP.set("Prob",       vector<float>{},  {0.0f},   {1.0f}));
    registerControl(globalStepProbSubP.set("StepProb", vector<float>{}, {0.0f}, {1.0f}));

    registerControl(globalCutP.set("Cut",        vector<float>{},  {-1.0f},  {1.0f}));
    registerControl(globalResP .set("Res",        vector<float>{},  {0.0f},   {1.0f}));

    registerControl(globalPanOffsetP.set("Pan",  vector<float>{},  {-1.0f},  {1.0f}));

    registerControl(muteP.set("Mute",   vector<int>{}, {0}, {1}));
    registerControl(soloP.set("Solo",   vector<int>{}, {0}, {1}));

    registerControl(swingP.set("Swing", 0.0f, 0.0f, 0.5f));
    registerControl(speedXP.set("speedX", 1.0f, 0.01f, 16.0f), false);

    registerControl(transposeP .set("Transpose",  vector<float>{},  {-24.0f}, {24.0f}));
    registerControl(globalTransposeP.set("GTranspose", 0.0f, -24.0f, 24.0f));

    addSeparator("Output");
    addOutputParameter(gateOut.set("Gate", vector<int>{}, {0}, {1}));
    // Mix output: a single stereo bus that receives the sum of all tracks.
    // Uses MAX_TRACKS as a sentinel index so getOutputBusIndex can distinguish it.
    addOutputParameter(mixOutParam.set("Mix", nodePort(MAX_TRACKS, this)));

    // Inspector: lock every track's step clock to the global transport.
    // While on, the node's Play / Reset / Stop / BPM are ignored by the synths:
    // transport play/stop and tempo drive them.
    addInspectorParameter(syncToTransportP.set("Sync To Transport", true));
    addTimeSourceParameter(syncToTransportP); // which timeline it follows
    addInspectorParameter(beatOffsetP.set("Beat Offset", 0.0f, -64.0f, 64.0f));

    // ── Slot / track data initialisation ─────────────────────────────────────
    initSlots();

    // ── File browser default location ─────────────────────────────────────────
    {
        std::string dir = ofToDataPath("Supercollider/Samples", true);
        if(!std::filesystem::exists(dir))
            dir = ofFilePath::getUserHomeDir();
        refreshBrowse(dir);
    }

    // ── Parameter listeners ───────────────────────────────────────────────────
    nodeListeners.push(resetSeq.newListener([this](int& v) {
        // A 0→1 rising edge of resetSeq requests a reset. It is sent to SC as an
        // ever-increasing counter on the 'reset' control (HPZ1.kr(reset) > 0 fires
        // on every increment). The old 1-then-0 mirror lost resets whenever both
        // /n_set messages reached scsynth within the same control block.
        // (In Sync To Transport mode the synths ignore it: the transport drives them.)
        const bool rising = (v > 0 && lastResetVal <= 0);
        lastResetVal = v;
        if(rising) sendResetTo(0, numTracks);
    }));

    nodeListeners.push(playSeq.newListener([this](bool& v) {
        // Mirror the playSeq value (false/true) to the SC 'play' arg on every change.
        // The SynthDef uses HPZ1.kr(play) to detect the false→true rising edge and fires
        // a one-shot playTrig that resets the phasor to beginning when starting playback.
        // When play=false, the sequencer stops; when play=true, it starts from step 0.
        lastPlayVal = v;
        for(auto& [srv, synths] : trackSynths)
            for(auto* s : synths) if(s) s->set("play", v ? 1.0f : 0.0f);
    }));

    nodeListeners.push(transposeP.newListener([this](vector<float>& v) {
        float gt = globalTransposeP.get();
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].trackPitch = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalPitch", v[ti] + gt);
        }
    }));
    nodeListeners.push(globalVolP.newListener([this](vector<float>& v) {
        float mv = masterVolP.get();
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].globalVol = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalVol", v[ti] * mv);
        }
    }));
    nodeListeners.push(masterVolP.newListener([this](float& mv) {
        for(int ti = 0; ti < numTracks; ti++)
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalVol", trackConfigs[ti].globalVol * mv);
    }));
    nodeListeners.push(globalProbP.newListener([this](vector<float>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].globalProb = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalProb", v[ti]);
        }
    }));
    nodeListeners.push(muteP.newListener([this](vector<int>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++)
            trackConfigs[ti].muted = (v[ti] != 0);
        updateActiveStates();  // also accounts for solo
    }));
    nodeListeners.push(soloP.newListener([this](vector<int>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++)
            trackConfigs[ti].solo = (v[ti] != 0);
        updateActiveStates();
    }));
    nodeListeners.push(globalTransposeP.newListener([this](float& v) {
        for(int ti = 0; ti < numTracks; ti++) {
            float pitch = trackConfigs[ti].trackPitch + v;
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalPitch", pitch);
        }
    }));
    nodeListeners.push(speedXP.newListener([this](float& /*v*/) {
        if(syncToTransportP.get()) {
            // The step position (transport beat × speed) jumps: re-anchor hard.
            for(int ti = 0; ti < MAX_TRACKS; ti++) needHard[ti] = true;
            follower.requestAnchor();
        } else {
            sendBpmToAll();
        }
    }));
    nodeListeners.push(swingP.newListener([this](float& v) {
        for(auto& [srv, synths] : trackSynths)
            for(auto* s : synths) if(s) s->set("swing", v);
    }));

    nodeListeners.push(globalStepProbSubP.newListener([this](vector<float>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].globalStepProbSub = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalStepProbSub", v[ti]);
        }
    }));
    nodeListeners.push(globalCutP.newListener([this](vector<float>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].globalCut = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalCut", v[ti]);
        }
    }));
    nodeListeners.push(globalPanOffsetP.newListener([this](vector<float>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].globalPanOffset = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalPanOffset", v[ti]);
        }
    }));
    nodeListeners.push(globalResP.newListener([this](vector<float>& v) {
        for(int ti = 0; ti < numTracks && ti < (int)v.size(); ti++) {
            trackConfigs[ti].globalRes = v[ti];
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("globalRes", v[ti]);
        }
    }));

    nodeListeners.push(numTracksP.newListener([this](int& n) {
        setNumTracks(n);
    }));

    nodeListeners.push(syncToTransportP.newListener([this](bool& on) {
        handleSyncChanged(on);
    }));
    nodeListeners.push(beatOffsetP.newListener([this](float& /*v*/) {
        if(!syncToTransportP.get()) return;
        // The position jumps: re-anchor every track hard.
        for(int ti = 0; ti < MAX_TRACKS; ti++) needHard[ti] = true;
        follower.requestAnchor();
    }));

    nodeListeners.push(currentSlotP.newListener([this](int& /*s*/) {
        reloadCurrentSlot();
    }));

    // ── Per-track step-data parameters with auto-send listeners (FM7Drone pattern) ─
    pStepOn      .resize(MAX_TRACKS);
    pStepVol     .resize(MAX_TRACKS);
    pStepProb    .resize(MAX_TRACKS);
    pStepProbGroup.resize(MAX_TRACKS);
    pStepPan     .resize(MAX_TRACKS);
    pStepCut     .resize(MAX_TRACKS);
    pStepRes     .resize(MAX_TRACKS);
    pStepPitch   .resize(MAX_TRACKS);
    pStepReverse .resize(MAX_TRACKS);
    pStepArp     .resize(MAX_TRACKS);
    pStepArpSpeed.resize(MAX_TRACKS);
    pStepSliceStart   .resize(MAX_TRACKS);
    pStepSliceEnd     .resize(MAX_TRACKS);
    pStepSliceOn      .resize(MAX_TRACKS);
    pStepDecayOffset  .resize(MAX_TRACKS);
    pStepShape        .resize(MAX_TRACKS);
    pStepHiRel        .resize(MAX_TRACKS);
    pStepCombPitch    .resize(MAX_TRACKS);
    pStepCombDecay    .resize(MAX_TRACKS);
    pStepDur          .resize(MAX_TRACKS);

    for(int ti = 0; ti < MAX_TRACKS; ti++) {
        vector<float> zeros(MAX_STEPS, 0.0f);
        vector<float> ones (MAX_STEPS, 1.0f);
        vector<int>   izeros(MAX_STEPS, 0);
        pStepOn     [ti].set("stepOn_"     +ofToString(ti), zeros,  zeros,  ones );
        pStepVol    [ti].set("stepVol_"    +ofToString(ti), ones,   zeros,  ones );
        pStepProb   [ti].set("stepProb_"   +ofToString(ti), ones,   zeros,  ones );
        pStepProbGroup[ti].set("stepProbGroup_"+ofToString(ti), izeros, izeros, vector<int>(MAX_STEPS, 99));
        pStepPan    [ti].set("stepPan_"    +ofToString(ti), zeros,  vector<float>(MAX_STEPS,-1.f), ones);
        pStepCut    [ti].set("stepCut_"    +ofToString(ti), zeros,  vector<float>(MAX_STEPS,-1.f), ones);
        pStepRes    [ti].set("stepRes_"    +ofToString(ti), zeros,  zeros,  ones );
        pStepPitch  [ti].set("stepPitch_"  +ofToString(ti), izeros, vector<int>(MAX_STEPS,-12), vector<int>(MAX_STEPS,12));
        pStepReverse [ti].set("stepReverse_" +ofToString(ti), zeros, zeros, ones );
        pStepArp     [ti].set("stepArp_"     +ofToString(ti), zeros, zeros, ones );
        {
            vector<float> fours(MAX_STEPS, 4.0f);
            vector<float> lo(MAX_STEPS, 0.0f);
            vector<float> hi(MAX_STEPS, 127.0f);
            pStepArpSpeed[ti].set("stepArpSpeed_"+ofToString(ti), fours, lo, hi);
        }
        // stepSliceStart / stepSliceEnd / stepSliceOn — slicer mode arrays
        {
            vector<float> lo(MAX_STEPS, 0.0f), hi(MAX_STEPS, 1.0f);
            vector<float> defStart(MAX_STEPS, 0.0f), defEnd(MAX_STEPS, 1.0f);
            vector<float> defOn(MAX_STEPS, 1.0f);
            pStepSliceStart[ti].set("stepSliceStart_"+ofToString(ti), defStart, lo, hi);
            pStepSliceEnd  [ti].set("stepSliceEnd_"  +ofToString(ti), defEnd,   lo, hi);
            pStepSliceOn   [ti].set("stepSliceOn_"   +ofToString(ti), defOn,    lo, hi);
        }
        // stepDecayOffset — per-step envelope decay time offset (-1..1)
        {
            vector<float> lo(MAX_STEPS, -1.0f), hi(MAX_STEPS, 1.0f);
            pStepDecayOffset[ti].set("stepDecayOffset_"+ofToString(ti), zeros, lo, hi);
        }
        pStepShape[ti].set("stepShape_" + ofToString(ti), zeros, zeros,
                           vector<float>(MAX_STEPS, 20.0f));
        pStepHiRel[ti].set("stepHiRel_" + ofToString(ti), vector<float>(MAX_STEPS, 0.725f),
                           vector<float>(MAX_STEPS, 0.01f), vector<float>(MAX_STEPS, 2.0f));
        pStepCombPitch[ti].set("stepCombPitch_" + ofToString(ti), zeros,
                               zeros, vector<float>(MAX_STEPS, 12.0f));
        pStepCombDecay[ti].set("stepCombDecay_" + ofToString(ti), zeros,
                               zeros, vector<float>(MAX_STEPS, 10.0f));
        pStepDur[ti].set("stepDur_" + ofToString(ti), ones, zeros, ones);

        // Listeners: fire synth->set() for every server's synth when value changes.
        // If synth->created==true  → ofxSCSynth::set() sends /n_setn immediately.
        // If synth->created==false → goes to vecArgs → resendStoredArgs on /n_go.
        nodeListeners.push(pStepOn[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepOn", v);
        }));
        nodeListeners.push(pStepVol[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepVol", v);
        }));
        nodeListeners.push(pStepProb[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepProb", v);
        }));
        nodeListeners.push(pStepProbGroup[ti].newListener([this, ti](vector<int>& v){
            vector<float> fv(v.begin(), v.end());
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepProbGroup", fv);
        }));
        nodeListeners.push(pStepPan[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepPan", v);
        }));
        nodeListeners.push(pStepCut[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepCut", v);
        }));
        nodeListeners.push(pStepRes[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepRes", v);
        }));
        nodeListeners.push(pStepPitch[ti].newListener([this, ti](vector<int>& v){
            vector<float> fv(v.begin(), v.end());
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepPitch", fv);
        }));
        nodeListeners.push(pStepReverse[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepReverse", v);
        }));
        nodeListeners.push(pStepArp[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepArp", v);
        }));
        nodeListeners.push(pStepArpSpeed[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepArpSpeed", v);
        }));
        nodeListeners.push(pStepSliceStart[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepSliceStart", v);
        }));
        nodeListeners.push(pStepSliceEnd[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepSliceEnd", v);
        }));
        nodeListeners.push(pStepSliceOn[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepSliceOn", v);
        }));
        nodeListeners.push(pStepDecayOffset[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepDecayOffset", v);
        }));
        nodeListeners.push(pStepShape[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepShape", v);
        }));
        nodeListeners.push(pStepHiRel[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepHiRel", v);
        }));
        nodeListeners.push(pStepCombPitch[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepCombPitch", v);
        }));
        nodeListeners.push(pStepCombDecay[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepCombDecay", v);
        }));
        nodeListeners.push(pStepDur[ti].newListener([this, ti](vector<float>& v){
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti]) synths[ti]->set("stepDur", v);
        }));
    }
    // Snapshots (the shared system): the whole box (tracks, samples, the 8 slots)
    snaps.setupParameters();
    auto snapParam = [this](auto& p) { registerControl(p, false); };
    snapParam(snaps.snapshotP); snapParam(snaps.morphP); snapParam(snaps.morphAP); snapParam(snaps.morphBP);
    snapParam(snaps.morphTimeP); snapParam(snaps.morphBeatsP); snapParam(snaps.morphGlideP);
    snapParam(snaps.morphCurveP); snapParam(snaps.morphSwitchP);
    scSnapshots::Host h;
    h.folder = "RhythmBox"; h.title = "RhythmBox";
    h.capture = [this]() { return captureSnapshot(); };
    h.apply = [this](const ofJson& a, const ofJson& b, float t, bool sw) { applySnapshot(a, b, t, sw); };
    h.factory = [this]() { return factorySnapshots(); };
    h.bpm = [this]() { return effectiveBpm() / speedX(); };   // morph beats follow the tempo, not speedX
    h.paramMenu = [this](const std::string& k) { snapMenu(k); };
    snaps.setup(h);
    initializeTrackControls();
    timeline.setup(this, [this](const std::string& k){ publishSnap(k); },
        [this](const std::string& k){ unpublishSnap(k); }, [this](){
            std::vector<std::string> keys;
            for(const auto& item : snapPublished) keys.push_back(item.first);
            return keys;
        });
}

// ════════════════════════════════════════════════════════════════════════════
// update / draw
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::update(ofEventArgs& /*args*/) {
    timeline.update();
    flushTrackControls();
    if(trackControlsDirty) {
        trackControlsDirty = false;
        trackDirty.fill(0);
        reloadCurrentSlot();
        for(int ti = 0; ti < numTracks; ++ti) sendTypedConfigToAll(ti);
    } else {
        // A cabled or automated track control: only what it touched goes out
        bool any = false;
        for(int ti = 0; ti < numTracks; ++ti) any = any || trackDirty[ti] != 0;
        if(any) {
            syncTrackVectorParams(false);
            for(int ti = 0; ti < numTracks; ++ti) {
                if(trackDirty[ti] & 1) { sendTrackConfigScalars(ti); sendTypedConfigToAll(ti); }
                if(trackDirty[ti] & 2) fireStepParams(ti);
                trackDirty[ti] = 0;
            }
        }
    }
    pullChangedTrackControls();
    snaps.update();
    {   // the snapshot names, to a published Snapshot / Morph A / B dropdown
        const auto& names = snaps.slotNames();
        for(const auto& key : snaps.slotKeys()) { auto it = snapPublished.find(key); if(it != snapPublished.end()) scDropdowns::setNames(it->second, names); }
    }
    // Poll KR buses on the primary server for playhead and gate readback.
    // currentStep only draws the playhead: no step readback with the window closed.
    if(showWindow.get() && !stepBuses.empty()) {
        auto& busList = stepBuses.begin()->second;
        for(int ti = 0; ti < numTracks && ti < (int)busList.size(); ti++) {
            if(!busList[ti]) continue;
            if(!busList[ti]->readValues.empty())
                currentStep[ti] = (int)std::round(busList[ti]->readValues[0]);
            busList[ti]->requestValues();
        }
    }
    if(!gateBuses.empty()) {
        auto& busList = gateBuses.begin()->second;
        auto gv = gateOut.get();
        gv.resize(numTracks, 0);
        for(int ti = 0; ti < numTracks && ti < (int)busList.size(); ti++) {
            if(!busList[ti]) continue;
            if(!busList[ti]->readValues.empty())
                gv[ti] = (int)std::round(busList[ti]->readValues[0]);
            busList[ti]->requestValues();
        }
        // Only on change, as SC BeatTracker does: every set is passed on to
        // each connected node, which used to re-evaluate (and re-send) it
        // every frame even while no gate moved.
        if(gv != gateOut.get()) gateOut.set(gv);
    }

    if(syncToTransportP.get()) updateTransportSync();
}

void scRhythmBox::draw(ofEventArgs& /*args*/) {
    if(showWindow) drawSequencerWindow();
    else browser.stopPreview();
}

// ════════════════════════════════════════════════════════════════════════════
// BPM / activate / deactivate
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::setBpm(float bpm) {
    currentBpm = bpm;
    // In Sync To Transport mode the tempo arrives with the anchors instead.
    if(!isSyncing()) sendBpmToAll();
}

// The track synths on `srv`: running only while the node is activated,
// switched On and heard (scNode::runsOn)
void scRhythmBox::applyRunState(ofxSCServer* srv) {
    const auto it = trackSynths.find(srv);
    if(it == trackSynths.end()) return;
    const bool run = runsOn(srv);
    // Resuming: its clocks stood still, anchored again on the transport
    auto ran = ranOn.emplace(srv, true).first;
    if(run && !ran->second && syncToTransportP.get()) handleSyncChanged(true);
    ran->second = run;
    for(auto* s : it->second) if(s) s->run(run);
}

void scRhythmBox::activate() {
    for(auto& [srv, synths] : trackSynths) applyRunState(srv);
}

void scRhythmBox::deactivate() {
    for(auto& [srv, synths] : trackSynths) applyRunState(srv);
}

// The On switch and Mixer Pro "Mute Pauses Sources" (scNode.h)
void scRhythmBox::applyGraphSuspended(ofxSCServer* srv, bool suspended) {
    setGraphSuspendedFlag(srv, suspended);
    applyRunState(srv);
}

// ════════════════════════════════════════════════════════════════════════════
// scNode interface
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::buildSynth(ofxSCServer* srv) {
    if(!srv) return;
    // Keep the bus stable for the lifetime of this server's graph membership.
    // Reallocating it while voices still write to it can feed a reused bus.
    if(!mixBuses.count(srv) || !mixBuses.at(srv))
        mixBuses[srv] = new ofxSCBus(RATE_AUDIO, 2, srv);
    if(!silentBuffers.count(srv)) {
        auto* silence = new ofxSCBuffer(64, 2, srv);
        if(silence->index >= 0) { silence->alloc(); silentBuffers[srv] = silence; }
        else delete silence;
    }
}

void scRhythmBox::createSynth(ofxSCServer* srv) {
    // Only the graph's buildSynth may establish membership. UI/preset changes
    // must never start voices on an unconnected server (mixOut would be bus 0).
    if(!srv || !mixBuses.count(srv) || !mixBuses.at(srv)) return;
    reloadSamplesForServer(srv);

    // Full rebuild — pre-size all per-server vectors then delegate per track.
    freeServerSynths(srv);
    trackSynths [srv].assign(numTracks, nullptr);
    privateBuses[srv].assign(numTracks, nullptr);
    stepBuses   [srv].assign(numTracks, nullptr);
    gateBuses   [srv].assign(numTracks, nullptr);

    for(int ti = 0; ti < numTracks; ti++)
        createTrackSynth(srv, ti);
}

void scRhythmBox::free(ofxSCServer* srv) {
    freeServerSynths(srv);
    if(silentBuffers.count(srv)) {
        silentBuffers[srv]->free(); delete silentBuffers[srv]; silentBuffers.erase(srv);
    }
    outputBuses.erase(srv);
    trackSynths.erase(srv);
    trackSent.clear();
    privateBuses.erase(srv);
    stepBuses.erase(srv);
    gateBuses.erase(srv);
    syncJoined.erase(srv);
    if(mixBuses.count(srv)) {
        if(mixBuses[srv]) { mixBuses[srv]->free(); delete mixBuses[srv]; }
        mixBuses.erase(srv);
    }
}

void scRhythmBox::setOutputBus(ofxSCServer* srv, int idx, int bus) {
    if(!srv || idx < 0 || idx >= numTracks || bus < 0) return;
    // Free private placeholder bus for this track if it exists
    if(privateBuses.count(srv) && idx < (int)privateBuses[srv].size()
       && privateBuses[srv][idx]) {
        privateBuses[srv][idx]->free();
        delete privateBuses[srv][idx];
        privateBuses[srv][idx] = nullptr;
    }
    outputBuses[srv][idx] = bus;
    if(trackSynths.count(srv) && idx < (int)trackSynths[srv].size()) {
        if(trackSynths[srv][idx])
            trackSynths[srv][idx]->set("out", bus);
    }
}

int scRhythmBox::getOutputBusIndex(ofxSCServer* srv, int idx) {
    if(idx == MAX_TRACKS) {
        if(mixBuses.count(srv) && mixBuses.at(srv))
            return mixBuses.at(srv)->index;
        return -1;
    }
    if(outputBuses.count(srv) && outputBuses[srv].count(idx))
        return outputBuses[srv][idx];
    return -1;
}

void scRhythmBox::moveSynthBefore(ofxSCServer* srv, int nodeID) {
    if(!trackSynths.count(srv)) return;
    auto& synths = trackSynths[srv];
    for(int ti = 0; ti < (int)synths.size(); ti++) {
        auto* s = synths[ti];
        if(!s) continue;
        // Track parameters, step arrays and buffers reach the synths as they
        // change (and on slot / preset recall): only the bus wiring is sent
        // again (see scBusResend.h). This used to resend ~45 controls and
        // every step array per track for each cable change in the patch.
        if(ti < numTracks && mixBuses.count(srv) && mixBuses.at(srv))
            s->set("mixOut", (float)mixBuses.at(srv)->index);
        s->moveBefore(nodeID);
    }
}

int scRhythmBox::getLastSynthID(ofxSCServer* srv) {
    if(!trackSynths.count(srv)) return -1;
    // Return the last active track's synth ID (tail of the chain)
    for(int ti = numTracks - 1; ti >= 0; ti--)
        if(ti < (int)trackSynths[srv].size() && trackSynths[srv][ti])
            return trackSynths[srv][ti]->nodeID;
    return -1;
}

// ════════════════════════════════════════════════════════════════════════════
// Synth helpers
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::createTrackSynth(ofxSCServer* srv, int ti) {
    if(!srv || ti < 0 || ti >= numTracks || !mixBuses.count(srv) || !mixBuses.at(srv)) return;

    // Ensure per-server vectors are large enough for this track index
    auto ensureSize = [&](auto& m, auto* nullVal) {
        if(!m.count(srv)) m[srv].assign(ti + 1, nullVal);
        else if(ti >= (int)m[srv].size()) m[srv].resize(ti + 1, nullVal);
    };
    ensureSize(trackSynths,  (ofxSCSynth*)nullptr);
    ensureSize(privateBuses, (ofxSCBus*)nullptr);
    ensureSize(stepBuses,    (ofxSCBus*)nullptr);
    ensureSize(gateBuses,    (ofxSCBus*)nullptr);

    // Free any existing synth at this slot
    if(trackSynths[srv][ti]) {
        trackSent.erase(trackSynths[srv][ti]);
        trackSynths[srv][ti]->free();
        delete trackSynths[srv][ti];
        trackSynths[srv][ti] = nullptr;
    }

    const TrackData&   td = track(ti);
    const TrackConfig& tc = trackConfig(ti);
    int bufnum = getBufnum(ti, srv);
    if(bufnum < 0 && (tc.type == TrackType::Sample || tc.type == TrackType::Slice)) return;

    auto* s = new ofxSCSynth(rhythmBoxSynthName(tc.type), srv);
    trackSent.erase(s);   // a fresh synth: nothing sent yet (the address may be reused)
    trackSynths[srv][ti] = s;
    syncJoined[srv].resize(MAX_TRACKS, false);
    syncJoined[srv][ti] = false;

    // Set timing and sample parameters
    s->set("bpm",           effectiveBpm());
    s->set("numBeats",      (float)tc.numBeats);
    s->set("stepsPerBeat",  (float)tc.stepsPerBeat);
    s->set("shift",         (float)td.shift);
    s->set("swing",         swingP.get());
    s->set("numSteps",      (float)tc.getNumSteps());
    s->set("globalPitch",   tc.trackPitch + globalTransposeP.get());
    s->set("globalVol",     tc.globalVol * masterVolP.get());
    s->set("globalProb",    tc.globalProb);
    s->set("sequenceProb",  tc.sequenceProb);
    s->set("bufnum",        bufnum);
    // Current reset counter value: a new synth must not see a change at start.
    s->set("reset",         resetCounter);
    s->set("play",          playSeq.get() ? 1.0f : 0.0f);
    if(syncToTransportP.get()) {
        // Hold (run=0) until the next anchor, which positions this track at the
        // current transport position (hard anchor: it joins without a re-reset
        // of the other tracks).
        s->set("sync",       1.0f);
        s->set("run",        0.0f);
        s->set("anchorId",   0.0f);
        s->set("anchorHard", 0.0f);
        s->set("anchorPos",  0.0f);
        s->set("anchorFire", 0.0f);
        stepClocks[ti].reset();
        needHard[ti] = true;
        follower.requestAnchor();
    }
    s->set("active",        (getActive() && !tc.muted) ? 1.0f : 0.0f);
    s->set("mono",          tc.monoMode      ? 1.0f : 0.0f);
    s->set("volLatch",      tc.volLatch       ? 1.0f : 0.0f);
    s->set("inPoint",       tc.inPoint);
    s->set("outPoint",      tc.outPoint);
    s->set("loopSample",    tc.loopEnabled   ? 1.0f : 0.0f);
    s->set("fixDuration",   tc.fixDuration   ? 1.0f : 0.0f);
    s->set("durationBeats", tc.durationBeats);
    s->set("envEnabled",    tc.envEnabled    ? 1.0f : 0.0f);
    s->set("envAttack",     tc.envAttack);
    s->set("envHoldSteps",  (float)tc.envHoldSteps);
    s->set("envDecay",      tc.envDecay);
    s->set("envSustain",    tc.envSustain);
    s->set("envRelease",    tc.envRelease);
    s->set("envCurveA",     tc.envCurveA);
    s->set("envCurveD",     tc.envCurveD);
    s->set("decayRange",    tc.decayRange);
    s->set("durFade",       tc.durFade);
    s->set("durCurve",      tc.durCurve);
    s->set("lfoEnabled",    tc.lfoEnabled    ? 1.0f : 0.0f);
    s->set("lfoRate",       tc.lfoRate);
    s->set("lfoDepth",      tc.lfoDepth);
    s->set("lfoShape",      (float)tc.lfoShape);
    s->set("lfoPhase",      tc.lfoPhase);
    s->set("lfoPulseWidth", tc.lfoPulseWidth);
    s->set("slicerMode",    tc.type == TrackType::Slice ? 1.0f : 0.0f);
    s->set("sliceFit",      tc.sliceFit     ? 1.0f : 0.0f);
    s->set("eqEnabled",     tc.eqEnabled   ? 1.0f : 0.0f);
    s->set("eqHPFreq",      tc.eqHPFreq);
    s->set("eqHPRq",        1.0f / std::max(tc.eqHPQ,    0.01f));
    s->set("eqPeakFreq",    tc.eqPeakFreq);
    s->set("eqPeakGain",    tc.eqPeakGain);
    s->set("eqPeakRq",      1.0f / std::max(tc.eqPeakQ,  0.01f));
    s->set("eqLPFreq",      tc.eqLPFreq);
    s->set("eqLPRq",        1.0f / std::max(tc.eqLPQ,    0.01f));
    s->set("arpEnabled",       td.arpEnabled       ? 1.0f : 0.0f);
    s->set("arpInterval",      td.arpInterval);
    s->set("arpModulo",        (float)td.arpModulo);
    s->set("arpGateWidth",     td.arpGateWidth);
    s->set("arpSpeedMode",     (float)td.arpSpeedMode);
    s->set("globalArpEnabled", td.globalArpEnabled ? 1.0f : 0.0f);
    s->set("globalArpSpeed",   td.globalArpSpeed);
    s->set("globalStepProbSub", tc.globalStepProbSub);
    s->set("globalCut",         tc.globalCut);
    s->set("globalPanOffset",   tc.globalPanOffset);
    s->set("globalRes",         tc.globalRes);
    s->set("clickCombOctave",   (float)tc.clickCombOctave);
    s->set("filterMode",        (float)tc.filterMode);
    s->set("filterRandom",      tc.filterRandom ? 1.0f : 0.0f);
    s->set("filterRandomRange", tc.filterRandomRange);
    s->set("kickWaveType",      (float)tc.kickWaveType);
    s->set("kickStartNote",     tc.kickStartNote);
    s->set("kickEndNote",       tc.kickEndNote);
    s->set("kickPitchAttack",   tc.kickPitchAttack);
    s->set("kickPitchDecay",    tc.kickPitchDecay);
    s->set("kickPitchCurve",    tc.kickPitchCurve);
    s->set("kickPMPitch",       tc.kickPMPitch);
    s->set("kickPMIndex",       tc.kickPMIndex);
    s->set("subHarm",           tc.subHarm);
    s->set("subFMRatio",        tc.subFMRatio);
    s->set("subFMIndex",        tc.subFMIndex);
    s->set("subFMDecay",        tc.subFMDecay);
    s->set("noiseType",         (float)tc.noiseType);
    s->set("noiseDensity",      tc.noiseDensity);
    s->set("snareToneNote",     tc.snareToneNote);
    s->set("snareToneDecay",    tc.snareToneDecay);
    s->set("snareToneLevel",    tc.snareToneLevel);
    s->set("snareNoiseFreq",    tc.snareNoiseFreq);
    s->set("snareNoiseLevel",   tc.snareNoiseLevel);

    // ── Audio output bus ────────────────────────────────────────────────────
    // If the graph manager has already assigned a bus (setOutputBus was called
    // before createSynth for this track), use it directly.
    // Otherwise allocate a private internal audio bus so audio NEVER leaks to
    // hardware bus 0 while the output port is unconnected.
    if(outputBuses.count(srv) && outputBuses[srv].count(ti)) {
        s->set("out", outputBuses[srv].at(ti));
    } else {
        // Free any stale private bus for this slot
        if(privateBuses.count(srv) && ti < (int)privateBuses[srv].size()
           && privateBuses[srv][ti]) {
            privateBuses[srv][ti]->free();
            delete privateBuses[srv][ti];
            privateBuses[srv][ti] = nullptr;
        }
        auto* pb = new ofxSCBus(RATE_AUDIO, 2, srv);
        if(!privateBuses.count(srv)) privateBuses[srv].assign(1, nullptr);
        privateBuses[srv][ti] = pb;
        s->set("out", pb->index);
    }

    // ── Mix output bus (shared across all tracks on this server) ───────────
    if(mixBuses.count(srv) && mixBuses.at(srv))
        s->set("mixOut", (float)mixBuses.at(srv)->index);

    // ── KR step-readback bus (for playhead indicator) ───────────────────────
    if(stepBuses.count(srv) && ti < (int)stepBuses[srv].size() && stepBuses[srv][ti]) {
        stepBuses[srv][ti]->free();
        delete stepBuses[srv][ti];
    }
    if(!stepBuses.count(srv)) stepBuses[srv].assign(1, nullptr);
    auto* sb = new ofxSCBus(RATE_CONTROL, 1, srv);
    stepBuses[srv][ti] = sb;
    s->set("stepBus", sb->index);

    if(gateBuses.count(srv) && ti < (int)gateBuses[srv].size() && gateBuses[srv][ti]) {
        gateBuses[srv][ti]->free();
        delete gateBuses[srv][ti];
    }
    if(!gateBuses.count(srv)) gateBuses[srv].assign(1, nullptr);
    auto* gb = new ofxSCBus(RATE_CONTROL, 1, srv);
    gateBuses[srv][ti] = gb;
    s->set("gateBus", gb->index);

    // Add to head of default group so reverse-iteration ordering is correct
    // (same as scFM7Drone — serverManager iterates newNodesList in reverse
    // and relies on addToHead so sources end up before outputs in SC).
    s->createAndRun(0, 1, runsOn(srv));

    // Queue step arrays via the pStep* ofParameter listeners.
    // At this point s->created is still false (/n_go hasn't arrived yet), so
    // the synth->set(name, vector) calls inside the listeners land in vecArgs
    // rather than firing /n_setn immediately.  When SC confirms the node (/n_go),
    // ofxSCNode::feedbackListener sets created=true and calls resendStoredArgs(),
    // which sends a single /n_set message containing all the queued arrays — the
    // same mechanism scPolyMixer and scFM7Drone rely on.
    fireStepParams(ti);
}

void scRhythmBox::sendTypedConfigToAll(int ti) {
    if(ti < 0 || ti >= numTracks) return;
    const TrackConfig& tc = trackConfig(ti);
    for(auto& [srv, synths] : trackSynths) {
        if(ti >= (int)synths.size() || !synths[ti]) continue;
        auto* s = synths[ti];
        scSynthControlBatch updates(s,srv,&trackSent[s]);
        updates.set("envSustain", tc.envSustain); updates.set("envRelease", tc.envRelease);
        updates.set("filterMode", (float)tc.filterMode);
        updates.set("filterRandom", tc.filterRandom ? 1.0f : 0.0f);
        updates.set("filterRandomRange", tc.filterRandomRange);
        updates.set("kickWaveType", (float)tc.kickWaveType);
        updates.set("kickStartNote", tc.kickStartNote); updates.set("kickEndNote", tc.kickEndNote);
        updates.set("kickPitchAttack", tc.kickPitchAttack); updates.set("kickPitchDecay", tc.kickPitchDecay);
        updates.set("kickPitchCurve", tc.kickPitchCurve); updates.set("kickPMPitch", tc.kickPMPitch);
        updates.set("kickPMIndex", tc.kickPMIndex);
        updates.set("subHarm", tc.subHarm);
        updates.set("subFMRatio", tc.subFMRatio); updates.set("subFMIndex", tc.subFMIndex);
        updates.set("subFMDecay", tc.subFMDecay);
        updates.set("noiseType", (float)tc.noiseType); updates.set("noiseDensity", tc.noiseDensity);
        updates.set("snareToneNote", tc.snareToneNote); updates.set("snareToneDecay", tc.snareToneDecay);
        updates.set("snareToneLevel", tc.snareToneLevel); updates.set("snareNoiseFreq", tc.snareNoiseFreq);
        updates.set("snareNoiseLevel", tc.snareNoiseLevel);
        updates.set("clickCombOctave", (float)tc.clickCombOctave);
        updates.send();
    }
}

void scRhythmBox::freeServerSynths(ofxSCServer* srv) {
    // Free synths
    if(trackSynths.count(srv)) {
        for(auto* s : trackSynths[srv]) { if(s) { s->free(); delete s; } }
        trackSynths[srv].clear();
    }
    // Free private audio buses
    if(privateBuses.count(srv)) {
        for(auto* b : privateBuses[srv]) { if(b) { b->free(); delete b; } }
        privateBuses[srv].clear();
    }
    if(stepBuses.count(srv)) {
        for(auto* b : stepBuses[srv]) { if(b) { b->free(); delete b; } }
        stepBuses[srv].clear();
    }
    if(gateBuses.count(srv)) {
        for(auto* b : gateBuses[srv]) { if(b) { b->free(); delete b; } }
        gateBuses[srv].clear();
    }
}


void scRhythmBox::sendStepDataToAll(int ti) {
    fireStepParams(ti);
}

void scRhythmBox::fireStepParams(int ti) {
    if(ti >= MAX_TRACKS) return;
    const TrackData&   td = track(ti);
    const TrackConfig& tc = trackConfig(ti);
    int n = tc.getNumSteps();

    vector<float> on      (MAX_STEPS, 0.f), vol     (MAX_STEPS, 1.f),
                  prob    (MAX_STEPS, 1.f), probGroup(MAX_STEPS, 0.f), pan     (MAX_STEPS, 0.f),
                  cut     (MAX_STEPS, 0.f), res     (MAX_STEPS, 0.f),
                  rev     (MAX_STEPS, 0.f),
                  arp      (MAX_STEPS, 0.f), arpSpeed (MAX_STEPS, 4.0f),
                  shape    (MAX_STEPS, 0.f), hiRel(MAX_STEPS, 0.725f),
                  combPitch(MAX_STEPS, 0.f), combDecay(MAX_STEPS, 0.f),
                  stepDur(MAX_STEPS, 1.f);
    vector<int>   pitch(MAX_STEPS, 0);

    for(int i = 0; i < n; i++) {
        on      [i] = (i < (int)td.stepOn.size()      && td.stepOn[i])      ? 1.f : 0.f;
        vol     [i] = (i < (int)td.stepVol.size())     ? td.stepVol[i]     : 1.f;
        prob    [i] = (i < (int)td.stepProb.size())    ? td.stepProb[i]    : 1.f;
        probGroup[i]= (i < (int)td.stepProbGroup.size()) ? (float)td.stepProbGroup[i] : 0.f;
        pan     [i] = (i < (int)td.stepPan.size())     ? td.stepPan[i]     : 0.f;
        cut     [i] = (i < (int)td.stepCut.size())     ? td.stepCut[i]     : 0.f;
        res     [i] = (i < (int)td.stepRes.size())     ? td.stepRes[i]     : 0.f;
        pitch   [i] = (i < (int)td.stepPitch.size())   ? td.stepPitch[i]   : 0;
        rev     [i] = (i < (int)td.stepReverse.size()  && td.stepReverse[i])  ? 1.f : 0.f;
        arp     [i] = (i < (int)td.stepArp.size()       && td.stepArp[i])    ? 1.f : 0.f;
        arpSpeed[i] = (i < (int)td.stepArpSpeed.size())  ? td.stepArpSpeed[i] : 4.0f;
        shape[i]   = (i < (int)td.stepShape.size()) ? td.stepShape[i] : 0.0f;
        hiRel[i]   = (i < (int)td.stepHiRel.size()) ? td.stepHiRel[i] : 0.725f;
        combPitch[i] = (i < (int)td.stepCombPitch.size()) ? td.stepCombPitch[i] : 0.0f;
        combDecay[i] = (i < (int)td.stepCombDecay.size()) ? td.stepCombDecay[i] : 0.0f;
        stepDur[i] = (i < (int)td.stepDur.size()) ? td.stepDur[i] : 1.0f;
    }

    pStepOn      [ti].set(on);
    pStepVol     [ti].set(vol);
    pStepProb    [ti].set(prob);
    pStepProbGroup[ti].set(vector<int>(probGroup.begin(), probGroup.end()));
    pStepPan     [ti].set(pan);
    pStepCut     [ti].set(cut);
    pStepRes     [ti].set(res);
    pStepPitch   [ti].set(pitch);
    pStepReverse [ti].set(rev);
    pStepArp     [ti].set(arp);
    pStepArpSpeed[ti].set(arpSpeed);
    pStepShape[ti].set(shape);
    pStepHiRel[ti].set(hiRel);
    pStepCombPitch[ti].set(combPitch);
    pStepCombDecay[ti].set(combDecay);
    pStepDur[ti].set(stepDur);

    // Decay offset array (per-step envelope decay time modulation)
    std::vector<float> decayOffset(MAX_STEPS, 0.0f);
    for(int i = 0; i < n; i++) {
        decayOffset[i] = (i < (int)td.stepDecayOffset.size()) ? td.stepDecayOffset[i] : 0.0f;
    }
    pStepDecayOffset[ti].set(decayOffset);

    // Slice arrays (slicer mode: which slice start/end normalised 0..1 plays at each step)
    if(tc.type == TrackType::Slice) {
        std::vector<float> sliceStarts, sliceEnds;
        computeSliceArrays(ti, sliceStarts, sliceEnds);
        pStepSliceStart[ti].set(sliceStarts);
        pStepSliceEnd  [ti].set(sliceEnds);
        // stepSliceOn — per-step silence flag (1=play, 0=silence), independent of stepOn
        std::vector<float> sliceOn(MAX_STEPS, 1.0f);
        for(int i = 0; i < n && i < (int)td.stepSliceOn.size(); i++)
            sliceOn[i] = td.stepSliceOn[i] ? 1.0f : 0.0f;
        pStepSliceOn[ti].set(sliceOn);
    }
}


void scRhythmBox::setNumTracks(int n, TrackType newTrackType) {
    n = ofClamp(n, 0, MAX_TRACKS);
    int old = numTracks;
    if(n == old) return;
    numTracks = n;

    // ── Resize slot track arrays (all slots) ─────────────────────────────────
    for(auto& slot : slots) {
        int oldSize = (int)slot.tracks.size();
        slot.tracks.resize(n);
        for(int ti = oldSize; ti < n; ti++)
            slot.tracks[ti].resizeSteps();
    }
    // ── Resize track configs ──────────────────────────────────────────────────
    trackConfigs.resize(n);
    if(n > old) {
        for(int ti = old; ti < n; ti++) {
            trackConfigs[ti] = TrackConfig{};
            trackConfigs[ti].type = newTrackType;
            trackConfigs[ti].slicerMode = (newTrackType == TrackType::Slice);
            trackConfigs[ti].name = "Track " + ofToString(ti + 1);
        }
    }
    currentStep.resize(n, 0);

    // ── Resize vector parameters ─────────────────────────────────────────────
    {
        auto tv  = transposeP        .get(); tv .resize(n, 0.0f); transposeP        .set(tv);
        auto vv  = globalVolP        .get(); vv .resize(n, 1.0f); globalVolP        .set(vv);
        auto pv  = globalProbP       .get(); pv .resize(n, 1.0f); globalProbP       .set(pv);
        auto mv  = muteP             .get(); mv .resize(n, 0);    muteP             .set(mv);
        auto sv  = soloP             .get(); sv .resize(n, 0);    soloP             .set(sv);
        auto sps = globalStepProbSubP.get(); sps.resize(n, 1.0f); globalStepProbSubP.set(sps);
        auto gc  = globalCutP        .get(); gc .resize(n, 0.0f); globalCutP        .set(gc);
        auto gp  = globalPanOffsetP  .get(); gp .resize(n, 0.0f); globalPanOffsetP  .set(gp);
        auto grp = globalResP        .get(); grp.resize(n, 0.0f); globalResP        .set(grp);
    }

    // ── Output port management ────────────────────────────────────────────────
    if(n > old) {
        for(int ti = old; ti < n; ti++)
            scNode::addOutput("Out " + ofToString(ti + 1));
    } else {
        for(int ti = old - 1; ti >= n; ti--)
            scNode::removeOutput(ti);

        // A removed output may have had a graph-assigned bus. Do not reuse that
        // stale route if a new track is later added at the same index.
        for(auto& [srv, buses] : outputBuses)
            for(int ti = n; ti < old; ++ti)
                buses.erase(ti);
    }

    // ── Synth management (skip during preset loading) ─────────────────────────
    if(!ofxOceanodeShared::isPresetLoading()) {
        if(n > old) {
            for(int ti = old; ti < n; ti++)
                snprintf(nameEditBuf[ti], 64, "%s", trackConfigs[ti].name.c_str());

            // Create only the new track synths.  Each new synth's Phasor.kr clock
            // starts at phase 0 (resetPos=0 in the SynthDef).  To align the already-
            // running synths with this phase, fire a reset pulse on them: their Phasors
            // jump back to 0 in the same SC bundle, so all tracks step together.
            // (We intentionally skip the new synths here: they haven't received /n_go
            // yet so set() would land in vecArgs as a scalar, potentially overwriting
            // the default reset=0 and silencing the HPZ1 rising-edge on startup.)
            for(auto* srv : activeGraphServers())
                for(int ti = old; ti < n; ti++) createTrackSynth(srv, ti);
            // Reset already-running synths so their Phasors align to 0.
            // Only touches ti < old — those synths have been live long enough
            // to have received /n_go, so set() sends /n_setn immediately.
            // In Sync To Transport mode nothing is reset: the new tracks join at
            // the current transport position (createTrackSynth asked for an anchor).
            if(!isSyncing())
                sendResetTo(0, old);
        } else {
            for(int ti = old - 1; ti >= n; ti--) {
                // Free synths
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti]) {
                        synths[ti]->free(); delete synths[ti]; synths[ti] = nullptr;
                    }
                // Free KR buses
                for(auto& [srv, buses] : stepBuses)
                    if(ti < (int)buses.size() && buses[ti])
                        { buses[ti]->free(); delete buses[ti]; buses[ti] = nullptr; }
                for(auto& [srv, buses] : gateBuses)
                    if(ti < (int)buses.size() && buses[ti])
                        { buses[ti]->free(); delete buses[ti]; buses[ti] = nullptr; }
                for(auto& [srv, buses] : privateBuses)
                    if(ti < (int)buses.size() && buses[ti])
                        { buses[ti]->free(); delete buses[ti]; buses[ti] = nullptr; }
                freeSampleForTrack(ti);
            }
        }
    }
}

void scRhythmBox::addTrack(TrackType type) {
    if(numTracks >= MAX_TRACKS) return;
    const int ti = numTracks;
    setNumTracks(numTracks + 1, type);
    TrackConfig& tc = trackConfig(ti);
    tc.name = std::string(rhythmBoxTrackTypeName(type)) + " " + ofToString(ti + 1);
    snprintf(nameEditBuf[ti], sizeof(nameEditBuf[ti]), "%s", tc.name.c_str());
    if(type == TrackType::Slice) initSlicePoints(ti);
    if(type == TrackType::Sub) {
        // A plain held note: Peak = End means no slide until From is moved.
        tc.kickEndNote = tc.kickStartNote = 33.0f;   // A1, 55 Hz
        tc.kickPitchAttack = 0.0001f;
        tc.kickPitchDecay  = 0.06f;
        tc.kickPitchCurve  = -4.0f;
        tc.envAttack    = 0.003f;
        tc.envHoldSteps = 1;
        tc.envDecay     = 0.3f;
        tc.envCurveD    = -4.0f;
        sendTrackConfigScalars(ti);
        sendTypedConfigToAll(ti);
    }
    numTracksP.set(numTracks);
}

void scRhythmBox::removeTrack(int trackIndex) {
    if(trackIndex < 0 || trackIndex >= numTracks) return;

    // Preview synths are indexed by track position and cannot be moved safely.
    // Stop affected previews before compacting the track arrays.
    for(int i = trackIndex; i < numTracks; ++i)
        stopSlicePreview(i);

    // Move the selected track to the tail so the existing shrink path can free
    // its synth, buses, sample and output port without leaving index holes.
    for(int i = trackIndex; i < numTracks - 1; ++i)
        swapTracks(i, i + 1);

    setNumTracks(numTracks - 1);
    numTracksP.set(numTracks);
    reloadCurrentSlot();
}

void scRhythmBox::sendBpmToAll() {
    const float bpm = effectiveBpm();
    for(auto& [srv, synths] : trackSynths)
        for(auto* s : synths)
            if(s) s->set("bpm", bpm);
}

void scRhythmBox::sendResetTo(int firstTrack, int endTrack) {
    // One increment per reset request; the SynthDef fires on every increment,
    // so two requests landing in the same control block still reset (once).
    resetCounter += 1.0;
    for(auto& [srv, synths] : trackSynths)
        for(int ti = std::max(0, firstTrack); ti < endTrack && ti < (int)synths.size(); ti++)
            if(synths[ti]) synths[ti]->set("reset", resetCounter);
}

bool scRhythmBox::isSyncing() const {
    return syncToTransportP.get();
}

float scRhythmBox::speedX() const {
    return std::max(0.01f, speedXP.get());
}

float scRhythmBox::effectiveBpm() const {
    return (syncToTransportP.get() ? syncBpm : currentBpm) * speedX();
}

void scRhythmBox::updateActiveStates() {
    bool anySolo = false;
    for(int j = 0; j < numTracks; j++)
        if(trackConfigs[j].solo) { anySolo = true; break; }
    for(int j = 0; j < numTracks; j++) {
        bool active = getActive()
                      && !trackConfigs[j].muted
                      && !(anySolo && !trackConfigs[j].solo);
        for(auto& [srv, synths] : trackSynths)
            if(j < (int)synths.size() && synths[j])
                synths[j]->set("active", active ? 1.0f : 0.0f);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Track / slot data management
// ════════════════════════════════════════════════════════════════════════════

scRhythmBox::TrackData& scRhythmBox::track(int ti) {
    int slot = currentSlotP.get();
    return slots[slot].tracks[ti];
}

const scRhythmBox::TrackData& scRhythmBox::track(int ti) const {
    int slot = currentSlotP.get();
    return slots[slot].tracks[ti];
}

scRhythmBox::TrackConfig& scRhythmBox::trackConfig(int ti) {
    return trackConfigs[ti];
}

const scRhythmBox::TrackConfig& scRhythmBox::trackConfig(int ti) const {
    return trackConfigs[ti];
}

void scRhythmBox::initSlicePoints(int ti) {
    TrackConfig& tc = trackConfigs[ti];
    int ns = tc.getNumSteps();
    tc.slicePoints.resize(ns + 1);
    float span = tc.outPoint - tc.inPoint;
    for(int k = 0; k <= ns; k++)
        tc.slicePoints[k] = tc.inPoint + span * (float)k / (float)std::max(ns, 1);
}

void scRhythmBox::computeSliceArrays(int ti,
                                           std::vector<float>& starts,
                                           std::vector<float>& ends) const {
    const TrackConfig& tc = trackConfig(ti);
    const TrackData&   td = track(ti);
    int ns = tc.getNumSteps();
    starts.assign(MAX_STEPS, 0.0f);
    ends.assign(MAX_STEPS, 1.0f);

    if((int)tc.slicePoints.size() != ns + 1) {
        // Fallback uniform (slicePoints not yet initialized)
        float span = tc.outPoint - tc.inPoint;
        for(int si = 0; si < ns; si++) {
            starts[si] = tc.inPoint + span * (float)si       / (float)std::max(ns, 1);
            ends[si]   = tc.inPoint + span * (float)(si + 1) / (float)std::max(ns, 1);
        }
        return;
    }

    for(int si = 0; si < ns; si++) {
        int sliceIdx = (si < (int)td.stepSlice.size()) ? td.stepSlice[si] : si;
        sliceIdx = std::max(0, std::min(sliceIdx, ns - 1));
        starts[si] = tc.slicePoints[sliceIdx];
        ends[si]   = tc.slicePoints[sliceIdx + 1];
    }
}

void scRhythmBox::initSlots() {
    // Start from genuinely fresh defaults. resize() alone retained values in
    // existing elements, so fields absent from an older preset could leak in
    // from the preset/typed track that happened to be loaded before it.
    trackConfigs.assign(MAX_TRACKS, TrackConfig{});
    for(int ti = 0; ti < MAX_TRACKS; ti++)
        trackConfigs[ti].name = "Track " + ofToString(ti + 1);

    // Initialise per-slot step/shift data
    slots.assign(MAX_SLOTS, SlotData{});
    for(int s = 0; s < MAX_SLOTS; s++) {
        slots[s].tracks.resize(numTracks);
        for(int ti = 0; ti < numTracks; ti++)
            slots[s].tracks[ti].resizeSteps();
    }
}

void scRhythmBox::syncTrackVectorParams(bool force) {
    // The per-track node vectors from the track configs (their listeners send to SC)
    auto tv  = transposeP        .get(); auto vv  = globalVolP        .get();
    auto pv  = globalProbP       .get(); auto mv  = muteP             .get();
    auto sv  = soloP             .get(); auto sps = globalStepProbSubP.get();
    auto gc  = globalCutP        .get(); auto gp  = globalPanOffsetP  .get();
    auto grp = globalResP        .get();
    tv .resize(numTracks, 0.0f);  vv .resize(numTracks, 1.0f);
    pv .resize(numTracks, 1.0f);  mv .resize(numTracks, 0);
    sv .resize(numTracks, 0);     sps.resize(numTracks, 0.0f);
    gc .resize(numTracks, 0.0f);  gp .resize(numTracks, 0.0f);
    grp.resize(numTracks, 0.0f);
    for(int ti = 0; ti < numTracks; ti++) {
        tv [ti] = trackConfigs[ti].trackPitch;
        vv [ti] = trackConfigs[ti].globalVol;
        pv [ti] = trackConfigs[ti].globalProb;
        mv [ti] = trackConfigs[ti].muted ? 1 : 0;
        sv [ti] = trackConfigs[ti].solo  ? 1 : 0;
        sps[ti] = trackConfigs[ti].globalStepProbSub;
        gc [ti] = trackConfigs[ti].globalCut;
        gp [ti] = trackConfigs[ti].globalPanOffset;
        grp[ti] = trackConfigs[ti].globalRes;
    }
    if(force || transposeP.get() != tv) transposeP.set(tv);
    if(force || globalVolP.get() != vv) globalVolP.set(vv);
    if(force || globalProbP.get() != pv) globalProbP.set(pv);
    if(force || muteP.get() != mv) muteP.set(mv);   // fires listener → sets active on SC synths
    if(force || soloP.get() != sv) soloP.set(sv);   // fires listener → updateActiveStates
    if(force || globalStepProbSubP.get() != sps) globalStepProbSubP.set(sps);
    if(force || globalCutP.get() != gc) globalCutP.set(gc);
    if(force || globalPanOffsetP.get() != gp) globalPanOffsetP.set(gp);
    if(force || globalResP.get() != grp) globalResP.set(grp);
}

void scRhythmBox::sendTrackConfigScalars(int ti) {
    if(ti < 0 || ti >= numTracks) return;
    for(auto& [srv, synths] : trackSynths) {
        {
            if(ti >= (int)synths.size()) continue;
            auto* s = synths[ti];
            if(!s) continue;
            scSynthControlBatch c(s, srv, &trackSent[s]);   // only what changed
            const TrackData&   tdi = track(ti);
            const TrackConfig& tci = trackConfigs[ti];
            c.set("shift",         (float)tdi.shift);
            c.set("numBeats",      (float)tci.numBeats);
            c.set("stepsPerBeat",  (float)tci.stepsPerBeat);
            c.set("numSteps",      (float)tci.getNumSteps());
            c.set("swing",         swingP.get());
            c.set("mono",          tci.monoMode      ? 1.0f : 0.0f);
            c.set("volLatch",      tci.volLatch       ? 1.0f : 0.0f);
            c.set("inPoint",       tci.inPoint);
            c.set("outPoint",      tci.outPoint);
            c.set("loopSample",    tci.loopEnabled   ? 1.0f : 0.0f);
            c.set("fixDuration",   tci.fixDuration   ? 1.0f : 0.0f);
            c.set("durationBeats", tci.durationBeats);
            c.set("envEnabled",    tci.envEnabled    ? 1.0f : 0.0f);
            c.set("envAttack",     tci.envAttack);
            c.set("envHoldSteps",  (float)tci.envHoldSteps);
            c.set("envDecay",      tci.envDecay);
            c.set("envSustain",    tci.envSustain);
            c.set("envRelease",    tci.envRelease);
            c.set("envCurveA",     tci.envCurveA);
            c.set("envCurveD",     tci.envCurveD);
            c.set("durFade",       tci.durFade);
            c.set("durCurve",      tci.durCurve);
            c.set("lfoEnabled",    tci.lfoEnabled    ? 1.0f : 0.0f);
            c.set("lfoRate",       tci.lfoRate);
            c.set("lfoDepth",      tci.lfoDepth);
            c.set("lfoShape",      (float)tci.lfoShape);
            c.set("lfoPhase",      tci.lfoPhase);
            c.set("lfoPulseWidth", tci.lfoPulseWidth);
            c.set("slicerMode",    tci.type == TrackType::Slice ? 1.0f : 0.0f);
            c.set("sliceFit",      tci.sliceFit     ? 1.0f : 0.0f);
            c.set("eqEnabled",     tci.eqEnabled   ? 1.0f : 0.0f);
            c.set("eqHPFreq",      tci.eqHPFreq);
            c.set("eqHPRq",        1.0f / std::max(tci.eqHPQ,   0.01f));
            c.set("eqPeakFreq",    tci.eqPeakFreq);
            c.set("eqPeakGain",    tci.eqPeakGain);
            c.set("eqPeakRq",      1.0f / std::max(tci.eqPeakQ, 0.01f));
            c.set("eqLPFreq",      tci.eqLPFreq);
            c.set("eqLPRq",        1.0f / std::max(tci.eqLPQ,   0.01f));
            c.set("arpEnabled",       tdi.arpEnabled       ? 1.0f : 0.0f);
            c.set("arpInterval",      tdi.arpInterval);
            c.set("arpModulo",        (float)tdi.arpModulo);
            c.set("arpGateWidth",     tdi.arpGateWidth);
            c.set("arpSpeedMode",     (float)tdi.arpSpeedMode);
            c.set("globalArpEnabled", tdi.globalArpEnabled ? 1.0f : 0.0f);
            c.set("globalArpSpeed",   tdi.globalArpSpeed);
            c.set("bufnum",           (float)getBufnum(ti, srv));
            c.set("globalStepProbSub", tci.globalStepProbSub);
            c.set("globalCut",         tci.globalCut);
            c.set("globalPanOffset",   tci.globalPanOffset);
            c.set("globalRes",         tci.globalRes);
            c.set("clickCombOctave",   (float)tci.clickCombOctave);
            c.set("filterMode",        (float)tci.filterMode);
            c.set("filterRandom",      tci.filterRandom ? 1.0f : 0.0f);
            c.set("filterRandomRange", tci.filterRandomRange);
            c.send();
        }
    }
}

void scRhythmBox::reloadCurrentSlot() {
    // Sync node-GUI name buffers from global TrackConfig (name is per-track, not per-slot).
    for(int ti = 0; ti < numTracks; ti++)
        snprintf(nameEditBuf[ti], 64, "%s", trackConfigs[ti].name.c_str());

    trackSent.clear();   // a full reload: everything goes out again (new synths, NRT)
    syncTrackVectorParams(true);
    for(int ti = 0; ti < numTracks; ti++) sendTrackConfigScalars(ti);
    // Fire step params — one call per track covers all servers via the pStep* listener.
    for(int ti = 0; ti < numTracks; ti++)
        fireStepParams(ti);
}

// ════════════════════════════════════════════════════════════════════════════
// Sample buffer management
// ════════════════════════════════════════════════════════════════════════════

int scRhythmBox::getBufnum(int ti, ofxSCServer* srv) const {
    if(ti >= 0 && ti < (int)trackBufs.size()) {
        const auto it = trackBufs[ti].find(srv);
        if(it != trackBufs[ti].end() && it->second) return it->second->index;
    }
    // Buffer 0 can belong to any other sampler: it is NOT a silent fallback.
    const auto silent = silentBuffers.find(srv);
    return silent != silentBuffers.end() && silent->second ? silent->second->index : -1;
}

void scRhythmBox::loadSampleForTrack(int ti, const std::string& path) {
    if(ti >= MAX_TRACKS || path.empty()) return;

    freeSampleForTrack(ti);  // frees old buffer + clears samplePaths[ti]

    ofxSCServer* primarySrv = nullptr;
    for(auto* sm : allServers) {
        if(sm && sm->getServer()) { primarySrv = sm->getServer(); break; }
    }
    if(!primarySrv) return;

    loadWaveformData(ti, path);   // pre-compute peak display data for WAV tab

    try {
        auto* buf = new ofxSCBuffer(0, 0, primarySrv);
        buf->read(path);  // load all channels (stereo/mono as-is)
        trackBufs[ti][primarySrv] = buf;
        ofLogNotice("scRhythmBox") << "Loaded track " << ti << " : " << path
                                          << " bufnum=" << buf->index;
    } catch(const std::exception& e) {
        ofLogError("scRhythmBox") << "loadSampleForTrack ti=" << ti << " : " << e.what();
        return;
    }

    // Mirror to additional servers
    for(size_t j = 1; j < allServers.size(); j++) {
        if(!allServers[j] || !allServers[j]->getServer()) continue;
        ofxSCServer* srv = allServers[j]->getServer();
        // Only where this node is in a graph (buildSynth made its bus): a
        // server it enters later reads every sample in createSynth
        // (reloadSamplesForServer)
        if(!mixBuses.count(srv) || !mixBuses.at(srv)) continue;
        try {
            auto* buf = new ofxSCBuffer(0, 0, srv);
            buf->read(path);
            trackBufs[ti][srv] = buf;
        } catch(const std::exception& e) {
            ofLogError("scRhythmBox") << "mirror ti=" << ti << " srv" << j << ": " << e.what();
        }
    }

    // Store path AFTER freeSampleForTrack (which cleared it) so display and
    // preset serialisation have the correct value.
    samplePaths[ti] = path;
}

void scRhythmBox::reloadSamplesForServer(ofxSCServer* srv) {
    if(!srv) return;

    for(int ti = 0; ti < MAX_TRACKS && ti < (int)samplePaths.size(); ti++) {
        if(trackBufs[ti].count(srv)) {
            if(trackBufs[ti][srv]) {
                trackBufs[ti][srv]->free();
                delete trackBufs[ti][srv];
            }
            trackBufs[ti].erase(srv);
        }

        if(samplePaths[ti].empty()) continue;

        const std::string absPath = resolveToAbsolutePath(samplePaths[ti]);
        if(!std::filesystem::exists(absPath)) {
            ofLogWarning("scRhythmBox") << "Cannot reload sample for track " << ti
                                        << " after server rebuild: " << absPath;
            continue;
        }

        try {
            auto* buf = new ofxSCBuffer(0, 0, srv);
            buf->read(absPath);
            trackBufs[ti][srv] = buf;
            samplePaths[ti] = absPath;
            if(ti < (int)waveformPeaks.size() && waveformPeaks[ti].empty()) {
                loadWaveformData(ti, absPath);
            }
            ofLogNotice("scRhythmBox") << "Reloaded track " << ti
                                       << " sample for rebuilt server: " << absPath
                                       << " bufnum=" << buf->index;
        } catch(const std::exception& e) {
            ofLogError("scRhythmBox") << "reloadSamplesForServer ti=" << ti
                                      << " : " << e.what();
        }
    }
}

void scRhythmBox::freeSampleForTrack(int ti) {
    if(ti < 0 || ti >= (int)trackBufs.size()) return;
    stopSlicePreview(ti);
    for(auto& [srv, buf] : trackBufs[ti]) {
        if(buf) { buf->free(); delete buf; }
    }
    trackBufs[ti].clear();
    if(ti < (int)waveformPeaks.size()) waveformPeaks[ti].clear();
    if(ti < (int)samplePaths.size()) samplePaths[ti].clear();
}

void scRhythmBox::freeAllSamples() {
    for(int i = 0; i < MAX_TRACKS; i++)
        freeSampleForTrack(i);
}


// ════════════════════════════════════════════════════════════════════════════
// Waveform peak extraction  (handles 16-bit, 24-bit, 32-bit float PCM WAV)
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::loadWaveformData(int ti, const std::string& path) {
    if(ti < 0 || ti >= MAX_TRACKS) return;
    waveformPeaks[ti].clear();

    std::string ext = ofToLower(std::filesystem::path(path).extension().string());
    if(ext != ".wav") {
        // Non-WAV (AIFF etc.): show a flat half-amplitude placeholder
        waveformPeaks[ti].assign(WAVEFORM_BINS, 0.45f);
        return;
    }

    std::ifstream file(path, std::ios::binary);
    if(!file.is_open()) return;

    // ── Parse RIFF/WAVE header ───────────────────────────────────────────────
    char tag[4];
    uint32_t chunkSize;
    file.read(tag, 4);
    if(std::strncmp(tag, "RIFF", 4) != 0) return;
    file.read((char*)&chunkSize, 4);
    file.read(tag, 4);
    if(std::strncmp(tag, "WAVE", 4) != 0) return;

    uint16_t numChannels = 1, bitsPerSample = 16, audioFormat = 1;
    uint32_t numFrames = 0;
    std::streampos dataStart = 0;

    while(file.good()) {
        char chunkID[4];
        uint32_t cSize;
        file.read(chunkID, 4);
        file.read((char*)&cSize, 4);
        if(!file.good()) break;

        if(std::strncmp(chunkID, "fmt ", 4) == 0) {
            uint16_t nCh, blockAlign, bps;
            uint32_t sampleRate, byteRate;
            file.read((char*)&audioFormat, 2);
            file.read((char*)&nCh,         2);
            file.read((char*)&sampleRate,  4);
            file.read((char*)&byteRate,    4);
            file.read((char*)&blockAlign,  2);
            file.read((char*)&bps,         2);
            numChannels   = nCh;
            bitsPerSample = bps;
            int remaining = (int)cSize - 16;
            if(remaining > 0) file.seekg(remaining, std::ios::cur);
        } else if(std::strncmp(chunkID, "data", 4) == 0) {
            dataStart = file.tellg();
            uint32_t bytesPerFrame = numChannels * (bitsPerSample / 8);
            numFrames = (bytesPerFrame > 0) ? cSize / bytesPerFrame : 0;
            break;
        } else {
            file.seekg(cSize + (cSize & 1), std::ios::cur);
        }
    }

    if(numFrames == 0 || dataStart == 0) return;

    // ── Read all PCM samples into a float buffer ─────────────────────────────
    int bytesPerSample = bitsPerSample / 8;
    long long totalSamples = (long long)numFrames * numChannels;
    std::vector<float> samples;
    samples.reserve((size_t)totalSamples);

    file.seekg(dataStart);

    for(long long i = 0; i < totalSamples && file.good(); i++) {
        float s = 0.0f;
        if(bitsPerSample == 16) {
            int16_t raw;
            file.read((char*)&raw, 2);
            s = raw / 32768.0f;
        } else if(bitsPerSample == 24) {
            uint8_t bytes[3];
            file.read((char*)bytes, 3);
            int32_t raw = (int32_t)((uint32_t)bytes[2] << 24 |
                                    (uint32_t)bytes[1] << 16 |
                                    (uint32_t)bytes[0] << 8) >> 8;
            s = raw / 8388608.0f;
        } else if(bitsPerSample == 32) {
            // Could be float (audioFormat==3) or int32
            if(audioFormat == 3) {
                file.read((char*)&s, 4);
            } else {
                int32_t raw;
                file.read((char*)&raw, 4);
                s = raw / 2147483648.0f;
            }
        } else {
            break;  // unsupported bit depth — leave peaks empty
        }
        samples.push_back(s);
    }

    if(samples.empty()) return;
    long long actualFrames = (long long)samples.size() / numChannels;

    // ── Compute per-bin peak ─────────────────────────────────────────────────
    waveformPeaks[ti].resize(WAVEFORM_BINS, 0.0f);
    for(int b = 0; b < WAVEFORM_BINS; b++) {
        long long startF = (long long)b * actualFrames / WAVEFORM_BINS;
        long long endF   = (long long)(b + 1) * actualFrames / WAVEFORM_BINS;
        float peak = 0.0f;
        for(long long f = startF; f < endF; f++) {
            for(int c = 0; c < numChannels; c++) {
                long long idx = f * numChannels + c;
                if(idx < (long long)samples.size())
                    peak = std::max(peak, std::abs(samples[(size_t)idx]));
            }
        }
        waveformPeaks[ti][b] = peak;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Euclidean rhythm helper
// ════════════════════════════════════════════════════════════════════════════

std::vector<bool> scRhythmBox::euclideanRhythm(int k, int n) {
    std::vector<bool> pattern(n, false);
    if(k <= 0 || n <= 0) return pattern;
    k = std::min(k, n);
    // Bresenham / equal-distribution: place k pulses as evenly as possible in n steps.
    for(int i = 0; i < k; i++)
        pattern[((long long)i * n) / k] = true;
    return pattern;
}

// ════════════════════════════════════════════════════════════════════════════
// File browser
// ════════════════════════════════════════════════════════════════════════════

// refreshBrowse / triggerPreview / stopPreview: see scSampleBrowser.h

void scRhythmBox::stopSlicePreview(int ti) {
    if(ti < 0 || ti >= MAX_TRACKS) return;
    if(slicePreviewSynths[ti]) {
        slicePreviewSynths[ti]->free();
        delete slicePreviewSynths[ti];
        slicePreviewSynths[ti] = nullptr;
    }
    slicePreviewIdx[ti] = -1;
}

void scRhythmBox::triggerSlicePreview(int ti, int sliceIdx) {
    stopSlicePreview(ti);
    if(!previewServer) return;

    const TrackConfig& tc = trackConfig(ti);
    int ns = tc.getNumSteps();
    if((int)tc.slicePoints.size() != ns + 1) return;

    sliceIdx = std::max(0, std::min(sliceIdx, ns - 1));
    float startPos = tc.slicePoints[sliceIdx];
    float endPos   = tc.slicePoints[sliceIdx + 1];
    if(endPos <= startPos) return;

    int bufnum = getBufnum(ti, previewServer);

    try {
        slicePreviewSynths[ti] = new ofxSCSynth("SlicePreview", previewServer);
        slicePreviewSynths[ti]->set("bufnum",   (float)bufnum);
        slicePreviewSynths[ti]->set("startPos", startPos);
        slicePreviewSynths[ti]->set("endPos",   endPos);
        slicePreviewSynths[ti]->set("out",      0.0f);
        slicePreviewSynths[ti]->set("gain",     0.7f);
        slicePreviewSynths[ti]->addToTail();
        slicePreviewIdx[ti] = sliceIdx;
    } catch(const std::exception& e) {
        ofLogError("scRhythmBox") << "triggerSlicePreview: " << e.what();
        stopSlicePreview(ti);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// ImGui – Sequencer window
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::drawSequencerWindow() {
    float zoom = ofxOceanodeShared::getZoomLevel();
    string title = getWindowId();
    ImGui::SetNextWindowSize(ImVec2(1100 * zoom, 660 * zoom), ImGuiCond_FirstUseEver);

    bool open = showWindow.get();
    scBoxWindowOnTop();
    if(ImGui::Begin(title.c_str(), &open,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if(!open) { showWindow = false; browser.stopPreview(); ImGui::End(); return; }

        ImVec2 avail = ImGui::GetContentRegionAvail();
        if(avail.x < 320.0f * zoom || avail.y < 80.0f * zoom) {
            browser.stopPreview();
            ImGui::End();
            return;
        }
        const float splitterW  = 6.0f * zoom;
        const float marginW    = 10.0f * zoom;
        browserW = ofClamp(browserW,  80.0f * zoom, avail.x - 300.0f * zoom);
        const float tracksW = avail.x - browserW - splitterW - marginW;

        // ── Left: file browser ────────────────────────────────────────────────
        ImGui::BeginChild("##browser", ImVec2(browserW, avail.y), false);
        drawBrowser(browserW, avail.y);
        ImGui::EndChild();

        // ── Drag splitter ─────────────────────────────────────────────────────
        ImGui::SameLine(0, 0);
        ImGui::InvisibleButton("##splitter", ImVec2(splitterW, avail.y));
        if(ImGui::IsItemHovered() || ImGui::IsItemActive())
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if(ImGui::IsItemActive())
            browserW = ofClamp(browserW + ImGui::GetIO().MouseDelta.x, 80.0f * zoom, avail.x - 120.0f * zoom);
        // Draw a subtle separator line in the middle of the splitter area
        {
            ImVec2 p = ImGui::GetItemRectMin();
            ImVec2 q = ImGui::GetItemRectMax();
            float cx = (p.x + q.x) * 0.5f;
            bool active = ImGui::IsItemHovered() || ImGui::IsItemActive();
            ImU32 col = active ? IM_COL32(180,180,180,200) : IM_COL32(90,90,90,150);
            ImGui::GetWindowDrawList()->AddLine(ImVec2(cx, p.y), ImVec2(cx, q.y), col, 1.5f * zoom);
        }
        ImGui::SameLine(0, marginW);    // gap appears LEFT of tracks (i.e. left of scrollbar)

        // ── Right: scrollable tracks area ─────────────────────────────────────
        ImGui::BeginChild("##tracks", ImVec2(tracksW, avail.y), false,
                          ImGuiWindowFlags_HorizontalScrollbar);

        // ── Snapshots, named presets, morph (scSnapshots), then the box ────────
        snaps.drawBar(std::max(1.0f, ImGui::GetContentRegionAvail().x));

        // ── Transport and global sound controls ───────────────────────────────
        drawGlobalControls();
        ImGui::Separator();
        ImGui::Spacing();

        for(int ti = 0; ti < numTracks; ti++) {
            ImGui::PushID(ti);
            drawTrack(ti);
            ImGui::PopID();
        }

        // Defer removal until every card has finished drawing: drawTrack holds
        // references into vectors which removal may resize/reorder.
        if(pendingTrackRemoval >= 0) {
            const int trackIndex = pendingTrackRemoval;
            pendingTrackRemoval = -1;
            removeTrack(trackIndex);
        }

        auto drawAddTrackMenu = [&]() {
            if(numTracks < MAX_TRACKS) {
                ImGui::TextDisabled("Add track");
                ImGui::Separator();
                if(ImGui::MenuItem("Sample"))     addTrack(TrackType::Sample);
                if(ImGui::MenuItem("Slice"))      addTrack(TrackType::Slice);
                if(ImGui::MenuItem("Synth Kick")) addTrack(TrackType::Kick);
                if(ImGui::MenuItem("Sub"))        addTrack(TrackType::Sub);
                if(ImGui::MenuItem("Noise"))      addTrack(TrackType::Noise);
                if(ImGui::MenuItem("Synth Snare"))addTrack(TrackType::Snare);
                if(ImGui::MenuItem("Click"))      addTrack(TrackType::Click);
            } else {
                ImGui::TextDisabled("Maximum of %d tracks", MAX_TRACKS);
            }
        };

        // Keep a dependable right-click target after the final track. It fills
        // any unused viewport height and remains at least this tall when the
        // track list is scrollable, so users never need to hunt for a tiny gap.
        const float addSpaceMinH = 104.0f * zoom;
        const float addSpaceH = std::max(addSpaceMinH, ImGui::GetContentRegionAvail().y);
        const float addSpaceW = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        const ImVec2 addSpacePos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##addtrackspace", ImVec2(addSpaceW, addSpaceH));
        const bool addSpaceHovered = ImGui::IsItemHovered();
        ImDrawList* tracksDrawList = ImGui::GetWindowDrawList();
        if(addSpaceHovered) {
            tracksDrawList->AddRectFilled(addSpacePos,
                ImVec2(addSpacePos.x + addSpaceW, addSpacePos.y + addSpaceH),
                IM_COL32(255, 255, 255, 5), 5.0f * zoom);
        }
        tracksDrawList->AddText(
            ImVec2(addSpacePos.x + 10.0f * zoom, addSpacePos.y + 12.0f * zoom),
            addSpaceHovered ? IM_COL32(150, 155, 170, 150)
                            : IM_COL32(115, 120, 135, 85),
            "Right-click to add track");

        if(ImGui::BeginPopupContextItem("##addtrack_footer",
                                        ImGuiPopupFlags_MouseButtonRight)) {
            drawAddTrackMenu();
            ImGui::EndPopup();
        }

        // Other genuinely empty parts of the track window remain valid too.
        if(ImGui::BeginPopupContextWindow("##addtrack", ImGuiPopupFlags_MouseButtonRight |
                                                        ImGuiPopupFlags_NoOpenOverItems)) {
            drawAddTrackMenu();
            ImGui::EndPopup();
        }

        ImGui::EndChild();

    } else {
        browser.stopPreview();
        if(!open) showWindow = false;
    }
    ImGui::End();
}

// ════════════════════════════════════════════════════════════════════════════
// ImGui – File browser panel
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::drawBrowser(float w, float h) {
    // The shared browser component (the former body of this function):
    // click / arrow keys preview a file, drag it onto a track to assign it.
    browser.draw(w, h);
}

// ════════════════════════════════════════════════════════════════════════════
// ImGui – Single track row
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::drawTrack(int ti) {
    float zoom = ofxOceanodeShared::getZoomLevel();
    TrackData&   td = track(ti);
    TrackConfig& tc = trackConfig(ti);
    const bool isSampleTrack = tc.type == TrackType::Sample || tc.type == TrackType::Slice;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // ── Per-track accent color ─────────────────────────────────────────────────
    static constexpr ImVec4 accentPalette[MAX_TRACKS] = {
        {0.27f, 0.53f, 0.95f, 1.f},  // 0 blue
        {0.28f, 0.82f, 0.48f, 1.f},  // 1 green
        {0.95f, 0.60f, 0.18f, 1.f},  // 2 orange
        {0.72f, 0.38f, 0.92f, 1.f},  // 3 purple
        {0.20f, 0.84f, 0.90f, 1.f},  // 4 cyan
        {0.95f, 0.28f, 0.30f, 1.f},  // 5 red
        {0.94f, 0.88f, 0.20f, 1.f},  // 6 yellow
        {0.80f, 0.32f, 0.70f, 1.f},  // 7 violet
    };
    // Determine whether any track is soloed so non-soloed tracks can be greyed.
    bool anySolo = false;
    for(int j = 0; j < numTracks; j++) if(trackConfigs[j].solo) { anySolo = true; break; }
    const bool   isGreyed = tc.muted || (anySolo && !tc.solo);
    const ImVec4 trueAcc  = accentPalette[ti % MAX_TRACKS];
    static constexpr ImVec4 greyAcc = {0.30f, 0.31f, 0.35f, 1.f};
    const ImVec4 acc    = isGreyed ? greyAcc : trueAcc;
    const ImU32  accU32 = ImGui::ColorConvertFloat4ToU32(acc);

    // ── Card setup (splitter: ch0 = BG drawn behind, ch1 = content) ───────────
    const float accentBarW = 5.0f * zoom;
    const float cardPadX   = 10.0f * zoom;
    const float cardPadTop = 7.0f * zoom;
    const float cardPadBot = 9.0f * zoom;

    ImVec2 cardMin = ImGui::GetCursorScreenPos();
    float  cardW   = ImGui::GetContentRegionAvail().x - 4.0f * zoom;

    // 3-channel splitter: ch0=card bg, ch1=section sub-bg patches, ch2=content
    ImDrawListSplitter splitter;
    splitter.Split(dl, 3);
    splitter.SetCurrentChannel(dl, 2);  // content goes to ch2

    ImGui::Dummy({0.f, cardPadTop});
    ImGui::Indent(accentBarW + cardPadX);

    // Positions captured during content rendering for section sub-backgrounds
    float sectionL  = cardMin.x + accentBarW + 3.0f * zoom;
    float sectionR  = cardMin.x + cardW - 3.0f * zoom;
    float hdrMinY   = ImGui::GetCursorScreenPos().y;
    float hdrMaxY   = hdrMinY;
    float stepsMinY = hdrMinY, stepsMaxY = hdrMinY;
    float tabMinY   = hdrMinY, tabMaxY   = hdrMinY;

    auto finishCard = [&](bool allowSampleDrop) {
        ImGui::Unindent(accentBarW + cardPadX);
        ImGui::Dummy({0.f, cardPadBot});
        ImVec2 cardMax = {cardMin.x + cardW, ImGui::GetCursorScreenPos().y};

        splitter.SetCurrentChannel(dl, 1);
        const float secR  = 5.0f;
        if(hdrMaxY > hdrMinY + 1.0f) {
            const ImVec4& trackColor = accentPalette[ti % MAX_TRACKS];
            ImU32 hdrBg = IM_COL32(
                (int)(trackColor.x * 255 * 0.15f),
                (int)(trackColor.y * 255 * 0.16f),
                (int)(trackColor.z * 255 * 0.22f),
                220
            );
            dl->AddRectFilled({sectionL, hdrMinY - 2.0f}, {sectionR, hdrMaxY + 2.0f}, hdrBg, secR);
        }
        if(stepsMaxY > stepsMinY + 1.0f) {
            const ImVec4& trackColor = accentPalette[ti % MAX_TRACKS];
            ImU32 stepsBg = IM_COL32(
                (int)(trackColor.x * 255 * 0.08f),
                (int)(trackColor.y * 255 * 0.09f),
                (int)(trackColor.z * 255 * 0.13f),
                210
            );
            dl->AddRectFilled({sectionL, stepsMinY - 2.0f}, {sectionR, stepsMaxY + 2.0f}, stepsBg, secR);
        }
        if(tabMaxY > tabMinY + 1.0f) {
            const ImVec4& trackColor = accentPalette[ti % MAX_TRACKS];
            ImU32 tabBg = IM_COL32(
                (int)(trackColor.x * 255 * 0.10f),
                (int)(trackColor.y * 255 * 0.11f),
                (int)(trackColor.z * 255 * 0.16f),
                210
            );
            dl->AddRectFilled({sectionL, tabMinY - 2.0f}, {sectionR, tabMaxY + 2.0f}, tabBg, secR);
        }

        splitter.SetCurrentChannel(dl, 0);
        const ImVec4& trackColor = accentPalette[ti % MAX_TRACKS];
        ImU32 darkTrackBg = IM_COL32(
            (int)(trackColor.x * 255 * 0.12f),
            (int)(trackColor.y * 255 * 0.12f),
            (int)(trackColor.z * 255 * 0.12f),
            255
        );
        dl->AddRectFilled(cardMin, cardMax, darkTrackBg, 8.0f);
        dl->AddRectFilled(cardMin, {cardMin.x + accentBarW, cardMax.y}, accU32, 8.0f);
        dl->AddRect(cardMin, cardMax, IM_COL32(46, 50, 64, 200), 8.0f, 0, 1.0f);
        splitter.Merge(dl);

        ImVec2 trackAreaMin = {cardMin.x + accentBarW, cardMin.y};
        ImVec2 trackAreaMax = {cardMax.x, cardMax.y};
        ImGui::SetCursorScreenPos(trackAreaMin);
        ImGui::InvisibleButton(("##trackarea" + std::to_string(ti)).c_str(),
                              ImVec2(trackAreaMax.x - trackAreaMin.x, trackAreaMax.y - trackAreaMin.y));

        if(allowSampleDrop && ImGui::BeginDragDropTarget()) {
            if(const ImGuiPayload* p = ImGui::AcceptDragDropPayload("FSS_SAMPLE")) {
                std::string path(static_cast<const char*>(p->Data), p->DataSize - 1);
                samplePaths[ti] = path;
                loadSampleForTrack(ti, path);
                for(auto& [srv, synths] : trackSynths)
                    if(ti < (int)synths.size() && synths[ti])
                        synths[ti]->set("bufnum", (float)getBufnum(ti, srv));
            }
            ImGui::EndDragDropTarget();
        }

        if(allowSampleDrop && ImGui::IsItemHovered() && ImGui::GetDragDropPayload() &&
           strcmp(ImGui::GetDragDropPayload()->DataType, "FSS_SAMPLE") == 0) {
            dl->AddRectFilled(trackAreaMin, trackAreaMax,
                             ImGui::ColorConvertFloat4ToU32(ImVec4(acc.x, acc.y, acc.z, 0.2f)), 8.0f);
            dl->AddRect(trackAreaMin, trackAreaMax,
                       ImGui::ColorConvertFloat4ToU32(ImVec4(acc.x, acc.y, acc.z, 0.8f)), 8.0f, 0, 2.0f);
        }

        ImGui::Spacing();
        ImGui::Spacing();
    };

    // ═══════════════════════════════════════════════════════════════════════════
    // Header row 1: [N] | name | [sample] | MUTE
    // ═══════════════════════════════════════════════════════════════════════════
    // Track reordering arrows
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.17f, 0.22f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.28f, 0.35f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.35f, 0.38f, 0.45f, 1.0f));

    if(ImGui::Button(tc.minimized ? ">##min" : "v##min", {22.f * zoom, 20.f * zoom}))
        tc.minimized = !tc.minimized;
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip(tc.minimized ? "Expand track" : "Minimize track");
    if(!tc.minimized) {
        ImGui::SameLine(0, 2);

        // Up arrow
        bool canMoveUp = (ti > 0);
        if (!canMoveUp) ImGui::BeginDisabled();
        if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
            moveTrackUp(ti);
        }
        if (!canMoveUp) ImGui::EndDisabled();
        if (ImGui::IsItemHovered() && canMoveUp) {
            ImGui::SetTooltip("Move track up");
        }

        ImGui::SameLine(0, 2);

        // Down arrow
        bool canMoveDown = (ti < numTracks - 1);
        if (!canMoveDown) ImGui::BeginDisabled();
        if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
            moveTrackDown(ti);
        }
        if (!canMoveDown) ImGui::EndDisabled();
        if (ImGui::IsItemHovered() && canMoveDown) {
            ImGui::SetTooltip("Move track down");
        }

        ImGui::SameLine(0, 8 * zoom);
    } else {
        ImGui::SameLine(0, 6 * zoom);
    }
    
    ImGui::PopStyleColor(3);

    ImGui::TextColored(acc, "[%d]", ti + 1);
    if(ImGui::BeginPopupContextItem("##trackParameters")) {
        for(const auto& item : trackControlKeys[ti]) {
            if(ImGui::BeginMenu(item.first.c_str())) {
                controlMenuItems(item.second);
                ImGui::EndMenu();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 6 * zoom);

    // Enhanced track title field with stronger highlighting
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(acc.x * 0.15f, acc.y * 0.15f, acc.z * 0.15f, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(acc.x * 0.25f, acc.y * 0.25f, acc.z * 0.25f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(acc.x * 0.35f, acc.y * 0.35f, acc.z * 0.35f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    ImGui::SetNextItemWidth(90.0f * zoom);
    if(ImGui::InputText("##name", nameEditBuf[ti], 64))
        tc.name = nameEditBuf[ti];
    ImGui::PopStyleColor(4);

    if(tc.minimized) {
        hdrMaxY = ImGui::GetCursorScreenPos().y;
        finishCard(false);
        return;
    }

    if(isSampleTrack && ImGui::BeginDragDropTarget()) {
        if(const ImGuiPayload* p = ImGui::AcceptDragDropPayload("FSS_SAMPLE")) {
            std::string path(static_cast<const char*>(p->Data), p->DataSize - 1);
            samplePaths[ti] = path;
            loadSampleForTrack(ti, path);
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("bufnum", (float)getBufnum(ti, srv));
        }
        ImGui::EndDragDropTarget();
    }

    ImGui::SameLine(0, 8 * zoom);
    if(isSampleTrack) {
        const char* typeName = tc.type == TrackType::Slice ? "Slice" : "Sample";
        if(!samplePaths[ti].empty())
            ImGui::TextDisabled("[%s: %s]", typeName,
                std::filesystem::path(samplePaths[ti]).filename().string().c_str());
        else
            ImGui::TextDisabled("[%s: no sample]", typeName);
    } else {
        ImGui::TextDisabled("[%s]", rhythmBoxTrackTypeName(tc.type));
    }

    // MUTE button
    ImGui::SameLine(0, 14 * zoom);
    {
        bool m = tc.muted;
        ImGui::PushStyleColor(ImGuiCol_Button,
            m ? ImVec4(0.72f, 0.15f, 0.15f, 1.f) : ImVec4(0.20f, 0.22f, 0.28f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            m ? ImVec4(0.82f, 0.22f, 0.22f, 1.f) : ImVec4(0.28f, 0.32f, 0.40f, 1.f));
        if(windowControl(trackControlKey(ti, "muted"), [&](){ return ImGui::Button(m ? "MUTED##mt" : "MUTE##mt", {58.f * zoom, 20.f * zoom}); })) {
            tc.muted = !tc.muted;
            auto mv = muteP.get();
            if(ti < (int)mv.size()) mv[ti] = tc.muted ? 1 : 0;
            muteP.set(mv);
        }
        ImGui::PopStyleColor(2);
    }

    // SOLO button
    ImGui::SameLine(0, 5 * zoom);
    {
        bool s = tc.solo;
        // Soloed: golden; non-soloed but some other track is soloed: dimmed red hint
        ImVec4 soloBtnCol = s ? ImVec4(0.82f, 0.64f, 0.06f, 1.f)
                              : (anySolo ? ImVec4(0.30f, 0.18f, 0.08f, 1.f)
                                         : ImVec4(0.20f, 0.22f, 0.28f, 1.f));
        ImVec4 soloBtnHov = s ? ImVec4(0.92f, 0.76f, 0.14f, 1.f)
                              : ImVec4(0.28f, 0.32f, 0.40f, 1.f);
        ImGui::PushStyleColor(ImGuiCol_Button,        soloBtnCol);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, soloBtnHov);
        if(windowControl(trackControlKey(ti, "solo"), [&](){ return ImGui::Button(s ? "SOLO##sl" : "SOLO##sl", {48.f * zoom, 20.f * zoom}); })) {
            tc.solo = !tc.solo;
            auto sv = soloP.get();
            if(ti < (int)sv.size()) sv[ti] = tc.solo ? 1 : 0;
            soloP.set(sv);  // listener fires → updateActiveStates()
        }
        ImGui::PopStyleColor(2);
    }

    // Delete button. Actual removal is deferred until the track draw loop ends.
    ImGui::SameLine(0, 5 * zoom);
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.28f, 0.11f, 0.12f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.16f, 0.18f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.88f, 0.22f, 0.24f, 1.f));
    if(ImGui::Button("X##remove", {24.f * zoom, 20.f * zoom}))
        pendingTrackRemoval = ti;
    ImGui::PopStyleColor(3);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Delete this track");

    // Vol (track volume) inline with header — was in VOL tab
    ImGui::SameLine(0, 14 * zoom);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("Vol:");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4 * zoom);
    ImGui::SetNextItemWidth(80.0f * zoom);
    {
        float gv = tc.globalVol;
        if(windowControl(trackControlKey(ti, "globalVol"), [&](){ return ImGui::SliderFloat("##hgvol", &gv, 0.0f, 1.0f, "%.2f"); })) {
            tc.globalVol = gv;
            auto v = globalVolP.get(); v.resize(numTracks, 1.0f);
            v[ti] = gv; globalVolP.set(v);
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Track output volume (0..1)");
    }

    // SeqProb (sequence probability) inline with header — was in PROB tab
    ImGui::SameLine(0, 10);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("SeqProb:");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(80.0f);
    {
        float sp = tc.sequenceProb;
        if(windowControl(trackControlKey(ti, "sequenceProb"), [&](){ return ImGui::SliderFloat("##hseqprob", &sp, 0.0f, 1.0f, "%.2f"); })) {
            tc.sequenceProb = sp;
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("sequenceProb", sp);
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Sequence probability (0..1)\nProbability that the entire sequence plays.");
    }

    // StepProb (general probability) inline with header — moved from PROB tab
    ImGui::SameLine(0, 10);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("StepProb:");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(80.0f);
    {
        float gp = tc.globalProb;
        if(windowControl(trackControlKey(ti, "globalProb"), [&](){ return ImGui::SliderFloat("##hstepprob", &gp, 0.0f, 1.0f, "%.2f"); })) {
            tc.globalProb = gp;
            auto v = globalProbP.get(); v.resize(numTracks, 1.0f);
            v[ti] = gp; globalProbP.set(v);  // fires listener → SC
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Track probability multiplier (0..1)\nMultiplies all per-step probabilities.\nAlso editable via the Prob node parameter.");
    }

    // Transpose control inline with header — moved from PITCH tab
    ImGui::SameLine(0, 10);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("Transpose:");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(80.0f);
    {
        float tp = tc.trackPitch;
        if(windowControl(trackControlKey(ti, "trackPitch"), [&](){ return ImGui::DragFloat("##htpose", &tp, 0.1f, -24.0f, 24.0f, "%.1f st"); })) {
            auto v = transposeP.get(); v.resize(numTracks, 0.0f);
            v[ti] = tp; transposeP.set(v);  // fires listener → updates TrackConfig + SC
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Track transpose (-24..+24 semitones)\nMirrors the Transpose node parameter.\nPer-step pitch offsets stack on top of this.");
    }

    // ═══════════════════════════════════════════════════════════════════════════
    // Header row 2: Beats | Steps/Beat | Shift | MONO | LATCH
    // ═══════════════════════════════════════════════════════════════════════════
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("Beats");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(38.0f);
    int nb = tc.numBeats;
    if(windowControl(trackControlKey(ti, "numBeats"), [&](){ return ImGui::InputInt("##nb", &nb, 0, 0); })) {
        nb = ofClamp(nb, 1, 16);
        if(nb != tc.numBeats) {
            tc.numBeats = nb;
            for(auto& slot : slots) if(ti < (int)slot.tracks.size()) slot.tracks[ti].resizeSteps();
            for(auto& [srv, synths] : trackSynths) {
                if(ti < (int)synths.size() && synths[ti]) {
                    synths[ti]->set("numBeats",  (float)tc.numBeats);
                    synths[ti]->set("numSteps",  (float)tc.getNumSteps());
                }
            }
            fireStepParams(ti);
        }
    }

    ImGui::SameLine(0, 12);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("Steps/Beat");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(38.0f);
    int spb = tc.stepsPerBeat;
    if(windowControl(trackControlKey(ti, "stepsPerBeat"), [&](){ return ImGui::InputInt("##spb", &spb, 0, 0); })) {
        spb = ofClamp(spb, 1, 16);
        if(spb != tc.stepsPerBeat) {
            tc.stepsPerBeat = spb;
            for(auto& slot : slots) if(ti < (int)slot.tracks.size()) slot.tracks[ti].resizeSteps();
            for(auto& [srv, synths] : trackSynths) {
                if(ti < (int)synths.size() && synths[ti]) {
                    synths[ti]->set("stepsPerBeat", (float)tc.stepsPerBeat);
                    synths[ti]->set("numSteps",     (float)tc.getNumSteps());
                }
            }
            fireStepParams(ti);
        }
    }

    ImGui::SameLine(0, 12);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.f));
    ImGui::TextUnformatted("Shift");
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    if(windowControl(trackControlKey(ti, "shift"), [&](){ return ImGui::ArrowButton("##shL", ImGuiDir_Left); })) {
        td.shift--;
        for(auto& [srv, synths] : trackSynths)
            if(ti < (int)synths.size() && synths[ti])
                synths[ti]->set("shift", (float)td.shift);
    }
    ImGui::SameLine(0, 3);
    ImGui::Text("%d", td.shift);
    ImGui::SameLine(0, 3);
    if(windowControl(trackControlKey(ti, "shift"), [&](){ return ImGui::ArrowButton("##shR", ImGuiDir_Right); })) {
        td.shift++;
        for(auto& [srv, synths] : trackSynths)
            if(ti < (int)synths.size() && synths[ti])
                synths[ti]->set("shift", (float)td.shift);
    }

    // MONO button
    ImGui::SameLine(0, 14);
    {
        bool isMono = tc.monoMode;
        ImGui::PushStyleColor(ImGuiCol_Button,
            isMono ? ImVec4(acc.x*0.50f, acc.y*0.50f, acc.z*0.50f, 0.90f)
                   : ImVec4(0.18f, 0.20f, 0.26f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            isMono ? ImVec4(acc.x*0.65f, acc.y*0.65f, acc.z*0.65f, 1.f)
                   : ImVec4(0.25f, 0.28f, 0.36f, 1.f));
        if(windowControl(trackControlKey(ti, "monoMode"), [&](){ return ImGui::Button(isMono ? "MONO##mn" : "POLY##mn", {52.f, 20.f}); })) {
            tc.monoMode = !tc.monoMode;
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("mono", tc.monoMode ? 1.0f : 0.0f);
        }
        ImGui::PopStyleColor(2);
    }

    // LATCH button
    ImGui::SameLine(0, 5);
    {
        bool latch = tc.volLatch;
        ImGui::PushStyleColor(ImGuiCol_Button,
            latch ? ImVec4(acc.x*0.40f, acc.y*0.40f, acc.z*0.40f, 0.85f)
                  : ImVec4(0.18f, 0.20f, 0.26f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            latch ? ImVec4(acc.x*0.56f, acc.y*0.56f, acc.z*0.56f, 1.f)
                  : ImVec4(0.25f, 0.28f, 0.36f, 1.f));
        if(windowControl(trackControlKey(ti, "volLatch"), [&](){ return ImGui::Button(latch ? "LATCH##lt" : "CONT##lt", {58.f, 20.f}); })) {
            tc.volLatch = !tc.volLatch;
            for(auto& [srv, synths] : trackSynths)
                if(ti < (int)synths.size() && synths[ti])
                    synths[ti]->set("volLatch", tc.volLatch ? 1.0f : 0.0f);
        }
        ImGui::PopStyleColor(2);
    }

    hdrMaxY = ImGui::GetCursorScreenPos().y;

    // Dim separator line under the header section
    {
        float sepY = ImGui::GetCursorScreenPos().y + 2.0f;
        dl->AddLine({sectionL + 4.0f, sepY}, {sectionR - 4.0f, sepY},
                    IM_COL32(60, 64, 82, 180), 1.0f);
    }
    ImGui::Dummy({0.f, 4.0f});

    // ── Disable step/tab content when muted ──────────────────────────────────
    if(tc.muted) ImGui::BeginDisabled(true);

    // ── Step row ──────────────────────────────────────────────────────────────
    int ns = tc.getNumSteps();

    // Step width: the track with the most steps fills the full content width;
    // all tracks use the same sw so steps are always the same visual size.
    float contentW = cardW - accentBarW - cardPadX;
    int maxStepsGlobal = 1;
    for(int i = 0; i < numTracks; i++)
        maxStepsGlobal = std::max(maxStepsGlobal, trackConfigs[i].getNumSteps());
    float sw = std::max(4.0f, (contentW - (float)(maxStepsGlobal - 1) * STEP_GAP) / (float)maxStepsGlobal);

    ImGui::Spacing();
    stepsMinY = ImGui::GetCursorScreenPos().y;

    // Beat-group palette derived from the per-track accent color.
    // Even beat: full accent; Odd beat: accent lightened toward white.
    // Off states: near-black with a subtle accent hue for grouping clarity.
    auto mixColF = [](ImVec4 a, ImVec4 b, float t) -> ImVec4 {
        return {a.x*(1-t)+b.x*t, a.y*(1-t)+b.y*t, a.z*(1-t)+b.z*t, 1.f};
    };
    // Create dark base colors from the track's accent color instead of fixed blue
    const ImVec4 baseDark0 = {acc.x * 0.09f, acc.y * 0.10f, acc.z * 0.13f, 1.f};
    const ImVec4 baseDark1 = {acc.x * 0.14f, acc.y * 0.16f, acc.z * 0.20f, 1.f};
    const ImVec4 accLight  = mixColF(acc, {1.f, 1.f, 1.f, 1.f}, 0.22f);
    const BeatColors beatPalette[2] = {
        { mixColF(baseDark0, acc, 0.11f), acc       },  // even beat
        { mixColF(baseDark1, acc, 0.17f), accLight  },  // odd beat (lighter)
    };
    const ImVec4 playheadCol = {0.94f, 0.78f, 0.12f, 1.f};

    // Raw current SC step index = visual playhead position
    int visualPlayhead = (ti < (int)currentStep.size())
                         ? std::max(0, std::min(currentStep[ti], ns - 1))
                         : 0;

    if(tc.type != TrackType::Slice) {
        // ── Normal step buttons — click+drag paints on/off ───────────────────
        bool mouseDown  = ImGui::IsMouseDown(0);
        bool stepChanged = false;

        for(int si = 0; si < ns; si++) {
            if(si > 0) ImGui::SameLine(0, STEP_GAP);

            int ai = ((si - td.shift) % ns + ns) % ns;
            bool isOn       = (ai < (int)td.stepOn.size()) ? td.stepOn[ai] : false;
            bool isPlayhead = (si == visualPlayhead);
            int  beatGroup  = (si / tc.stepsPerBeat) % 2;

            ImVec2 pos = ImGui::GetCursorScreenPos();
            std::string bid = "##s" + std::to_string(si);
            ImGui::InvisibleButton(bid.c_str(), ImVec2(sw, STEP_H));
            stepMenu(ti, "stepOn", ai);

            if(ImGui::IsItemActive() && stepPaintTrack == -1) {
                stepPaintTrack = ti;
                stepPaintValue = !isOn;
            }
            if(stepPaintTrack == ti && mouseDown) {
                float mouseX = ImGui::GetIO().MousePos.x;
                if(mouseX >= pos.x && mouseX < pos.x + sw) {
                    if(ai < (int)td.stepOn.size() && td.stepOn[ai] != stepPaintValue) {
                        td.stepOn[ai] = stepPaintValue;
                        stepChanged = true;
                    }
                }
            }
            isOn = (ai < (int)td.stepOn.size()) ? td.stepOn[ai] : false;

            bool hovered  = ImGui::IsItemHovered();
            ImVec4 btnCol = isOn ? beatPalette[beatGroup].on : beatPalette[beatGroup].off;
            if(isPlayhead) btnCol = playheadCol;
            if(hovered) {
                btnCol.x = std::min(1.0f, btnCol.x + 0.08f);
                btnCol.y = std::min(1.0f, btnCol.y + 0.08f);
                btnCol.z = std::min(1.0f, btnCol.z + 0.08f);
            }
            ImU32  fillCol = ImGui::ColorConvertFloat4ToU32(btnCol);
            ImVec2 bmax    = ImVec2(pos.x + sw, pos.y + STEP_H);
            dl->AddRectFilled(pos, bmax, fillCol, STEP_ROUND);
            if(isPlayhead)
                dl->AddRectFilled(pos, ImVec2(bmax.x, pos.y + 3.0f),
                    IM_COL32(255, 255, 255, 220), STEP_ROUND);
        }

        if(!mouseDown && stepPaintTrack == ti) stepPaintTrack = -1;
        if(stepChanged) sendStepDataToAll(ti);
    } else {
        // ── Slicer matrix: ns columns × ns rows ─────────────────────────────
        // Row layout: row 0 = TOP = slice ns-1 (last slice)
        //             row ns-1 = BOTTOM = slice 0 (first slice)
        // So the bottom cell always corresponds to the first slice of the sample.
        td.stepSlice  .resize(MAX_STEPS, 0);
        td.stepSliceOn.resize(MAX_STEPS, true);

        // Fixed cell height so each row is always the same size;
        // total column height grows/shrinks with the number of steps.
        const float cellH     = 14.0f;
        const float matrixH   = cellH * (float)ns;
        const float colStep   = sw + STEP_GAP;
        const float totalMatW = ns * sw + (ns > 1 ? (ns - 1) * STEP_GAP : 0.0f);

        // Single InvisibleButton covering the whole matrix for unified gesture handling.
        // IsItemActive() stays true while the mouse button is held even if the pointer
        // drifts outside, which is exactly the drag-paint semantic we want.
        ImVec2 matPos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##slicermat", ImVec2(totalMatW, matrixH));
        bool matActive  = ImGui::IsItemActive();
        bool matHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        bool rClicked   = ImGui::IsMouseClicked(1) && matHovered;

        ImVec2 mp = ImGui::GetIO().MousePos;
        // Column under mouse (raw visual column index 0..ns-1)
        int mouseCol = -1;
        if(mp.x >= matPos.x && mp.x < matPos.x + totalMatW)
            mouseCol = std::max(0, std::min(ns - 1, (int)((mp.x - matPos.x) / colStep)));
        // Row under mouse (0 = top visual row = last slice)
        int mouseRow = (mp.y >= matPos.y && mp.y < matPos.y + matrixH)
                       ? std::max(0, std::min(ns - 1, (int)((mp.y - matPos.y) / cellH)))
                       : -1;
        // Convert visual row to slice index: top row = slice ns-1, bottom row = slice 0
        auto rowToSlice = [&](int row) { return (ns - 1) - row; };

        bool sliceChanged = false, silenceChanged = false;

        // Left click: trigger slice preview for the column under the cursor
        if(ImGui::IsItemActivated() && mouseCol >= 0) {
            int ai       = ((mouseCol - td.shift) % ns + ns) % ns;
            int sliceIdx = (ai < (int)td.stepSlice.size()) ? td.stepSlice[ai] : (ai % ns);
            triggerSlicePreview(ti, sliceIdx);
        }

        // Left drag (active = button held after click inside button): paint slice
        if(matActive && mouseCol >= 0 && mouseRow >= 0) {
            int ai       = ((mouseCol - td.shift) % ns + ns) % ns;
            int sliceIdx = rowToSlice(mouseRow);
            if(ai < (int)td.stepSlice.size() && td.stepSlice[ai] != sliceIdx) {
                td.stepSlice[ai] = sliceIdx;
                sliceChanged = true;
            }
        }

        static int contextStep[MAX_TRACKS] = {};
        if(rClicked && mouseCol >= 0) contextStep[ti] = ((mouseCol - td.shift) % ns + ns) % ns;
        stepMenu(ti, "stepSlice", contextStep[ti]);

        // Draw all cells
        const ImVec4 cellOffCol = {0.12f, 0.13f, 0.17f, 1.f};
        const ImVec4 silenceCol = {0.28f, 0.10f, 0.10f, 1.f};
        for(int si = 0; si < ns; si++) {
            int   ai          = ((si - td.shift) % ns + ns) % ns;
            int   activeSlice = (ai < (int)td.stepSlice.size()) ? td.stepSlice[ai] : (ai % ns);
            // Convert slice index back to visual row (inverted)
            int   activeVisRow = (ns - 1) - activeSlice;
            bool  isSilenced  = (ai < (int)td.stepSliceOn.size()) ? !td.stepSliceOn[ai] : false;
            bool  isPlayhead  = (si == visualPlayhead);
            float cx          = matPos.x + si * colStep;

            for(int row = 0; row < ns; row++) {
                float  cy   = matPos.y + row * cellH;
                ImVec2 cmin = {cx,      cy};
                ImVec2 cmax = {cx + sw, cy + cellH - 1.0f};
                bool   isActive = (row == activeVisRow);
                ImVec4 col;
                if(isSilenced)      col = isActive ? silenceCol : cellOffCol;
                else if(isActive)   col = isPlayhead ? playheadCol : acc;
                else                col = cellOffCol;
                dl->AddRectFilled(cmin, cmax, ImGui::ColorConvertFloat4ToU32(col));
            }
            // Column border
            dl->AddRect({cx, matPos.y}, {cx + sw, matPos.y + matrixH}, IM_COL32(50,50,60,150));
            // Playhead top bar
            if(isPlayhead)
                dl->AddRectFilled({cx, matPos.y}, {cx + sw, matPos.y + 3.0f},
                    IM_COL32(255, 255, 255, 200));
        }
        if(matHovered && mouseCol >= 0)
            ImGui::SetTooltip("Left-drag: assign slice\nRight-click: silence/unsilence step");

        if(sliceChanged) {
            std::vector<float> starts, ends;
            computeSliceArrays(ti, starts, ends);
            pStepSliceStart[ti].set(starts);
            pStepSliceEnd  [ti].set(ends);
        }
        if(silenceChanged) {
            std::vector<float> sliceOn(MAX_STEPS, 1.0f);
            for(int i = 0; i < ns && i < (int)td.stepSliceOn.size(); i++)
                sliceOn[i] = td.stepSliceOn[i] ? 1.0f : 0.0f;
            pStepSliceOn[ti].set(sliceOn);
        }

        // FILL button: reset to the default diagonal pattern (step i plays slice i)
        ImGui::Spacing();
        if(ImGui::SmallButton("FILL")) {
            for(int i = 0; i < ns; i++) td.stepSlice[i] = i;
            std::vector<float> starts, ends;
            computeSliceArrays(ti, starts, ends);
            pStepSliceStart[ti].set(starts);
            pStepSliceEnd  [ti].set(ends);
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Reset to default: step i plays slice i");
    }

    stepsMaxY = ImGui::GetCursorScreenPos().y;
    ImGui::Spacing();
    tabMinY = ImGui::GetCursorScreenPos().y;

    // ── Tab row ───────────────────────────────────────────────────────────────
    // 0:VOL  1:PROB  2:PAN  3:FLT  4:PITCH  5:WAV/SLICE/SYNTH/COMB
    // 6:AMP  7:EQ  8:EUC  9:REV(reverse)  11:ARP  13:SHAPER  14:DUR (shown after AMP)
    const char* sourceTab = isSampleTrack ? (tc.type == TrackType::Slice ? "SLICE" : "WAV")
                          : (tc.type == TrackType::Click ? "COMB" : "SYNTH");
    const char* tabLabels[] = { "VOL","PROB","PAN","FLT","PITCH", sourceTab,
                                 "AMP","EQ","EUC","REV","","ARP","","SHAPER","DUR" };
    auto tabVisible = [&](int t) {
        if(t == 9 && !isSampleTrack) return false;
        if(t == 10) return false;
        if(t == 12) return false;
        if(t == 13 && tc.type != TrackType::Kick && tc.type != TrackType::Sub && tc.type != TrackType::Sample) return false;
        if(t == 6 && tc.type == TrackType::Click) return false;
        if(t == 14 && tc.type == TrackType::Click) return false;
        return true;
    };
    if(td.activeTab >= 0 && !tabVisible(td.activeTab))
        td.activeTab = -1;
    // Indexes are stored in presets (activeTab), so a new tab gets a new index;
    // the order on screen is this list.
    static const int tabOrder[] = {0, 1, 2, 3, 4, 5, 6, 14, 7, 8, 9, 10, 11, 12, 13};
    const ImVec2 tabSz = {44.f, 23.f};
    for(int t : tabOrder) {
        if(!tabVisible(t)) continue;
        if(t > 0) ImGui::SameLine(0, 3);
        bool isActive = (td.activeTab == t);
        ImGui::PushStyleColor(ImGuiCol_Button,
            isActive ? ImVec4(acc.x*0.38f, acc.y*0.38f, acc.z*0.38f, 0.95f)
                     : ImVec4(0.16f, 0.18f, 0.23f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            isActive ? ImVec4(acc.x*0.52f, acc.y*0.52f, acc.z*0.52f, 1.f)
                     : ImVec4(0.23f, 0.26f, 0.34f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,
            ImVec4(acc.x*0.62f, acc.y*0.62f, acc.z*0.62f, 1.f));
        bool clicked = ImGui::Button(tabLabels[t], tabSz);
        static const char* lanes[] = {"stepVol", "stepProb", "stepPan", "stepCut", "stepPitch", "slicePoints", "envDecay", "eqEnabled", "euclPulses", "stepReverse", "stepSlice", "arpEnabled", "stepHiRel", "stepShape", "stepDur"};
        snapMenu(trackControlKey(ti, lanes[t]));
        // Active tab: accent-coloured underline at bottom of button
        if(isActive) {
            ImVec2 bmin = ImGui::GetItemRectMin();
            ImVec2 bmax = ImGui::GetItemRectMax();
            dl->AddRectFilled({bmin.x + 4.f, bmax.y - 3.f}, {bmax.x - 4.f, bmax.y - 1.f}, accU32);
        }
        ImGui::PopStyleColor(3);
        if(clicked) {
            if(td.activeTab == t) td.activeTab = -1;
            else                  td.activeTab = t;
        }
    }

    // what every tab draws with (scRhythmBoxTabs.inl)
    const TrackView view{ti, td, tc, dl, zoom, isSampleTrack, ns, sw, spb, visualPlayhead, playheadCol, beatPalette, accentPalette};

    // ── Parameter slider rows (tabs 0-2: VOL PROB PAN) ─────────────────
    if(td.activeTab >= 0 && td.activeTab <= 2) drawStepParamTabs(view);

   // ── FLT tab (tab 3): Combined CUT and RES sliders ──────────────────────────
    if(td.activeTab == 3) drawFilterTab(view);

   // ── PITCH tab (tab 4) ────────────────────────────────────────────────────
    if(td.activeTab == 4) drawPitchTab(view);

    // ── WAV / SLICE tab (tab 5) ──────────────────────────────────────────────
    if(td.activeTab == 5 && tc.type == TrackType::Slice) drawSliceTab(view);

    if(td.activeTab == 5 && tc.type == TrackType::Sample) drawWavTab(view);

    // ── AMP tab (tab 6): ENV (left) | LFO (right) in a two-column layout ──────
    // ── Typed source tab (replaces WAV for synth tracks, COMB for click) ────
    if(td.activeTab == 5 && !isSampleTrack) drawSourceTab(view);

    if(td.activeTab == 6 && tc.type != TrackType::Click) drawAmpTab(view);

    // ── DUR tab (tab 14): per-step duration ──────────────────────────────────
    if(td.activeTab == 14 && tc.type != TrackType::Click) drawDurTab(view);

    // ── EQ tab (tab 7) ───────────────────────────────────────────────────────
    if(td.activeTab == 7) drawEqTab(view);

    // ── EUC tab (tab 8) ──────────────────────────────────────────────────────
    if(td.activeTab == 8) drawEuclidTab(view);

    // ── REV tab (tab 9) ─────────────────────────────────────────────────────
    if(td.activeTab == 9) drawRevTab(view);

    // ── ARP tab (tab 11) ─────────────────────────────────────────────────────
    if(td.activeTab == 11) drawArpTab(view);

    if(td.activeTab == 13 && (tc.type == TrackType::Kick || tc.type == TrackType::Sub || tc.type == TrackType::Sample)) drawShaperTab(view);

    // Release slider paint gesture when mouse is released on this track
    if(!ImGui::IsMouseDown(0) && sliderPaintTrack == ti) sliderPaintTrack = -1;
    if(!ImGui::IsMouseDown(0) && durPaintTrack == ti) durPaintTrack = -1;
    if(!ImGui::IsMouseDown(0) && cutPaintTrack == ti) cutPaintTrack = -1;
    if(!ImGui::IsMouseDown(0) && resPaintTrack == ti) resPaintTrack = -1;

    if(tc.muted) ImGui::EndDisabled();

    tabMaxY = ImGui::GetCursorScreenPos().y;
    finishCard(isSampleTrack);
}

// ════════════════════════════════════════════════════════════════════════════
// Preset serialization
// ════════════════════════════════════════════════════════════════════════════

// Serialize/deserialize per-track global config (not per-slot)
static ofJson serializeTrackConfig(const scRhythmBox::TrackConfig& tc) {
    ofJson j;
    j["name"]          = tc.name;
    j["type"]          = static_cast<int>(tc.type);
    j["minimized"]     = tc.minimized;
    j["numBeats"]      = tc.numBeats;
    j["stepsPerBeat"]  = tc.stepsPerBeat;
    j["monoMode"]      = tc.monoMode;
    j["volLatch"]      = tc.volLatch;
    j["inPoint"]       = tc.inPoint;
    j["outPoint"]      = tc.outPoint;
    j["wavGrid"]       = tc.wavGrid;
    j["loopEnabled"]   = tc.loopEnabled;
    j["fixDuration"]   = tc.fixDuration;
    j["durationBeats"] = tc.durationBeats;
    j["envEnabled"]    = tc.envEnabled;
    j["envAttack"]     = tc.envAttack;
    j["envHoldSteps"]  = tc.envHoldSteps;
    j["envDecay"]      = tc.envDecay;
    j["envCurveA"]     = tc.envCurveA;
    j["envCurveD"]     = tc.envCurveD;
    j["envSustain"]    = tc.envSustain;
    j["envRelease"]    = tc.envRelease;
    j["decayRange"]    = tc.decayRange;
    j["durFade"]       = tc.durFade;
    j["durCurve"]      = tc.durCurve;
    j["filterMode"]    = tc.filterMode;
    j["filterRandom"]  = tc.filterRandom;
    j["filterRandomRange"] = tc.filterRandomRange;
    j["kickWaveType"] = tc.kickWaveType;
    j["subHarm"] = tc.subHarm;
    j["subFMRatio"] = tc.subFMRatio; j["subFMIndex"] = tc.subFMIndex; j["subFMDecay"] = tc.subFMDecay;
    j["kickStartNote"] = tc.kickStartNote;
    j["kickEndNote"] = tc.kickEndNote;
    j["kickPitchAttack"] = tc.kickPitchAttack;
    j["kickPitchDecay"] = tc.kickPitchDecay;
    j["kickPitchCurve"] = tc.kickPitchCurve;
    j["kickPMPitch"] = tc.kickPMPitch;
    j["kickPMIndex"] = tc.kickPMIndex;
    j["noiseType"] = tc.noiseType;
    j["noiseDensity"] = tc.noiseDensity;
    j["snareToneNote"] = tc.snareToneNote;
    j["snareToneDecay"] = tc.snareToneDecay;
    j["snareToneLevel"] = tc.snareToneLevel;
    j["snareNoiseFreq"] = tc.snareNoiseFreq;
    j["snareNoiseLevel"] = tc.snareNoiseLevel;
    j["clickCombOctave"] = tc.clickCombOctave;
    j["lfoEnabled"]    = tc.lfoEnabled;
    j["lfoRate"]       = tc.lfoRate;
    j["lfoDepth"]      = tc.lfoDepth;
    j["lfoShape"]      = tc.lfoShape;
    j["lfoPhase"]      = tc.lfoPhase;
    j["lfoPulseWidth"] = tc.lfoPulseWidth;
    j["eqEnabled"]     = tc.eqEnabled;
    j["eqHPFreq"]      = tc.eqHPFreq;
    j["eqHPQ"]         = tc.eqHPQ;
    j["eqPeakFreq"]    = tc.eqPeakFreq;
    j["eqPeakGain"]    = tc.eqPeakGain;
    j["eqPeakQ"]       = tc.eqPeakQ;
    j["eqLPFreq"]      = tc.eqLPFreq;
    j["eqLPQ"]         = tc.eqLPQ;
    j["euclPulses"]    = tc.euclPulses;
    j["euclSteps"]     = tc.euclSteps;
    j["euclOffset"]    = tc.euclOffset;
    j["accentPulses"]  = tc.accentPulses;
    j["accentSteps"]   = tc.accentSteps;
    j["accentOffset"]  = tc.accentOffset;
    j["accentHi"]      = tc.accentHi;
    j["accentLo"]      = tc.accentLo;
    j["accentBeatVar"] = tc.accentBeatVar;
    j["trackPitch"]         = tc.trackPitch;
    j["globalVol"]          = tc.globalVol;
    j["globalProb"]         = tc.globalProb;
    j["sequenceProb"]       = tc.sequenceProb;
    j["globalStepProbSub"]  = tc.globalStepProbSub;
    j["globalCut"]          = tc.globalCut;
    j["globalPanOffset"]    = tc.globalPanOffset;
    j["globalRes"]          = tc.globalRes;
    j["muted"]              = tc.muted;
    j["solo"]          = tc.solo;
    // Keep writing this legacy field so older builds can still open new presets,
    // but derive it from the immutable track type rather than UI state.
    j["slicerMode"]    = (tc.type == scRhythmBox::TrackType::Slice);
    j["sliceFit"]      = tc.sliceFit;
    j["sliceGrid"]     = tc.sliceGrid;
    ofJson spArr = ofJson::array();
    for(float v : tc.slicePoints) spArr.push_back(v);
    j["slicePoints"]   = spArr;
    return j;
}

static void deserializeTrackConfig(const ofJson& j, scRhythmBox::TrackConfig& tc) {
    if(j.contains("name"))          tc.name          = j["name"].get<std::string>();
    if(j.contains("type"))          tc.type = static_cast<scRhythmBox::TrackType>(ofClamp(j["type"].get<int>(), 0, (int)scRhythmBox::TrackType::Sub));
    if(j.contains("minimized"))     tc.minimized     = j["minimized"].get<bool>();
    if(j.contains("numBeats"))      tc.numBeats      = j["numBeats"].get<int>();
    if(j.contains("stepsPerBeat"))  tc.stepsPerBeat  = j["stepsPerBeat"].get<int>();
    if(j.contains("monoMode"))      tc.monoMode      = j["monoMode"].get<bool>();
    if(j.contains("volLatch"))      tc.volLatch       = j["volLatch"].get<bool>();
    if(j.contains("inPoint"))       tc.inPoint        = j["inPoint"].get<float>();
    if(j.contains("outPoint"))      tc.outPoint       = j["outPoint"].get<float>();
    if(j.contains("wavGrid"))       tc.wavGrid        = j["wavGrid"].get<int>();
    if(j.contains("loopEnabled"))   tc.loopEnabled    = j["loopEnabled"].get<bool>();
    if(j.contains("fixDuration"))   tc.fixDuration    = j["fixDuration"].get<bool>();
    if(j.contains("durationBeats")) tc.durationBeats  = j["durationBeats"].get<float>();
    if(j.contains("envEnabled"))    tc.envEnabled     = j["envEnabled"].get<bool>();
    if(j.contains("envAttack"))     tc.envAttack      = j["envAttack"].get<float>();
    if(j.contains("envHoldSteps"))  tc.envHoldSteps   = j["envHoldSteps"].get<int>();
    else if(j.contains("envHold"))  tc.envHoldSteps   = std::max(0, (int)std::round(j["envHold"].get<float>()));
    if(j.contains("envDecay"))      tc.envDecay       = j["envDecay"].get<float>();
    if(j.contains("envCurveA"))     tc.envCurveA      = j["envCurveA"].get<float>();
    if(j.contains("envCurveD"))     tc.envCurveD      = j["envCurveD"].get<float>();
    if(j.contains("envSustain"))    tc.envSustain     = j["envSustain"].get<float>();
    if(j.contains("envRelease"))    tc.envRelease     = j["envRelease"].get<float>();
    if(j.contains("decayRange"))    tc.decayRange     = j["decayRange"].get<float>();
    tc.durFade  = j.value("durFade", 0.005f);
    tc.durCurve = j.value("durCurve", -2.0f);
    if(j.contains("filterMode"))    tc.filterMode     = ofClamp(j["filterMode"].get<int>(), 0, 4);
    if(j.contains("filterRandom"))  tc.filterRandom   = j["filterRandom"].get<bool>();
    if(j.contains("filterRandomRange")) tc.filterRandomRange = j["filterRandomRange"].get<float>();
    if(j.contains("kickWaveType")) tc.kickWaveType = j["kickWaveType"].get<int>();
    tc.subHarm = j.value("subHarm", 0.0f);
    tc.subFMRatio = j.value("subFMRatio", 1.0f);
    tc.subFMIndex = j.value("subFMIndex", 0.0f);
    tc.subFMDecay = j.value("subFMDecay", 0.0f);
    if(j.contains("kickStartNote")) tc.kickStartNote = j["kickStartNote"].get<float>();
    if(j.contains("kickEndNote")) tc.kickEndNote = j["kickEndNote"].get<float>();
    if(j.contains("kickPitchAttack")) tc.kickPitchAttack = j["kickPitchAttack"].get<float>();
    if(j.contains("kickPitchDecay")) tc.kickPitchDecay = j["kickPitchDecay"].get<float>();
    if(j.contains("kickPitchCurve")) tc.kickPitchCurve = j["kickPitchCurve"].get<float>();
    if(j.contains("kickPMPitch")) tc.kickPMPitch = j["kickPMPitch"].get<float>();
    if(j.contains("kickPMIndex")) tc.kickPMIndex = j["kickPMIndex"].get<float>();
    if(j.contains("noiseType")) tc.noiseType = j["noiseType"].get<int>();
    if(j.contains("noiseDensity")) tc.noiseDensity = j["noiseDensity"].get<float>();
    if(j.contains("snareToneNote")) tc.snareToneNote = j["snareToneNote"].get<float>();
    if(j.contains("snareToneDecay")) tc.snareToneDecay = j["snareToneDecay"].get<float>();
    if(j.contains("snareToneLevel")) tc.snareToneLevel = j["snareToneLevel"].get<float>();
    if(j.contains("snareNoiseFreq")) tc.snareNoiseFreq = j["snareNoiseFreq"].get<float>();
    if(j.contains("snareNoiseLevel")) tc.snareNoiseLevel = j["snareNoiseLevel"].get<float>();
    if(j.contains("clickCombOctave")) tc.clickCombOctave = j["clickCombOctave"].get<int>();
    if(j.contains("lfoEnabled"))    tc.lfoEnabled     = j["lfoEnabled"].get<bool>();
    if(j.contains("lfoRate"))       tc.lfoRate        = j["lfoRate"].get<float>();
    if(j.contains("lfoDepth"))      tc.lfoDepth       = j["lfoDepth"].get<float>();
    if(j.contains("lfoShape"))      tc.lfoShape       = j["lfoShape"].get<int>();
    if(j.contains("lfoPhase"))      tc.lfoPhase       = j["lfoPhase"].get<float>();
    if(j.contains("lfoPulseWidth")) tc.lfoPulseWidth  = j["lfoPulseWidth"].get<float>();
    if(j.contains("eqEnabled"))     tc.eqEnabled      = j["eqEnabled"].get<bool>();
    if(j.contains("eqHPFreq"))      tc.eqHPFreq       = j["eqHPFreq"].get<float>();
    if(j.contains("eqHPQ"))         tc.eqHPQ          = j["eqHPQ"].get<float>();
    if(j.contains("eqPeakFreq"))    tc.eqPeakFreq     = j["eqPeakFreq"].get<float>();
    if(j.contains("eqPeakGain"))    tc.eqPeakGain     = j["eqPeakGain"].get<float>();
    if(j.contains("eqPeakQ"))       tc.eqPeakQ        = j["eqPeakQ"].get<float>();
    if(j.contains("eqLPFreq"))      tc.eqLPFreq       = j["eqLPFreq"].get<float>();
    if(j.contains("eqLPQ"))         tc.eqLPQ          = j["eqLPQ"].get<float>();
    if(j.contains("euclPulses"))    tc.euclPulses     = j["euclPulses"].get<int>();
    if(j.contains("euclSteps"))     tc.euclSteps      = j["euclSteps"].get<int>();
    if(j.contains("euclOffset"))    tc.euclOffset     = j["euclOffset"].get<int>();
    if(j.contains("accentPulses"))  tc.accentPulses   = j["accentPulses"].get<int>();
    if(j.contains("accentSteps"))   tc.accentSteps    = j["accentSteps"].get<int>();
    if(j.contains("accentOffset"))  tc.accentOffset   = j["accentOffset"].get<int>();
    if(j.contains("accentHi"))      tc.accentHi       = j["accentHi"].get<float>();
    if(j.contains("accentLo"))      tc.accentLo       = j["accentLo"].get<float>();
    if(j.contains("accentBeatVar")) tc.accentBeatVar  = j["accentBeatVar"].get<float>();
    if(j.contains("trackPitch"))        tc.trackPitch        = j["trackPitch"].get<float>();
    if(j.contains("globalVol"))         tc.globalVol         = j["globalVol"].get<float>();
    if(j.contains("globalProb"))        tc.globalProb        = j["globalProb"].get<float>();
    if(j.contains("sequenceProb"))      tc.sequenceProb      = j["sequenceProb"].get<float>();
    if(j.contains("globalStepProbSub")) tc.globalStepProbSub = j["globalStepProbSub"].get<float>();
    if(j.contains("globalCut"))         tc.globalCut         = j["globalCut"].get<float>();
    if(j.contains("globalPanOffset"))   tc.globalPanOffset   = j["globalPanOffset"].get<float>();
    if(j.contains("globalRes"))         tc.globalRes         = j["globalRes"].get<float>();
    if(j.contains("muted"))             tc.muted             = j["muted"].get<bool>();
    if(j.contains("solo"))          tc.solo           = j["solo"].get<bool>();
    if(j.contains("slicerMode"))    tc.slicerMode     = j["slicerMode"].get<bool>();
    if(j.contains("sliceFit"))      tc.sliceFit       = j["sliceFit"].get<bool>();
    if(j.contains("sliceGrid"))     tc.sliceGrid      = j["sliceGrid"].get<int>();
    if(j.contains("slicePoints")) {
        tc.slicePoints.clear();
        for(auto& v : j["slicePoints"]) tc.slicePoints.push_back(v.get<float>());
    }

    // Presets written before typed tracks existed have no `type` field. Their
    // former STEP/SLICER switch is enough to migrate them without changing the
    // saved pattern or sample data.
    if(!j.contains("type"))
        tc.type = tc.slicerMode ? scRhythmBox::TrackType::Slice
                                : scRhythmBox::TrackType::Sample;
    // In typed presets the type is authoritative. `slicerMode` survives only as
    // a wire/preset compatibility field for the legacy RhythmBoxTrack SynthDef.
    tc.slicerMode = (tc.type == scRhythmBox::TrackType::Slice);
}

// Serialize/deserialize per-slot step/shift data only
static ofJson serializeTrackData(const scRhythmBox::TrackData& td) {
    ofJson j;
    j["shift"]     = td.shift;
    j["activeTab"] = td.activeTab;

    ofJson on = ofJson::array(), vol = ofJson::array(), prob  = ofJson::array();
    ofJson probGroup = ofJson::array();
    ofJson pan = ofJson::array(), cut = ofJson::array(), res   = ofJson::array();
    ofJson spitch = ofJson::array(), srev = ofJson::array();
    ofJson sarpStep = ofJson::array(), decayOffset = ofJson::array();
    for(bool  v : td.stepOn)       on       .push_back(v);
    for(float v : td.stepVol)      vol      .push_back(v);
    for(float v : td.stepProb)     prob     .push_back(v);
    for(int   v : td.stepProbGroup) probGroup.push_back(v);
    for(float v : td.stepPan)      pan      .push_back(v);
    for(float v : td.stepCut)      cut      .push_back(v);
    for(float v : td.stepRes)      res      .push_back(v);
    for(int   v : td.stepPitch)    spitch   .push_back(v);
    for(bool  v : td.stepReverse)  srev     .push_back(v);
    for(bool  v : td.stepArp)      sarpStep .push_back(v);
    for(float v : td.stepDecayOffset) decayOffset.push_back(v);
    ofJson sarpSpeed = ofJson::array();
    for(float v : td.stepArpSpeed) sarpSpeed.push_back(v);
    j["stepOn"]       = on;
    j["stepVol"]      = vol;
    j["stepProb"]     = prob;
    j["stepProbGroup"] = probGroup;
    j["stepPan"]      = pan;
    j["stepCut"]      = cut;
    j["stepRes"]      = res;
    j["stepPitch"]    = spitch;
    j["stepReverse"]  = srev;
    j["stepArp"]      = sarpStep;
    j["stepArpSpeed"] = sarpSpeed;
    j["stepDecayOffset"] = decayOffset;
    // ARP params — per-slot
    j["arpEnabled"]       = td.arpEnabled;
    j["arpInterval"]      = td.arpInterval;
    j["arpModulo"]        = td.arpModulo;
    j["arpGateWidth"]     = td.arpGateWidth;
    j["arpSpeedMode"]     = td.arpSpeedMode;
    j["globalArpEnabled"] = td.globalArpEnabled;
    j["globalArpSpeed"]   = td.globalArpSpeed;
    ofJson shape = ofJson::array(), hiRel = ofJson::array(), combPitch = ofJson::array();
    ofJson combDecay = ofJson::array();
    for(float v : td.stepShape) shape.push_back(v);
    for(float v : td.stepHiRel) hiRel.push_back(v);
    for(float v : td.stepCombPitch) combPitch.push_back(v);
    for(float v : td.stepCombDecay) combDecay.push_back(v);
    j["stepShape"] = shape; j["stepHiRel"] = hiRel;
    j["stepCombPitch"] = combPitch;
    j["stepCombDecay"] = combDecay;
    ofJson durArr = ofJson::array();
    for(float v : td.stepDur) durArr.push_back(v);
    j["stepDur"] = durArr;
    ofJson sSlice = ofJson::array(), sSliceOn = ofJson::array();
    for(int  v : td.stepSlice)   sSlice  .push_back(v);
    for(bool v : td.stepSliceOn) sSliceOn.push_back(v);
    j["stepSlice"]   = sSlice;
    j["stepSliceOn"] = sSliceOn;
    return j;
}

static void deserializeTrackData(const ofJson& j, scRhythmBox::TrackData& td,
                                 const scRhythmBox::TrackConfig& tc) {
    if(j.contains("shift"))    td.shift    = j["shift"].get<int>();
    if(j.contains("activeTab"))td.activeTab= j["activeTab"].get<int>();
    if(td.activeTab == 12) td.activeTab = -1; // Removed tab index; old presets open with no tab.

    td.resizeSteps();
    int n = tc.getNumSteps();

    auto loadArr = [&](const char* key, std::vector<float>& vec) {
        if(j.contains(key)) {
            auto& arr = j[key];
            for(int i = 0; i < n && i < (int)arr.size(); i++)
                vec[i] = arr[i].get<float>();
        }
    };
    if(j.contains("stepOn")) {
        auto& arr = j["stepOn"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepOn[i] = arr[i].get<bool>();
    }
    loadArr("stepVol",  td.stepVol);
    loadArr("stepProb", td.stepProb);
    if(j.contains("stepProbGroup")) {
        auto& arr = j["stepProbGroup"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepProbGroup[i] = arr[i].get<int>();
    }
    loadArr("stepPan",  td.stepPan);
    loadArr("stepCut",  td.stepCut);
    loadArr("stepRes",  td.stepRes);
    if(j.contains("stepPitch")) {
        auto& arr = j["stepPitch"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepPitch[i] = arr[i].get<int>();
    }
    if(j.contains("stepReverse")) {
        auto& arr = j["stepReverse"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepReverse[i] = arr[i].get<bool>();
    }
    if(j.contains("stepArp")) {
        auto& arr = j["stepArp"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepArp[i] = arr[i].get<bool>();
    }
    if(j.contains("stepArpSpeed")) {
        auto& arr = j["stepArpSpeed"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepArpSpeed[i] = arr[i].get<float>();
    }
    loadArr("stepDecayOffset", td.stepDecayOffset);
    // ARP params — per-slot (new; missing in old presets → defaults from struct)
    if(j.contains("arpEnabled"))   td.arpEnabled   = j["arpEnabled"].get<bool>();
    if(j.contains("arpInterval"))  td.arpInterval  = j["arpInterval"].get<float>();
    if(j.contains("arpModulo"))    td.arpModulo    = j["arpModulo"].get<int>();
    if(j.contains("arpGateWidth"))     td.arpGateWidth     = j["arpGateWidth"].get<float>();
    if(j.contains("arpSpeedMode"))     td.arpSpeedMode     = j["arpSpeedMode"].get<int>();
    if(j.contains("globalArpEnabled")) td.globalArpEnabled = j["globalArpEnabled"].get<bool>();
    if(j.contains("globalArpSpeed"))   td.globalArpSpeed   = j["globalArpSpeed"].get<float>();
    loadArr("stepShape", td.stepShape);
    loadArr("stepHiRel", td.stepHiRel);
    // A preset from before the DUR tab plays every step whole, whatever was loaded before it.
    if(!j.contains("stepDur")) td.stepDur.assign(scRhythmBox::MAX_STEPS, 1.0f);
    loadArr("stepDur", td.stepDur);
    loadArr("stepCombPitch", td.stepCombPitch);
    if(tc.type == scRhythmBox::TrackType::Click) {
        for(float& v : td.stepCombPitch) {
            if(v > 12.0f) v = std::fmod(v, 12.0f);
            v = ofClamp(std::round(v), 0.0f, 12.0f);
        }
    }
    loadArr("stepCombDecay", td.stepCombDecay);
    if(j.contains("stepSlice")) {
        auto& arr = j["stepSlice"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepSlice[i] = arr[i].get<int>();
    }
    if(j.contains("stepSliceOn")) {
        auto& arr = j["stepSliceOn"];
        for(int i = 0; i < n && i < (int)arr.size(); i++)
            td.stepSliceOn[i] = arr[i].get<bool>();
    }
}

// Older RhythmBox saves may predate the dedicated numTracks field. Infer the
// count from their strongest available structural signal so zero-track startup
// does not accidentally turn those presets into empty RhythmBoxes.
static int inferRhythmBoxTrackCount(const ofJson& j, int fallback) {
    if(j.contains("numTracks"))
        return ofClamp(j["numTracks"].get<int>(), 0, scRhythmBox::MAX_TRACKS);

    if(j.contains("Tracks")) {
        try {
            const int n = j["Tracks"].is_string()
                        ? ofToInt(j["Tracks"].get<std::string>())
                        : j["Tracks"].get<int>();
            return ofClamp(n, 0, scRhythmBox::MAX_TRACKS);
        } catch(...) {
            // Continue with structural inference below.
        }
    }

    if(j.contains("trackConfigs") && j["trackConfigs"].is_array())
        return ofClamp((int)j["trackConfigs"].size(), 0, scRhythmBox::MAX_TRACKS);

    if(j.contains("slots") && j["slots"].is_array() && !j["slots"].empty()
       && j["slots"][0].is_array())
        return ofClamp((int)j["slots"][0].size(), 0, scRhythmBox::MAX_TRACKS);

    if(j.contains("samplePath")) return 1;
    return ofClamp(fallback, 0, scRhythmBox::MAX_TRACKS);
}

void scRhythmBox::serializeSlots(ofJson& j) const {
    j["browseDir"]   = browser.getSavedDir();   // portable: relative inside the data folder
    j["currentSlot"] = currentSlotP.get();
    j["numTracks"]   = numTracks;
    j["swingAmount"] = swingP.get();

    // Per-track global config (shared across all slots)
    ofJson cfgArr = ofJson::array();
    for(int ti = 0; ti < numTracks; ti++)
        cfgArr.push_back(serializeTrackConfig(trackConfigs[ti]));
    j["trackConfigs"] = cfgArr;

    // Per-track sample paths (node-global)
    ofJson pathsArr = ofJson::array();
    for(int ti = 0; ti < MAX_TRACKS; ti++)
        pathsArr.push_back(samplePaths[ti]);
    j["samplePaths"] = pathsArr;

    // Per-slot step/shift data only
    ofJson slotsArr = ofJson::array();
    for(int s = 0; s < MAX_SLOTS; s++) {
        ofJson slotJ = ofJson::array();
        const auto& slot = slots[s];
        for(int ti = 0; ti < (int)slot.tracks.size(); ti++)
            slotJ.push_back(serializeTrackData(slot.tracks[ti]));
        slotsArr.push_back(slotJ);
    }
    j["slots"] = slotsArr;
}

void scRhythmBox::deserializeSlots(const ofJson& j) {
    if(j.contains("browseDir") && j["browseDir"].is_string()) browser.loadSavedDir(j["browseDir"].get<std::string>());

    const int savedTrackCount = inferRhythmBoxTrackCount(j, numTracks);
    if(savedTrackCount != numTracks)
        setNumTracks(savedTrackCount);
    if(numTracksP.get() != savedTrackCount)
        numTracksP.set(savedTrackCount);

    // Loading a preset/project replaces the complete sample assignment. Clear
    // entries first so a shorter legacy array cannot leave samples from the
    // previously loaded RhythmBox attached to newly added tracks.
    std::fill(samplePaths.begin(), samplePaths.end(), std::string{});

    // Load per-track sample paths
    if(j.contains("samplePaths")) {
        const auto& arr = j["samplePaths"];
        for(int ti = 0; ti < MAX_TRACKS && ti < (int)arr.size(); ti++)
            samplePaths[ti] = arr[ti].get<std::string>();
    } else if(j.contains("samplePath")) {
        samplePaths[0] = j["samplePath"].get<std::string>();
    } else if(j.contains("slots") && !j["slots"].empty() && j["slots"][0].is_array()) {
        // Earliest multitrack format kept each path inside slot zero.
        const auto& slot0 = j["slots"][0];
        for(int ti = 0; ti < MAX_TRACKS && ti < (int)slot0.size(); ++ti)
            if(slot0[ti].contains("samplePath"))
                samplePaths[ti] = slot0[ti]["samplePath"].get<std::string>();
    }

    initSlots();  // resets trackConfigs and slots to defaults

    // ── Load global swing ─────────────────────────────────────────────────────
    if(j.contains("swingAmount"))
        swingP.set(ofClamp(j["swingAmount"].get<float>(), 0.0f, 0.5f));

    // ── Load per-track global config ──────────────────────────────────────────
    if(j.contains("trackConfigs")) {
        const auto& cfgArr = j["trackConfigs"];
        for(int ti = 0; ti < numTracks && ti < (int)cfgArr.size(); ti++)
            deserializeTrackConfig(cfgArr[ti], trackConfigs[ti]);
    } else if(j.contains("slots") && !j["slots"].empty()) {
        // Backward compatibility: old format stored config inside slot[0] TrackData
        const auto& slot0 = j["slots"][0];
        for(int ti = 0; ti < numTracks && ti < (int)slot0.size(); ti++)
            deserializeTrackConfig(slot0[ti], trackConfigs[ti]);
        // Also migrate swingAmount from old TrackData
        if(numTracks > 0 && slot0.size() > 0 && slot0[0].contains("swingAmount"))
            swingP.set(ofClamp(slot0[0]["swingAmount"].get<float>(), 0.0f, 0.5f));
    }

    // ── Load per-slot step/shift data ─────────────────────────────────────────
    if(j.contains("slots")) {
        const auto& slotsArr = j["slots"];
        for(int s = 0; s < MAX_SLOTS && s < (int)slotsArr.size(); s++) {
            const auto& slotJ = slotsArr[s];
            for(int ti = 0; ti < (int)slotJ.size() && ti < (int)slots[s].tracks.size(); ti++)
                deserializeTrackData(slotJ[ti], slots[s].tracks[ti], trackConfigs[ti]);
        }
    }

    int slot = j.contains("currentSlot") ? j["currentSlot"].get<int>() : 0;
    slot = ofClamp(slot, 0, MAX_SLOTS - 1);
    for(int ti = 0; ti < numTracks; ti++)
        snprintf(nameEditBuf[ti], 64, "%s", trackConfigs[ti].name.c_str());
}

void scRhythmBox::presetSave(ofJson& j) {
    flushTrackControls();
    if(trackControlsDirty) { reloadCurrentSlot(); trackControlsDirty = false; }
    for(auto& pull : trackControlPulls) pull();
    serializeSlots(j);
    for(const auto& save : controlSavers) save(j);
    timeline.save(j, "rhythmBoxTimeline");
    j["rhythmBoxPublished"] = ofJson::array();
    for(const auto& item : snapPublished) j["rhythmBoxPublished"].push_back(item.first);
    j["rhythmBoxSnapshots"] = snaps.settingsJson();
    std::vector<std::string> snapKeys;
    for(const auto& [k, h] : snapPublished) snapKeys.push_back(k);
    j["rhythmBoxSnapPublished"] = snapKeys;
    j["embedInProject"] = embedInProject.get();

    if(embedInProject.get()) {
        std::string presetPath = ofxOceanodeShared::getCurrentPresetPath();
        if(!presetPath.empty()) {
            std::string absRoot = ofToDataPath(presetPath, true);
            embedSamplesIntoJson(j, absRoot);
        }
    }
}

void scRhythmBox::loadBeforeConnections(ofJson& j) {
    pendingTrackEdits.clear();
    if(j.contains("rhythmBoxPublished") && j["rhythmBoxPublished"].is_array()) {
        const auto previous = snapPublished;
        for(const auto& item : previous)
            if(std::find(j["rhythmBoxPublished"].begin(), j["rhythmBoxPublished"].end(), item.first) == j["rhythmBoxPublished"].end())
                unpublishSnap(item.first);
        for(const auto& key : j["rhythmBoxPublished"]) if(key.is_string()) publishSnap(key.get<std::string>());
    } else {
        // Old presets could connect to any of these always-published ports.
        // Keep them alive until all connections have been restored.
        for(const auto& key : legacyControlKeys) publishSnap(key);
        legacyPublishing = true;
    }
    for(const auto& item : snapPublished) if(timeline.isHidden(item.first)) timeline.reveal(item.first);
    timeline.load(j, "rhythmBoxTimeline");
    if(j.contains("rhythmBoxSnapPublished") && j["rhythmBoxSnapPublished"].is_array())
        for(const auto& k : j["rhythmBoxSnapPublished"]) if(k.is_string()) publishSnap(k.get<std::string>());
    if(j.contains("browseDir") && j["browseDir"].is_string()) browser.loadSavedDir(j["browseDir"].get<std::string>());
    // Output ports (Out 1..N) must exist before Oceanode reconstructs connections.
    // numTracksP listener fires during presetRecallAfterSettingParameters which is
    // called AFTER connections are remade, so we must add the ports here instead.
    const int n = inferRhythmBoxTrackCount(j, numTracks);
    if(n != numTracks) setNumTracks(n);
    // Restore the clock mode before the synths are (re)built, like the Phasor.
    // Old presets have no key: stays false (free-running, as before).
    if(!j.contains(syncToTransportP.getEscapedName())) syncToTransportP = false;
    else deserializeParameter(j, syncToTransportP);
    if(!j.contains(beatOffsetP.getEscapedName())) beatOffsetP = 0.0f;
    else deserializeParameter(j, beatOffsetP);
}

void scRhythmBox::presetRecallAfterSettingParameters(ofJson& j) {
    if(j.contains("rhythmBoxSnapshots")) snaps.loadSettings(j["rhythmBoxSnapshots"]);
    appliedBox = ofJson();
    embedInProject = j.value("embedInProject", true);

    deserializeSlots(j);
    pendingTrackEdits.clear();
    for(auto* parameter : storedControls) deserializeParameter(j, *parameter);
    for(auto& pull : trackControlPulls) pull();
    trackControlsDirty = false;

    // ── 1. Load samples FIRST so getBufnum() is valid for everything below ──
    // IMPORTANT: freeAllSamples() → freeSampleForTrack() clears samplePaths[ti].
    // Snapshot paths before freeing so the reload loop still knows what to load.
    {
        std::vector<std::string> pathsToLoad = samplePaths;
        freeAllSamples();
        for(int ti = 0; ti < MAX_TRACKS; ti++) {
            if(pathsToLoad[ti].empty()) continue;
            std::string absPath = resolveToAbsolutePath(pathsToLoad[ti]);
            if(!std::filesystem::exists(absPath)) {
                // Keep the unresolved value visible/serializable instead of
                // losing it when freeAllSamples() clears samplePaths.
                samplePaths[ti] = pathsToLoad[ti];
                ofLogWarning("scRhythmBox") << "Missing sample for track " << ti
                                             << ": " << absPath;
                continue;
            }
            loadSampleForTrack(ti, absPath);   // sets samplePaths[ti] = absPath at end
        }
    }

    // ── 2. Fully rebuild existing server voices. This also frees surplus
    // voices when a recalled preset has fewer tracks—or zero tracks.
    std::vector<ofxSCServer*> serversToRebuild;
    serversToRebuild.reserve(trackSynths.size());
    for(const auto& [srv, synths] : trackSynths)
        serversToRebuild.push_back(srv);
    for(auto* srv : serversToRebuild)
        createSynth(srv);

    // ── 3. Push all params (including correct bufnum) to already-running synths
    // reloadCurrentSlot sends timing, step arrays (/n_setn — correct regardless
    // of addCharArg vs addStringArg), env params, and bufnum to every running
    // synth.  This handles the toUpdateNodes case — nodes that were already
    // connected before this preset load and whose synths serverManager will NOT
    // recreate (it only calls createSynth for toCreateNodes).
    //
    // Bus routing is intentionally NOT touched here.  serverManager owns the
    // output-bus assignment.  After presetHasLoaded it runs recomputeGraph which:
    //   • toUpdateNodes: calls setOutputBus → sends /n_set out <correctBus> ✓
    //   • toCreateNodes: calls setOutputBus then createSynth with correct buses
    //     and correct getBufnum (samples already loaded above) ✓
    //   • disconnected nodes: calls free(server) → synths freed → no hardware leak ✓
    reloadCurrentSlot();
    for(int ti = 0; ti < numTracks; ++ti) sendTypedConfigToAll(ti);
}

void scRhythmBox::macroSave(ofJson& j, string path) {
    presetSave(j);
    j["embedInProject"] = embedInProject.get();

    // A temporary save (clipboard, encapsulate, canvas undo) keeps the paths
    // presetSave wrote: its folder is deleted afterwards, and with no preset
    // open a "samples/..." path from there would resolve to nothing on paste.
    if(embedInProject.get() && scSampleEmbedding::isDurableSaveFolder(path)) {
        // Local macro (under Presets/): anchor to the shared preset root so the
        // samples path survives macro duplication. Global macro: use path directly.
        std::string absFolderPath      = ofToDataPath(path, true);
        std::string sharedPresetPath   = ofxOceanodeShared::getCurrentPresetPath();
        std::string absSharedPreset    = sharedPresetPath.empty() ? ""
                                         : ofToDataPath(sharedPresetPath, true);

        std::string absRoot;
        if(!absSharedPreset.empty() && absFolderPath.find("/Presets/") != std::string::npos)
            absRoot = absSharedPreset;
        else
            absRoot = absFolderPath;

        embedSamplesIntoJson(j, absRoot);
    }
}

void scRhythmBox::macroLoad(ofJson& j, string /*path*/) {
    embedInProject = j.value("embedInProject", true);
    loadBeforeConnections(j);
    presetRecallAfterSettingParameters(j);
}

// ════════════════════════════════════════════════════════════════════════════
// Sample embed helpers
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::embedSamplesIntoJson(ofJson& j, const std::string& folderRootAbs) {
    if(!j.contains("samplePaths") || !j["samplePaths"].is_array()) return;
    for(auto& path : j["samplePaths"]) {
        if(!path.is_string() || path.get<std::string>().empty()) continue;
        path = scSampleEmbedding::embed(resolveToAbsolutePath(path.get<std::string>()), folderRootAbs);
    }
}

std::string scRhythmBox::resolveToAbsolutePath(const std::string& inputPath) const {
    if(inputPath.rfind("samples/", 0) == 0) return scSampleEmbedding::resolve(inputPath);
    std::string s = inputPath;
    if(s.size() >= 2 && s[0] == '.' && s[1] == '/') s = s.substr(2);

    if(!s.empty() && s[0] == '/') return s;  // already absolute

    // Embedded preset samples belong to the preset being loaded, not to the
    // preset name stored when they were saved.  This keeps duplicated, moved
    // and renamed presets self-contained and also prevents a stale path from
    // loading a same-named sample from another preset that still exists.
    if(s.rfind("Presets/", 0) == 0) {
        const std::string currentPresetPath = ofxOceanodeShared::getCurrentPresetPath();
        if(!currentPresetPath.empty()) {
            const std::filesystem::path localSample =
                std::filesystem::path(ofToDataPath(currentPresetPath, true)) /
                "samples" /
                std::filesystem::path(s).filename();
            if(std::filesystem::exists(localSample))
                return localSample.string();
        }
    }

    bool isKnownRelative = (s.rfind("Macros/", 0) == 0) ||
                           (s.rfind("Presets/", 0) == 0) ||
                           (s.rfind("Supercollider/", 0) == 0);
    if(isKnownRelative) return ofToDataPath(s, true);

    std::string dataRel = ofToDataPath(s, true);
    if(std::filesystem::exists(dataRel)) return dataRel;

    return ofToDataPath("Supercollider/Samples/" + s, true);
}


// ════════════════════════════════════════════════════════════════════════════
// Track reordering helpers
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::moveTrackUp(int trackIndex) {
    if (trackIndex <= 0 || trackIndex >= numTracks) return;
    swapTracks(trackIndex, trackIndex - 1);
}

void scRhythmBox::moveTrackDown(int trackIndex) {
    if (trackIndex < 0 || trackIndex >= numTracks - 1) return;
    swapTracks(trackIndex, trackIndex + 1);
}

void scRhythmBox::swapTracks(int trackA, int trackB) {
    if (trackA < 0 || trackA >= numTracks || trackB < 0 || trackB >= numTracks || trackA == trackB) return;
    
    // Swap track configs
    std::swap(trackConfigs[trackA], trackConfigs[trackB]);
    
    // Swap sample paths
    std::swap(samplePaths[trackA], samplePaths[trackB]);
    
    // Swap waveform peaks
    std::swap(waveformPeaks[trackA], waveformPeaks[trackB]);
    std::swap(waveZoom[trackA], waveZoom[trackB]);
    std::swap(waveScroll[trackA], waveScroll[trackB]);
    if(trackA < (int)currentStep.size() && trackB < (int)currentStep.size())
        std::swap(currentStep[trackA], currentStep[trackB]);
    
    // Swap name edit buffers
    char tempName[64];
    strcpy(tempName, nameEditBuf[trackA]);
    strcpy(nameEditBuf[trackA], nameEditBuf[trackB]);
    strcpy(nameEditBuf[trackB], tempName);
    
    // Swap track data in all slots
    for (auto& slot : slots) {
        if (trackA < (int)slot.tracks.size() && trackB < (int)slot.tracks.size()) {
            std::swap(slot.tracks[trackA], slot.tracks[trackB]);
        }
    }
    
    // Swap sample buffers
    std::swap(trackBufs[trackA], trackBufs[trackB]);
    
    // Update node parameters
    auto tv = transposeP.get();
    auto vv = globalVolP.get();
    auto pv = globalProbP.get();
    auto mv = muteP.get();
    auto sv = soloP.get();
    auto sps = globalStepProbSubP.get();
    auto gc = globalCutP.get();
    auto gp = globalPanOffsetP.get();
    auto grp = globalResP.get();
    
    if (trackA < (int)tv.size() && trackB < (int)tv.size()) {
        std::swap(tv[trackA], tv[trackB]);
        std::swap(vv[trackA], vv[trackB]);
        std::swap(pv[trackA], pv[trackB]);
        std::swap(mv[trackA], mv[trackB]);
        std::swap(sv[trackA], sv[trackB]);
        if(trackB < (int)sps.size()) std::swap(sps[trackA], sps[trackB]);
        if(trackB < (int)gc.size())  std::swap(gc[trackA], gc[trackB]);
        if(trackB < (int)gp.size())  std::swap(gp[trackA], gp[trackB]);
        if(trackB < (int)grp.size()) std::swap(grp[trackA], grp[trackB]);
        
        transposeP.set(tv);
        globalVolP.set(vv);
        globalProbP.set(pv);
        muteP.set(mv);
        soloP.set(sv);
        globalStepProbSubP.set(sps);
        globalCutP.set(gc);
        globalPanOffsetP.set(gp);
        globalResP.set(grp);
    }
    
    // Recreate synths for both tracks to ensure proper bus routing
    for(auto* srv : activeGraphServers()) {
        
        // Free and recreate synths for both tracks
        if (trackSynths.count(srv) && trackA < (int)trackSynths[srv].size() && trackSynths[srv][trackA]) {
            trackSynths[srv][trackA]->free();
            delete trackSynths[srv][trackA];
            trackSynths[srv][trackA] = nullptr;
        }
        if (trackSynths.count(srv) && trackB < (int)trackSynths[srv].size() && trackSynths[srv][trackB]) {
            trackSynths[srv][trackB]->free();
            delete trackSynths[srv][trackB];
            trackSynths[srv][trackB] = nullptr;
        }
        
        createTrackSynth(srv, trackA);
        createTrackSynth(srv, trackB);
    }
}

// Restore the whole box at runtime: tracks, slot data, samples and synths.
// keepLoaded retains samples that are already loaded.
void scRhythmBox::applyBoxState(const ofJson& j, bool keepLoaded) {
    const std::vector<std::string> loadedBefore = samplePaths;
    // 1. Update output port count. Legacy projects without numTracks are
    // inferred from Tracks, trackConfigs, or the first slot.
    const int projectTrackCount = inferRhythmBoxTrackCount(j, numTracks);
    if(projectTrackCount != numTracks) {
        ofLogVerbose("scRhythmBox::applyBoxState") << "  setNumTracks(" << projectTrackCount << ")";
        setNumTracks(projectTrackCount);
        numTracksP.set(projectTrackCount);
    }

    // 2. Load all data into memory (trackConfigs, slots, samplePaths, swing)
    ofLogVerbose("scRhythmBox::applyBoxState") << "  deserializeSlots...";
    deserializeSlots(j);
    ofLogVerbose("scRhythmBox::applyBoxState") << "  after deserialize: numTracks=" << numTracks
        << "  slots[0].tracks.size()=" << slots[0].tracks.size();

    // 3. Load samples so getBufnum() is valid when synths are created
    ofLogVerbose("scRhythmBox::applyBoxState") << "  loading samples...";
    {
        // a snapshot keeps the samples that stay (no gap): only the changed ones load
        std::vector<std::string> pathsToLoad = samplePaths;
        if(!keepLoaded) freeAllSamples();
        int loaded = 0;
        for(int ti = 0; ti < MAX_TRACKS; ti++) {
            if(keepLoaded) {
                const bool same = pathsToLoad[ti].empty() ? loadedBefore[ti].empty()
                                : resolveToAbsolutePath(pathsToLoad[ti]) == loadedBefore[ti];
                if(same) { samplePaths[ti] = loadedBefore[ti]; continue; }
                if(!loadedBefore[ti].empty()) freeSampleForTrack(ti);
            }
            if(pathsToLoad[ti].empty()) continue;
            std::string absPath = resolveToAbsolutePath(pathsToLoad[ti]);
            if(!std::filesystem::exists(absPath)) {
                samplePaths[ti] = pathsToLoad[ti];
                continue;
            }
            loadSampleForTrack(ti, absPath);
            loaded++;
        }
        ofLogVerbose("scRhythmBox::applyBoxState") << "  loaded " << loaded << " samples";
    }

    // 4. Recreate all SC synths from scratch with the loaded data.
    ofLogVerbose("scRhythmBox::applyBoxState") << "  recreating synths for " << activeGraphServers().size() << " server(s)...";
    for(auto* srv : activeGraphServers()) createSynth(srv);

    // 5. Apply saved slot index
    if(j.contains("currentSlot")) {
        int slot = ofClamp(j["currentSlot"].get<int>(), 0, MAX_SLOTS - 1);
        ofLogVerbose("scRhythmBox::applyBoxState") << "  setting currentSlot=" << slot;
        currentSlotP.set(slot);
    }
    reloadCurrentSlot();
}

// ════════════════════════════════════════════════════════════════════════════
// Snapshots
// ════════════════════════════════════════════════════════════════════════════

ofJson scRhythmBox::captureSnapshot() const {
    ofJson j;
    serializeSlots(j);
    j[masterVolP.getEscapedName()] = masterVolP.get();
    j.erase("browseDir");   // the browser's folder is not the sound
    return j;
}

// The arrival's box at the switch point (whole: tracks, samples, slots);
// Swing glides
void scRhythmBox::applySnapshot(const ofJson& a, const ofJson& b, float t, bool sw) {
    if(!a.is_object() || !b.is_object()) return;
    const ofJson& side = sw ? b : a;
    if(side != appliedBox) {
        appliedBox = side;
        if(side != captureSnapshot()) applyBoxState(side, true);   // (a glide starts from here)
    }
    const auto masterKey = masterVolP.getEscapedName();
    if(a.contains(masterKey) && b.contains(masterKey))
        masterVolP = scSnapshots::blendValue(a[masterKey], b[masterKey], t, sw).get<float>();
    if(t > 0.0f && t < 1.0f && a.contains("swingAmount") && b.contains("swingAmount")) {
        const float v = ofLerp(a["swingAmount"].get<float>(), b["swingAmount"].get<float>(), t);
        if(std::abs(v - swingP.get()) > 1e-5f) swingP.set(v);
    }
}

// Five grooves on the built-in drums (no samples needed)
std::vector<ofJson> scRhythmBox::factorySnapshots() const {
    static const char* src = R"JSON([
 {"name": "Init", "swing": 0.0, "tracks": [["Kick", 2, ""], ["Snare", 4, ""], ["Hat", 5, ""], ["Noise", 3, ""]]},
 {"name": "Four on the Floor", "swing": 0.0, "tracks": [
   ["Kick", 2, "x...x...x...x..."], ["Snare", 4, "....x.......x..."], ["Hat", 5, "..x...x...x...x."], ["Noise", 3, ""]]},
 {"name": "Breakbeat", "swing": 0.08, "tracks": [
   ["Kick", 2, "x.....x...x....."], ["Snare", 4, "....x.......x..x"], ["Hat", 5, "x.x.x.x.x.x.x.x."], ["Noise", 3, "..............x."]]},
 {"name": "Half-time", "swing": 0.2, "tracks": [
   ["Kick", 2, "x.........x....."], ["Snare", 4, "........x......."], ["Hat", 5, "x.x.x.x.x.x.x.x."], ["Noise", 3, ""]]},
 {"name": "Shuffle", "swing": 0.35, "tracks": [
   ["Kick", 2, "x.....x.x......."], ["Snare", 4, "....x.......x..."], ["Hat", 5, "xxxxxxxxxxxxxxxx"], ["Noise", 3, "......x.......x."]]}
])JSON";
    std::vector<ofJson> out;
    for(const auto& p : ofJson::parse(src)) {
        const auto& tracks = p["tracks"];
        ofJson j;
        j["name"] = p["name"];
        j["numTracks"] = (int)tracks.size();
        j["currentSlot"] = 0;
        j["swingAmount"] = p["swing"];
        j["samplePaths"] = std::vector<std::string>(MAX_TRACKS, "");
        ofJson cfg = ofJson::array(), slot = ofJson::array();
        for(const auto& tr : tracks) {
            cfg.push_back({{"name", tr[0]}, {"type", tr[1]}, {"numBeats", 4}, {"stepsPerBeat", 4}});
            std::vector<bool> on;
            for(char c : tr[2].get<std::string>()) on.push_back(c == 'x');
            on.resize(16, false);
            slot.push_back({{"stepOn", on}});
        }
        j["trackConfigs"] = cfg;
        j["slots"] = ofJson::array({slot});
        out.push_back(j);
    }
    return out;
}

// Snapshot / Morph...: published to the node from their right-click menu
void scRhythmBox::publishSnap(const std::string& key) {
    for(auto& pull : trackControlPulls) pull();
    auto it = snapParams.find(key);
    if(it == snapParams.end() || snapPublished.count(key)) return;
    if(getParameterGroup().contains(key)) return;
    snapPublished[key] = it->second();
    parameterGroupChanged.notify(this);
}

void scRhythmBox::unpublishSnap(const std::string& key) {
    auto it = snapPublished.find(key);
    if(it == snapPublished.end() || it->second->hasInConnection() || it->second->hasOutConnections()) return;
    removeParameter(it->second->getEscapedName());
    snapPublished.erase(it);
    parameterGroupChanged.notify(this);
}

void scRhythmBox::controlMenuItems(const std::string& key, bool withValue) {
    for(auto& pull : trackControlPulls) pull();
    auto value = controlValues.find(key);
    if(withValue && value != controlValues.end()) {
        auto* p = value->second;
        scTyped::field(key, [p](){ return p->toString(); }, [p](const std::string& text){ p->fromString(ofTrim(text)); }, false);
    }
    auto it = snapPublished.find(key);
    if(timeline.isHidden(key)) { if(ImGui::MenuItem("Publish to Node GUI")) timeline.reveal(key); }
    else if(it == snapPublished.end()) { if(ImGui::MenuItem("Publish to Node GUI")) publishSnap(key); }
    else if(it->second->hasInConnection() || it->second->hasOutConnections()) ImGui::TextDisabled("Disconnect it to unpublish");
    else if(ImGui::MenuItem("Unpublish from Node")) timeline.unpublish(key);
    timeline.menuItems(key);
}

void scRhythmBox::snapMenu(const std::string& key) {
    timeline.mark(key);
    if(snapPublished.count(key)) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y - 1.0f), ImVec2(b.x, b.y - 1.0f), ImGui::GetColorU32(ImGuiCol_Text), 1.0f);
    }
    if(!ImGui::BeginPopupContextItem(("##rbSnap" + key).c_str())) return;
    controlMenuItems(key);
    ImGui::EndPopup();
}

void scRhythmBox::drawGlobalControls() {
    float zoom = ofxOceanodeShared::getZoomLevel();
    if(ImGui::Button("Parameters")) ImGui::OpenPopup("##rhythmControls");
    if(ImGui::BeginPopup("##rhythmControls")) {
        for(const auto& key : legacyControlKeys) if(ImGui::BeginMenu(key.c_str())) {
            controlMenuItems(key);
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 14 * zoom);

    // In Sync To Transport mode the global transport drives play/stop/position:
    // the node's own Play / Stop / Reset are disabled (the synths ignore them).
    const bool transportLocked = isSyncing();
    if(transportLocked) ImGui::BeginDisabled();

    // Play button (green when active)
    bool playing = playSeq.get();
    if(transportLocked) playing = getFrameTransportState().current.isPlaying;
    if(playing) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.6f, 0.15f, 1.0f));
    if(windowControl("Play", [&](){ return ImGui::Button(playing ? "|| Pause" : "|> Play"); })) {
        playSeq.set(!playing);
    }
    if(playing) ImGui::PopStyleColor();

    ImGui::SameLine(0, 6 * zoom);

    // Stop button
    if(ImGui::Button("[] Stop")) {
        playSeq.set(false);
        // Also send reset so playhead returns to step 0
        resetSeq.set(1);
        resetSeq.set(0);
    }

    ImGui::SameLine(0, 6);

    // Reset button — pulses resetSeq 0→1→0 (one reset-counter increment in SC)
    if(windowControl("Reset", [&](){ return ImGui::Button("Reset"); })) {
        resetSeq.set(1);
        resetSeq.set(0);
    }
    if(transportLocked) {
        ImGui::EndDisabled();
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Synced to the global transport (inspector: Sync To Transport).\n"
                              "Play / Stop / Reset follow the transport.");
    }

    ImGui::SameLine(0, 20);

    // Master volume slider
    ImGui::TextUnformatted("Vol:");
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(100.0f);
    float mv = masterVolP.get();
    if(windowControl("MasterVol", [&](){ return ImGui::SliderFloat("##mastervol", &mv, 0.0f, 2.0f, "%.2f"); })) {
        masterVolP.set(mv);
    }
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Master output volume (all tracks)\n0..1 = attenuate, 1..2 = boost");

    ImGui::SameLine(0, 14);
    ImGui::TextUnformatted("Transpose:");
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(100.0f);
    float gt = globalTransposeP.get();
    if(windowControl("GTranspose", [&](){ return ImGui::SliderFloat("##gtranspose", &gt, -24.0f, 24.0f, "%.1f st"); })) {
        globalTransposeP.set(gt);
    }
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Global semitone offset added to all track transposes");

    ImGui::SameLine(0, 14);
    ImGui::TextUnformatted("Speed:");
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(60.0f);
    float sx = speedXP.get();
    if(windowControl("speedX", [&](){ return ImGui::DragFloat("##speedx", &sx, 0.01f, 0.01f, 16.0f, "%.2fx"); })) {
        speedXP.set(ofClamp(sx, 0.01f, 16.0f));
    }
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("Sequence speed multiplier (1 = tempo, 2 = double, 0.5 = half, 1.5 ...)\n"
                          "Steps, arps, beat LFOs and fitted slices all follow it.\n"
                          "Double-click or Ctrl+click to type a value.");

    ImGui::SameLine(0, 14);
    ImGui::TextUnformatted("StepProb:");
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(100.0f);
    // StepProb: show the first track's value as representative; editing sets all tracks
    {
        auto spv = globalStepProbSubP.get();
        float spFirst = spv.empty() ? 0.0f : spv[0];
        if(windowControl("StepProb", [&](){ return ImGui::SliderFloat("##gstepprob", &spFirst, 0.0f, 1.0f, "%.2f"); })) {
            spv.assign(numTracks, spFirst);
            globalStepProbSubP.set(spv);
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Global step-probability reduction (subtracts from per-step prob before gate)\n0 = no reduction, 1 = all steps silenced");
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Sync To Transport
// ════════════════════════════════════════════════════════════════════════════

void scRhythmBox::handleSyncChanged(bool on) {
    if(on) {
        // Start from scratch: the first poll anchors every track (hard) at the
        // current transport position. "sync"=1 is sent with that anchor (same
        // timetag), so the synths switch clocks exactly at the anchor instant.
        follower.reset();
        for(auto& item : syncJoined) std::fill(item.second.begin(), item.second.end(), false);
        for(int ti = 0; ti < MAX_TRACKS; ti++) {
            stepClocks[ti].reset();
            syncSpb[ti] = -1;
            syncNs[ti]  = -1;
            needHard[ti] = true;
        }
        syncBpm = getFrameTransportState().current.bpm;
    } else {
        // Back to the free clock. It kept running in the background with the
        // node's own Play state (Play/Reset are still forwarded to SC while
        // syncing, the synths just ignore them), so it simply resumes from
        // wherever it is, at the node's BPM.
        // Timetag it no earlier than the last anchor sent: anchors go out ahead
        // of time (server latency, pre-sent loop wraps), and an untimed sync=0
        // could otherwise be overridden by one of them landing afterwards.
        scTransportSync::Anchor off;
        off.steadyTimeUs = std::max(getFrameTransportState().current.steadyTimeUs, lastAnchorUs);
        if(off.steadyTimeUs == lastAnchorUs) off.oscTimetag = lastAnchorTimetag;
        scTransportSync::AnchorScope scope(off);
        for(auto& [srv, synths] : trackSynths)
            for(auto* s : synths)
                if(s) {
                    scSynthControlBatch controls(s, srv);
                    controls.set("sync", 0.0f);
                    controls.set("run",  0.0f);
                    controls.set("bpm",  currentBpm * speedX());
                    controls.send();
                }
    }
}

void scRhythmBox::updateTransportSync() {
    const auto frame = getFrameTransportState();
    const double offset = beatOffsetP.get();

    // Pattern geometry (Steps/Beat, Beats) may change from the GUI, a slot
    // switch, a preset or a track swap: re-anchor that track, hard.
    for(int ti = 0; ti < numTracks && ti < MAX_TRACKS; ti++) {
        const TrackConfig& tc = trackConfigs[ti];
        const int spb = std::max(1, tc.stepsPerBeat);
        const int ns  = std::max(1, tc.getNumSteps());
        if(syncSpb[ti] != spb || syncNs[ti] != ns) {
            syncSpb[ti] = spb;
            syncNs[ti]  = ns;
            stepClocks[ti].setPatternLength((double)ns);
            needHard[ti] = true;
            follower.requestAnchor();
        }
    }

    for(const auto& a : follower.poll(frame))
        sendAnchor(a);

    // Playhead: computed from the transport beat (no SC read-back lag).
    const double beat = frame.current.beatPosition;
    for(int ti = 0; ti < numTracks && ti < (int)currentStep.size(); ti++) {
        const double pos = (beat + offset) * speedX() * std::max(1, syncSpb[ti]);
        const double ns  = std::max(1, syncNs[ti]);
        currentStep[ti] = (int)std::floor(scTransportSync::positiveMod(std::floor(pos), ns));
    }
}

void scRhythmBox::sendAnchor(const scTransportSync::Anchor& a) {
    const double offset = beatOffsetP.get();
    syncBpm = a.bpm;
    if(a.steadyTimeUs >= lastAnchorUs) {
        lastAnchorUs = a.steadyTimeUs;
        lastAnchorTimetag = a.oscTimetag;
    }
    anchorIdCounter += 1.0;

    // A synth not confirmed by /n_go yet would store these sets and flush them
    // later WITHOUT the timetag: skip it and anchor it (hard) next frame.
    std::vector<bool> trackPending(numTracks, false);
    for(auto& [srv, synths] : trackSynths)
        for(int ti = 0; ti < numTracks && ti < (int)synths.size(); ti++)
            if(synths[ti] && !synths[ti]->isCreated()) trackPending[ti] = true;

    std::vector<scTransportSync::StepAnchor> anchors(numTracks);
    std::vector<bool> fire(numTracks, false);
    bool anyPending = false;
    for(int ti = 0; ti < numTracks && ti < MAX_TRACKS; ti++) {
        const double stepPos = (a.beat + offset) * speedX() * std::max(1, syncSpb[ti]);
        anchors[ti] = stepClocks[ti].make(stepPos, a.discontinuity || needHard[ti], a.playing);
        const bool hard = anchors[ti].hard || needHard[ti];
        if(hard) hardCounters[ti] += 1.0;
        fire[ti] = hard && anchors[ti].fire;
        needHard[ti] = false;
        anyPending = anyPending || trackPending[ti];
    }

    {
        scTransportSync::AnchorScope scope(a);
        for(auto& [srv, synths] : trackSynths) {
            for(int ti = 0; ti < numTracks && ti < (int)synths.size(); ti++) {
                auto* s = synths[ti];
                if(!s || !s->isCreated()) continue;
                scSynthControlBatch controls(s, srv);
                controls.set("sync",       1.0f);
                controls.set("bpm",        a.bpm * speedX());
                controls.set("run",        a.playing ? 1.0f : 0.0f);
                controls.set("anchorPos",  anchors[ti].pos);
                auto& joined = syncJoined[srv];
                joined.resize(MAX_TRACKS, false);
                const double stepPos = (a.beat + offset) * speedX() * std::max(1, syncSpb[ti]);
                const double frac = stepPos - std::floor(stepPos);
                const bool joinFire = !joined[ti] && a.playing && (frac < 1e-4 || frac > 1.0 - 1e-4);
                controls.set("anchorFire", (fire[ti] || joinFire) ? 1.0f : 0.0f);
                controls.set("anchorHard", hardCounters[ti]);
                controls.set("anchorId",   anchorIdCounter);   // last: starts the new anchor
                controls.send();
                joined[ti] = true;
            }
        }
    }
    if(anyPending) follower.requestAnchor();
}


void scRhythmBox::initializeTrackControls() {
    for(int ti = 0; ti < MAX_TRACKS; ++ti) {
        bindTrackControl(ti, "numBeats", 1, 16,
            [this, ti](){ return trackConfigs[ti].numBeats; }, [this, ti](const auto& v){ trackConfigs[ti].numBeats = v; });
        bindTrackControl(ti, "stepsPerBeat", 1, 16,
            [this, ti](){ return trackConfigs[ti].stepsPerBeat; }, [this, ti](const auto& v){ trackConfigs[ti].stepsPerBeat = v; });
        bindTrackControl(ti, "monoMode", false, true,
            [this, ti](){ return trackConfigs[ti].monoMode; }, [this, ti](const auto& v){ trackConfigs[ti].monoMode = v; });
        bindTrackControl(ti, "volLatch", false, true,
            [this, ti](){ return trackConfigs[ti].volLatch; }, [this, ti](const auto& v){ trackConfigs[ti].volLatch = v; });
        bindTrackControl(ti, "inPoint", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].inPoint; }, [this, ti](const auto& v){ trackConfigs[ti].inPoint = v; });
        bindTrackControl(ti, "outPoint", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].outPoint; }, [this, ti](const auto& v){ trackConfigs[ti].outPoint = v; });
        bindTrackControl(ti, "loopEnabled", false, true,
            [this, ti](){ return trackConfigs[ti].loopEnabled; }, [this, ti](const auto& v){ trackConfigs[ti].loopEnabled = v; });
        bindTrackControl(ti, "fixDuration", false, true,
            [this, ti](){ return trackConfigs[ti].fixDuration; }, [this, ti](const auto& v){ trackConfigs[ti].fixDuration = v; });
        bindTrackControl(ti, "durationBeats", 0.125f, 64.0f,
            [this, ti](){ return trackConfigs[ti].durationBeats; }, [this, ti](const auto& v){ trackConfigs[ti].durationBeats = v; });
        bindTrackControl(ti, "wavGrid", 0, 64,
            [this, ti](){ return trackConfigs[ti].wavGrid; }, [this, ti](const auto& v){ trackConfigs[ti].wavGrid = v; });
        bindTrackControl(ti, "envEnabled", false, true,
            [this, ti](){ return trackConfigs[ti].envEnabled; }, [this, ti](const auto& v){ trackConfigs[ti].envEnabled = v; });
        bindTrackControl(ti, "envAttack", 0.0f, 8.0f,
            [this, ti](){ return trackConfigs[ti].envAttack; }, [this, ti](const auto& v){ trackConfigs[ti].envAttack = v; });
        bindTrackControl(ti, "envHoldSteps", 0, 64,
            [this, ti](){ return trackConfigs[ti].envHoldSteps; }, [this, ti](const auto& v){ trackConfigs[ti].envHoldSteps = v; });
        bindTrackControl(ti, "envDecay", 0.0001f, 8.0f,
            [this, ti](){ return trackConfigs[ti].envDecay; }, [this, ti](const auto& v){ trackConfigs[ti].envDecay = v; });
        bindTrackControl(ti, "envCurveA", -8.0f, 8.0f,
            [this, ti](){ return trackConfigs[ti].envCurveA; }, [this, ti](const auto& v){ trackConfigs[ti].envCurveA = v; });
        bindTrackControl(ti, "envCurveD", -8.0f, 8.0f,
            [this, ti](){ return trackConfigs[ti].envCurveD; }, [this, ti](const auto& v){ trackConfigs[ti].envCurveD = v; });
        bindTrackControl(ti, "envSustain", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].envSustain; }, [this, ti](const auto& v){ trackConfigs[ti].envSustain = v; });
        bindTrackControl(ti, "envRelease", 0.0001f, 8.0f,
            [this, ti](){ return trackConfigs[ti].envRelease; }, [this, ti](const auto& v){ trackConfigs[ti].envRelease = v; });
        bindTrackControl(ti, "filterMode", 0, 4,
            [this, ti](){ return trackConfigs[ti].filterMode; }, [this, ti](const auto& v){ trackConfigs[ti].filterMode = v; });
        bindTrackControl(ti, "filterRandom", false, true,
            [this, ti](){ return trackConfigs[ti].filterRandom; }, [this, ti](const auto& v){ trackConfigs[ti].filterRandom = v; });
        bindTrackControl(ti, "filterRandomRange", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].filterRandomRange; }, [this, ti](const auto& v){ trackConfigs[ti].filterRandomRange = v; });
        bindTrackControl(ti, "subHarm", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].subHarm; }, [this, ti](const auto& v){ trackConfigs[ti].subHarm = v; });
        bindTrackControl(ti, "subFMRatio", 0.125f, 16.0f,
            [this, ti](){ return trackConfigs[ti].subFMRatio; }, [this, ti](const auto& v){ trackConfigs[ti].subFMRatio = v; });
        bindTrackControl(ti, "subFMIndex", 0.0f, 20.0f,
            [this, ti](){ return trackConfigs[ti].subFMIndex; }, [this, ti](const auto& v){ trackConfigs[ti].subFMIndex = v; });
        bindTrackControl(ti, "subFMDecay", 0.0f, 4.0f,
            [this, ti](){ return trackConfigs[ti].subFMDecay; }, [this, ti](const auto& v){ trackConfigs[ti].subFMDecay = v; });
        bindTrackControl(ti, "kickWaveType", 0, 1,
            [this, ti](){ return trackConfigs[ti].kickWaveType; }, [this, ti](const auto& v){ trackConfigs[ti].kickWaveType = v; });
        bindTrackControl(ti, "kickStartNote", 12.0f, 127.0f,
            [this, ti](){ return trackConfigs[ti].kickStartNote; }, [this, ti](const auto& v){ trackConfigs[ti].kickStartNote = v; });
        bindTrackControl(ti, "kickEndNote", 12.0f, 127.0f,
            [this, ti](){ return trackConfigs[ti].kickEndNote; }, [this, ti](const auto& v){ trackConfigs[ti].kickEndNote = v; });
        bindTrackControl(ti, "kickPitchAttack", 0.0001f, 1.0f,
            [this, ti](){ return trackConfigs[ti].kickPitchAttack; }, [this, ti](const auto& v){ trackConfigs[ti].kickPitchAttack = v; });
        bindTrackControl(ti, "kickPitchDecay", 0.0001f, 4.0f,
            [this, ti](){ return trackConfigs[ti].kickPitchDecay; }, [this, ti](const auto& v){ trackConfigs[ti].kickPitchDecay = v; });
        bindTrackControl(ti, "kickPitchCurve", -40.0f, 40.0f,
            [this, ti](){ return trackConfigs[ti].kickPitchCurve; }, [this, ti](const auto& v){ trackConfigs[ti].kickPitchCurve = v; });
        bindTrackControl(ti, "kickPMPitch", -48.0f, 48.0f,
            [this, ti](){ return trackConfigs[ti].kickPMPitch; }, [this, ti](const auto& v){ trackConfigs[ti].kickPMPitch = v; });
        bindTrackControl(ti, "kickPMIndex", 0.0f, 64.0f,
            [this, ti](){ return trackConfigs[ti].kickPMIndex; }, [this, ti](const auto& v){ trackConfigs[ti].kickPMIndex = v; });
        bindTrackControl(ti, "noiseType", 0, 3,
            [this, ti](){ return trackConfigs[ti].noiseType; }, [this, ti](const auto& v){ trackConfigs[ti].noiseType = v; });
        bindTrackControl(ti, "noiseDensity", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].noiseDensity; }, [this, ti](const auto& v){ trackConfigs[ti].noiseDensity = v; });
        bindTrackControl(ti, "snareToneNote", 24.0f, 96.0f,
            [this, ti](){ return trackConfigs[ti].snareToneNote; }, [this, ti](const auto& v){ trackConfigs[ti].snareToneNote = v; });
        bindTrackControl(ti, "snareToneDecay", 0.01f, 2.0f,
            [this, ti](){ return trackConfigs[ti].snareToneDecay; }, [this, ti](const auto& v){ trackConfigs[ti].snareToneDecay = v; });
        bindTrackControl(ti, "snareToneLevel", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].snareToneLevel; }, [this, ti](const auto& v){ trackConfigs[ti].snareToneLevel = v; });
        bindTrackControl(ti, "snareNoiseFreq", 100.0f, 10000.0f,
            [this, ti](){ return trackConfigs[ti].snareNoiseFreq; }, [this, ti](const auto& v){ trackConfigs[ti].snareNoiseFreq = v; });
        bindTrackControl(ti, "snareNoiseLevel", 0.0f, 2.0f,
            [this, ti](){ return trackConfigs[ti].snareNoiseLevel; }, [this, ti](const auto& v){ trackConfigs[ti].snareNoiseLevel = v; });
        bindTrackControl(ti, "clickCombOctave", 0, 10,
            [this, ti](){ return trackConfigs[ti].clickCombOctave; }, [this, ti](const auto& v){ trackConfigs[ti].clickCombOctave = v; });
        bindTrackControl(ti, "eqEnabled", false, true,
            [this, ti](){ return trackConfigs[ti].eqEnabled; }, [this, ti](const auto& v){ trackConfigs[ti].eqEnabled = v; });
        bindTrackControl(ti, "eqHPFreq", 20.0f, 18000.0f,
            [this, ti](){ return trackConfigs[ti].eqHPFreq; }, [this, ti](const auto& v){ trackConfigs[ti].eqHPFreq = v; });
        bindTrackControl(ti, "eqHPQ", 0.1f, 4.0f,
            [this, ti](){ return trackConfigs[ti].eqHPQ; }, [this, ti](const auto& v){ trackConfigs[ti].eqHPQ = v; });
        bindTrackControl(ti, "eqPeakFreq", 20.0f, 20000.0f,
            [this, ti](){ return trackConfigs[ti].eqPeakFreq; }, [this, ti](const auto& v){ trackConfigs[ti].eqPeakFreq = v; });
        bindTrackControl(ti, "eqPeakGain", -24.0f, 24.0f,
            [this, ti](){ return trackConfigs[ti].eqPeakGain; }, [this, ti](const auto& v){ trackConfigs[ti].eqPeakGain = v; });
        bindTrackControl(ti, "eqPeakQ", 0.1f, 8.0f,
            [this, ti](){ return trackConfigs[ti].eqPeakQ; }, [this, ti](const auto& v){ trackConfigs[ti].eqPeakQ = v; });
        bindTrackControl(ti, "eqLPFreq", 200.0f, 20000.0f,
            [this, ti](){ return trackConfigs[ti].eqLPFreq; }, [this, ti](const auto& v){ trackConfigs[ti].eqLPFreq = v; });
        bindTrackControl(ti, "eqLPQ", 0.1f, 4.0f,
            [this, ti](){ return trackConfigs[ti].eqLPQ; }, [this, ti](const auto& v){ trackConfigs[ti].eqLPQ = v; });
        bindTrackControl(ti, "euclPulses", 0, 64,
            [this, ti](){ return trackConfigs[ti].euclPulses; }, [this, ti](const auto& v){ trackConfigs[ti].euclPulses = v; });
        bindTrackControl(ti, "euclSteps", 1, 64,
            [this, ti](){ return trackConfigs[ti].euclSteps; }, [this, ti](const auto& v){ trackConfigs[ti].euclSteps = v; });
        bindTrackControl(ti, "euclOffset", 0, 63,
            [this, ti](){ return trackConfigs[ti].euclOffset; }, [this, ti](const auto& v){ trackConfigs[ti].euclOffset = v; });
        bindTrackControl(ti, "accentPulses", 0, 64,
            [this, ti](){ return trackConfigs[ti].accentPulses; }, [this, ti](const auto& v){ trackConfigs[ti].accentPulses = v; });
        bindTrackControl(ti, "accentSteps", 1, 64,
            [this, ti](){ return trackConfigs[ti].accentSteps; }, [this, ti](const auto& v){ trackConfigs[ti].accentSteps = v; });
        bindTrackControl(ti, "accentOffset", 0, 63,
            [this, ti](){ return trackConfigs[ti].accentOffset; }, [this, ti](const auto& v){ trackConfigs[ti].accentOffset = v; });
        bindTrackControl(ti, "accentHi", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].accentHi; }, [this, ti](const auto& v){ trackConfigs[ti].accentHi = v; });
        bindTrackControl(ti, "accentLo", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].accentLo; }, [this, ti](const auto& v){ trackConfigs[ti].accentLo = v; });
        bindTrackControl(ti, "accentBeatVar", 0.0f, 0.3f,
            [this, ti](){ return trackConfigs[ti].accentBeatVar; }, [this, ti](const auto& v){ trackConfigs[ti].accentBeatVar = v; });
        bindTrackControl(ti, "trackPitch", -24.0f, 24.0f,
            [this, ti](){ return trackConfigs[ti].trackPitch; }, [this, ti](const auto& v){ trackConfigs[ti].trackPitch = v; });
        bindTrackControl(ti, "globalVol", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].globalVol; }, [this, ti](const auto& v){ trackConfigs[ti].globalVol = v; });
        bindTrackControl(ti, "globalProb", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].globalProb; }, [this, ti](const auto& v){ trackConfigs[ti].globalProb = v; });
        bindTrackControl(ti, "sequenceProb", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].sequenceProb; }, [this, ti](const auto& v){ trackConfigs[ti].sequenceProb = v; });
        bindTrackControl(ti, "globalStepProbSub", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].globalStepProbSub; }, [this, ti](const auto& v){ trackConfigs[ti].globalStepProbSub = v; });
        bindTrackControl(ti, "globalCut", -1.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].globalCut; }, [this, ti](const auto& v){ trackConfigs[ti].globalCut = v; });
        bindTrackControl(ti, "globalPanOffset", -1.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].globalPanOffset; }, [this, ti](const auto& v){ trackConfigs[ti].globalPanOffset = v; });
        bindTrackControl(ti, "globalRes", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].globalRes; }, [this, ti](const auto& v){ trackConfigs[ti].globalRes = v; });
        bindTrackControl(ti, "lfoEnabled", false, true,
            [this, ti](){ return trackConfigs[ti].lfoEnabled; }, [this, ti](const auto& v){ trackConfigs[ti].lfoEnabled = v; });
        bindTrackControl(ti, "lfoRate", 0.0625f, 64.0f,
            [this, ti](){ return trackConfigs[ti].lfoRate; }, [this, ti](const auto& v){ trackConfigs[ti].lfoRate = v; });
        bindTrackControl(ti, "lfoDepth", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].lfoDepth; }, [this, ti](const auto& v){ trackConfigs[ti].lfoDepth = v; });
        bindTrackControl(ti, "lfoShape", 0, 3,
            [this, ti](){ return trackConfigs[ti].lfoShape; }, [this, ti](const auto& v){ trackConfigs[ti].lfoShape = v; });
        bindTrackControl(ti, "lfoPhase", 0.0f, 1.0f,
            [this, ti](){ return trackConfigs[ti].lfoPhase; }, [this, ti](const auto& v){ trackConfigs[ti].lfoPhase = v; });
        bindTrackControl(ti, "lfoPulseWidth", 0.01f, 0.99f,
            [this, ti](){ return trackConfigs[ti].lfoPulseWidth; }, [this, ti](const auto& v){ trackConfigs[ti].lfoPulseWidth = v; });
        bindTrackControl(ti, "decayRange", 0.0f, 5.0f,
            [this, ti](){ return trackConfigs[ti].decayRange; }, [this, ti](const auto& v){ trackConfigs[ti].decayRange = v; });
        bindTrackControl(ti, "durFade", 0.0005f, 4.0f,
            [this, ti](){ return trackConfigs[ti].durFade; }, [this, ti](const auto& v){ trackConfigs[ti].durFade = v; });
        bindTrackControl(ti, "durCurve", -8.0f, 8.0f,
            [this, ti](){ return trackConfigs[ti].durCurve; }, [this, ti](const auto& v){ trackConfigs[ti].durCurve = v; });
        bindTrackControl(ti, "sliceFit", false, true,
            [this, ti](){ return trackConfigs[ti].sliceFit; }, [this, ti](const auto& v){ trackConfigs[ti].sliceFit = v; });
        bindTrackControl(ti, "sliceGrid", 0, 128,
            [this, ti](){ return trackConfigs[ti].sliceGrid; }, [this, ti](const auto& v){ trackConfigs[ti].sliceGrid = v; });
        bindTrackControl(ti, "slicePoints", std::vector<float> {0.0f}, std::vector<float> {1.0f},
            [this, ti](){ return trackConfigs[ti].slicePoints; }, [this, ti](const auto& v){ trackConfigs[ti].slicePoints = v; });
        bindTrackControl(ti, "muted", false, true,
            [this, ti](){ return trackConfigs[ti].muted; }, [this, ti](const auto& v){ trackConfigs[ti].muted = v; });
        bindTrackControl(ti, "solo", false, true,
            [this, ti](){ return trackConfigs[ti].solo; }, [this, ti](const auto& v){ trackConfigs[ti].solo = v; });
        bindTrackControl(ti, "shift", -63, 63,
            [this, ti](){ return track(ti).shift; }, [this, ti](const auto& v){ track(ti).shift = v; });
        bindTrackControl(ti, "arpEnabled", false, true,
            [this, ti](){ return track(ti).arpEnabled; }, [this, ti](const auto& v){ track(ti).arpEnabled = v; });
        bindTrackControl(ti, "arpInterval", -24.0f, 24.0f,
            [this, ti](){ return track(ti).arpInterval; }, [this, ti](const auto& v){ track(ti).arpInterval = v; });
        bindTrackControl(ti, "arpModulo", 1, 16,
            [this, ti](){ return track(ti).arpModulo; }, [this, ti](const auto& v){ track(ti).arpModulo = v; });
        bindTrackControl(ti, "arpGateWidth", 0.0f, 1.0f,
            [this, ti](){ return track(ti).arpGateWidth; }, [this, ti](const auto& v){ track(ti).arpGateWidth = v; });
        bindTrackControl(ti, "arpSpeedMode", 0, 1,
            [this, ti](){ return track(ti).arpSpeedMode; }, [this, ti](const auto& v){ track(ti).arpSpeedMode = v; });
        bindTrackControl(ti, "globalArpEnabled", false, true,
            [this, ti](){ return track(ti).globalArpEnabled; }, [this, ti](const auto& v){ track(ti).globalArpEnabled = v; });
        bindTrackControl(ti, "globalArpSpeed", 0.0f, 127.0f,
            [this, ti](){ return track(ti).globalArpSpeed; }, [this, ti](const auto& v){ track(ti).globalArpSpeed = v; });
        bindTrackControl(ti, "stepOn", std::vector<int> {0}, std::vector<int> {1},
            [this, ti](){ return std::vector<int>(track(ti).stepOn.begin(), track(ti).stepOn.end()); }, [this, ti](const auto& v){ track(ti).stepOn.assign(v.begin(), v.end()); track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepVol", std::vector<float> {0.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepVol; }, [this, ti](const auto& v){ track(ti).stepVol = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepProb", std::vector<float> {0.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepProb; }, [this, ti](const auto& v){ track(ti).stepProb = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepProbGroup", std::vector<int> {0}, std::vector<int> {99},
            [this, ti](){ return track(ti).stepProbGroup; }, [this, ti](const auto& v){ track(ti).stepProbGroup = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepPan", std::vector<float> {-1.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepPan; }, [this, ti](const auto& v){ track(ti).stepPan = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepCut", std::vector<float> {-1.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepCut; }, [this, ti](const auto& v){ track(ti).stepCut = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepRes", std::vector<float> {0.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepRes; }, [this, ti](const auto& v){ track(ti).stepRes = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepPitch", std::vector<int> {-12}, std::vector<int> {12},
            [this, ti](){ return track(ti).stepPitch; }, [this, ti](const auto& v){ track(ti).stepPitch = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepReverse", std::vector<int> {0}, std::vector<int> {1},
            [this, ti](){ return std::vector<int>(track(ti).stepReverse.begin(), track(ti).stepReverse.end()); }, [this, ti](const auto& v){ track(ti).stepReverse.assign(v.begin(), v.end()); track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepArp", std::vector<int> {0}, std::vector<int> {1},
            [this, ti](){ return std::vector<int>(track(ti).stepArp.begin(), track(ti).stepArp.end()); }, [this, ti](const auto& v){ track(ti).stepArp.assign(v.begin(), v.end()); track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepArpSpeed", std::vector<float> {0.0f}, std::vector<float> {127.0f},
            [this, ti](){ return track(ti).stepArpSpeed; }, [this, ti](const auto& v){ track(ti).stepArpSpeed = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepSlice", std::vector<int> {0}, std::vector<int> {63},
            [this, ti](){ return track(ti).stepSlice; }, [this, ti](const auto& v){ track(ti).stepSlice = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepSliceOn", std::vector<int> {0}, std::vector<int> {1},
            [this, ti](){ return std::vector<int>(track(ti).stepSliceOn.begin(), track(ti).stepSliceOn.end()); }, [this, ti](const auto& v){ track(ti).stepSliceOn.assign(v.begin(), v.end()); track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepDecayOffset", std::vector<float> {-1.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepDecayOffset; }, [this, ti](const auto& v){ track(ti).stepDecayOffset = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepShape", std::vector<float> {0.0f}, std::vector<float> {20.0f},
            [this, ti](){ return track(ti).stepShape; }, [this, ti](const auto& v){ track(ti).stepShape = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepHiRel", std::vector<float> {0.01f}, std::vector<float> {2.0f},
            [this, ti](){ return track(ti).stepHiRel; }, [this, ti](const auto& v){ track(ti).stepHiRel = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepDur", std::vector<float> {0.0f}, std::vector<float> {1.0f},
            [this, ti](){ return track(ti).stepDur; }, [this, ti](const auto& v){ track(ti).stepDur = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepCombPitch", std::vector<float> {0.0f}, std::vector<float> {12.0f},
            [this, ti](){ return track(ti).stepCombPitch; }, [this, ti](const auto& v){ track(ti).stepCombPitch = v; track(ti).resizeSteps(); });
        bindTrackControl(ti, "stepCombDecay", std::vector<float> {0.0f}, std::vector<float> {8.0f},
            [this, ti](){ return track(ti).stepCombDecay; }, [this, ti](const auto& v){ track(ti).stepCombDecay = v; track(ti).resizeSteps(); });
    }
}

void scRhythmBox::pullChangedTrackControls() {
    const bool all = numTracks != pulledNumTracks || ++framesSinceFullPull >= kFullPullFrames;
    if(all) { pulledNumTracks = numTracks; framesSinceFullPull = 0; }
    for(int ti = 0; ti < numTracks && ti < MAX_TRACKS; ++ti) {
        const TrackConfig& config = trackConfigs[ti];
        const TrackData& data = track(ti);
        if(!all && !pullNeeded[ti] && config == pulledConfig[ti] && data == pulledData[ti]) continue;
        for(auto& pull : trackPulls[ti]) pull();
        pulledConfig[ti] = config;
        pulledData[ti] = data;
        pullNeeded[ti] = false;
    }
}

void scRhythmBox::presetHasLoaded() {
    if(!legacyPublishing) return;
    legacyPublishing = false;
    for(const auto& key : legacyControlKeys) {
        auto it = snapPublished.find(key);
        if(it != snapPublished.end() && !it->second->hasInConnection() && !it->second->hasOutConnections())
            unpublishSnap(key);
    }
}

void scRhythmBox::flushTrackControls() {
    auto edits = std::move(pendingTrackEdits);
    pendingTrackEdits.clear();
    for(auto& edit : edits) edit();
}

void scRhythmBox::stepMenu(int ti, const std::string& field, int step) {
    const auto key = trackControlKey(ti, field);
    if(key.empty() || step < 0 || step >= MAX_STEPS) return;
    timeline.mark(key);
    const auto it = controlValues.find(key);
    if(it == controlValues.end()) return;
    const std::string popup = "##rbStep" + key + ofToString(step);
    if(!ImGui::BeginPopupContextItem(popup.c_str())) return;
    for(auto& pull : trackControlPulls) pull();
    auto* parameter = it->second;
    auto edit = [&](auto& p) {
        using Vec = std::decay_t<decltype(p.get())>;
        using T = typename Vec::value_type;
        scTyped::field(popup, [&](){
            const auto& v = p.get();
            return ofToString(step < (int)v.size() ? v[step] : T{});
        }, [&](const std::string& text){
            auto v = p.get();
            v.resize(MAX_STEPS, T{});
            v[step] = static_cast<T>(ofToFloat(text));
            p.set(v);
        }, false);
    };
    if(parameter->valueType() == typeid(std::vector<float>).name()) edit(parameter->cast<std::vector<float>>());
    else if(parameter->valueType() == typeid(std::vector<int>).name()) edit(parameter->cast<std::vector<int>>());
    controlMenuItems(key, false);
    if(field == "stepSlice" && ImGui::BeginMenu("Slice enabled")) {
        controlMenuItems(trackControlKey(ti, "stepSliceOn"));
        ImGui::EndMenu();
    }
    ImGui::EndPopup();
}

std::vector<ofxSCServer*> scRhythmBox::activeGraphServers() const {
    std::vector<ofxSCServer*> servers;
    for(const auto& item : mixBuses) if(item.first && item.second) servers.push_back(item.first);
    return servers;
}

// The track card's tabs (same translation unit)
#include "scRhythmBoxTabs.inl"
