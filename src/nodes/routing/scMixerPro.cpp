//
//  scMixerPro.cpp
//  ofxOceanodeSuperCollider
//
//  See scMixerPro.h for the design.
//

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "scMixerPro.h"
#include "../effects/scVST.h"
#include "../../audio/scSynthControlBatch.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeNode.h"
#if OFXOCEANODESC_HAS_TIMELINE
#include "ofxOceanodeTimeline.h"
#endif
#include "ofxOceanodeNodeMacro.h"
#include "imgui_internal.h"
#include "ofxOceanodeConnection.h"
#include "ofxSuperCollider.h"
#include "../../timing/scSchedulingCompat.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <set>

namespace {
const char* kBandNames[scEQEditor::NUM_BANDS] = {"Lo", "LoMid", "Mid", "HiMid", "Hi"};
const float kBandFreq[scEQEditor::NUM_BANDS]  = {80.0f, 250.0f, 1000.0f, 4000.0f, 12000.0f};
constexpr float kTrackMaxGain = 4.0f; // +12.04 dB

const ofColor kTrackPalette[] = {
    ofColor(214, 92, 92),  ofColor(222, 150, 70), ofColor(214, 196, 84), ofColor(120, 190, 96),
    ofColor(80, 182, 160), ofColor(84, 150, 214), ofColor(132, 116, 214), ofColor(196, 104, 186)
};

ImU32 toU32(const ofColor& c, int alpha = 255) { return IM_COL32(c.r, c.g, c.b, alpha); }

// Echo note values, in beats (as GrainBox's echo)
struct NoteValue { float beats; const char* name; };
const NoteValue kNotes[] = {
    {1.0f / 16.0f, "64th"},  {1.0f / 12.0f, "32ndT"}, {1.0f / 8.0f, "32nd"},  {1.0f / 6.0f, "16thT"},
    {3.0f / 16.0f, "32ndD"}, {1.0f / 4.0f,  "16th"},  {1.0f / 3.0f, "8thT"},  {3.0f / 8.0f, "16thD"},
    {1.0f / 2.0f,  "8th"},   {2.0f / 3.0f,  "4thT"},  {3.0f / 4.0f, "8thD"},  {1.0f,        "4th"},
    {4.0f / 3.0f,  "halfT"}, {1.5f,         "4thD"},  {2.0f,        "half"},  {8.0f / 3.0f, "1 barT"},
    {3.0f,         "halfD"}, {4.0f,         "1 bar"}, {6.0f,        "1 barD"}, {8.0f,       "2 bars"},
    {16.0f,        "4 bars"}
};
constexpr int kNoteCount = (int)(sizeof(kNotes) / sizeof(kNotes[0]));
int nearestNote(float beats) {
    int best = 0; float bd = 1e9f;
    const float lb = std::log(std::max(1e-4f, beats));
    for(int i = 0; i < kNoteCount; i++) {
        const float d = std::abs(std::log(kNotes[i].beats) - lb);
        if(d < bd) { bd = d; best = i; }
    }
    return best;
}

// Button colours for a state: hovering / pressing only brightens the state's
// own colour, so an "on" button doesn't look "off" under the mouse
void pushButtonColours(const ImVec4& c) {
    auto lighter = [&](float k) {
        return ImVec4(std::min(1.0f, c.x + (1.0f - c.x) * k), std::min(1.0f, c.y + (1.0f - c.y) * k),
                      std::min(1.0f, c.z + (1.0f - c.z) * k), c.w);
    };
    ImGui::PushStyleColor(ImGuiCol_Button, c);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, lighter(0.15f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, lighter(0.30f));
}
}

// ════════════════════════════════════════════════════════════════════════════
// Construction
// ════════════════════════════════════════════════════════════════════════════

scMixerPro::scMixerPro(std::vector<serverManager*> _servers)
: scNode("Mixer Pro")
, servers(std::move(_servers))
{}

scMixerPro::~scMixerPro() {
    scScheduling::unregisterOwner(this);
    nodeListeners.unsubscribeAll();
    for(Track* tr : allStrips()) {
        tr->listeners.unsubscribeAll();
        destroyRuntime(*tr, true);
    }
    // The master sections too: deleting the node does not go through free(),
    // and they kept running (into a bus handed to someone else) for the session
    std::vector<ofxSCServer*> masters;
    for(auto& [server, state] : serverStates) masters.push_back(server);
    for(auto* server : masters) destroyMaster(server, true);
}

void scMixerPro::setup() {
    description = "Multichannel, multi-server mixer: each track runs on its own server, one output per server. "
                  "Dockable mixer window with VU / peak, fader, balance, mute / solo; per strip HP, EQ, DC, compressor, "
                  "saturation, echo and reverb; aux sends to return strips; master HP, EQ, maximizer and limiter "
                  "(every effect costs nothing until switched on).";

    addSeparator("Setup", ofColor(150, 180, 210));
    addParameter(showWindow.set("Show", false));
    addParameter(numChannels.set("N Chan", 2, 1, MAX_CHANNELS));
    addParameter(numTracks.set("Num Inputs", 4, 1, MAX_TRACKS));
    addParameter(showFaders.set("Show Faders", false));
    addSeparator("Mix Control", ofColor(180, 170, 210));
    addParameter(gainVec.set("Gain Vec", vector<float>(4, 1.0f), vector<float>(1, 0.0f), vector<float>(1, 2.0f)));
    addParameter(balanceVec.set("Balance Vec", vector<float>(4, 0.0f), vector<float>(1, -1.0f), vector<float>(1, 1.0f)));
    addParameter(masterLevel.set("Master Level", vector<float>(1, 1.0f), vector<float>(1, 0.0f), vector<float>(1, 2.0f)));

    masterVuOut.set("Master VU", vector<float>(2, 0.0f), vector<float>(1, 0.0f), vector<float>(1, 2.0f));
    addOutputAction(masterVuOut.getEscapedName(), masterVuOut);
    addInspectorParameter(vuAttack.set("VU Attack", 10.0f, 1.0f, 100.0f));
    addInspectorParameter(vuRelease.set("VU Release", 300.0f, 10.0f, 2000.0f));
    // Off: each strip runs on the server it names (unchanged). On, with every
    // strip on one server: the strips run on whichever server builds this
    // node's graph, so a MacroMixer can start a source holding it on a free
    // server. Connect the output of the strips' server (Out S1 when they are
    // on S1).
    addInspectorParameter(followGraphServer.set("Follow Graph Server", false));
    nodeListeners.push(followGraphServer.newListener([this](bool&) { resetFollow(); }));
    // On (default; off keeps a muted strip's sources running): the synths
    // that only feed strips silenced by mute or solo are paused on the server
    // to save CPU, Pause Delay seconds after the strip goes silent (so tails
    // end), and resume the moment it is heard again. Paused synths stand
    // still: free-running LFOs and long tails continue from where they were.
    addInspectorParameter(pauseMuted.set("Mute Pauses Sources", true));
    addInspectorParameter(pauseDelay.set("Pause Delay", 2.0f, 0.0f, 30.0f));
    nodeListeners.push(pauseMuted.newListener([this](bool&) { sentNeedsSource.clear(); }));
    nodeListeners.push(pauseDelay.newListener([this](float& seconds) {
        for(auto* manager : servers) if(manager) manager->setSuspendDelay(seconds);
    }));
    currentChannels = numChannels.get();

    addSeparator("Outputs", ofColor(150, 200, 170));
    for(int i = 0; i < (int)servers.size(); i++) scNode::addOutput("Out S" + ofToString(i + 1));

    addSeparator("Inputs", ofColor(210, 175, 135));
    setTrackCount(numTracks.get());

    nodeListeners.push(numTracks.newListener([this](int& n) {
        if(rebuildingTracks) return;
        pendingTrackCount = ofClamp(n, 1, MAX_TRACKS);
    }));
    nodeListeners.push(numChannels.newListener([this](int& n) {
        setChannelCount(ofClamp(n, 1, MAX_CHANNELS));
    }));
    // As the PolyMixer: Gain Vec is an independent per-track multiplier of the
    // faders (index t; a missing entry is 1)...
    nodeListeners.push(gainVec.newListener([this](vector<float>&) {
        for(auto& tr : tracks) sendLevel(*tr);
    }));
    // ...and Balance Vec sets each track's balance (index t; not synced back
    // when a balance knob moves)
    nodeListeners.push(balanceVec.newListener([this](vector<float>& v) {
        for(size_t t = 0; t < tracks.size() && t < v.size(); t++) {
            const float b = ofClamp(v[t], -1.0f, 1.0f);
            if(tracks[t]->balance.get() != b) tracks[t]->balance.set(b);
        }
    }));
    nodeListeners.push(masterLevel.newListener([this](vector<float>&) {
        for(Track* tr : allStrips()) sendMasterLevel(*tr);
    }));
    // The checkbox can be changed from inside ofxOceanodeNodeGui::constructGui().
    // Adding/removing parameters there invalidates the vectors that constructGui
    // is currently traversing, so apply the structural change on the next update.
    nodeListeners.push(showFaders.newListener([this](bool&) { pendingFaderUpdate = true; }));
    auto vuTimes = [this](float&) {
        for(Track* tr : allStrips()) if(tr->synth) {
            tr->synth->set("vuAttackTime", vuAttack.get());
            tr->synth->set("vuReleaseTime", vuRelease.get());
        }
        for(auto& [server, state] : serverStates) if(state.master.out) {
            state.master.out->set("vuAttackTime", vuAttack.get());
            state.master.out->set("vuReleaseTime", vuRelease.get());
        }
    };
    nodeListeners.push(vuAttack.newListener(vuTimes));
    nodeListeners.push(vuRelease.newListener(vuTimes));

    // Master section (window controls, publishable like the strips')
    mHp.set("Master HP", false);
    mHpFreq.set("Master HP Freq", 30.0f, 10.0f, 1000.0f);
    mHp24.set("Master HP 24dB", true);
    mEq.set("Master EQ", false);
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        const std::string prefix = std::string("Master EQ ") + kBandNames[b];
        const bool shelf = scEQEditor::isShelf(b);
        mEqFreq[b].set(prefix + " Freq", kBandFreq[b], scEQEditor::FREQ_MIN, scEQEditor::FREQ_MAX);
        mEqGain[b].set(prefix + " Gain", 0.0f, -24.0f, 24.0f);
        mEqShape[b].set(prefix + (shelf ? " Slope" : " Q"), 1.0f, 0.1f, shelf ? 4.0f : 20.0f);
    }
    mMax.set("Master Max", false);
    mMaxDrive.set("Master Max Drive", 3.0f, 0.0f, 24.0f);
    mMaxCeiling.set("Master Max Ceiling", -0.3f, -12.0f, 0.0f);
    mMaxCharacter.set("Master Max Character", 4.0f, 0.0f, 10.0f);
    mMaxIsp.set("Master Max ISP", true);
    mLim.set("Master Lim", false);
    mLimCeiling.set("Master Lim Ceiling", -0.3f, -24.0f, 0.0f);
    for(auto* q : {&mHp, &mEq, &mMax, &mLim})
        nodeListeners.push(q->newListener([this](bool&) { updateMasterAll(); }));
    auto masterSend = [this](int k) {
        for(auto& [server, state] : serverStates) if(state.active) sendMasterStage(server, k);
    };
    nodeListeners.push(mHp24.newListener([masterSend](bool&) { masterSend(MST_HP); }));
    nodeListeners.push(mHpFreq.newListener([masterSend](float&) { masterSend(MST_HP); }));
    nodeListeners.push(mMaxIsp.newListener([masterSend](bool&) { masterSend(MST_MAX); }));
    for(auto* q : {&mMaxDrive, &mMaxCeiling, &mMaxCharacter})
        nodeListeners.push(q->newListener([masterSend](float&) { masterSend(MST_MAX); }));
    nodeListeners.push(mLimCeiling.newListener([masterSend](float&) { masterSend(MST_LIM); }));
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
        for(auto* q : {&mEqFreq[b], &mEqGain[b], &mEqShape[b]})
            nodeListeners.push(q->newListener([this, masterSend](float&) { mEqCurveDirty = true; masterSend(MST_EQ); }));
    for(auto* q : {&mHp, &mHp24, &mEq, &mMax, &mMaxIsp, &mLim}) addAction(q->getEscapedName(), *q);
    for(auto* q : {&mHpFreq, &mMaxDrive, &mMaxCeiling, &mMaxCharacter, &mLimCeiling}) addAction(q->getEscapedName(), *q);
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++)
        for(auto* q : {&mEqFreq[b], &mEqGain[b], &mEqShape[b]}) addAction(q->getEscapedName(), *q);

    requireSynthdefs();
}

void scMixerPro::requireSynthdefs() {
    // Like BeatRepeat Pro: find the compiled folder anywhere under the
    // SynthDefs directory, else next to the addon's source.
    std::filesystem::path folder;
    const std::string expected = "mixerProTrack2.scsyndef";
    try {
        const std::filesystem::path dataRoot = ofToDataPath(SYNTHDEF_DIRECTORY, true);
        if(std::filesystem::exists(dataRoot)) {
            for(const auto& entry : std::filesystem::recursive_directory_iterator(
                    dataRoot, std::filesystem::directory_options::skip_permission_denied)) {
                if(entry.is_regular_file() && entry.path().filename() == expected) {
                    folder = entry.path().parent_path();
                    break;
                }
            }
        }
        if(folder.empty()) {
            const std::filesystem::path bundled = std::filesystem::path(__FILE__).parent_path()
                .parent_path().parent_path().parent_path() / "synthdefs/Defaults/MixerPro/CompiledSynthdefs/mixerpro";
            if(std::filesystem::exists(bundled / expected)) folder = bundled;
        }
    } catch(const std::exception& error) {
        ofLogWarning("scMixerPro") << "SynthDef search failed: " << error.what();
    }
    if(folder.empty()) {
        ofLogError("scMixerPro") << "SC Mixer Pro SynthDefs (mixerProTrackN) were not found: "
                                 << "run mixerpro.scd and copy CompiledSynthdefs/mixerpro into "
                                 << SYNTHDEF_DIRECTORY;
        return;
    }
    for(auto* manager : servers) if(manager) manager->requireSynthdefFolder(folder.string());
}

// ════════════════════════════════════════════════════════════════════════════
// Servers
// ════════════════════════════════════════════════════════════════════════════

int scMixerPro::rawServerIndexOf(ofxSCServer* server) const {
    for(int i = 0; i < (int)servers.size(); i++)
        if(servers[i] && servers[i]->getServer() == server) return i;
    return -1;
}

ofxSCServer* scMixerPro::rawServerAt(int index) const {
    if(index < 0 || index >= (int)servers.size() || !servers[index]) return nullptr;
    return servers[index]->getServer();
}

int scMixerPro::serverIndexOf(ofxSCServer* server) const {
    // Following: the server running the strips stands for their home index;
    // any other server gets an index no strip names (servers.size()), so its
    // walk follows none of their inputs and it builds none of them.
    const int home = followHome();
    if(server && followServer && home >= 0) return server == followServer ? home : (int)servers.size();
    return rawServerIndexOf(server);
}

ofxSCServer* scMixerPro::serverAt(int index) const {
    const int home = followHome();
    if(followServer && home >= 0 && index == home) return followServer;
    return rawServerAt(index);
}

int scMixerPro::followHome() const {
    if(!followGraphServer.get()) return -1;
    int home = -1;
    const auto same = [&home](int server) {
        if(home < 0) home = server;
        return server == home;
    };
    for(const auto& tr : tracks) if(!same(tr->server)) return -1;
    for(const auto& b : buses) if(!same(b->server)) return -1;
    for(const auto& r : returns) if(!same(r->server)) return -1;
    return std::max(0, home);
}

void scMixerPro::noteFollowWalk(ofxSCServer* server) {
    if(followServer || !server || rawServerIndexOf(server) < 0 || followHome() < 0) return;
    // Strips already running somewhere (the switch was just turned on) stay
    // there: that server takes them.
    for(Track* tr : allStrips()) if(tr->liveServer) { followServer = tr->liveServer; return; }
    followServer = server;
    // Already part of this server's graph, without strips (another server
    // ran them): they start now, as a strip moved to a running server does.
    auto state = serverStates.find(server);
    if(state == serverStates.end() || !state->second.active) return;   // createSynth starts them
    for(Track* tr : allStrips()) createRuntime(*tr, server);
    updateMaster(server);
    refreshTrackOutputs();
}

void scMixerPro::resetFollow() {
    ofxSCServer* previous = followServer;
    followServer = nullptr;
    if(previous) {
        for(Track* tr : allStrips()) if(tr->liveServer == previous) destroyRuntime(*tr, true);
        destroyMaster(previous, true);
    }
    // The strips go to the servers they name; a following mixer is taken
    // again by the next server whose walk reaches it.
    if(followHome() < 0)
        for(Track* tr : allStrips()) if(!tr->synth && isServerActive(tr->server)) createRuntime(*tr, serverAt(tr->server));
    for(auto& [server, state] : serverStates) if(state.active) updateMaster(server);
    refreshTrackOutputs();
    for(auto* manager : servers) if(manager) manager->requestRecomputeGraph();
}

bool scMixerPro::isServerActive(int index) const {
    ofxSCServer* server = serverAt(index);
    if(!server) return false;
    auto it = serverStates.find(server);
    return it != serverStates.end() && it->second.active;
}

// Same walk as scNode::appendOrderedNodes, restricted to the tracks of the
// server being built. Without a known server (never the case when called by
// serverManager) every input is followed, as any node does.
bool scMixerPro::appendOrderedNodes(vector<scNode*>& nodesList,
                                    map<scNode*, std::pair<int, vector<int>>>& visitedNodeChilds,
                                    vector<scNode*> parents) {
    noteFollowWalk(getGraphTraversalServer());
    const int k = serverIndexOf(getGraphTraversalServer());
    parents.push_back(this);
    for(size_t t = 0; t < tracks.size() && t < availableInputs.size(); t++) {
        if(k >= 0 && tracks[t]->server != k) continue;
        scNode* source = availableInputs[t]->getNodeRef();
        if(source == nullptr) continue;
        if(std::find(parents.begin(), parents.end(), source) != parents.end()) continue;
        source->appendOrderedNodes(nodesList, visitedNodeChilds, parents);
    }
    if(std::find(nodesList.begin(), nodesList.end(), this) == nodesList.end()) {
        nodesList.push_back(this);
        return true;
    }
    return false;
}

void scMixerPro::getConnections(std::map<nodePort, vector<scNode*>>& connections) {
    const int k = serverIndexOf(getGraphTraversalServer());
    for(size_t t = 0; t < tracks.size() && t < availableInputs.size(); t++) {
        if(k >= 0 && tracks[t]->server != k) continue;
        if(availableInputs[t]->getNodeRef() != nullptr)
            connections[*availableInputs[t]].push_back(this);
    }
}

