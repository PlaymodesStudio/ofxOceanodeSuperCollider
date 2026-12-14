//
//  scGrainBoxPoly.h
//  ofxOceanodeSuperCollider
//
//  Multichannel granular sampler with interactive waveform/envelope GUI.
//  Two nodes share this class: GrainBox (the instrument: samples) and
//  GrainFxBox (scGrainFxBox below, the effect: every engine records the In
//  port; Wet Mode, routed Ramp modulation).
//
//  Architecture:
//    • Inherits scNode — pure audio source (no In port).
//    • Playheads: tab per playhead in the window; each has a complete set of
//      grain/trigger/jitter/LFO/envelope/region settings and its own synth.
//    • numChannels controls both grain-voice count and PanAz speaker count.
//    • One GrainBox_K_N SynthDef per sample-channel count K (1..2) and channel
//      count N (1..16); compiled by SPECIAL_SYNTHDEFS/KR/scGrainBoxPoly.scd.
//    • Per SC server: one mono sample buffer per sample channel of every
//      loaded sample (playhead 1's sample is shared by every playhead in
//      "Shared" mode; a playhead in "Own" mode has its own), and per playhead
//      one synth + one envelope buffer.
//    • Per playhead channels/offset: its synth is GrainBox_K_Np writing to
//      output bus + offset (Channels 0 = follow N Chan).
//    • One output port (N-channel wide bus, managed by serverManager).
//
//  Custom GUI (floating ImGui window):
//    • File browser with audio preview (scSampleBrowser, shared with
//      scRhythmBox): click previews, double-click / Enter / drag onto the
//      waveform loads into the selected playhead's sample.
//    • Waveform display: shows loaded sample, per-channel grain highlights
//      (duration × amp intensity, color per channel), draggable inPoint/outPoint.
//    • Envelope editor: attack / release / shape parameters rendered as a
//      512-sample buffer uploaded to SC via /b_setn.
//

#pragma once
#include "../shared/scVoiceCountMorph.h"
#include <array>

#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeShared.h"
#include "../../../scNode.h"
#include "../shared/scKeyboardPiano.h"
#include "../../../serverManager.h"
#include "ofxSuperCollider.h"
#include "ofxSCSynth.h"
#include "ofxSCBuffer.h"
#include "imgui.h"
#include "../../../ofxOceanodeSuperColliderConfig.h"
#include "../../../timing/scTransportSync.h"
#include "../../../samples/scSampleBrowser.h"
#include "../../../ui/scEQEditor.h"
#include "../../../ui/scGuiMeshCache.h"
#include "../shared/scModulation.h"
#include "../../../ui/scTimelineMenu.h"
#include "../shared/scAudioParam.h"
#include "../../../timing/scScheduledInputs.h"
#include "../shared/scSnapshots.h"
#include "../shared/scBoxMacroMorph.h"
#include "../../../ui/scDropdowns.h"
#include <vector>
#include <string>
#include <map>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <future>

class scGrainBoxPoly : public scNode {
public:
    // its window (SC Mixer Pro's "Go to origin synth window" opens and focuses it)
    std::string getWindowTitle() override { return std::string(fxMode ? "GrainFxBox " : "GrainBox ") + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &showWindow; }
private:
    ofParameter<bool> embedSamples;
public:
    // ── Constants ─────────────────────────────────────────────────────────────
    static constexpr int   MAX_CHANNELS        = 16;
    static constexpr int   MAX_SAMPLE_CHANNELS = 2;   // GrainBox_K_N exists for K = 1..2
    static constexpr int   ENV_BUFFER_SIZE     = 512;
    static constexpr int   WAVEFORM_BINS       = 4096;
    static constexpr int   MAX_PLAYHEADS       = 8;    // engines
    static constexpr int   MAX_VOICES          = 500;  // playheads per engine (largest GrainBoxPolyCtl_<cap>)
    // Modulation (the shared system, per engine: scModulation's synths)
    static constexpr int   MOD_LFOS            = 8;   // as PolyComb's
    static constexpr int   MOD_ENVS            = 4;
    static constexpr int   MOD_EXTS            = 8;
    static constexpr int   MOD_TARGETS         = 7;   // Pos Dur Pitch Amp Pan Rate Cut
    static constexpr int   MOD_SOURCES         = 22;  // LFO 1-8, Env 1-4, Ext 1-8, Random, Voice

    // ── Constructor / Destructor ──────────────────────────────────────────────
    // fx: GrainFxBox (live input engines, Dry/Wet, Wet Mode, routed Ramp modulation)
    scGrainBoxPoly(vector<serverManager*> servers, bool fx = false);
    ~scGrainBoxPoly();

    // ── ofxOceanodeNodeModel overrides ────────────────────────────────────────
    void setup()              override;
    void update(ofEventArgs&) override;
    void draw(ofEventArgs&)   override;
    void activate()           override;
    void deactivate()         override;
    void applyGraphSuspended(ofxSCServer* srv, bool suspended) override;
    void applyRunState(ofxSCServer* only);
    bool keepsGraphAlive() const override;

    // ── scNode interface ──────────────────────────────────────────────────────
    void buildSynth(ofxSCServer* s)                     override;
    // The samples are loaded on the servers this node is in a graph of, not on
    // every server: before a graph is built here (the graph waits for them),
    // and at once where it is already built when the sample changes.
    bool loadResourcesForGraph(ofxSCServer* s)          override;
    bool builtOn(ofxSCServer* s) const;
    void createSynth(ofxSCServer* s)                    override;
    void free(ofxSCServer* s)                           override;
    void setOutputBus(ofxSCServer* s, int idx, int bus) override;
    int  getOutputBusIndex(ofxSCServer* s, int idx)     override;
    void moveSynthBefore(ofxSCServer* s, int nodeID)    override;
    int  getLastSynthID(ofxSCServer* s)                 override;
    // Audio input ("In"): recorded by the live playheads' GrainBoxRec synths
    void setInputBus(ofxSCServer* s, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* s, int targetBus)    override;

