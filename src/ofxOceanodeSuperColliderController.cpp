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
#include "ofxOceanodeColors.h"
#include "ofxOceanodeShared.h"
#include "ofxOceanodeAppConfig.h"
#if __has_include("ofxOceanodeTimelineRender.h")
#include "ofxOceanodeTimelineRender.h"
#define SC_HAS_TIMELINE_RENDER 1
#else
#define SC_HAS_TIMELINE_RENDER 0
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
                const bool renamed = settings.timelineName != range.timelineName;
                settings.timelineName = range.timelineName;
                if(range.hasRange){
                    settings.inBeat = range.inBeat;
                    settings.outBeat = range.outBeat;
                }
                settings.beatsPerBar = std::max(0.25, range.beatsPerBar);
                settings.bpm = std::max(1.0f, range.bpm);
                settings.onGlobalClock = range.onGlobalClock;
                if(settings.path.empty() || renamed){
                    std::string name = range.timelineName.empty() ? std::string("Timeline") : range.timelineName;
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
                              "offline, between this timeline's In and Out (its loop range)");
    };
#endif
}

ofxOceanodeSuperColliderController::~ofxOceanodeSuperColliderController(){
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
    nrtStateResendPending = true;
    nrtStateResendAfterFrame = ofGetFrameNum();

    for(int index : nrtServers){
        ofxSCServer* server = outputServers[index]->getServer();
        server->setNRTTimeProvider([](){
            return ofxOceanodeTime::getInstance()->getGlobalTimeState().time;
        });
        server->setNRTTimeProviderEnabled(true);
    }

    const std::string absoluteOutputPath = ofToDataPath(nrtCaptureOutputPath, true);
    ofDirectory::createDirectory(ofFilePath::getEnclosingDirectory(absoluteOutputPath), true, false);
    ofxOceanodeTime::getInstance()->setFrameMode(true);
    ofxOceanodeTime::getInstance()->resetTransportToStart();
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
    const double duration = std::max(0.01, ofxOceanodeTime::getInstance()->getGlobalTimeState().time);
    completeNRTCapture(cancelled, duration);
    return true;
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

bool ofxOceanodeSuperColliderController::sumFloatWavs(const std::vector<std::string>& inputs,
                                                      const std::string& output){
    if(inputs.empty()) return false;

    std::vector<std::ifstream> files;
    std::vector<floatWavLayout> layouts;
    files.reserve(inputs.size());
    layouts.reserve(inputs.size());
    for(const auto& path : inputs){
        files.emplace_back(path, std::ios::binary);
        floatWavLayout layout;
        if(!files.back().is_open() || !readFloatWavLayout(files.back(), layout)){
            ofLogWarning("ofxOceanodeSuperColliderController")
                << "WAV mix: cannot read " << path << " as a 32-bit float WAV";
            return false;
        }
        layouts.push_back(layout);
    }

    const std::uint16_t channels = layouts.front().channels;
    const std::uint32_t sampleRate = layouts.front().sampleRate;
    std::uint64_t frames = 0;
    for(std::size_t i = 0; i < layouts.size(); i++){
        if(layouts[i].channels != channels || layouts[i].sampleRate != sampleRate){
            ofLogWarning("ofxOceanodeSuperColliderController")
                << "WAV mix: " << inputs[i] << " has " << layouts[i].channels << " channels at "
                << layouts[i].sampleRate << " Hz, but " << inputs.front() << " has "
                << channels << " at " << sampleRate << " Hz";
            return false;
        }
        frames = std::max(frames, layouts[i].frames);
    }

    // RIFF with an 18-byte fmt chunk and a fact chunk, which is what the
    // format asks of anything that is not integer PCM.
    const std::uint64_t dataBytes = frames * (std::uint64_t)channels * 4ull;
    const std::uint64_t riffSize = 4 + (8 + 18) + (8 + 4) + (8 + dataBytes);
    if(riffSize > 0xFFFFFFFFull){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "WAV mix: " << output << " would pass the 4 GB limit of a WAV file";
        return false;
    }

    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if(!out.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV mix: cannot write " << output;
        return false;
    }
    out.write("RIFF", 4);
    writeLE32(out, (std::uint32_t)riffSize);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeLE32(out, 18);
    writeLE16(out, 3);                                  // WAVE_FORMAT_IEEE_FLOAT
    writeLE16(out, channels);
    writeLE32(out, sampleRate);
    writeLE32(out, sampleRate * (std::uint32_t)channels * 4u);
    writeLE16(out, (std::uint16_t)(channels * 4u));     // block align
    writeLE16(out, 32);
    writeLE16(out, 0);                                  // no extra format bytes
    out.write("fact", 4);
    writeLE32(out, 4);
    writeLE32(out, (std::uint32_t)frames);
    out.write("data", 4);
    writeLE32(out, (std::uint32_t)dataBytes);

    for(std::size_t i = 0; i < files.size(); i++){
        files[i].clear();
        files[i].seekg(layouts[i].dataStart, std::ios::beg);
    }

    // Each server's own safety clip keeps it at full scale or below, but the
    // device adds them after that, so the sum can go past it -- exactly as it
    // does live. The float file keeps it; converting to fixed point would not.
    double peak = 0.0;
    const std::size_t blockFrames = 16384;
    std::vector<float> sum(blockFrames * channels);
    std::vector<float> block(blockFrames * channels);
    std::uint64_t done = 0;
    while(done < frames){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, frames - done);
        std::fill(sum.begin(), sum.begin() + (std::ptrdiff_t)(count * channels), 0.0f);
        for(std::size_t i = 0; i < files.size(); i++){
            if(layouts[i].frames <= done) continue;   // this one has ended: silence
            const std::size_t available = (std::size_t)std::min<std::uint64_t>(count, layouts[i].frames - done);
            const std::streamsize bytes = (std::streamsize)(available * channels * sizeof(float));
            if(!files[i].read(reinterpret_cast<char*>(block.data()), bytes)){
                ofLogWarning("ofxOceanodeSuperColliderController") << "WAV mix: read failed in " << inputs[i];
                return false;
            }
            for(std::size_t s = 0; s < available * channels; s++) sum[s] += block[s];
        }
        for(std::size_t s = 0; s < count * channels; s++) peak = std::max(peak, (double)std::abs(sum[s]));
        out.write(reinterpret_cast<const char*>(sum.data()), (std::streamsize)(count * channels * sizeof(float)));
        done += count;
    }
    out.flush();
    if(peak > 1.0){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "WAV mix: " << output << " peaks at " << peak << " ("
            << (20.0 * std::log10(peak)) << " dBFS). The float file keeps it,"
            << " but converting to fixed point will clip.";
    }
    return out.good();
}

