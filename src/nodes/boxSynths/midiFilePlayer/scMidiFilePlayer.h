//
//  scMidiFilePlayer.h
//  ofxOceanodeSuperCollider
//
//  MidiFile Player: plays Standard MIDI Files as Trig, Gate and Pitch audio
//  outputs (Voices channels each), sample accurately, for the synths that take
//  Gate / Pitch cables (the Boxes, any SynthDef with gate + pitch).
//
//  • Path: a folder of .mid files, or one file (then its folder is the set).
//    Index picks the file among them, in natural order (1, 2, ... 10); it
//    wraps around the set. One bar chords numbered 1..7 become a progression
//    a sequencer or a timeline track steps through.
//  • Clock, Transport: the file follows the transport position and tempo (its
//    own tempo is ignored; a beat is a quarter note). Passes are counted from
//    beat 0, so a seek or a timeline loop replays the same thing. Trigger: Play
//    starts the file from its beginning at the transport's tempo, whether the
//    transport plays or not; Stop ends it.
//  • Loop: the file repeats (its length: where it ends, up to the next whole
//    beat; Length overrides it). Off: one pass.
//  • Switch, when Index changes: Next Loop (the pass playing ends first; a
//    change made within a tenth of a second after a pass began still takes
//    that pass) or Immediate (the same place in the pass, the notes sounding
//    released).
//  • Speed (file beats per beat), Transpose (semitones, at once, also for the
//    notes sounding), Gate (note lengths x), Channel (0: all), Voices: every
//    note keeps one voice; with none free, the oldest ends.
//  • Files are read when Path changes; Reload (inspector, or the strip's
//    button) reads the folder and its files again.
//  • Gate carries the note's velocity as its level. Notes / Levels (Oceanode
//    vectors, one value per voice) and Phase (0..1 within the pass) follow at
//    frame rate, for the rest of the patch.
//  • Synth: MidiFilePlayer (synthdefs/Defaults/MidiFilePlayer): the node writes
//    the notes of the chunks around the playhead into a buffer (per tick, 48
//    per beat: level, duration, pitch and offset into the tick per voice); the
//    player follows the clock with scTransportSync anchors.
//

#pragma once

#include "../../../ofxOceanodeSuperColliderConfig.h"

#include "../../../scNode.h"
#include "../../../timing/scTransportSync.h"
#include "../../../audio/scSynthControlBatch.h"
#include "scMidiFilePlayerEngine.h"
#include "ofxSCSynth.h"
#include "ofxSCBuffer.h"
#include "ofxSCServer.h"
#include "ofxOscBundle.h"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <vector>

class scMidiFilePlayer : public scNode {
public:
    static constexpr int MAX_VOICES = 16;          // the player's voices
    static constexpr int TPB = 48;                 // the player's ticks per beat
    static constexpr int SLOTS = 4;                // chunks held in the buffer
    static constexpr int CHUNK = 8 * TPB;          // ticks per chunk
    static constexpr int CLOCKED = SLOTS * CHUNK;  // the buffer's frames
    static constexpr int BUF_CH = MAX_VOICES * 4;  // per voice: level, duration, pitch, offset
    static constexpr int NUM_OUTPUTS = 3;          // Trig, Gate, Pitch
    static constexpr int64_t NO_CHUNK = INT64_MIN;
    enum Clock : int { CLOCK_TRANSPORT = 0, CLOCK_TRIGGER };
    enum Switch : int { SWITCH_NEXT = 0, SWITCH_NOW };

    scMidiFilePlayer() : scNode("MidiFile Player") {}

    ~scMidiFilePlayer() override {
        listeners.unsubscribeAll();
        for(auto& [server, st] : servers){
            if(st.synth){ st.synth->free(); delete st.synth; }
            if(st.buffer){ if(bufferLive(server, st)) st.buffer->free(); delete st.buffer; }
        }
        servers.clear();
    }

    // ════════════════════════════════════════════════════════════════════════
    // Setup
    // ════════════════════════════════════════════════════════════════════════

