//
//  ofxOceanodeSuperColliderController.h
//
//  Created by Eduard Frigola Bagué on 23/12/2022.
//

#ifndef ofxOceanodeSuperColliderController_h
#define ofxOceanodeSuperColliderController_h


#include "ofxOceanodeBaseController.h"
#include "ofxOceanodeSuperColliderConfig.h"
#include "synthdefs/scSynthdefSync.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <atomic>
#include <thread>

class scStart;
class ofxSCServer;
class serverManager;
class scPreferences;
class scNode;

class ofxSCBuffer;
class scSampleBrowser;
class ofxOceanodeSuperColliderController : public ofxOceanodeBaseController{
public:
    ofxOceanodeSuperColliderController();
    ~ofxOceanodeSuperColliderController();
    
    void createServers();
    void setSynthdefReloadCallback(std::function<void()> callback){
        synthdefReloadCallback = callback;
        synthdefSync.setReloadCallback(callback);
    }
    
    void setup();
    void update() override;
    void draw() override;
    // The SynthDef compiler's prompt: it must open whatever window is visible.
    void drawPopups() override;
    bool isMenuController() const override { return true; }
    float menuBarStatusWidth() override;
    void drawMenuBarStatus() override;
    float menuBarStatusSuffixWidth() override;
    void drawMenuBarStatusSuffix() override;
    
    void killServers();

    // A capture happens in two stages, because the slow half cannot be done at
    // the moment recording starts.
    //
    // Arming rebuilds the graph for NRT and then waits, over the following
    // frames, for everything that finishes asynchronously: the server's
    // /synced handshake, /d_loadDir completions, the VST's /vst_open, and the
    // per-node parameter resend. The transport stays stopped and the time
    // provider stays disabled throughout, so all of it is stamped at score
    // time zero -- which is where a patch's opening state belongs. Recording
    // then only has to start the clock, which is instant, so it can be driven
    // from another node without the first seconds arriving late.
    //
    // Every server with something connected to an Output is captured and
    // rendered, whatever serverIndex says; the argument stays for existing
    // callers. The audio device plays all the servers at once, so recording
    // one of them alone leaves part of the patch out. With more than one, the
    // master is their sum, sample by sample, and each server's stems come
    // from its own render.
    bool armNRTRecording(int serverIndex, int outputChannels, const std::string& outputPath);
    void disarmNRTRecording();
    bool isNRTArmed() const { return nrtArmState == NRTArmState::Armed; }
    bool isNRTSettling() const { return nrtArmState == NRTArmState::Settling; }
    std::string getNRTStatus() const { return nrtStatus; }

    // Starts/stops a frame-stepped NRT capture controlled by an external node.
    // When manualStop is true, endNRTRecording() defines the exact duration.
    // Needs ofxOceanode's frame-stepped transport, so it is only available
    // together with the timeline.
    bool beginNRTRecording(int serverIndex, int outputChannels, const std::string& outputPath, bool manualStop = true);
    // Also write the full mix alongside whatever Source selects. The master
    // uses the requested output path exactly; stems append their own names.
    void setNRTRecordStems(bool recordStems){ nrtRecordStems = recordStems; }
    // With more than one server captured, also keep each server's own master
    // beside the summed one, as <name>_S<n>_MasterMix.wav. They are rendered
    // anyway to build the sum, so keeping them costs no extra render.
    void setNRTServerMasters(bool keep){ nrtServerMasters = keep; }
    int getNRTServerCount() const { return (int)outputServers.size(); }

    // One entry of a server's Source dropdown, in the order they are listed:
    // no stems, every stem at once, then one entry per mixer covering that
    // mixer's inputs, then each stem on its own. Stem busses are pre-fader,
    // so they do not sum back to the master.
    struct NRTSource {
        enum class Kind { None, AllStems, Mixer, Stem };
        Kind kind = Kind::None;
        std::string label;
        std::string mixerName;  // set for Mixer and Stem
        int stemIndex = -1;     // set for Stem
    };
    std::vector<NRTSource> getNRTSources(int serverIndex) const;
    // Just the labels, for the dropdown.
    std::vector<std::string> getNRTSourceNames(int serverIndex) const;
    // The choice travels as its label, never as a position. Arming rebuilds
    // the graph, so the list the render resolves against is not the same list
    // object the dropdown was filled from, and a position in one can mean a
    // different stem in the other. An empty label, or one that is no longer in
    // the graph, takes no stems from that server. When no server gives any
    // stems, the master is rendered whatever setNRTRecordStems() says.
    //
    // setNRTSources() takes one label per server, by server index.
    void setNRTSources(const std::vector<std::string>& labels){ nrtSourceLabels = labels; }
    bool endNRTRecording(bool cancelled = false);
    bool isNRTRecordingActive() const { return nrtCaptureActive; }
    bool isNRTRendering() const { return nrtRendering.load(); }

