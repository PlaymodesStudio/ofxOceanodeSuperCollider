//
//  serverManager.cpp
//  ofxOceanodeSupercollider
//
//  Created by Eduard Frigola on 31/8/23.
//

#include "serverManager.h"
#include "synthdefs/scLazyDefaults.h"
#include "nodes/boxSynths/shared/scSynthdefIndex.h"
#include "synthdefs/scSCSynthPluginPaths.h"
#include "ofxOceanodeSuperCollider.h"
#include "ofxOceanodeSuperColliderController.h"
#include "ofxSuperCollider.h"
#include "scNode.h"
#include "scStart.h"
#include "nodes/routing/scOutput.h"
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
    mute = false;
    delay = 0;
    stereomix = false;
    stereomixSize = 2;
    audioDevice = 0;
    dumpOsc = false;
    numRecomputeGraphOnce = 0;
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
        if(recomputePending){
            recomputePending = false;
            recomputeGraph();
        }
        updateFoldedWaveforms();
        updateTransportGates();
        updateGraphSuspension();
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

    ImGui::Separator();

    ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);
    if(ImGui::SliderFloat("Volume", &volume, 0, 1)){
        setVolume(volume);
    }

    if(ImGui::Checkbox("Mute", &mute)){
        if(mute) setVolume(0);
        else setVolume(volume);
    }

    if(ImGui::SliderInt("Delay", &delay, 0, 5000)){
        setDelay(delay);
    }

    ImGui::Separator();
    ImGui::PopItemWidth();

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

bool serverManager::isInsideSynthdefRoot(const std::string& folder){
    const std::string root = ofFilePath::addTrailingSlash(ofToDataPath(SYNTHDEF_DIRECTORY, true));
    return ofFilePath::addTrailingSlash(folder).rfind(root, 0) == 0;
}

// One spelling per folder: nodes give theirs with a trailing slash
// (getEnclosingDirectory), the SynthDef index without, and each spelling
// was loaded once
static std::string synthdefFolderKey(const std::string& folder){
    if(folder.empty()) return folder;
    return ofFilePath::removeTrailingSlash(std::filesystem::path(folder).lexically_normal().string());
}

void serverManager::requireSynthdefFolder(const std::string& requested){
    const std::string folder = synthdefFolderKey(requested);
    if(folder.empty()) return;
    if(loadsUsedOnly() && !requiringForGraph){
        // A Box's setup() asks every server; this one loads the folder when
        // the Box enters a graph here (recomputeGraph), if it ever does
        const std::string defaults = synthdefFolderKey(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true)) + "/";
        if(folder.rfind(defaults, 0) == 0){
            const std::string name = folder.substr(defaults.size(), folder.find('/', defaults.size()) - defaults.size());
            if(scLazyDefaults::lazy().count(name)) return;
        }
    }
    // Still held back with its bank: loaded now like any other (below)
    deferredPreloadFolders.erase(folder);
    if(requiredSynthdefFolders.count(folder)){
        // Preloaded with its bank but maybe not read yet: a /sync after it,
        // which the graph waits for, answers once it is in. Asked once:
        // recomputeGraph() calls this for every node on every frame it waits.
        if(server != nullptr && initialized && preloadingFolders.erase(folder)){
            server->requestNRTSync();
            requestSynthdefSync();
        }
        return;
    }
    requiredSynthdefFolders.insert(folder);
    cancelSynthdefFrees(folder);   // on its way out: stays
    // Loaded by loadDefs() at boot, or already loaded with everything else
    // when the folder is inside the data folder and nothing is deferred to
    // preset load. A folder outside it (the addon's own compiled SynthDefs
    // during development) is never part of that scan.
    if(!preferences.loadOnPreset && isInsideSynthdefRoot(folder)) return;
    if(server == nullptr || !initialized){
        // Booting: loadDefs() may already have run; loaded on initialization
        foldersRequiredDuringInit.insert(folder);
        return;
    }
    ofxOscMessage m;
    m.setAddress("/d_loadDir");
    m.addStringArg(folder);
    server->sendMsg(m);
    // /synced arrives once every earlier asynchronous command has completed
    server->requestNRTSync();
    requestSynthdefSync();
}