    void setup() override {
        addOnToggle();
        addTimeSourceParameter();
        description = "Plays Standard MIDI Files as Trig, Gate and Pitch audio outputs (Voices channels each; Gate carries the "
                      "velocity), sample accurately. Path: a folder of .mid files or one file; Index picks the file among its "
                      "folder's (natural order, wraps). Clock Transport follows the transport position and tempo; Trigger starts "
                      "on Play at the transport's tempo. Switch: an Index change waits for the pass to end (Next Loop) or acts at "
                      "once (Immediate). The file's own tempo is ignored: a beat is a quarter note.";

        addParameter(path.set("Path", ""));
        addCustomRegion(
            fileRegion.set("File", [this](){ drawFileRegion(); }),
            [this](){ drawFileRegion(); });
        addParameter(index.set("Index", 0, 0, 127));
        addParameterDropdown(clockMode, "Clock", CLOCK_TRANSPORT, {"Transport", "Trigger"});
        addParameter(play.set("Play"));
        addParameter(stop.set("Stop"));
        addParameter(loop.set("Loop", true));
        addParameterDropdown(switchMode, "Switch", SWITCH_NEXT, {"Next Loop", "Immediate"});
        addParameter(speed.set("Speed", 1.0f, 0.125f, 8.0f));
        addParameter(transpose.set("Transpose", 0.0f, -48.0f, 48.0f));
        addParameter(gateLength.set("Gate", 1.0f, 0.05f, 4.0f));
        addParameter(numVoices.set("Voices", 8, 1, MAX_VOICES));
        addInspectorParameter(channel.set("Channel", 0, 0, 16));
        addInspectorParameter(lengthBeats.set("Length", 0.0f, 0.0f, 256.0f));
        addInspectorParameter(trigAmp.set("Trig Amp", false));
        addInspectorParameter(reload.set("Reload"));

        scNode::addOutput("Trig");
        scNode::addOutput("Gate");
        scNode::addOutput("Pitch");
        addOutputParameter(notesOut.set("Notes", std::vector<float>(1, 60.0f), {0.0f}, {127.0f}));
        addOutputParameter(levelsOut.set("Levels", std::vector<float>(1, 0.0f), {0.0f}, {1.0f}));
        addOutputParameter(phaseOut.set("Phase", 0.0f, 0.0f, 1.0f));

        listeners.push(path.newListener([this](std::string&){ scanDirty = true; }));
        listeners.push(index.newListener([this](int&){ indexDirty = true; }));
        listeners.push(clockMode.newListener([this](int&){ clockDirty = true; }));
        listeners.push(reload.newListener([this](){ scanDirty = true; }));
        listeners.push(play.newListener([this](){ playRequested = true; }));
        listeners.push(stop.newListener([this](){ stopRequested = true; }));
        listeners.push(loop.newListener([this](bool&){ prepareDirty = true; }));
        listeners.push(numVoices.newListener([this](int&){ prepareDirty = true; }));
        listeners.push(channel.newListener([this](int&){ prepareDirty = true; }));
        listeners.push(lengthBeats.newListener([this](float&){ prepareDirty = true; }));
        listeners.push(speed.newListener([this](float&){ timingDirty = true; }));
        listeners.push(gateLength.newListener([this](float&){ timingDirty = true; }));
        listeners.push(transpose.newListener([this](float&){
            for(auto& [server, st] : servers) if(st.synth) st.synth->set("transpose", transpose.get());
        }));
        listeners.push(trigAmp.newListener([this](bool&){
            for(auto& [server, st] : servers) if(st.synth) st.synth->set("trigAmp", trigAmp ? 1.0f : 0.0f);
        }));
        listeners.push(resendParams.newListener([this](){
            for(auto& [server, st] : servers) sendStaticControls(st);
        }));
        seq.setAll(-1);
    }

    // ════════════════════════════════════════════════════════════════════════
    // Frame
    // ════════════════════════════════════════════════════════════════════════