    // ── Preset serialization ──────────────────────────────────────────────────
    void presetSave(ofJson& j)                          override;
    // A legacy key of a parameter a cable or the timeline sets is no edit ("Save changes?")
    bool shouldReviewPresetSaveField(const std::string& field, const ofJson& current) const override;
    void macroSave(ofJson& j, std::string path)         override;
    void presetRecallBeforeSettingParameters(ofJson& j) override;
    void presetRecallAfterSettingParameters(ofJson& j)  override;
    void loadBeforeConnections(ofJson& j)               override;
    void presetHasLoaded()                              override;

    // ── MacroMixer: a saved sound blends on the running synths ────────────────
    MorphKeys morphKeys() const override;
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override { macroMorph.apply(snaps, t, switched); }
    void morphEnd(bool completed) override { macroMorph.end(snaps, completed); }

private:
    const bool fxMode;   // GrainFxBox
    // ── Servers ───────────────────────────────────────────────────────────────
    vector<serverManager*> allServers;

    // ── A loaded sample: waveform data + one mono SC buffer per sample channel
    //    per server ──────────────────────────────────────────────────────────
    struct SampleData {
        std::string        path;
        std::vector<float> peaks;             // WAVEFORM_BINS peak values 0..1
        std::vector<float> lows;              // Live only: signed min per bin (peaks = signed max)
        std::uint64_t waveformRevision = 0;
        mutable scGuiMeshCache waveformMesh;
        float              durationSecs = 0.0f;
        int                numChannels  = 1;  // from the WAV header, 1..MAX_SAMPLE_CHANNELS
        std::map<ofxSCServer*, std::vector<ofxSCBuffer*>> bufs;
        // The peaks are read off the main thread (the whole file): the scan in
        // flight, and the file asked for after it (its result is then dropped)
        std::shared_ptr<std::future<std::vector<float>>> peaksTask;
        std::string peaksPendingPath;
    };
    SampleData mainSample;   // playhead 1's sample, shared by "Shared" playheads

    // ── Shared SC resources (per server) ──────────────────────────────────────
    std::map<ofxSCServer*, int>          outputBuses;
    std::map<ofxSCServer*, ofxSCBus*>    privateBuses;

    void reloadSampleBuffersForServer(SampleData& sd, ofxSCServer* srv);
    void releaseSampleBuffers(SampleData& sd, ofxSCServer* srv);
    static bool bufferIsLive(ofxSCServer* srv, ofxSCBuffer* b);   // false after a server reboot

    // ── Global node parameters ────────────────────────────────────────────────
    ofParameter<bool>          showWindow;
    ofParameter<int>           numChannelsP;   // 1..MAX_CHANNELS
    ofParameter<float>         sampleMsP;      // output: playhead 1 region length in ms

    // ── Playheads ─────────────────────────────────────────────────────────────
    // Playhead 1 (index 0) owns the original parameters with their original
    // names, so old presets load unchanged. Every extra playhead has a full,
    // independent set (names suffixed " 2", " 3"...) and its own synth per
    // server (same GrainBox_K_N def and sample buffers, own envelope buffer),
    // all writing (Out.ar adds) to the node's output bus.
    struct GrainHighlight {
        float position;   // absolute buffer position (0..1)
        float duration;   // seconds (used for lifetime and width)
        float amp;        // 0..1, used for highlight intensity
        int   channel;    // output channel (voice + the playhead's offset), 0-based
        int   playhead;   // playhead index, for color
        float lifeTime;   // remaining life in seconds
        float maxLife;    // total life = duration
    };
    struct Playhead {
        scKeyboardPiano keyboardPiano;
        int         index = 0;
        std::string sfx;              // "" for playhead 1, " 2", " 3"...

        // ── Modulation (the shared system): LFOs with one oscillator per
        //    playhead, envelopes following Gate, external sources, routed to
        //    Pos / Dur / Pitch / Amp / Pan / Rate / Cut. Its synths (ModGate,
        //    ModLfoX, ModEnv, ModRoute) run right before the engine's control
        //    synth; the voices read the target buses. (Declared before the
        //    listeners: they listen to its parameters.) ──
        std::unique_ptr<scModulation> mod;
        ofParameter<vector<float>> gate;          // per playhead: the envelopes' gate
        // The Amp Envelope: each playhead's VCA on its Gate (its whole output,
        // x the gate's level), unless Drone is enabled.
        ofParameter<bool>           drone;
        ofParameter<float>         ampA, ampD, ampS, ampR, ampCA, ampCD, ampCR;
        float                      ampGatedSent = -1;   // what the amp block says (rewritten when it changes)
        // Gate and Pitch (when published) also take audio cables: the gate mapped
        // onto the ModGate copies, the pitch onto the control synth (MIDI notes, 60: as recorded)
        scAudioParam gateIn, pitchIn;
        ofParameter<int>           placement;     // 0 Manual (PanAz), 1 Spread, 2 Channels, 3 Source (1:1)
        ofParameter<float>         spreadWidth;   // Spread: how far round the speakers
        ofParameter<float>         stereoWidth;   // stereo samples: 0 L+R at the pan (mono), 1 L and R apart
        std::vector<ofParameter<float>*> modF;    // its parameters, for the publish registry
        std::vector<ofParameter<int>*> modI;
        std::vector<ofParameter<bool>*> modB;
        std::vector<ofParameter<vector<float>>*> modV;
        struct ModSC {
            ofxSCGroup* src = nullptr;            // the module's sources (ModGate copies first), then
            ofxSCGroup* route = nullptr;          // its routes: both right before the control synth
            std::vector<ofxSCSynth*> gates;       // ModGate copies (CHUNK playheads each)
            ofxSCBus* gateBus = nullptr;          // audio, the module's width: each playhead's gate level
            ofxSCBus* amp = nullptr;              // control, 8 x width + 1 (see scGrainBoxPoly.scd)
            int width = 0, voices = 0;            // what the buses / synths were made for
            bool created = false;                 // scModulation::create done
        };
        std::map<ofxSCServer*, ModSC> modSC;
        bool modDirty = true;                     // the amp block / gates to write
        int  modVoices = -1;                      // the playheads its indexers were set for
        std::vector<float> ampLive;               // each playhead's Amp Envelope now (window)
        float nextAmpRead = 0.0f;