void serverManager::requireLazyDefaultsFor(const std::string& nodeName){
    if(!loadsUsedOnly()) return;
    const auto& names = scLazyDefaults::foldersFor(nodeName);
    if(names.empty()) return;
    const std::string defaults = ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true);
    for(const auto& name : names) requireSynthdefFolder(defaults + "/" + name);
}

void serverManager::sendSynthdefLoad(const std::string& path){
    if(server == nullptr) return;
    const bool file = ofFilePath::getFileExt(path) == "scsyndef";
    if(file ? !ofFile::doesFileExist(path, false) : !ofDirectory::doesDirectoryExist(path, false)) return;
    ofxOscMessage m;
    m.setAddress(file ? "/d_load" : "/d_loadDir");
    m.addStringArg(path);
    server->sendMsg(m);
    stampSynthdefs(path);   // what the server has: reloadDefs() sends what differs
}

bool serverManager::isSynthdefFileRequired(const std::string& requested) const {
    if(!loadsUsedOnly()) return true;   // its folder, or everything, is loaded
    const std::string file = synthdefFolderKey(requested);
    if(requiredSynthdefFiles.count(file)) return true;
    return requiredSynthdefFolders.count(synthdefFolderKey(ofFilePath::getEnclosingDirectory(file, false))) > 0;
}

void serverManager::requireSynthdefFile(const std::string& requested){
    const std::string file = synthdefFolderKey(requested);
    if(file.empty()) return;
    if(!loadsUsedOnly()){
        requireSynthdefFolder(ofFilePath::getEnclosingDirectory(file, false));
        return;
    }
    const std::string folder = synthdefFolderKey(ofFilePath::getEnclosingDirectory(file, false));
    if(requiredSynthdefFolders.count(folder)){
        requireSynthdefFolder(folder);   // maybe still being preloaded: asks for its /sync
        return;
    }
    if(!requiredSynthdefFiles.insert(file).second) return;
    cancelSynthdefFrees(file);
    if(server == nullptr || !initialized){
        foldersRequiredDuringInit.insert(file);
        return;
    }
    sendSynthdefLoad(file);
    server->requestNRTSync();
    requestSynthdefSync();
}

// scsynth logged "SynthDef <name> not found" for a /s_new (scStart): a node
// made a synth of a SynthDef nobody had asked for (missing from
// scLazyDefaults.h, or made before its folder was read). What is missing is
// loaded and, once the server has it, the graph is built again
// (rebuildGraphAfterMissingSynthdef): the node plays without anyone looking
// at the log. Once per SynthDef and server boot.
void serverManager::synthdefNotFound(const std::string& name){
    if(name.empty()) return;
    // Rebuilt SynthDefs are off the server for a moment while they are
    // exchanged (reloadDefs): the graph is built again once they are back
    if(synthdefReloading){ rebuildAfterSynthdefLoad = true; return; }
    if(!reportedMissingSynthdefs.insert(name).second) return;
    if(!preferences.loadOnPreset || server == nullptr || !initialized) return;
    const auto found = scSynthdefIndex::find(name + ".scsyndef");
    if(found.empty()){
        ofLogWarning("serverManager") << "SynthDef " << name << " is not on the server and no installed build has that name";
        return;
    }
    const std::string folder = synthdefFolderKey(found.string());
    const std::string file = synthdefFolderKey((found / (name + ".scsyndef")).string());
    const std::string defaults = synthdefFolderKey(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true));
    const bool inDefaults = folder.rfind(defaults, 0) == 0;
    const bool asked = requiredSynthdefFolders.count(folder) || requiredSynthdefFiles.count(file);
    ofLogWarning("serverManager") << "SynthDef " << name << " was not on the server when a synth of it was made"
        << (asked ? " (it was still being read)" : " (nothing had asked for it" + std::string(inDefaults ? ": its node is missing from scLazyDefaults.h" : "") + ")")
        << ". Loading it and building the graph again.";
    if(!asked){
        // A Box's folder as a whole; one build of a generic SynthDef
        requiringForGraph = true;
        if(inDefaults || !loadsUsedOnly()) requireSynthdefFolder(folder);
        else requireSynthdefFile(file);
        requiringForGraph = false;
    }
    if(synthdefSyncID < 0){ server->requestNRTSync(); requestSynthdefSync(); }
    rebuildAfterSynthdefLoad = true;
}

