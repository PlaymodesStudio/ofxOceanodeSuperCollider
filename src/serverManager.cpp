//
//  serverManager.cpp
//  ofxOceanodeSupercollider
//
//  Created by Eduard Frigola on 31/8/23.
//

#include "serverManager.h"
#include "scChildEnvironment.h"
#include "synthdefs/scLazyDefaults.h"
#include "nodes/boxSynths/shared/scSynthdefIndex.h"
#include "synthdefs/scSCSynthPluginPaths.h"
#include "ofxOceanodeSuperCollider.h"
#include "ofxOceanodeSuperColliderController.h"
#include "ofxSuperCollider.h"
#include "scNode.h"
#include "scStart.h"
#include "nodes/routing/scOutput.h"
#include "nodes/routing/scMixerPro.h"
#include "nodes/boxSynths/shared/scGlobalPitch.h"
#include "ofxOceanodeShared.h"
#include "ofxOceanodeContainer.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <sstream>
#if !defined(_WIN32)
    #include <cerrno>
    #include <fcntl.h>
    #include <spawn.h>
    #include <sys/wait.h>
    #include <unistd.h>
    extern char **environ;
#endif
#include <map>
#include <set>
#include <sstream>
#include <cstring>
#ifdef TARGET_OSX
    #include <CoreAudio/CoreAudio.h>
    #include <chrono>
    #include <mutex>
    #include <thread>
#endif

std::map<ofxSCServer*, int> serverManager::serverSampleRates;

namespace {
#if defined(_WIN32)
// Only the Windows path still goes through a shell; elsewhere scsynth is
// spawned directly with an argument vector, so nothing needs quoting.
std::string shellQuote(const std::string& value){
    std::string quoted = "'";
    for(char c : value){
        if(c == '\'') quoted += "'\\''";
        else quoted += c;
    }
    quoted += "'";
    return quoted;
}
#endif

std::string getScPluginPath(const std::string& scsynthPath){
    const std::string scRoot = scsynthPath.substr(0, scsynthPath.size() - 7);
    return scRoot.find("/SuperCollider.app/") != std::string::npos
        ? scRoot + "plugins"
        : scRoot;
}

#ifdef TARGET_OSX
// Global-scope CoreAudio properties. Element 0 is the main element
// (kAudioObjectPropertyElementMain, ...ElementMaster before macOS 12).
template<typename T>
bool audioProperty(AudioObjectID object, AudioObjectPropertySelector selector, T& value){
    const AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal, 0};
    UInt32 size = sizeof(T);
    return AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) == kAudioHardwareNoError;
}

template<typename T>
std::vector<T> audioPropertyList(AudioObjectID object, AudioObjectPropertySelector selector){
    const AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal, 0};
    UInt32 size = 0;
    if(AudioObjectGetPropertyDataSize(object, &address, 0, nullptr, &size) != kAudioHardwareNoError) return {};
    std::vector<T> values(size / sizeof(T));
    if(values.empty()) return {};
    if(AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, values.data()) != kAudioHardwareNoError) return {};
    values.resize(size / sizeof(T));
    return values;
}

// The name scsynth compares its -H arguments with
std::string audioDeviceName(AudioDeviceID device){
    const auto chars = audioPropertyList<char>(device, kAudioDevicePropertyDeviceName);
    return std::string(chars.begin(), std::find(chars.begin(), chars.end(), '\0'));
}

// `wanted` when every device supports it, else the nearest rate above it that
// they all do, else the nearest below: scsynth's own order of preference
double commonSampleRate(const std::vector<std::vector<AudioValueRange>>& devices, double wanted){
    auto supported = [&devices](double rate){
        return std::all_of(devices.begin(), devices.end(), [rate](const std::vector<AudioValueRange>& ranges){
            return std::any_of(ranges.begin(), ranges.end(), [rate](const AudioValueRange& range){
                return rate >= range.mMinimum && rate <= range.mMaximum;
            });
        });
    };
    if(supported(wanted)) return wanted;
    double above = 0, below = 0;
    for(const auto& ranges : devices){
        for(const auto& range : ranges){
            for(double rate : {range.mMinimum, range.mMaximum}){
                if(!supported(rate)) continue;
                if(rate > wanted && (above == 0 || rate < above)) above = rate;
                if(rate < wanted && rate > below) below = rate;
            }
        }
    }
    return above > 0 ? above : below;
}

// The device switches asynchronously, and scsynth must not open it mid-change
bool setAudioDeviceSampleRate(AudioDeviceID device, double rate){
    auto current = [device]{
        Float64 value = 0;
        audioProperty(device, kAudioDevicePropertyNominalSampleRate, value);
        return value;
    };
    if(current() == rate) return true;
    const AudioObjectPropertyAddress address{kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, 0};
    const Float64 value = rate;
    if(AudioObjectSetPropertyData(device, &address, 0, nullptr, sizeof(value), &value) != kAudioHardwareNoError) return false;
    for(int i = 0; i < 150 && current() != rate; i++) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    return current() == rate;
}
#endif
}

#ifdef TARGET_OSX
double scPrepareDeviceSampleRate(const std::string& inputDeviceName, const std::string& outputDeviceName, bool usesInput, double wanted){
    // The servers start together and share the devices
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);

    // The devices scsynth will open: by name as it looks them up, else the
    // system defaults
    AudioDeviceID input = kAudioObjectUnknown, output = kAudioObjectUnknown;
    for(AudioDeviceID device : audioPropertyList<AudioDeviceID>(kAudioObjectSystemObject, kAudioHardwarePropertyDevices)){
        const std::string name = audioDeviceName(device);
        if(name.empty()) continue;
        if(name == inputDeviceName) input = device;
        if(name == outputDeviceName) output = device;
        if(input != kAudioObjectUnknown && output != kAudioObjectUnknown) break;
    }
    if(input == kAudioObjectUnknown) audioProperty(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultInputDevice, input);
    if(output == kAudioObjectUnknown) audioProperty(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice, output);
    if(output == kAudioObjectUnknown) return 0;

    // Without -S scsynth runs at the output device's rate, and with inputs it
    // refuses to start unless the input device is at that rate too
    std::vector<AudioDeviceID> devices{output};
    if(usesInput && input != kAudioObjectUnknown && input != output) devices.push_back(input);

    std::vector<std::vector<AudioValueRange>> supported;
    for(AudioDeviceID device : devices){
        auto ranges = audioPropertyList<AudioValueRange>(device, kAudioDevicePropertyAvailableNominalSampleRates);
        if(!ranges.empty()) supported.push_back(ranges);   // a device that does not say is taken to accept the rate
    }
    const double rate = commonSampleRate(supported, wanted);
    if(rate <= 0) return 0;
    for(AudioDeviceID device : devices){
        if(!setAudioDeviceSampleRate(device, rate)) return 0;
    }
    return rate;
}
#endif

std::string scUgenPluginPaths(const std::string& ugensPlugins, const std::string& scsynthPath, const std::string& excludedExtensions){
    std::string custom = ugensPlugins.empty() ? "" : ofToDataPath(ugensPlugins, true);
    // a saved folder that is gone (the older LocalUgens' data/Supercollider/Ugens) falls back too
    if(!custom.empty() && custom.find(':') == std::string::npos && !ofDirectory::doesDirectoryExist(custom, false)) custom.clear();
    if(custom.empty()){
        const std::string bundled = ofToDataPath("Supercollider/Extensions", true);
        if(ofDirectory::doesDirectoryExist(bundled, false)) custom = bundled;
    }
    const std::string paths = custom.empty() ? "" : custom + ":" + getScPluginPath(scsynthPath);
#ifdef TARGET_OSX
    std::set<std::string> excluded;
    for(const auto& name : ofSplitString(excludedExtensions, ",", true, true)) excluded.insert(name);
    return oceanodeScPlugins::forScsynth(paths, excluded);
#else
    return paths;
#endif
}

serverManager::serverManager(){
    initialized = false;
    volume = 1;
    delay = 0;
    stereomix = false;
    stereomixSize = 2;
    dumpOsc = false;
    busFromSilent = nullptr;
    server = nullptr;
    sc = nullptr;
    configuredNumInputBusChannels = -1;
    configuredNumOutputBusChannels = -1;
};