    // 0..1 across every file of the current render, or -1 when nothing is
    // rendering. scsynth reports no progress of its own, so the only live
    // signal is the output files growing towards their expected size.
    float getNRTRenderProgress() const;
    // Files finished, and how many there are, for "3 of 5".
    int getNRTRenderJobsDone() const { return nrtRenderJobsDone.load(); }
    int getNRTRenderJobCount() const { return (int)nrtRenderOutputs.size(); }
    // How many scsynth processes the render may run at once. Each is a full
    // pass over the patch and they are independent processes, so a set of
    // stems costs roughly one render's wall time when this matches the file
    // count. Each also loads the plugins, so a heavy VST patch may want fewer.
    void setNRTMaxParallelRenders(int count){ nrtMaxParallelRenders = count; }
    // Run a DC blocker over every rendered file before it is handed over, the
    // same one-pole difference filter SuperCollider's LeakDC uses. Offline
    // renders of self-oscillating and asymmetric material often settle a few
    // LSBs away from zero, which costs headroom and thumps on edit points.
    void setNRTRemoveDC(bool remove){ nrtRemoveDC = remove; }
    // Bake (scBake): the same frame-stepped capture, but the file is the
    // audio one node writes on one of its outputs, alone and raw -- no master
    // volume, stereo mix, tanh or LeakDC, which the output synth would add and
    // which the baked file's player goes through again, live. The capture
    // starts at the transport's start and lasts `seconds`; arming, capturing
    // and rendering all follow from this one call. `done` runs on the main
    // thread once the file is written (ok) or the bake failed or was
    // cancelled (message says why). Refused (false) while any NRT capture or
    // render is under way.
    struct NRTBakeRequest {
        scNode* node = nullptr;
        int outputIndex = 0;
        int channels = 2;
        double seconds = 10.0;
        std::string outputPath;        // absolute
        std::string tapSynthdefFolder; // holds BakeTap<channels>.scsyndef
        // files: the render, in channel order. A render has only as many
        // channels as the server has outputs, so a wider node comes back as
        // several files of filesChannels each (the last one's extra channels
        // are silent); the caller interleaves them and deletes them.
        std::function<void(bool ok, const std::string& message,
                           const std::vector<std::string>& files, int filesChannels)> done;
    };
    bool requestNRTBake(const NRTBakeRequest& request);
    // The node is going away: a bake of it stops, and `done` is never called.
    void cancelNRTBake(const scNode* node);
    bool isNRTBaking() const { return bakeState != BakeState::Idle; }
    // "Arming", "Capturing" or "Rendering", for the baking node's display.
    std::string getNRTBakeStage() const;
    bool isNRTBusy() const {
        return nrtCaptureActive || nrtRendering.load() || nrtArmState != NRTArmState::Disarmed || isNRTBaking();
    }

    // 0..1 through the timeline while capturing, or -1. Only meaningful when
    // the capture has a fixed duration; an externally stopped one has none.
    float getNRTCaptureProgress() const;

    void saveConfig(std::string filepath, scPreferences prefs);
	void saveControllerConfig(std::string filepath);
	void loadConfig(std::string filepath, scPreferences &prefs);
	
    
    vector<serverManager*> getServers(){return outputServers;}
private:
    void drawAudioDevices();
    void drawMasterSettings();
    void drawGlobalAudioControls();
    void applyMasterVolume();