void serverManager::rebuildGraphAfterMissingSynthdef(){
    if(unnamedSynthdefMissing){
        unnamedSynthdefMissing = false;
        if(loadsUsedOnly() && !everythingRequired && server != nullptr && initialized){
            everythingRequired = true;
            ofLogWarning("serverManager") << "A SynthDef was not on the server: loading every Box folder and the folders of the nodes in use, and building the graph again";
            const std::string defaults = ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true);
            requiringForGraph = true;
            for(const auto& name : scLazyDefaults::lazy()) requireSynthdefFolder(defaults + "/" + name);
            for(auto* node : nodesList) if(node != nullptr) requireSynthdefFolder(node->requiredSynthdefFolder());
            requiringForGraph = false;
            if(synthdefSyncID < 0){ server->requestNRTSync(); requestSynthdefSync(); }
            rebuildAfterSynthdefLoad = true;
        }
    }
    if(!rebuildAfterSynthdefLoad) return;
    if(server == nullptr || !initialized){ rebuildAfterSynthdefLoad = false; return; }
    // Not before the server has read it, and not in the middle of a load
    if(synthdefReloading || waitingForSynthdefs() || recomputePending || mixerGraphSyncID >= 0) return;
    if(ofxOceanodeShared::isPresetLoading() || server->isNRTCapturing()) return;
    rebuildAfterSynthdefLoad = false;
    if(++missingSynthdefRebuilds > 8){
        ofLogError("serverManager") << "SynthDefs keep missing after " << (missingSynthdefRebuilds - 1)
            << " rebuilds: the graph is left as it is. Turn off Load Only Used SynthDefs and restart the server.";
        return;
    }
    ofLogNotice("serverManager") << "Building the graph again with the SynthDefs that were missing";
    teardownGraphForPresetLoad(false);
    recomputePending = true;
}

void serverManager::cancelSynthdefFrees(const std::string& origin){
    if(synthdefsToFree.empty()) return;
    // A folder asked for again also keeps the single builds inside it
    const std::string inside = origin + "/";
    synthdefsToFree.erase(std::remove_if(synthdefsToFree.begin(), synthdefsToFree.end(),
        [&](const std::pair<std::string, std::string>& entry){
            return entry.second == origin || entry.second.rfind(inside, 0) == 0;
        }), synthdefsToFree.end());
}