serverManager::~serverManager(){
    scGlobalPitch::setServerBus(server, -1);
    clearFoldedWaveforms();
    clearTransportGates();
    serverSampleRates.erase(server);
    for(auto node : nodesList) node->free(server);
    nodesList.clear();
    connections.clear(); nodeLinks.clear(); nodeDestroyedListeners.clear();
    releaseGraphBusses();
    mixerRetirements.clear();
}

void serverManager::setup(){
    if(configuredNumInputBusChannels < 0) configuredNumInputBusChannels = preferences.numInputBusChannels;
    if(configuredNumOutputBusChannels < 0) configuredNumOutputBusChannels = preferences.numOutputBusChannels;

    server = new ofxSCServer(preferences.bindAddress, preferences.udpPort, preferences.udpPort+20, preferences.numInputBusChannels, preferences.numOutputBusChannels, preferences.numAudioBusChannels, preferences.numControlBusChannels, preferences.numBuffers);
    watchMixerGraphSync();
    watchSynthdefSync();
    applyMinimumLead();
    serverSampleRates[server] = preferences.hardwareSampleRate;
    if(preferences.local){
        sc = new scStart(preferences);
    }
    boot();
    
    listeners.push(ofEvents().update.newListener([this](ofEventArgs&){
        if(recomputePending && ofGetElapsedTimef() >= recomputeRetryAt){
            recomputePending = false;
            recomputeGraph();
        }
        updateFoldedWaveforms();
        updateTransportGates();
        updateGraphSuspension();
        for(scOutput* output : outputs) if(output != nullptr) output->followInputWidth();
        if(sc != nullptr) for(const auto& name : sc->takeMissingSynthdefs()) synthdefNotFound(name);
        rebuildGraphAfterMissingSynthdef();
        sweepUnusedSynthdefs();
        sendSynthdefFrees();
        sendSynthdefReloads();
        widenMinimumLead();
        sendDeferredPreload();
    }));

    listeners.push(ofxOceanodeShared::getPresetWillBeLoadedEvent().newListener([this](){
        if(ofxOceanodeShared::getPresetLoadType() == ofxOceanodePresetLoadType_ClipboardPaste) return;
        teardownGraphForPresetLoad();
    }));
    
    listeners.push(ofxOceanodeShared::getPresetHasLoadedEvent().newListener([this](){
        if(preferences.loadOnPreset){
            loadSynthdefsFromPreset(ofxOceanodeShared::getCurrentPresetPath());
        }
        // What this preset does not use goes once its graph has been built
        // (notifyGraphComputed) and has run a few seconds: sweepUnusedSynthdefs
        if(loadsUsedOnly()){ sweepPending = true; graphBuiltSinceSweepAsked = false; }
        sweepNotBeforeMs = ofGetElapsedTimeMillis() + 5000;
        recomputeGraph();
    }));
    
    listeners.push(server->serverBootedEvent.newListener([this](){
        clearFoldedWaveforms(true);
        clearTransportGates(true);
        foldedWaveformDefAttempted = foldedWaveformDefLoaded = false;
        glideSynths.clear();   // their nodes went with the previous server: nothing to free
        initialized = false;
        initialize();
    }));
    listeners.push(server->serverInitializedEvent.newListener([this](){
        clearFoldedWaveforms(true);
        clearTransportGates(true);
        initialized = true;
        applyMinimumLead();   // the buffer size may have changed with the restart
        mixerGraphSyncID=-1;
        synthdefSyncID=-1;
        preloadSyncID=-1;
        preloadingFolders.clear();   // loadDefs() sent them before the initialization /sync
        reportedMissingSynthdefs.clear();
        rebuildAfterSynthdefLoad = false;
        missingSynthdefRebuilds = 0;
        everythingRequired = false;
        sweepPending = false;
        synthdefsToFree.clear();   // the new server has none of them
        synthdefFilesToLoad.clear();   // loadDefs() sent everything
        synthdefReloadFrees.clear();
        graphGeneration++;
        // The synths went with the old server; the nodes still hold the flag
        clearGraphSuspension(true);
        // Folders required while the server was booting / loading the
        // SynthDef tree came after loadDefs() and were never sent. Loaded
        // before the graph is rebuilt; the /sync keeps
        // areRequiredSynthdefsLoading() true until they are in.
        if(!foldersRequiredDuringInit.empty()){
            for(const auto& path : foldersRequiredDuringInit) sendSynthdefLoad(path);
            foldersRequiredDuringInit.clear();
            server->requestNRTSync();
            requestSynthdefSync();
        }
        nodesList.clear();
        releaseGraphBusses();

        // Server initialization resets the audio bus allocator, so the old
        // reserved silent bus address may now point to a live allocation.
        busFromSilent.reset();
        busFromSilent = std::make_unique<ofxSCBus>(RATE_AUDIO, MAX_NODE_CHANNELS, server);
        allocateTransposeBus();
        recomputeGraph();
        
        setVolume(volume);
        setDelay(delay);
        setStereoMix(stereomix);
        setStereoMixSize(stereomixSize);
    }));
	
	if(busFromSilent == nullptr) busFromSilent = std::make_unique<ofxSCBus>(RATE_AUDIO, MAX_NODE_CHANNELS, server);
    if(transposeBus == nullptr) allocateTransposeBus();
}

// Global Transpose / Scale: the control buses the pitched Boxes read (scGlobalPitch.h).
// Like busFromSilent they live as long as the server's allocator, never freed.
// Once the server is initialized (its Defaults loaded), the values go through
// GlobalPitchGlide when that SynthDef is installed: written into a hidden
// block, glided into the one the Boxes read. It runs at the head of the root
// group, so a preset load (which frees group 1) leaves it running and it runs
// before every synth reading the values.
void serverManager::allocateTransposeBus(){
    const int size = scGlobalPitch::NumBuses;   // every Global Pitch scope's blocks
    if(initialized) for(auto& synth : glideSynths) synth->free();   // previous ones on this same server
    glideSynths.clear();
    glideSourceBus.reset();
    transposeBus.reset();
    transposeBus = std::make_unique<ofxSCBus>(RATE_CONTROL, size, server);
    const std::string glideDef = ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults/Core/GlobalPitchGlide.scsyndef", true);
    if(!initialized || !ofFile::doesFileExist(glideDef)){
        scGlobalPitch::setServerBus(server, transposeBus->index);
        return;
    }
    glideSourceBus = std::make_unique<ofxSCBus>(RATE_CONTROL, size, server);
    // The source holds the values before the synths start, so their glide starts there
    scGlobalPitch::setServerBus(server, transposeBus->index, glideSourceBus->index);
    // One GlobalPitchGlide per scope: its own part of the buses, its own Glide
    std::vector<int> glideNodes;
    for(int slot = 0; slot < scGlobalPitch::MaxScopes; slot++){
        auto synth = std::make_unique<ofxSCSynth>("GlobalPitchGlide", server);
        synth->set("in", glideSourceBus->index + slot * scGlobalPitch::ScopeSize);
        synth->set("out", transposeBus->index + slot * scGlobalPitch::ScopeSize);
        synth->set("glide", scGlobalPitch::glide(slot));
        synth->set("shiftGlide", scGlobalPitch::shiftGlide(slot));
        synth->create(0, 0);   // head of the root group
        glideNodes.push_back(synth->nodeID);
        glideSynths.push_back(std::move(synth));
    }
    scGlobalPitch::setServerBus(server, transposeBus->index, glideSourceBus->index, glideNodes);
}

// scsynth executes a timetagged bundle at its instant only if that instant is
// still ahead of the buffer it is computing, which the device plays later
// than the wall clock by its buffer and output latency. Anything stamped
// closer is executed on arrival and logged "late": the same result as an
// untimed send, so the server sends those untimed (ofxSCServer::
// setMinimumLeadSeconds). The buffer size gives the floor; the device's own
// latency is unknown, so scsynth's own "late" reports widen it (repeated ones
// only, a single late bundle is a host hitch), up to 50 ms; it eases back when
// they stop.
double serverManager::baseLeadSeconds() const {
    const double rate = preferences.hardwareSampleRate > 0 ? preferences.hardwareSampleRate : 44100.0;
    // 0 = the device's default buffer, unknown here: assume a large one
    const double buffer = (preferences.hardwareBufferSize > 0 ? preferences.hardwareBufferSize : 512) / rate;
    return 2.0 * buffer + 0.005;
}