    void update(ofEventArgs&) override {
        const float now = ofGetElapsedTimef();
        for(auto& [server, st] : servers){
            if(st.allocPending && (!server->isNRTSyncPending() || now - st.allocTime > 2.0f)){
                st.allocPending = false;
                st.slotChunk.fill(NO_CHUNK);
            }
        }
        if(scanDirty){ scanDirty = false; scan(); }
        if(clockDirty){
            clockDirty = false;
            local.isPlaying = false;
            follower.reset();
            forceHardAnchor = true;
            restart = true;
        }
        advanceLocalClock();
        const ofxOceanodeFrameTransportState frame = clockFrame();
        const auto& cur = frame.current;

        seq.speed = std::max(0.01f, speed.get());
        seq.gate = gateLength.get();
        seq.loop = loop.get();
        if(prepareDirty){ prepareDirty = false; prepareAll(); timingDirty = true; }
        if(timingDirty){ timingDirty = false; invalidate(); }

        // A jump (a seek, a loop restart, Play): passes counted from 0 again, with the file asked for
        const bool jumped = restart || cur.generation != lastGeneration || cur.loopCount != lastLoopCount ||
                            cur.beatPosition < lastBeat - 1e-6;
        if(jumped){
            restart = false;
            indexDirty = false;
            ensurePrepared(target());
            seq.setAll(target(), 0.0);
            seq.clearCatch();
            invalidate();
        }
        if(indexDirty){ indexDirty = false; applyIndex(cur); }
        lastGeneration = cur.generation;
        lastLoopCount = cur.loopCount;
        lastBeat = cur.beatPosition;

        fillBuffers(cur);
        sendTransportAnchors(frame);
        updateOutputs(cur);
    }

    // ════════════════════════════════════════════════════════════════════════
    // scNode
    // ════════════════════════════════════════════════════════════════════════

    void buildSynth(ofxSCServer* server) override {
        if(!server) return;
        ServerState& st = servers[server];
        if(st.synth){ st.synth->free(); delete st.synth; }
        st.synth = new ofxSCSynth("MidiFilePlayer", server);
        if(!bufferLive(server, st)){
            delete st.buffer;
            st.buffer = new ofxSCBuffer(CLOCKED, BUF_CH, server);
            st.buffer->alloc();
            st.allocPending = true;
            st.allocTime = ofGetElapsedTimef();
            server->requestNRTSync();
            st.slotChunk.fill(NO_CHUNK);
        }
    }
    void createSynth(ofxSCServer* server) override {
        auto it = servers.find(server);
        if(it == servers.end() || !it->second.synth) return;
        resendParams.notify();
        it->second.synth->set("run", 0.0f);   // holds until the next update's hard anchor
        forceHardAnchor = true;
        follower.requestAnchor();
        it->second.synth->createAndRun(0, 1, runsOn(server));
    }
    void moveSynthBefore(ofxSCServer* server, int nodeID) override {
        auto it = servers.find(server);
        if(it == servers.end() || !it->second.synth) return;
        sendStaticControls(it->second);
        it->second.synth->moveBefore(nodeID);
    }
    // The buffer stays for the next synth (freed with the node)
    void free(ofxSCServer* server) override {
        auto it = servers.find(server);
        if(it == servers.end()) return;
        if(it->second.synth){ it->second.synth->free(); delete it->second.synth; it->second.synth = nullptr; }
        it->second.outputBuses.clear();
    }
    void setOutputBus(ofxSCServer* server, int index, int bus) override {
        if(!server || index < 0 || index >= NUM_OUTPUTS) return;
        ServerState& st = servers[server];
        st.outputBuses[index] = bus;
        if(st.synth) st.synth->set(busName(index), bus);
    }
    int getOutputNumChannels(int index) override { return index >= 0 && index < NUM_OUTPUTS ? voices() : -1; }
    int getOutputBusIndex(ofxSCServer* server, int index) override {
        auto it = servers.find(server);
        if(it == servers.end()) return -1;
        auto b = it->second.outputBuses.find(index);
        return b != it->second.outputBuses.end() ? b->second : -1;
    }
    int getLastSynthID(ofxSCServer* server) override {
        auto it = servers.find(server);
        return it != servers.end() && it->second.synth ? it->second.synth->nodeID : -1;
    }
    void setInputBus(ofxSCServer*, scNode*, int) override {}
    void resetInputBusses(ofxSCServer*, int) override {}
    void activate() override {
        for(auto& [server, st] : servers) if(st.synth) st.synth->run(runsOn(server));
        forceHardAnchor = true;   // re-positioned without firing the missed ticks
        follower.requestAnchor();
    }
    void deactivate() override { for(auto& [server, st] : servers) if(st.synth) st.synth->run(false); }
    // Its outputs feed the patch as data: it keeps running under a muted strip
    bool keepsGraphAlive() const override { return true; }
    void applyGraphSuspended(ofxSCServer* server, bool suspended) override {
        setGraphSuspendedFlag(server, suspended);
        const auto it = servers.find(server);
        if(it != servers.end() && it->second.synth) it->second.synth->run(runsOn(server));
        if(runsOn(server)){ forceHardAnchor = true; follower.requestAnchor(); }
    }
    // The recorder writes the patch's state at score time zero: the note buffer too
    void resendParametersForNRT() override {
        resendParams.notify();
        invalidate();
        fillBuffers(clockFrame().current);
    }

private:
    // ════════════════════════════════════════════════════════════════════════
    // Files
    // ════════════════════════════════════════════════════════════════════════