// Re-evaluate the graph of every server: re-sending the outputs reaches the
// Outputs connected to them, each of which recomputes its own server.
void scMixerPro::refreshGraph() {
    if(holdGraphRefresh) return;   // reorderTracks refreshes once at the end
    for(auto& output : outputs) output = output;
}

// ════════════════════════════════════════════════════════════════════════════
// Tracks
// ════════════════════════════════════════════════════════════════════════════

void scMixerPro::setTrackCount(int count) {
    count = ofClamp(count, 1, MAX_TRACKS);
    if(count == (int)tracks.size()) return;
    rebuildingTracks = true;
    const bool removing = count < (int)tracks.size();
    while((int)tracks.size() < count) addTrack();
    while((int)tracks.size() > count) removeLastTrack();
    if(numTracks.get() != count) numTracks.set(count);
    // Both vectors follow the track count (as the PolyMixer)
    vector<float> g = gainVec.get();
    g.resize(tracks.size(), 1.0f);
    gainVec.setWithoutEventNotifications(g);
    vector<float> b = balanceVec.get();
    b.resize(tracks.size(), 0.0f);
    balanceVec.setWithoutEventNotifications(b);
    rebuildingTracks = false;
    if(removing) refreshGraph();
}

void scMixerPro::addTrack() {
    auto tr = std::make_unique<Track>();
    Track& t = *tr;
    t.index = (int)tracks.size();
    const std::string n = ofToString(t.index + 1);
    t.name = "Track " + n;
    t.color = kTrackPalette[t.index % (sizeof(kTrackPalette) / sizeof(kTrackPalette[0]))];
    t.server = std::max(0, followHome()); // Following: with the other strips.

    initStrip(t, n);

    tracks.push_back(std::move(tr));
    Track* tp = tracks.back().get();
    tp->inputBadge.setName("Input Colour Key " + n);
    addCustomRegion(tp->inputBadge, [tp]() {
        const float zoom = ofxOceanodeShared::getZoomLevel();
        const float rowH = ImGui::GetFrameHeight();
        const float side = std::max(6.0f * zoom, std::min(10.0f * zoom, rowH - 4.0f * zoom));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(side, rowH));
        const float y = p.y + (rowH - side) * 0.5f;
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(p.x, y), ImVec2(p.x + side, y + side), toU32(tp->color), 1.5f * zoom);
        ImGui::SameLine(0.0f, 3.0f * zoom);
    });
    scNode::addInput("In " + n);
    registerTrackActions(t);
    syncTrackInputNames();
    syncFaderNames();
    if(showFaders.get()) updateFaders();

    // A new track starts on server 1; create its synth if that server runs us
    if(isServerActive(t.server)) createRuntime(t, serverAt(t.server));
}

// Parameters and listeners shared by tracks and buses (n: name suffix)
void scMixerPro::initStrip(Track& t, const std::string& n) {
    t.level.set("Level " + n, 1.0f, 0.0f, kTrackMaxGain);
    t.levelKey = t.level.getEscapedName();
    t.faderBadge.setName("Fader Colour Key " + t.levelKey);
    t.balance.set("Balance " + n, 0.0f, -1.0f, 1.0f);
    t.mute.set("Mute " + n, false);
    t.solo.set("Solo " + n, false);
    t.eq.set("EQ " + n, false);
    t.dc.set("DC " + n, false);
    t.vuOut.set("VU " + n, vector<float>(currentChannels, 0.0f), vector<float>(1, 0.0f), vector<float>(1, 2.0f));
    t.scSource.set("SC Source " + n, 0, 0, MAX_TRACKS);
    t.scKeyTap.set("SC Key Tap " + n, 0, 0, 1);
    t.scStrength.set("SC Strength " + n, 1.0f, 0.0f, 1.0f);
    t.scAttack.set("SC Attack " + n, 10.0f, 0.1f, 500.0f);
    t.scRelease.set("SC Release " + n, 200.0f, 1.0f, 3000.0f);
    t.scThreshold.set("SC Threshold " + n, -18.0f, -60.0f, 0.0f);
    t.adaptMode.set("Adapt Mode " + n, 0, 0, 3);
    t.inChannels.set("In Ch " + n, 0, 0, MAX_CHANNELS);
    t.rotate.set("Rotate " + n, 0, 0, MAX_CHANNELS - 1);
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        const std::string prefix = "EQ " + n + " " + kBandNames[b];
        const bool shelf = scEQEditor::isShelf(b);
        t.eqFreq[b].set(prefix + " Freq", kBandFreq[b], scEQEditor::FREQ_MIN, scEQEditor::FREQ_MAX);
        t.eqGain[b].set(prefix + " Gain", 0.0f, -24.0f, 24.0f);
        t.eqShape[b].set(prefix + (shelf ? " Slope" : " Q"), 1.0f, shelf ? 0.1f : 0.1f, shelf ? 4.0f : 20.0f);
    }
    // Compressor (CompressorPro core) and reverb (SpaceMaster) inserts
    const std::string c = "Comp " + n, r = "Rvb " + n;
    t.comp.set(c, false);
    t.compThreshold.set(c + " Threshold", -18.0f, -60.0f, 0.0f);
    t.compRatio.set(c + " Ratio", 3.0f, 1.0f, 20.0f);
    t.compKnee.set(c + " Knee", 6.0f, 0.0f, 24.0f);
    t.compAttack.set(c + " Attack", 10.0f, 0.1f, 200.0f);
    t.compRelease.set(c + " Release", 150.0f, 5.0f, 2000.0f);
    t.compMakeup.set(c + " Makeup", 0.0f, -12.0f, 24.0f);
    t.compAuto.set(c + " Auto Makeup", false);
    t.compRms.set(c + " RMS", 0.0f, 0.0f, 1.0f);
    t.compHpf.set(c + " SC HPF", 20.0f, 20.0f, 1000.0f);
    t.compMix.set(c + " Mix", 1.0f, 0.0f, 1.0f);
    t.rvb.set(r, false);
    t.rvbMix.set(r + " Mix", 0.25f, 0.0f, 1.0f);
    t.rvbDecay.set(r + " Decay", 2.5f, 0.1f, 30.0f);
    t.rvbSize.set(r + " Size", 30.0f, 0.0f, 60.0f);
    t.rvbPredelay.set(r + " Predelay", 20.0f, 0.0f, 500.0f);
    t.rvbPosition.set(r + " Late", 0.8f, 0.0f, 1.0f);
    t.rvbSpread.set(r + " Spread", 0.15f, -1.0f, 1.0f);
    t.rvbLowpass.set(r + " Lowpass", 10000.0f, 200.0f, 20000.0f);
    t.rvbHighDamp.set(r + " Hi Damp", 6.0f, 0.0f, 24.0f);
    t.rvbLowDamp.set(r + " Lo Damp", 0.0f, 0.0f, 24.0f);
    t.rvbModFreq.set(r + " Mod Rate", 0.2f, 0.01f, 10.0f);
    t.rvbSpin.set(r + " Spin", 1.0f, 0.0f, 20.0f);
    t.rvbWander.set(r + " Wander", 0.25f, 0.0f, 20.0f);
    const std::string h = "HP " + n, sa = "Sat " + n, e = "Echo " + n;
    t.hp.set(h, false);
    t.hpFreq.set(h + " Freq", 80.0f, 10.0f, 1000.0f);
    t.hp24.set(h + " 24dB", false);
    t.sat.set(sa, false);
    t.satDrive.set(sa + " Drive", 6.0f, 0.0f, 36.0f);
    t.satBias.set(sa + " Warmth", 0.0f, 0.0f, 1.0f);
    t.satTone.set(sa + " Tone", 20000.0f, 500.0f, 20000.0f);
    t.satOutput.set(sa + " Output", 0.0f, -24.0f, 24.0f);
    t.satAuto.set(sa + " Auto Gain", true);
    t.satMix.set(sa + " Mix", 1.0f, 0.0f, 1.0f);
    t.echo.set(e, false);
    t.echoTime.set(e + " Delay", 0.375f, 0.005f, 4.0f);
    t.echoBeats.set(e + " Beats", true);
    t.echoBeatVal.set(e + " Delay Beats", 0.75f, 1.0f / 16.0f, 16.0f);
    t.echoFeed.set(e + " Feed", 0.45f, 0.0f, 0.98f);
    t.echoCutoff.set(e + " Cutoff", 96.0f, 12.0f, 130.0f);
    t.echoResonance.set(e + " Resonance", 0.1f, 0.0f, 0.9f);
    t.echoFilter.set(e + " Filter", 0, 0, 3);
    t.echoPingPong.set(e + " Ping Pong", 0.0f, 0.0f, 1.0f);
    t.echoPingPongMode.set(e + " Ping Pong Mode", 0, 0, 5);
    // A return is a wet effect: its echo and reverb start fully wet
    t.echoMix.set(e + " Mix", t.isReturn ? 1.0f : 0.35f, 0.0f, 1.0f);
    if(t.isReturn) t.rvbMix.set(1.0f);
    const std::string wd = "Wide " + n;
    t.wide.set(wd, false);
    t.wideWidth.set(wd + " Width", 1.0f, 0.0f, 2.0f);
    t.wideDiffuse.set(wd + " Diffuse", 0.0f, 0.0f, 1.0f);
    t.wideBassMono.set(wd + " Bass Mono", false);
    t.wideBassFreq.set(wd + " Bass Freq", 150.0f, 40.0f, 500.0f);
    for(int k = 0; k < MAX_RETURNS; k++) {
        const std::string sn = "Send " + n + " Aux" + ofToString(k + 1);
        t.sendLevel[k].set(sn, 0.0f, 0.0f, 1.0f);
        t.sendPre[k].set(sn + " Pre", false);
    }
    t.muteGate.set("Mute Gate " + n, 0.0f, 0.0f, 1.0f);
    t.vu.assign(currentChannels, 0.0f);
    t.peak.assign(currentChannels, 0.0f);
    t.peakAge.assign(currentChannels, 0.0f);

    Track* tp = &t;
    t.output.set("Out " + n, 0, 0, MAX_BUSES);
    t.listeners.push(t.output.newListener([this](int&) { refreshTrackOutputs(); }));
    t.listeners.push(t.level.newListener([this, tp](float&) { sendLevel(*tp); }));
    t.listeners.push(t.balance.newListener([tp](float& v) {
        if(tp->synth) tp->synth->set("balance", ofClamp(v, -1.0f, 1.0f));
    }));
    t.listeners.push(t.mute.newListener([this](bool&) { updateMutes(); }));
    // (A value the timeline already sent timestamped is not sent again.)
    t.listeners.push(t.muteGate.newListener([tp](float& v) {
        if(scScheduling::isBackendSendSuppressed() || !tp->synth) return;
        tp->synth->set("mgate", ofClamp(v, 0.0f, 1.0f));
    }));
    t.listeners.push(t.solo.newListener([this](bool&) { updateMutes(); }));
    t.listeners.push(t.eq.newListener([this, tp](bool&) { updateInsert(*tp); }));
    t.listeners.push(t.dc.newListener([this, tp](bool&) { updateInsert(*tp); }));
    // Source changes are routed by update(); the shape goes straight out
    auto onShape = [this, tp](float&) { sendSidechainShape(*tp); };
    t.listeners.push(t.scStrength.newListener(onShape));
    t.listeners.push(t.scAttack.newListener(onShape));
    t.listeners.push(t.scRelease.newListener(onShape));
    t.listeners.push(t.scThreshold.newListener(onShape));
    auto onAdapt = [this, tp](int&) { updateAdapter(*tp); };
    t.listeners.push(t.adaptMode.newListener(onAdapt));
    t.listeners.push(t.inChannels.newListener(onAdapt));
    t.listeners.push(t.rotate.newListener(onAdapt));
    t.listeners.push(t.hp.newListener([this, tp](bool&) { updateFx(*tp, FX_HP); }));
    t.listeners.push(t.comp.newListener([this, tp](bool&) { updateFx(*tp, FX_COMP); }));
    t.listeners.push(t.sat.newListener([this, tp](bool&) { updateFx(*tp, FX_SAT); }));
    t.listeners.push(t.echo.newListener([this, tp](bool&) { updateFx(*tp, FX_ECHO); }));
    t.listeners.push(t.rvb.newListener([this, tp](bool&) { updateFx(*tp, FX_RVB); }));
    t.listeners.push(t.wide.newListener([this, tp](bool&) { updateFx(*tp, FX_WIDE); }));
    t.listeners.push(t.wideBassMono.newListener([this, tp](bool&) { sendWide(*tp); }));
    for(auto* q : {&t.wideWidth, &t.wideDiffuse, &t.wideBassFreq})
        t.listeners.push(q->newListener([this, tp](float&) { sendWide(*tp); }));
    t.listeners.push(t.hp24.newListener([this, tp](bool&) { sendHP(*tp); }));
    t.listeners.push(t.hpFreq.newListener([this, tp](float&) { sendHP(*tp); }));
    t.listeners.push(t.satAuto.newListener([this, tp](bool&) { sendSat(*tp); }));
    for(auto* q : {&t.satDrive, &t.satBias, &t.satTone, &t.satOutput, &t.satMix})
        t.listeners.push(q->newListener([this, tp](float&) { sendSat(*tp); }));
    t.listeners.push(t.echoBeats.newListener([this, tp](bool&) { sendEcho(*tp); }));
    t.listeners.push(t.echoFilter.newListener([this, tp](int&) { sendEcho(*tp); }));
    t.listeners.push(t.echoPingPongMode.newListener([this, tp](int&) { sendEcho(*tp); }));
    for(auto* q : {&t.echoTime, &t.echoBeatVal, &t.echoFeed, &t.echoCutoff, &t.echoResonance, &t.echoPingPong, &t.echoMix})
        t.listeners.push(q->newListener([this, tp](float&) { sendEcho(*tp); }));
    for(int k = 0; k < MAX_RETURNS; k++) {
        t.listeners.push(t.sendLevel[k].newListener([this, tp](float&) { updateSends(*tp); }));
        t.listeners.push(t.sendPre[k].newListener([this, tp](bool&) { updateSends(*tp); }));
    }
    t.listeners.push(t.compAuto.newListener([this, tp](bool&) { sendComp(*tp); }));
    for(auto* q : {&t.compThreshold, &t.compRatio, &t.compKnee, &t.compAttack, &t.compRelease,
                   &t.compMakeup, &t.compRms, &t.compHpf, &t.compMix})
        t.listeners.push(q->newListener([this, tp](float&) { sendComp(*tp); }));
    for(auto* q : {&t.rvbMix, &t.rvbDecay, &t.rvbSize, &t.rvbPredelay, &t.rvbPosition, &t.rvbSpread,
                   &t.rvbLowpass, &t.rvbHighDamp, &t.rvbLowDamp, &t.rvbModFreq, &t.rvbSpin, &t.rvbWander})
        t.listeners.push(q->newListener([this, tp](float&) { sendRvb(*tp); }));
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        auto onBand = [this, tp](float&) { tp->eqCurveDirty = true; sendEQ(*tp); };
        t.listeners.push(t.eqFreq[b].newListener(onBand));
        t.listeners.push(t.eqGain[b].newListener(onBand));
        t.listeners.push(t.eqShape[b].newListener(onBand));
    }
}

void scMixerPro::removeLastTrack() {
    if(tracks.empty()) return;
    Track& t = *tracks.back();
    t.listeners.unsubscribeAll();
    destroyRuntime(t, true);
    unregisterTrackActions(t);
    if(selectedEqTrack == t.index) selectedEqTrack = -1;
    removeParameter(t.inputBadge.getEscapedName());
    scNode::removeInput((int)tracks.size() - 1);
    tracks.pop_back();
    reorderNodeParameters();
    updateMutes();
}

// Input parameter objects are renamed in place. Oceanode connections point to
// those objects, not to their names, so an already-wired track remains wired.
// A temporary pass also makes swaps ("Kick" <-> "Snare") collision-free.
int scMixerPro::claimStrip(const std::string& name, const ofColor& color) {
    // A Num Inputs change still waiting for update() first: applied later, it
    // could remove the strip claimed here.
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    int index = -1;
    const int count = std::min((int)tracks.size(), (int)inputs.size());
    for(int i = 0; i < count && index < 0; i++)
        if(inputs[i].get().getNodeRef() == nullptr) index = i;
    if(index < 0) {
        if((int)tracks.size() >= MAX_TRACKS) return -1;
        // At once, as a preset sets the count (not through Num Inputs' listener,
        // which waits for the next update).
        setTrackCount((int)tracks.size() + 1);
        index = (int)tracks.size() - 1;
    }
    // (A strip an FX track left: an ordinary strip again, at unity.)
    applyFxRole(*tracks[index], 0);
    setStripLook(index, name, color);
    return index;
}

ofxOceanodeAbstractParameter* scMixerPro::stripInput(int index) {
    if(index < 0 || index >= (int)inputs.size() || index >= (int)tracks.size()) return nullptr;
    auto& group = getParameterGroup();
    const std::string name = inputs[index].getName();
    if(!group.contains(name)) return nullptr;
    return dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(name));
}

int scMixerPro::stripOfInput(ofxOceanodeAbstractParameter& input) const {
    if(input.getNodeModel() != this) return -1;
    const int count = std::min((int)tracks.size(), (int)inputs.size());
    for(int i = 0; i < count; i++)
        if(inputs[i].getName() == input.getName()) return i;
    return -1;
}

ofJson scMixerPro::stripState(int index) {
    if(index < 0 || index >= (int)tracks.size()) return ofJson();
    return saveStrip(*tracks[index]);
}

bool scMixerPro::setStripState(int index, const ofJson& state) {
    if(index < 0 || index >= (int)tracks.size() || !state.is_object()) return false;
    // A state of a few keys (the timeline's, the assistant's) leaves the strip
    // on its server; a whole one names it.
    if(state.contains("server")) loadStrip(*tracks[index], state);
    else {
        ofJson whole = state;
        whole["server"] = tracks[index]->server;
        loadStrip(*tracks[index], whole);
    }
    syncTrackInputNames();
    syncFaderNames();
    updateMutes();
    return true;
}

bool scMixerPro::removeStrip(int index) {
    if(index < 0 || index >= (int)tracks.size()) return false;
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    if(tracks.size() == 1) {
        if(auto* in = stripInput(0)) if(auto* cable = in->getInConnection()) cable->deleteSelf();
        setStripLook(0, "Track 1", kTrackPalette[0]);
        return true;
    }
    std::vector<int> order;
    for(int t = 0; t < (int)tracks.size(); t++) if(t != index) order.push_back(t);
    reorderTracks(order);
    return true;
}

bool scMixerPro::insertStrip(int index, const ofJson& state) {
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    const int count = (int)tracks.size();
    if(count >= MAX_TRACKS || index < 0 || index > count) return false;
    // A new last strip with these settings, then moved into its place.
    setTrackCount(count + 1);
    if(state.is_object()) loadStrip(*tracks[count], state);
    if(index < count) {
        std::vector<int> order;
        for(int t = 0; t < index; t++) order.push_back(t);
        order.push_back(count);
        for(int t = index; t < count; t++) order.push_back(t);
        reorderTracks(order);
    } else {
        syncTrackInputNames();
        syncFaderNames();
        updateMutes();
    }
    return true;
}