void serverManager::sweepUnusedSynthdefs(){
    if(!sweepPending) return;
    if(!loadsUsedOnly() || server == nullptr || !initialized){ sweepPending = false; return; }
    // Once the preset's graph is up and nothing is being loaded or rebuilt
    if(recomputePending || synthdefSyncID >= 0 || mixerGraphSyncID >= 0 || preloadSyncID >= 0 || rebuildAfterSynthdefLoad){
        sweepNotBeforeMs = std::max<uint64_t>(sweepNotBeforeMs, ofGetElapsedTimeMillis() + 2000);
        return;
    }
    if(ofxOceanodeShared::isPresetLoading() || server->isNRTCapturing()) return;
    if(!graphBuiltSinceSweepAsked || ofGetElapsedTimeMillis() < sweepNotBeforeMs) return;
    sweepPending = false;

    // What the nodes of the graph ask for, as recomputeGraph() asks
    const std::string defaults = synthdefFolderKey(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true));
    std::set<std::string> files, folders;
    for(auto* node : nodesList){
        if(node == nullptr) continue;
        for(const auto& file : node->requiredSynthdefFiles()) files.insert(synthdefFolderKey(file));
        folders.insert(synthdefFolderKey(node->requiredSynthdefFolder()));
        for(const auto& name : scLazyDefaults::foldersFor(node->nodeName())) folders.insert(defaults + "/" + name);
    }

    int count = 0;
    for(auto it = requiredSynthdefFiles.begin(); it != requiredSynthdefFiles.end();){
        if(files.count(*it)){ ++it; continue; }
        synthdefsToFree.emplace_back(ofFilePath::getBaseName(*it), *it);
        count++;
        it = requiredSynthdefFiles.erase(it);
    }
    // Of the folders only the Box folders of Defaults: a node that needs one
    // again asks for it when it enters a graph, which waits. Other folders
    // (a Box's effects elsewhere, a preloaded bank) were asked for by their
    // nodes' setup() and nothing here could ask again.
    for(auto it = requiredSynthdefFolders.begin(); it != requiredSynthdefFolders.end();){
        const std::string folder = *it;
        const bool lazy = folder.rfind(defaults + "/", 0) == 0
            && scLazyDefaults::lazy().count(folder.substr(defaults.size() + 1));
        if(!lazy || folders.count(folder)){ ++it; continue; }
        std::error_code error;
        for(auto file = std::filesystem::recursive_directory_iterator(folder, error);
            !error && file != std::filesystem::recursive_directory_iterator(); file.increment(error)){
            if(!file->is_regular_file() || file->path().extension() != ".scsyndef") continue;
            synthdefsToFree.emplace_back(file->path().stem().string(), folder);
            count++;
        }
        it = requiredSynthdefFolders.erase(it);
    }
    if(count > 0) ofLogNotice("serverManager") << "Unloading " << count << " SynthDefs this preset does not use";
}

void serverManager::sendSynthdefFrees(){
    if(synthdefsToFree.empty()) return;
    if(server == nullptr || !initialized || server->isNRTCapturing()){ synthdefsToFree.clear(); return; }
    // Not while SynthDefs are being read or a graph built: the same queue
    // takes the SynthDefs a load replaces
    if(recomputePending || synthdefSyncID >= 0 || mixerGraphSyncID >= 0 || ofxOceanodeShared::isPresetLoading()) return;
    // 16 every 30 ms at most: far under 512 per hardware buffer whatever its size
    const uint64_t now = ofGetElapsedTimeMillis();
    if(now - lastSynthdefFreeMs < 30) return;
    lastSynthdefFreeMs = now;
    ofxOscMessage m;
    m.setAddress("/d_free");
    for(int i = 0; i < 16 && !synthdefsToFree.empty(); ++i){
        const std::string name = synthdefsToFree.front().first;
        synthdefsToFree.pop_front();
        m.addStringArg(name);
        reportedMissingSynthdefs.erase(name);   // missing again later: loaded and rebuilt again
    }
    server->sendMsg(m);
}

void serverManager::watchSynthdefSync(){
    synthdefSyncListener=server->newFeedbackMessage.newListener([this](ofxOscMessage& message){
        if(message.getAddress()=="/fail"){
            // A server this app did not launch: its console, which names the
            // SynthDef, is not read here, and /fail only says "SynthDef not
            // found". Everything the patch could need is loaded, once, and
            // the graph built again.
            // (Only noted here, as recomputePending is: acted on in update.)
            if(sc==nullptr && message.getNumArgs()>=2
               && message.getArgType(0)==OFXOSC_TYPE_STRING && message.getArgType(1)==OFXOSC_TYPE_STRING
               && message.getArgAsString(0)=="/s_new" && message.getArgAsString(1)=="SynthDef not found")
                unnamedSynthdefMissing=true;
            return;
        }
        if(message.getAddress()!="/synced" || message.getNumArgs()!=1) return;
        const int id=message.getArgAsInt(0);
        if(id==preloadSyncID){ preloadSyncID=-1; preloadingFolders.clear(); }
        if(id!=synthdefSyncID) return;
        synthdefSyncID=-1;
        recomputePending=true;   // the graph that waited for them
    });
}