    int voices() const { return std::clamp(numVoices.get(), 1, MAX_VOICES); }
    int count() const { return (int)paths.size(); }
    // The file Index asks for (wraps around the set); -1: no files
    int target() const {
        if(paths.empty()) return -1;
        const int n = count();
        return ((index.get() % n) + n) % n;
    }
    void scan(){
        paths = midifile::listFolder(path.get());
        files.assign(paths.size(), midifile::File());
        loaded.assign(paths.size(), false);
        prepared.assign(paths.size(), midifile::Prepared());
        preparedGeneration++;
        restart = true;
        sendFlush();
    }
    void ensurePrepared(int i){
        if(i < 0 || i >= count() || loaded[i]) return;
        loaded[i] = true;
        midifile::load(paths[i], files[i]);
        prepare(i);
    }
    void prepare(int i){
        midifile::Prepared& p = prepared[i];
        const midifile::File& f = files[i];
        preparedGeneration++;
        p = midifile::Prepared();
        if(!f.ok) return;
        p.length = lengthBeats.get() > 0.0f ? (double)lengthBeats.get() : f.lengthBeats();
        p.notes = midifile::allocateVoices(f.notes, p.length, voices(), loop.get(), channel.get());
        p.valid = true;
    }
    void prepareAll(){ for(int i = 0; i < count(); i++) if(loaded[i]) prepare(i); }

    // Index changed while the clock stands or runs on
    void applyIndex(const ofxOceanodeTransportState& cur){
        const int t = target();
        if(t == seq.lastFile()) return;
        ensurePrepared(t);
        const double beat = cur.beatPosition;
        const double bps = std::max(1.0f, cur.bpm) / 60.0;
        const int playing = seq.fileAt(beat);
        const bool validNow = playing >= 0 && playing < count() && prepared[playing].valid;
        bool now = switchMode.get() == SWITCH_NOW || !loop.get() || !cur.isPlaying || !validNow;
        bool late = false;
        if(!now){
            // the pass has only just begun: the change was meant for it
            const auto& segs = seq.segments();
            double origin = 0.0;
            for(const auto& s : segs) if(s.start <= beat) origin = s.origin;
            late = beat - seq.passStart(beat, prepared[playing], origin) < 0.1 * bps;
            now = late;
        }
        if(now){
            seq.switchNow(beat, t);
            seq.clearCatch();
            // the notes it has just missed (a change on the bar line is seen a
            // frame later) play as soon as the buffer can have them
            if(cur.isPlaying && (late || switchMode.get() == SWITCH_NOW))
                seq.setCatch(beat - 0.1 * bps, beat + 0.04 * bps, prepared);
            sendFlush();
        }else{
            seq.clearCatch();
            seq.switchAtNextPass(beat, prepared[playing], t, 0.0);
        }
        invalidate();
    }

    // ════════════════════════════════════════════════════════════════════════
    // Clock: the transport, or the node's own beat count from Play
    // ════════════════════════════════════════════════════════════════════════