    void reloadAudioDevices();
    void syncAudioDeviceSelection();
    void syncAudioInputDeviceSelection();
    void syncSampleRateSelection();
    bool hasAvailableAudioDevice(const std::string& deviceName) const;
    bool hasAvailableAudioInputDevice(const std::string& deviceName) const;
    std::string getSuperColliderDeviceName(const std::string& deviceName) const;
    std::string getAudioDeviceNameFromSelection() const;
    std::string getAudioInputDeviceNameFromSelection() const;
    int getSampleRateFromSelection() const;
    void applyAudioDeviceToServers(bool restartServers);
    void startNRTRender();
    void completeNRTCapture(bool cancelled = false, double durationOverride = -1.0);
    void joinFinishedNRTThread();
    void updateNRTArming();
    // Same list as getNRTSources(), built straight from a manager so that the
    // dropdown and the render agree on what every index means.
    std::vector<NRTSource> buildNRTSources(serverManager* manager) const;
    // The servers a capture covers: every one with an Output that has
    // something patched into it, by index.
    std::vector<int> findNRTServers() const;
    // Adds 32-bit float WAVs sample by sample into a new file at `output`.
    // They must agree on channel count and rate; a shorter one counts as
    // silence past its end. Returns false, and writes nothing usable, on any
    // file it cannot read.
    static bool sumFloatWavs(const std::vector<std::string>& inputs, const std::string& output);
    // In-place DC removal on a 32-bit float WAV, per channel, streamed so the
    // file is never held in memory. The filter is LeakDC's, but its corner is
    // given in Hz and the coefficient derived from the file's own sample rate:
    // SuperCollider's default 0.995 puts the corner at 35 Hz, which is a real
    // high-pass that would thin a kick, not a DC fix. Returns false and leaves
    // the file untouched if it is not a format this understands, so an
    // unexpected file is never half-rewritten.
    static bool removeDCOffsetInPlace(const std::string& wavPath, double cornerHz = 3.5);
    // Copies `seconds` of a 32-bit float WAV from `startSeconds` on into a
    // new one, streamed (frames rounded at the file's own rate); past the
    // input's end counts as silence. peak: the copy's highest absolute sample.
    // foldSeconds > 0: the input's next foldSeconds (past the copy's end) are
    // added onto the copy from its start, wrapping, so a loop's tail rings
    // into its own beginning and the file loops seamlessly.
    static bool trimFloatWav(const std::string& input, const std::string& output,
                             double startSeconds, double seconds, double& peak,
                             double foldSeconds = 0.0);

