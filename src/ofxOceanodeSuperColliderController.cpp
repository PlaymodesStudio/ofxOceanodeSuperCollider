//
//  ofxOceanodeSuperColliderController.cpp
//
//  Created by Eduard Frigola Bagué on 23/12/2022.
//

#include "ofxOceanodeSuperColliderController.h"
#include "scStart.h"
#include "ofxSCServer.h"
#include "imgui.h"
#include "serverManager.h"
#include "scNode.h"
#include "nodes/routing/scOutput.h"
#include "synthdefs/scSynthdefCompiler.h"
#include "ofxOceanodeSuperColliderConfig.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include "ofxOceanodeTime.h"
#include "ofxOceanodeScheduling.h"
#include "ofxOceanodeColors.h"
#include "ofxOceanodeShared.h"
#include "ofxOceanodeNodeMacro.h"
#include "nodes/routing/scMixerPro.h"
#include "ofxOceanodeAppConfig.h"
#if __has_include("ofxOceanodeTimelineRender.h")
#include "ofxOceanodeTimelineRender.h"
#define SC_HAS_TIMELINE_RENDER 1
#else
#define SC_HAS_TIMELINE_RENDER 0
#endif
#if __has_include("ofxOceanodeSampleBrowser.h")
#include "ofxOceanodeSampleBrowser.h"
#include "samples/scSampleBrowser.h"
#define SC_HAS_SAMPLE_BROWSER 1
#else
#define SC_HAS_SAMPLE_BROWSER 0
#endif
#include <array>
#include <cstring>