        // Trigger
        ofParameter<vector<int>>   trigger;
        ofParameter<bool>          autoTrig;
        // "Interval": time between auto triggers in the engine's own unit
        // (intervalUnit, independent of the global Time Units: 0 Relative =
        // fraction of the region, 1 ms, 2 Beats = note values). Sent to the
        // SynthDef as grains per beat (divSend).
        ofParameter<vector<float>> autoTrigBeatDiv;
        ofParameter<int>           intervalUnit;
        int                        intervalUnitCur = 2;   // unit the values are in now
        ofParameter<bool>          monoTrig;    // no overlap: a grain starts once the previous one ended
        ofParameter<vector<float>> trigPhase;   // 0..1 of the interval, per playhead
        ofParameter<float>         phaseOff;    // 0..1: spread all playheads evenly across the interval
        ofParameter<int>           maxGrains;   // overlap limit of the engine (0 = off)
        float grainLoad = 0.0f, grainThin = 1.0f;   // /grainLoad: grains sounding, thinning
        ofParameter<vector<float>> chance;
        ofParameter<bool>          uniqueTrig;
        ofParameter<int>           syncGate;
        // Grain
        ofParameter<vector<float>> amp, pitch, duration, position, panAz;
        // Pitch's units: 0 Semitones (0 = as recorded, -48..48), 1 MIDI note
        // (60 = as recorded, 0..127: what a keyboard or a piano roll sends)
        ofParameter<int>           pitchMode;
        ofParameter<vector<float>> reverse;          // per-grain probability of playing backwards
        // Pitch to scale: 0 Off, 1 Chromatic ... 11 Custom (scaleMask bits, relative to root)
        ofParameter<int>           scaleType, scaleRoot, scaleMask;
        ofParameter<bool>          dynamicDur, trigDur;
        // Jitter
        ofParameter<bool>          uniqueJit;
        ofParameter<vector<float>> posJit, pitchJit, durJit, ampJit, panAzJit;
        // Region / envelope / levels
        ofParameter<float>         inPoint, outPoint;
        ofParameter<float>         envAttack, envRelease, envTension;
        ofParameter<int>           envShape;         // 0 Custom (attack/release/tension) .. 6 Rectangular
        ofParameter<vector<float>> levels;
        // Output channels: Channels 0 = follow the node's N Chan; Offset = first
        // output channel (clamped so offset + channels <= N Chan)
        ofParameter<int>           channels, chanOffset;
        // Mixing (global tab): phgain = 0 when muted, or when another playhead is soloed
        ofParameter<bool>          mute, solo;
        // the sample's gain (the waveform's knob): x the engine's output, the waveform drawn at it
        ofParameter<float>         sampleGain;
        // Filter: 0 = Off, 1 LPF2, 2 BPF, 3 Notch, 4 HPF2 (output filter in GrainBox_K_N;
        // latchCut is kept only so older presets load; it no longer does anything)
        std::vector<float> voiceMorphWeights;
        int voiceMorphCapacity=0;
        float voiceMorphRetireAt=-1;
        ofParameter<int>           filterType;
        ofParameter<float>         cutoff, filterQ;
        // Latch: Amp (+ modulation + jitter) sampled at each grain's trigger
        ofParameter<bool>          latchAmp, latchCut;

        // Sample: playhead 1 always uses mainSample; others share it unless
        // ownSample (then `own`, loaded from the browser while its tab is active)
        bool        ownSample = false;
        SampleData  own;
        // Live input (any playhead): a rolling mono buffer recorded from the
        // node's input; `live` is its SampleData (peaks in age order, 0 = newest)
        bool        liveInput = false;
        SampleData  live;
        ofParameter<float> liveLength;              // buffer length: seconds, or beats (liveLenBeats)
        ofParameter<bool>  liveLenBeats;            // Live Length in beats (follows the tempo)
        ofParameter<bool>  grainless;               // Live: plain delay line per playhead (no grains)
        ofParameter<float> overlap;                 // TrigDur: grain length = Overlap x trigger period
        ofParameter<float> positionModSpan;
        ofParameter<int> positionModUnit; // 0 region, 1 ms, 2 beats
        std::vector<float> audiblePositions; // actual DSP read positions, per voice
        ofParameter<float> grainTail;               // extra grain length in ms, independent of tempo
        ofParameter<bool>  delayJump;               // Grainless: 0 Glide (tape slide), 1 Jump (crossfade)
        ofParameter<float> delayGlide;              // Grainless: glide / crossfade time (ms)
        ofParameter<bool>  freeze;                  // stop recording
        ofParameter<float> feedback;                // Live: engine output back into its buffer (0..1.1)
        ofParameter<float> fbTone;                  // feedback filter: 0 lowpass .. 0.5 open .. 1 highpass
        ofParameter<bool> freezeOnGate,followScanPitch;
        std::vector<float> liveRing;                // signed max per bin, buffer order
        std::vector<float> liveRingMin;             // signed min per bin
        float              liveHead = 0.0f;         // write position 0..1
        bool               livePeaksDirty = true;
        float              liveResizeAt = -1.0f;    // debounced re-allocation after a length change
        struct LiveSC {
            std::vector<ofxSCBuffer*> bufs;         // one per recorded channel (liveChannels)
            ofxSCBus*       phaseBus = nullptr;     // audio, 1 channel
            ofxSCBus*       fbBus    = nullptr;     // audio, MAX_CHANNELS: the engine's sound, back to the recorder
            ofxSCSynth*     rec      = nullptr;
            ofEventListener recListener;
        };
        std::map<ofxSCServer*, LiveSC> liveSC;
        // CPU: paused (n_run 0) while muted / excluded by solo
        bool               isPaused = false;
        float              pauseAt  = -1.0f;