    void advanceLocalClock(){
        const auto real = getFrameTransportState();
        // A frame, in seconds: the wall clock (it runs whether or not the
        // transport, or an external clock, plays); a frame-stepped render: its step
        const bool stepped = real.current.driverMode == TransportDriverMode::FrameStep;
        const double wall = real.current.steadyTimeUs > real.previous.steadyTimeUs && real.previous.steadyTimeUs != 0 ?
            (double)(real.current.steadyTimeUs - real.previous.steadyTimeUs) / 1e6 : 0.0;
        const double dt = std::clamp(stepped ? real.current.clockSeconds - real.previous.clockSeconds : wall, 0.0, 0.5);
        localPrevious = local;
        local.bpm = real.current.bpm;
        local.steadyTimeUs = real.current.steadyTimeUs;
        local.driverMode = real.current.driverMode;
        local.clockSeconds = real.current.clockSeconds;
        local.beatsPerBar = real.current.beatsPerBar;
        local.loopEnabled = false;
        const bool trigger = clockMode.get() == CLOCK_TRIGGER;
        if(playRequested && trigger){
            local.generation++;
            local.beatPosition = 0.0;
            local.isPlaying = true;
        }else if(local.isPlaying){
            local.beatPosition += dt * std::max(0.0f, local.bpm) / 60.0;
            // one pass, long over
            const int f = seq.lastFile();
            if(!loop.get() && f >= 0 && f < count() && prepared[f].valid &&
               local.beatPosition > seq.passBeats(prepared[f]) + 64.0) local.isPlaying = false;
        }
        if(stopRequested && trigger && local.isPlaying){ local.isPlaying = false; sendFlush(); }
        playRequested = stopRequested = false;
    }
    ofxOceanodeFrameTransportState clockFrame() const {
        if(clockMode.get() != CLOCK_TRIGGER) return getFrameTransportState();
        ofxOceanodeFrameTransportState f;
        f.previous = localPrevious;
        f.current = local;
        return f;
    }

    // ════════════════════════════════════════════════════════════════════════
    // Note buffer
    // ════════════════════════════════════════════════════════════════════════

    struct ServerState {
        ofxSCSynth* synth = nullptr;
        ofxSCBuffer* buffer = nullptr;
        bool allocPending = false;
        float allocTime = 0.0f;
        std::map<int, int> outputBuses;
        std::array<int64_t, SLOTS> slotChunk;
        ServerState(){ slotChunk.fill(NO_CHUNK); }
    };
    std::map<ofxSCServer*, ServerState> servers;