ofxOceanodeSuperColliderController::ofxOceanodeSuperColliderController() : ofxOceanodeBaseController("SuperCollider"){
    volume = 1;
    delay = 0;
    stereomix = true;
    stereomixSize = 4;
    audioDevice = 0;
    audioInputDevice = 0;
    sampleRate = 0;
    selectedSampleRate = scPreferences().hardwareSampleRate;
    selectedAudioDeviceName = "nil";
    selectedAudioInputDeviceName = "nil";
	mute = false;
	
	reloadAudioDevices();

#if SC_HAS_TIMELINE_RENDER
    // "Render Audio..." in the timeline's actions menu
    ofxOceanodeTimelineRender::menuProvider() = [this](const ofxOceanodeTimelineRenderRange& range){
        const bool running = isTimelineRendering();
        if(ImGui::MenuItem(running ? "Render Audio (running)..." : "Render Audio...")){
            if(running){
                timelineRenderWindowOpen = true;
            }else{
                TimelineRenderSettings settings = timelineRender;   // tail, channels... as last time
                const bool renamed = settings.timelineName != range.timelineName || settings.freeRun == range.hasTimeline;
                settings.timelineName = range.timelineName;
                if(range.hasRange){
                    settings.inBeat = range.inBeat;
                    settings.outBeat = range.outBeat;
                }
                settings.beatsPerBar = std::max(0.25, range.beatsPerBar);
                settings.bpm = std::max(1.0f, range.bpm);
                settings.onGlobalClock = range.onGlobalClock;
                if(!range.hasTimeline){
                    // No timeline: from the top, for the length last asked for (a minute the first time).
                    const double seconds = settings.freeRun ? (settings.outBeat - settings.inBeat) * 60.0 / settings.bpm : 60.0;
                    settings.inBeat = 0.0;
                    settings.outBeat = std::max(1.0, seconds) * settings.bpm / 60.0;
                    settings.cycles = 1;
                    settings.loopable = false;
                }
                settings.freeRun = !range.hasTimeline;
                if(settings.path.empty() || renamed){
                    std::string name = !range.hasTimeline ? std::string("FreeRun") : range.timelineName.empty() ? std::string("Timeline") : range.timelineName;
                    for(char& c : name) if(!std::isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
                    const std::string folder = settings.path.empty()
                        ? ofToDataPath("Supercollider/Renders", true)
                        : ofFilePath::getEnclosingDirectory(settings.path, false);
                    settings.path = ofFilePath::join(folder, name + ".wav");
                }
                openTimelineRender(settings);
            }
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Render the SuperCollider master, and stems if wanted, to WAV,\n"
                              "offline, between this timeline's In and Out (its loop range).\n"
                              "Without a timeline: the patch as it runs free, for a length you set.");
        // The DAW's bounce: the master and a stem per track of the Song's
        // mixer (named after the tracks), set up in the same window.
        if(!running && ImGui::MenuItem("Bounce song and stems...")){
            TimelineRenderSettings settings = timelineRender;
            settings.timelineName = range.timelineName;
            if(range.hasRange){
                settings.inBeat = range.inBeat;
                settings.outBeat = range.outBeat;
            }
            settings.beatsPerBar = std::max(0.25, range.beatsPerBar);
            settings.bpm = std::max(1.0f, range.bpm);
            settings.onGlobalClock = range.onGlobalClock;
            std::string name = range.timelineName.empty() ? std::string("Song") : range.timelineName;
            for(char& c : name) if(!std::isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
            const std::string folder = settings.path.empty() ? ofToDataPath("Supercollider/Renders", true)
                                                             : ofFilePath::getEnclosingDirectory(settings.path, false);
            settings.path = ofFilePath::join(folder, name + ".wav");
            settings.withMaster = true;
            // Every Song's Mixer Pro: its "(all)" source, on the servers that play it.
            std::vector<std::string> songMixers;
            std::function<void(ofxOceanodeContainer&, bool)> visit = [&](ofxOceanodeContainer& canvas, bool inSong) {
                for(auto* node : canvas.getAllModules()) {
                    auto& model = node->getNodeModel();
                    if(inSong && dynamic_cast<scMixerPro*>(&model) != nullptr) {
                        std::string mixer = model.getParameterGroup().getName();
                        ofStringReplace(mixer, "*", "");
                        songMixers.push_back(ofTrim(mixer));
                    }
                    if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&model); macro != nullptr && macro->getContainer() != nullptr) {
                        const bool song = macro->getInspectorParameterGroup().contains("Local Name") &&
                                          macro->getInspectorParameter<std::string>("Local Name").get() == "Song";
                        visit(*macro->getContainer(), inSong || song);
                    }
                }
            };
            if(auto* root = ofxOceanodeShared::getRootContainer()) visit(*root, false);
            settings.stemSources.assign(outputServers.size(), "None");
            for(size_t i = 0; i < outputServers.size(); i++){
                for(const auto& label : getNRTSourceNames((int)i))
                    for(const auto& mixer : songMixers)
                        if(label.rfind(mixer, 0) == 0 && label.size() >= 6 && label.compare(label.size() - 6, 6, " (all)") == 0)
                            settings.stemSources[i] = label;
            }
            if(songMixers.empty()) ofLogNotice("Render") << "Bounce: no Song mixer (make a track with + Track > Instrument): the master only.";
            openTimelineRender(settings);
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("The master and one stem per track of the Song's Mixer Pro, named after the tracks,\n"
                              "offline, over this timeline's loop range, or the whole song when it has none");
    };
#endif
#if SC_HAS_SAMPLE_BROWSER
    // The timeline's "+ Track > Wave track...": the nodes' sample browser
    // (WAV only: what a Wave clip reads), auditioned on the first server.
    ofxOceanodeSampleBrowser::provider().draw = [this](const ofxOceanodeSampleBrowser::Host& host){
        if(!timelineSampleBrowser){
            timelineSampleBrowser = std::make_shared<scSampleBrowser>("timelineSamples", std::vector<std::string>{".wav"},
                                                                     ofxOceanodeSampleBrowser::payloadType());
            timelineSampleBrowser->refresh(ofToDataPath("Supercollider/Samples", true));
        }
        ofxSCServer* server = nullptr;
        for(auto* sm : outputServers) if(sm && sm->getServer()){ server = sm->getServer(); break; }
        timelineSampleBrowser->setPreviewServer(server);
        timelineSampleBrowser->onActivate = host.choose;
        ImGui::BeginChild("##timelineSampleBrowser", ImVec2(0, 0), false);
        timelineSampleBrowser->draw(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y);
        ImGui::EndChild();
    };
    ofxOceanodeSampleBrowser::provider().hidden = [this](){
        if(timelineSampleBrowser) timelineSampleBrowser->stopPreview();
    };
#endif
}

ofxOceanodeSuperColliderController::~ofxOceanodeSuperColliderController(){
#if SC_HAS_SAMPLE_BROWSER
    ofxOceanodeSampleBrowser::provider() = {};
    timelineSampleBrowser.reset();
#endif
#if SC_HAS_TIMELINE_RENDER
    ofxOceanodeTimelineRender::menuProvider() = nullptr;
    if(timelineRenderState != TimelineRenderState::Idle && ofxOceanodeTimelineRender::host().suspendLoops)
        ofxOceanodeTimelineRender::host().suspendLoops(false);
#endif
    if(nrtCaptureActive) completeNRTCapture(true);
    if(nrtRenderThread.joinable()) nrtRenderThread.join();
}

void ofxOceanodeSuperColliderController::applyMasterVolume(){
    for(auto* server : outputServers) server->setVolume(mute ? 0.0f : volume);
}

void ofxOceanodeSuperColliderController::drawGlobalAudioControls(){
    ImGui::PushID(this);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2, 0));
    const float iconSize = ImGui::GetFrameHeight();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool wasMuted = mute;
    if(wasMuted){
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.12f, 0.12f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.18f, 0.18f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.65f, 0.08f, 0.08f, 1.0f));
    }
    if(ImGui::Button("##globalSCMute", ImVec2(iconSize + 2.0f, iconSize))){
        mute = !mute;
        applyMasterVolume();
    }
    if(wasMuted) ImGui::PopStyleColor(3);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", mute ? "Unmute SuperCollider (restore selected volume)"
                                     : "Mute SuperCollider (all servers)");
    // Draw the speaker directly so the button works with every theme font.
    auto* draw = ImGui::GetWindowDrawList();
    const ImU32 color = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    auto point = [&](float x, float y){ return ImVec2(pos.x + 1.0f + iconSize * x, pos.y + iconSize * y); };
    draw->AddRectFilled(point(0.16f, 0.38f), point(0.34f, 0.62f), color);
    const ImVec2 horn[] = {point(0.30f, 0.38f), point(0.53f, 0.21f),
                           point(0.53f, 0.79f), point(0.30f, 0.62f)};
    draw->AddConvexPolyFilled(horn, 4, color);
    if(mute){
        draw->AddLine(point(0.66f, 0.36f), point(0.88f, 0.64f), color, 1.4f);
        draw->AddLine(point(0.66f, 0.64f), point(0.88f, 0.36f), color, 1.4f);
    }else{
        for(float radius : {0.20f, 0.33f}){
            draw->PathArcTo(point(0.53f, 0.50f), iconSize * radius, -1.0f, 1.0f, 10);
            draw->PathStroke(color, 0, 1.2f);
        }
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    float percent = volume * 100.0f;
    const ImVec4 sliderBackground = ImGui::GetStyleColorVec4(ImGuiCol_Button);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, sliderBackground);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, sliderBackground);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, sliderBackground);
    if(ImGui::SliderFloat("##globalSCVolume", &percent, 0.0f, 100.0f, "%.0f%%",
                          ImGuiSliderFlags_AlwaysClamp)){
        volume = percent / 100.0f;
        applyMasterVolume();
    }
    ImGui::PopStyleColor(3);
    if(ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", mute ? "SuperCollider master volume (Master Mute is on)"
                                     : "SuperCollider master volume (all servers)");
    ImGui::PopStyleVar();
    ImGui::PopID();
}