        // Playheads: simultaneous grain streams of this engine (1..MAX_VOICES),
        // independent of its speaker count. Playhead i reads index i of every
        // per-playhead vector (a scalar applies to all of them).
        ofParameter<int>           numPlayheads;

        // SC state. `synths` = the engine's CONTROL synth (GrainBoxPolyCtl):
        // it takes every control, as GrainBox_K_N did. Then one voice synth
        // per playhead (GrainBoxPolyV_K_N) and one output synth (GrainBoxPolyOut_N).
        std::map<ofxSCServer*, ofxSCSynth*>     synths;
        std::map<ofxSCServer*, std::vector<ofxSCSynth*>>      voices;
        std::map<ofxSCServer*, std::vector<std::unique_ptr<ofEventListener>>> voiceListeners;
        std::map<ofxSCServer*, ofxSCSynth*>     outSynths;
        struct EngineBuses {
            ofxSCBus* ctl = nullptr;   // control, ctlBusSize(): shared values + per-playhead values
            ofxSCBus* clk = nullptr;   // audio, 7: the engine clock
            ofxSCBus* mix = nullptr;   // audio, MAX_CHANNELS: the voices' grains
        };
        std::map<ofxSCServer*, EngineBuses>     ebus;
        std::map<ofxSCServer*, ofxSCBuffer*>    envBufs;
        std::map<ofxSCServer*, ofEventListener> grainListeners;
        std::vector<float> envData;
        std::vector<float> envKey;                   // computeEnvData's inputs for envData (empty: recompute)
        bool               envNeedsUpdate = false;
        float              envResendAt    = -1.0f;  // re-send once after a fresh allocation
        ofEventListeners   listeners;

        // Robust pulses: SC sees ever-increasing counters (a rising edge per
        // pulse), so a 1-then-0 pair landing in one control block is not lost.
        std::vector<int> lastTrigger;
        std::vector<int> triggerCounts;
        int   syncGateCount = 0;
        bool  syncGateReset = false;
        bool  triggerReset  = false;   // window Trig button: back to 0 next frame
        double hardCounter = 0.0;
        bool   needHard    = true;
    };
    std::vector<std::unique_ptr<Playhead>> playheads;
    int  activePlayhead = 0;       // the window's selected engine
    Playhead& ph0() { return *playheads[0]; }

    void createPlayheadParameters(Playhead& ph);
    void applyFxDefaults(Playhead& ph);   // GrainFxBox: a granular delay on the input
    void setupPlayheadListeners(Playhead& ph);
    void allocEnvBuffers(Playhead& ph);
    void ensureEnvBuffer(Playhead& ph, ofxSCServer* srv);    // alloc + data atomically
    // NRT render: the capture can only recreate the envelope buffers EMPTY
    // (their data is generated here, not read from a file), which would make
    // every grain silent. Re-send each one with its data at score time zero,
    // and push every playhead's parameters (scNode contract).
public:
    void resendParametersForNRT() override;
private:
    void freePlayheadSC(Playhead& ph);
    bool addPlayhead();                 // appends one; false at MAX_PLAYHEADS
    bool removeLastPlayhead();          // never removes playhead 1
    void setNumPlayheads(int n);
    void configureSynth(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv);
    void createPlayheadSynth(Playhead& ph, ofxSCServer* srv); // runtime add
    void replaceSynths(ofxSCServer* srv);                     // def variant / bus changed
    void refreshPlayheadSynth(Playhead& ph, ofxSCServer* srv); // one playhead
    void refreshPlayheadSynths(Playhead& ph);                 // on every server
    ofxSCSynth* earliestSynth(ofxSCServer* srv, int belowIndex);
    std::vector<float> expandF(const vector<float>& v, int n) const;  // exactly n values
    std::vector<int>   expandI(const vector<int>& v, int n) const;
    std::vector<int>   triggerCountsFor(Playhead& ph);
    int  phChannels(const Playhead& ph) const;   // effective speaker count
    void prepareVoiceMorph(Playhead&,const ofJson&,const ofJson&,float);
    int  phVoices(const Playhead& ph) const;     // playheads (= vector size sent)
    int  ctlCap(const Playhead& ph) const;       // control synth size: 8 / 32 / 128 / 500 playheads
    int  ctlBusSize(const Playhead& ph) const;   // 81 + 15 * ctlCap
    void replaceCtl(Playhead& ph, ofxSCServer* srv);   // another capacity: new bus + control synth
    std::string voiceDefFor(const Playhead& ph) const;
    std::string outDefFor(const Playhead& ph) const;
    void ensureEngineBuses(Playhead& ph, ofxSCServer* srv);
    void freeEngineBuses(Playhead& ph, ofxSCServer* srv);
    void buildEngineObjects(Playhead& ph, ofxSCServer* srv);       // voices + out (not running)
    void runEngineChain(Playhead& ph, ofxSCServer* srv, bool run); // voices + out after the ctl
    void freeEngineVoices(Playhead& ph, ofxSCServer* srv);         // voices + out
    ofxSCSynth* newVoiceSynth(Playhead& ph, ofxSCServer* srv, int i);
    void syncVoiceCount(Playhead& ph, ofxSCServer* srv);           // Playheads changed (running)
    ofxSCSynth* engineLast(Playhead& ph, ofxSCServer* srv);        // its latest synth in SC order
    void forEngineSynth(Playhead& ph, const std::function<void(ofxSCSynth*)>& f);
    int  phOffset(const Playhead& ph) const;     // effective first output channel
    // Source placement (1:1): the source's channel c on speaker c, when the
    // source has 2+ channels and the engine 2+ speakers (else panned)
    int  sourceChannels(const Playhead& ph) const;   // K: the sample's / recording's channels
    int  liveChannels(const Playhead& ph) const;     // what Live records: N Chan (Source), else 1
    bool sourceRouted(const Playhead& ph) const;
    void syncLiveChannels(Playhead& ph);              // a recording of the wrong width: again
    void setPositionModArgs(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv);
    float positionModScale(const Playhead&) const;
    int  outBusFor(const Playhead& ph, ofxSCServer* srv) const;
    SampleData&       sampleOf(Playhead& ph);
    const SampleData& sampleOf(const Playhead& ph) const;
    std::string defNameFor(const Playhead& ph) const;
    void setBufnums(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv);
    void setOwnSample(Playhead& ph, bool own);