int scMixerPro::addBusStrip(const std::string& name, const ofColor& color) {
    if((int)buses.size() >= MAX_BUSES) return -1;
    setBusCount((int)buses.size() + 1);
    const int index = (int)buses.size() - 1;
    setStripLookOf(1, index, name, color);
    return index;
}

int scMixerPro::addReturnStrip(const std::string& name, const ofColor& color) {
    if((int)returns.size() >= MAX_RETURNS) return -1;
    setReturnCount((int)returns.size() + 1);
    const int index = (int)returns.size() - 1;
    Track& r = *returns[index];
    r.rvb.set(true);
    r.rvbMix.set(1.0f);
    setStripLookOf(2, index, name, color);
    return index;
}

bool scMixerPro::removeLastStrip(int kind) {
    if(kind == 1 && !buses.empty()) { setBusCount((int)buses.size() - 1); return true; }
    if(kind == 2 && !returns.empty()) { setReturnCount((int)returns.size() - 1); return true; }
    return false;
}

bool scMixerPro::appendStrip(int kind, const ofJson& state) {
    std::vector<std::unique_ptr<Track>>* list = kind == 1 ? &buses : kind == 2 ? &returns : nullptr;
    if(list == nullptr || (int)list->size() >= (kind == 1 ? MAX_BUSES : MAX_RETURNS)) return false;
    if(kind == 1) setBusCount((int)buses.size() + 1);
    else setReturnCount((int)returns.size() + 1);
    if(state.is_object()) loadStrip(*list->back(), state);
    syncFaderNames();
    return true;
}

ofJson scMixerPro::stripStateOf(int kind, int index) {
    std::vector<std::unique_ptr<Track>>* list = kind == 0 ? &tracks : kind == 1 ? &buses : kind == 2 ? &returns : nullptr;
    if(list == nullptr || index < 0 || index >= (int)list->size()) return ofJson();
    return saveStrip(*(*list)[index]);
}

int scMixerPro::stripOutput(int index) const {
    if(index < 0 || index >= (int)tracks.size()) return 0;
    return tracks[index]->output.get();
}

bool scMixerPro::setStripOutput(int index, int output) {
    if(index < 0 || index >= (int)tracks.size() || output < 0 || output > (int)buses.size()) return false;
    if(tracks[index]->output.get() != output) tracks[index]->output.set(output);
    return true;
}

scMixerPro::Track* scMixerPro::stripByKind(int kind, int index) {
    auto* list = kind == 0 ? &tracks : kind == 1 ? &buses : kind == 2 ? &returns : nullptr;
    return list != nullptr && index >= 0 && index < (int)list->size() ? (*list)[index].get() : nullptr;
}

ofParameter<float>* scMixerPro::stripFloatControl(int kind, int index, const std::string& control) {
    if(kind == 3) return nullptr;
    Track* t = stripByKind(kind, index);
    if(t == nullptr) return nullptr;
    if(control == "Level") return &t->level;
    if(control == "Pan") return &t->balance;
    if(control == "Reverb Mix") return &t->rvbMix;
    if(control == "Decay") return &t->rvbDecay;
    if(control == "Size") return &t->rvbSize;
    if(control == "Predelay") return &t->rvbPredelay;
    if(control.rfind("Send ", 0) == 0 && !t->isReturn) {
        const int k = ofToInt(control.substr(5)) - 1;
        if(k >= 0 && k < MAX_RETURNS) return &t->sendLevel[k];
    }
    return nullptr;
}

ofParameter<bool>* scMixerPro::stripBoolControl(int kind, int index, const std::string& control) {
    if(kind == 3) return nullptr;
    Track* t = stripByKind(kind, index);
    if(t == nullptr) return nullptr;
    if(control == "Mute") return &t->mute;
    if(control == "Solo") return &t->solo;
    if(control == "Reverb") return &t->rvb;
    return nullptr;
}

std::shared_ptr<ofxOceanodeAbstractParameter> scMixerPro::timelineControl(int kind, int index, const std::string& control) {
    if(kind == 3) {
        // The master's level is a node parameter already.
        if(control != "Level") return nullptr;
        for(auto& entry : getParameterGroup())
            if(entry->getEscapedName() == masterLevel.getEscapedName())
                return std::dynamic_pointer_cast<ofxOceanodeAbstractParameter>(entry);
        return nullptr;
    }
    ofAbstractParameter* parameter = stripFloatControl(kind, index, control);
    if(parameter == nullptr) parameter = stripBoolControl(kind, index, control);
    if(parameter == nullptr) return nullptr;
    Track* t = stripByKind(kind, index);
    const std::string key = parameter == &t->level ? t->levelKey : parameter->getEscapedName();
    return timelineHandle(key);
}

std::shared_ptr<ofxOceanodeAbstractParameter> scMixerPro::muteGateParameter(int kind, int index) {
    Track* t = kind == 3 ? nullptr : stripByKind(kind, index);
    if(t == nullptr) return nullptr;
    if(!t->muteGateHandle) {
        t->muteGateHandle = addParameter(t->muteGate, ofxOceanodeParameterFlags_NoGuiWidget |
                                         ofxOceanodeParameterFlags_DisableSavePreset | ofxOceanodeParameterFlags_DisableSaveProject |
                                         ofxOceanodeParameterFlags_DisableInConnection | ofxOceanodeParameterFlags_DisableOutConnection);
        // The timeline hands each gate edge over ahead of its instant: sent
        // stamped, it lands on the grid like the Box notes. (The parameter
        // itself is set on the frame the playhead gets there, unsent.)
        Track* tp = t;
        scScheduling::registerParameterTarget(t->muteGateHandle.get(), this,
            [tp](uint64_t dueSteadyTimeUs, const std::string& value) -> bool {
                if(!tp->synth) return false;
                ofxSCServer::ScopedTimetag timetag(ofxSCServer::timetagForSteadyTimeUs(dueSteadyTimeUs));
                tp->synth->set("mgate", ofClamp(ofToFloat(value), 0.0f, 1.0f));
                return true;
            });
        reorderNodeParameters();
    }
    return t->muteGateHandle;
}

bool scMixerPro::setMuteGlide(int kind, int index, float milliseconds) {
    Track* t = kind == 3 ? nullptr : stripByKind(kind, index);
    if(t == nullptr) return false;
    milliseconds = ofClamp(milliseconds, 0.0f, 500.0f);
    if(std::abs(t->muteGlideMs - milliseconds) < 1e-4f) return true;
    t->muteGlideMs = milliseconds;
    if(t->synth) t->synth->set("mglide", milliseconds * 0.001f);
    return true;
}

bool scMixerPro::ensureFxOutputs(int count) {
    count = ofClamp(count, 0, MAX_FX_SENDS);
    if(count <= fxOutputs) return true;
    while(fxOutputs < count) {
        scNode::addOutput("FX " + ofToString(fxOutputs + 1));
        ++fxOutputs;
    }
    reorderNodeParameters();
    refreshGraph();
    return true;
}

ofxOceanodeAbstractParameter* scMixerPro::fxOutput(int slot) {
    if(slot < 0 || slot >= fxOutputs) return nullptr;
    const std::string name = "FX " + ofToString(slot + 1);
    for(auto& entry : getParameterGroup())
        if(entry->getName() == name)
            if(auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(entry.get())) return parameter;
    return nullptr;
}

bool scMixerPro::setFxRoutes(int slot, const std::vector<std::pair<int, int>>& strips) {
    if(slot < 0 || slot >= MAX_FX_SENDS) return false;
    std::set<Track*> wanted;
    for(const auto& [kind, index] : strips)
        if(kind >= 0 && kind <= 2)
            if(Track* t = stripByKind(kind, index); t != nullptr && t->fxRole == 0) wanted.insert(t);
    for(Track* tr : allStrips()) {
        const int next = wanted.count(tr) > 0 ? slot : (tr->fxRoute == slot ? -1 : tr->fxRoute);
        if(next == tr->fxRoute) continue;
        tr->fxRoute = next;
        if(tr->synth) {
            tr->synth->set("out", trackOutBus(*tr));
            sendMasterLevel(*tr);
        }
    }
    return true;
}

void scMixerPro::clearFxRoutes() {
    ++fxRouteResets;
    for(Track* tr : allStrips()) {
        if(tr->fxRoute < 0) continue;
        tr->fxRoute = -1;
        if(tr->synth) {
            tr->synth->set("out", trackOutBus(*tr));
            sendMasterLevel(*tr);
        }
    }
}

void scMixerPro::applyFxRole(Track& t, int role) {
    role = ofClamp(role, 0, 2);
    if(t.fxRole == role) return;
    const int was = t.fxRole;
    t.fxRole = role;
    // (An FX strip never feeds an FX output: that would loop.)
    if(role != 0 && t.fxRoute >= 0) {
        t.fxRoute = -1;
        if(t.synth) { t.synth->set("out", trackOutBus(t)); sendMasterLevel(t); }
    }
    // An effect's strip rests closed until the timeline opens it.
    if(role == 2) t.muteGate.set(1.0f);
    else if(was == 2) t.muteGate.set(0.0f);
    // Leaving the FX track: no longer +3 dB (scTimelineChannels::freshFxStrip).
    if(role == 0) t.level.set(1.0f);
    updateMutes();
}

bool scMixerPro::setFxRole(int kind, int index, int role) {
    Track* t = kind == 0 ? stripByKind(kind, index) : nullptr;
    if(t == nullptr) return false;
    applyFxRole(*t, role);
    return true;
}

bool scMixerPro::setStripLookOf(int kind, int index, const std::string& name, const ofColor& color) {
    if(kind == 0) return setStripLook(index, name, color);
    Track* t = kind == 1 || kind == 2 ? stripByKind(kind, index) : nullptr;
    if(t == nullptr) return false;
    t->name = name;
    t->color = color;
    syncFaderNames();
    return true;
}

float scMixerPro::stripLevelOf(int kind, int index) {
    metersWantedUntil = ofGetElapsedTimef() + 0.5f;
    float level = 0.0f;
    if(kind == 3) {
        // The mixer's own master meter: the sum of the strips, and of the
        // master stages where a server runs one.
        for(float v : masterVU) level = std::max(level, v);
        return level;
    }
    Track* t = stripByKind(kind, index);
    if(t == nullptr) return 0.0f;
    for(float v : t->vu) level = std::max(level, v);
    return level;
}

bool scMixerPro::setStripLook(int index, const std::string& name, const ofColor& color) {
    if(index < 0 || index >= (int)tracks.size()) return false;
    auto& tr = *tracks[index];
    tr.name = name.empty() ? "Track " + ofToString(index + 1) : name;
    tr.color = color;
    // Outside any GUI traversal (see the header): renamed now, not at update().
    syncTrackInputNames();
    syncFaderNames();
    return true;
}

void scMixerPro::syncTrackInputNames() {
    const int count = std::min((int)tracks.size(), (int)inputs.size());
    for(int i = 0; i < count; i++)
        inputs[i].setName("__MixerPro input slot " + ofToString(i + 1));

    auto& group = getParameterGroup();
    for(int i = 0; i < count; i++) {
        std::string base = tracks[i]->name.empty() ? "Track " + ofToString(i + 1) : tracks[i]->name;
        std::string candidate = base;
        int suffix = 2;
        while(group.contains(candidate)) candidate = base + " [" + ofToString(suffix++) + "]";
        if(!inputs[i].setName(candidate))
            ofLogWarning("scMixerPro") << "Could not rename input " << i + 1 << " to '" << candidate << "'";
    }
    reorderNodeParameters();
}

bool scMixerPro::canEncapsulateSubgraphFrom(ofxOceanodeAbstractParameter& parameter) const {
    // Only the dynamically-created audio inputs participate.  Comparing the
    // parameter name is safe here: every candidate belongs to this model and
    // syncTrackInputNames() keeps the input names unique within the group.
    return std::any_of(inputs.begin(), inputs.end(), [&](const ofParameter<nodePort>& input) {
        return input.getName() == parameter.getName();
    });
}

// Old Mixer Pro projects stored their connection endpoints as "In 1", etc.
// Keep those aliases until their connections have been restored, then switch
// to the track labels in presetRecallAfterSettingParameters().
void scMixerPro::useLegacyInputNames() {
    const int count = std::min((int)tracks.size(), (int)inputs.size());
    for(int i = 0; i < count; i++)
        inputs[i].setName("__MixerPro legacy input slot " + ofToString(i + 1));
    for(int i = 0; i < count; i++) inputs[i].setName("In " + ofToString(i + 1));
    reorderNodeParameters();
}

// Faders share the node parameter group with their corresponding inputs, so
// their internal names need to differ even though their visible labels should
// be identical. A zero-width suffix keeps the UI label exact while levelKey
// remains the stable identity used by publishing and preset state.
void scMixerPro::syncFaderNames() {
    auto& group = getParameterGroup();
    auto strips = allStrips();
#if OFXOCEANODESC_HAS_TIMELINE
    // the timeline paths of the Levels in the node, before the rename
    auto* container = getHostContainer();
    const bool retarget = container && container->getAutomationExtension() && !reorderingTracks && !ofxOceanodeShared::isPresetLoading();
    std::map<Track*, std::string> oldPaths;
    if(retarget)
        for(Track* tr : strips) {
            auto it = nodeHandles.find(tr->levelKey);
            if(it != nodeHandles.end() && it->second) oldPaths[tr] = container->getTimelineParameterPath(*it->second);
        }
#endif
    for(Track* tr : strips) tr->level.setName("__MixerPro fader slot " + tr->levelKey);

    const std::string zeroWidth = "\xE2\x80\x8B";
    std::vector<std::string> assigned;
    for(Track* tr : strips) {
        std::string base = tr->name.empty()
            ? (tr->isBus ? "Bus" : "Track " + ofToString(tr->index + 1))
            : tr->name;
        std::string candidate = base + zeroWidth;
        while(group.contains(candidate) ||
              std::find(assigned.begin(), assigned.end(), candidate) != assigned.end())
            candidate += zeroWidth;
        tr->level.setName(candidate);
        assigned.push_back(candidate);
    }
#if OFXOCEANODESC_HAS_TIMELINE
    if(retarget && !oldPaths.empty()) {
        std::map<std::string, std::string> moved;
        for(auto& [tr, oldPath] : oldPaths) {
            auto it = nodeHandles.find(tr->levelKey);
            if(it == nodeHandles.end() || !it->second) continue;
            const std::string newPath = container->getTimelineParameterPath(*it->second);
            if(newPath != oldPath) moved[oldPath] = newPath;
        }
        if(!moved.empty()) container->getTimelineManager().retargetParameterPaths(moved);
    }
#endif
    reorderNodeParameters();
}

// Older projects restore their level connections against "Level N"/"Level BN".
// Adopt those names until connection restoration has completed.
void scMixerPro::useLegacyFaderNames() {
    for(Track* tr : allStrips()) tr->level.setName("__MixerPro legacy fader " + tr->levelKey);
    for(Track* tr : allStrips()) tr->level.setName(tr->levelKey);
    reorderNodeParameters();
}

// Keep the fixed sections and all dynamically-created inputs in their visual
// position. ofParameterGroup::reorder() retains the parameter objects, which
// is the important part: moving an inlet never drops its connection.
void scMixerPro::reorderNodeParameters() {
    auto& group = getParameterGroup();
    std::vector<std::string> order;
    auto append = [&](const std::string& name) {
        if(group.contains(name) && std::find(order.begin(), order.end(), name) == order.end())
            order.push_back(name);
    };
    auto appendSeparator = [&](const std::string& label) {
        const std::string prefix = "SEPARATOR:|" + label + "|";
        for(int i = 0; i < (int)group.size(); i++) {
            const std::string name = group.get(i).getName();
            if(name.rfind(prefix, 0) == 0) { append(name); return; }
        }
    };

    appendSeparator("Setup");
    append(showWindow.getName());
    append(numChannels.getName());
    append(numTracks.getName());
    append(showFaders.getName());
    appendSeparator("Mix Control");
    append(gainVec.getName());
    append(balanceVec.getName());
    append(masterLevel.getName());
    appendSeparator("Outputs");
    for(auto& output : outputs) append(output.getName());
    appendSeparator("Inputs");
    for(int i = 0; i < (int)tracks.size() && i < (int)inputs.size(); i++) {
        append(tracks[i]->inputBadge.getName());
        append(inputs[i].getName());
    }

    appendSeparator("Published");
    for(const auto& key : publishedKeys) {
        auto handle = nodeHandles.find(key);
        if(handle != nodeHandles.end() && handle->second) {
            if(Track* tr = stripForLevelKey(key)) append(tr->faderBadge.getName());
            append(handle->second->getName());
        }
    }
    appendSeparator("Faders");
    for(const auto& key : faderKeys) {
        auto handle = nodeHandles.find(key);
        if(handle != nodeHandles.end() && handle->second) {
            Track* tr = stripForLevelKey(key);
            if(tr && tr->isBus) continue;
            if(tr) append(tr->faderBadge.getName());
            append(handle->second->getName());
        }
    }
    appendSeparator("Submasters");
    for(const auto& key : faderKeys) {
        auto handle = nodeHandles.find(key);
        if(handle != nodeHandles.end() && handle->second) {
            Track* tr = stripForLevelKey(key);
            if(!tr || !tr->isBus) continue;
            append(tr->faderBadge.getName());
            append(handle->second->getName());
        }
    }

    // Retain any future or connection-held controls in their relative order.
    for(int i = 0; i < (int)group.size(); i++) append(group.get(i).getName());
    group.reorder(order);
    parameterGroupChanged.notify(this);
}

void scMixerPro::setStripServer(Track& tr, int server) {
    server = ofClamp(server, 0, std::max(0, (int)servers.size() - 1));
    if(tr.server == server) return;
    destroyRuntime(tr, true);
    tr.server = server;
    tr.srcBus = -1;
    if(followGraphServer.get()) {
        // Following: whether the strips still share a server decides where
        // all of them run, so every strip and server is placed again.
        if(tr.isReturn) refreshSends();
        resetFollow();
        return;
    }
    if(isServerActive(server)) createRuntime(tr, serverAt(server));
    if(tr.isReturn) refreshSends();
    refreshTrackOutputs();
    // A track's source chain moves with it: both servers rebuild
    if(!tr.isBus) refreshGraph();
}

// ── Reorder / delete ────────────────────────────────────────────────────────