void serverManager::applyMinimumLead(){
    if(server != nullptr) server->setMinimumLeadSeconds(baseLeadSeconds());
}

void serverManager::widenMinimumLead(){
    if(sc == nullptr || server == nullptr) return;
    const float now = ofGetElapsedTimef();
    const double base = baseLeadSeconds();
    const double current = server->getMinimumLeadSeconds();
    const double late = sc->takeMaxLateSeconds();
    if(late > 0.0){
        // One late bundle is a host hitch (a preset load, a stalled frame); a
        // device that really plays behind the clock reports them steadily.
        if(now - lateWindowStart > 5.0f){ lateWindowStart = now; lateReports = 0; lateMax = 0.0; }
        lateReports++;
        lateMax = std::max(lateMax, late);
        lastLateAt = now;
        if(lateReports < 3) return;
        lateReports = 0;
        const double wanted = std::min(0.05, current + lateMax + 0.002);
        lateMax = 0.0;
        if(wanted <= current + 1e-4) return;
        server->setMinimumLeadSeconds(wanted);
        ofLogWarning("serverManager") << "scsynth keeps running bundles late (" << (int)std::round(late * 1000.0)
            << " ms behind): timetagged sends closer than " << (int)std::round(wanted * 1000.0)
            << " ms now go untimed";
    }else if(current > base + 1e-4 && now - lastLateAt > 30.0f){
        // Quiet for a while: ease back towards the buffer-based floor
        lastLateAt = now;
        server->setMinimumLeadSeconds(std::max(base, (current + base) * 0.5));
    }
}

static std::string synthdefFolderKey(const std::string& folder);   // below

void serverManager::draw(){
    if(ImGui::MenuItem("Boot Server")){
        boot();
    }

    if(ImGui::MenuItem("Kill Server")){
        if(preferences.local){
            kill();
        }
    }

    if(ImGui::Checkbox("Local", &preferences.local)){
        if(!preferences.local){
            if(sc != nullptr){
                sc->killServer();
                delete sc;
                sc = nullptr;
            }
        }else{
            sc = new scStart(preferences);
        }
    }

    if(ImGui::Checkbox("Load Synthdefs On Preset", &preferences.loadOnPreset)){
        if(!preferences.loadOnPreset){
            reloadDefs();   // everything the server does not have yet
        }
    }
    ImGui::BeginDisabled(!preferences.loadOnPreset);
    if(ImGui::Checkbox("Preload Preset Bank", &preferences.preloadBank) && !preferences.preloadBank){
        deferredPreloadFolders.clear();   // what was sent stays loaded
    }
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Also load, in the background, the SynthDefs of the other presets in the loaded preset's folder");
    ImGui::EndDisabled();

    ImGui::BeginDisabled(!preferences.loadOnPreset);
    if(ImGui::Checkbox("Load Only Used SynthDefs", &preferences.loadUsedOnly) && !preferences.loadUsedOnly){
        // Back to whole folders: the ones of the single builds in use (a
        // node changing N Chan expects all its builds there), and the
        // Defaults folders left out at boot
        for(const auto& file : requiredSynthdefFiles)
            requiredSynthdefFolders.insert(synthdefFolderKey(ofFilePath::getEnclosingDirectory(file, false)));
        requiredSynthdefFiles.clear();
        reloadDefs();   // what the server does not have yet
    }
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Less memory: a Box's SynthDefs are loaded when the Box is used, and a SynthDef node\n"
                          "loads only the build of its N Chan. Changing N Chan waits a moment for the new build.\n"
                          "What a newly loaded preset does not use is unloaded a few seconds later.\n"
                          "Takes full effect when the server restarts. Preload Preset Bank still loads whole folders.");
    ImGui::EndDisabled();

    if(ImGui::MenuItem("Load Defs")){
        if(synthdefReloadCallback) synthdefReloadCallback();
        reloadDefs();   // what is new or was rebuilt
    }

    // Volume, Mute and Delay are the controller's master controls (all servers)
    ImGui::Separator();

    if(ImGui::BeginMenu("Connection")){
        ImGui::PushItemWidth(ImGui::GetFontSize() * 18.0f);
        ImGui::InputInt("Udp Port", &preferences.udpPort);

        int intaddress[4] = {0, 0, 0, 0};
        vector<string> splitAddress = ofSplitString(preferences.bindAddress, ".");
        // An address with fewer than four parts used to index past the end
        for(int i = 0; i < 4 && i < (int)splitAddress.size(); i++){
            intaddress[i] = ofToInt(splitAddress[i]);
        }
        if(ImGui::InputInt4("Bind Address", &intaddress[0])){
            for(int& part : intaddress) part = ofClamp(part, 0, 255);
            // No trailing dot ("127.0.0.1.", which scsynth's -B rejects)
            preferences.bindAddress = ofToString(intaddress[0]) + "."
                                + ofToString(intaddress[1]) + "."
                                + ofToString(intaddress[2]) + "."
                                + ofToString(intaddress[3]);
        }

        ImGui::PopItemWidth();
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Audio")){
        ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);
        ImGui::InputInt("Audio Busses", &preferences.numAudioBusChannels);
        ImGui::InputInt("Control Busses", &preferences.numControlBusChannels);
        ImGui::InputInt("Input Channels", &preferences.numInputBusChannels);
        ImGui::InputInt("Output Channels", &preferences.numOutputBusChannels);
        ImGui::InputInt("Block Size", &preferences.blockSize);
        ImGui::InputInt("Buffer Size", &preferences.hardwareBufferSize);
        ImGui::InputInt("Sampling Rate", &preferences.hardwareSampleRate);
        ImGui::InputFloat("Safety Clip Th", &preferences.safetyClipThreshold);

        ImGui::Text("Output Device: %s", preferences.deviceName == "nil" ? "Default" : preferences.deviceName.c_str());
        ImGui::Text("Input Device: %s", preferences.inputDeviceName == "nil" ? "Default" : preferences.inputDeviceName.c_str());

        ImGui::PopItemWidth();
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Extensions")){
        // The heavy ones: every scsynth loads them whether or not a node uses them
        const auto toggle = [this](const char* label, const std::string& folder, const char* tip){
            auto names = ofSplitString(preferences.excludedExtensions, ",", true, true);
            const auto found = std::find(names.begin(), names.end(), folder);
            bool loaded = found == names.end();
            if(ImGui::Checkbox(label, &loaded)){
                if(loaded) names.erase(found); else names.push_back(folder);
                preferences.excludedExtensions = ofJoinString(names, ",");
            }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nTakes effect when this server restarts.", tip);
        };
        toggle("RAVE (nn.ar)", "nn.ar", "59 MB of memory in this server. Off: SC RAVE nodes do not play on it.");
        toggle("FluCoMa", "FluidCorpusManipulation", "10 MB of memory in this server. Off: SynthDefs with Fluid* UGens do not play on it.");
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Resources")){
        ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);
        ImGui::InputInt("Num Buffers", &preferences.numBuffers);
        ImGui::InputInt("Max Nodes", &preferences.maxNodes);
        ImGui::InputInt("Max Synthdefs", &preferences.maxSynthDefs);
        ImGui::InputInt("Mem Size", &preferences.memSize);
        ImGui::InputInt("Num Wire Bufs", &preferences.numWireBufs);
        ImGui::InputInt("Num R Gens", &preferences.numRGens);
        ImGui::InputInt("Max Logins", &preferences.maxLogins);
        ImGui::PopItemWidth();
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Diagnostics")){
        bool verb = preferences.verbosity;
        if(ImGui::Checkbox("Verbosity", &verb)){
            if(verb) preferences.verbosity = 1;
            else preferences.verbosity = 0;
        }

        // the servers' UGens: data/Supercollider/Extensions (or a custom folder set in the preferences)
        ImGui::TextDisabled("UGens: %s", preferences.ugensPlugins.empty() ? "data/Supercollider/Extensions" : preferences.ugensPlugins.c_str());

        if(ImGui::Checkbox("Dump Osc", &dumpOsc)){
            ofxOscMessage m;
            m.setAddress("/dumpOSC");
            if(dumpOsc) m.addIntArg(1);
            else m.addIntArg(0);
            server->sendMsg(m);
        }
        ImGui::EndMenu();
    }
}