    // ── Live input ────────────────────────────────────────────────────────────
    std::map<ofxSCServer*, int> inputBuses;          // the "In" port's bus per server
    std::map<ofxSCServer*, std::deque<ofxSCSynth*>> recOrder;   // recorders, front = earliest
    void setLiveInput(Playhead& ph, bool on);
    void ensureLiveResources(Playhead& ph, ofxSCServer* srv);   // buffer + phase bus
    void createLiveRecorder(Playhead& ph, ofxSCServer* srv);    // before the earliest synth
    void freeLiveRecorder(Playhead& ph, ofxSCServer* srv);
    void freeLiveResources(Playhead& ph, ofxSCServer* srv);     // recorder + buffer + bus
    void resizeLiveBuffers(Playhead& ph);
    void setLiveArgs(Playhead& ph, ofxSCSynth* s);
    void setRecArgs(Playhead& ph, ofxSCSynth* rec, ofxSCServer* srv);
    ofxSCSynth* earliestRecorder(ofxSCServer* srv);
    void updateLivePeaks(Playhead& ph);             // ring (buffer order) -> age order

    // ── Scale ─────────────────────────────────────────────────────────────────
    int  scaleMaskFor(const Playhead& ph) const;    // 12 bits, relative to the root
    void setScaleArgs(Playhead& ph, ofxSCSynth* s);
    std::vector<float> scaleMorphData(const Playhead& ph, const ofJson& saved) const;

    // ── CPU ───────────────────────────────────────────────────────────────────
    bool visOn = true;                  // /grainTrig replies wanted (window open)
    bool windowDrawn = false;           // set by the window's draw, read by update
    void sendVis();
    void updatePausing();

    // ── Waveform display ──────────────────────────────────────────────────────
    void loadWaveformData(SampleData& sd, const std::string& path);
    void pumpWaveformPeaks(SampleData& sd);   // start / collect the async peak scan

    float waveZoom   = 1.0f;   // 1=full sample visible; 64=1/64th
    float waveScroll = 0.0f;   // 0=left edge, 1=right edge
    float ctrlContentH = 0.0f;   // controls row: tallest column's content (last frame), px
    float ctrlMeasure  = 0.0f;
    float waveH      = 0.0f;   // waveform panel height in screen px (0=init on first draw)

    // ── Envelope buffer ───────────────────────────────────────────────────────
    void computeEnvData(Playhead& ph);
    void uploadEnvBuffers(Playhead& ph);

    // ── Grain highlight system ────────────────────────────────────────────────
    std::deque<GrainHighlight> grainHighlights;

    // ── Global controls (global tab; publishable, not in the node by default) ─
    ofParameter<float> transposeP, volumeP, speedP;
    // Dry/Wet (node parameter): 0 = only the input, 1 = only the engines (equal power)
    ofParameter<float> dryWetP;
    // Wet Mode (GrainFxBox): 0 Blend (Dry/Wet), 1 Gated: the wet replaces the
    // dry while engine 1's Gate is up (the engines play through their Amp Envelope)
    ofParameter<int>   wetModeP;
    float fxPressTime = 0;          // header FX button: press time (hold = momentary)
    bool  fxPressTurnedOn = false;  // that press switched the effect on
    bool wetGated() const { return fxMode && wetModeP.get() == 1; }
    void setDryArgs(ofxSCServer* srv);
    std::map<ofxSCServer*, ofxSCSynth*> drySynths;   // GrainBoxPolyDry_N, after engine 1
    float dryGain() const;
    float wetGain() const;
    void  createDry(ofxSCServer* srv);
    void  freeDry(ofxSCServer* srv);
    // Global offsets added (in C++, unclipped: the SynthDef clips pos / dur
    // after jitter + LFO; chance is a threshold) to every playhead's values
    ofParameter<float> gPosP, gDurP, gChanceP;
    std::vector<float> withOffset(const vector<float>& v, int n, float off) const;
    void sendOffsetParams(Playhead& ph);   // every time-dependent value (see Time units)
    int  fbBusFor(Playhead& ph, ofxSCServer* srv);   // the engine's feedback bus (-1: not Live)
    void setOutFb(Playhead& ph, ofxSCServer* srv);