    static int64_t floorDiv(int64_t a, int64_t b){ int64_t q = a / b; if((a % b != 0) && ((a < 0) != (b < 0))) q--; return q; }
    static int64_t positiveMod(int64_t v, int64_t n){ const int64_t m = v % n; return m < 0 ? m + n : m; }
    static int64_t tickAt(double beat){ return (int64_t)std::floor(beat * TPB + 1e-7); }
    static std::string busName(int index){
        static const char* names[] = {"trigout", "gateout", "pitchout"};
        return names[std::clamp(index, 0, NUM_OUTPUTS - 1)];
    }
    bool bufferLive(ofxSCServer* server, const ServerState& st) const {
        return server && st.buffer && st.buffer->index >= 0 && st.buffer->index < (int)server->buffers.size()
            && server->buffers[st.buffer->index] == st.buffer;
    }
    void invalidate(){ for(auto& [server, st] : servers) st.slotChunk.fill(NO_CHUNK); }
    // The chunks the player may read soon: now, next, previous, the one after
    // (after the loop end: from the loop start)
    std::vector<int64_t> wantedChunks(const ofxOceanodeTransportState& t) const {
        const int64_t c = floorDiv(tickAt(t.beatPosition), CHUNK);
        auto atStartOf = [&](int64_t chunk){
            double beat = (double)chunk * CHUNK / TPB;
            if(t.loopActive() && beat >= t.loopEndBeat - 1e-9){
                const double len = t.loopEndBeat - t.loopStartBeat;
                beat = t.loopStartBeat + std::fmod(beat - t.loopEndBeat, len);
            }
            return floorDiv(tickAt(beat), CHUNK);
        };
        std::vector<int64_t> out;
        for(int64_t w : {c, atStartOf(c + 1), c - 1, atStartOf(c + 2)})
            if(std::find(out.begin(), out.end(), w) == out.end()) out.push_back(w);
        return out;
    }
    // A chunk: cleared, then the ticks that start notes (most are empty), in
    // one bundle, so the player never reads it half written
    void writeSlot(ServerState& st, int64_t chunk){
        const int slot = (int)positiveMod(chunk, SLOTS);
        std::vector<float> data;
        const std::vector<int> frames = midifile::writeChunk(data, seq, prepared, chunk * CHUNK, CHUNK, TPB, MAX_VOICES, 0.0);
        const int first = slot * CHUNK * BUF_CH;
        constexpr size_t rowsPerBundle = 24;
        ofxOscBundle bundle;
        {
            ofxOscMessage m;
            m.setAddress("/b_fill");
            m.addIntArg(st.buffer->index);
            m.addIntArg(first);
            m.addIntArg(CHUNK * BUF_CH);
            m.addFloatArg(0.0f);
            bundle.addMessage(m);
        }
        size_t inBundle = 0;
        for(int frame : frames){
            ofxOscMessage m;
            m.setAddress("/b_setn");
            m.addIntArg(st.buffer->index);
            m.addIntArg(first + frame * BUF_CH);
            m.addIntArg(BUF_CH);
            for(int i = 0; i < BUF_CH; i++) m.addFloatArg(data[(size_t)frame * BUF_CH + i]);
            bundle.addMessage(m);
            if(++inBundle >= rowsPerBundle){
                st.buffer->server->sendBundle(bundle);
                bundle = ofxOscBundle();
                inBundle = 0;
            }
        }
        if(bundle.getMessageCount() > 0) st.buffer->server->sendBundle(bundle);
        st.slotChunk[slot] = chunk;
    }
    void fillBuffers(const ofxOceanodeTransportState& t){
        const auto wanted = wantedChunks(t);
        for(auto& [server, st] : servers){
            if(st.allocPending || !bufferLive(server, st)) continue;
            std::array<bool, SLOTS> claimed{};
            for(int64_t w : wanted){
                const int slot = (int)positiveMod(w, SLOTS);
                if(claimed[slot]) continue;
                claimed[slot] = true;
                if(st.slotChunk[slot] != w) writeSlot(st, w);
            }
        }
    }
    void sendStaticControls(ServerState& st){
        if(!st.synth) return;
        if(st.buffer) st.synth->set("buf", st.buffer->index);
        st.synth->set("trigAmp", trigAmp ? 1.0f : 0.0f);
        st.synth->set("transpose", transpose.get());
        st.synth->set("flush", (float)flushCounter);
        st.synth->set("jump", (float)jumpCounter);
        for(auto& [index, bus] : st.outputBuses)
            if(index >= 0 && index < NUM_OUTPUTS) st.synth->set(busName(index), bus);
    }
    // The notes sounding are released
    void sendFlush(){
        flushCounter = flushCounter % (1 << 20) + 1;
        for(auto& [server, st] : servers) if(st.synth) st.synth->set("flush", (float)flushCounter);
    }

    // ════════════════════════════════════════════════════════════════════════
    // Anchors (as MetroBox: \base = the absolute tick at floor(anchorPos)
    // modulo the buffer, computed here in 64-bit)
    // ════════════════════════════════════════════════════════════════════════