void ofxOceanodeSuperColliderController::update(){
    joinFinishedNRTThread();
    updateNRTArming();
    updateNRTBake();
    pollAutoRender();
    updateTimelineRender();
    if(!nrtCaptureActive) return;

    // update() runs after the nodes. On the first frame after recording
    // started, they have now evaluated the patch from the transport's start.
    if(nrtStateResendPending && ofGetFrameNum() > nrtStateResendAfterFrame) writeNRTStateAtZero();

    const double currentTime = ofxOceanodeTime::getInstance()->getGlobalTimeState().time;
    if(!nrtManualStop && currentTime >= std::max(0.01f, nrtDuration)){
        completeNRTCapture(false);
    }
}

std::vector<ofxOceanodeSuperColliderController::NRTSource>
ofxOceanodeSuperColliderController::buildNRTSources(serverManager* manager) const{
    using Kind = NRTSource::Kind;
    std::vector<NRTSource> sources;
    // No stems from this server. Whatever it plays is still in the master.
    sources.push_back({Kind::None, "None", "", -1});
    if(manager == nullptr) return sources;

    const auto stems = manager->getNRTStems();
    if(stems.empty()) return sources;

    sources.push_back({Kind::AllStems, "All stems", "", -1});

    // One group per mixer next, in the order the mixers appear in the graph,
    // so the common case -- record this mixer's tracks -- stays near the top.
    std::vector<std::string> mixers;
    for(const auto& stem : stems){
        if(std::find(mixers.begin(), mixers.end(), stem.mixerName) != mixers.end()) continue;
        mixers.push_back(stem.mixerName);
    }
    for(const auto& mixer : mixers){
        sources.push_back({Kind::Mixer, mixer + " (all)", mixer, -1});
    }

    // Then every stem on its own, labelled by the mixer it belongs to.
    for(std::size_t i = 0; i < stems.size(); i++){
        sources.push_back({Kind::Stem, stems[i].mixerName + " / " + stems[i].name,
                           stems[i].mixerName, (int)i});
    }
    return sources;
}