    // ── Time units (global): the time-dependent parameters (Position, Duration,
    //    In/Out, PosJit, DurJit, LFO Pos/Dur strength, global Position/Duration
    //    offsets) are STORED in the current unit; they are converted to the
    //    SynthDef's relative values when sent. 0 Relative (as always), 1 ms, 2 Beats.
    ofParameter<int> timeUnitsP;
    int   timeUnitsCur  = 0;       // unit the stored values are in
    bool  loadingPreset = false;   // no conversion while a preset sets the values
    float liveGap(const Playhead& ph) const;   // Live grain safety gap (0 when Grainless)
    float liveLenSec(const Playhead& ph) const;   // Live Length in seconds
    float lastTimeBpm   = -1.0f;
    bool  timeDirty     = false;   // lengths changed: ranges + re-send (update)
    double unitToSec(double u) const;
    double secToUnit(double s) const;
    float lengthSec(const Playhead& ph) const;   // sample, or Live Len
    float inRelOf(const Playhead& ph) const;     // In / Out as the SynthDef's 0..1
    float outRelOf(const Playhead& ph) const;
    float posScaleSec(const Playhead& ph) const; // seconds per unit of raw position
    float posOffsetSec(const Playhead& ph) const;// Live: delay of raw position 0
    float durScaleSec(const Playhead& ph) const; // seconds per unit of duration
    std::vector<float> posSend(const Playhead& ph, int n) const;
    std::vector<float> durSend(const Playhead& ph, int n) const;
    // Trigger interval (current unit) -> seconds / grains per beat (SynthDef)
    float intervalSec(const Playhead& ph, float v) const;
    std::vector<float> divSend(const Playhead& ph, int n) const;
    std::vector<float> trigPhaseSend(const Playhead& ph, int n) const;
    void  sendDiv(Playhead& ph);
    // ── Modulation (per engine) ───────────────────────────────────────────
    void setupModulation(Playhead& ph);              // its scModulation, its parameters
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
public:
    // Engine 1 plays notes (MIDI Pitch on): one per playhead, the gate opens its Amp Envelope
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override;
private:
#endif
    bool ampGated(const Playhead& ph) const;
    float ampGatedAmount(const Playhead& ph) const;         // the Amp Envelope is the VCA unless Drone is enabled
    // Saved before the Amp Envelope: an envelope routed to Amp was the VCA; it becomes the Amp Envelope
    void migrateAmpEnvelope(Playhead& ph, const ofJson& j);
    float regionSecOf(const Playhead& ph) const;     // the region's length (s): LFOs in Smp
    std::vector<float> panSend(const Playhead& ph, int n) const;   // PanAz after Placement
    void ensureModResources(Playhead& ph, ofxSCServer* srv);       // buses; groups + module once the control synth runs
    void freeModResources(Playhead& ph, ofxSCServer* srv, bool sendFree = true);
    void writeAmp(Playhead& ph, ofxSCServer* srv);   // the Amp Envelope block
    void setModArgs(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv);   // a voice's buses
    void setCtlModArgs(Playhead& ph, ofxSCSynth* s, ofxSCServer* srv);
    void updateModulation(Playhead& ph);             // per frame: voices, tempo, dirty -> write, live values
    void drawModTabs(Playhead& ph, float w, float h);
    void migrateOldLfos(Playhead& ph, const ofJson& j);
    float defaultInterval(int unit) const;   // 1/4 region, 500 ms or 1 beat
    double intervalUnitToSec(const Playhead& ph, int unit, double v) const;
    double intervalSecToUnit(const Playhead& ph, int unit, double sec) const;
    void  setIntervalRange(Playhead& ph);
    std::vector<float> posAmtSend(const Playhead& ph, const vector<float>& v, int n) const;
    std::vector<float> durAmtSend(const Playhead& ph, const vector<float>& v, int n) const;
    void convertTimeUnits(int from, int to);
    void updateTimeRanges();
    const char* timeFmt() const;   // slider format of the current unit
    float relToDisplay(const Playhead& ph, float rel) const;   // waveform x of a relative position
    float displayToRel(const Playhead& ph, float x) const;
    void sendMixParams();                          // transpose/volume/speed/phgain → every synth
    float phGainFor(const Playhead& ph) const;     // mute / solo
    void  setMixArgs(Playhead& ph, ofxSCSynth* s);
    void  setFilterArgs(Playhead& ph, ofxSCSynth* s);
    static bool synthIsFiltered(ofxSCSynth* s);

    // ── Global FX chain: Compressor → EQ → Blur → Echo → Reverb, PolyComb's
    // stages (MixerPro's compressor / EQ / echo, PCBlur, mixerProRvb) ────────
    // All off: playheads write straight to the output bus (no extra synths).
    // Otherwise playheads write to a private bus and the enabled stages chain
    // private buses → output bus, right after playhead 1's synth.
    enum FxStage { FX_COMP = 0, FX_EQ = 1, FX_BLUR = 2, FX_ECHO = 3, FX_REVERB = 4, FX_COUNT = 5 };
    ofParameter<bool>  fxOnP[FX_COUNT];
    ofParameter<float> compThresholdP, compRatioP, compKneeP, compAttackP, compReleaseP, compMakeupP,
                       compRmsP, compHpfP, compMixP;
    ofParameter<bool>  compAutoP;
    ofParameter<float> blurTimeP, blurAmountP, blurDensityP, blurSpreadP, blurLowCutP, blurHighCutP, blurMixP;
    float compGr = 0.0f;                  // the compressor's gain reduction now (dB, the window's meter)
    ofParameter<float> eqGainP[5], eqMixP;
    ofParameter<float> eqFreqP[5];    // Hz (mixerProEQ defaults 80 / 250 / 1k / 4k / 12k)
    ofParameter<float> eqShapeP[5];   // slope for bands 1 and 5 (shelves), Q for 2..4
    scEQEditor eqEditor;              // curve editor shared with scGraphicEQ
    bool       eqCurveDirty = true;
    void       drawEqSection(float w, float h);
    ofParameter<float> echoDelayP, echoFeedP, echoCutoffP, echoMixP;
    // Echo delay in beats (note values, follows the tempo) instead of seconds
    ofParameter<bool>  echoBeatsP;
    ofParameter<float> echoBeatValP;   // beats
    float echoDelaySec() const;        // what the Echo synth gets (max 4 s)
    ofParameter<int>   echoFilterP;      // mixerProEcho \filtertype: 0 LowPass 1 HighPass 2 BandPass 3 PeakEQ
    ofParameter<float> echoResonanceP;   // mixerProEcho \resonance
    ofParameter<float> echoPingPongP;    // mixerProEcho \pingpong
    ofParameter<float> revSizeP, revDecayP, revPredelayP, revLowpassP, revMixP;
    ofParameter<float> revPositionP, revSpreadP;   // early/late balance, stereo spread
    ofParameter<float> revHiDampP, revLoDampP, revModRateP, revSpinP, revWanderP;   // SpaceMaster's tank
    struct FxState {
        int channels = 0;
        std::vector<int>       plan;                 // enabled + loaded stages, in order
        ofxSCSynth*            synths[FX_COUNT] = {};
        std::vector<ofxSCBus*> buses;                // input bus of each planned stage
        ofxSCBus*              grBus = nullptr;      // control, 1: the compressor's gain reduction
    };
    std::map<ofxSCServer*, FxState> fx;
    std::map<int, std::map<std::string, std::vector<float>>> fxSent;   // by node ID: what each stage last received
    bool fxPending = false;                              // a stage waits for its defs
    std::string fxDefName(int stage) const;
    bool fxStageReady(int stage, ofxSCServer* srv) const;
    void requireFxSynthdefs();                          // serverManager loads their folders
    std::vector<int> computeFxPlan(ofxSCServer* srv) const;
    void planFx(ofxSCServer* srv);                       // plan + buses (no synths)
    void createFxSynths(ofxSCServer* srv, bool reuse = false);               // after playhead 1's synth
    void freeFxSynths(ofxSCServer* srv);
    void freeFx(ofxSCServer* srv);                       // synths + buses + plan
    void rebuildFx(ofxSCServer* srv);                    // runtime: re-plan, re-route, re-create
    void rebuildFxAll();
    void sendFxParams(int stage, ofxSCSynth* s);
    void sendFxParamsAll();
    int  fxOutBus(ofxSCServer* srv, int planPos) const;
    std::vector<std::string> fxParamKeys;                // for the publish registry