void serverManager::requestSynthdefSync(){
    if(server == nullptr || !initialized) return;
    // A capture that transmits nothing gets no answer; the score loads them in order
    if(server->isNRTCapturing() && server->isNRTCaptureOnly()) return;
    // Answered once every /d_loadDir sent before it has completed: only the
    // latest one matters
    synthdefSyncID=server->requestSync();
    synthdefSyncRequestMs=ofGetElapsedTimeMillis();
}

bool serverManager::waitingForSynthdefs(){
    if(synthdefSyncID < 0) return false;
    if(server->isNRTCapturing() && server->isNRTCaptureOnly()){ synthdefSyncID=-1; return false; }
    // A server that stopped answering must not keep the graph silent for good
    if(ofGetElapsedTimeMillis() - synthdefSyncRequestMs > 30000){
        ofLogWarning("serverManager") << "SynthDef folders not loaded after 30 s; building the graph anyway";
        synthdefSyncID=-1;
        return false;
    }
    return true;
}

void serverManager::loadSynthdefFile(const std::string& path){
    // A build made while running (compiled on demand): a restart loads it again
    if(loadsUsedOnly() && !requiredSynthdefFolders.count(synthdefFolderKey(ofFilePath::getEnclosingDirectory(path, false))))
        requiredSynthdefFiles.insert(synthdefFolderKey(path));
    if(server == nullptr || !initialized) return;
    ofxOscMessage m;
    m.setAddress("/d_load");
    m.addStringArg(path);
    server->sendMsg(m);
    server->requestNRTSync();
}

void serverManager::loadSynthdefFolder(const std::string& folder){
    if(server == nullptr || !initialized) return;
    ofxOscMessage m;
    m.setAddress("/d_loadDir");
    m.addStringArg(folder);
    server->sendMsg(m);
    server->requestNRTSync();
}

bool serverManager::hasSoundNodes() const {
    for(auto* node : nodesList){
        if(node == nullptr || node->isMacroMixerBridge()) continue;
        if(std::find(outputs.begin(), outputs.end(), node) != outputs.end()) continue;
        return true;
    }
    return false;
}

bool serverManager::areRequiredSynthdefsLoading() const {
    return server != nullptr && server->isNRTSyncPending();
}

std::set<std::string> serverManager::synthdefPathsToLoad(bool loadAll) const {
    const std::string root = ofToDataPath(SYNTHDEF_DIRECTORY, true);
    std::set<std::string> folders;

    if(loadAll || !preferences.loadOnPreset){
        // Every folder holding compiled definitions, including definitions
        // without a .txarcmeta descriptor.
        std::function<void(const std::string&)> collect = [&](const std::string& path){
            ofDirectory dir(path);
            if(!dir.exists()) return;
            for(const auto& file : dir.getFiles()){
                if(file.isDirectory()) collect(file.getAbsolutePath());
                else if(file.getExtension() == "scsyndef") folders.insert(path);
            }
        };
        collect(root);
        for(const auto& folder : requiredSynthdefFolders)
            if(!isInsideSynthdefRoot(folder)) folders.insert(folder);
    }else{
        if(preferences.loadUsedOnly){
            // Defaults without the folders only some nodes need (those come
            // with requiredSynthdefFolders once such a node is in a graph),
            // and the single builds the SynthDef nodes asked for
            ofDirectory defaults(root + "/Defaults");
            if(defaults.exists()){
                for(const auto& entry : defaults.getFiles()){
                    if(entry.isDirectory()){
                        if(!scLazyDefaults::lazy().count(entry.getFileName())) folders.insert(entry.getAbsolutePath());
                    }else if(entry.getExtension() == "scsyndef") folders.insert(entry.getAbsolutePath());
                }
            }
            folders.insert(requiredSynthdefFiles.begin(), requiredSynthdefFiles.end());
        }else{
            // /d_loadDir recurses: Defaults brings its subfolders (Defaults/dyngen
            // included) along.
            folders.insert(root + "/Defaults");
        }
        folders.insert(requiredSynthdefFolders.begin(), requiredSynthdefFolders.end());
        // Data folders from before dyngen moved into Defaults
        const std::string dyngenDir = root + "/dyngen";
        if(ofDirectory::doesDirectoryExist(dyngenDir)) folders.insert(dyngenDir);
    }

    return folders;
}