void serverManager::boot(){
    if(preferences.local && sc != nullptr){
        sc->setPreferences(preferences);
        sc->start();
    }
}

void serverManager::initialize(){
    server->notify();
    
    ofxOscMessage m2;
    m2.setAddress("/g_new");
    m2.addIntArg(1);
    m2.addIntArg(0);
    m2.addIntArg(0);
    server->sendMsg(m2);
    
    loadDefs();
    
    server->sendInitializationSyncMessage();
}

// Asks scsynth to quit, with nothing left in its tree: scsynth 3.14 unloads
// its plugins before it deletes the nodes still alive, and then crashes in a
// UGen's destructor on the way out (a crash report for every restart).
void serverManager::sendQuit(){
    if(server == nullptr) return;
    ofxOscMessage freeAll;
    freeAll.setAddress("/g_freeAll");
    freeAll.addIntArg(0);
    server->sendMsg(freeAll);
    ofxOscMessage quit;
    quit.setAddress("/quit");
    server->sendMsg(quit);
}

void serverManager::kill(){
    clearFoldedWaveforms();
    clearTransportGates(true);
    initialized = false;
    if(server != nullptr) server->resetBootState();
    if(preferences.local && sc != nullptr){
        sendQuit();
        sc->killServer();
    }
}

void serverManager::prepareForRestart(){
    clearFoldedWaveforms();
    clearTransportGates(true);
    initialized = false;
    if(server != nullptr) server->resetBootState();
    if(preferences.local){
        sendQuit();
        if(sc == nullptr) sc = new scStart(preferences);
        sc->setPreferences(preferences);
        sc->killServer();
    }
}

void serverManager::setAudioDeviceNames(const std::string& outputDeviceName, const std::string& inputDeviceName, int inputChannels, int outputChannels){
    if(configuredNumInputBusChannels < 0) configuredNumInputBusChannels = preferences.numInputBusChannels;
    if(configuredNumOutputBusChannels < 0) configuredNumOutputBusChannels = preferences.numOutputBusChannels;

    preferences.deviceName = (outputDeviceName.empty() || outputDeviceName == "Default") ? "nil" : outputDeviceName;
    preferences.inputDeviceName = (inputDeviceName.empty() || inputDeviceName == "Default") ? "nil" : inputDeviceName;
    preferences.numInputBusChannels = configuredNumInputBusChannels;
    preferences.numOutputBusChannels = configuredNumOutputBusChannels;

    if(inputChannels > 0 && configuredNumInputBusChannels > inputChannels){
        ofLogNotice("serverManager") << "Clamping SC input channels for "
            << (preferences.inputDeviceName != "nil" ? preferences.inputDeviceName : preferences.deviceName)
            << " from " << configuredNumInputBusChannels << " to " << inputChannels;
        preferences.numInputBusChannels = inputChannels;
    }
    if(preferences.deviceName != "nil" && outputChannels > 0 && configuredNumOutputBusChannels > outputChannels){
        ofLogNotice("serverManager") << "Clamping SC output channels for " << preferences.deviceName
            << " from " << configuredNumOutputBusChannels << " to " << outputChannels;
        preferences.numOutputBusChannels = outputChannels;
    }
}

// One spelling per folder: nodes give theirs with a trailing slash
// (getEnclosingDirectory), the SynthDef index without, and each spelling
// was loaded once
static std::string synthdefFolderKey(const std::string& folder){
    if(folder.empty()) return folder;
    return ofFilePath::removeTrailingSlash(std::filesystem::path(folder).lexically_normal().string());
}

static void eachSynthdefFile(const std::string& path, const std::function<void(const std::filesystem::path&)>& visit){
    std::error_code error;
    const std::filesystem::path p(path);
    if(std::filesystem::is_regular_file(p, error)){ if(p.extension() == ".scsyndef") visit(p); return; }
    for(auto it = std::filesystem::recursive_directory_iterator(p, std::filesystem::directory_options::skip_permission_denied, error);
        !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)){
        if(it->is_regular_file() && it->path().extension() == ".scsyndef") visit(it->path());
    }
}

static std::pair<uintmax_t, long long> synthdefStampOf(const std::filesystem::path& file){
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    const auto time = std::filesystem::last_write_time(file, error);
    return {error ? 0 : size, (long long)time.time_since_epoch().count()};
}

void serverManager::setVolume(float _volume){
    volume = _volume;
    for(auto &o : outputs) o->setVolume(volume);
    
}

void serverManager::setDelay(int _delay){
    delay = _delay;
    for(auto &o : outputs) o->setDelay(delay);
}

void serverManager::setStereoMix(bool _stereomix){
    stereomix = _stereomix;
    for(auto &o : outputs) o->setStereoMix(stereomix);
}

void serverManager::setStereoMixSize(int _stereomixSize){
    stereomixSize = _stereomixSize;
    for(auto &o : outputs) o->setStereoMixSize(stereomixSize);
}

void serverManager::setHardwareSampleRate(int sampleRate){
    if(sampleRate > 0){
        preferences.hardwareSampleRate = sampleRate;
        if(server != nullptr){
            serverSampleRates[server] = sampleRate;
        }
    }
}

int serverManager::getSampleRateForServer(ofxSCServer* server){
    auto it = serverSampleRates.find(server);
    if(it != serverSampleRates.end() && it->second > 0){
        return it->second;
    }
    return scPreferences().hardwareSampleRate;
}

void serverManager::addOutput(scOutput *output){
    outputs.push_back(output);
    setVolume(volume);
    setDelay(delay);
    setStereoMix(stereomix);
    setStereoMixSize(stereomixSize);
}

void serverManager::removeOutput(scOutput *output){
    outputs.erase(std::remove(outputs.begin(), outputs.end(), output), outputs.end());
    recomputeGraph();
}

bool serverManager::loadFoldedWaveformDef(){
    if(foldedWaveformDefAttempted) return foldedWaveformDefLoaded;
    foldedWaveformDefAttempted = true;
    const std::string relative = std::string(SYNTHDEF_DIRECTORY)
        + "/Defaults/Analysis/foldedWaveform/oceanodeFoldedWaveform.scsyndef";
    auto path = std::filesystem::path(ofToDataPath(relative, true));
    if(!std::filesystem::exists(path))
        path = std::filesystem::path(__FILE__).parent_path().parent_path() / "data" / relative;
    auto bytes = ofBufferFromFile(path.string(), true);
    if(bytes.size() == 0){
        ofLogError("serverManager") << "Missing folded waveform SynthDef: " << relative;
        return false;
    }
    ofxOscMessage message;
    message.setAddress("/d_recv");
    message.addBlobArg(bytes);
    server->sendMsg(message);
    server->requestNRTSync();
    foldedWaveformDefLoaded = true;
    return true;
}

const std::vector<float>* serverManager::requestFoldedWaveform(const nodePort& port){
    if(!server || !initialized || server->isNRTCapturing()) return nullptr;
    // Check membership before dereferencing a forwarded Macro/Router/Portal
    // port; graph teardown can leave an old value visible for one frame.
    if(std::find(nodesList.begin(), nodesList.end(), port.getNodeRef()) == nodesList.end()) return nullptr;
    scNode::ScopedNoTap display;   // a folded node's scope keeps nothing running
    const int bus = port.getBusIndex(server);
    if(bus < 0 || !loadFoldedWaveformDef()) return nullptr;
    auto& capture = foldedWaveforms[bus];
    capture.lastDrawFrame = ofGetFrameNum();
    static const std::vector<float> waiting;
    return capture.bus ? &capture.bus->readValues : &waiting;
}