    void sendTransportAnchors(const ofxOceanodeFrameTransportState& frame){
        const auto anchors = follower.poll(frame);
        if(anchors.empty()) return;
        const int64_t period = (int64_t)std::llround(stepClock.getPeriod());
        for(const auto& a : anchors){
            const double tickPos = a.beat * TPB;
            const scTransportSync::StepAnchor sa = stepClock.make(tickPos, a.discontinuity, a.playing);
            const bool hard = sa.hard || forceHardAnchor;
            forceHardAnchor = false;
            const int64_t k = (int64_t)std::floor(tickPos);
            int64_t delta = (int64_t)std::floor(sa.pos) - positiveMod(k, period);
            if(delta > period / 2) delta -= period;
            else if(delta < -period / 2) delta += period;
            const float base = (float)positiveMod(k + delta, (int64_t)CLOCKED);
            anchorIdCounter = anchorIdCounter % (1 << 20) + 1;
            if(hard) anchorHardCounter = anchorHardCounter % (1 << 20) + 1;
            // a jump: the notes sounding end there (those starting there play)
            // (its own control: an anchor queued ahead must not carry an old \flush back)
            if(a.discontinuity) jumpCounter = jumpCounter % (1 << 20) + 1;
            bool pending = false;
            scTransportSync::AnchorScope scope(a);
            for(auto& [server, st] : servers){
                auto* s = st.synth;
                if(!s) continue;
                // sets stored on a synth not confirmed yet would go out later without the timetag
                if(!s->isCreated()){ pending = true; continue; }
                scSynthControlBatch controls(s, server);
                controls.set("bpm", a.bpm);
                controls.set("run", a.playing ? 1.0f : 0.0f);
                controls.set("anchorPos", (float)sa.pos);
                controls.set("anchorFire", sa.fire ? 1.0f : 0.0f);
                controls.set("base", base);
                controls.set("jump", (float)jumpCounter);
                controls.set("anchorHard", (float)anchorHardCounter);
                controls.set("anchorId", (float)anchorIdCounter);   // last: starts the new anchor
                controls.send();
            }
            if(pending){ forceHardAnchor = true; follower.requestAnchor(); }
        }
    }

    // ════════════════════════════════════════════════════════════════════════
    // Oceanode outputs (frame rate)
    // ════════════════════════════════════════════════════════════════════════

    void updateOutputs(const ofxOceanodeTransportState& cur){
        const int nv = voices();
        std::vector<float>& notes = notesScratch;
        std::vector<float>& levels = levelsScratch;
        notes = notesOut.get();
        levels.assign(nv, 0.0f);
        notes.resize(nv, notes.empty() ? 60.0f : notes.back());
        const double beat = cur.beatPosition;
        if(shownTranspose != transpose.get()){
            for(auto& n : notes) n += transpose.get() - shownTranspose;
            shownTranspose = transpose.get();
        }
        // the last 16 beats' notes, kept from frame to frame (the same list a full read gives)
        for(const auto& e : recentEvents.get(beat - 16.0, beat + 1e-9, seq, prepared, transpose.get(), preparedGeneration)){
            if(e.voice < 0 || e.voice >= nv) continue;
            notes[e.voice] = e.pitch;
            levels[e.voice] = cur.isPlaying && beat < e.beat + e.dur ? e.velocity : 0.0f;
        }
        if(notes != notesOut.get()) notesOut = notes;
        if(levels != levelsOut.get()) levelsOut = levels;
        const float ph = (float)seq.phaseAt(beat, prepared);
        if(ph != phaseOut.get()) phaseOut = ph;
    }

    // ════════════════════════════════════════════════════════════════════════
    // The node's file strip: open buttons, what plays, a small piano roll
    // ════════════════════════════════════════════════════════════════════════