// Every per-strip parameter, in a fixed order (a "role" per position)
std::vector<ofAbstractParameter*> scMixerPro::stripParams(Track& t) {
    std::vector<ofAbstractParameter*> p = {
        &t.level, &t.balance, &t.mute, &t.solo, &t.eq, &t.dc, &t.vuOut,
        &t.scSource, &t.scKeyTap, &t.scStrength, &t.scAttack, &t.scRelease, &t.scThreshold,
        &t.adaptMode, &t.inChannels, &t.rotate, &t.output
    };
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        p.push_back(&t.eqFreq[b]);
        p.push_back(&t.eqGain[b]);
        p.push_back(&t.eqShape[b]);
    }
    for(auto* q : fxParams(t)) p.push_back(q);
    return p;
}

// The insert and send parameters (a fixed order: reorder "roles")
std::vector<ofAbstractParameter*> scMixerPro::fxParams(Track& t) {
    std::vector<ofAbstractParameter*> p = {
        &t.comp, &t.compThreshold, &t.compRatio, &t.compKnee, &t.compAttack, &t.compRelease,
        &t.compMakeup, &t.compAuto, &t.compRms, &t.compHpf, &t.compMix,
        &t.rvb, &t.rvbMix, &t.rvbDecay, &t.rvbSize, &t.rvbPredelay, &t.rvbPosition, &t.rvbSpread,
        &t.rvbLowpass, &t.rvbHighDamp, &t.rvbLowDamp, &t.rvbModFreq, &t.rvbSpin, &t.rvbWander,
        &t.hp, &t.hpFreq, &t.hp24,
        &t.sat, &t.satDrive, &t.satBias, &t.satTone, &t.satOutput, &t.satAuto, &t.satMix,
        &t.echo, &t.echoTime, &t.echoBeats, &t.echoBeatVal, &t.echoFeed, &t.echoCutoff,
        &t.echoResonance, &t.echoFilter, &t.echoPingPong, &t.echoPingPongMode, &t.echoMix,
        &t.wide, &t.wideWidth, &t.wideDiffuse, &t.wideBassMono, &t.wideBassFreq
    };
    for(int k = 0; k < MAX_RETURNS; k++) { p.push_back(&t.sendLevel[k]); p.push_back(&t.sendPre[k]); }
    return p;
}

// Rebuild the tracks in a new order (order[new position] = old index; an
// old index left out is deleted). A track's numbered parameters belong to its
// position, so everything that makes a track moves with it: its settings, the
// source connected to its input, its published parameters and their
// connections, its Gain / Balance Vec entries and sidechain references.
void scMixerPro::reorderTracks(const std::vector<int>& order) {
    ofxOceanodeContainer* container = getHostContainer();
    if(order.empty() || container == nullptr) return;
    const int oldCount = (int)tracks.size();

    auto paramByName = [this](const std::string& escaped) -> ofxOceanodeAbstractParameter* {
        auto& group = getParameterGroup();
        if(!group.contains(escaped)) return nullptr;
        return dynamic_cast<ofxOceanodeAbstractParameter*>(&group.get(escaped));
    };
    auto isOurs = [this](ofxOceanodeAbstractParameter& p) { return p.getNodeModel() == this; };
    auto roleKey = [](Track& tr, ofAbstractParameter* parameter) {
        return parameter == &tr.level ? tr.levelKey : parameter->getEscapedName();
    };

    struct Snapshot {
        ofJson json;
        // What the timeline set on it, which is not part of a strip's state
        int fxRoute = -1;
        float muteGate = 0.0f, muteGlideMs = 10.0f;
        bool levelOnTimeline = false;   // its Level's automation follows it (by name)
        ofxOceanodeAbstractParameter* inputSource = nullptr;
        std::vector<bool> published;
        std::vector<ofxOceanodeAbstractParameter*> roleIn;
        std::vector<std::vector<ofxOceanodeAbstractParameter*>> roleOut;
    };
    std::vector<Snapshot> snaps(oldCount);

    // No graph rebuild per (dis)connection: a source briefly without a path to
    // an Output would be freed and recreated, with new buses
    suppressInputRefresh = true;
    holdGraphRefresh = true;

    // 1. Remember and disconnect
    for(int j = 0; j < oldCount; j++) {
        Track& tr = *tracks[j];
        Snapshot& snap = snaps[j];
        snap.json = saveStrip(tr);
        snap.fxRoute = tr.fxRoute;
        snap.muteGate = tr.muteGate.get();
        snap.muteGlideMs = tr.muteGlideMs;
        snap.levelOnTimeline = std::find(timelineKeys.begin(), timelineKeys.end(), tr.levelKey) != timelineKeys.end();
        if(j < (int)inputs.size()) {
            if(auto* in = paramByName(inputs[j].getEscapedName())) {
                if(auto* c = in->getInConnection()) {
                    if(!isOurs(c->getSourceParameter())) snap.inputSource = &c->getSourceParameter();
                    c->deleteSelf();
                }
            }
        }
        const auto params = stripParams(tr);
        snap.published.assign(params.size(), false);
        snap.roleIn.assign(params.size(), nullptr);
        snap.roleOut.assign(params.size(), {});
        for(size_t r = 0; r < params.size(); r++) {
            const std::string key = roleKey(tr, params[r]);
            snap.published[r] = isPublished(key);
            auto handle = nodeHandles.find(key);
            if(handle == nodeHandles.end() || !handle->second) continue;
            if(auto* c = handle->second->getInConnection()) {
                if(!isOurs(c->getSourceParameter())) snap.roleIn[r] = &c->getSourceParameter();
                c->deleteSelf();
            }
            for(auto* c : handle->second->getOutConnections()) {
                if(!isOurs(c->getSinkParameter())) snap.roleOut[r].push_back(&c->getSinkParameter());
                c->deleteSelf();
            }
        }
    }
    // 2. Unpublish every track parameter (republished by position below)
    for(int j = 0; j < oldCount; j++) {
        Track& tr = *tracks[j];
        for(auto* p : stripParams(tr)) {
            const std::string key = roleKey(tr, p);
            if(isPublished(key)) unpublishKey(key);
        }
    }

    const vector<float> oldGain = gainVec.get(), oldBalance = balanceVec.get();
    std::vector<int> newPosition(oldCount, -1);
    for(int i = 0; i < (int)order.size(); i++) newPosition[order[i]] = i;
    const int oldEq = selectedEqTrack;

    // 3. New count, then each position takes its track's settings
    setTrackCount((int)order.size());
    for(int i = 0; i < (int)order.size(); i++) {
        Track& tr = *tracks[i];
        const Snapshot& snap = snaps[order[i]];
        loadStrip(tr, snap.json);
        // Its FX route, mute gate and glide go with the track too
        const int route = tr.fxRole == 0 ? snap.fxRoute : -1;
        if(tr.fxRoute != route) {
            tr.fxRoute = route;
            if(tr.synth) { tr.synth->set("out", trackOutBus(tr)); sendMasterLevel(tr); }
        }
        if(tr.muteGlideMs != snap.muteGlideMs) {
            tr.muteGlideMs = snap.muteGlideMs;
            if(tr.synth) tr.synth->set("mglide", std::max(0.0f, tr.muteGlideMs) * 0.001f);
        }
        if(tr.muteGate.get() != snap.muteGate) tr.muteGate.set(snap.muteGate);
    }
    syncTrackInputNames();
    reorderingTracks = true;    // the Level names (and their automation) go with the tracks
    syncFaderNames();
    reorderingTracks = false;
    // a moved Level the timeline drives needs its (hidden) parameter on its new strip
    for(int i = 0; i < (int)order.size(); i++)
        if(snaps[order[i]].levelOnTimeline) timelineHandle(tracks[i]->levelKey);
    nextTimelinePrune = ofGetElapsedTimef() + 1.0f;   // the strips it left are pruned once the timeline agrees
    // Sidechain sources refer to track numbers
    for(Track* tr : allStrips()) {
        // (the extra sources first: loadStrip brought them with their old numbers)
        std::vector<int> more;
        for(int m : tr->scMore) {
            const int s = m - 1;
            const int moved = s >= 0 && s < oldCount && newPosition[s] >= 0 ? newPosition[s] + 1 : 0;
            if(moved > 0 && std::find(more.begin(), more.end(), moved) == more.end()) more.push_back(moved);
        }
        const int s = tr->scSource.get() - 1;
        int first = s >= 0 && s < oldCount && newPosition[s] >= 0 ? newPosition[s] + 1 : 0;
        // (its first source deleted: the next one takes its place)
        if(first == 0 && !more.empty()) { first = more.front(); more.erase(more.begin()); }
        tr->scMore = more;
        if(tr->scSource.get() != first) tr->scSource.set(first);
    }
    vector<float> g(order.size(), 1.0f), b(order.size(), 0.0f);
    for(int i = 0; i < (int)order.size(); i++) {
        if(order[i] < (int)oldGain.size()) g[i] = oldGain[order[i]];
        if(order[i] < (int)oldBalance.size()) b[i] = oldBalance[order[i]];
    }
    gainVec.setWithoutEventNotifications(g);
    balanceVec.setWithoutEventNotifications(b);
    for(auto& tr : tracks) sendLevel(*tr);
    if(oldEq >= 0 && oldEq < 1000) selectedEqTrack = oldEq < oldCount ? newPosition[oldEq] : -1;

    // 4. Republish and reconnect, by position
    for(int i = 0; i < (int)order.size(); i++) {
        const Snapshot& snap = snaps[order[i]];
        const auto params = stripParams(*tracks[i]);
        for(size_t r = 0; r < params.size(); r++)
            if(snap.published[r]) publishKey(roleKey(*tracks[i], params[r]));
    }
    if(showFaders.get()) updateFaders();
    for(int i = 0; i < (int)order.size(); i++) {
        const Snapshot& snap = snaps[order[i]];
        if(snap.inputSource && i < (int)inputs.size())
            if(auto* in = paramByName(inputs[i].getEscapedName()))
                container->createConnection(*snap.inputSource, *in);
        const auto params = stripParams(*tracks[i]);
        for(size_t r = 0; r < params.size(); r++) {
            auto handle = nodeHandles.find(roleKey(*tracks[i], params[r]));
            if(handle == nodeHandles.end() || !handle->second) continue;
            if(snap.roleIn[r]) container->createConnection(*snap.roleIn[r], *handle->second);
            for(auto* sink : snap.roleOut[r]) container->createConnection(*handle->second, *sink);
        }
    }
    parameterGroupChanged.notify(this);

    // One rebuild. When the same sources still feed the mixer, serverManager
    // sees no change and sends no input buses: take them from the ports.
    suppressInputRefresh = false;
    holdGraphRefresh = false;
    refreshGraph();
    // The same nodes and connections: serverManager will not rebuild, so it
    // will not re-place us either. Put our synths back where the last graph
    // build placed them (tracks recreated on another server included).
    for(auto& [server, state] : serverStates)
        if(state.active && state.placedBefore >= 0) moveSynthBefore(server, state.placedBefore);
    for(auto& trp : tracks) {
        Track& tr = *trp;
        if(!tr.liveServer) continue;
        int bus = -1;
        if(tr.index < (int)availableInputs.size() && availableInputs[tr.index]->getNodeRef()) {
            scNode::ScopedNoTap wiring;   // our own input: the graph knows this reader
            bus = availableInputs[tr.index]->getBusIndex(tr.liveServer);
        }
        if(bus < 0) bus = serverStates[tr.liveServer].silentBus;
        tr.srcBus = bus;
        applyInputRouting(tr);
        updateAdapter(tr);
    }
}

// ── Buses (submasters) ──────────────────────────────────────────────────────

void scMixerPro::setBusCount(int count) {
    count = ofClamp(count, 0, MAX_BUSES);
    while((int)buses.size() < count) addBus();
    while((int)buses.size() > count) removeLastBus();
}

void scMixerPro::addBus() {
    auto bp = std::make_unique<Track>();
    Track& b = *bp;
    b.isBus = true;
    b.index = (int)buses.size();
    b.name = std::string("Bus ") + char('A' + b.index);
    b.color = kTrackPalette[(b.index + 3) % (sizeof(kTrackPalette) / sizeof(kTrackPalette[0]))];
    b.server = std::max(0, followHome()); // Following: with the other strips.
    initStrip(b, "B" + ofToString(b.index + 1));
    buses.push_back(std::move(bp));
    registerTrackActions(b);
    syncFaderNames();
    if(showFaders.get()) updateFaders();
    if(isServerActive(b.server)) createRuntime(b, serverAt(b.server));
    refreshTrackOutputs();
}

void scMixerPro::removeLastBus() {
    if(buses.empty()) return;
    Track& b = *buses.back();
    b.listeners.unsubscribeAll();
    destroyRuntime(b, true);
    unregisterTrackActions(b);
    if(selectedEqTrack == eqId(b)) selectedEqTrack = -1;
    buses.pop_back();
    refreshTrackOutputs();
}

std::vector<scMixerPro::Track*> scMixerPro::allStrips() {
    std::vector<Track*> all;
    all.reserve(tracks.size() + buses.size() + returns.size());
    for(auto& t : tracks) all.push_back(t.get());
    for(auto& b : buses) all.push_back(b.get());
    for(auto& r : returns) all.push_back(r.get());
    return all;
}

// ── Aux returns ─────────────────────────────────────────────────────────────
// A return is a submaster (isBus) fed by the strips' sends instead of their
// outputs (isReturn): same inserts, runs after the submasters, solo-safe.

void scMixerPro::setReturnCount(int count) {
    count = ofClamp(count, 0, MAX_RETURNS);
    while((int)returns.size() < count) addReturn();
    while((int)returns.size() > count) removeLastReturn();
}

void scMixerPro::addReturn() {
    auto rp = std::make_unique<Track>();
    Track& r = *rp;
    r.isBus = true;
    r.isReturn = true;
    r.index = (int)returns.size();
    r.name = "Aux " + ofToString(r.index + 1);
    static const ofColor kReturnColours[MAX_RETURNS] = {
        ofColor(70, 190, 190), ofColor(90, 170, 220), ofColor(120, 200, 150), ofColor(170, 200, 90)
    };
    r.color = kReturnColours[r.index % MAX_RETURNS];
    r.server = std::max(0, followHome()); // Following: with the other strips.
    initStrip(r, "R" + ofToString(r.index + 1));
    returns.push_back(std::move(rp));
    registerTrackActions(r);
    syncFaderNames();
    if(showFaders.get()) updateFaders();
    if(isServerActive(r.server)) createRuntime(r, serverAt(r.server));
    refreshSends();
}

void scMixerPro::removeLastReturn() {
    if(returns.empty()) return;
    Track& r = *returns.back();
    r.listeners.unsubscribeAll();
    destroyRuntime(r, true);
    unregisterTrackActions(r);
    if(selectedEqTrack == eqId(r)) selectedEqTrack = -1;
    returns.pop_back();
    refreshSends();
}

// The strips' sends follow the returns (created, removed, moved)
void scMixerPro::refreshSends() {
    for(auto& t : tracks) updateSends(*t);
    for(auto& b : buses) updateSends(*b);
}

// A send synth only while the strip sends something to a live return on its
// server; the track synth's taps (\sendBus) are off otherwise
void scMixerPro::updateSends(Track& tr) {
    if(tr.isReturn || !tr.synth || !tr.liveServer) return;
    ofxSCServer* server = tr.liveServer;
    int target[MAX_RETURNS];
    bool any = false;
    for(int k = 0; k < MAX_RETURNS; k++) {
        target[k] = -1;
        if(k >= (int)returns.size() || tr.sendLevel[k].get() <= 0.0f) continue;
        Track& r = *returns[k];
        if(r.synth && r.mixBus && r.liveServer == server) { target[k] = r.mixBus->index; any = true; }
    }
    if(!any) {
        if(tr.sendSynth && tr.sendRunning) {
            tr.synth->set("sendBus", -1);
            tr.sendSynth->run(false);
            tr.sendRunning = false;
        }
        return;
    }
    if(!tr.sendBus) tr.sendBus = new ofxSCBus(RATE_AUDIO, 2 * currentChannels, server);
    auto sendTo = [&](ofxSCSynth* s) {
        s->set("in", tr.sendBus->index);
        for(int k = 0; k < MAX_RETURNS; k++) {
            const std::string i = ofToString(k);
            s->set("ret" + i, target[k]);
            s->set("gain" + i, target[k] >= 0 ? ofClamp(tr.sendLevel[k].get(), 0.0f, 1.0f) : 0.0f);
            s->set("pre" + i, tr.sendPre[k].get() ? 1.0f : 0.0f);
        }
    };
    if(!tr.sendSynth) {
        tr.sendSynth = new ofxSCSynth("mixerProSend" + ofToString(currentChannels), server);
        sendTo(tr.sendSynth);
        tr.sendSynth->createAndRun(3, tr.synth->nodeID, getActive());   // addAfter
        orderInsertAfter(server, tr.sendSynth, tr.synth);
    } else {
        sendTo(tr.sendSynth);
        if(!tr.sendRunning && getActive()) tr.sendSynth->run(true);
    }
    tr.sendRunning = true;
    tr.synth->set("sendBus", tr.sendBus->index);
}

void scMixerPro::dropSends(Track& tr, bool sendFree) {
    if(tr.sendSynth) {
        if(tr.liveServer) orderRemove(tr.liveServer, tr.sendSynth);
        if(sendFree) tr.sendSynth->free();
        delete tr.sendSynth;
        tr.sendSynth = nullptr;
    }
    if(tr.sendBus) {
        if(sendFree) tr.sendBus->free();
        delete tr.sendBus;
        tr.sendBus = nullptr;
    }
    tr.sendRunning = false;
    if(tr.synth) tr.synth->set("sendBus", -1);
}

// Where a strip synth of a zone goes: before the first synth of a later zone
// (2: returns and master, 3: master), nullptr = at the end
ofxSCSynth* scMixerPro::firstSynthOfZone(ofxSCServer* server, int zone) {
    std::vector<ofxSCSynth*> later;
    auto addStrip = [&](Track& t) {
        if(t.liveServer != server) return;
        if(t.adapt) later.push_back(t.adapt);
        if(t.insert) later.push_back(t.insert);
        for(auto& f : t.fx) if(f.synth) later.push_back(f.synth);
        if(t.synth) later.push_back(t.synth);
        if(t.sendSynth) later.push_back(t.sendSynth);
    };
    if(zone <= 2) for(auto& r : returns) addStrip(*r);
    MasterRuntime& m = serverStates[server].master;
    for(auto& f : m.st) if(f.synth) later.push_back(f.synth);
    if(m.out) later.push_back(m.out);
    for(ofxSCSynth* s : serverStates[server].order)
        if(std::find(later.begin(), later.end(), s) != later.end()) return s;
    return nullptr;
}

void scMixerPro::orderInsertAfter(ofxSCServer* server, ofxSCSynth* added, ofxSCSynth* after) {
    auto& order = serverStates[server].order;
    auto it = std::find(order.begin(), order.end(), after);
    order.insert(it == order.end() ? it : it + 1, added);
}

scMixerPro::Track* scMixerPro::busFor(const Track& tr) const {
    if(tr.isBus) return nullptr;
    const int k = tr.output.get() - 1;
    if(k < 0 || k >= (int)buses.size()) return nullptr;
    Track* b = buses[k].get();
    return b->server == tr.server ? b : nullptr;   // buses can't cross servers
}