    // Render Audio... in the timeline's actions menu. The master, offline,
    // between the shown timeline's In and Out (its loop range) plus a tail.
    // The capture always starts at the global transport's start, so the patch
    // reaches In in the state the project puts it in; In and Out are found
    // by watching the transport cross them (tempo automation included), and
    // the file is cut to them afterwards. Every timeline's loop is suspended
    // for the capture so it plays straight through Out.
    struct TimelineRenderSettings {
        // A project without a timeline: the patch runs free from the top of
        // the transport for outBeat beats (the window asks for seconds).
        bool freeRun = false;
        std::string timelineName;
        double inBeat = 0.0, outBeat = 16.0;
        double beatsPerBar = 4.0;
        float bpm = 120.0f;
        float tailSeconds = 2.0f;
        // As many as the project plays (the servers' Output Channels) until
        // the window's Channels is set to fewer.
        int channels = 2;
        bool channelsFollowProject = true;
        // The master and every stem as stereo files: the output synth's
        // StereoMix over those channels. Off, the channels as they are. The
        // controller's own StereoMix is not followed either way.
        bool stereoDownmix = false;
        bool removeDC = false;
        // Leave the scores (.osc) beside the render even when it succeeds:
        // what a render that sounds wrong is diagnosed from.
        bool keepScore = false;
        // Times the loop plays: above 1 the timelines keep looping (In..Out
        // being the loop) and the render runs that many lengths, so per-repeat
        // chances and mutations are heard changing.
        int cycles = 1;
        // Stop the transport at Out, so the tail is only releases and
        // reverbs ringing out; off, the project plays on through the tail.
        bool stopAtOut = true;
        bool onGlobalClock = true;
        // Capture from the top of the project, so everything reaches In as
        // it would playing (true), or from prerollBars before In: far less
        // to capture and render, but whatever was set or started earlier
        // (a held note, a free LFO's phase, a long reverb) is not there.
        bool fromStart = true;
        float prerollBars = 1.0f;
        // Capture without waiting for the display or the frame rate: each
        // frame still steps the clock by 1 / frame rate.
        bool fastCapture = true;
        std::string path;   // absolute .wav
        // Stems beside the master: one Source label per server, by server
        // index, as in getNRTSourceNames() ("" or "None": no stems from that
        // server). They are cut to In..Out like the master and written as
        // <name>_<stem>.wav. Without the master only when stems are picked
        // and withMaster is off.
        std::vector<std::string> stemSources;
        bool withMaster = true;
        // A file that loops: exactly In..Out long, the tail (the patch
        // ringing out past Out) added back onto its start. Implies Stop at
        // Out, and the capture starts at In, without a pre-roll, where the
        // timeline can seek: what rang into In from before it would be in
        // the loop twice.
        bool loopable = false;
        // Live sources (scNode::getLiveSourceChannels, a radio stream): the
        // span is first played in real time and each one's bus recorded, then
        // the offline render plays those files in their place.
        bool recordLive = true;
        // Debug (autorender.json "liveNodes"): nodes recorded live as if they
        // were live sources, by name as in the preset ("SC_SampleBox_5").
        std::vector<std::string> liveTestNodes;
    };
    void openTimelineRender(const TimelineRenderSettings& settings);
    bool isTimelineRendering() const { return timelineRenderState != TimelineRenderState::Idle; }
public:
    // The timeline's composition assistant renders to measure what plays
    // (scTimelineAssistant.h): Render Audio with these values, started at
    // once: the master, and with `stems` each server's first stem source (a
    // mixer's strips), cut to In..Out plus a short tail, a short pre-roll
    // before In when In is far into the song. False with the reason.
    bool startAssistantRender(const std::string& timelineName, double inBeat, double outBeat, double beatsPerBar, float bpm,
                              bool stems, const std::string& path, std::string& error) {
        if(isTimelineRendering()) { error = "A render is already running."; return false; }
        TimelineRenderSettings s;
        s.timelineName = timelineName;
        s.inBeat = inBeat; s.outBeat = outBeat; s.beatsPerBar = beatsPerBar; s.bpm = bpm;
        s.tailSeconds = 1.0f;
        s.channelsFollowProject = true;
        s.stopAtOut = true;
        s.fastCapture = true;
        // Everything before In shapes what plays there (held notes, tails): from
        // the top while that is short, else two bars of pre-roll.
        s.fromStart = inBeat <= 16.0 * beatsPerBar;
        s.prerollBars = 2.0f;
        s.path = path;
        if(stems)
            for(int i = 0; i < getNRTServerCount(); i++) {
                std::string chosen = "None";
                for(const auto& name : getNRTSourceNames(i)) if(!name.empty() && name != "None") { chosen = name; break; }
                s.stemSources.push_back(chosen);
            }
        // The Render Audio window's own settings and whether it was open are the
        // user's: put back once the run has taken its copy.
        const TimelineRenderSettings saved = timelineRender;
        const bool wasOpen = timelineRenderWindowOpen;
        openTimelineRender(s);
        startTimelineRender();
        const bool started = isTimelineRendering();
        if(!started) error = timelineRenderMessage.empty() ? "The render did not start." : timelineRenderMessage;
        timelineRender = saved;
        timelineRenderWindowOpen = wasOpen;
        return started;
    }
    void cancelAssistantRender() { if(isTimelineRendering()) cancelTimelineRender(); }
    bool assistantRenderRunning() const { return isTimelineRendering(); }
    bool lastTimelineRenderFailed() const { return timelineRenderFailed; }
    const std::string& lastTimelineRenderMessage() const { return timelineRenderMessage; }
private:

    float volume;
    bool mute;
    bool showCpuLoad = true;            // CPU readout in the menu bar
    int delay;
    bool stereomix;
    int stereomixSize;
    int audioDevice;
    int audioInputDevice;
    int sampleRate;
    int selectedSampleRate;
    std::string selectedAudioDeviceName;
    std::string selectedAudioInputDeviceName;
    vector<string> audioDeviceNames;
    vector<string> audioDeviceSuperColliderNames;
    vector<int> audioDeviceInputChannels;
    vector<int> audioDeviceOutputChannels;
    vector<vector<int>> audioDeviceSampleRates;
    vector<string> inputDeviceNames;
    vector<string> inputDeviceSuperColliderNames;
    vector<int> inputDeviceFullIndices;
    vector<string> sampleRateNames;
    vector<int> sampleRateValues;
    vector<serverManager*> outputServers;
    std::function<void()> synthdefReloadCallback;
    scSynthdefSync synthdefSync;
    scPresetShare presetShare;
    // The timeline's "+ Track > Wave track..." browser (ofxOceanodeSampleBrowser.h):
    // files, Freesound and Splice, auditioned on the first server. Made on first use.
    std::shared_ptr<scSampleBrowser> timelineSampleBrowser;