std::vector<ofxOceanodeSuperColliderController::NRTSource>
ofxOceanodeSuperColliderController::getNRTSources(int serverIndex) const{
    if(serverIndex < 0 || serverIndex >= (int)outputServers.size()) return buildNRTSources(nullptr);
    return buildNRTSources(outputServers[serverIndex]);
}

namespace {
// Where the samples of a 32-bit float RIFF/WAVE file are, and their shape.
struct floatWavLayout {
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::streamoff dataStart = 0;
    std::uint64_t frames = 0;
};

std::uint32_t readLE32(const unsigned char* raw){
    return (std::uint32_t)raw[0] | ((std::uint32_t)raw[1] << 8)
         | ((std::uint32_t)raw[2] << 16) | ((std::uint32_t)raw[3] << 24);
}

// Walks the chunks to fmt and data; scsynth writes fmt first, but nothing
// here assumes it. False for anything but 32-bit IEEE float, plain or in a
// WAVE_FORMAT_EXTENSIBLE wrapper.
bool readFloatWavLayout(std::istream& file, floatWavLayout& layout){
    file.seekg(0, std::ios::end);
    const std::streamoff fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    unsigned char head[12];
    if(!file.read(reinterpret_cast<char*>(head), 12)) return false;
    if(std::memcmp(head, "RIFF", 4) != 0 || std::memcmp(head + 8, "WAVE", 4) != 0) return false;

    std::uint16_t format = 0, bits = 0;
    bool haveFormat = false;
    std::uint64_t dataBytes = 0;
    for(;;){
        unsigned char chunk[8];
        if(!file.read(reinterpret_cast<char*>(chunk), 8)) return false;
        const std::uint32_t size = readLE32(chunk + 4);
        const std::streamoff body = file.tellg();
        if(std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16){
            unsigned char fmt[40] = {};
            const std::streamsize want = (std::streamsize)std::min<std::uint32_t>(size, 40);
            if(!file.read(reinterpret_cast<char*>(fmt), want)) return false;
            format = (std::uint16_t)(fmt[0] | (fmt[1] << 8));
            layout.channels = (std::uint16_t)(fmt[2] | (fmt[3] << 8));
            layout.sampleRate = readLE32(fmt + 4);
            bits = (std::uint16_t)(fmt[14] | (fmt[15] << 8));
            // WAVE_FORMAT_EXTENSIBLE: the real format is the first two bytes
            // of the sub-format GUID.
            if(format == 0xFFFE && want >= 26) format = (std::uint16_t)(fmt[24] | (fmt[25] << 8));
            haveFormat = true;
        }else if(std::memcmp(chunk, "data", 4) == 0){
            layout.dataStart = body;
            // A writer that never came back to fill in the size leaves it
            // wrong; the file's own length is the one that cannot lie.
            dataBytes = std::min<std::uint64_t>(size, (std::uint64_t)std::max<std::streamoff>(0, fileSize - body));
            break;
        }
        file.clear();
        file.seekg(body + (std::streamoff)size + (std::streamoff)(size & 1), std::ios::beg);
    }
    if(!haveFormat || format != 3 || bits != 32 || layout.channels == 0) return false;
    layout.frames = dataBytes / ((std::uint64_t)layout.channels * 4ull);
    return true;
}

void writeLE16(std::ostream& out, std::uint16_t value){
    const unsigned char raw[2] = {(unsigned char)(value & 0xFF), (unsigned char)(value >> 8)};
    out.write(reinterpret_cast<const char*>(raw), 2);
}

void writeLE32(std::ostream& out, std::uint32_t value){
    const unsigned char raw[4] = {(unsigned char)(value & 0xFF), (unsigned char)((value >> 8) & 0xFF),
                                  (unsigned char)((value >> 16) & 0xFF), (unsigned char)(value >> 24)};
    out.write(reinterpret_cast<const char*>(raw), 4);
}
} // namespace