void serverManager::clearFoldedWaveforms(bool serverReset){
    for(auto& entry : foldedWaveforms){
        auto& capture = entry.second;
        if(!serverReset){
            if(capture.synth) capture.synth->free();
            if(capture.bus) capture.bus->free();
        }
        // At reboot the server has already reset its allocators/tables.
        // Old ranges must not be freed into the new allocator generation.
    }
    foldedWaveforms.clear();
    lastFoldedWaveformPoll = -1;
}

void serverManager::updateFoldedWaveforms(){
    if(!server || !initialized || server->isNRTCapturing()){
        if(!foldedWaveforms.empty()) clearFoldedWaveforms();
        return;
    }
    const uint64_t frame = ofGetFrameNum();
    // Two-frame grace covers update/draw ordering. Expanding/culling a node
    // stops both DSP and OSC without a persistent subscription or GUI listener.
    for(auto it = foldedWaveforms.begin(); it != foldedWaveforms.end();){
        if(frame > it->second.lastDrawFrame + 2){
            if(it->second.synth) it->second.synth->free();
            if(it->second.bus) it->second.bus->free();
            it = foldedWaveforms.erase(it);
        }else ++it;
    }
    if(foldedWaveforms.empty() || mixerGraphSyncID >= 0 || areRequiredSynthdefsLoading()) return;
    const double now = ofGetElapsedTimef();
    if(lastFoldedWaveformPoll >= 0 && now - lastFoldedWaveformPoll < 0.05) return;
    lastFoldedWaveformPoll = now;
    for(auto& entry : foldedWaveforms){
        auto& capture = entry.second;
        if(!capture.bus){
            auto bus = std::make_unique<ofxSCBus>(RATE_CONTROL, foldedWaveformSamples, server);
            if(bus->index < 0) continue;
            capture.bus = std::move(bus);
            capture.synth = std::make_unique<ofxSCSynth>("oceanodeFoldedWaveform", server);
            capture.synth->set("in", entry.first);
            capture.synth->set("out", capture.bus->index);
            capture.synth->createAndRun(1, 1, true);
        }
        capture.bus->requestValues(); // Existing ofxSuperCollider batching.
    }
}

void serverManager::clearTransportGates(bool serverGone){
    if(!serverGone) for(auto& node : transportGates) for(auto& gate : node.second.synths) gate->free();
    transportGates.clear();
}

// Once per frame: a node whose transport started or stopped fades its gates
void serverManager::updateTransportGates(){
    if(!server || !initialized) return;
    for(auto& entry : transportGates){
        const float level = entry.first->isMutedByTransport() ? 0.0f : 1.0f;
        if(level == entry.second.level) continue;
        entry.second.level = level;
        for(auto& gate : entry.second.synths) gate->set("gate", level);
    }
}

void serverManager::releaseGraphBusses(){
    for(auto& node:busses) for(auto& port:node.second) port.second->free();
    busses.clear(); outputBussesRefToNode.clear();
}

std::string serverManager::reportAudioBusExhaustion(const std::vector<scNode*>& current, const std::vector<scNode*>& wanted,
                                                    scNode* starved, int starvedOutput, int reservedNow){
    // A refused rebuild can be asked for again within moments: one report per burst.
    const uint64_t now = std::max<uint64_t>(1, ofGetElapsedTimeMillis());
    if(lastBusReportMs != 0 && now - lastBusReportMs < 30000) return {};
    lastBusReportMs = now;

    const auto in = [](const std::vector<scNode*>& list, scNode* node){ return std::find(list.begin(), list.end(), node) != list.end(); };
    const auto name = [](scNode* node){ return node->nodeName() + " " + ofToString(node->getNumIdentifier()); };
    const auto row = [](std::ostringstream& out, const std::string& label, long value, const std::string& note = {}){
        out << "  " << std::left << std::setw(40) << label << std::right << std::setw(8) << value;
        if(!note.empty()) out << "   " << note;
        out << "\n";
    };

    const auto* pool = server->allocatorBusAudio;
    const auto usage = pool->usage();
    const int hardware = std::max(0, configuredNumInputBusChannels) + std::max(0, configuredNumOutputBusChannels);

    std::ostringstream out;
    out << "SuperCollider audio bus pool exhausted\n"
        << "======================================\n"
        << "When:    " << ofGetTimestampString("%Y-%m-%d %H:%M:%S") << "\n"
        << "Server:  port " << preferences.udpPort << "\n"
        << "Preset:  " << ofxOceanodeShared::getCurrentPresetPath() << "\n"
        << "Failed:  reserving " << MAX_NODE_CHANNELS << " channels for output " << starvedOutput
        << " of " << (starved ? name(starved) : std::string("?")) << "\n\n";

    out << "Pool (channels)\n";
    row(out, "capacity", pool->capacity);
    row(out, "hardware inputs and outputs", hardware, "never handed out");
    row(out, "carved out so far", pool->pos - hardware, "only a server reboot gives these back");
    row(out, "never carved out", pool->capacity - pool->pos);

    // A freed range goes back to a list of its own size and is handed out
    // again only to a request of that size: a size with many ranges in use, or
    // many free ones nobody asks for again, is where the pool went.
    out << "\nBy range size (a freed range is reused only by a request of the same size)\n"
        << "    size   ranges   in use     free   channels in use   channels free\n";
    long channelsInUse = 0, channelsFree = 0;
    for(const auto& entry : usage){
        const int size = entry.first, used = entry.second.ranges - entry.second.free;
        channelsInUse += long(used) * size; channelsFree += long(entry.second.free) * size;
        out << std::right << std::setw(8) << size << std::setw(9) << entry.second.ranges << std::setw(9) << used
            << std::setw(9) << entry.second.free << std::setw(18) << long(used) * size
            << std::setw(16) << long(entry.second.free) * size << "\n";
    }
    out << std::right << std::setw(8) << "total" << std::setw(27) << "" << std::setw(18) << channelsInUse << std::setw(16) << channelsFree << "\n";

    // The graph's own share: one range of MAX_NODE_CHANNELS per node output.
    // A key of `busses` can be a node destroyed since the last rebuild, so only
    // the nodes of the two lists (all alive) are ever dereferenced.
    int running = 0, joining = 0, gone = 0;
    for(const auto& entry : busses){
        const int ports = int(entry.second.size());
        if(in(current, entry.first)) running += ports;
        else if(in(wanted, entry.first)) joining += ports;
        else gone += ports;
    }
    const auto graphSize = usage.find(MAX_NODE_CHANNELS);
    const int graphSizeInUse = graphSize == usage.end() ? 0 : graphSize->second.ranges - graphSize->second.free;
    const int silent = busFromSilent && busFromSilent->index >= 0 ? 1 : 0;
    out << "\nRanges of " << MAX_NODE_CHANNELS << " channels in use, by holder\n";
    row(out, "silent bus", silent);
    row(out, "ports of the graph running now", running);
    row(out, "ports of nodes joining the graph", joining);
    row(out, "ports of nodes gone from the graph", gone, "released by the next rebuild that succeeds");
    row(out, "held by something else", graphSizeInUse - silent - running - joining - gone, "a node's private bus, or never given back");
    row(out, "reserved by the refused rebuild", reservedNow, "counted above; released again now");

    const auto list = [&](const std::string& title, const std::vector<scNode*>& nodes, const std::vector<scNode*>& other, const char* mark){
        out << "\n" << title << " (" << nodes.size() << " nodes)\n";
        for(auto* node : nodes){
            const auto held = busses.find(node);
            out << "  " << std::left << std::setw(40) << name(node) << std::right << std::setw(3) << node->getNumOutputs() << " outputs"
                << std::setw(5) << (held == busses.end() ? 0 : int(held->second.size())) << " ports held"
                << (in(other, node) ? "" : mark) << "\n";
        }
    };
    list("Graph running now", current, wanted, "   leaving");
    list("Graph asked for", wanted, current, "   new");

    std::filesystem::path folder(ofToDataPath("Supercollider/Reports", true));
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const auto path = folder / ("audio-bus-exhausted_" + ofGetTimestampString("%Y-%m-%d_%H-%M-%S") + "_port" + ofToString(preferences.udpPort) + ".txt");
    std::ofstream file(path);
    if(!file){
        // No file: the report still reaches the log.
        ofLogError("serverManager") << "Could not write " << path.string() << "\n" << out.str();
        return {};
    }
    file << out.str();
    return path.string();
}