    void drawFileRegion(){
        const float scale = ImGui::GetFontSize() / 13.0f;
        const std::string start = path.get().empty() ? ofToDataPath("", true) : path.get();
        if(ImGui::SmallButton("File...")){
            const auto r = ofSystemLoadDialog("Select a MIDI file", false, start);
            if(r.bSuccess){
                int selected = 0;
                midifile::listFolder(r.filePath, &selected);
                path = r.filePath;
                index = selected;
            }
        }
        ImGui::SameLine();
        if(ImGui::SmallButton("Folder...")){
            const auto r = ofSystemLoadDialog("Select a folder of MIDI files", true, start);
            if(r.bSuccess){ path = r.filePath; index = 0; }
        }
        ImGui::SameLine();
        if(ImGui::SmallButton("Reload")) scanDirty = true;
        const int t = target();
        const double beat = lastBeat;
        const int playing = seq.fileAt(beat);
        const int shown = playing >= 0 && playing < count() ? playing : t;
        if(shown < 0){
            ImGui::TextDisabled("%s", path.get().empty() ? "No file" : "No MIDI files there");
            return;
        }
        ensurePrepared(shown);
        const midifile::File& f = files[shown];
        std::string line = ofToString(shown + 1) + "/" + ofToString(count()) + "  " + f.name;
        if(t != shown && t >= 0) line += "  > " + std::filesystem::path(paths[t]).filename().string();
        ImGui::TextUnformatted(line.c_str());
        if(!f.ok){ ImGui::TextDisabled("%s", f.error.c_str()); return; }
        const midifile::Prepared& p = prepared[shown];
        ImGui::TextDisabled("%g beats, %d notes", p.length, (int)p.notes.size());

        const ImVec2 size(220.0f * scale, 64.0f * scale);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), IM_COL32(18, 18, 22, 255));
        for(int b = 1; b < (int)std::ceil(p.length) && p.length <= 64.0; b++){
            const float x = o.x + size.x * (float)(b / p.length);
            dl->AddLine(ImVec2(x, o.y), ImVec2(x, o.y + size.y), IM_COL32(255, 255, 255, 22));
        }
        const int lo = f.lowest() - 1, hi = f.highest() + 1;
        const float rows = (float)std::max(1, hi - lo + 1);
        const float rowH = std::max(2.0f, size.y / rows);
        const double phase = seq.phaseAt(beat, prepared);
        for(const auto& n : p.notes){
            const float x0 = o.x + size.x * (float)(n.beat / p.length);
            const float x1 = std::min(o.x + size.x, o.x + size.x * (float)((n.beat + n.dur * gateLength.get()) / p.length));
            const float y = o.y + size.y - (n.pitch - lo + 1) / rows * size.y;
            const bool on = n.beat / p.length <= phase && phase < (n.beat + n.dur * gateLength.get()) / p.length;
            const int a = 110 + (int)(145 * n.velocity);
            dl->AddRectFilled(ImVec2(x0, y), ImVec2(std::max(x0 + 2.0f, x1), y + rowH),
                              on ? IM_COL32(255, 235, 150, 255) : IM_COL32(110, 190, 255, a));
        }
        const float px = o.x + size.x * (float)phase;
        dl->AddLine(ImVec2(px, o.y), ImVec2(px, o.y + size.y), IM_COL32(255, 255, 255, 200));
        ImGui::SetCursorScreenPos(o);
        ImGui::Dummy(size);
    }

    // ════════════════════════════════════════════════════════════════════════
    // State
    // ════════════════════════════════════════════════════════════════════════

    ofParameter<std::string> path;
    ofParameter<std::function<void()>> fileRegion;
    ofParameter<int> index, clockMode, switchMode, numVoices, channel;
    ofParameter<void> play, stop, reload;
    ofParameter<bool> loop, trigAmp;
    ofParameter<float> speed, transpose, gateLength, lengthBeats;
    ofParameter<std::vector<float>> notesOut, levelsOut;
    ofParameter<float> phaseOut;
    ofEvent<void> resendParams;
    ofEventListeners listeners;

    std::vector<std::string> paths;              // the set, in order
    std::vector<midifile::File> files;           // parsed when first needed
    std::vector<bool> loaded;
    std::vector<midifile::Prepared> prepared;
    midifile::Sequence seq;
    uint64_t preparedGeneration = 0;             // counts the changes to `prepared`
    midifile::SlidingEvents recentEvents;        // updateOutputs' window
    std::vector<float> notesScratch, levelsScratch;

    bool scanDirty = true, indexDirty = false, clockDirty = false, prepareDirty = false, timingDirty = false;
    bool playRequested = false, stopRequested = false, restart = true;
    ofxOceanodeTransportState local, localPrevious;
    uint64_t lastGeneration = 0, lastLoopCount = 0;
    double lastBeat = 0.0;
    float shownTranspose = 0.0f;

    scTransportSync::Follower follower;
    scTransportSync::StepClock stepClock;
    int anchorIdCounter = 0, anchorHardCounter = 0, flushCounter = 0, jumpCounter = 0;
    bool forceHardAnchor = true;
};