void ofxOceanodeSuperColliderController::createServers(){
    ofDirectory dir;
    dir.open(ofToDataPath("Supercollider/Config/Server"));
    if(dir.exists()){
        dir.sort();
        for(auto f : dir.getFiles()){
            outputServers.push_back(new serverManager());
            loadConfig(f.getAbsolutePath(), outputServers.back()->preferences);
            if(outputServers.size() == 1){
                selectedAudioDeviceName = outputServers.back()->preferences.deviceName;
                selectedAudioInputDeviceName = outputServers.back()->preferences.inputDeviceName;
                selectedSampleRate = outputServers.back()->preferences.hardwareSampleRate;
                syncAudioDeviceSelection();
                syncAudioInputDeviceSelection();
                syncSampleRateSelection();
            }
        }
    }else{
        dir.createDirectory("Supercollider/Config/Server");
		ofSystemAlertDialog("Supercollider server dir not found!\nCheck ./data/SuperCollider/Config ");
    }
    //If no config found, create just one server with default settings
    if(outputServers.size() == 0){
        outputServers.push_back(new serverManager());
    }
    applyAudioDeviceToServers(false);
}

void ofxOceanodeSuperColliderController::setup(){
	
	// load preferences from JSON
	ofJson json = ofLoadJson("Supercollider/Config/Controller/ControllerPreferences.json");
	if(!json.empty())
	{
		delay = json.value("delay", delay);
		volume = json.value("volume", volume);
		stereomixSize = json.value("stereomixsize", stereomixSize);
		stereomix = json.value("stereomix", stereomix);
        selectedAudioDeviceName = json.value<std::string>("deviceName", selectedAudioDeviceName);
        selectedAudioInputDeviceName = json.value<std::string>("inputDeviceName", selectedAudioInputDeviceName);
        selectedSampleRate = json.value<int>("sampleRate", selectedSampleRate);
        synthdefSync.setCheckForUpdatesOnStartup(json.value<bool>("checkForSynthdefUpdatesOnStartup", true));
        showCpuLoad = json.value<bool>("showCpuLoad", true);
        syncAudioDeviceSelection();
        syncAudioInputDeviceSelection();
        syncSampleRateSelection();
	}
    synthdefSync.setStartupCheckChangedCallback([this](bool enabled){
        const std::string path = "Supercollider/Config/Controller/ControllerPreferences.json";
        ofJson saved = ofLoadJson(path);
        if(saved.empty()){
            // Also populate the required controller fields on a first launch.
            ofFilePath::createEnclosingDirectory(path);
            saveControllerConfig(path);
        }else{
            saved["checkForSynthdefUpdatesOnStartup"] = enabled;
            ofSavePrettyJson(path, saved);
        }
    });
	// apply preferences to output servers
    applyAudioDeviceToServers(false);
    for(auto s : outputServers)
	{
		s->setup();
		s->setDelay(delay);
		s->setVolume(volume);
		s->setStereoMix(stereomix);
		s->setStereoMixSize(stereomixSize);
	}
    scSynthdefCompiler::get().setServers(outputServers);
    synthdefSync.setServers(outputServers);
    synthdefSync.checkForUpdates();
}