void serverManager::watchMixerGraphSync(){
    mixerGraphSyncListener=server->newFeedbackMessage.newListener([this](ofxOscMessage& message){
        if(message.getAddress()!="/synced" || message.getNumArgs()!=1
           || message.getArgAsInt(0)!=mixerGraphSyncID) return;
        mixerGraphSyncID=-1;
        const auto routingTicket=mixerRoutingSubmitted;
        for(auto* node:nodesList) node->graphDidRebuild(server,true);
        notifyGraphComputed();
        completeMixerRouting(routingTicket);
    });
}

void serverManager::teardownGraphForPresetLoad(bool freeGroup){
    if(server == nullptr) return;
    mixerGraphSyncID=-1;
    clearFoldedWaveforms();
    clearTransportGates();

    // Every synth in group 1, including those outside the graph, goes below.
    graphGeneration++;

    outputBussesRefToNode.clear();
    connections.clear();
    // Every link holds raw pointers to nodes that are about to be freed just
    // below. Anything reading them between here and the next recomputeGraph()
    // -- a node constructed later in the same preset load, for instance --
    // would dereference freed memory.
    nodeLinks.clear();
    nodesListChanged = true;

    clearGraphSuspension(true);
    const int silentBusIndex = busFromSilent != nullptr ? busFromSilent->index : 0;
    for(auto node : nodesList){
        if(node != nullptr){
            node->resetInputBusses(server, silentBusIndex);
            node->free(server);
        }
        // They are out of the graph now: stop listening for their destruction
        // (the entries outlived every teardown)
        nodeDestroyedListeners.erase(node);
    }
    nodesList.clear();

    releaseGraphBusses();

    if(initialized && freeGroup){
        ofxOscMessage m;
        m.setAddress("/g_freeAll");
        m.addIntArg(1);
        server->sendMsg(m);
    }
}

// ofxSCServer's coalescing for a stretch of code: begun here, ended by end()
// or, when that is never reached (a return, an exception), on leaving scope.
namespace {
struct CoalescingScope {
    explicit CoalescingScope(ofxSCServer* s) : server(s) { server->beginCoalescing(); }
    ~CoalescingScope() { end(); }
    void end() { if(server != nullptr) { server->endCoalescing(); server = nullptr; } }
    CoalescingScope(const CoalescingScope&) = delete;
    CoalescingScope& operator=(const CoalescingScope&) = delete;
private:
    ofxSCServer* server;
};
}