bool scMixerPro::routedToBus(const Track& tr) const {
    Track* b = busFor(tr);
    return b && b->synth && b->mixBus && b->liveServer == tr.liveServer;
}

int scMixerPro::fxBusFor(ofxSCServer* server, int slot) {
    if(server == nullptr || slot < 0 || slot >= fxOutputs) return -1;
    auto state = serverStates.find(server);
    if(state == serverStates.end()) return -1;
    auto bus = state->second.outputBuses.find(fxPortIndex(slot));
    return bus != state->second.outputBuses.end() ? bus->second : -1;
}

bool scMixerPro::routedToFx(Track& tr) {
    return tr.fxRoute >= 0 && tr.fxRole == 0 && fxBusFor(tr.liveServer, tr.fxRoute) >= 0;
}

int scMixerPro::trackOutBus(Track& tr) {
    // An FX track's target: into its FX output (the FX strips go on to the master).
    if(routedToFx(tr)) return fxBusFor(tr.liveServer, tr.fxRoute);
    if(routedToBus(tr)) return busFor(tr)->mixBus->index;
    return masterInput(tr.liveServer);
}

// ════════════════════════════════════════════════════════════════════════════
// Master section: HP -> EQ -> Maximizer -> Limiter -> MasterOut, per server,
// only while one of the stages is on (otherwise the strips write straight to
// the output and there is no master synth)
// ════════════════════════════════════════════════════════════════════════════

bool scMixerPro::masterWanted(int k) const {
    switch(k) {
        case MST_HP:  return mHp.get();
        case MST_EQ:  return mEq.get();
        case MST_MAX: return mMax.get();
        default:      return mLim.get();
    }
}

// Where the strips that go to the master write on a server
int scMixerPro::masterInput(ofxSCServer* server) {
    auto it = serverStates.find(server);
    if(it != serverStates.end() && it->second.master.active && it->second.master.bus)
        return it->second.master.bus->index;
    return outBusFor(server);
}

void scMixerPro::refreshStripOuts(ofxSCServer* server) {
    for(Track* tr : allStrips())
        if(tr->synth && tr->liveServer == server) tr->synth->set("out", trackOutBus(*tr));
}

void scMixerPro::updateMasterAll() {
    for(auto& [server, state] : serverStates) if(state.active) updateMaster(server);
}

void scMixerPro::updateMaster(ofxSCServer* server) {
    auto it = serverStates.find(server);
    if(it == serverStates.end() || !it->second.active) return;
    ServerState& state = it->second;
    MasterRuntime& m = state.master;
    static const char* bases[MST_COUNT] = {"mixerProHP", "mixerProEQ", "mixerProMax", "mixerProLim"};
    const std::string n = ofToString(currentChannels);

    bool wanted = false;
    for(int k = 0; k < MST_COUNT; k++) wanted = wanted || masterWanted(k);
    if(wanted) {
        // MasterOut first: the stages go before it
        if(!m.bus) m.bus = new ofxSCBus(RATE_AUDIO, currentChannels, server);
        if(!m.vuBus) m.vuBus = new ofxSCBus(RATE_CONTROL, currentChannels, server);
        if(!m.out) {
            m.out = new ofxSCSynth("mixerProMasterOut" + n, server);
            m.out->set("in", m.bus->index);
            m.out->set("out", outBusFor(server));
            m.out->set("vuBus", m.vuBus->index);
            m.out->set("vuAttackTime", vuAttack.get());
            m.out->set("vuReleaseTime", vuRelease.get());
            if(state.order.empty()) m.out->createAndRun(0, 1, getActive());
            else m.out->createAndRun(3, state.order.back()->nodeID, getActive());   // addAfter: last
            state.order.push_back(m.out);
        } else if(!m.outRunning && getActive()) {
            m.out->run(true);
        }
        m.outRunning = true;
    }

    const float now = ofGetElapsedTimef();
    for(int k = 0; k < MST_COUNT; k++) {
        FxStage& f = m.st[k];
        if(!masterWanted(k)) {
            if(f.synth && f.running && f.offAt < 0.0f) {
                f.offAt = now + (k == MST_EQ ? 0.0f : 0.15f);   // the EQ has no fade
                sendMasterStage(server, k);
            }
            continue;
        }
        f.offAt = -1.0f;
        if(!f.bus) f.bus = new ofxSCBus(RATE_AUDIO, currentChannels, server);
        if(!f.synth) {
            ofxSCSynth* before = m.out;
            for(int j = k + 1; j < MST_COUNT; j++) if(m.st[j].synth) { before = m.st[j].synth; break; }
            f.synth = new ofxSCSynth(bases[k] + n, server);
            f.synth->set("out", f.bus->index);
            sendMasterStage(server, k);
            f.synth->createAndRun(2, before->nodeID, getActive());   // addBefore
            orderInsertBefore(server, f.synth, before);
        } else {
            sendMasterStage(server, k);
            if(!f.running && getActive()) f.synth->run(true);
        }
        f.running = true;
    }

    bool running = false;
    for(auto& f : m.st) running = running || f.running;
    masterRouting(server);
    if(running && !m.active) {
        m.active = true;
        refreshStripOuts(server);
    } else if(!running && m.active) {
        m.active = false;
        refreshStripOuts(server);   // straight to the output again, then pause
    }
    if(!running && m.out && m.outRunning) {
        m.out->run(false);
        m.outRunning = false;
    }
}

// Each running stage reads the previous one (the first the master bus);
// MasterOut reads the last
void scMixerPro::masterRouting(ofxSCServer* server) {
    MasterRuntime& m = serverStates[server].master;
    if(!m.bus) return;
    int bus = m.bus->index;
    for(auto& f : m.st) {
        if(!(f.synth && f.running && f.bus)) continue;
        f.synth->set("in", bus);
        f.synth->set("out", f.bus->index);
        bus = f.bus->index;
    }
    if(m.out) m.out->set("in", bus);
}

void scMixerPro::sendMasterStage(ofxSCServer* server, int k) {
    MasterRuntime& m = serverStates[server].master;
    ofxSCSynth* s = m.st[k].synth;
    if(!s) return;
    const float on = (masterWanted(k) && m.st[k].offAt < 0.0f) ? 1.0f : 0.0f;
    switch(k) {
        case MST_HP:
            s->set("freq", ofClamp(mHpFreq.get(), 10.0f, 20000.0f));
            s->set("slope", mHp24.get() ? 1.0f : 0.0f);
            s->set("on", on);
            break;
        case MST_EQ:
            for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
                const std::string key = "b" + ofToString(b + 1);
                s->set(key + "gain", mEqGain[b].get());
                s->set(key + "freq", mEqFreq[b].get());
                if(scEQEditor::isShelf(b))
                    s->set(key + "slope", 1.0f / scEQEditor::safeShelfSlope(mEqShape[b].get(), mEqGain[b].get()));
                else
                    s->set(key + "rq", 1.0f / std::max(0.01f, mEqShape[b].get()));
            }
            break;
        case MST_MAX:
            s->set("drive", ofClamp(mMaxDrive.get(), 0.0f, 24.0f));
            s->set("ceiling", ofClamp(mMaxCeiling.get(), -12.0f, 0.0f));
            s->set("character", ofClamp(mMaxCharacter.get(), 0.0f, 10.0f));
            s->set("isp", mMaxIsp.get() ? 1.0f : 0.0f);
            s->set("on", on);
            break;
        default:
            s->set("ceiling", ofClamp(mLimCeiling.get(), -24.0f, 0.0f));
            s->set("on", on);
            break;
    }
}

void scMixerPro::destroyMaster(ofxSCServer* server, bool sendFree) {
    MasterRuntime& m = serverStates[server].master;
    const bool wasActive = m.active;
    auto drop = [&](ofxSCSynth*& s) {
        if(!s) return;
        orderRemove(server, s);
        if(sendFree) s->free();
        delete s;
        s = nullptr;
    };
    auto dropBus = [&](ofxSCBus*& b) {
        if(!b) return;
        if(sendFree) b->free();
        delete b;
        b = nullptr;
    };
    for(auto& f : m.st) { drop(f.synth); dropBus(f.bus); f.running = false; f.offAt = -1.0f; }
    drop(m.out);
    dropBus(m.bus);
    dropBus(m.vuBus);
    m.outRunning = false;
    m.active = false;
    m.vu.clear();
    if(wasActive && sendFree) refreshStripOuts(server);
}

// Where every live track writes, and its master level (1 into a bus)
void scMixerPro::refreshTrackOutputs() {
    for(Track* tr : allStrips()) {
        if(!tr->synth) continue;
        tr->synth->set("out", trackOutBus(*tr));
        sendMasterLevel(*tr);
    }
    updateMutes();
}

scMixerPro::Track* scMixerPro::eqTarget() {
    if(selectedEqTrack >= MASTER_PANEL) return nullptr;
    if(selectedEqTrack >= 1500) {
        const int r = selectedEqTrack - 1500;
        return r < (int)returns.size() ? returns[r].get() : nullptr;
    }
    if(selectedEqTrack >= 1000) {
        const int b = selectedEqTrack - 1000;
        return b < (int)buses.size() ? buses[b].get() : nullptr;
    }
    if(selectedEqTrack >= 0 && selectedEqTrack < (int)tracks.size()) return tracks[selectedEqTrack].get();
    return nullptr;
}

void scMixerPro::setChannelCount(int channels) {
    if(channels == currentChannels) return;
    currentChannels = channels;
    for(Track* trp : allStrips()) {
        Track& tr = *trp;
        tr.vu.assign(channels, 0.0f);
        tr.peak.assign(channels, 0.0f);
        tr.peakAge.assign(channels, 0.0f);
        if(!tr.synth || !tr.liveServer) continue;
        ofxSCServer* server = tr.liveServer;
        dropAdapter(tr, true);   // its def and bus depend on the width

        // Buses of the new width
        if(tr.vuBus) { tr.vuBus->free(); delete tr.vuBus; }
        tr.vuBus = new ofxSCBus(RATE_CONTROL, vuBusChannels(), server);
        if(tr.mixBus) {
            tr.mixBus->free(); delete tr.mixBus;
            tr.mixBus = new ofxSCBus(RATE_AUDIO, channels, server);
            tr.srcBus = tr.mixBus->index;
        }
        if(tr.insertBus) {
            tr.insertBus->free(); delete tr.insertBus;
            tr.insertBus = new ofxSCBus(RATE_AUDIO, channels, server);
        }

        // Swap the wrappers, configure them (the sets ride on /s_new as creation
        // arguments), then replace in place (kAddAction_replace), keeping the
        // execution order. Created first, the new synths ran on the SynthDef
        // defaults -- in=0 / out=0, the hardware buses -- until their /n_go.
        ofxSCSynth* oldSynth = tr.synth;
        tr.synth = new ofxSCSynth(trackDefName(), server);
        ofxSCSynth* oldInsert = tr.insert;
        if(tr.insert) tr.insert = new ofxSCSynth(insertDefName(tr.insertVariant), server);
        std::array<ofxSCSynth*, FX_COUNT> oldFx{};
        for(int k = 0; k < FX_COUNT; k++) {
            FxStage& fx = tr.fx[k];
            if(fx.bus) {
                fx.bus->free(); delete fx.bus;
                fx.bus = new ofxSCBus(RATE_AUDIO, channels, server);
            }
            oldFx[k] = fx.synth;
            if(fx.synth) {
                fx.synth = new ofxSCSynth(fxDefBase(k) + ofToString(channels), server);
                fx.madeAt = ofGetElapsedTimef();
            }
        }
        dropSends(tr, true);   // its def and bus depend on the width; updateSends below
        tr.sentMute = -1.0f;
        sendAll(tr);
        tr.synth->createAndRun(4, oldSynth->nodeID, getActive());
        orderReplace(server, oldSynth, tr.synth);
        delete oldSynth;
        if(oldInsert) {
            tr.insert->createAndRun(4, oldInsert->nodeID, getActive() && tr.insertRunning);
            orderReplace(server, oldInsert, tr.insert);
            delete oldInsert;
        }
        for(int k = 0; k < FX_COUNT; k++) {
            if(!oldFx[k]) continue;
            tr.fx[k].synth->createAndRun(4, oldFx[k]->nodeID, getActive() && tr.fx[k].running);
            orderReplace(server, oldFx[k], tr.fx[k].synth);
            delete oldFx[k];
        }
        updateAdapter(tr);
    }
    // The master chains are rebuilt at the new width
    for(auto& [server, state] : serverStates) {
        if(!state.active) continue;
        destroyMaster(server, true);
        updateMaster(server);
    }
    for(Track* tr : allStrips()) updateSends(*tr);
    refreshTrackOutputs();
    masterVU.assign(channels, 0.0f);
    masterPeak.assign(channels, 0.0f);
    masterPeakAge.assign(channels, 0.0f);
}

bool scMixerPro::anySolo() const {
    for(const auto& tr : tracks) if(tr->solo.get()) return true;
    for(const auto& b : buses) if(b->solo.get()) return true;
    return false;   // returns are solo-safe and have no solo
}

// A soloed bus opens all of its tracks until one or more of those tracks are
// soloed; then the child solos narrow that bus. A soloed track always keeps
// its parent bus audible.
bool scMixerPro::isSilenced(const Track& tr) const {
    if(tr.mute.get()) return true;
    if(tr.isReturn) return false;   // solo-safe: a soloed track keeps its reverb
    if(tr.fxRole != 0) return false;   // an FX track's strips too: they carry the soloed track
    if(!anySolo() || tr.solo.get()) return false;
    if(!tr.isBus) {
        Track* b = busFor(tr);
        if(!(b && b->solo.get())) return true;
        for(const auto& sibling : tracks)
            if(sibling->solo.get() && busFor(*sibling) == b) return true;
        return false;
    }
    for(const auto& t : tracks) if(t->solo.get() && busFor(*t) == &tr) return false;
    return true;
}

// A silenced strip still listens to its input while another strip ducks to
// its Pre key, which is taken before the mute (mixerpro.scd). Its sends, Pre
// ones included, are after the mute: they keep nothing alive.
bool scMixerPro::stripNeedsSource(const Track& tr) {
    if(!isSilenced(tr)) return true;
    if(tr.isBus || tr.isReturn) return true;
    // (all strips, without building allStrips(): this runs per track per frame)
    auto ducksTo = [&tr](const Track& other) {
        if(&other == &tr || other.scKeyTap.get() != 0 || other.scStrength.get() <= 0.0f) return false;
        if(other.scSource.get() - 1 == tr.index) return true;
        for(int m : other.scMore) if(m - 1 == tr.index) return true;
        return false;
    };
    for(const auto& t : tracks) if(ducksTo(*t)) return true;
    for(const auto& b : buses) if(ducksTo(*b)) return true;
    for(const auto& r : returns) if(ducksTo(*r)) return true;
    return false;
}

bool scMixerPro::needsInputAudio(ofxSCServer* server, const nodePort& source) {
    if(!pauseMuted.get()) return true;
    const int k = serverIndexOf(server);
    for(size_t t = 0; t < tracks.size() && t < availableInputs.size(); t++) {
        if(k >= 0 && tracks[t]->server != k) continue;
        if(!(*availableInputs[t] == source)) continue;
        if(stripNeedsSource(*tracks[t])) return true;
    }
    return false;
}

// Tells the servers when what the strips need has changed (mute, solo, a
// ducking source, the option itself): they work out who is still heard.
void scMixerPro::updateSourcePausing() {
    // Compared in place (no per-frame vector): changed if the size or any entry differs
    const bool pause = pauseMuted.get();
    bool changed = sentNeedsSource.size() != tracks.size();
    if(changed) sentNeedsSource.resize(tracks.size());
    for(size_t t = 0; t < tracks.size(); t++) {
        const bool need = !pause || stripNeedsSource(*tracks[t]);
        if(sentNeedsSource[t] != need) { sentNeedsSource[t] = need; changed = true; }
    }
    if(!changed) return;
    for(auto* manager : servers) if(manager) manager->requestSuspendUpdate();
}