    // ── File browser + audio preview (shared with scRhythmBox) ────────────────
    scSampleBrowser browser{"scGrainBoxPoly", {".wav", ".aif", ".aiff", ".flac"}};
    float           browserW = 220.0f;   // unscaled (x zoom)

    // ── GUI ───────────────────────────────────────────────────────────────────
    void drawGrainBoxWindow();
    void drawBrowser(float w, float h);
    // Layout (PolyComb's): header, snapshot bar, browser | waveform, the
    // engines strip, then function tabs (the selected engine's, then the
    // node-wide Mixer and Effects)
    enum WindowTab { TAB_GRAINS = 0, TAB_ENVELOPES, TAB_LFOS, TAB_ROUTING, TAB_PANNING, TAB_MIXER, TAB_EFFECTS, TAB_COUNT };
    int  windowTab = TAB_GRAINS;
    void drawHeader(Playhead& ph, float w);
    void drawEngineStrip(float w);
    void drawGrainsTab(Playhead& ph, float w);
    bool globalTab = false;           // Mixer / Effects: every engine overlaid (a drop loads the shared sample)
    bool tabsInitialized = false;
    void drawGlobalPanel(float w);    // the Mixer tab

    // ── Snapshots and Morph (scSnapshots, shared by the synths): every
    //    editor parameter (not the samples, the live buffer length, the
    //    gates / triggers). Morph: numbers glide (pitch in semitones;
    //    frequencies / speeds / intervals in log), switches / shapes / units
    //    jump at the switch point. ──
    scSnapshots snaps;
    scDropdowns dropdowns;   // the window combos' names (a published combo is a dropdown)
    void applyMorph(const ofJson& a, const ofJson& b, float t, bool sw);
    void drawMorphPanel(float w);
    bool snapshotExcluded(const std::string& key) const;
    ofJson captureSnapshot() const;
    void applySnapshot(const ofJson& snap);
    scBoxMacroMorph macroMorph;           // a MacroMixer morph: the start, the arrival
    ofJson initialSnapshot;               // the defaults (the factory sounds start from them)
    std::vector<ofJson> factorySnapshots() const;
    ofJson snapshotOf(const ofJson& saved) const;   // a saved patch as a snapshot
    // A snapshot's Pitch in each playhead's current units (Pitch Mode is not
    // recalled; snapshots from before it hold semitones)
    ofJson pitchInCurrentUnits(const ofJson& snap) const;
    void drawGlobalWaveform(ImDrawList* dl, ImVec2 pos, float w, float h);
    void drawFxPanel(float w);
    void drawPlayheadHeader(Playhead& ph, float w);   // sample mode + channels row
    void drawWaveformPanel(ImDrawList* dl, ImVec2 pos, float w, float h);
    // Sample Gain's knob on the waveform's low right corner (rect: false when it does not fit)
    bool sampleGainKnobRect(ImVec2 pos, float w, float h, ImVec2& min, float& box) const;
    void drawSampleGainKnob(Playhead& ph, ImVec2 pos, float w, float h);
    void drawEnvelopePanel(Playhead& ph, float w, float h);   // curve + sliders in one cell
    void drawControlsPanel(Playhead& ph, float w, float h);
    void drawModRow(Playhead& ph, float w, float h);
    int  modTab = 0;              // Envelopes / LFOs / Routing / Panning

    // In/out point drag state
    enum class WavDrag { None, InPoint, OutPoint };
    WavDrag wavDragMode = WavDrag::None;
    int     envDragHandle = -1;

    // ── Helpers ───────────────────────────────────────────────────────────────
    void        loadSample(const std::string& path);             // playhead 1's (shared) sample
    void        loadSampleInto(SampleData& sd, const std::string& path);
    void        loadSampleForPlayhead(Playhead& ph, const std::string& path);  // browser → tab
    void        sendAllParams(Playhead& ph);   // push all params to the playhead's synths
    void        validateAndReshapeVectorParams();  // ensure vector params match numChannels

    int                oldNumChannels = 1;
    ofEventListeners   nodeListeners;

    // ── BPM ───────────────────────────────────────────────────────────────────
    float currentBpm = 120.0f;
    void  setBpm(float bpm) override;
    float effectiveBpm() const;   // node BPM, or the transport's in sync mode