bool ofxOceanodeSuperColliderController::trimFloatWav(const std::string& input, const std::string& output,
                                                      double startSeconds, double seconds, double& peak){
    peak = 0.0;
    std::ifstream in(input, std::ios::binary);
    floatWavLayout layout;
    if(!in.is_open() || !readFloatWavLayout(in, layout)){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV trim: cannot read " << input << " as a 32-bit float WAV";
        return false;
    }
    const std::uint16_t channels = layout.channels;
    const std::uint64_t first = (std::uint64_t)std::llround(std::max(0.0, startSeconds) * (double)layout.sampleRate);
    const std::uint64_t frames = (std::uint64_t)std::llround(std::max(0.0, seconds) * (double)layout.sampleRate);
    if(frames == 0) return false;
    const std::uint64_t dataBytes = frames * (std::uint64_t)channels * 4ull;
    const std::uint64_t riffSize = 4 + (8 + 18) + (8 + 4) + (8 + dataBytes);
    if(riffSize > 0xFFFFFFFFull){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "WAV trim: " << output << " would pass the 4 GB limit of a WAV file";
        return false;
    }
    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if(!out.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV trim: cannot write " << output;
        return false;
    }
    // Same header as sumFloatWavs: float data wants the 18-byte fmt and a fact chunk.
    out.write("RIFF", 4);
    writeLE32(out, (std::uint32_t)riffSize);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeLE32(out, 18);
    writeLE16(out, 3);                                  // WAVE_FORMAT_IEEE_FLOAT
    writeLE16(out, channels);
    writeLE32(out, layout.sampleRate);
    writeLE32(out, layout.sampleRate * (std::uint32_t)channels * 4u);
    writeLE16(out, (std::uint16_t)(channels * 4u));
    writeLE16(out, 32);
    writeLE16(out, 0);
    out.write("fact", 4);
    writeLE32(out, 4);
    writeLE32(out, (std::uint32_t)frames);
    out.write("data", 4);
    writeLE32(out, (std::uint32_t)dataBytes);

    in.clear();
    in.seekg(layout.dataStart + (std::streamoff)(std::min(first, layout.frames) * channels * 4ull), std::ios::beg);
    const std::size_t blockFrames = 16384;
    std::vector<float> block(blockFrames * channels);
    std::uint64_t done = 0;
    while(done < frames){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, frames - done);
        const std::uint64_t at = first + done;
        const std::size_t available = at >= layout.frames ? 0
            : (std::size_t)std::min<std::uint64_t>(count, layout.frames - at);
        std::fill(block.begin(), block.begin() + (std::ptrdiff_t)(count * channels), 0.0f);
        if(available > 0 && !in.read(reinterpret_cast<char*>(block.data()), (std::streamsize)(available * channels * sizeof(float)))){
            ofLogWarning("ofxOceanodeSuperColliderController") << "WAV trim: read failed in " << input;
            return false;
        }
        for(std::size_t i = 0; i < count * channels; i++) peak = std::max(peak, (double)std::abs(block[i]));
        out.write(reinterpret_cast<const char*>(block.data()), (std::streamsize)(count * channels * sizeof(float)));
        done += count;
    }
    out.flush();
    return out.good();
}

bool ofxOceanodeSuperColliderController::removeDCOffsetInPlace(const std::string& wavPath,
                                                               double cornerHz){
    std::fstream file(wavPath, std::ios::in | std::ios::out | std::ios::binary);
    if(!file.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "DC removal: cannot open " << wavPath;
        return false;
    }

    auto readU32 = [&file](std::uint32_t& value){
        unsigned char raw[4];
        if(!file.read(reinterpret_cast<char*>(raw), 4)) return false;
        value = (std::uint32_t)raw[0] | ((std::uint32_t)raw[1] << 8)
              | ((std::uint32_t)raw[2] << 16) | ((std::uint32_t)raw[3] << 24);
        return true;
    };
    auto readU16 = [&file](std::uint16_t& value){
        unsigned char raw[2];
        if(!file.read(reinterpret_cast<char*>(raw), 2)) return false;
        value = (std::uint16_t)((std::uint32_t)raw[0] | ((std::uint32_t)raw[1] << 8));
        return true;
    };

    char riff[4], wave[4];
    std::uint32_t riffSize = 0;
    if(!file.read(riff, 4) || !readU32(riffSize) || !file.read(wave, 4)) return false;
    if(std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(wave, "WAVE", 4) != 0){
        ofLogWarning("ofxOceanodeSuperColliderController") << "DC removal: not a RIFF/WAVE file: " << wavPath;
        return false;
    }

    // Walk the chunks: scsynth writes fmt before data, but never assume it.
    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t sampleRate = 0;
    std::streamoff dataStart = 0;
    std::uint64_t dataBytes = 0;
    for(;;){
        char id[4];
        std::uint32_t size = 0;
        if(!file.read(id, 4) || !readU32(size)) break;
        const std::streamoff body = file.tellg();
        if(std::memcmp(id, "fmt ", 4) == 0 && size >= 16){
            std::uint16_t ignored16 = 0;
            std::uint32_t ignored32 = 0;
            if(!readU16(format) || !readU16(channels) || !readU32(sampleRate) ||
               !readU32(ignored32) || !readU16(ignored16) || !readU16(bits)) return false;
        }else if(std::memcmp(id, "data", 4) == 0){
            dataStart = body;
            dataBytes = size;
            break;
        }
        file.clear();
        file.seekg(body + (std::streamoff)size + (std::streamoff)(size & 1), std::ios::beg);
    }

    // WAVE_FORMAT_IEEE_FLOAT, which is what scsynth writes for "WAVE float".
    if(dataStart == 0 || channels == 0 || format != 3 || bits != 32){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "DC removal: skipping " << wavPath << " (format " << format
            << ", " << bits << " bit, " << channels << " ch)";
        return false;
    }

    const std::uint64_t frames = dataBytes / ((std::uint64_t)channels * 4ull);
    if(frames == 0) return true;

    // y[n] = x[n] - x[n-1] + coef * y[n-1], per channel, exactly LeakDC -- but
    // with the coefficient solved from the corner frequency and this file's
    // own rate, so a 48k or 96k render gets the same filter, not a different
    // one. The clamp keeps a silly corner from making the filter unstable or
    // a no-op.
    const double rate = sampleRate > 0 ? (double)sampleRate : 44100.0;
    const double twoPi = 6.283185307179586;
    const double coef = std::min(0.9999999,
                                 std::max(0.9, 1.0 - twoPi * std::max(0.0, cornerHz) / rate));
    std::vector<double> lastIn((std::size_t)channels, 0.0);
    std::vector<double> lastOut((std::size_t)channels, 0.0);
    // Taking an offset out lifts the waveform off centre, so a file that
    // already sat near full scale can end up past it. The float file holds it
    // fine, but converting to 16- or 24-bit later would clip, so say so.
    double peak = 0.0;

    const std::size_t blockFrames = 16384;
    std::vector<float> block(blockFrames * (std::size_t)channels);
    std::uint64_t done = 0;
    while(done < frames){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, frames - done);
        const std::streamoff offset = dataStart + (std::streamoff)(done * (std::uint64_t)channels * 4ull);
        const std::streamsize bytes = (std::streamsize)(count * (std::size_t)channels * sizeof(float));

        file.clear();
        file.seekg(offset, std::ios::beg);
        if(!file.read(reinterpret_cast<char*>(block.data()), bytes)) return false;

        for(std::size_t frame = 0; frame < count; frame++){
            for(std::size_t channel = 0; channel < (std::size_t)channels; channel++){
                const std::size_t i = frame * (std::size_t)channels + channel;
                const double in = (double)block[i];
                const double out = in - lastIn[channel] + coef * lastOut[channel];
                lastIn[channel] = in;
                lastOut[channel] = out;
                block[i] = (float)out;
                peak = std::max(peak, std::abs(out));
            }
        }

        file.clear();
        file.seekp(offset, std::ios::beg);
        if(!file.write(reinterpret_cast<const char*>(block.data()), bytes)) return false;
        done += count;
    }

    file.flush();
    if(peak > 1.0){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "DC removal: " << wavPath << " now peaks at " << peak
            << " (" << (20.0 * std::log10(peak)) << " dBFS). The float file keeps it,"
            << " but converting to fixed point will clip.";
    }
    return file.good();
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