void scMixerPro::updateMutes() {
    for(Track* tr : allStrips()) {
        if(!tr->synth) continue;
        const float muted = isSilenced(*tr) ? 1.0f : 0.0f;
        if(muted == tr->sentMute) continue;
        tr->synth->set("mute", muted);
        tr->sentMute = muted;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Synths
// ════════════════════════════════════════════════════════════════════════════

std::string scMixerPro::trackDefName() const {
    return "mixerProTrack" + ofToString(currentChannels);
}

std::string scMixerPro::insertDefName(int variant) const {
    const char* base = variant == 3 ? "mixerProEQDC" : (variant == 2 ? "mixerProDC" : "mixerProEQ");
    return base + ofToString(currentChannels);
}

int scMixerPro::outBusFor(ofxSCServer* server) {
    const int k = serverIndexOf(server);
    auto& state = serverStates[server];
    auto it = state.outputBuses.find(k);
    return it != state.outputBuses.end() ? it->second : -1;
}

void scMixerPro::orderInsertBefore(ofxSCServer* server, ofxSCSynth* added, ofxSCSynth* before) {
    auto& order = serverStates[server].order;
    auto it = std::find(order.begin(), order.end(), before);
    order.insert(it, added);
}

void scMixerPro::orderReplace(ofxSCServer* server, ofxSCSynth* oldSynth, ofxSCSynth* newSynth) {
    auto& order = serverStates[server].order;
    std::replace(order.begin(), order.end(), oldSynth, newSynth);
}

void scMixerPro::orderRemove(ofxSCServer* server, ofxSCSynth* synth) {
    auto& order = serverStates[server].order;
    order.erase(std::remove(order.begin(), order.end(), synth), order.end());
}

// The track synth goes to the head of the default group, which is where a
// node's synths start (serverManager orders them afterwards); the insert, if
// any, right before it.
void scMixerPro::createRuntime(Track& tr, ofxSCServer* server) {
    if(!server || tr.synth) return;
    tr.liveServer = server;
    const int n = currentChannels;
    tr.vuBus = new ofxSCBus(RATE_CONTROL, vuBusChannels(), server);
    const int variant = (tr.eq.get() ? 1 : 0) | (tr.dc.get() ? 2 : 0);
    if(variant != 0) tr.insertBus = new ofxSCBus(RATE_AUDIO, n, server);

    if(tr.isBus) {
        tr.mixBus = new ofxSCBus(RATE_AUDIO, n, server);
        tr.srcBus = tr.mixBus->index;
    }
    tr.synth = new ofxSCSynth(trackDefName(), server);
    tr.sentMute = -1.0f;
    sendAll(tr);   // stored as /s_new arguments
    tr.synth->set("in", variant != 0 ? tr.insertBus->index : chainInput(tr));
    auto& order = serverStates[server].order;
    if(tr.isBus && !order.empty()) {
        // Submasters run after every track, returns after the submasters,
        // the master section last
        ofxSCSynth* before = firstSynthOfZone(server, tr.isReturn ? 3 : 2);
        if(before) {
            tr.synth->createAndRun(2, before->nodeID, getActive());   // addBefore
            orderInsertBefore(server, tr.synth, before);
        } else {
            tr.synth->createAndRun(3, order.back()->nodeID, getActive());   // addAfter
            order.push_back(tr.synth);
        }
    } else {
        // While the mixer already runs (a track moved to another server by a
        // reorder, a server change, a new track): with its other synths,
        // after the sources. At the server's head it would run before its
        // source and read silence until the next full graph rebuild.
        ofxSCSynth* first = nullptr;
        for(auto* s : order) if(s) { first = s; break; }
        if(first) tr.synth->createAndRun(2, first->nodeID, getActive());   // addBefore
        else tr.synth->createAndRun(0, 1, getActive());   // the first one (the graph build places us)
        order.insert(order.begin(), tr.synth);
    }

    if(variant != 0) {
        tr.insert = new ofxSCSynth(insertDefName(variant), server);
        tr.insertVariant = variant;
        tr.insert->set("in", chainInput(tr));
        tr.insert->set("out", tr.insertBus->index);
        sendEQ(tr);
        tr.insert->createAndRun(2, tr.synth->nodeID, getActive());   // addBefore
        orderInsertBefore(server, tr.insert, tr.synth);
        tr.insertRunning = true;
    }
    for(int k = 0; k < FX_COUNT; k++) if(fxSwitch(tr, k).get()) updateFx(tr, k);
    tr.detectedInputs = sourceChannels(tr);
    updateAdapter(tr);
    if(tr.isReturn) refreshSends();
    else updateSends(tr);
    if(tr.isBus) refreshTrackOutputs();
}

void scMixerPro::destroyRuntime(Track& tr, bool sendFree) {
    ofxSCServer* server = tr.liveServer;
    auto drop = [&](ofxSCSynth*& s) {
        if(!s) return;
        if(server) orderRemove(server, s);
        if(sendFree) s->free();
        delete s;
        s = nullptr;
    };
    dropAdapter(tr, sendFree);
    drop(tr.insert);
    for(auto& f : tr.fx) drop(f.synth);
    drop(tr.sendSynth);
    drop(tr.synth);
    // After a server reboot the allocators were reset: the addresses are no
    // longer ours to give back
    auto dropBus = [&](ofxSCBus*& b) {
        if(!b) return;
        if(sendFree) b->free();
        delete b;
        b = nullptr;
    };
    dropBus(tr.vuBus);
    dropBus(tr.insertBus);
    for(auto& f : tr.fx) dropBus(f.bus);
    dropBus(tr.sendBus);
    dropBus(tr.mixBus);
    tr.insertVariant = 0;
    tr.insertRunning = false;
    for(auto& f : tr.fx) { f.running = false; f.offAt = -1.0f; f.madeAt = -1.0f; f.revived = 0; }
    tr.sendRunning = false;
    tr.gr = 0.0f;
    tr.liveServer = nullptr;
    tr.sentMute = -1.0f;
    std::fill(tr.vu.begin(), tr.vu.end(), 0.0f);
    if(tr.isBus) { tr.srcBus = -1; refreshTrackOutputs(); }   // its tracks go to the master
}

int scMixerPro::chainInput(const Track& tr) const {
    return (tr.adapt && tr.adaptRunning && tr.adaptBus) ? tr.adaptBus->index : tr.srcBus;
}

void scMixerPro::applyInputRouting(Track& tr) {
    if(!tr.synth) return;
    if(tr.adapt && tr.adaptRunning && tr.adaptBus) {
        tr.adapt->set("in", tr.srcBus);
        tr.adapt->set("out", tr.adaptBus->index);
    }
    if(tr.insert && tr.insertRunning && tr.insertBus) {
        tr.insert->set("in", stageInput(tr, 1));
        tr.insert->set("out", tr.insertBus->index);
    }
    for(int k = 0; k < FX_COUNT; k++) {
        const FxStage& f = tr.fx[k];
        if(!(f.synth && f.running && f.bus)) continue;
        f.synth->set("in", stageInput(tr, fxPos(k)));
        f.synth->set("out", f.bus->index);
    }
    tr.synth->set("in", stageInput(tr, CHAIN_TRACK));
}

// A chain position's output bus while it runs (-1: not in the chain)
int scMixerPro::stageOutBus(const Track& tr, int pos) const {
    if(pos == 1) return (tr.insert && tr.insertRunning && tr.insertBus) ? tr.insertBus->index : -1;
    const int k = fxAtPos(pos);
    if(k < 0) return -1;
    const FxStage& f = tr.fx[k];
    return (f.synth && f.running && f.bus) ? f.bus->index : -1;
}

ofxSCSynth* scMixerPro::stageSynth(const Track& tr, int pos) const {
    if(pos == 1) return tr.insert;
    const int k = fxAtPos(pos);
    return k >= 0 ? tr.fx[k].synth : nullptr;
}

// The bus a chain position reads: the output of the last running stage
// before it, else the source / adapter
int scMixerPro::stageInput(const Track& tr, int pos) const {
    int bus = chainInput(tr);
    for(int p = 0; p < pos && p < CHAIN_TRACK; p++) {
        const int b = stageOutBus(tr, p);
        if(b >= 0) bus = b;
    }
    return bus;
}

// The first existing synth after a chain position (-1: the adapter): where a
// new stage is added before, so the chain keeps its order
ofxSCSynth* scMixerPro::chainSynthAfter(const Track& tr, int pos) const {
    for(int p = pos + 1; p < CHAIN_TRACK; p++)
        if(ofxSCSynth* s = stageSynth(tr, p)) return s;
    return tr.synth;
}

// ── Channel adapter ─────────────────────────────────────────────────────────

// The source's channel count: In Ch if set, else the "N Chan" of the node
// connected to the track's input, else the mixer's own count.
int scMixerPro::sourceChannels(Track& tr) {
    if(tr.isBus) return currentChannels;
    if(tr.inChannels.get() > 0) return ofClamp(tr.inChannels.get(), 1, MAX_CHANNELS);
    if(tr.index < (int)availableInputs.size()) {
        scNode* node = availableInputs[tr.index]->getNodeRef();
        if(node) {
            auto& group = node->getParameterGroup();
            // Polled per track per frame: reuse the last lookup while the same
            // parameter object still sits at its position in this node's group
            // (the held handle keeps its value object alive, so a match can't
            // be a new parameter at a reused address)
            NChanCache& c = tr.nChan;
            const bool cached = c.kind != 0 && c.node == node && c.pos < group.size()
                && group.get(c.pos).isReferenceTo(c.kind == 2 ? static_cast<ofAbstractParameter&>(c.f)
                                                                : static_cast<ofAbstractParameter&>(c.i));
            if(!cached) {
                // (makeReferenceTo, never operator=: that would write the value)
                c.kind = 0;
                c.node = nullptr;
                if(group.contains("N_Chan")) {
                    // Oceanode keeps its own wrapper in the group, not the ofParameter
                    const int pos = group.getPosition("N_Chan");
                    ofAbstractParameter& param = group.get(pos);
                    if(auto* p = dynamic_cast<ofxOceanodeParameter<int>*>(&param)) { c.kind = 1; c.i.makeReferenceTo(p->getParameter()); }
                    else if(auto* p = dynamic_cast<ofxOceanodeParameter<float>*>(&param)) { c.kind = 2; c.f.makeReferenceTo(p->getParameter()); }
                    else if(auto* p = dynamic_cast<ofParameter<int>*>(&param)) { c.kind = 1; c.i.makeReferenceTo(*p); }
                    if(c.kind != 0) { c.node = node; c.pos = (size_t)pos; }
                }
            }
            if(c.kind == 1) return ofClamp(c.i.get(), 1, MAX_CHANNELS);
            if(c.kind == 2) return ofClamp((int)std::round(c.f.get()), 1, MAX_CHANNELS);
        }
    }
    return currentChannels;
}

// Gains, row-major (input i to output j at i*N+j)
std::vector<float> scMixerPro::adaptMatrix(const Track& tr, int M) const {
    const int N = currentChannels;
    std::vector<float> g(M * N, 0.0f);
    auto at = [&](int i, int j) -> float& { return g[i * N + j]; };
    const float halfPi = 1.57079632679f;
    switch(tr.adaptMode.get()) {
        case 1:   // Wrap: L R L R L R  /  folding: input i to output i mod N
            if(M <= N) { for(int j = 0; j < N; j++) at(j % M, j) = 1.0f; }
            else       { for(int i = 0; i < M; i++) at(i, i % N) = 1.0f; }
            break;
        case 2:   // Blocks: L L L R R R  /  folding contiguous groups
            if(M <= N) { for(int j = 0; j < N; j++) at(std::min(M - 1, j * M / N), j) = 1.0f; }
            else       { for(int i = 0; i < M; i++) at(i, std::min(N - 1, i * N / M)) = 1.0f; }
            break;
        case 3:   // Stretch: equal-power interpolation across the outputs
            if(M == 1)      { for(int j = 0; j < N; j++) at(0, j) = 1.0f; }
            else if(N == 1) { for(int i = 0; i < M; i++) at(i, 0) = 1.0f; }
            else if(M <= N) {
                for(int j = 0; j < N; j++) {
                    const float x = (float)j * (M - 1) / (N - 1);
                    const int i0 = std::min(M - 2, (int)std::floor(x));
                    const float f = x - i0;
                    at(i0, j) += std::cos(f * halfPi);
                    at(i0 + 1, j) += std::sin(f * halfPi);
                }
            } else {
                for(int i = 0; i < M; i++) {
                    const float y = (float)i * (N - 1) / (M - 1);
                    const int j0 = std::min(N - 2, (int)std::floor(y));
                    const float f = y - j0;
                    at(i, j0) += std::cos(f * halfPi);
                    at(i, j0 + 1) += std::sin(f * halfPi);
                }
            }
            break;
        default:  // Direct
            for(int i = 0; i < std::min(M, N); i++) at(i, i) = 1.0f;
            break;
    }
    // Several inputs summed into one output: keep the power (1/sqrt(sum g^2))
    if(M > N) {
        for(int j = 0; j < N; j++) {
            float power = 0.0f;
            for(int i = 0; i < M; i++) power += at(i, j) * at(i, j);
            if(power > 1.0f) {
                const float k = 1.0f / std::sqrt(power);
                for(int i = 0; i < M; i++) at(i, j) *= k;
            }
        }
    }
    // Rotate the outputs
    const int r = ((tr.rotate.get() % N) + N) % N;
    if(r != 0) {
        std::vector<float> rotated(M * N, 0.0f);
        for(int i = 0; i < M; i++)
            for(int j = 0; j < N; j++) rotated[i * N + (j + r) % N] = at(i, j);
        g.swap(rotated);
    }
    return g;
}

void scMixerPro::dropAdapter(Track& tr, bool sendFree) {
    if(tr.adapt) {
        if(tr.liveServer) orderRemove(tr.liveServer, tr.adapt);
        if(sendFree) tr.adapt->free();
        delete tr.adapt;
        tr.adapt = nullptr;
    }
    if(tr.adaptBus) {
        if(sendFree) tr.adaptBus->free();
        delete tr.adaptBus;
        tr.adaptBus = nullptr;
    }
    tr.adaptInputs = 0;
    tr.adaptRunning = false;
    tr.sentMatrix.clear();
}

void scMixerPro::updateAdapter(Track& tr) {
    if(tr.isBus || !tr.synth || !tr.liveServer) return;   // applied when the synth is created
    ofxSCServer* server = tr.liveServer;
    const int M = sourceChannels(tr);
    tr.detectedInputs = M;
    const std::vector<float> matrix = adaptMatrix(tr, M);

    // The direct matrix is what the track already does on its own (it reads
    // the first N channels): no adapter, it costs nothing
    bool direct = true;
    for(int i = 0; i < M && direct; i++)
        for(int j = 0; j < currentChannels; j++)
            if(matrix[i * currentChannels + j] != (i == j ? 1.0f : 0.0f)) { direct = false; break; }

    if(direct) {
        if(tr.adapt && tr.adaptRunning) {
            tr.adapt->run(false);
            tr.adaptRunning = false;
            applyInputRouting(tr);
        }
        return;
    }

    if(!tr.adaptBus) tr.adaptBus = new ofxSCBus(RATE_AUDIO, currentChannels, server);
    const std::string def = "mixerProAdapt" + ofToString(M) + "_" + ofToString(currentChannels);
    if(!tr.adapt || tr.adaptInputs != M) {
        auto* adapt = new ofxSCSynth(def, server);
        adapt->set("in", tr.srcBus);
        adapt->set("out", tr.adaptBus->index);
        adapt->set("matrix", matrix);
        if(tr.adapt) {
            adapt->createAndRun(4, tr.adapt->nodeID, getActive());   // replace in place
            orderReplace(server, tr.adapt, adapt);
            delete tr.adapt;
        } else {
            ofxSCSynth* first = chainSynthAfter(tr, -1);              // head of the track's chain
            adapt->createAndRun(2, first->nodeID, getActive());        // addBefore
            orderInsertBefore(server, adapt, first);
        }
        tr.adapt = adapt;
        tr.adaptInputs = M;
    } else {
        if(matrix != tr.sentMatrix) tr.adapt->set("matrix", matrix);
        if(!tr.adaptRunning && getActive()) tr.adapt->run(true);
    }
    tr.sentMatrix = matrix;
    tr.adaptRunning = true;
    applyInputRouting(tr);
}

void scMixerPro::updateInsert(Track& tr) {
    if(!tr.synth || !tr.liveServer) return;   // applied when the synth is created
    ofxSCServer* server = tr.liveServer;
    const int variant = (tr.eq.get() ? 1 : 0) | (tr.dc.get() ? 2 : 0);

    if(variant == 0) {
        // Paused: costs nothing; the track reads its source directly again
        if(tr.insert && tr.insertRunning) {
            tr.insertRunning = false;
            applyInputRouting(tr);
            tr.insert->run(false);
        }
        return;
    }

    if(!tr.insertBus) tr.insertBus = new ofxSCBus(RATE_AUDIO, currentChannels, server);
    if(!tr.insert) {
        tr.insert = new ofxSCSynth(insertDefName(variant), server);
        tr.insert->set("in", chainInput(tr));
        tr.insert->set("out", tr.insertBus->index);
        sendEQ(tr);
        ofxSCSynth* before = chainSynthAfter(tr, 1);
        tr.insert->createAndRun(2, before->nodeID, getActive());
        orderInsertBefore(server, tr.insert, before);
    } else if(tr.insertVariant != variant) {
        auto* insert = new ofxSCSynth(insertDefName(variant), server);
        insert->set("in", chainInput(tr));
        insert->set("out", tr.insertBus->index);
        ofxSCSynth* old = tr.insert;
        tr.insert = insert;
        sendEQ(tr);
        insert->createAndRun(4, old->nodeID, getActive());   // replace in place
        orderReplace(server, old, insert);
        delete old;
    } else {
        tr.insert->set("in", chainInput(tr));
        if(getActive()) tr.insert->run(true);
    }
    tr.insertVariant = variant;
    tr.insertRunning = true;
    applyInputRouting(tr);
}

// ── Strip inserts (HP, Comp, Sat, Echo, Rvb, Width) ───────────────────────────────

ofParameter<bool>& scMixerPro::fxSwitch(Track& tr, int k) {
    switch(k) {
        case FX_HP:   return tr.hp;
        case FX_COMP: return tr.comp;
        case FX_SAT:  return tr.sat;
        case FX_ECHO: return tr.echo;
        case FX_WIDE: return tr.wide;
        default:      return tr.rvb;
    }
}

void scMixerPro::sendFx(Track& tr, int k) {
    switch(k) {
        case FX_HP:   sendHP(tr); break;
        case FX_COMP: sendComp(tr); break;
        case FX_SAT:  sendSat(tr); break;
        case FX_ECHO: sendEcho(tr); break;
        case FX_WIDE: sendWide(tr); break;
        default:      sendRvb(tr); break;
    }
}

// Switched on: create (first time) or resume, and route through it.
// Switched off: \on 0 (HP / Comp / Sat fade to dry, Echo / Rvb stop feeding
// their loop), and update() pauses it and routes around it once faded or
// rung out.
void scMixerPro::updateFx(Track& tr, int k) {
    if(!tr.synth || !tr.liveServer) return;   // applied when the synth is created
    ofxSCServer* server = tr.liveServer;
    FxStage& f = tr.fx[k];

    if(!fxSwitch(tr, k).get()) {
        if(f.synth && f.running && f.offAt < 0.0f) {
            f.offAt = ofGetElapsedTimef() + fxOffDelay(tr, k);
            sendFx(tr, k);   // on 0
        }
        return;
    }

    f.offAt = -1.0f;
    if(!f.bus) f.bus = new ofxSCBus(RATE_AUDIO, currentChannels, server);
    if(!f.synth) {
        ofxSCSynth* before = chainSynthAfter(tr, fxPos(k));
        f.synth = new ofxSCSynth(fxDefBase(k) + ofToString(currentChannels), server);
        f.synth->set("in", stageInput(tr, fxPos(k)));
        f.synth->set("out", f.bus->index);
        sendFx(tr, k);   // stored as /s_new arguments
        f.synth->createAndRun(2, before->nodeID, getActive());   // addBefore
        f.madeAt = ofGetElapsedTimef();
        orderInsertBefore(server, f.synth, before);
    } else {
        sendFx(tr, k);   // on 1: fades back in from where it was paused
        if(!f.running && getActive()) f.synth->run(true);
    }
    f.running = true;
    applyInputRouting(tr);
}

// How long a switched-off insert keeps running before it is paused
float scMixerPro::fxOffDelay(const Track& tr, int k) const {
    if(k == FX_RVB) return rvbTail(tr);
    if(k == FX_ECHO) {
        // repeats down to -60 dB: 60 / (-20 log10 feed) of them
        const float fb = ofClamp(tr.echoFeed.get(), 0.0f, 0.98f);
        const float repeats = fb < 0.01f ? 1.0f : std::min(200.0f, 3.0f / -std::log10(fb));
        return std::min(30.0f, echoDelaySec(tr) * (repeats + 1.0f) + 0.2f);
    }
    return 0.15f;
}

// How long a switched-off reverb keeps running: its tail down to -60 dB
float scMixerPro::rvbTail(const Track& tr) const {
    return std::min(30.0f, tr.rvbDecay.get() + tr.rvbPredelay.get() * 0.001f + 0.3f);
}

// Echo delay: seconds, or a note value (beats) at the node's tempo (max 4 s)
float scMixerPro::echoDelaySec(const Track& tr) const {
    if(!tr.echoBeats.get()) return ofClamp(tr.echoTime.get(), 0.005f, 4.0f);
    return ofClamp(tr.echoBeatVal.get() * 60.0f / std::max(1.0f, currentBpm), 0.005f, 4.0f);
}

void scMixerPro::setBpm(float bpm) {
    currentBpm = bpm;
    for(Track* tr : allStrips()) if(tr->echoBeats.get()) sendEcho(*tr);
}

void scMixerPro::processFxTimers() {
    const float now = ofGetElapsedTimef();
    for(Track* tr : allStrips()) {
        // An insert whose node the server does not have (its /s_new was lost
        // or refused, or the node was freed): routed through, it would silence
        // the strip, and its controls would go nowhere. Forget it; one that
        // is switched on is made again (twice at most, then switched off). Only
        // while the track synth itself is confirmed: then the server's node
        // notifications are reaching us.
        if(tr->synth && tr->liveServer && tr->synth->isCreated()) {
            for(int k = 0; k < FX_COUNT; k++) {
                FxStage& f = tr->fx[k];
                if(!f.synth) continue;
                if(f.synth->isCreated()) { f.revived = 0; continue; }
                const bool ended = f.synth->hasEnded();
                if(!ended && (f.madeAt < 0.0f || now - f.madeAt < 3.0f)) continue;
                const bool again = fxSwitch(*tr, k).get() && f.revived < 2;
                ofLogWarning("scMixerPro") << "\"" << tr->name << "\": the " << fxDefBase(k) << " insert (node "
                                           << f.synth->nodeID << ") " << (ended ? "ended on the server" : "was never created by the server")
                                           << (again ? "; making it again" : "; bypassed");
                orderRemove(tr->liveServer, f.synth);
                if(!ended) f.synth->free();   // in case it does exist: never two of them
                delete f.synth;
                f.synth = nullptr;
                f.running = false;
                f.offAt = -1.0f;
                f.madeAt = -1.0f;
                if(again) { f.revived++; updateFx(*tr, k); }
                else {
                    // given up: the switch shows it (not an insert that looks on and does nothing)
                    f.revived = 0;
                    applyInputRouting(*tr);
                    if(fxSwitch(*tr, k).get()) fxSwitch(*tr, k).set(false);
                }
            }
        }
        for(FxStage& f : tr->fx) {
            if(f.offAt < 0.0f || now < f.offAt) continue;
            f.offAt = -1.0f;
            if(!f.synth || !f.running || !tr->synth) continue;
            f.running = false;
            applyInputRouting(*tr);   // around it first, then pause: no gap
            f.synth->run(false);
        }
    }
    // Master stages: the same, then the master itself when nothing is left
    for(auto& [server, state] : serverStates) {
        MasterRuntime& m = state.master;
        bool changed = false;
        for(FxStage& f : m.st) {
            if(f.offAt < 0.0f || now < f.offAt) continue;
            f.offAt = -1.0f;
            if(!f.synth || !f.running) continue;
            f.running = false;
            changed = true;
        }
        if(!changed) continue;
        masterRouting(server);
        for(FxStage& f : m.st) if(f.synth && !f.running) f.synth->run(false);
        updateMaster(server);   // deactivates the master once every stage is off
    }
}

void scMixerPro::sendHP(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_HP].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("freq", ofClamp(tr.hpFreq.get(), 10.0f, 20000.0f));
    controls.set("slope", tr.hp24.get() ? 1.0f : 0.0f);
    controls.set("on", (tr.hp.get() && tr.fx[FX_HP].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendComp(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_COMP].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("threshold", tr.compThreshold.get());
    controls.set("ratio", std::max(1.0f, tr.compRatio.get()));
    controls.set("knee", std::max(0.0f, tr.compKnee.get()));
    controls.set("attack", std::max(0.01f, tr.compAttack.get()));
    controls.set("release", std::max(1.0f, tr.compRelease.get()));
    controls.set("makeup", tr.compMakeup.get());
    controls.set("automakeup", tr.compAuto.get() ? 1.0f : 0.0f);
    controls.set("rms", ofClamp(tr.compRms.get(), 0.0f, 1.0f));
    controls.set("schpf", ofClamp(tr.compHpf.get(), 10.0f, 2000.0f));
    controls.set("mix", ofClamp(tr.compMix.get(), 0.0f, 1.0f));
    controls.set("grBus", tr.vuBus ? tr.vuBus->index + currentChannels + 4 : -1);
    controls.set("on", (tr.comp.get() && tr.fx[FX_COMP].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendSat(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_SAT].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("drive", ofClamp(tr.satDrive.get(), 0.0f, 36.0f));
    controls.set("bias", ofClamp(tr.satBias.get(), 0.0f, 1.0f));
    controls.set("tone", ofClamp(tr.satTone.get(), 500.0f, 20000.0f));
    controls.set("output", ofClamp(tr.satOutput.get(), -24.0f, 24.0f));
    controls.set("autogain", tr.satAuto.get() ? 1.0f : 0.0f);
    controls.set("mix", ofClamp(tr.satMix.get(), 0.0f, 1.0f));
    controls.set("on", (tr.sat.get() && tr.fx[FX_SAT].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendWide(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_WIDE].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("width", ofClamp(tr.wideWidth.get(), 0.0f, 2.0f));
    controls.set("diffuse", ofClamp(tr.wideDiffuse.get(), 0.0f, 1.0f));
    controls.set("bassMono", tr.wideBassMono.get() ? 1.0f : 0.0f);
    controls.set("bassFreq", ofClamp(tr.wideBassFreq.get(), 20.0f, 1000.0f));
    controls.set("on", (tr.wide.get() && tr.fx[FX_WIDE].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendEcho(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_ECHO].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("delay", echoDelaySec(tr));
    controls.set("feed", ofClamp(tr.echoFeed.get(), 0.0f, 0.98f));
    controls.set("cutoff", ofClamp(tr.echoCutoff.get(), 12.0f, 130.0f));
    controls.set("resonance", ofClamp(tr.echoResonance.get(), 0.0f, 0.9f));
    controls.set("filtertype", (float)ofClamp(tr.echoFilter.get(), 0, 3));
    controls.set("pingpong", ofClamp(tr.echoPingPong.get(), 0.0f, 1.0f));
    controls.set("pingmode", (float)ofClamp(tr.echoPingPongMode.get(), 0, 5));
    controls.set("mix", ofClamp(tr.echoMix.get(), 0.0f, 1.0f));
    controls.set("on", (tr.echo.get() && tr.fx[FX_ECHO].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

void scMixerPro::sendRvb(Track& tr) {
    ofxSCSynth* s = tr.fx[FX_RVB].synth;
    if(!s) return;
    scSynthControlBatch controls(s, tr.liveServer);
    controls.set("mix", ofClamp(tr.rvbMix.get(), 0.0f, 1.0f));
    controls.set("decay", std::max(0.05f, tr.rvbDecay.get()));
    controls.set("size", ofClamp(tr.rvbSize.get(), 0.0f, 60.0f));
    controls.set("predelay", ofClamp(tr.rvbPredelay.get(), 0.0f, 500.0f));
    controls.set("position", ofClamp(tr.rvbPosition.get(), 0.0f, 1.0f));
    controls.set("spread", ofClamp(tr.rvbSpread.get(), -1.0f, 1.0f));
    controls.set("lowpass", ofClamp(tr.rvbLowpass.get(), 20.0f, 20000.0f));
    controls.set("highdamp", ofClamp(tr.rvbHighDamp.get(), 0.0f, 60.0f));
    controls.set("lowdamp", ofClamp(tr.rvbLowDamp.get(), 0.0f, 60.0f));
    controls.set("modfreq", ofClamp(tr.rvbModFreq.get(), 0.001f, 20.0f));
    controls.set("spin", ofClamp(tr.rvbSpin.get(), 0.0f, 20.0f));
    controls.set("wander", ofClamp(tr.rvbWander.get(), 0.0f, 20.0f));
    controls.set("on", (tr.rvb.get() && tr.fx[FX_RVB].offAt < 0.0f) ? 1.0f : 0.0f);
    controls.send();
}

// Fader times Gain Vec (a missing entry counts as 1)
void scMixerPro::sendLevel(Track& tr) {
    if(!tr.synth) return;
    const auto& v = gainVec.get();
    const float g = (!tr.isBus && tr.index < (int)v.size()) ? v[tr.index] : 1.0f;
    tr.synth->setMultiple("level", ofClamp(tr.level.get(), 0.0f, kTrackMaxGain) * ofClamp(g, 0.0f, 2.0f), currentChannels);
}

void scMixerPro::sendMasterLevel(Track& tr) {
    if(!tr.synth) return;
    if(routedToBus(tr) || routedToFx(tr)) {   // the bus (or the FX strips) applies the master level
        tr.synth->setMultiple("masterLevel", 1.0f, currentChannels);
        return;
    }
    const auto& m = masterLevel.get();
    if(m.size() <= 1) {
        tr.synth->setMultiple("masterLevel", m.empty() ? 1.0f : ofClamp(m[0], 0.0f, 2.0f), currentChannels);
    } else {
        vector<float> v(currentChannels);
        for(int c = 0; c < currentChannels; c++) v[c] = ofClamp(m[std::min(c, (int)m.size() - 1)], 0.0f, 2.0f);
        tr.synth->set("masterLevel", v);
    }
}

void scMixerPro::sendEQ(Track& tr) {
    if(!tr.insert || !(tr.insertVariant & 1)) return;
    scSynthControlBatch controls(tr.insert, tr.liveServer);
    for(int b = 0; b < scEQEditor::NUM_BANDS; b++) {
        const std::string k = "b" + ofToString(b + 1);
        controls.set(k + "gain", tr.eqGain[b].get());
        controls.set(k + "freq", tr.eqFreq[b].get());
        // As GrainBox / Graphic EQ: shelves take rs = 1/S, kept where the
        // shelf stays defined; peaks take rq = 1/Q
        if(scEQEditor::isShelf(b))
            controls.set(k + "slope", 1.0f / scEQEditor::safeShelfSlope(tr.eqShape[b].get(), tr.eqGain[b].get()));
        else
            controls.set(k + "rq", 1.0f / std::max(0.01f, tr.eqShape[b].get()));
    }
    controls.send();
}

void scMixerPro::sendAll(Track& tr) {
    if(!tr.synth) return;
    ofxSCServer* server = tr.liveServer;
    tr.synth->set("out", trackOutBus(tr));
    if(tr.vuBus) tr.synth->set("vuBus", tr.vuBus->index);
    tr.synth->set("vuAttackTime", vuAttack.get());
    tr.synth->set("vuReleaseTime", vuRelease.get());
    tr.synth->set("balance", ofClamp(tr.balance.get(), -1.0f, 1.0f));
    sendLevel(tr);
    sendMasterLevel(tr);
    tr.sentMute = isSilenced(tr) ? 1.0f : 0.0f;
    tr.synth->set("mute", tr.sentMute);
    tr.synth->set("mgate", ofClamp(tr.muteGate.get(), 0.0f, 1.0f));
    tr.synth->set("mglide", std::max(0.0f, tr.muteGlideMs) * 0.001f);
    applyInputRouting(tr);
    sendEQ(tr);
    for(int k = 0; k < FX_COUNT; k++) sendFx(tr, k);
    sendSidechainShape(tr);
    // The source bus / key are sent by update() (the source may not exist yet)
    tr.synth->set("scBus", -1);
    tr.synth->set("scKey", 0.0f);
    tr.sentScBus = -1;
    tr.sentScKey = 0.0f;
    tr.sentScGain = -1.0f;   // update() sends it
    tr.sentScBusMore.fill(-2);
    tr.sentScGainMore.fill(-1.0f);
    tr.sentScKeyMore = -1.0f;
}

// The strip's sources, the first one (SC Source) first: existing tracks, not
// the strip itself (a submaster or return may duck to any track), no repeats.
int scMixerPro::sidechainSources(const Track& tr, std::array<int, MAX_SC_SOURCES>& out) const {
    int count = 0;
    auto add = [&](int oneBased) {
        const int s = oneBased - 1;
        if(s < 0 || s >= (int)tracks.size() || count >= MAX_SC_SOURCES) return;
        if(!tr.isBus && s == tr.index) return;
        if(std::find(out.begin(), out.begin() + count, s) == out.begin() + count) out[count++] = s;
    };
    add(tr.scSource.get());
    for(int m : tr.scMore) add(m);
    return count;
}

void scMixerPro::setSidechainMore(Track& tr, const ofJson& list) {
    tr.scMore.clear();
    if(!list.is_array()) return;
    for(const auto& v : list) {
        if(!v.is_number()) continue;
        const int s = ofClamp(static_cast<int>(std::lround(v.get<double>())), 0, MAX_TRACKS);
        if(s > 0 && (int)tr.scMore.size() < MAX_SC_SOURCES - 1 &&
           std::find(tr.scMore.begin(), tr.scMore.end(), s) == tr.scMore.end()) tr.scMore.push_back(s);
    }
}

void scMixerPro::sendSidechainShape(Track& tr) {
    if(!tr.synth) return;
    scSynthControlBatch controls(tr.synth, tr.liveServer);
    controls.set("scStrength", ofClamp(tr.scStrength.get(), 0.0f, 1.0f));
    controls.set("scAttack", std::max(0.1f, tr.scAttack.get()));
    controls.set("scRelease", std::max(0.1f, tr.scRelease.get()));
    controls.set("scThresh", ofClamp(std::pow(10.0f, tr.scThreshold.get() / 20.0f), 0.0001f, 1.0f));
    controls.send();
}

// Each target chooses which source tap to read. On the same server both taps
// remain SC control-rate; across servers the chosen held key is relayed.
// The first source goes through scBus / scKey / scGain, the others through
// scBusMore / scGainMore / scKeyMore (mixerpro.scd: the loudest key ducks).
void scMixerPro::routeSidechains() {
    for(auto& tr : tracks) tr->keyNeededMask = 0;
    forEachStrip([&](Track* trp) {
        Track& tr = *trp;
        const int tap = tr.scKeyTap.get() == 1 ? 1 : 0;
        std::array<int, MAX_SC_SOURCES> sources;
        const int count = tr.scStrength.get() > 0.0f ? sidechainSources(tr, sources) : 0;
        tr.scMode = 0;
        // Post: the source as heard -- through its submaster too (muted or
        // silenced by solo: no ducking; its fader scales the key)
        auto gainOf = [&](Track& src) {
            if(tap != 1 || !routedToBus(src)) return 1.0f;
            const Track* b = busFor(src);
            return isSilenced(*b) ? 0.0f : ofClamp(b->level.get(), 0.0f, kTrackMaxGain);
        };
        // (returns the key's control bus, or -1 for a relayed source)
        auto busOf = [&](Track& src) {
            if(tr.synth && src.synth && src.vuBus && src.liveServer == tr.liveServer) {
                if(tr.scMode == 0) tr.scMode = 1;
                return src.vuBus->index + currentChannels + tap;
            }
            tr.scMode = 2;
            if(tr.synth) src.keyNeededMask |= 1 << tap;
            return -1;
        };
        Track* src = count > 0 ? tracks[sources[0]].get() : nullptr;
        const int bus = src ? busOf(*src) : -1;
        tr.scFirstRelay = src && bus < 0 ? src->index : -1;
        if(tr.synth && bus != tr.sentScBus) {
            tr.synth->set("scBus", bus);
            tr.sentScBus = bus;
        }
        const float gain = src ? gainOf(*src) : 1.0f;
        if(tr.synth && std::abs(gain - tr.sentScGain) > 1e-4f){
            tr.synth->set("scGain", gain);
            tr.sentScGain = gain;
        }
        // The other sources
        std::array<int, 3> moreBus{{-1, -1, -1}};
        std::array<float, 3> moreGain{{1.0f, 1.0f, 1.0f}};
        tr.scMoreRelay.fill(-1);
        for(int k = 1; k < count; k++) {
            Track& more = *tracks[sources[k]];
            moreBus[k - 1] = busOf(more);
            moreGain[k - 1] = gainOf(more);
            if(moreBus[k - 1] < 0) {
                tr.scMoreRelay[k - 1] = more.index;
                tr.scMoreRelayGain[k - 1] = moreGain[k - 1];
            }
        }
        if(!tr.synth) return;
        if(moreBus != tr.sentScBusMore) {
            tr.synth->set("scBusMore", std::vector<int>(moreBus.begin(), moreBus.end()));
            tr.sentScBusMore = moreBus;
        }
        bool gainChanged = false;
        for(int k = 0; k < 3; k++) if(std::abs(moreGain[k] - tr.sentScGainMore[k]) > 1e-4f) gainChanged = true;
        if(gainChanged) {
            tr.synth->set("scGainMore", std::vector<float>(moreGain.begin(), moreGain.end()));
            tr.sentScGainMore = moreGain;
        }
    });
}

void scMixerPro::sendSidechainKeys() {
    forEachStrip([&](Track* trp) {
        Track& tr = *trp;
        if(!tr.synth) return;
        const int tap = tr.scKeyTap.get() == 1 ? 1 : 0;
        auto heldKey = [&](int s) {
            return s >= 0 && s < (int)tracks.size() && tracks[s]->synth ? tracks[s]->key[tap] : 0.0f;
        };
        float key = 0.0f, keyMore = 0.0f;
        if(tr.scMode == 2) {
            key = heldKey(tr.scFirstRelay);
            // (their gains here: scGainMore belongs to the same-server ones)
            for(int k = 0; k < 3; k++) keyMore = std::max(keyMore, heldKey(tr.scMoreRelay[k]) * tr.scMoreRelayGain[k]);
        }
        if(std::abs(key - tr.sentScKey) > 1e-4f) {
            tr.synth->set("scKey", key);
            tr.sentScKey = key;
        }
        if(std::abs(keyMore - tr.sentScKeyMore) > 1e-4f) {
            tr.synth->set("scKeyMore", keyMore);
            tr.sentScKeyMore = keyMore;
        }
    });
}

void scMixerPro::resendParametersForNRT() {
    for(Track* tr : allStrips()) if(tr->synth) sendAll(*tr);
    for(auto& [server, state] : serverStates)
        for(int k = 0; k < MST_COUNT; k++) sendMasterStage(server, k);
}

void scMixerPro::activate() {
    for(Track* tr : allStrips()) {
        if(tr->synth) tr->synth->run(true);
        if(tr->insert && tr->insertRunning) tr->insert->run(true);
        for(auto& f : tr->fx) if(f.synth && f.running) f.synth->run(true);
        if(tr->sendSynth && tr->sendRunning) tr->sendSynth->run(true);
        if(tr->adapt && tr->adaptRunning) tr->adapt->run(true);
    }
    for(auto& [server, state] : serverStates) {
        for(auto& f : state.master.st) if(f.synth && f.running) f.synth->run(true);
        if(state.master.out && state.master.outRunning) state.master.out->run(true);
    }
}

void scMixerPro::deactivate() {
    for(Track* tr : allStrips()) {
        if(tr->synth) tr->synth->run(false);
        if(tr->insert) tr->insert->run(false);
        for(auto& f : tr->fx) if(f.synth) f.synth->run(false);
        if(tr->sendSynth) tr->sendSynth->run(false);
        if(tr->adapt) tr->adapt->run(false);
    }
    for(auto& [server, state] : serverStates) {
        for(auto& f : state.master.st) if(f.synth) f.synth->run(false);
        if(state.master.out) state.master.out->run(false);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// serverManager interface
// ════════════════════════════════════════════════════════════════════════════

void scMixerPro::buildSynth(ofxSCServer* server) {
    // Anything still live here belongs to a server life that has ended (a
    // reboot clears the graph without freeing the nodes): forget it without
    // freeing, its node IDs and bus addresses are gone.
    for(Track* tr : allStrips()) if(tr->liveServer == server) destroyRuntime(*tr, false);
    destroyMaster(server, false);
    serverStates[server].order.clear();
}

void scMixerPro::createSynth(ofxSCServer* server) {
    auto& state = serverStates[server];
    state.active = true;
    state.placedBefore = -1;   // created in place by the graph build (not moved before a node)
    const int k = serverIndexOf(server);
    // Each at the head: created last-to-first, they end up in track order
    for(int t = (int)tracks.size() - 1; t >= 0; t--) {
        if(tracks[t]->server == k) createRuntime(*tracks[t], server);
    }
    // Then the buses, each after everything else (in bus order), the returns
    // and the master section
    for(auto& b : buses) if(b->server == k) createRuntime(*b, server);
    for(auto& r : returns) if(r->server == k) createRuntime(*r, server);
    updateMaster(server);
    refreshTrackOutputs();
}

void scMixerPro::free(ofxSCServer* server) {
    for(Track* tr : allStrips()) if(tr->liveServer == server) destroyRuntime(*tr, true);
    destroyMaster(server, true);
    auto& state = serverStates[server];
    state.order.clear();
    state.placedBefore = -1;
    state.active = false;
    // Following, and the server running the strips no longer builds this
    // node: any other server still reaching it walks again and takes them.
    if(server == followServer) {
        followServer = nullptr;
        for(auto* manager : servers)
            if(manager && manager->getServer() != server && serverStates[manager->getServer()].active) manager->requestRecomputeGraph();
    }
}

scMixerPro::MorphHint scMixerPro::inspectorMorphHint(const ofAbstractParameter& p) const {
    if(p.getName() == followGraphServer.getName()) return MorphHint::Structural;
    return scNode::inspectorMorphHint(p);
}

void scMixerPro::moveSynthBefore(ofxSCServer* server, int nodeID) {
    // Every parameter is sent as it changes; the bus wiring was just sent by
    // setOutputBus / setInputBus. Only the execution order is left.
    serverStates[server].placedBefore = nodeID;
    auto& order = serverStates[server].order;
    int target = nodeID;
    for(auto it = order.rbegin(); it != order.rend(); ++it) {
        if(!*it) continue;
        (*it)->moveBefore(target);
        target = (*it)->nodeID;
    }
}

int scMixerPro::getLastSynthID(ofxSCServer* server) {
    auto it = serverStates.find(server);
    if(it == serverStates.end() || it->second.order.empty()) return -1;
    return it->second.order.front()->nodeID;
}

void scMixerPro::setOutputBus(ofxSCServer* server, int index, int bus) {
    serverStates[server].outputBuses[index] = bus;
    if(index >= (int)servers.size()) {
        // An FX output: the strips routed to it write there now.
        const int slot = index - (int)servers.size();
        for(Track* tr : allStrips())
            if(tr->fxRoute == slot && tr->liveServer == server && tr->synth) {
                tr->synth->set("out", trackOutBus(*tr));
                sendMasterLevel(*tr);
            }
        return;
    }
    if(index != serverIndexOf(server)) return;
    for(Track* tr : allStrips()) if(tr->liveServer == server && tr->synth) tr->synth->set("out", trackOutBus(*tr));
    if(MasterRuntime& m = serverStates[server].master; m.out) m.out->set("out", bus);
}

int scMixerPro::getOutputBusIndex(ofxSCServer* server, int index) {
    auto it = serverStates.find(server);
    if(it == serverStates.end()) return -1;
    auto bus = it->second.outputBuses.find(index);
    return bus != it->second.outputBuses.end() ? bus->second : -1;
}

void scMixerPro::setInputBus(ofxSCServer* server, scNode* node, int bus) {
    // A source can feed several tracks, through several of its outputs: match
    // the port, not only the node
    // Recorded for the tracks of this server even before their synths exist:
    // when the graph is first built (a preset load) serverManager sends the
    // input buses before createSynth.
    const int k = serverIndexOf(server);
    for(size_t t = 0; t < tracks.size() && t < availableInputs.size(); t++) {
        Track& tr = *tracks[t];
        if(tr.server != k) continue;
        if(availableInputs[t]->getNodeRef() != node) continue;
        if(availableInputs[t]->getBusIndex(server) != bus) continue;
        tr.srcBus = bus;
        if(tr.liveServer == server) applyInputRouting(tr);
    }
}

void scMixerPro::resetInputBusses(ofxSCServer* server, int targetBus) {
    serverStates[server].silentBus = targetBus;
    const int k = serverIndexOf(server);
    for(auto& tr : tracks) {
        if(tr->server != k) continue;
        tr->srcBus = targetBus;
        if(tr->liveServer == server) applyInputRouting(*tr);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Publishing (same behaviour as GrainBox / BeatRepeat Pro)
// ════════════════════════════════════════════════════════════════════════════


#if OFXOCEANODESC_HAS_TIMELINE
namespace {
using TimelineRef = ofxOceanodeTimelineManager::TimelineRef;
// The timelines a node's parameters can go on: those of its canvas and of
// every canvas around it, from the root down (a timeline drives what is
// inside its canvas). `canvases` gets the canvases walked, the node's last.
std::vector<TimelineRef> eligibleTimelines(ofxOceanodeTimelineManager& timeline, const std::string& parents,
                                           std::vector<std::string>* canvases = nullptr) {
    std::vector<std::string> walked{std::string()};
    for(size_t at = parents.find(" / "); ; at = parents.find(" / ", at + 3)) {
        const std::string prefix = at == std::string::npos ? parents : parents.substr(0, at);
        if(!prefix.empty() && prefix != "Canvas" && prefix != "0" && std::find(walked.begin(), walked.end(), prefix) == walked.end())
            walked.push_back(prefix);
        if(at == std::string::npos) break;
    }
    std::vector<TimelineRef> refs;
    for(const auto& canvas : walked)
        for(const auto& ref : timeline.timelinesOfCanvas(canvas)) refs.push_back(ref);
    if(canvases != nullptr) *canvases = walked;
    return refs;
}
std::string timelineLabel(const ofxOceanodeTimelineManager& timeline, const TimelineRef& ref) {
    const bool root = ref.canvas.empty() || ref.canvas == "Canvas" || ref.canvas == "0";
    return (root ? std::string() : ref.canvas + " > ") + timeline.timelineName(ref);
}
} // namespace
#endif

void scMixerPro::update(ofEventArgs&) {
    processFxTimers();
    // a binding removed in the timeline itself: its hidden parameter goes
    if(!timelineKeys.empty() && ofGetElapsedTimef() >= nextTimelinePrune) {
        nextTimelinePrune = ofGetElapsedTimef() + 1.0f;
        pruneTimelineKeys();
    }
    if(pendingDelete >= 0) {
        const int k = pendingDelete;
        pendingDelete = -1;
        if(k < (int)tracks.size() && tracks.size() > 1) {
            std::vector<int> order;
            for(int t = 0; t < (int)tracks.size(); t++) if(t != k) order.push_back(t);
            reorderTracks(order);
        }
    }
    if(pendingMoveFrom >= 0) {
        const int from = pendingMoveFrom, to = pendingMoveTo;
        pendingMoveFrom = pendingMoveTo = -1;
        if(from < (int)tracks.size() && to >= 0 && to < (int)tracks.size() && from != to) {
            std::vector<int> order;
            for(int t = 0; t < (int)tracks.size(); t++) order.push_back(t);
            order.erase(order.begin() + from);
            order.insert(order.begin() + to, from);
            reorderTracks(order);
        }
    }
    if(pendingTrackCount > 0) {
        const int count = pendingTrackCount;
        pendingTrackCount = -1;
        setTrackCount(count);
    }
    if(pendingBusCount >= 0) {
        const int count = pendingBusCount;
        pendingBusCount = -1;
        setBusCount(count);
    }
    if(pendingReturnCount >= 0) {
        const int count = pendingReturnCount;
        pendingReturnCount = -1;
        setReturnCount(count);
    }
    if(pendingTrackLabelsUpdate) {
        pendingTrackLabelsUpdate = false;
        syncTrackInputNames();
        syncFaderNames();
    }
    if(pendingFaderUpdate) {
        pendingFaderUpdate = false;
        updateFaders();
    }
    // (A meter outside the window, through stripLevel, counts as looking.)
    const bool visible = windowVisible || ofGetElapsedTimef() < metersWantedUntil;
    windowVisible = false;   // set again by draw() while the window is shown
    // Meters are only read while someone looks at them, or while a VU is
    // published as a node output
    bool vuPublished = false;
    for(const auto& key : publishedKeys) {
        auto action = publishActions.find(key);
        if(action != publishActions.end() && action->second.output) { vuPublished = true; break; }
    }
    // A source's channel count can change (its N Chan, a new connection)
    for(auto& tr : tracks) {
        if(!tr->synth) continue;
        if(sourceChannels(*tr) != tr->detectedInputs) updateAdapter(*tr);
    }

    routeSidechains();
    updateSourcePausing();
    bool keysNeeded = false;
    for(auto& tr : tracks) if(tr->keyNeededMask) { keysNeeded = true; break; }
    const bool meters = visible || vuPublished;
    if(!meters && !keysNeeded) { sendSidechainKeys(); return; }
    // Display meters need 30 Hz; published values and cross-server
    // sidechain keys keep their existing per-frame cadence.
    const float now = ofGetElapsedTimef();
    const bool readMeters = vuPublished || (visible && now >= nextMeterRead);
    if(readMeters) nextMeterRead = now + 1.0f / 30.0f;

    const float dt = std::min(0.1f, (float)ofGetLastFrameTime());
    forEachStrip([&](Track* tr) {
        if(tr->vuBus && tr->synth) {
            if(meters || tr->keyNeededMask) {
                const auto& v = tr->vuBus->readValues;
                for(int c = 0; c < currentChannels && c < (int)tr->vu.size(); c++)
                    tr->vu[c] = c < (int)v.size() && std::isfinite(v[c]) ? v[c] : 0.0f;
                for(int tap = 0; tap < 2; ++tap) {
                    const int k = currentChannels + 2 + tap;
                    tr->key[tap] = k < (int)v.size() && std::isfinite(v[k]) ? ofClamp(v[k], 0.0f, 4.0f) : 0.0f;
                }
                const int g = currentChannels + 4;
                tr->gr = (tr->fx[FX_COMP].running && g < (int)v.size() && std::isfinite(v[g])) ? ofClamp(v[g], 0.0f, 60.0f) : 0.0f;
                if(readMeters) tr->vuBus->requestValues();
                else if(tr->keyNeededMask && tr->liveServer) {
                    const int firstTap = (tr->keyNeededMask & 1) ? 0 : 1;
                    const int count = tr->keyNeededMask == 3 ? 2 : 1;
                    tr->liveServer->requestControlValues(
                        tr->vuBus->index + currentChannels + 2 + firstTap, count);
                }
            }
        } else {
            std::fill(tr->vu.begin(), tr->vu.end(), 0.0f);
            tr->key = {0.0f, 0.0f};
        }
        if(meters) updatePeaks(tr->vu, tr->peak, tr->peakAge, dt);
    });
    sendSidechainKeys();
    if(!meters) return;

    // Master: the audible tracks summed, times the master level (as the
    // PolyMixer's master meter); a server with the master section on is
    // metered after it (MasterOut)
    masterVU.assign(currentChannels, 0.0f);
    const auto& m = masterLevel.get();
    for(auto& [server, state] : serverStates) {
        MasterRuntime& mr = state.master;
        if(!(mr.active && mr.vuBus)) continue;
        const auto& v = mr.vuBus->readValues;
        mr.vu.assign(currentChannels, 0.0f);
        for(int c = 0; c < currentChannels && c < (int)v.size(); c++) mr.vu[c] = std::isfinite(v[c]) ? v[c] : 0.0f;
        if(readMeters) mr.vuBus->requestValues();
    }
    auto meteredAfterMaster = [this](const Track& tr) {
        auto it = serverStates.find(tr.liveServer);
        return it != serverStates.end() && it->second.master.active;
    };
    // (tracks into a running bus are counted through the bus)
    forEachStrip([&](Track* tr) {
        if(!tr->synth || isSilenced(*tr) || routedToBus(*tr) || meteredAfterMaster(*tr)) return;
        for(int c = 0; c < currentChannels && c < (int)tr->vu.size(); c++) masterVU[c] += tr->vu[c];
    });
    for(int c = 0; c < currentChannels; c++) {
        const float level = m.empty() ? 1.0f : m[std::min(c, (int)m.size() - 1)];
        masterVU[c] = masterVU[c] * level;
    }
    for(auto& [server, state] : serverStates)
        if(state.master.active)
            for(int c = 0; c < currentChannels && c < (int)state.master.vu.size(); c++) masterVU[c] += state.master.vu[c];
    for(float& v : masterVU) v = ofClamp(v, 0.0f, 2.0f);
    updatePeaks(masterVU, masterPeak, masterPeakAge, dt);

    if(vuPublished) {
        for(Track* tr : allStrips()) if(isPublished(tr->vuOut.getEscapedName())) tr->vuOut = tr->vu;
        if(isPublished(masterVuOut.getEscapedName())) masterVuOut = masterVU;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Presets
// ════════════════════════════════════════════════════════════════════════════

// A number in a strip's JSON, or def where there is none: NaN and inf are
// written as null, and a null read with get<float>() throws. The strips of a
// mixer load in one try block, so one such value used to leave every later
// strip on its defaults (level 1: a track mixed at -14 dB came back at 0 dB).
static float stripNum(const ofJson& j, float def) {
    if(j.is_number()) return j.get<float>();
    if(j.is_boolean()) return j.get<bool>() ? 1.0f : 0.0f;
    return def;
}
static int stripInt(const ofJson& j, int def) {
    return j.is_number() ? (int)std::lround(j.get<double>()) : def;
}
static bool stripBool(const ofJson& j, bool def) {
    if(j.is_boolean()) return j.get<bool>();
    if(j.is_number()) return j.get<double>() != 0.0;
    return def;
}
template<typename T>
static T stripVal(const ofJson& j, const char* key, T def) {
    if(!j.is_object() || !j.contains(key)) return def;
    const ofJson& v = j[key];
    if constexpr(std::is_same_v<T, bool>) return stripBool(v, def);
    else if constexpr(std::is_same_v<T, int>) return stripInt(v, def);
    else if constexpr(std::is_same_v<T, std::string>) return v.is_string() ? v.get<std::string>() : def;
    else return (T)stripNum(v, (float)def);
}

// ════════════════════════════════════════════════════════════════════════════
// MacroMixer sound morph (see the header)
// ════════════════════════════════════════════════════════════════════════════

namespace {
// The parameter's type decides: ofClamp returns float for an int control too
template<typename T, typename U> void setIfChanged(ofParameter<T>& p, U v) { const T value = static_cast<T>(v); if(p.get() != value) p.set(value); }
// Frequencies and times glide geometrically; everything else linearly.
bool morphLogKey(const std::string& key, const std::string& parent, int index) {
    static const std::set<std::string> keys{"freq", "decay", "size", "predelay", "attack", "release", "delay",
                                            "cutoff", "hpf", "lowpass", "modrate", "tone", "bassFreq"};
    if(keys.count(key)) return true;
    if(parent == "bands" && (index == 0 || index == 2)) return true;      // band frequency and Q
    if(parent == "sidechain" && (index == 2 || index == 3)) return true;  // attack, release
    return false;
}
// Blends two saved blocks of the same shape: floats glide, integers (modes,
// counts, routing), switches and strings take the target's value from half
// way, and anything only one side has is the target's.
ofJson blendMorphJson(const ofJson& a, const ofJson& b, float t, bool switched,
                      const std::string& key = "", const std::string& parent = "", int index = -1) {
    if(a.is_object() && b.is_object()) {
        ofJson out = b;
        for(auto it = b.begin(); it != b.end(); ++it)
            if(a.contains(it.key())) out[it.key()] = blendMorphJson(a.at(it.key()), it.value(), t, switched, it.key(), key, -1);
        return out;
    }
    if(a.is_array() && b.is_array() && a.size() == b.size()) {
        ofJson out = ofJson::array();
        for(size_t i = 0; i < b.size(); i++) out.push_back(blendMorphJson(a[i], b[i], t, switched, "", key, (int)i));
        return out;
    }
    if(a.is_number_float() && b.is_number()) {
        const double x = a.get<double>(), y = b.get<double>();
        if(morphLogKey(key, parent, index) && x > 0.0 && y > 0.0) return std::exp(std::log(x) + (std::log(y) - std::log(x)) * t);
        return x + (y - x) * t;
    }
    return switched ? b : a;
}
}

// ════════════════════════════════════════════════════════════════════════════
// Window
// ════════════════════════════════════════════════════════════════════════════

float scMixerPro::ampToDb(float amp) { return amp <= 1e-6f ? -120.0f : 20.0f * std::log10(amp); }

// Fader / meter scale: -60 dB at the bottom (0 = silence) to +6 dB at the top
float scMixerPro::gainToPos(float gain) {
    if(gain <= 1e-6f) return 0.0f;
    return ofClamp((ampToDb(gain) + 60.0f) / 66.0f, 0.0f, 1.0f);
}

namespace {
ofxOceanodeNode* findOceanodeNode(ofxOceanodeContainer* container, ofxOceanodeNodeModel* model) {
    if(!container || !model) return nullptr;
    for(auto* n : container->getAllModules()) {
        if(!n) continue;
        if(&n->getNodeModel() == model) return n;
        if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&n->getNodeModel()))
            if(auto* found = findOceanodeNode(macro->getContainer().get(), model)) return found;
    }
    return nullptr;
}
}



namespace {
// A float slider with the publish menu, for the panels
template<typename F>
void panelSlider(const char* name, ofParameter<float>& p, const char* format, ImGuiSliderFlags flags, float width,
                 const char* tip, F&& publish) {
    float v = p.get();
    ImGui::SetNextItemWidth(width);
    if(ImGui::SliderFloat(name, &v, p.getMin(), p.getMax(), format, flags)) p.set(v);
    publish(p.getEscapedName());
    if(tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
}
}

// The rest of scMixerPro's member functions, by subject (same translation unit)
#include "scMixerProWindow.inl"
#include "scMixerProPresets.inl"
#include "scMixerProPublish.inl"