// The global menu includes shared audio controls and one CPU bar per server.
float ofxOceanodeSuperColliderController::menuBarStatusWidth(){
    return ImGui::GetFrameHeight() + 2.0f + ImGui::GetStyle().ItemSpacing.x + 80.0f;
}

void ofxOceanodeSuperColliderController::drawMenuBarStatus(){
    drawGlobalAudioControls();
}

float ofxOceanodeSuperColliderController::menuBarStatusSuffixWidth(){
    if(!showCpuLoad || outputServers.empty()) return 0.0f;
    const float meterWidth = std::max(4.0f, ImGui::GetFontSize() * 0.3f);
    return outputServers.size() * meterWidth + (outputServers.size() - 1) * 4.0f;
}

void ofxOceanodeSuperColliderController::drawMenuBarStatusSuffix(){
    const float meterWidth = std::max(4.0f, ImGui::GetFontSize() * 0.3f);
    const float meterHeight = std::max(4.0f, ImGui::GetFrameHeight() - 2.0f);
    for(size_t i = 0; i < outputServers.size(); i++){
        if(i > 0) ImGui::SameLine(0.0f, 4.0f);
        ofxSCServer* server = outputServers[i]->getServer();
        const bool alive = server != nullptr && server->getStatusAgeMs() < 2000;
        const float avg = alive ? server->getAvgCPU() : 0.0f;
        const float peak = alive ? server->getPeakCPU() : 0.0f;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float height = ImGui::GetFrameHeight();
        ImGui::InvisibleButton(("##serverCpu" + std::to_string(i)).c_str(), ImVec2(meterWidth, height));
        auto* draw = ImGui::GetWindowDrawList();
        const float y = pos.y + (height - meterHeight) * 0.5f;
        draw->AddRectFilled(ImVec2(pos.x, y), ImVec2(pos.x + meterWidth, y + meterHeight), IM_COL32(48, 48, 48, 255));
        const float filled = std::max(0.0f, std::min(1.0f, avg / 100.0f));
        const float starts[] = {0.0f, 0.5f, 0.8f};
        const float ends[] = {0.5f, 0.8f, 1.0f};
        const ImU32 colors[] = {IM_COL32(40, 210, 70, 255), IM_COL32(255, 155, 0, 255), IM_COL32(240, 45, 35, 255)};
        for(int segment = 0; segment < 3; ++segment){
            const float end = std::min(filled, ends[segment]);
            if(end > starts[segment])
                draw->AddRectFilled(ImVec2(pos.x, y + meterHeight * (1.0f - end)),
                                    ImVec2(pos.x + meterWidth, y + meterHeight * (1.0f - starts[segment])), colors[segment]);
        }
        if(ImGui::IsItemHovered()){
            ImGui::BeginTooltip();
            ImGui::Text("SuperCollider server %d", (int)i + 1);
            if(alive){
                ImGui::Text("CPU average  %.1f%%", avg);
                ImGui::Text("CPU peak     %.1f%%", peak);
                ImGui::Text("Synths %d   UGens %d", server->getNumSynths(), server->getNumUGens());
            }else ImGui::TextUnformatted("Not answering (not booted, or busy)");
            ImGui::EndTooltip();
        }
    }
}

void ofxOceanodeSuperColliderController::drawPopups(){
    scSynthdefCompiler::get().drawPopups();
    synthdefSync.drawPopup();
    presetShare.drawPopup();
    drawTimelineRenderWindow();
}