void serverManager::recomputeGraph(){
    // Output destructors still unregister themselves, but remaining input
    // ports can reference nodes already deleted by this (or a parent) canvas.
    // Do not traverse the graph, send synth updates or notify graph listeners.
    if(ofxOceanodeContainer::isClearingContainers()) return;
    if(ofxOceanodeShared::isPresetLoading()) return;
    if(!initialized) return;
    const auto routingTicket=mixerRoutingRequested;
//    ofLog() << "Recompute Graph";
    if(outputs.size() == 0){
        clearFoldedWaveforms();
        clearTransportGates();
        mixerGraphSyncID=-1;
        clearGraphSuspension(true);
        for(auto node : nodesList) node->free(server);
        nodesList.clear();
        connections.clear(); nodeLinks.clear(); nodeDestroyedListeners.clear();
        releaseGraphBusses();
        mixerRoutingSubmitted=routingTicket;
        if(routingTicket>mixerRoutingCompleted && !(server->isNRTCapturing() && server->isNRTCaptureOnly())) {
            server->setBLatency(true); mixerGraphSyncID=server->requestSync(); server->setBLatency(false);
            return;
        }
    }else{
        
//        server->setWaitToSend(true);
        
        
//        for(auto &b : busses) b.free();
        
        
        // Nodes that span servers ask which graph they are part of
        scNode::ScopedGraphTraversal traversal(server);

        std::vector<scNode*> newNodesList;
        std::map<scNode*, std::pair<int, std::vector<int>>> nodeChilds;
        for(int i = 0; i < outputs.size(); i++){
            if(outputs[i]->isInputConnected()){
                outputs[i]->getInputNode()->appendOrderedNodes(newNodesList, nodeChilds);
            }
        }
        for(int i = 0; i < outputs.size(); i++){
            if(outputs[i]->isInputConnected()){
                newNodesList.push_back(outputs[i]);
            }
        }
        const bool audioMixer=routingTicket>mixerRoutingCompleted || std::any_of(newNodesList.begin(),newNodesList.end(),[](const auto* node){return node->isMacroMixerBridge();});
        // With Load On Preset a node's SynthDefs may not be on the server yet
        // (a macro loaded from its window, a node added by hand): its folder
        // is loaded now, and the graph waits for it below.
        if(audioMixer || preferences.loadOnPreset) {
            requiringForGraph = true;
            for(auto* node:newNodesList){
                // The one build a SynthDef node plays, when it knows it
                const auto files = loadsUsedOnly() ? node->requiredSynthdefFiles() : std::vector<std::string>();
                if(files.empty()) requireSynthdefFolder(node->requiredSynthdefFolder());
                else for(const auto& file : files) requireSynthdefFile(file);
                // The Defaults folders left out at boot
                requireLazyDefaultsFor(node->nodeName());
            }
            requiringForGraph = false;
        }
        {
            // Samples this server does not have yet (a node that plays on one
            // server does not load them on the others): waited for as SynthDefs are
            bool loading = false;
            for(auto* node:newNodesList) loading = node->loadResourcesForGraph(server) || loading;
            if(loading && initialized){ server->requestNRTSync(); requestSynthdefSync(); }
        }
        if(audioMixer) {
            if(areRequiredSynthdefsLoading()) {
                for(auto* node:newNodesList) node->graphWillRebuild(server);
                recomputePending=true;
                recomputeRetryAt=ofGetElapsedTimef()+kRecomputeRetrySec;
                return; // Existing routing/audio stays untouched while /sync is pending.
            }
        }else if(waitingForSynthdefs()) {
            for(auto* node:newNodesList) node->graphWillRebuild(server);
            recomputePending=true;
            recomputeRetryAt=ofGetElapsedTimef()+kRecomputeRetrySec;
            return; // Existing routing/audio stays untouched until they are loaded.
        }
        
        std::map<nodePort, std::vector<scNode*>> newConnections;
        
        for (auto it = newNodesList.rbegin(); it != newNodesList.rend(); ++it) {
            (*it)->getConnections(newConnections);
        }
        
        //Skip all proceses if the list is the same and if the nodeList has not changed (due to destroyed nodes)
        std::vector<bool> newAudioEnabled;
        for(auto* node : newNodesList) newAudioEnabled.push_back(node->isAudioEnabled());
        std::vector<bool> newMuteWhenStopped;
        for(auto* node : newNodesList) newMuteWhenStopped.push_back(node->getMuteWhenStopped());
        if(nodesList == newNodesList && !nodesListChanged && newConnections == connections &&
           graphAudioEnabled == newAudioEnabled && graphMuteWhenStopped == newMuteWhenStopped){
            if(audioMixer && mixerGraphSyncID>=0 && routingTicket>mixerRoutingSubmitted) {
                mixerRoutingSubmitted=routingTicket;
                server->setBLatency(true); mixerGraphSyncID=server->requestSync(); server->setBLatency(false);
                return;
            }
            // A SynthDef /sync can defer a rebuild even when its topology did
            // not change. Release that readiness fence on the unchanged graph.
            if(audioMixer && mixerGraphSyncID<0) {
                mixerRoutingSubmitted=routingTicket;
                for(auto* node:newNodesList) node->graphDidRebuild(server,true);
                notifyGraphComputed();   // through the wrapper: external taps are counted afresh
                completeMixerRouting(routingTicket);
            }
            return;
        }
        
        const auto previousNodes=nodesList;
        
        std::vector<scNode*> toCreateNodes;
        std::vector<scNode*> toUpdateNodes;
        
        for(auto &node : newNodesList){
            auto nodeInListIter = std::find(nodesList.begin(), nodesList.end(), node);
            if(nodeInListIter != nodesList.end()){
                toUpdateNodes.push_back(node);
                nodesList.erase(nodeInListIter);
            }else{
                toCreateNodes.push_back(node);
            }
        }
        clearFoldedWaveforms();
        // The buses of nodes leaving the graph in this rebuild (and of ports a
        // node no longer has) go back to the pool. Only the nodes of the new
        // list are dereferenced: a key of `busses` may be a destroyed node.
        const auto releaseLeavingBusses=[&](bool release) {
            int count=0;
            for(auto b=busses.begin();b!=busses.end();) {
                const bool retained=std::find(newNodesList.begin(),newNodesList.end(),b->first)!=newNodesList.end();
                for(auto port=b->second.begin();port!=b->second.end();) {
                    if(!retained || port->first>=b->first->getNumOutputs()) {
                        ++count;
                        if(release) { port->second->free(); port=b->second.erase(port); continue; }
                    }
                    ++port;
                }
                if(release && b->second.empty()) b=busses.erase(b); else ++b;
            }
            return count;
        };
        // The pool can be short of what the old and the new graph hold together
        // and still have room for the new one alone (a source replaced by
        // another of its size). The leaving nodes' buses are then handed to the
        // new ones: released here instead of after the reservation. Releasing
        // is bookkeeping only, nothing is sent, and every leaving synth is
        // freed below before a new one is created, so no two synths ever write
        // one bus. With room in the pool nothing changes: the new nodes get
        // buses of their own and the old ones go afterwards, as before.
        {
            int needed=0;
            for(auto* node:newNodesList) {
                const auto held=busses.find(node);
                for(int output=0;output<node->getNumOutputs();++output)
                    if(held==busses.end() || !held->second.count(output)) ++needed;
            }
            const int freeNow=server->allocatorBusAudio->available(MAX_NODE_CHANNELS);
            // Short even with them: nothing is released, and the reservation
            // below refuses the rebuild with the running graph untouched.
            if(needed>freeNow && needed<=freeNow+releaseLeavingBusses(false)) {
                const int reused=releaseLeavingBusses(true);
                ofLogNotice("serverManager") << "Audio buses on the server at port " << preferences.udpPort << ": " << needed
                    << " needed, " << freeNow << " free; reusing " << reused << " of nodes leaving the graph";
            }
        }
        // Reserve all additional buses before touching running synths/routing.
        std::vector<std::pair<scNode*,int>> reserved;
        bool busesAvailable=true;
        scNode* starved=nullptr; int starvedOutput=-1; // The port the pool had no room for.
        for(auto* node:newNodesList) {
            for(int output=0;output<node->getNumOutputs();++output) {
                if(busses[node].count(output)) continue;
                // ofxSCBus writes its allocated index into a vector without
                // checking for -1. Probe capacity before calling its constructor.
                // Graph allocation is serialized here on the host update thread;
                // the allocator's free list returns this exact slot next.
                const int reservation=server->allocatorBusAudio->alloc(MAX_NODE_CHANNELS);
                if(reservation<0) { busesAvailable=false; starved=node; starvedOutput=output; break; }
                server->allocatorBusAudio->free(reservation);
                auto bus=std::make_unique<ofxSCBus>(RATE_AUDIO,MAX_NODE_CHANNELS,server);
                busses[node][output]=std::move(bus); reserved.emplace_back(node,output);
            }
            if(!busesAvailable) break;
        }
        if(!busesAvailable) {
            // Written before the rollback: the pool as it stood when it ran out.
            const std::string report=reportAudioBusExhaustion(previousNodes,newNodesList,starved,starvedOutput,int(reserved.size()));
            for(const auto& item:reserved) { busses[item.first][item.second]->free(); busses[item.first].erase(item.second); }
            for(auto* node:newNodesList) node->graphDidRebuild(server,false);
            nodesList=previousNodes; nodesListChanged=true;
            ofLogError("serverManager") << "Not enough audio buses on the server at port " << preferences.udpPort
                << "; existing graph retained" << (report.empty() ? std::string() : ". Report: "+report);
            return;
        }
        nodesListChanged = false;
        mixerGraphSyncID=-1;
        if(audioMixer) for(auto* node:newNodesList) node->graphWillRebuild(server);
        outputBussesRefToNode.clear();
        server->setBLatency(true);
        // Packed into a few timed bundles: scsynth keeps ~2048 timetagged
        // bundles pending and drops the rest without a word, and a big patch
        // sends thousands here (moves, bus wiring). A lost /n_before left a
        // macro's synths ahead of their inputs: silent until a reload.
        CoalescingScope coalescing(server);   // (ended below; on any other way out too)
        releaseLeavingBusses(true); // (Nothing left to release when they were reused above.)
        for(auto node : nodesList){
            if(node == nullptr) continue;
            // Leaving the graph: it must not come back paused
            const auto suspended = suspension.find(node);
            if(suspended != suspension.end()){
                if(suspended->second.applied) node->applyGraphSuspended(server, false);
                suspension.erase(suspended);
            }
            node->free(server);
        }
        // What remains in nodesList here is exactly the nodes leaving the
        // graph, so stop listening for their destruction. This loop used to
        // run after the clear() below, over an empty list, and so never
        // erased anything: every node that had ever been in the graph kept a
        // live listener, and the map grew for the life of the session.
        for(auto &node : nodesList){
            nodeDestroyedListeners.erase(node);
        }
        nodesList.clear();
        
        for(auto &node : toCreateNodes){
            nodeDestroyedListeners[node] = node->destroyedNode.newListener([this, node](){
                nodesList.erase(std::remove(nodesList.begin(), nodesList.end(), node), nodesList.end());
                suspension.erase(node);
                // Its gates are keyed by the pointer that is going away
                const auto gates = transportGates.find(node);
                if(gates != transportGates.end()){
                    for(auto& gate : gates->second.synths) gate->free();
                    transportGates.erase(gates);
                }
                // Drop its links too: they are raw pointers to the node that
                // is being destroyed right now.
                nodeLinks.erase(std::remove_if(nodeLinks.begin(), nodeLinks.end(),
                                               [node](const nodeLink& link){
                                                   return link.source == node || link.destination == node;
                                               }), nodeLinks.end());
                nodesListChanged = true;
            });
        }
        
            
            for (auto it = newNodesList.rbegin(); it != newNodesList.rend(); ++it) {
                if(std::find(toCreateNodes.begin(), toCreateNodes.end(), (*it)) != toCreateNodes.end()){
                    (*it)->buildSynth(server);
                }
                (*it)->resetInputBusses(server, busFromSilent->index);
            }
                
        nodeLinks.clear();

        //Create outputBusses for all nodes except scOutput
        for (auto it = newNodesList.rbegin(); it != newNodesList.rend(); ++it) {
            for(int i = 0; i < (*it)->getNumOutputs() ; i++){
                int busindex = busses.at(*it).at(i)->index;
                (*it)->setOutputBus(server, i, busindex);
                outputBussesRefToNode[(*it)][i] = busindex;
            }
        }

        // Keep each paused instance and its private output allocation, while
        // exposing its first input bus on every output. Resolve the whole chain
        // before looking up buses, including feedback and disconnected sources.
        for(auto* node : newNodesList){
            if(node->isAudioEnabled()) continue;
            for(int i = 0; i < node->getNumOutputs(); ++i){
                const auto source = scNode::resolveAudioSource(nodePort(i, node));
                int busindex = busFromSilent->index;
                if(source.getNodeRef()){
                    const auto sourceNode = outputBussesRefToNode.find(source.getNodeRef());
                    if(sourceNode != outputBussesRefToNode.end() && sourceNode->second.count(source.getIndex()))
                        busindex = sourceNode->second.at(source.getIndex());
                    else {
                        const int sourceBus = source.getBusIndex(server);
                        if(sourceBus >= 0) busindex = sourceBus;
                    }
                }
                outputBussesRefToNode[node][i] = busindex;
                node->setBypassedOutputBus(server, i, busindex);
            }
        }
        
            for(auto &c : newConnections){
                for(auto &dest : c.second){
                    int busindex;
                    auto& nodeMap = outputBussesRefToNode[c.first.getNodeRef()];
                    if(nodeMap.count(c.first.getIndex()))
                        busindex = nodeMap[c.first.getIndex()];
                    else
                        busindex = c.first.getBusIndex(server); // fallback for self-managed buses (e.g. mix bus)
                    // unknown (-1): silence, never a negative or the hardware bus
                    if(busindex < 0 && busFromSilent) busindex = busFromSilent->index;
                    // the node learns which of the source's ports this is (a
                    // multi-output source feeds several inputs of one node)
                    scNode::ScopedInputPort wiring(c.first);
                    dest->setInputBus(server, c.first.getNodeRef(), busindex);
                    nodeLinks.push_back({c.first.getNodeRef(), dest, busindex});
                }
            }
        
        // The id to place the next (upstream) node before: the last one that
        // actually has a synth. A node without one (its SynthDef missing)
        // reports -1, and "/n_before x -1" only failed on the server.
        // (moveSynthBefore is still called: nodes re-send their bus wiring
        // there; ofxSCNode::moveBefore ignores a target of -1.)
        // "Mute When Stopped" gates are made again here, in order: each one
        // right before the node downstream of its own, which then goes before
        // the gate. Freed and created at the same instant, at the level they
        // had, so nothing is heard.
        clearTransportGates();
        int beforeID = -1;
        bool first = true;
        for (auto it = newNodesList.rbegin(); it != newNodesList.rend(); ++it) {
            if((*it)->getMuteWhenStopped() && (*it)->getNumOutputs() > 0){
                auto& gates = transportGates[*it];
                gates.level = (*it)->isMutedByTransport() ? 0.0f : 1.0f;
                for(int i = 0; i < (*it)->getNumOutputs(); i++){
                    auto gate = std::make_unique<ofxSCSynth>("OceanodeTransportGate", server);
                    gate->set("bus", busses.at(*it).at(i)->index);
                    gate->set("gate", gates.level);
                    if(beforeID >= 0) gate->create(2, beforeID);   // before the node downstream
                    else gate->create(1, 1);                       // nothing downstream: the tail
                    gates.synths.push_back(std::move(gate));
                }
                // the first gate made is the earliest of them in the node order
                beforeID = gates.synths.front()->nodeID;
            }
            if(std::find(toCreateNodes.begin(), toCreateNodes.end(), (*it)) != toCreateNodes.end()){
                (*it)->createSynth(server);
            }
            else if(!first || transportGates.count(*it)){
                (*it)->moveSynthBefore(server, beforeID);
            }
            first = false;
            const int id = (*it)->getLastSynthID(server);
            if(id >= 0) beforeID = id;
        }
        
        nodesList = newNodesList;
        graphAudioEnabled = std::move(newAudioEnabled);
        graphMuteWhenStopped = std::move(newMuteWhenStopped);
        connections = newConnections;
        mixerRoutingSubmitted=routingTicket;
        // Route and change running state with the same server latency. An Off
        // synth is never freed merely because its output has been redirected.
        for(auto* node : nodesList) node->applyAudioEnabled(server);
        // Suspended nodes stay paused through the rebuild (createSynth and the
        // moves above may have started some of their synths again); who is
        // heard in the new graph is worked out on the next update.
        for(auto& entry : suspension) if(entry.second.applied) entry.first->applyGraphSuspended(server, true);
        suspendDirty = true;
//            nodesList.insert(nodesList.end(), newNodesList.begin(), newNodesList.end());
//        }
//        server->sendStoredBundle();
//        server->setWaitToSend(false);
        if(audioMixer && !(server->isNRTCapturing() && server->isNRTCaptureOnly())) {
            // Keep the same latency ordering as the preceding graph commands.
            // /synced proves that the server has executed their scheduled
            // rebuild before the runtime can send gains or retire graph leases.
            mixerGraphSyncID=server->requestSync();
        } else for(auto* node:nodesList) node->graphDidRebuild(server,true);
        coalescing.end();
        server->setBLatency(false);
        // The new synths' /n_go come back first; the bank preload waits
        deferPreload();
        if(mixerGraphSyncID>=0) return;
    }
    notifyGraphComputed();
    completeMixerRouting(routingTicket);
}