    // ── Publish to Node (same mechanism as polyphonicArpeggiatorGUI) ─────────
    // Only a minimal set of playhead-1 parameters is always in the node
    // (Show, N Chan, Trigger, AutoTrig, Amp, Pitch, Duration, Position, Levels,
    // SampleMs). Every other window control can be published at runtime with
    // its right-click menu. Keys are the parameters' escaped names, which are
    // also the names old presets stored their values and connections under.
    struct EditorPublishAction {
        std::string key;
        ofAbstractParameter* param = nullptr;            // ("Modulate": any control a source can move)
        std::function<bool()> publish;
        std::function<bool()> unpublish;
        std::function<bool()> isPublished;
        std::function<bool()> isAvailableInNode;
        std::function<void(ofJson&)> saveValue;          // value -> json[key]
        std::function<void(const ofJson&)> loadValue;    // json[key] -> value
        // Right-click "Value" field: current value as text / apply typed text
        // (clamped to the range; vectors: one value for all voices, or a
        // comma-separated list)
        std::function<std::string()> valueText;
        std::function<void(const std::string&)> applyText;
        bool isVector = false;
        bool legacyNodeParameter = false;  // was a node parameter before publishing existed
        // Morph: set the value between two stored ones (a, b, position 0..1,
        // past the switch point, step instead of glide)
        std::function<void(const ofJson&, const ofJson&, float, bool, bool)> morph;
        int         unitClass = 0;   // 1: in the global Time Units, 2: in its engine's Interval unit
        std::string unitKey;         // class 2: that engine's IntervalUnit key
        int  playhead = 0;
    };
    std::vector<EditorPublishAction> publishableEditorParameters;
    std::vector<std::string> publishedEditorParameterKeys;
    scTimelineMenu timeline;              // "Add to Timeline" from the window
    // Engine 1's Gate and Pitch on the node (cables, the timeline's notes timetagged)
    std::shared_ptr<ofxOceanodeAbstractParameter> p0GateHandle, p0PitchHandle;
    scScheduledInputs noteInputs;
    std::map<std::string, std::shared_ptr<ofxOceanodeAbstractParameter>> publishedEditorParameterHandles;
    bool publishedEditorSeparatorAdded = false;
    std::vector<std::string> legacyAutoPublishedKeys;   // see loadBeforeConnections

    void initializePublishableEditorParameters();
    bool isEditorParameterPublished(const std::string& key) const;
    const EditorPublishAction* findPublishableEditorParameter(const std::string& key) const;
    bool publishEditorParameterToNode(const std::string& key);
    bool unpublishEditorParameterFromNode(const std::string& key);
    void syncPublishedEditorParameters(const std::vector<std::string>& keys);
    void drawPublishedLabelUnderline(const std::string& key,
                                     const char* label,
                                     float frameWidth = -1.0f,
                                     bool checkbox = false) const;
    void drawPublishedCurrentItemUnderline(const std::string& key) const;
    // The control's modulation drawn over its slider or multislider (ImGui's
    // last item), from the engine whose sources its menu offers.
    scModulation* modulationOf(const std::string& key) const;
    void drawModulationOverlay(const std::string& key, float value, float low, float high, bool logarithmic = false) const;
    void drawModulationBars(const std::string& key, const std::vector<float>& values, float low, float high) const;
    // focusValue: focus the typed-value field when the menu opens; title
    // replaces its "Value" label (EQ band menus show three of them)
    void drawNodePublishMenuItems(const std::string& key, bool focusValue = true,
                                  const char* title = nullptr);
    void drawNodePublishContextMenu(const std::string& key,
                                    const char* label = nullptr,
                                    float frameWidth = -1.0f,
                                    bool checkbox = false);
    bool parameterHasConnection(const std::string& key) const;
    // A node input (published / node parameter) with an incoming connection
    bool hasInputConnection(const std::string& name);
    std::vector<ofParameter<vector<float>>*> perPlayheadVectors(Playhead& ph);
    std::map<std::string, bool> vecWasConnected;   // collapse a vector when its connection goes

    template<typename ParameterType>
    bool publishEditorParameterToNode(const std::string& key,
                                      ofParameter<ParameterType>& parameter,
                                      ofxOceanodeParameterFlags flags = 0) {
        if(getParameterGroup().contains(parameter.getEscapedName())) return false;
        if(!publishedEditorSeparatorAdded) {
            addSeparator("Published", ofColor(200));
            publishedEditorSeparatorAdded = true;
        }
        publishedEditorParameterHandles[key] = addParameter(parameter, flags);
        dropdowns.apply(parameter.getEscapedName(), publishedEditorParameterHandles[key]);   // a combo: its names
        if(std::find(publishedEditorParameterKeys.begin(), publishedEditorParameterKeys.end(), key) == publishedEditorParameterKeys.end()) {
            publishedEditorParameterKeys.push_back(key);
        }
        onEditorParameterPublished(key);
        return true;
    }
    void onEditorParameterPublished(const std::string& key);     // Gate / Pitch: their cables
    void onEditorParameterUnpublished(const std::string& key);
    void sendPitchTo(Playhead& ph, ofxSCServer* srv, ofxSCSynth* s);   // values, or the cable mapped
    void applyPitchModeRange(Playhead& ph);    // Pitch's min / max for its mode
    void switchPitchMode(Playhead& ph, int mode);   // the window's switch: the values follow (+-60)
    void sendGates(Playhead& ph, ofxSCServer* srv, bool notesOnly = false);   // the ModGate copies

    // ── Sync To Transport ─────────────────────────────────────────────────────
    ofParameter<bool>  syncToTransportP;
    ofParameter<float> beatOffsetP;
    scTransportSync::Follower  follower;
    scTransportSync::StepClock stepClock;   // unit = beats, grid block = 32 beats
    double   anchorIdCounter = 0.0;
    uint64_t lastAnchorUs    = 0;
    uint64_t lastAnchorTimetag = 0;    // exact queued OSC deadline for sync-off ordering
    float    syncBpm         = 120.0f;
    void handleSyncChanged(bool on);
    void updateTransportSync();
    void sendAnchor(const scTransportSync::Anchor& a);
    void setSyncHoldArgs(Playhead& ph, ofxSCSynth* s);
    bool isSyncing() const { return syncToTransportP.get(); }
};

// GrainFxBox: the effect node (GrainBox's engines on the In port)
class scGrainFxBox : public scGrainBoxPoly {
public:
    scGrainFxBox(vector<serverManager*> servers) : scGrainBoxPoly(servers, true) {}
};