void ofxOceanodeSuperColliderController::draw(){
    if(ImGui::MenuItem("Boot Servers")){
        for(auto s : outputServers) s->boot();
    }
    if(ImGui::MenuItem("Kill Servers")){
        for(auto s : outputServers) s->kill();
    }
    if(ImGui::MenuItem("Load Defs")){
        if(synthdefReloadCallback) synthdefReloadCallback();
        for(auto s : outputServers) s->reloadDefs();   // what is new or was rebuilt
    }
    synthdefSync.drawMenuItem();
    presetShare.drawMenuItem();
    if(ImGui::MenuItem("Show CPU Load", nullptr, &showCpuLoad)){
        // remembered at once, like the startup update check
        const std::string path = "Supercollider/Config/Controller/ControllerPreferences.json";
        ofJson saved = ofLoadJson(path);
        if(saved.empty()){
            ofFilePath::createEnclosingDirectory(path);
            saveControllerConfig(path);
        }else{
            saved["showCpuLoad"] = showCpuLoad;
            ofSavePrettyJson(path, saved);
        }
    }
    if(ImGui::BeginMenu("NRT Rendering")){
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        ImGui::InputFloat("Duration (s)", &nrtDuration, 1.0f, 10.0f, "%.2f");
        nrtDuration = std::max(0.01f, nrtDuration);

        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        ImGui::InputInt("WAV channels", &nrtOutputChannels);
        nrtOutputChannels = std::max(1, std::min(nrtOutputChannels, maxNRTChannels()));

        std::array<char, 512> outputBuffer{};
        std::strncpy(outputBuffer.data(), nrtOutputPath.c_str(), outputBuffer.size() - 1);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
        if(ImGui::InputText("Output WAV", outputBuffer.data(), outputBuffer.size())){
            nrtOutputPath = outputBuffer.data();
        }

        if(outputServers.size() > 1){
            ImGui::TextWrapped("Renders every server with a connected Output; the WAV is their sum.");
        }

        if(!nrtCaptureActive && !nrtRendering.load()){
            if(ImGui::Button("Render NRT WAV")) startNRTRender();
        }else if(nrtCaptureActive){
            if(ImGui::Button("Cancel NRT Capture")) completeNRTCapture(true);
        }else{
            ImGui::TextUnformatted("Rendering...");
        }
        if(!nrtStatus.empty()) ImGui::TextWrapped("%s", nrtStatus.c_str());
        ImGui::EndMenu();
    }

    ImGui::Separator();
    ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);
    if(ImGui::SliderFloat("Master Volume", &volume, 0, 1)){
        applyMasterVolume();
    }
    if(ImGui::Checkbox("Master Mute", &mute)){
        applyMasterVolume();
    }
    ImGui::PopItemWidth();

    ImGui::Separator();
    if(ImGui::BeginMenu("Audio Devices")){
        drawAudioDevices();
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Master Settings")){
        drawMasterSettings();
        ImGui::EndMenu();
    }
    if(ImGui::BeginMenu("Servers")){
        for(int i = 0; i < outputServers.size(); i++){
            ImGui::PushID(i);
            if(ImGui::BeginMenu(("Server " + ofToString(i)).c_str())){
                outputServers[i]->draw();
                ImGui::EndMenu();
            }
            ImGui::PopID();
        }
        ImGui::EndMenu();
    }

    ImGui::Separator();
    if(ImGui::MenuItem("Save Controller Settings")){
        saveControllerConfig("Supercollider/Config/Controller/ControllerPreferences.json");
    }
    if(ImGui::MenuItem("Save Server Settings")){
        for(int i = 0; i < outputServers.size(); i++){
            saveConfig("Supercollider/Config/Server/ServerPreferences_" + ofToString(i) + ".json", outputServers[i]->preferences);
        }
    }
}




// ---- Render Audio (the timeline's actions menu) ----------------------------

namespace {
std::string clockText(double seconds){
    seconds = std::max(0.0, seconds);
    const int minutes = (int)(seconds / 60.0);
    char text[32];
    std::snprintf(text, sizeof(text), "%d:%04.1f", minutes, seconds - minutes * 60.0);
    return text;
}
} // namespace

// The rest of ofxOceanodeSuperColliderController's member functions, by subject (same translation unit)
#include "ofxOceanodeSuperColliderControllerNRT.inl"
#include "ofxOceanodeSuperColliderControllerWav.inl"
#include "ofxOceanodeSuperColliderControllerDevices.inl"
#include "ofxOceanodeSuperColliderControllerRender.inl"