void serverManager::notifyGraphComputed(){
    // Readers outside the graph (analyzers, recorders) answer graphComputed
    // by asking for their input's bus again, which counts them again
    // (nodePort::getBusIndex). One that has gone since is forgotten here.
    scNode::clearExternalTaps(server);
    graphComputed.notify();
    suspendDirty = true;
    if(sweepPending && !graphBuiltSinceSweepAsked){
        graphBuiltSinceSweepAsked = true;
        sweepNotBeforeMs = std::max<uint64_t>(sweepNotBeforeMs, ofGetElapsedTimeMillis() + 3000);
    }
}

// The nodes of the graph nobody can hear. Walks downstream first: a node is
// heard when it is an end of the graph, is read from outside it, or feeds a
// heard node that uses that input. A consumer not decided yet is upstream of
// its own source (feedback): counted as heard, so a loop never pauses itself.
std::set<scNode*> serverManager::computeUnheardNodes(){
    std::set<scNode*> unheard;
    std::map<scNode*, std::vector<std::pair<nodePort, scNode*>>> consumers;
    for(const auto& connection : connections)
        for(auto* destination : connection.second)
            consumers[connection.first.getNodeRef()].emplace_back(connection.first, destination);
    std::set<scNode*> decided;
    for(auto it = nodesList.rbegin(); it != nodesList.rend(); ++it){
        scNode* node = *it;
        // A MacroMixer ScBus bridge is judged like any node: a Macro wired
        // into a muted strip pauses what is inside it. (The bridge's own
        // crossfade synth keeps running: it has no applyGraphSuspended.)
        bool heard = node->getNumOutputs() == 0 || node->keepsGraphAlive()
                  || scNode::isExternallyTapped(server, node);
        if(!heard){
            const auto found = consumers.find(node);
            // read by nothing the graph knows about: not ours to judge
            if(found == consumers.end()) heard = true;
            else for(const auto& consumer : found->second){
                if(!decided.count(consumer.second)
                   || (!unheard.count(consumer.second) && consumer.second->needsInputAudio(server, consumer.first))){
                    heard = true;
                    break;
                }
            }
        }
        decided.insert(node);
        if(!heard) unheard.insert(node);
    }
    return unheard;
}

void serverManager::updateGraphSuspension(){
    if(!server || !initialized) return;
    // An offline render plays every stem, heard or not
    const bool capturing = server->isNRTCapturing();
    if(capturing != suspendWasCapturing){ suspendWasCapturing = capturing; suspendDirty = true; }
    if(scNode::getExternalTapEpoch() != suspendTapEpoch){
        suspendTapEpoch = scNode::getExternalTapEpoch();
        suspendDirty = true;
    }
    if(!suspendDirty && suspension.empty()) return;
    const float now = ofGetElapsedTimef();
    if(suspendDirty && !ofxOceanodeShared::isPresetLoading()){
        suspendDirty = false;
        std::set<scNode*> unheard;
        if(!capturing) unheard = computeUnheardNodes();
        for(auto* node : nodesList){
            const auto found = suspension.find(node);
            if(unheard.count(node)){
                if(found == suspension.end()) suspension[node].deadline = now + suspendDelay;
            }else if(found != suspension.end()){
                // Heard again: at once
                if(found->second.applied) node->applyGraphSuspended(server, false);
                suspension.erase(found);
            }
        }
    }
    for(auto& entry : suspension){
        if(entry.second.applied || now < entry.second.deadline) continue;
        entry.second.applied = true;
        entry.first->applyGraphSuspended(server, true);
    }
}

void serverManager::clearGraphSuspension(bool resume){
    if(resume && server != nullptr)
        for(auto& entry : suspension) if(entry.second.applied) entry.first->applyGraphSuspended(server, false);
    suspension.clear();
    suspendDirty = true;
}

// The rest of serverManager's member functions, by subject (same translation unit)
#include "serverManagerSynthdefs.inl"
#include "serverManagerNRT.inl"