void ofxOceanodeSuperColliderController::createServers(){
    ofDirectory dir;
    dir.open(ofToDataPath("Supercollider/Config/Server"));
    if(dir.exists()){
        dir.sort();
        for(auto f : dir.getFiles()){
            outputServers.push_back(new serverManager());
            loadConfig(f.getAbsolutePath(), outputServers.back()->preferences);
            outputServers.back()->setAudioDevices(audioDeviceNames);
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
        outputServers.back()->setAudioDevices(audioDeviceNames);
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

void ofxOceanodeSuperColliderController::drawAudioDevices(){
    auto vector_getter = [](void* vec, int idx, const char** out_text)
    {
        auto& vector = *static_cast<std::vector<std::string>*>(vec);
        if (idx < 0 || idx >= static_cast<int>(vector.size())) { return false; }
        *out_text = vector.at(idx).c_str();
        return true;
    };

    if(ImGui::Button("Refresh Audio Devices")){
        reloadAudioDevices();
        syncAudioDeviceSelection();
        syncAudioInputDeviceSelection();
        for(auto s : outputServers) s->setAudioDevices(audioDeviceNames);
    }

    ImGui::TextUnformatted("Output Device");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
    if(ImGui::Combo("##Output Device", &audioDevice, vector_getter, static_cast<void*>(&audioDeviceNames), audioDeviceNames.size())){
        const std::string newAudioDeviceName = getAudioDeviceNameFromSelection();
        if(newAudioDeviceName != selectedAudioDeviceName){
            ofLogNotice("ofxOceanodeSuperColliderController") << "Switching audio output device to "
                << (newAudioDeviceName == "nil" ? "Default" : newAudioDeviceName);
            selectedAudioDeviceName = newAudioDeviceName;
            syncSampleRateSelection();
            applyAudioDeviceToServers(true);
        }
    }

    ImGui::TextUnformatted("Input Device");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
    if(ImGui::Combo("##Input Device", &audioInputDevice, vector_getter, static_cast<void*>(&inputDeviceNames), inputDeviceNames.size())){
        const std::string newInputDeviceName = getAudioInputDeviceNameFromSelection();
        if(newInputDeviceName != selectedAudioInputDeviceName){
            ofLogNotice("ofxOceanodeSuperColliderController") << "Switching audio input device to "
                << (newInputDeviceName == "nil" ? "Default" : newInputDeviceName);
            selectedAudioInputDeviceName = newInputDeviceName;
            syncSampleRateSelection();
            applyAudioDeviceToServers(true);
        }
    }

    ImGui::TextUnformatted("Sample Rate");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
    if(ImGui::Combo("##Sample Rate", &sampleRate, vector_getter, static_cast<void*>(&sampleRateNames), sampleRateNames.size())){
        const int newSampleRate = getSampleRateFromSelection();
        if(newSampleRate > 0 && newSampleRate != selectedSampleRate){
            ofLogNotice("ofxOceanodeSuperColliderController") << "Switching sample rate to " << newSampleRate;
            selectedSampleRate = newSampleRate;
            applyAudioDeviceToServers(true);
        }
    }
}

void ofxOceanodeSuperColliderController::drawMasterSettings(){
    ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);
    if(ImGui::SliderInt("Master Delay", &delay, 0, 5000)){
        for(auto &n : outputServers){
            n->setDelay(delay);
        }
    }

    if(ImGui::Checkbox("StereoMix", &stereomix)){
        for(auto &n : outputServers){
            n->setStereoMix(stereomix);
        }
    }

    if(ImGui::SliderInt("StereoMix Size", &stereomixSize, 2, 100)){
        for(auto &n : outputServers){
            n->setStereoMixSize(stereomixSize);
        }
    }
    ImGui::PopItemWidth();
}

void ofxOceanodeSuperColliderController::killServers(){
    for(auto s : outputServers) s->kill();
}


void ofxOceanodeSuperColliderController::reloadAudioDevices(){
    auto devices = ofSoundStreamListDevices();
    
    audioDeviceNames = {"Default"};
    audioDeviceSuperColliderNames = {"nil"};
    audioDeviceInputChannels = {0};
    audioDeviceOutputChannels = {0};
    audioDeviceSampleRates = {{}};
    for(auto &d : devices){
        audioDeviceNames.push_back(d.name);
        audioDeviceSuperColliderNames.push_back(getSuperColliderDeviceName(d.name));
        audioDeviceInputChannels.push_back((int)d.inputChannels);
        audioDeviceOutputChannels.push_back((int)d.outputChannels);
        vector<int> rates;
        for(auto rate : d.sampleRates){
            rates.push_back((int)rate);
        }
        std::sort(rates.begin(), rates.end());
        rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
        audioDeviceSampleRates.push_back(rates);
    }

    // Input dropdown only lists devices that actually have input channels
    inputDeviceNames = {"Default"};
    inputDeviceSuperColliderNames = {"nil"};
    inputDeviceFullIndices = {0};
    for(int i = 1; i < (int)audioDeviceNames.size(); i++){
        if(audioDeviceInputChannels[i] > 0){
            inputDeviceNames.push_back(audioDeviceNames[i]);
            inputDeviceSuperColliderNames.push_back(audioDeviceSuperColliderNames[i]);
            inputDeviceFullIndices.push_back(i);
        }
    }
    syncSampleRateSelection();
}


void ofxOceanodeSuperColliderController::saveConfig(std::string filepath, scPreferences prefs){
    ofJson json;
    json["local"] = prefs.local;
    json["loadOnPreset"] = prefs.loadOnPreset;
    json["preloadBank"] = prefs.preloadBank;
    json["loadUsedOnly"] = prefs.loadUsedOnly;
    json["udpPort"] = prefs.udpPort;
    json["bindAddress"] = prefs.bindAddress;
    json["numControlBusChannels"] = prefs.numControlBusChannels;
    json["numAudioBusChannels"] = prefs.numAudioBusChannels;
    json["numInputBusChannels"] = prefs.numInputBusChannels;
    json["numOutputBusChannels"] = prefs.numOutputBusChannels;
    json["blockSize"] = prefs.blockSize;
    json["hardwareBufferSize"] = prefs.hardwareBufferSize;
    json["hardwareSampleRate"] = prefs.hardwareSampleRate;
    json["numBuffers"] = prefs.numBuffers;
    json["maxNodes"] = prefs.maxNodes;
    json["maxSynthDefs"] = prefs.maxSynthDefs;
    json["memSize"] = prefs.memSize;
    json["numWireBufs"] = prefs.numWireBufs;
    json["numRGens"] = prefs.numRGens;
    json["maxLogins"] = prefs.maxLogins;
    json["safetyClipThreshold"] = prefs.safetyClipThreshold;
    json["deviceName"] = prefs.deviceName;
    json["inputDeviceName"] = prefs.inputDeviceName;
    json["verbosity"] = prefs.verbosity;
    json["ugensPlugins"] = prefs.ugensPlugins;
    json["excludedExtensions"] = prefs.excludedExtensions;
    
    ofSavePrettyJson(filepath, json);
}

void ofxOceanodeSuperColliderController::saveControllerConfig(std::string filepath){
	ofJson json;

	json["delay"] = delay;
	json["volume"] = volume;
	json["stereomixsize"] = stereomixSize;
	json["stereomix"] = stereomix;
    json["deviceName"] = selectedAudioDeviceName;
    json["inputDeviceName"] = selectedAudioInputDeviceName;
    json["sampleRate"] = selectedSampleRate;
    json["checkForSynthdefUpdatesOnStartup"] = synthdefSync.getCheckForUpdatesOnStartup();
    json["showCpuLoad"] = showCpuLoad;

	ofSavePrettyJson(filepath, json);
}


void ofxOceanodeSuperColliderController::loadConfig(std::string filepath, scPreferences &prefs){
    ofJson json = ofLoadJson(filepath);
    if(!json.empty()){
        prefs.local = json.value("local", prefs.local);
        prefs.loadOnPreset = json.value<bool>("loadOnPreset", false);
        prefs.preloadBank = json.value<bool>("preloadBank", false);
        prefs.loadUsedOnly = json.value<bool>("loadUsedOnly", false);
        prefs.udpPort = json.value("udpPort", prefs.udpPort);
        prefs.bindAddress = json.value("bindAddress", prefs.bindAddress);
        prefs.numControlBusChannels = json.value("numControlBusChannels", prefs.numControlBusChannels);
        prefs.numAudioBusChannels = json.value("numAudioBusChannels", prefs.numAudioBusChannels);
        prefs.numInputBusChannels = json.value("numInputBusChannels", prefs.numInputBusChannels);
        prefs.numOutputBusChannels = json.value("numOutputBusChannels", prefs.numOutputBusChannels);
        prefs.blockSize = json.value("blockSize", prefs.blockSize);
        prefs.hardwareBufferSize = json.value("hardwareBufferSize", prefs.hardwareBufferSize);
        prefs.hardwareSampleRate = json.value("hardwareSampleRate", prefs.hardwareSampleRate);
        prefs.numBuffers = json.value("numBuffers", prefs.numBuffers);
        prefs.maxNodes = json.value("maxNodes", prefs.maxNodes);
        prefs.maxSynthDefs = json.value("maxSynthDefs", prefs.maxSynthDefs);
        prefs.memSize = json.value("memSize", prefs.memSize);
        prefs.numWireBufs = json.value("numWireBufs", prefs.numWireBufs);
        prefs.numRGens = json.value("numRGens", prefs.numRGens);
        prefs.maxLogins = json.value("maxLogins", prefs.maxLogins);
        prefs.safetyClipThreshold = json.value("safetyClipThreshold", prefs.safetyClipThreshold);
        prefs.deviceName = json.value<std::string>("deviceName", "nil");
        prefs.inputDeviceName = json.value<std::string>("inputDeviceName", "nil");
        prefs.verbosity = json.value("verbosity", prefs.verbosity);
        prefs.ugensPlugins = json.value("ugensPlugins", prefs.ugensPlugins);
        prefs.excludedExtensions = json.value("excludedExtensions", prefs.excludedExtensions);
    }
}

void ofxOceanodeSuperColliderController::syncAudioDeviceSelection(){
    if(selectedAudioDeviceName.empty() || selectedAudioDeviceName == "Default"){
        selectedAudioDeviceName = "nil";
    }

    audioDevice = 0;
    if(selectedAudioDeviceName == "nil"){
        return;
    }

    for(int i = 0; i < (int)audioDeviceSuperColliderNames.size(); i++){
        if(audioDeviceSuperColliderNames[i] == selectedAudioDeviceName){
            audioDevice = i;
            return;
        }
    }

    ofLogWarning("ofxOceanodeSuperColliderController") << "Saved audio device \"" << selectedAudioDeviceName
        << "\" is not available on this computer. Falling back to the system default device.";
    selectedAudioDeviceName = "nil";
    audioDevice = 0;
}

void ofxOceanodeSuperColliderController::syncAudioInputDeviceSelection(){
    if(selectedAudioInputDeviceName.empty() || selectedAudioInputDeviceName == "Default"){
        selectedAudioInputDeviceName = "nil";
    }

    audioInputDevice = 0;
    if(selectedAudioInputDeviceName == "nil"){
        return;
    }

    for(int i = 0; i < (int)inputDeviceSuperColliderNames.size(); i++){
        if(inputDeviceSuperColliderNames[i] == selectedAudioInputDeviceName){
            audioInputDevice = i;
            return;
        }
    }

    ofLogWarning("ofxOceanodeSuperColliderController") << "Saved audio input device \"" << selectedAudioInputDeviceName
        << "\" is not available on this computer. Falling back to the system default device.";
    selectedAudioInputDeviceName = "nil";
    audioInputDevice = 0;
}

void ofxOceanodeSuperColliderController::syncSampleRateSelection(){
    if(selectedSampleRate <= 0){
        selectedSampleRate = scPreferences().hardwareSampleRate;
    }

    sampleRateNames.clear();
    sampleRateValues.clear();

    if(audioDevice >= 0 && audioDevice < (int)audioDeviceSampleRates.size()){
        sampleRateValues = audioDeviceSampleRates[audioDevice];
    }

    // scsynth needs input and output devices running at the same rate,
    // so only offer rates both devices support when they differ
    if(audioInputDevice > 0 && audioInputDevice < (int)inputDeviceFullIndices.size()){
        const int fullIndex = inputDeviceFullIndices[audioInputDevice];
        if(fullIndex != audioDevice && fullIndex < (int)audioDeviceSampleRates.size() && !audioDeviceSampleRates[fullIndex].empty()){
            const auto &inputRates = audioDeviceSampleRates[fullIndex];
            if(sampleRateValues.empty()){
                sampleRateValues = inputRates;
            }else{
                vector<int> commonRates;
                for(int rate : sampleRateValues){
                    if(std::find(inputRates.begin(), inputRates.end(), rate) != inputRates.end()){
                        commonRates.push_back(rate);
                    }
                }
                if(!commonRates.empty()){
                    sampleRateValues = commonRates;
                }else{
                    ofLogWarning("ofxOceanodeSuperColliderController")
                        << "Input and output devices share no common sample rate. scsynth may fail to boot.";
                }
            }
        }
    }

    if(sampleRateValues.empty()){
        sampleRateValues.push_back(selectedSampleRate);
    }else if(std::find(sampleRateValues.begin(), sampleRateValues.end(), selectedSampleRate) == sampleRateValues.end()){
        selectedSampleRate = sampleRateValues.front();
    }

    sampleRate = 0;
    for(int i = 0; i < (int)sampleRateValues.size(); i++){
        sampleRateNames.push_back(ofToString(sampleRateValues[i]));
        if(sampleRateValues[i] == selectedSampleRate){
            sampleRate = i;
        }
    }
}

std::string ofxOceanodeSuperColliderController::getSuperColliderDeviceName(const std::string& deviceName) const{
    const auto separator = deviceName.find(": ");
    if(separator == std::string::npos){
        return deviceName;
    }
    return deviceName.substr(separator + 2);
}

bool ofxOceanodeSuperColliderController::hasAvailableAudioDevice(const std::string& deviceName) const{
    if(deviceName.empty() || deviceName == "Default" || deviceName == "nil"){
        return true;
    }

    return std::find(audioDeviceSuperColliderNames.begin(), audioDeviceSuperColliderNames.end(), deviceName)
        != audioDeviceSuperColliderNames.end();
}

std::string ofxOceanodeSuperColliderController::getAudioDeviceNameFromSelection() const{
    if(audioDevice <= 0 || audioDevice >= (int)audioDeviceSuperColliderNames.size()){
        return "nil";
    }
    return audioDeviceSuperColliderNames[audioDevice];
}

bool ofxOceanodeSuperColliderController::hasAvailableAudioInputDevice(const std::string& deviceName) const{
    if(deviceName.empty() || deviceName == "Default" || deviceName == "nil"){
        return true;
    }

    return std::find(inputDeviceSuperColliderNames.begin(), inputDeviceSuperColliderNames.end(), deviceName)
        != inputDeviceSuperColliderNames.end();
}

std::string ofxOceanodeSuperColliderController::getAudioInputDeviceNameFromSelection() const{
    if(audioInputDevice <= 0 || audioInputDevice >= (int)inputDeviceSuperColliderNames.size()){
        return "nil";
    }
    return inputDeviceSuperColliderNames[audioInputDevice];
}

int ofxOceanodeSuperColliderController::getSampleRateFromSelection() const{
    if(sampleRate < 0 || sampleRate >= (int)sampleRateValues.size()){
        return selectedSampleRate;
    }
    return sampleRateValues[sampleRate];
}

void ofxOceanodeSuperColliderController::applyAudioDeviceToServers(bool restartServers){
    const bool requestedDeviceAvailable = hasAvailableAudioDevice(selectedAudioDeviceName);
    const std::string deviceName = requestedDeviceAvailable ? getAudioDeviceNameFromSelection() : "nil";
    if(!requestedDeviceAvailable){
        selectedAudioDeviceName = "nil";
        audioDevice = 0;
        syncSampleRateSelection();
    }

    const bool requestedInputDeviceAvailable = hasAvailableAudioInputDevice(selectedAudioInputDeviceName);
    const std::string inputDeviceName = requestedInputDeviceAvailable ? getAudioInputDeviceNameFromSelection() : "nil";
    if(!requestedInputDeviceAvailable){
        selectedAudioInputDeviceName = "nil";
        audioInputDevice = 0;
        syncSampleRateSelection();
    }

    // Input channel count comes from the explicit input device when one is
    // selected, otherwise from the output device (which also feeds the input
    // side when no input device is set, matching previous behavior)
    int inputChannels = 0;
    if(audioInputDevice > 0 && audioInputDevice < (int)inputDeviceFullIndices.size()){
        const int fullIndex = inputDeviceFullIndices[audioInputDevice];
        if(fullIndex < (int)audioDeviceInputChannels.size()) inputChannels = audioDeviceInputChannels[fullIndex];
    }else if(audioDevice >= 0 && audioDevice < (int)audioDeviceInputChannels.size()){
        inputChannels = audioDeviceInputChannels[audioDevice];
    }
    const int outputChannels = (audioDevice >= 0 && audioDevice < (int)audioDeviceOutputChannels.size()) ? audioDeviceOutputChannels[audioDevice] : 0;
    selectedAudioDeviceName = deviceName;
    selectedAudioInputDeviceName = inputDeviceName;
    selectedSampleRate = getSampleRateFromSelection();

    for(auto s : outputServers){
        s->setAudioDevices(audioDeviceNames);
        s->setAudioDeviceNames(deviceName, inputDeviceName, inputChannels, outputChannels);
        s->setHardwareSampleRate(selectedSampleRate);
    }

    if(restartServers){
        for(auto s : outputServers) s->prepareForRestart();
        for(auto s : outputServers) s->boot();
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

int ofxOceanodeSuperColliderController::maxNRTChannels() const{
    // Every server renders the same width, so the narrowest one sets it.
    int channels = std::numeric_limits<int>::max();
    for(auto s : outputServers){
        if(s != nullptr) channels = std::min(channels, std::max(1, s->preferences.numOutputBusChannels));
    }
    return channels == std::numeric_limits<int>::max() ? 128 : channels;
}

void ofxOceanodeSuperColliderController::openTimelineRender(const TimelineRenderSettings& settings){
    timelineRenderWindowOpen = true;
    if(isTimelineRendering()) return;
    timelineRender = settings;
    timelineRender.channels = timelineRender.channelsFollowProject ? maxNRTChannels()
        : std::max(1, std::min(timelineRender.channels, maxNRTChannels()));
    timelineRenderMessage.clear();
    timelineRenderFailed = false;
}

void ofxOceanodeSuperColliderController::startTimelineRender(){
#if SC_HAS_TIMELINE_RENDER
    auto& host = ofxOceanodeTimelineRender::host();
    timelineRenderFailed = true;
    if(!host.globalBeat || !host.suspendLoops){ timelineRenderMessage = "The timeline is not available"; return; }
    if(isNRTBusy()){ timelineRenderMessage = "Another offline capture, render or bake is running"; return; }
    const auto& s = timelineRender;
    if(!s.onGlobalClock){ timelineRenderMessage = "This timeline runs on a clock of its own"; return; }
    if(s.outBeat <= s.inBeat + 1e-6){ timelineRenderMessage = "Out must come after In"; return; }
    if(s.path.empty()){ timelineRenderMessage = "Choose a file to render to"; return; }
    joinFinishedNRTThread();

    timelineRenderRun = s;
    timelineRenderRun.channels = std::max(1, std::min(s.channels, maxNRTChannels()));
    // Folding needs more than two channels to fold
    timelineRenderRun.stereoDownmix = s.stereoDownmix && timelineRenderRun.channels > 2;
    const int fileChannels = timelineRenderRun.stereoDownmix ? 2 : timelineRenderRun.channels;
    ofDirectory::createDirectory(ofFilePath::getEnclosingDirectory(timelineRenderRun.path, false), false, true);
    timelineRenderTempPath = ofFilePath::removeExt(timelineRenderRun.path) + "_fullrender.wav";

    // The recorder's own choices are set aside for the window's.
    timelineRenderSavedSourceLabels = nrtSourceLabels;
    timelineRenderSavedRecordStems = nrtRecordStems;
    timelineRenderSavedServerMasters = nrtServerMasters;
    timelineRenderSavedRemoveDC = nrtRemoveDC;
    timelineRenderSavedDuration = nrtDuration;
    // One label per server, by server index; the master unless stems alone
    // were asked for (it is still written if none of them is found).
    nrtSourceLabels = timelineRenderRun.stemSources;
    nrtSourceLabels.resize(outputServers.size());
    nrtRecordStems = timelineRenderRun.withMaster;
    nrtServerMasters = false;
    // A stems-only render does not write this file, and one left by a
    // failed cut would be taken for this render's master.
    std::remove(timelineRenderTempPath.c_str());
    // Over the whole render, before the cut: the filter has settled by In.
    nrtRemoveDC = timelineRenderRun.removeDC;

    // Before arming: the timelines schedule ahead, across a loop's wrap too.
    host.suspendLoops(true);
    timelineRenderArmedAt = ofGetElapsedTimeMillis();
    timelineRenderState = TimelineRenderState::Arming;
    timelineRenderMessage.clear();
    timelineRenderFailed = false;
    // Before arming, which builds the output synths the score is made of.
    setTimelineRenderStereoMix(true);
    if(!armNRTRecording(0, fileChannels, timelineRenderTempPath))
        finishTimelineRender(false, nrtStatus.empty() ? "Could not prepare the render" : nrtStatus);
#endif
}

void ofxOceanodeSuperColliderController::updateTimelineRender(){
#if SC_HAS_TIMELINE_RENDER
    if(timelineRenderState == TimelineRenderState::Arming){
        if(isNRTSettling()) return;
        if(!isNRTArmed()){
            finishTimelineRender(false, "The patch changed while the render was being prepared");
            return;
        }
        // The capture starts at the transport's start, beat 0 at time 0, or
        // a pre-roll before In, that beat at time 0.
        auto& renderHost = ofxOceanodeTimelineRender::host();
        timelineRenderStartBeat = 0.0;
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
        if(!timelineRenderRun.fromStart && renderHost.seekGlobalBeat)
            timelineRenderStartBeat = std::max(0.0, timelineRenderRun.inBeat -
                std::max(0.0f, timelineRenderRun.prerollBars) * std::max(0.25, timelineRenderRun.beatsPerBar));
#endif
        timelineRenderPrevTime = 0.0;
        timelineRenderPrevBeat = timelineRenderStartBeat;
        timelineRenderInTime = timelineRenderRun.inBeat <= timelineRenderStartBeat + 1e-9 ? 0.0 : -1.0;
        timelineRenderOutTime = -1.0;
        timelineRenderLastMoveTime = 0.0;
        timelineRenderState = TimelineRenderState::Capturing;
        timelineRenderCaptureAt = ofGetElapsedTimeMillis();
        if(!beginNRTRecording(0, timelineRenderRun.stereoDownmix ? 2 : timelineRenderRun.channels,
                              timelineRenderTempPath, true)){
            disarmNRTRecording();
            finishTimelineRender(false, nrtStatus.empty() ? "Could not start the capture" : nrtStatus);
            return;
        }
#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
        // After the reset to the start that begins a capture.
        if(timelineRenderStartBeat > 0.0) renderHost.seekGlobalBeat(timelineRenderStartBeat);
#endif
        setTimelineRenderUnthrottled(timelineRenderRun.fastCapture);
        return;
    }
    if(timelineRenderState != TimelineRenderState::Capturing) return;
    if(!nrtCaptureActive){
        finishTimelineRender(false, "The capture was stopped");
        return;
    }
    auto& host = ofxOceanodeTimelineRender::host();
    const double time = ofxOceanodeTime::getInstance()->getGlobalTimeState().time;
    const double beat = host.globalBeat ? host.globalBeat() : 0.0;
    // Where the transport crossed a beat, inside this frame: the cut is not
    // held to the frame rate, and a tempo curve is followed as it plays.
    auto crossing = [&](double target, double& at){
        if(at >= 0.0 || beat < target) return;
        if(beat > timelineRenderPrevBeat + 1e-12 && timelineRenderPrevBeat < target)
            at = timelineRenderPrevTime + (target - timelineRenderPrevBeat) / (beat - timelineRenderPrevBeat)
                                        * (time - timelineRenderPrevTime);
        else at = time;
    };
    const bool reachedOut = timelineRenderOutTime >= 0.0;
    crossing(timelineRenderRun.inBeat, timelineRenderInTime);
    crossing(timelineRenderRun.outBeat, timelineRenderOutTime);
    if(beat > timelineRenderPrevBeat + 1e-9) timelineRenderLastMoveTime = time;
    timelineRenderPrevTime = time;
    timelineRenderPrevBeat = beat;
    // The offline clock runs on with the transport stopped: the tail is the
    // patch ringing out, with no new notes and the automation held.
    if(!reachedOut && timelineRenderOutTime >= 0.0 && timelineRenderRun.stopAtOut)
        ofxOceanodeTime::getInstance()->setIsPlaying(false);

    if(timelineRenderOutTime >= 0.0 && time >= timelineRenderOutTime + timelineRenderRun.tailSeconds + 0.05){
        endNRTRecording(false);
        // The scores are written: what is heard goes back to the controller's.
        setTimelineRenderStereoMix(false);
        setTimelineRenderUnthrottled(false);
        timelineRenderScsynthAt = ofGetElapsedTimeMillis();
        if(nrtRenderThread.joinable()) timelineRenderState = TimelineRenderState::Rendering;
        else finishTimelineRender(false, nrtStatus.empty() ? "Nothing was rendered" : nrtStatus);
        return;
    }
    // A transport that stopped or never moved before Out (an external clock
    // that is not running, a node stopping it) would capture forever.
    if(timelineRenderOutTime < 0.0 && time - timelineRenderLastMoveTime > 5.0){
        endNRTRecording(true);
        finishTimelineRender(false, "The transport stopped before Out (stopped by the patch, or following an external clock?)");
    }
#endif
}

void ofxOceanodeSuperColliderController::completeTimelineRender(){
    // scsynth can crash on its way out (VSTPlugin loaded twice) with the
    // file already complete: judge the files, not the exit code.
    const long long expected = nrtRenderExpectedBytes.load();
    auto complete = [&](const std::string& path){
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        return in && (long long)in.tellg() >= expected - 64 * 1024;
    };
    const bool master = nrtLastMasterWritten;
    const std::vector<std::string> stems = nrtLastStemOutputs;
    const bool stemsAsked = std::any_of(timelineRenderRun.stemSources.begin(), timelineRenderRun.stemSources.end(),
                                        [](const std::string& label){ return !label.empty() && label != "None"; });
    const double start = std::max(0.0, timelineRenderInTime);
    const double length = timelineRenderOutTime + timelineRenderRun.tailSeconds - start;
    if(timelineRenderInTime < 0.0 || length <= 0.0){
        finishTimelineRender(false, "Could not cut the render to In..Out; the whole render is in " +
                             (master ? timelineRenderTempPath : ofFilePath::getEnclosingDirectory(timelineRenderTempPath, false)));
        return;
    }
    // A master that failed does not take the stems with it: they are cut
    // first, and the failure is reported with what was written.
    double peak = 0.0;
    std::string masterError;
    // With several servers, each rendered its own master from its own score
    // and they were summed: one that stopped short is the one to look at.
    const std::string tempStem = ofFilePath::removeExt(timelineRenderTempPath);
    auto serverMaster = [&](std::size_t i){ return tempStem + "_S" + ofToString((int)i) + "_MasterMix.wav"; };
    if(master){
        if(!complete(timelineRenderTempPath)){
            std::string which;
            for(std::size_t i = 0; i < outputServers.size(); i++){
                const std::string path = serverMaster(i);
                if(!ofFile::doesFileExist(path, false) || complete(path)) continue;
                which += (which.empty() ? "" : ", ") + ofFilePath::getFileName(path) + ".log";
            }
            masterError = which.empty()
                ? "scsynth could not render the master (see the .log beside " +
                  ofFilePath::getFileName(timelineRenderTempPath) + "; its score, .osc, is kept there too)"
                : "scsynth stopped before the end on a server: see " + which + " beside the file (the scores, "
                  ".osc, are kept there too)";
        }else if(!trimFloatWav(timelineRenderTempPath, timelineRenderRun.path, start, length, peak)){
            masterError = "Could not cut the master to In..Out; the whole render is in " + timelineRenderTempPath;
        }else{
            std::remove(timelineRenderTempPath.c_str());
        }
    }
    // The scores go once their render is good; a failed one is what there
    // is to find out why from.
    if(masterError.empty()){
        std::remove((timelineRenderTempPath + ".osc").c_str());
        for(std::size_t i = 0; i < outputServers.size(); i++) std::remove((serverMaster(i) + ".osc").c_str());
    }

    // The stems: <temp>_<stem>.wav, cut the same and named after the file.
    // One that failed keeps its whole render and does not take the others.
    const std::string tempBase = ofFilePath::removeExt(timelineRenderTempPath);
    const std::string finalBase = ofFilePath::removeExt(timelineRenderRun.path);
    int stemsDone = 0;
    double stemPeak = 0.0;
    std::string firstStem;
    std::vector<std::string> failedStems;
    for(const auto& rendered : stems){
        const std::string target = rendered.compare(0, tempBase.size(), tempBase) == 0
            ? finalBase + rendered.substr(tempBase.size()) : rendered;
        double thisPeak = 0.0;
        if(target == rendered || !complete(rendered) || !trimFloatWav(rendered, target, start, length, thisPeak)){
            failedStems.push_back(ofFilePath::getFileName(rendered));
            continue;
        }
        std::remove(rendered.c_str());
        std::remove((rendered + ".osc").c_str());
        stemPeak = std::max(stemPeak, thisPeak);
        if(firstStem.empty()) firstStem = target;
        stemsDone++;
    }
    if(!masterError.empty()){
        if(stemsDone > 0) masterError += ". " + ofToString(stemsDone) + (stemsDone == 1 ? " stem was" : " stems were") +
                                         " written beside it";
        finishTimelineRender(false, masterError);
        return;
    }
    if(!master && stemsDone == 0){
        finishTimelineRender(false, "scsynth could not render the stems (see the .log files beside " +
                             ofFilePath::getFileName(timelineRenderTempPath) + ")");
        return;
    }
    timelineRenderShowPath = master ? timelineRenderRun.path : firstStem;

    std::string message = "Rendered " + clockText(length);
    if(master) message += " to " + timelineRenderRun.path;
    if(stemsDone > 0){
        message += std::string(master ? " and " : " as ") + ofToString(stemsDone) + (stemsDone == 1 ? " stem" : " stems") +
                   " beside it (" + ofFilePath::getBaseName(timelineRenderRun.path) + "_<stem>.wav)";
    }else if(stemsAsked && stems.empty()){
        message += " -- the stems chosen are not in the patch any more, so only the master was written";
    }
    if(!master) peak = stemPeak;
    if(peak > 0.0){
        char db[64];
        std::snprintf(db, sizeof(db), ", %speak %.1f dBFS", master ? "" : "loudest stem's ", 20.0 * std::log10(peak));
        message += db;
        if(peak > 1.0) message += " (32-bit float keeps it; fixed point would clip)";
    }else{
        message += " -- it is silent";
    }
    if(!failedStems.empty()){
        message += ". Not rendered or not cut (left whole beside it): ";
        for(std::size_t i = 0; i < failedStems.size(); i++) message += (i ? ", " : "") + failedStems[i];
    }
    // In and Out as measured, beside where the starting tempo would put them
    const double secondsPerBeat = 60.0 / std::max(1.0f, timelineRenderRun.bpm);
    ofLogNotice("ofxOceanodeSuperColliderController") << "Render Audio: In at " << timelineRenderInTime
        << " s (" << timelineRenderRun.inBeat * secondsPerBeat << " s at the starting tempo), Out at "
        << timelineRenderOutTime << " s (" << timelineRenderRun.outBeat * secondsPerBeat << " s)";
    // Where the time went: arming, the capture, scsynth.
    {
        const uint64_t now = ofGetElapsedTimeMillis();
        char stages[112];
        std::snprintf(stages, sizeof(stages), ". Took %.1f s: %.1f preparing, %.1f capturing, %.1f in scsynth",
                      (now - timelineRenderArmedAt) / 1000.0,
                      (timelineRenderCaptureAt - timelineRenderArmedAt) / 1000.0,
                      (timelineRenderScsynthAt - timelineRenderCaptureAt) / 1000.0,
                      (now - timelineRenderScsynthAt) / 1000.0);
        message += stages;
    }
    finishTimelineRender(true, message);
}

void ofxOceanodeSuperColliderController::setTimelineRenderStereoMix(bool forRender){
    // The controller's StereoMix is a monitoring choice, and it lives in the
    // output synth every file is rendered through: left alone, a render of
    // the project's channels would be that stereo mix in the first two and
    // silence in the rest. So a render sets it itself -- off for the
    // channels as they are, on over all of them for the stereo downmix --
    // and puts the controller's back afterwards.
    if(forRender == timelineRenderStereoMixApplied) return;
    timelineRenderStereoMixApplied = forRender;
    const bool mix = forRender ? timelineRenderRun.stereoDownmix : stereomix;
    const int size = forRender && timelineRenderRun.stereoDownmix ? timelineRenderRun.channels : stereomixSize;
    for(auto server : outputServers){
        if(server == nullptr) continue;
        server->setStereoMix(mix);
        server->setStereoMixSize(size);
    }
}

void ofxOceanodeSuperColliderController::setTimelineRenderUnthrottled(bool unthrottled){
    if(unthrottled == timelineRenderUnthrottled) return;
    timelineRenderUnthrottled = unthrottled;
    if(unthrottled){
        // The frame-stepped clock advances 1 / target rate per frame, and
        // the target stays what it was: only the wait for it is lifted.
        timelineRenderSavedFrameRate = ofGetTargetFrameRate();
        ofSetFrameRate(0);
        ofSetVerticalSync(false);
    }else{
        if(timelineRenderSavedFrameRate > 0.0f) ofSetFrameRate((int)std::lround(timelineRenderSavedFrameRate));
#ifdef OFXOCEANODE_APP_CONFIG_HAS_VSYNC
        ofSetVerticalSync(ofxOceanodeAppConfig::getVerticalSync());
#else
        ofSetVerticalSync(true);
#endif
    }
}

void ofxOceanodeSuperColliderController::finishTimelineRender(bool ok, const std::string& message){
    nrtSourceLabels = timelineRenderSavedSourceLabels;
    nrtRecordStems = timelineRenderSavedRecordStems;
    nrtServerMasters = timelineRenderSavedServerMasters;
    nrtRemoveDC = timelineRenderSavedRemoveDC;
    nrtDuration = timelineRenderSavedDuration;
#if SC_HAS_TIMELINE_RENDER
    if(ofxOceanodeTimelineRender::host().suspendLoops) ofxOceanodeTimelineRender::host().suspendLoops(false);
#endif
    setTimelineRenderStereoMix(false);
    setTimelineRenderUnthrottled(false);
    timelineRenderState = TimelineRenderState::Idle;
    timelineRenderMessage = message;
    timelineRenderFailed = !ok;
    timelineRenderWindowOpen = true;
    if(ok) ofLogNotice("ofxOceanodeSuperColliderController") << "Render Audio: " << message;
    else ofLogWarning("ofxOceanodeSuperColliderController") << "Render Audio: " << message;
}

void ofxOceanodeSuperColliderController::cancelTimelineRender(){
    if(timelineRenderState == TimelineRenderState::Arming){
        disarmNRTRecording();
        finishTimelineRender(false, "Cancelled");
    }else if(timelineRenderState == TimelineRenderState::Capturing){
        endNRTRecording(true);
        finishTimelineRender(false, "Cancelled");
    }
}

void ofxOceanodeSuperColliderController::drawTimelineRenderWindow(){
#if SC_HAS_TIMELINE_RENDER
    if(!timelineRenderWindowOpen) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 30.0f, 0.0f), ImGuiCond_Appearing);
    if(!ImGui::Begin("Render Audio##scTimelineRender", &timelineRenderWindowOpen,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::End();
        return;
    }
    const ImVec4 warn(1.0f, 0.75f, 0.3f, 1.0f);
    auto& s = timelineRender;
    const bool idle = timelineRenderState == TimelineRenderState::Idle;
    const auto& shown = idle ? s : timelineRenderRun;
    ImGui::Text("Timeline: %s", shown.timelineName.empty() ? "(main)" : shown.timelineName.c_str());

    if(idle){
        const double bpb = std::max(0.25, s.beatsPerBar);
        float inBar = (float)(s.inBeat / bpb + 1.0);
        float outBar = (float)(s.outBeat / bpb + 1.0);
        ImGui::PushItemWidth(em * 8.0f);
        if(ImGui::InputFloat("In (bar)", &inBar, 1.0f, 4.0f, "%.2f"))
            s.inBeat = std::max(0.0, ((double)inBar - 1.0) * bpb);
        ImGui::SameLine();
        if(ImGui::InputFloat("Out (bar)", &outBar, 1.0f, 4.0f, "%.2f"))
            s.outBeat = std::max(0.0, ((double)outBar - 1.0) * bpb);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Filled from the timeline's loop range. The tail runs past Out\n"
                              "for releases and reverbs (see Stop at Out).");
        ImGui::InputFloat("Tail (s)", &s.tailSeconds, 0.5f, 2.0f, "%.1f");
        s.tailSeconds = std::max(0.0f, std::min(120.0f, s.tailSeconds));
        ImGui::SameLine();
        {
            // The project's width unless fewer are asked for
            const int projectChannels = maxNRTChannels();
            if(s.channelsFollowProject) s.channels = projectChannels;
            if(ImGui::InputInt("Channels", &s.channels)) s.channelsFollowProject = s.channels >= projectChannels;
            s.channels = std::max(1, std::min(s.channels, projectChannels));
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("How many of the project's %d output channels are rendered,\n"
                                  "from the first. All of them unless set to fewer.", projectChannels);
        }
        ImGui::PopItemWidth();
        if(s.channels > 2){
            ImGui::Checkbox("Stereo downmix", &s.stereoDownmix);
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("The master and every stem as a stereo file: the %d channels spread from\n"
                                  "left to right, as the controller's StereoMix does over that many.\n"
                                  "Off: the channels as they are. Either way the render does not follow\n"
                                  "the controller's own StereoMix, which is for listening.", s.channels);
        }
        const double secondsPerBeat = 60.0 / std::max(1.0f, s.bpm);
        ImGui::TextDisabled("%s to %s at %.1f BPM (a tempo curve is followed as it plays)",
                            clockText(s.inBeat * secondsPerBeat).c_str(),
                            clockText(s.outBeat * secondsPerBeat).c_str(), s.bpm);

        std::array<char, 1024> pathBuffer{};
        std::strncpy(pathBuffer.data(), s.path.c_str(), pathBuffer.size() - 1);
        ImGui::SetNextItemWidth(em * 22.0f);
        if(ImGui::InputText("##renderPath", pathBuffer.data(), pathBuffer.size())) s.path = pathBuffer.data();
        ImGui::SameLine();
        if(ImGui::Button("Choose...")){
            ofFileDialogResult result = ofSystemSaveDialog(ofFilePath::getFileName(s.path), "Render audio as");
            if(result.bSuccess){
                s.path = result.getPath();
                if(ofToLower(ofFilePath::getFileExt(s.path)) != "wav") s.path += ".wav";
            }
        }
        ImGui::Checkbox("Stop at Out", &s.stopAtOut);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("On: the transport stops at Out and the tail is only releases and\n"
                              "reverbs ringing out. Off: the project plays on through the tail.");
        ImGui::SameLine();
        ImGui::Checkbox("Remove DC", &s.removeDC);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("A 3.5 Hz DC blocker over the render (LeakDC-style)");

#ifdef OFXOCEANODE_HAS_TIMELINE_RENDER_SEEK
        ImGui::Checkbox("From the start of the project", &s.fromStart);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("On: the project plays from bar 1, so everything reaches In as it would\n"
                              "playing; a late In takes as long to get to. Off: it plays from a pre-roll\n"
                              "before In, much quicker, but what was set or started before the pre-roll\n"
                              "(a held note, a free LFO's phase, a long reverb) is not in the render.");
        if(!s.fromStart){
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 7.0f);
            ImGui::InputFloat("Pre-roll (bars)", &s.prerollBars, 1.0f, 4.0f, "%.1f");
            s.prerollBars = std::max(0.0f, std::min(999.0f, s.prerollBars));
        }
#endif
        // Stems: one Source per server that has any (every connected input
        // of a mixer or an Output), the lists as in SC NRT Recorder.
        {
            const uint64_t nowMs = ofGetElapsedTimeMillis();
            if(timelineRenderSourceNames.size() != outputServers.size() || nowMs - timelineRenderSourcesAt > 250){
                timelineRenderSourcesAt = nowMs;
                timelineRenderSourceNames.resize(outputServers.size());
                for(std::size_t i = 0; i < outputServers.size(); i++)
                    timelineRenderSourceNames[i] = getNRTSourceNames((int)i);
            }
            s.stemSources.resize(outputServers.size());
        }
        bool anyStems = false, missingStems = false;
        for(std::size_t i = 0; i < outputServers.size(); i++){
            const auto& names = timelineRenderSourceNames[i];
            std::string& chosen = s.stemSources[i];
            if(chosen.empty()) chosen = "None";
            const bool known = std::find(names.begin(), names.end(), chosen) != names.end();
            if(names.size() <= 1 && chosen == "None") continue;   // nothing to pick on this server
            const std::string label = outputServers.size() > 1 ? "Stems (server " + ofToString((int)i) + ")" : std::string("Stems");
            ImGui::SetNextItemWidth(em * 16.0f);
            if(ImGui::BeginCombo(label.c_str(), known ? chosen.c_str() : (chosen + " (missing)").c_str())){
                for(const auto& name : names){
                    if(ImGui::Selectable(name.c_str(), name == chosen)) chosen = name;
                }
                ImGui::EndCombo();
            }
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Also render the inputs of a mixer or an Output each to a file of its own,\n"
                                  "cut to In..Out like the master and written beside it as <name>_<stem>.wav.\n"
                                  "Stems are taken before the mixer's faders, so they do not add up to the master.");
            if(chosen != "None"){
                anyStems = true;
                if(!known) missingStems = true;
            }
        }
        if(anyStems){
            ImGui::SameLine();
            ImGui::Checkbox("With Master", &s.withMaster);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: only the stems are written");
            if(missingStems)
                ImGui::TextColored(warn, "A chosen stem source is not in the patch any more: pick another.");
        }
        ImGui::Checkbox("Capture as fast as possible", &s.fastCapture);
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("On: frames are not held to the display or the frame rate while capturing\n"
                              "(each still steps the clock by one frame), so the capture runs as fast as\n"
                              "the app can update and draw. Off: at the app's frame rate, as it plays.\n"
                              "Turn it off if a node that times things by the wall clock renders differently.");
        const bool writesMaster = !anyStems || s.withMaster;
        if(writesMaster && !s.path.empty() && ofFile::doesFileExist(s.path, false))
            ImGui::TextColored(warn, "The file exists and will be replaced.");
        if(anyStems)
            ImGui::TextColored(warn, "Stem files of the same names beside it are replaced.");
        ImGui::TextDisabled("Offline, frame by frame, then rendered by scsynth. Every track is\n"
                            "rendered, heard or not. 32-bit float WAV, the master after the\n"
                            "master volume%s", anyStems ? ", the stems before their mixer's faders." : ".");
        bool blocked = missingStems;
        if(!s.onGlobalClock){
            ImGui::TextColored(warn, "This timeline runs on a clock of its own (Free, or placed on\n"
                                     "another timeline). Render from a timeline on the global transport.");
            blocked = true;
        }
        if(mute){
            ImGui::TextColored(warn, "Master Mute is on: the render would be silent.");
            blocked = true;
        }else if(volume < 0.999f){
            ImGui::TextColored(warn, "Master volume is at %d%%: the render follows it.", (int)std::lround(volume * 100.0f));
        }
        if(s.outBeat <= s.inBeat + 1e-6){
            ImGui::TextColored(warn, "Out must come after In.");
            blocked = true;
        }
        const bool busy = isNRTBusy();
        if(busy) ImGui::TextColored(warn, "Another offline capture, render or bake is running.");
        ImGui::BeginDisabled(blocked || busy || s.path.empty());
        if(ImGui::Button("Render")) startTimelineRender();
        ImGui::EndDisabled();
    }else{
        const double total = std::max(1e-6, timelineRenderRun.outBeat - timelineRenderStartBeat);
        float fraction = 0.0f;
        std::string stage;
        if(timelineRenderState == TimelineRenderState::Arming){
            stage = "Preparing the patch...";
        }else if(timelineRenderState == TimelineRenderState::Capturing){
            const double beat = ofxOceanodeTimelineRender::host().globalBeat
                ? ofxOceanodeTimelineRender::host().globalBeat() : 0.0;
            const double bpb = std::max(0.25, timelineRenderRun.beatsPerBar);
            fraction = (float)std::min(1.0, std::max(0.0, (beat - timelineRenderStartBeat) / total));
            char text[96];
            if(timelineRenderOutTime < 0.0)
                std::snprintf(text, sizeof(text), "Capturing: bar %.1f of %.1f%s", beat / bpb + 1.0,
                              timelineRenderRun.outBeat / bpb + 1.0, timelineRenderInTime < 0.0 ? " (before In)" : "");
            else std::snprintf(text, sizeof(text), "Capturing the tail");
            stage = text;
        }else{
            stage = "Rendering with scsynth...";
            fraction = std::max(0.0f, getNRTRenderProgress());
        }
        ImGui::TextUnformatted(stage.c_str());
        ImGui::ProgressBar(fraction, ImVec2(em * 26.0f, 0.0f));
        if(timelineRenderState != TimelineRenderState::Rendering && ImGui::Button("Cancel")) cancelTimelineRender();
    }

    if(!timelineRenderMessage.empty()){
        ImGui::Separator();
        if(timelineRenderFailed) ImGui::TextColored(warn, "%s", timelineRenderMessage.c_str());
        else ImGui::TextWrapped("%s", timelineRenderMessage.c_str());
#ifdef TARGET_OSX
        if(!timelineRenderFailed && idle && !timelineRenderShowPath.empty() &&
           ofFile::doesFileExist(timelineRenderShowPath, false) && ImGui::Button("Show in Finder")){
            std::string quoted = "'";
            for(char c : timelineRenderShowPath){
                if(c == '\'') quoted += "'\\''";
                else quoted += c;
            }
            quoted += "'";
            ofSystem("open -R " + quoted);
        }
#endif
    }
    ImGui::End();
#endif
}