// Everything the server should have, sent as it is: for a server that has
// nothing yet (boot, the start of an NRT score). One that is running takes
// reloadDefs().
void serverManager::loadDefs(bool loadAll){
    // Everything required so far is loaded below
    foldersRequiredDuringInit.clear();
    synthdefStamps.clear();
    synthdefFilesToLoad.clear();
    synthdefReloadFrees.clear();
    for(const auto& path : synthdefPathsToLoad(loadAll)) sendSynthdefLoad(path);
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

void serverManager::stampSynthdefs(const std::string& path){
    eachSynthdefFile(path, [this](const std::filesystem::path& file){ synthdefStamps[file.string()] = synthdefStampOf(file); });
}

// A running server: only the builds that are new or were rebuilt since the
// server read them (sendSynthdefReloads). A SynthDef the server already has
// is freed first and loaded afterwards: scsynth does not give back the
// memory of a SynthDef that a load replaces, however slowly they come
// (measured 2026-12-14 on PulsarBox's 512 builds: replaced one every 20 ms,
// 281 -> 379 -> 474 MB; freed 16 every 30 ms and then loaded, 474 -> 478 ->
// 480 MB). Between the two a synth of one of them cannot be made; the ones
// playing go on.
void serverManager::reloadDefs(std::function<void()> done){
    if(server == nullptr || !initialized){ if(done) done(); return; }
    int fresh = 0, rebuilt = 0;
    for(const auto& path : synthdefPathsToLoad(false)){
        eachSynthdefFile(path, [&](const std::filesystem::path& file){
            const auto known = synthdefStamps.find(file.string());
            if(known != synthdefStamps.end() && known->second == synthdefStampOf(file)) return;
            if(std::find(synthdefFilesToLoad.begin(), synthdefFilesToLoad.end(), file.string()) != synthdefFilesToLoad.end()) return;
            synthdefFilesToLoad.push_back(file.string());
            if(known != synthdefStamps.end()){
                // (a file is one SynthDef of its own name, but for the two
                // mixer files of 128: those are replaced as before)
                synthdefReloadFrees.push_back(file.stem().string());
                rebuilt++;
            }else fresh++;
        });
    }
    if(fresh + rebuilt > 0) ofLogNotice("serverManager") << "Loading " << fresh << " new and " << rebuilt << " rebuilt SynthDefs";
    if(done) synthdefReloadCallbacks.push_back(std::move(done));
    synthdefReloading = true;
}

void serverManager::sendSynthdefReloads(){
    if(!synthdefReloading) return;
    const uint64_t now = ofGetElapsedTimeMillis();
    if(server == nullptr || !initialized){
        synthdefFilesToLoad.clear();
        synthdefReloadFrees.clear();
    }else if(!synthdefReloadFrees.empty()){
        // 16 every 30 ms, as sendSynthdefFrees
        if(now - lastSynthdefReloadMs < 30) return;
        lastSynthdefReloadMs = now;
        ofxOscMessage m;
        m.setAddress("/d_free");
        for(int i = 0; i < 16 && !synthdefReloadFrees.empty(); ++i){
            m.addStringArg(synthdefReloadFrees.front());
            synthdefReloadFrees.pop_front();
        }
        server->sendMsg(m);
        return;
    }else if(!synthdefFilesToLoad.empty()){
        if(now - lastSynthdefReloadMs < 30) return;
        lastSynthdefReloadMs = now;
        for(int i = 0; i < 32 && !synthdefFilesToLoad.empty(); ++i){
            sendSynthdefLoad(synthdefFilesToLoad.front());
            synthdefFilesToLoad.pop_front();
        }
        synthdefReloadSyncAsked = false;
        return;
    }else if(!synthdefReloadSyncAsked){
        server->requestNRTSync();   // answered once the last of them has been read
        synthdefReloadSyncAsked = true;
        return;
    }else if(server->isNRTSyncPending()){
        return;
    }
    synthdefReloading = false;
    synthdefReloadSyncAsked = false;
    std::vector<std::function<void()>> callbacks;
    callbacks.swap(synthdefReloadCallbacks);
    for(auto& callback : callbacks) callback();
}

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

bool serverManager::writeNRTScore(const std::string& path, double endTime) const{
    return server != nullptr && server->writeNRTScore(path, endTime, {}, nrtBlockSeconds());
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
    const int outputNode = server->findNRTNodeID(scOutput::getSynthDefName());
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
    return server->writeNRTScore(path, endTime, {redirect}, nrtBlockSeconds());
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
    const int outputNode = server->findNRTNodeID(scOutput::getSynthDefName());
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

    posix_spawn_file_actions_t actions;
    if(posix_spawn_file_actions_init(&actions) != 0){
        ofLogError("serverManager") << "NRT render: cannot prepare the child process";
        return -1;
    }
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, logPath.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);

    pid_t pid = -1;
    const int spawned = posix_spawn(&pid, scPath.c_str(), &actions, nullptr, argv.data(), environ);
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
                return; // Existing routing/audio stays untouched while /sync is pending.
            }
        }else if(waitingForSynthdefs()) {
            for(auto* node:newNodesList) node->graphWillRebuild(server);
            recomputePending=true;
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
                graphComputed.notify();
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
        bool heard = node->getNumOutputs() == 0 || node->keepsGraphAlive() || node->isMacroMixerBridge()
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

void serverManager::loadSynthdefsFromPreset(const std::string& path, bool forceLoad){
    // The SC synths of a preset and of every Macro in it (local or global).
    // A folder is read once: a Macro used twice, or Macros pointing at each
    // other, are not scanned again.
    std::set<std::string> visited;
    std::function<void(const std::string&, std::set<std::string>&)> checkSynthsInPreset;
    checkSynthsInPreset = [&](const std::string& path, std::set<std::string>& synthsList){
        if(!visited.insert(ofFilePath::removeTrailingSlash(ofToDataPath(path, true))).second) return;
        ofJson json = ofLoadJson(path + "/modules.json");
        if(json.empty() || !json.is_object()) return;

        for (ofJson::iterator node = json.begin(); node != json.end(); ++node) {
            if(node.key().rfind("SC ", 0) == 0){
                std::string synthdefName = node.key();
                bool version2 = ofStringTimesInString(node.key(), "*") == 1;
                ofStringReplace(synthdefName, "SC ", "");
                ofStringReplace(synthdefName, "*", "");
                if(version2) synthsList.insert(synthdefName);
            }
            else if(node.key() == "Macro"){
                for (ofJson::iterator nodeID = node.value().begin(); nodeID != node.value().end(); ++nodeID) {
                    int id = ofToInt(nodeID.key());
                    ofJson macroJson = ofLoadJson(path + "/Macro_" + ofToString(id) + ".json");
                    if(macroJson.empty() || !macroJson.is_object()) continue;

                    if(macroJson.value("LocalPreset", true)){
                        checkSynthsInPreset(path + "/Macro_" + ofToString(id), synthsList);
                    }else{
                        // The Macro folder, from its "Macros/" segment on
                        std::string macroPath = macroJson.value("MacroPath", std::string());
                        std::vector<std::string> macroPathSplit = ofSplitString(macroPath, "/");
                        std::string recreatedMacroPath = "";
                        for(auto it = macroPathSplit.rbegin(); it !=macroPathSplit.rend(); it++){
                            recreatedMacroPath = *it + "/" + recreatedMacroPath;
                            if(*it == "Macros"){
                                checkSynthsInPreset(recreatedMacroPath, synthsList);
                                continue;
                            }
                        }
                    }
                }
            }
        }
    };
    auto folderOf = [this](const std::string& synthdef){
        auto folder = synthdefFolders.find(synthdef);
        return folder == synthdefFolders.end() ? std::string() : folder->second;
    };

    std::set<std::string> synthsList;
    checkSynthsInPreset(path, synthsList);

    for(auto &synthdef : synthsList){
        const std::string folder = folderOf(synthdef);
        if(folder.empty()){
            ofLogWarning("serverManager") << "Could not find SynthDef folder for " << synthdef;
            continue;
        }
        // Load Only Used SynthDefs: each node asks for its own build when the
        // graph is built (recomputeGraph), not the folder of all its builds
        if(!forceLoad && preferences.loadUsedOnly) continue;
        if(!forceLoad){
            // Once per folder, sent again by loadDefs() after a server restart,
            // and followed by the /sync the graph waits for (this replaced
            // a blocking sleep of 100 ms per synth, ~7 s for a large preset)
            requireSynthdefFolder(folder);
            continue;
        }
        ofxOscMessage m;
        m.setAddress("/d_loadDir");
        m.addStringArg(folder);
        server->sendMsg(m);
    }
    if(forceLoad || !preferences.preloadBank) return;

    // Bank preload: the SynthDefs of the other presets in this preset's bank
    // (its folder). A show changes presets by OSC (/presetLoadi/<bank> <n>),
    // and the first change to each one would otherwise wait for its folders.
    // Held back until this preset's graph has been running a while
    // (sendDeferredPreload), with no /sync the graph waits for. Each bank
    // once per session.
    if(server == nullptr || server->isNRTCapturing()) return;
    const std::string bank = ofFilePath::getEnclosingDirectory(ofFilePath::removeTrailingSlash(ofToDataPath(path, true)), false);
    if(bank.empty() || !preloadedBanks.insert(bank).second) return;
    std::set<std::string> bankSynths;
    std::error_code error;
    for(auto it = std::filesystem::directory_iterator(bank, error); !error && it != std::filesystem::directory_iterator(); it.increment(error)){
        if(it->is_directory() && std::filesystem::exists(it->path() / "modules.json")) checkSynthsInPreset(it->path().string(), bankSynths);
    }
    for(auto &synthdef : bankSynths){
        const std::string folder = synthdefFolderKey(folderOf(synthdef));
        if(folder.empty() || requiredSynthdefFolders.count(folder)) continue;
        deferredPreloadFolders.insert(folder);
    }
    deferPreload();   // not before this preset's graph is up
}

void serverManager::deferPreload(){ preloadNotBeforeMs=ofGetElapsedTimeMillis()+3000; }

void serverManager::sendDeferredPreload(){
    if(deferredPreloadFolders.empty()) return;
    if(server == nullptr || !initialized || server->isNRTCapturing()) return;
    // The previous chunk is still being read, or a graph is being built
    if(preloadSyncID >= 0 || recomputePending || synthdefSyncID >= 0 || mixerGraphSyncID >= 0) return;
    if(ofxOceanodeShared::isPresetLoading()) return;
    if(ofGetElapsedTimeMillis() < preloadNotBeforeMs) return;
    // A few folders at a time: a preset change meanwhile waits behind one
    // chunk, not the whole bank
    constexpr int chunk = 8;
    int sent = 0;
    for(auto it = deferredPreloadFolders.begin(); it != deferredPreloadFolders.end() && sent < chunk; it = deferredPreloadFolders.erase(it)){
        const std::string folder = *it;
        if(requiredSynthdefFolders.count(folder) || !ofDirectory::doesDirectoryExist(folder)) continue;
        // Required, so a server restart (loadDefs) loads it again
        requiredSynthdefFolders.insert(folder);
        ofxOscMessage m;
        m.setAddress("/d_loadDir");
        m.addStringArg(folder);
        server->sendMsg(m);
        preloadingFolders.insert(folder);
        sent++;
    }
    if(sent > 0 && !server->isNRTCaptureOnly()) preloadSyncID = server->requestSync();
}


//int serverManager::getOutputBusForNode(scNode* node){
//    if(outputBussesRefToNode.count(node) == 1){
//        return outputBussesRefToNode[node];
//    }
//    else{
//        return -1;
//    }
//}