    enum class NRTArmState { Disarmed, Settling, Armed };
    NRTArmState nrtArmState = NRTArmState::Disarmed;
    uint64_t nrtSettleDeadline = 0;
    // Arming rebuilds the graph itself, which fires graphComputed; that must
    // not be mistaken for the patch changing under us.
    bool nrtSelfRebuild = false;
    ofEventListeners nrtGraphListeners;

    bool nrtCaptureActive = false;
    std::atomic<bool> nrtRendering{false};
    std::thread nrtRenderThread;
    std::string nrtOutputPath = "Supercollider/NRT/oceanode-render.wav";
    std::string nrtStatus;
    float nrtDuration = 10.0f;
    int nrtOutputChannels = 2;
    // Indices of the servers being captured, set when arming.
    std::vector<int> nrtServers;
    // Written by every render worker, so it cannot be a plain int.
    std::atomic<int> nrtRenderResult{0};
    bool nrtManualStop = false;
    // Seconds of score between the graph (written at time zero) and the
    // transport's start. A synth does not see a control change made before
    // its first block (RhythmBox's beat-0 step was lost, 2026-12-16), so a
    // capture that cuts its file afterwards (Render Audio) sets this before
    // beginNRTRecording; the others leave it at zero.
    double nrtClockLead = 0.0;
    double nrtStartLeadSeconds() const;
    // The time-zero state resend waits for the first frame evaluated from
    // the transport's start (see beginNRTRecording / update)...
    bool nrtStateResendPending = false;
    // ...unless the capture set this before beginNRTRecording: then the state
    // is written there, before any frame (Render Audio, which stops the
    // transport while arming, so no gate is held open live). Written after
    // the first frame, a gate opening on beat 0 is already open at time
    // zero, before its synth's first block, and the frame's own note-on is
    // no change: every beat-0 note was lost (2026-12-21).
    bool nrtStateBeforeFirstFrame = false;
    uint64_t nrtStateResendAfterFrame = 0;
    void writeNRTStateAtZero();
    bool nrtRecordStems = false;
    bool nrtServerMasters = false;
    // One per server, by server index.
    std::vector<std::string> nrtSourceLabels;
    // Filled on the GUI thread before the workers start and never written
    // again, so the workers only ever read it.
    std::vector<std::string> nrtRenderOutputs;
    // What the last capture set out to write, as the jobs were built: the
    // stems' files, and whether the master (the requested path) is one.
    std::vector<std::string> nrtLastStemOutputs;
    bool nrtLastMasterWritten = false;
    // Bumped by whichever worker finishes a file, read by the GUI.
    std::atomic<int> nrtRenderJobsDone{0};
    std::atomic<long long> nrtRenderExpectedBytes{0};
    // getNRTRenderProgress stats every output file: at most 5 times a second
    // (a bake window asks every frame). Keyed by the render it belongs to.
    mutable float nrtProgressCached = -1.0f;
    mutable float nrtProgressCachedAt = -1.0f;
    mutable long long nrtProgressCachedExpected = -1;
    mutable std::string nrtProgressCachedFirst;
    int nrtMaxParallelRenders = 4;
    bool nrtRemoveDC = false;
    std::string nrtCaptureOutputPath;
    int nrtCaptureOutputChannels = 2;

    // One file per render job; a stem only differs from its server's master
    // by which bus the file-writing synth reads.
    struct NRTRenderJob { serverManager* manager; std::string score, output, label; };
    // Runs the jobs on worker threads (nrtRenderThread); the summed master,
    // when mixInto is set, is built from serverMasters afterwards.
    void launchNRTRenderJobs(const std::vector<NRTRenderJob>& jobs, int outputChannels, double duration,
                             int sampleRate, const std::string& mixInto,
                             const std::vector<std::string>& serverMasters, bool keepServerMasters);

    enum class BakeState { Idle, Arming, Capturing, Rendering };
    BakeState bakeState = BakeState::Idle;
    NRTBakeRequest bake;
    // Read from the capture's own graph, before it is put back on the
    // realtime server (which may hand the node another bus).
    serverManager* bakeManager = nullptr;
    int bakeBus = -1;
    std::vector<std::string> bakeFiles;
    int bakeFilesChannels = 0;
    // The recorder's choices, put back when the bake ends.
    std::vector<std::string> bakeSavedSourceLabels;
    bool bakeSavedRecordStems = false, bakeSavedServerMasters = false, bakeSavedRemoveDC = false;
    float bakeSavedDuration = 10.0f;
    void updateNRTBake();
    void resolveBakeBus();
    void finishNRTBake(bool ok, const std::string& message);

    enum class TimelineRenderState { Idle, LiveArming, LiveRecording, LiveClosing, Arming, Capturing, Rendering };
    // One live source being recorded on one server (the live pass).
    struct TimelineLiveCapture {
        serverManager* manager = nullptr;
        scNode* node = nullptr;
        std::string name;
        int channels = 2, bus = -1, recorder = -1;
        ofxSCBuffer* buffer = nullptr;
        std::string path;
    };
    std::vector<TimelineLiveCapture> timelineLive;
    int timelineLiveStep = 0;
    uint64_t timelineLiveStepFrame = 0, timelineLiveStartMs = 0, timelineLiveLastMoveMs = 0, timelineLiveCloseMs = 0;
    int64_t timelineLiveOutMs = -1;
    double timelineLivePrevBeat = 0.0;
    std::vector<std::string> timelineLiveNames;   // the window's list, refreshed with the Source lists
    bool collectLiveSources();
    void beginLivePass();
    void updateLivePass();
    void releaseLiveCapture(bool removeFiles);
    void armTimelineRender();
    TimelineRenderState timelineRenderState = TimelineRenderState::Idle;
    TimelineRenderSettings timelineRender;      // what the window edits
    TimelineRenderSettings timelineRenderRun;   // what the running render uses
    bool timelineRenderWindowOpen = false;
    std::string timelineRenderMessage;
    bool timelineRenderFailed = false;
    std::string timelineRenderTempPath;
    // The transport seen on the previous captured frame, and the capture's
    // time at In and at Out once crossed (-1 before).
    double timelineRenderPrevTime = 0.0, timelineRenderPrevBeat = 0.0;
    double timelineRenderInTime = -1.0, timelineRenderOutTime = -1.0;
    // Capture time the transport last moved at: a stalled one fails the render.
    double timelineRenderLastMoveTime = 0.0;
    // The beat the capture starts at (0, or the pre-roll before In).
    double timelineRenderStartBeat = 0.0;
    // Seconds of the file before the transport's start (nrtClockLead).
    double timelineRenderLead = 0.0;
    // While capturing, frames are not held to the display or the frame rate:
    // each steps the clock by the same amount however fast it comes.
    bool timelineRenderUnthrottled = false;
    float timelineRenderSavedFrameRate = 60.0f;
    void setTimelineRenderUnthrottled(bool unthrottled);
    bool timelineRenderStereoMixApplied = false;
    void setTimelineRenderStereoMix(bool forRender);
    // When each stage began (ms), for the report.
    uint64_t timelineRenderArmedAt = 0, timelineRenderCaptureAt = 0, timelineRenderScsynthAt = 0;
    // The frame the render began arming on, with the transport stopped: the
    // timeline shuts its gates on a stopped frame, so the capture waits for one.
    uint64_t timelineRenderArmFrame = 0;
    // The recorder's choices, put back when the render ends.
    std::vector<std::string> timelineRenderSavedSourceLabels;
    bool timelineRenderSavedRecordStems = false, timelineRenderSavedServerMasters = false,
         timelineRenderSavedRemoveDC = false;
    float timelineRenderSavedDuration = 10.0f;
    // The window's Source lists, one per server, refreshed while idle (the
    // list walks the graph), and the file Show in Finder points at.
    std::vector<std::vector<std::string>> timelineRenderSourceNames;
    uint64_t timelineRenderSourcesAt = 0;
    std::string timelineRenderShowPath;
    void drawTimelineRenderWindow();
    void drawTimelineRenderSettings(float em);   // (its part while nothing renders)
    void startTimelineRender();
    void updateTimelineRender();
    // Debug: data/Supercollider/NRT/autorender.json starts Render Audio without the menu.
    void pollAutoRender();
    void completeTimelineRender();
    void finishTimelineRender(bool ok, const std::string& message);
    void cancelTimelineRender();
    int maxNRTChannels() const;
    // How many output channels the patch writes to (the widest Output's Chan
    // plus what is wired into it), within maxNRTChannels. maxNRTChannels when
    // a node wired into an Output does not say how wide it is.
    int patchOutputChannels() const;
};

#endif /* ofxOceanodeSuperColliderController_h */
