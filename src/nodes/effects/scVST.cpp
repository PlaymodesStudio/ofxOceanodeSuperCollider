//
//  scVST.cpp
//  ofxOceanodeSupercollider
//
//  Created by Eduard Frigola on 23/8/24.
//  Extended by Santi Vilanova on 25/7/25.
//

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "scVST.h"
#include "../boxSynths/shared/scGlobalPitch.h"
#include "ofxSCSynth.h"
#include "imgui.h"
#include "ofxOceanodeShared.h"
#include "../boxSynths/shared/scKeyboardPiano.h"
#include "ofxOceanodeContainer.h"
#include "ofxOceanodeNode.h"
#include "ofxOceanodeNodeGui.h"
#include "ofxOceanodeNodeMacro.h"
#include "imgui_internal.h"
#include <algorithm>
#include <limits>
#include <cmath>
#include <set>
#include <unordered_set>
#include <vector>
#include <fstream>
#ifdef TARGET_OSX
#include <ApplicationServices/ApplicationServices.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <sys/sysctl.h>
#include <unistd.h>
#endif

namespace {
#ifdef TARGET_OSX
// Physical macOS key codes (Carbon kVK_ANSI_*) of the keyboard piano keys, so
// the layout matches ImGui's physical keys (Semicolon is ñ on Spanish keyboards).
int macKeyCode(ImGuiKey key){
	switch(key){
		case ImGuiKey_A: return 0;   case ImGuiKey_S: return 1;   case ImGuiKey_D: return 2;
		case ImGuiKey_H: return 4;   case ImGuiKey_G: return 5;   case ImGuiKey_Z: return 6;
		case ImGuiKey_X: return 7;   case ImGuiKey_C: return 8;   case ImGuiKey_V: return 9;
		case ImGuiKey_B: return 11;  case ImGuiKey_Q: return 12;  case ImGuiKey_W: return 13;
		case ImGuiKey_E: return 14;  case ImGuiKey_R: return 15;  case ImGuiKey_Y: return 16;
		case ImGuiKey_T: return 17;  case ImGuiKey_2: return 19;  case ImGuiKey_3: return 20;
		case ImGuiKey_6: return 22;  case ImGuiKey_5: return 23;  case ImGuiKey_9: return 25;
		case ImGuiKey_7: return 26;  case ImGuiKey_0: return 29;  case ImGuiKey_O: return 31;
		case ImGuiKey_U: return 32;  case ImGuiKey_I: return 34;  case ImGuiKey_P: return 35;
		case ImGuiKey_L: return 37;  case ImGuiKey_J: return 38;  case ImGuiKey_Semicolon: return 41;
		case ImGuiKey_Comma: return 43; case ImGuiKey_N: return 45; case ImGuiKey_M: return 46;
		case ImGuiKey_Period: return 47;
		case ImGuiKey_DownArrow: return 125; case ImGuiKey_UpArrow: return 126;
		default: return -1;
	}
}

// The keyboard tap (below) mirrors the key state, needing only Accessibility.
// Until it exists, polling the HID state works only with Input Monitoring.
CFMachPortRef editorKeysTap = nullptr;
std::array<bool, 128> tapKeysDown{};
CGEventFlags tapFlags = 0;

bool macKeyDown(ImGuiKey key){
	const int code = macKeyCode(key);
	if(code < 0) return false;
	if(editorKeysTap) return tapKeysDown[code];
	return CGEventSourceKeyState(kCGEventSourceStateHIDSystemState, static_cast<CGKeyCode>(code));
}

CGEventFlags macModifierFlags(){
	return editorKeysTap ? tapFlags : CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState);
}

pid_t parentProcess(pid_t pid){
	kinfo_proc info{};
	size_t size = sizeof(info);
	int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
	if(sysctl(mib, 4, &info, &size, nullptr, 0) != 0 || size == 0) return -1;
	return info.kp_eproc.e_ppid;
}

pid_t frontmostProcess(){
	using Msg = id(*)(id, SEL);
	id workspace = reinterpret_cast<Msg>(objc_msgSend)((id)objc_getClass("NSWorkspace"), sel_registerName("sharedWorkspace"));
	id app = workspace ? reinterpret_cast<Msg>(objc_msgSend)(workspace, sel_registerName("frontmostApplication")) : nullptr;
	return app ? reinterpret_cast<pid_t(*)(id, SEL)>(objc_msgSend)(app, sel_registerName("processIdentifier")) : -1;
}

// True for a process this app started, directly (scsynth) or below it (a
// VSTPlugin bridge host): when frontmost, a plugin editor is focused.
bool isDescendant(pid_t pid){
	const pid_t self = getpid();
	for(int depth = 0; pid > 1 && pid != self && depth < 8; ++depth) {
		pid = parentProcess(pid);
		if(pid == self) return true;
	}
	return false;
}

bool isEditorKey(int64_t code){
	if(code == macKeyCode(ImGuiKey_UpArrow) || code == macKeyCode(ImGuiKey_DownArrow)) return true;
	for(const auto& mapping : scKeyboardPiano::keyMap)
		if(code == macKeyCode(mapping.key)) return true;
	return false;
}

// Runs on the main thread (the tap's source is on the main run loop). Piano
// keys without modifiers are consumed while a selected node plays from a
// plugin editor, so the editor does not beep at them; other keys pass through.
CGEventRef keyboardTapCallback(CGEventTapProxy, CGEventType type, CGEventRef event, void* captureUntil){
	if(type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
		if(editorKeysTap) CGEventTapEnable(editorKeysTap, true);
		return event;
	}
	if(type != kCGEventKeyDown && type != kCGEventKeyUp && type != kCGEventFlagsChanged) return event;
	tapFlags = CGEventGetFlags(event);
	if(type == kCGEventFlagsChanged) return event;
	const int64_t code = CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode);
	if(code >= 0 && code < (int64_t)tapKeysDown.size()) tapKeysDown[code] = type == kCGEventKeyDown;
	if(ofGetElapsedTimeMillis() >= *static_cast<uint64_t*>(captureUntil)) return event;
	const bool modifier = tapFlags & (kCGEventFlagMaskCommand | kCGEventFlagMaskControl |
													kCGEventFlagMaskAlternate | kCGEventFlagMaskShift);
	if(modifier || !isEditorKey(code)) return event;
	return nullptr;
}
#endif

ofxOceanodeNode* findOceanodeNode(ofxOceanodeContainer* container, ofxOceanodeNodeModel* model){
	if(!container || !model) return nullptr;
	for(auto* n : container->getAllModules()) {
		if(!n) continue;
		if(&n->getNodeModel() == model) return n;
		if(auto* macro = dynamic_cast<ofxOceanodeNodeMacro*>(&n->getNodeModel()))
			if(auto* found = findOceanodeNode(macro->getContainer().get(), model)) return found;
	}
	return nullptr;
}

// ofLog writes every << into its stream before it checks the log level, so a
// disabled verbose line still pays for formatting the whole message. Paths
// that run per message test this first and skip the work when no one listens.
inline bool scVSTVerbose(){ return ofGetLogLevel("scVST") <= OF_LOG_VERBOSE; }

// The server reads and writes temp FXP files asynchronously, so two nodes
// restoring in the same millisecond must not share a file name.
std::string uniqueTempSuffix(){
	static std::atomic<uint64_t> counter{0};
	return ofToString(ofGetElapsedTimeMillis()) + "_" + ofToString(++counter);
}
}

std::map<std::string, std::vector<uint8_t>> scVST::globalFXPCache;
std::map<std::string, bool> scVST::globalFXPCacheValid;
std::mutex scVST::globalCacheMutex;

scVST::scVST() : scNode("VST") {
	description = R"SCVST_HELP(SuperCollider VST and VST3 host with audio, MIDI, transport, preset-state recall and multi-instancing.

AUDIO AND INSTANCING
N Chan is the node's total audio-channel count. Mix ranges from dry at 0 to fully processed at 1.

Single Instance ON: creates one plugin instance for the complete channel set. Use this only when the plugin supports the required multichannel layout.

Single Instance OFF, Mono Instancing ON: creates one mono plugin instance per channel. For example, 10 channels create 10 independent VSTs.

Single Instance OFF, Mono Instancing OFF: creates one stereo plugin instance per channel pair. For example, 10 channels create 5 independent VSTs. An odd final channel still uses the last stereo instance.

Single Instance and Mono Instancing are mutually exclusive. Changing either mode or N Chan rebuilds the plugin instances. Multi-instancing runs complete independent copies of the plugin, so DSP and memory use scale with the number of instances.

PLUGIN STATE AND CONTROLS
Plugin selects and loads a VST. Editor opens the first instance, which acts as the master for editor-originated changes. Control changes and complete preset or program changes made in that editor are propagated to the peer instances.

Propagate explicitly copies the first instance's complete FXP state to every other instance. Use it after changing state inside a plugin if that plugin did not report the change automatically.

To expose a VST control in Oceanode, move it in the plugin editor and press Add Last. A published parameter with one value broadcasts to all instances. A vector assigns one value per actual VST instance; if the vector is shorter, its last value is reused. In stereo mode the vector addresses stereo instances, not individual audio channels. Remove All Params removes all published VST controls.

Oceanode presets store the selected plugin path, published controls and complete FXP state. Save FXP to Disk exports the first instance's state. Program sends both MIDI and direct VST program changes to all instances and is intentionally not stored as a normal parameter.

MIDI AND GATES
Pitch defines the voice count and contains MIDI note numbers. Gate produces note-on and note-off edges. A one-value Gate is applied to every Pitch voice; a Gate vector addresses voices individually. Velocity can likewise be one shared value or one value per voice.

Use Gate (on by default) makes Gate the source of notes. With it off, Gate is ignored and Velocity is the gate: a voice whose Velocity rises above 0 gets a note-on with that velocity, and gets its note-off when Velocity returns to 0. A change between two non-zero velocities does not retrigger the note. The Keyboard Piano keeps using Gate while keys are held. A timeline piano roll ends its notes through Gate, so keep Use Gate on for it.

Instance routes each voice to an actual VST instance and is zero-based: 0 is the first instance, 1 the second, and so on. Use -1 to broadcast that voice to every instance. In mono mode instance indices correspond to channels; in stereo mode they correspond to channel pairs; in Single Instance mode only instance 0 exists.

Note-off is sent back to the same instance that received note-on, even if Instance changes while the gate is held. MIDI Chan selects the MIDI channel. PitchBend, ModWheel and dynamically added MIDI CC controls are broadcast to all instances.

Note Out and CC Out are 128-value normalized state vectors for MIDI emitted by the first plugin instance. In the inspector, choose CC Number and press Add MIDI CC to publish an outgoing CC control; Remove All CC removes those controls.

TRANSPORT
Play, Position, Reset, BPM and the inspector time-signature controls drive the hosted plugins. QueryPosition requests the current transport position. Transport commands are sent to all active instances.

KEYBOARD PIANO
While the node is selected, the computer keyboard plays it with the same keys as the Box synths' piano: z x c v b n m , . and q w e r t y u i o p for white keys, s d g h j l ; and 2 3 5 6 7 9 0 for black keys, Up/Down for octaves. It works while an Oceanode canvas has the focus and while one of the plugin's editor windows does. Notes drive Pitch and Gate, so they reach the outputs and recordings: while keys are held the node uses ten voices, and Pitch and Gate return to their previous values when every key is up. Velocity, Instance and MIDI Chan apply as usual. Keys held with Cmd, Ctrl, Alt or Shift never play. In a plugin editor the piano keys are kept from the plugin, so it does not beep; to type them into one of its text fields, deselect the node or turn Keyboard Piano off in the inspector. Playing from a plugin editor needs the app allowed under Accessibility (macOS asks once); a rebuilt app must be removed from that list and added again.

ADVANCED
Multithreading asks VSTPlugin to run plugins on worker threads during realtime operation. Its benefit depends on the plugin and instance count. Allow all instances to finish loading before sending gates or automation.)SCVST_HELP";
	isPresetLoading = false;
	pluginLoaded = false;
	hasPendingPresetData = false;
	parameterTimerActive = false;
	lastTouchedIndex = -1;
	lastTouchedTime = 0;
	waitingForSyncFXPSave = false;
	syncSourceNodeID = -1;
	syncInProgress = false;
	
	waitingForFXPSave = false;
	waitingForFXPLoad = false;
	lastFXPWriteSucceeded = false;
	activeFXPWriteOperation = FXPWriteOperation::None;
	activeFXPReadOperation = FXPReadOperation::None;
	activeFXPWriteNodeID = -1;
	activeFXPWriteStartTime = 0;
	
	oceanodePresetLoading = false;
	vstStateModifiedSincePreset = false;
	lastParameterChangeTime = 0;
	parameterDebounceDelay = 1000;
	parameterCacheScheduled = false;
	clearAllParameterSlotCaches();
	fxpCacheSaveInProgress.store(false, std::memory_order_relaxed);
	fxpCacheSavePending.store(false, std::memory_order_relaxed);
	
	isFXPLoading.store(false, std::memory_order_relaxed);
	fxpLoadStartTime = 0;
	
	midiOutputDirty.store(false, std::memory_order_relaxed);
	lastMidiUpdateTime = 0;
	
	lastMaintenanceTime = 0;
	maintenanceIntervalMs = 50;
	
	for(int i = 0; i < 1024; i++) {
		parameterUpdateGeneration[i].store(0, std::memory_order_relaxed);
		parameterDirty[i].store(false, std::memory_order_relaxed);
		feedbackSuppressUntil[i].store(0, std::memory_order_relaxed);
		latestParameterValues[i].store(0.0f, std::memory_order_relaxed);
		latestParameterNodeIDs[i].store(-1, std::memory_order_relaxed);
	}
	
	lastBatchProcessTime = 0;
	dirtyParameterWorkPending.store(false, std::memory_order_relaxed);
	pendingParameterSetWorkPending.store(false, std::memory_order_relaxed);
	pendingGUISeen.fill(0);
	pendingGUIParamIndices.reserve(128);
	pendingPropagationSeen.fill(0);
	pendingPropagationSourceNodeIDs.fill(-1);
	pendingPropagationIndices.reserve(128);
	dirtyParameterIndices.reserve(128);
	pendingParameterSetSeen.fill(0);
	pendingParameterSetIndices.reserve(128);
}

void scVST::setup(){
	addOnToggle(true);   // On switch in the node bar: Off passes the input through
	// Global Pitch: applied to each note at its note-on (held notes keep theirs);
	// a MIDI note has no fraction, so Detune does not reach it
	scGlobalPitch::follow(this, true, {});
	
	// Initialize FXP-related variables
	hasSavedFXPData = false;
	waitingForFXPSave = false;
	waitingForFXPLoad = false;
	lastFXPWriteSucceeded = false;
	activeFXPWriteOperation = FXPWriteOperation::None;
	activeFXPReadOperation = FXPReadOperation::None;
	activeFXPWriteNodeID = -1;
	activeFXPWritePath.clear();
	activeFXPWriteNodeKey.clear();
	activeFXPWriteStartTime = 0;
	clearAllParameterSlotCaches();
	for(int i = 0; i < 1024; i++) {
		parameterDirty[i].store(false, std::memory_order_relaxed);
		latestParameterValues[i].store(0.0f, std::memory_order_relaxed);
		latestParameterNodeIDs[i].store(-1, std::memory_order_relaxed);
	}
	pendingGUISeen.fill(0);
	pendingGUIParamIndices.clear();
	pendingPropagationSeen.fill(0);
	pendingPropagationSourceNodeIDs.fill(-1);
	pendingPropagationIndices.clear();
	{
		std::lock_guard<std::mutex> lock(dirtyParameterMutex);
		dirtyParameterIndices.clear();
	}
	dirtyParameterWorkPending.store(false, std::memory_order_relaxed);
	pendingParameterSetSeen.fill(0);
	for(auto& values : pendingParameterSetValues) {
		values.clear();
	}
	{
		std::lock_guard<std::mutex> lock(pendingParameterSetMutex);
		pendingParameterSetIndices.clear();
	}
	pendingParameterSetWorkPending.store(false, std::memory_order_relaxed);
	clearAllFeedbackSuppression();
	
	// Inputs and outputs need to exist before preset loading can trigger upstream updates.
	scNode::addInput("In");
	scNode::addOutput("Out");
	
	addParameter(numChannels.set("N Chan", 2, 1, MAX_NODE_CHANNELS));
	addParameter(mix.set("Mix", 1.0f, 0.0f, 1.0f));
	
	// Thick separator after VST controls
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	searchForVSTPlugins();
	
	// The long alphabetical dropdown stays a parameter (a cable into it still
	// chooses a plugin) but is not drawn: the picker button below replaces it.
	const ofxOceanodeParameterFlags selectorFlags = ofxOceanodeParameterFlags_DisableSavePreset | ofxOceanodeParameterFlags_NoGuiWidget;
	if (!availablePlugins.empty()) {
		addParameterDropdown(pluginSelector, "Plugin", 0, availablePlugins, selectorFlags);
		currentPluginPath = pluginPaths[0]; // Set default to first plugin
	} else {
		availablePlugins.push_back("No VST plugins found");
		pluginPaths.push_back("");
		addParameterDropdown(pluginSelector, "Plugin", 0, availablePlugins, selectorFlags);
	}
	pluginPicker.setPlugins(pluginPaths);
	addCustomRegion(
					ofParameter<std::function<void()>>().set("Plugin Picker", [this](){ drawPluginButton(); }),
					ofParameter<std::function<void()>>().set("Plugin Picker", [this](){ drawPluginButton(); })
					);
	
	
	// VST control parameters
	addParameter(openEditor.set("Editor"));
	addParameter(addLastTouched.set("Add Last"));
	addParameter(propagateParams.set("Propagate"));
	
	
	// Thick separator after basic parameters
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	// MIDI parameters (integrated from scVSTI)
	// VST Program parameter - NOT SAVED IN PRESETS
	auto programParam = addParameter(vstProgram.set("Program", 0, 0, 127),
									 ofxOceanodeParameterFlags_DisableSavePreset |
									 ofxOceanodeParameterFlags_DisableSaveProject);
	
	
	// Zero-based instance routing: 0 is the first VST, -1 broadcasts to all.
	addParameter(instance.set("Instance", {-1}, {-1}, {MAX_NODE_CHANNELS - 1}));
	addParameter(midiChannel.set("MIDI Chan", 1, 1, 16));
	
	auto pitchHandle = addParameter(pitch.set("Pitch", {60}, {0}, {127}));
	auto velocityHandle = addParameter(velocity.set("Velocity", {0.5}, {0}, {1}));
	auto gateHandle = addParameter(gate.set("Gate", {0}, {0}, {1}));
	// All three, or a scheduled gate would open with the frame's pitch
	noteInputs.add(pitchHandle, pitch);
	noteInputs.add(velocityHandle, velocity);
	noteInputs.add(gateHandle, gate);
	noteInputs.enable(this, [this]{ return !activeInstanceTargets.empty(); });
	// On: Gate opens and closes notes. Off: Velocity does, any value above 0
	// being a note-on with that velocity.
	addParameter(useGate.set("Use Gate", true));
	addParameter(pitchBend.set("PitchBend", 0.5, 0, 1));
	addParameter(modWheel.set("ModWheel", 0, 0, 1));
	
	
	
	// Thick separator after MIDI parameters
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	addParameter(transportPlay.set("Play", false));
	addParameter(transportPosition.set("Position", 0.0f, 0.0f, 1000.0f));
	addParameter(transportReset.set("Reset"));
	addParameter(tempo.set("BPM", 120.0f, 60.0f, 200.0f));
	addInspectorParameter(timeSignatureNum.set("TimeSig Num", 4, 1, 16));
	addInspectorParameter(timeSignatureDenom.set("TimeSig Denom", 4, 1, 16));
	addInspectorParameter(queryTransportPos.set("QueryPosition"));
	
	// Initialize transport state
	transportFeedbackSuppressed = false;
	transportFeedbackClearTime = 0;
	lastKnownPosition = 0.0f;
	isTransportQuerying = false;
	
	// MIDI Output section
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	// Initialize MIDI output vectors (128 elements each)
	vector<float> initialNoteVector(128, 0.0f);  // All notes off initially
	vector<float> initialCCVector(128, 0.0f);    // All CCs at 0 initially
	
	addOutputParameter(noteOut.set("Note Out", initialNoteVector,
								   vector<float>(128, 0.0f),
								   vector<float>(128, 1.0f)));
	addOutputParameter(ccOut.set("CC Out", initialCCVector,
								 vector<float>(128, 0.0f),
								 vector<float>(128, 1.0f)));
	
	// Initialize state tracking
	currentNoteStates = initialNoteVector;
	currentCCStates = initialCCVector;
	
	// MIDI CC Parameters section
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	// MIDI CC control parameters
	addInspectorParameter(addMidiCC.set("Add MIDI CC"));
	addInspectorParameter(midiCCToAdd.set("CC Number", 1, 1, 127));
	addInspectorParameter(removeAllMidiCC.set("Remove All CC"));
	
	// MIDI CC listeners
	listeners.push(addMidiCC.newListener([this]{
		if(!isPresetLoading) {
			addMidiCCParameter(midiCCToAdd.get());
		}
	}));
	
	listeners.push(removeAllMidiCC.newListener([this]{
		removeAllMidiCCParameters();
	}));
	
	
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	// Inspector parameters
	addInspectorParameter(enableMultithreading.set("Multithreading", true));
	addInspectorParameter(sandbox.set("Sandbox", false));
	addInspectorParameter(singleInstance.set("Single Instance", true));
	addInspectorParameter(monoInstancing.set("Mono Instancing", false));
	addInspectorParameter(syncToTransport.set("Sync To Transport", false));
	addTimeSourceParameter(syncToTransport);
	addInspectorParameter(transportBeatOffset.set("Beat Offset", 0.0f, -100000.0f, 100000.0f));
	addInspectorParameter(matrixMode.set("Matrix Mode", false));
	addInspectorParameter(matrixPluginChannels.set("Plugin Channels", 2, 2, 16));
	addInspectorParameter(matrixWideBus.set("Plugin One Bus", false));
	addInspectorParameter(matrixInMap.set("In Map", vector<float>(1, 0.0f), vector<float>(1, -4.0f), vector<float>(1, 4.0f)));
	addInspectorParameter(matrixOutMap.set("Out Map", vector<float>(1, 0.0f), vector<float>(1, -4.0f), vector<float>(1, 4.0f)));
	addInspectorParameter(matrixThruMap.set("Thru Map", vector<float>(1, 0.0f), vector<float>(1, -4.0f), vector<float>(1, 4.0f)));
	addInspectorParameter(keyboardPiano.set("Keyboard Piano", true));
	addInspectorParameter(removeAllParams.set("Remove All Params"));
	addInspectorParameter(saveFXPToDisk.set("Save FXP to Disk"));
	
	// Another SynthDef (and one instance instead of several): build them again
	listeners.push(matrixMode.newListener([this](bool &){ rebuildAllVSTInstances(); }));
	listeners.push(matrixPluginChannels.newListener([this](int &){ if(matrixMode.get()) rebuildAllVSTInstances(); }));
	listeners.push(matrixWideBus.newListener([this](bool &){ if(matrixMode.get()) rebuildAllVSTInstances(); }));
	{
		auto resendMaps = [this](vector<float> &){
			if(!matrixMode.get()) return;
			for(auto& serverInstances : synthInstances)
				for(auto synth : serverInstances.second) sendMatrixMaps(synth);
		};
		listeners.push(matrixInMap.newListener(resendMaps));
		listeners.push(matrixOutMap.newListener(resendMaps));
		listeners.push(matrixThruMap.newListener(resendMaps));
	}

	listeners.push(singleInstance.newListener([this](bool &b){
		// These are topology choices, not two independent flags.  Keeping both
		// true used to create one vstMono synth while the UI claimed mono
		// multi-instancing was active.
		if(b && monoInstancing.get()) {
			monoInstancing.setWithoutEventNotifications(false);
		}

		std::vector<ofxSCServer*> servers;
		servers.reserve(synthInstances.size());
		for(const auto& entry : synthInstances) if(entry.first) servers.push_back(entry.first);
		for(auto* server : servers) rebuildVSTInstances(server);
	}));
	
	
	
	// Transport parameter listeners
	listeners.push(transportPlay.newListener([this](bool &playing){
		if(!transportFeedbackSuppressed && !isPresetLoading) {
			setTransportPlay(playing);
		}
	}));
	
	listeners.push(transportPosition.newListener([this](float &position){
		if(!transportFeedbackSuppressed && !isPresetLoading) {
			setTransportPosition(position);
		}
	}));
	
	listeners.push(transportReset.newListener([this]{
		if(!isPresetLoading) {
			resetTransport();
		}
	}));
	
	listeners.push(tempo.newListener([this](float &bpm){
		if(!isPresetLoading) {
			setTempo(bpm);
		}
	}));
	
	listeners.push(timeSignatureNum.newListener([this](int &num){
		if(!isPresetLoading) {
			setTimeSignature(num, timeSignatureDenom.get());
		}
	}));
	
	listeners.push(timeSignatureDenom.newListener([this](int &denom){
		if(!isPresetLoading) {
			setTimeSignature(timeSignatureNum.get(), denom);
		}
	}));
	
	listeners.push(queryTransportPos.newListener([this]{
		queryTransportPosition();
	}));
	
	listeners.push(saveFXPToDisk.newListener([this]{
		saveFXPToUserChosenPath();
	}));
	
	listeners.push(vstProgram.newListener([this](int &programIndex){
		try {
			if(this == nullptr) {
				ofLogError("scVST") << "VST program listener called on null object";
				return;
			}
			
			if(!isPresetLoading) {  // Only respond to user changes, not preset loading
				if(synthInstances.empty()) {
					ofLogWarning("scVST") << "Cannot set VST program: no instances available";
					return;
				}
				
				setVSTProgram(programIndex);
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error in VST program listener: " << e.what();
		} catch(...) {
			ofLogError("scVST") << "Unknown error in VST program listener";
		}
	}));
	
	listeners.push(numChannels.newListener([this](int &i){
		if(oldNumChannels != i) {
			std::vector<ofxSCServer*> servers;
			servers.reserve(synthInstances.size());
			for(const auto& entry : synthInstances) if(entry.first) servers.push_back(entry.first);
			for(auto* server : servers) rebuildVSTInstances(server);
		}
		oldNumChannels = i;
	}));
	
	listeners.push(mix.newListener([this](float &m){
		// Every synth already has this mix (resendParams still always sends it)
		refreshSentControls();
		if(sentMix == m) return;
		sentMix = m;
		// Send mix parameter to all VST instances
		for(auto& serverInstances : synthInstances){
			for(auto synth : serverInstances.second){
				if(synth != nullptr){
					synth->set("mix", m);
				}
			}
		}
	}));
	
	listeners.push(monoInstancing.newListener([this](bool &mono){
		if(mono && singleInstance.get()) {
			singleInstance.setWithoutEventNotifications(false);
		}

		std::vector<ofxSCServer*> servers;
		servers.reserve(synthInstances.size());
		for(const auto& entry : synthInstances) if(entry.first) servers.push_back(entry.first);
		for(auto* server : servers) rebuildVSTInstances(server);
	}));
	
	listeners.push(openEditor.newListener([this]{
		// Only open editor for the first instance of each server
		for(auto& serverInstances : synthInstances){
			if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr){
				ofxOscMessage m;
				m.setAddress("/u_cmd");
				m.addIntArg(serverInstances.second[0]->nodeID);
				m.addIntArg(vstUGenIndex());
				m.addStringArg("/vis");
				m.addIntArg(1);
				serverInstances.first->sendMsg(m);
				
				//ofLogNotice("scVST") << "Opening editor for first instance on server";
			}
		}
	}));
	
	listeners.push(addLastTouched.newListener([this]{
		if(lastTouchedIndex >= 0) {
			// Check if parameter already exists in GUI
			if(dynamicParameters.count(lastTouchedIndex) > 0 ||
			   dynamicVectorParameters.count(lastTouchedIndex) > 0) {
				ofLogWarning("scVST") << "Parameter " << lastTouchedIndex << " already exists in GUI";
			} else {
				// Check how recently this parameter was touched (to avoid stale touches)
				uint64_t timeSinceTouch = ofGetElapsedTimeMillis() - lastTouchedTime;
				if (timeSinceTouch > 30000) { // 30 seconds timeout
					ofLogWarning("scVST") << "Last touched parameter " << lastTouchedIndex
					<< " was touched " << (timeSinceTouch/1000)
					<< " seconds ago - might be stale";
				}
				
				ofLogNotice("scVST") << "Adding last touched parameter: " << lastTouchedIndex;
				addParameterToGUI(lastTouchedIndex);
			}
		} else {
			ofLogWarning("scVST") << "No parameter has been touched in the VST GUI";
			ofLogWarning("scVST") << "Touch/move a parameter in the VST editor first, then click 'Add Last'";
			ofLogWarning("scVST") << "Note: Already published parameters are ignored to prevent automation conflicts";
		}
	}));
	
	listeners.push(propagateParams.newListener([this]{
		ofLogNotice("scVST") << "=== PROPAGATING FIRST INSTANCE VIA FXP (BUTTON) ===";
		propagateFirstInstanceViaFXP();
	}));
	
	listeners.push(removeAllParams.newListener([this]{
		removeAllDynamicParameters();
	}));
	
	// FIXED: Plugin selector listener with preset loading check
	listeners.push(pluginSelector.newListener([this](int &selection){
		ofLogNotice("scVST") << "🔍 Plugin selector changed to " << selection
		<< " (isPresetLoading = " << (isPresetLoading ? "TRUE" : "FALSE") << ")"
		<< " - plugin path will be: " << (selection >= 0 && selection < pluginPaths.size() ? pluginPaths[selection] : "INVALID");
		
		// CRITICAL: Don't do ANYTHING during preset loading!
		// currentPluginPath is already set correctly from the preset JSON
		if(isPresetLoading) {
			ofLogNotice("scVST") << "🔒 Preset loading in progress - ignoring selector change (currentPluginPath already set from preset)";
			return; // Don't update currentPluginPath, don't load the plugin
		}
		
		// Normal operation - load the plugin immediately
		if (selection >= 0 && selection < pluginPaths.size()) {
			currentPluginPath = pluginPaths[selection];
			currentPluginKey.clear();   // the dropdown names files only
			ofLogNotice("scVST") << "🔄 Loading selected plugin: " << currentPluginPath;
			loadSelectedPlugin();
		}
	}));
	
	// MIDI gate listener
	listeners.push(gate.newListener([this](vector<int> &gates){
		// The scheduled set already sent these notes, at their own instant
		if(scScheduling::isBackendSendSuppressed()) return;
		processGates(gates);
	}));

	// With Use Gate off, Velocity is the gate: its changes make the notes.
	listeners.push(velocity.newListener([this](vector<float> &){
		if(scScheduling::isBackendSendSuppressed()) return;
		if(velocityIsGate()) { auto g = gate.get(); processGates(g); }
	}));
	// Switching re-reads the notes from the other source, so none hangs.
	listeners.push(useGate.newListener([this](bool &){
		auto now = noteInputs.inEffectNow();
		auto g = gate.get();
		processGates(g);
	}));
	
	listeners.push(pitchBend.newListener([this](float &val){
		if(!isPresetLoading) {
			sendPitchBend(val);
		}
	}));
	
	listeners.push(modWheel.newListener([this](float &val){
		if(!isPresetLoading) {
			sendModWheel(val);
		}
	}));
	
	listeners.push(resendParams.newListener([this](){
		for(auto& serverInstances : synthInstances){
			for(auto synth : serverInstances.second){
				if(synth != nullptr){
					synth->set("mix", mix);
					sendMatrixMaps(synth);
				}
			}
		}
		refreshSentControls();
		sentMix = mix.get();
	}));
	
	addCustomRegion(
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); }),
					ofParameter<std::function<void()>>().set("", [](){ drawSeparator(); })
					);
	
	listeners.push(ofEvents().update.newListener([this](ofEventArgs&) {
		updateKeyboard();
		followTransport();
		uint64_t currentTime = ofGetElapsedTimeMillis();
		
		if(currentTime - lastBatchProcessTime >= BATCH_PROCESS_INTERVAL_MS) {
			if(dirtyParameterWorkPending.exchange(false, std::memory_order_acq_rel)) {
				processPendingParameterUpdates();
				flushPendingGUIParameterUpdates();
			}
			if(pendingParameterSetWorkPending.exchange(false, std::memory_order_acq_rel)) {
				flushPendingVSTParameterSets();
			}
			lastBatchProcessTime = currentTime;
		}
		
		if(midiOutputDirty.load(std::memory_order_acquire)) {
			if(currentTime - lastMidiUpdateTime >= 16) {
				updateMidiOutputs();
			}
		}
		
		if(currentTime - lastMaintenanceTime < maintenanceIntervalMs) {
			return;
		}
		lastMaintenanceTime = currentTime;
		
		if(transportFeedbackSuppressed && currentTime >= transportFeedbackClearTime) {
			transportFeedbackSuppressed = false;
		}
		
		// If the plugin has not reported ready yet, keep extending the delayed
		// preset application window instead of abandoning the pending data.
		if(parameterTimerActive) {
			if(currentTime - parameterTimerStart >= parameterTimerDelay) {
				
				if(activeInstanceTargets.empty()) {
					// No synth yet (the graph has not been rebuilt, or the node is not
					// in it): the restore runs from handleVSTOpen once instances open.
					parameterTimerActive = false;
				} else if(areAllInstancesReady()) {
					parameterTimerActive = false;
					ofLogNotice("scVST") << "Timer timeout - VST ready, applying preset data now";
					if(hasPendingPresetData) {
						applyPendingPresetData();
					}
				} else {
					ofLogWarning("scVST") << "Timer timeout but VST not ready - extending wait by 2s";
					parameterTimerStart = currentTime;
					parameterTimerDelay = 2000;
				}
			}
		}
		
		if(isFXPLoading.load(std::memory_order_acquire)) {
			if(currentTime - fxpLoadStartTime > FXP_LOAD_TIMEOUT_MS) {
				ofLogWarning("scVST") << "FXP loading timeout - clearing flag";
				isFXPLoading.store(false, std::memory_order_release);
				if(fxpCacheSavePending.exchange(false, std::memory_order_acq_rel)) {
					scheduleImmediateFXPCache();
				}
			}
		}

		if(activeFXPWriteOperation != FXPWriteOperation::None &&
		   currentTime - activeFXPWriteStartTime > FXP_WRITE_TIMEOUT_MS) {
			ofLogWarning("scVST") << "FXP write timeout - clearing pending operation";

			switch(activeFXPWriteOperation) {
				case FXPWriteOperation::PresetSave:
					waitingForFXPSave = false;
					cleanupTempFXPFile();
					break;
				case FXPWriteOperation::CacheSave: {
					fxpCacheSaveInProgress.store(false, std::memory_order_release);
					try {
						if(!activeFXPWritePath.empty()) ofFile::removeFile(activeFXPWritePath);
					} catch(...) {}
					bool scheduleFollowUpSave = fxpCacheSavePending.exchange(false, std::memory_order_acq_rel);
					if(scheduleFollowUpSave) scheduleImmediateFXPCache();
					break;
				}
				case FXPWriteOperation::UserExport:
					ofLogWarning("scVST") << "User FXP export timed out";
					break;
				case FXPWriteOperation::SyncSave:
					resetSyncFXPState(true);
					break;
				case FXPWriteOperation::None:
					break;
			}

			clearActiveFXPWriteState();
		}
		
		updateFXPCacheIfNeeded();
		updateParameterDebouncedCacheIfNeeded();
		if(!watchesToDisarm.empty()) {
			auto ids = std::move(watchesToDisarm);
			watchesToDisarm.clear();
			for(int id : ids) disarmWatch(id);
		}
	}));
	
	loadCacheFromGlobal();
	
}

void scVST::activate(){
    for(auto &synths : synthInstances){
        for(auto &synth : synths.second){
            if(synth) synth->run(runsOn(synths.first));
        }
    }
}

void scVST::deactivate(){
    for(auto &synths : synthInstances){
        for(auto &synth : synths.second){
            if(synth) synth->run(false);
        }
    }
}

void scVST::applyGraphSuspended(ofxSCServer* server, bool suspended){
    setGraphSuspendedFlag(server, suspended);
    auto it = synthInstances.find(server);
    if(it == synthInstances.end()) return;
    for(auto &synth : it->second) if(synth) synth->run(runsOn(server));
}

bool scVST::isCapturingNRT() const {
	for(const auto& target : activeInstanceTargets)
		if(target.server != nullptr && target.server->isNRTCapturing()) return true;
	return false;
}

// What an offline render must find at its first instant, beyond the plugin
// state restored after /open: the maps, the host transport, and every
// published parameter as the timeline has it at the start.
void scVST::resendParametersForNRT() {
	resendParams.notify();
	if(syncToTransport.get()) {
		transportSyncSent = false;
		transportFollower.requestAnchor();
		followTransport();
	}
	for(auto& entry : dynamicVectorParameters) {
		if(entry.second) queueVSTParameterSet(entry.first, entry.second->getParameter().get());
	}
	flushPendingVSTParameterSets();
}

void scVST::followTransport() {
	if(!syncToTransport.get()) {
		// Switched on again later, it must speak even if nothing moved meanwhile
		transportSyncSent = false;
		transportFollower.requestAnchor();
		return;
	}
	// A plugin that has just opened knows nothing yet: tell it again
	if(readyGeneration != transportSyncReadyGeneration) {
		transportSyncReadyGeneration = readyGeneration;
		transportSyncSent = false;
		transportFollower.requestAnchor();
	}
	const auto anchors = transportFollower.poll(getFrameTransportState());
	if(activeInstanceTargets.empty() || (readyInstances.empty() && !isCapturingNRT())) return;
	for(const auto& a : anchors) {
		// The follower also re-anchors now and then against drift. A plugin
		// keeps its own song position while it plays, and setting it again
		// would restart its sequencers: only real changes are passed on.
		const bool tempoChanged = !transportSyncSent || std::abs(a.bpm - transportSyncBpm) > 1e-4f;
		const bool stateChanged = !transportSyncSent || a.discontinuity || a.loopWrap ||
			a.playing != transportSyncPlaying;
		if(!tempoChanged && !stateChanged) continue;
		scTransportSync::AnchorScope scope(a);
		if(tempoChanged) sendTransportCommandToAllInstances("/tempo", {a.bpm});
		if(stateChanged) {
			sendTransportCommandToAllInstances("/transport_set", {(float)(a.beat + transportBeatOffset.get())});
			sendTransportCommandToAllInstances("/transport_play", {a.playing ? 1.0f : 0.0f});
		}
		transportSyncSent = true;
		transportSyncPlaying = a.playing;
		transportSyncBpm = a.bpm;
	}
}

void scVST::rebuildAllVSTInstances() {
	std::vector<ofxSCServer*> servers;
	servers.reserve(synthInstances.size());
	for(const auto& entry : synthInstances) if(entry.first) servers.push_back(entry.first);
	for(auto* server : servers) rebuildVSTInstances(server);
}

std::string scVST::matrixDefName() const {
	return "vstMatrix" + ofToString(matrixBusChannels()) + "_" + ofToString(matrixPlugChannels()) +
		(matrixWideBus.get() ? "w" : "s");
}

int scVST::vstUGenIndex() const {
	if(!matrixMode.get()) return 2;
	// Asked for every MIDI message: the answer is kept per size (one value,
	// size and index together: notes come from the scheduler's thread too).
	const int64_t size = (int64_t(matrixBusChannels()) << 20) | (int64_t(matrixPlugChannels()) << 1) | (matrixWideBus.get() ? 1 : 0);
	const int64_t kept = ugenIndexKept.load(std::memory_order_relaxed);
	if(kept >= 0 && (kept >> 16) == size) return int(kept & 0xffff);
	const int index = lookUpVstUGenIndex();
	if(index >= 0 && index < 0xffff) ugenIndexKept.store((size << 16) | index, std::memory_order_relaxed);
	return index;
}

int scVST::lookUpVstUGenIndex() const {
	// name -> index, written by synthdefs/Defaults/VSTMatrix/vstmatrix.scd
	static std::map<std::string, int> table;
	static bool loaded = false;
	if(!loaded) {
		loaded = true;
		const std::string path = ofToDataPath("Supercollider/Synthdefs/Defaults/VSTMatrix/index.json", true);
		if(ofFile::doesFileExist(path)) {
			try {
				ofJson json = ofLoadJson(path);
				for(auto it = json.begin(); it != json.end(); ++it)
					if(it.value().is_number()) table[it.key()] = it.value().get<int>();
			} catch(...) {}
		}
		if(table.empty()) ofLogError("scVST") << "Matrix Mode: no SynthDef index at " << path;
	}
	const auto found = table.find(matrixDefName());
	return found == table.end() ? 2 : found->second;
}

void scVST::sendMatrixMaps(ofxSCSynth* synth) {
	if(synth == nullptr || !matrixMode.get()) return;
	const int n = matrixBusChannels(), p = matrixPlugChannels();
	// A map of the wrong size (or never set) is its default, never read out of range
	auto sized = [](const vector<float>& v, int rows, int cols, bool straight){
		if((int)v.size() == rows * cols) return v;
		vector<float> out(rows * cols, 0.0f);
		if(straight) for(int i = 0; i < std::min(rows, cols); i++) out[i * cols + i] = 1.0f;
		return out;
	};
	synth->set("inMap", sized(matrixInMap.get(), p, n, true));
	synth->set("outMap", sized(matrixOutMap.get(), n, p, true));
	synth->set("thruMap", sized(matrixThruMap.get(), n, n, false));
}

int scVST::calculateNumInstances() const {
	if (matrixMode.get()) {
		return 1;                      // one instance on the whole bus
	}
	if (singleInstance.get()) {
		return 1;                      // one multichannel instance
	}
	if (monoInstancing.get()) {
		return numChannels.get();      // 1ch per instance
	} else {
		return (numChannels.get() + 1) / 2; // 2ch per instance
	}
}


void scVST::searchForVSTPlugins() {
	// A preset makes its VST nodes one after another: they share one scan of
	// the disk. A node made later scans again (a plugin installed meanwhile).
	static std::vector<std::string> scannedNames, scannedPaths;
	static float scannedAt = -1000.0f;
	if(ofGetElapsedTimef() - scannedAt < 10.0f && !scannedNames.empty()) {
		availablePlugins = scannedNames;
		pluginPaths = scannedPaths;
		return;
	}
	availablePlugins.clear();
	pluginPaths.clear();
	
	// Common VST paths for macOS
	vector<string> vstSearchPaths = {
		"/Library/Audio/Plug-Ins/VST/",
		"/Library/Audio/Plug-Ins/VST3/",
		ofFilePath::getUserHomeDir() + "/Library/Audio/Plug-Ins/VST/",
		ofFilePath::getUserHomeDir() + "/Library/Audio/Plug-Ins/VST3/"
	};
	
	// Add common Windows paths if needed
#ifdef TARGET_WIN32
	vstSearchPaths.push_back("C:/Program Files/VSTPlugins/");
	vstSearchPaths.push_back("C:/Program Files/Common Files/VST2/");
	vstSearchPaths.push_back("C:/Program Files/Common Files/VST3/");
	vstSearchPaths.push_back("C:/Program Files/Steinberg/VSTPlugins/");
#endif
	
	// Add common Linux paths if needed
#ifdef TARGET_LINUX
	vstSearchPaths.push_back(ofFilePath::getUserHomeDir() + "/.vst/");
	vstSearchPaths.push_back(ofFilePath::getUserHomeDir() + "/.vst3/");
	vstSearchPaths.push_back("/usr/lib/vst/");
	vstSearchPaths.push_back("/usr/lib/vst3/");
	vstSearchPaths.push_back("/usr/local/lib/vst/");
	vstSearchPaths.push_back("/usr/local/lib/vst3/");
#endif
	
	// Search for VST plugins recursively
	for (const string& path : vstSearchPaths) {
		ofLogNotice("scVST") << "Searching VST path: " << path;
		
		// Use a stack-based approach for recursive directory traversal
		std::vector<string> dirsToProcess;
		dirsToProcess.push_back(path);
		
		while (!dirsToProcess.empty()) {
			string currentPath = dirsToProcess.back();
			dirsToProcess.pop_back();
			
			ofDirectory dir(currentPath);
			if (dir.exists()) {
				try {
					dir.listDir();
					ofLogVerbose("scVST") << "Processing directory: " << currentPath << " (" << dir.size() << " items)";
					
					for (int i = 0; i < dir.size(); i++) {
						try {
							string filename = dir.getName(i);
							string filepath = dir.getPath(i);
							
							ofLogVerbose("scVST") << "Processing item: " << filename << " (isDirectory: " << dir.getFile(i).isDirectory() << ")";
							
							// Check for VST extensions first (VST3 plugins are actually directories with .vst3 extension)
							string extension = ofToLower(ofFilePath::getFileExt(filename));
							if (extension == "vst" ||
								extension == "vst3" ||
								filename.find(".vst") != string::npos) {
								
								string pluginName = ofFilePath::getBaseName(filename);
								
								// Create display name with folder context for subfolders
								string displayName = pluginName;
								string parentFolder = ofFilePath::getBaseName(ofFilePath::getEnclosingDirectory(filepath));
								if (!parentFolder.empty() && parentFolder != ofFilePath::getBaseName(path)) {
									displayName = parentFolder + "/" + pluginName;
								}
								
								availablePlugins.push_back(displayName);
								pluginPaths.push_back(filepath);
								ofLogNotice("scVST") << "Found VST plugin: " << displayName << " at " << filepath;
							}
							// Only recurse into directories that are NOT VST plugins
							else if (dir.getFile(i).isDirectory()) {
								// Add subdirectory to processing stack
								dirsToProcess.push_back(filepath + "/");
								ofLogVerbose("scVST") << "Added subdir to stack: " << filepath;
							}
						} catch (const std::exception& e) {
							// Skip individual files/dirs that cause problems
							ofLogVerbose("scVST") << "Error processing item in " << currentPath << ": " << e.what();
						}
					}
				} catch (const std::exception& e) {
					ofLogWarning("scVST") << "Error accessing directory " << currentPath << ": " << e.what();
					// Skip this directory and continue with others
				}
			} else {
				ofLogVerbose("scVST") << "Directory does not exist: " << currentPath;
			}
		}
		
		ofLogNotice("scVST") << "Finished searching path: " << path << " (found " << availablePlugins.size() << " plugins so far)";
	}
	
	// Sort plugins alphabetically
	if (!availablePlugins.empty()) {
		// Create pairs of (plugin name, plugin path) for sorting
		vector<pair<string, string>> pluginPairs;
		for (int i = 0; i < availablePlugins.size(); i++) {
			pluginPairs.push_back(make_pair(availablePlugins[i], pluginPaths[i]));
		}
		
		// Sort by plugin name (case-insensitive)
		sort(pluginPairs.begin(), pluginPairs.end(),
			 [](const pair<string, string>& a, const pair<string, string>& b) {
			return ofToLower(a.first) < ofToLower(b.first);
		});
		
		// Rebuild the sorted vectors
		availablePlugins.clear();
		pluginPaths.clear();
		for (const auto& pair : pluginPairs) {
			availablePlugins.push_back(pair.first);
			pluginPaths.push_back(pair.second);
		}
	}
	
	// If no plugins found, add a default message (existing code)
	if (availablePlugins.empty()) {
		availablePlugins.push_back("No VST plugins found");
		pluginPaths.push_back("");
	}
	scannedNames = availablePlugins;
	scannedPaths = pluginPaths;
	scannedAt = ofGetElapsedTimef();
}

void scVST::markParameterDirty(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return;

	if(!parameterDirty[paramIndex].exchange(true, std::memory_order_acq_rel)) {
		std::lock_guard<std::mutex> lock(dirtyParameterMutex);
		dirtyParameterIndices.push_back(paramIndex);
	}
	dirtyParameterWorkPending.store(true, std::memory_order_release);
}

void scVST::processPendingParameterUpdates() {
	static thread_local std::vector<int> indicesToProcess;
	indicesToProcess.clear();

	{
		std::lock_guard<std::mutex> lock(dirtyParameterMutex);
		indicesToProcess.swap(dirtyParameterIndices);
	}

	for(int paramIndex : indicesToProcess) {
		if(paramIndex < 0 || paramIndex >= 1024) {
			continue;
		}

		// Clear before reading latest values so concurrent updates queue a follow-up flush.
		parameterDirty[paramIndex].store(false, std::memory_order_release);

		float value = latestParameterValues[paramIndex].load(std::memory_order_acquire);
		int nodeID = latestParameterNodeIDs[paramIndex].load(std::memory_order_acquire);
		if(nodeID < 0) {
			continue;
		}
		
		// Update parameter info
		auto infoSlot = parameterInfoSlots[paramIndex];
		if(infoSlot == nullptr) {
			VSTParameterInfo info;
			info.index = paramIndex;
			info.displayName = savedParameterNamePresent[paramIndex] ?
			savedParameterNameSlots[paramIndex] : "Param" + ofToString(paramIndex);
			info.value = value;
			parameterInfoMap[paramIndex] = info;
			cacheParameterInfoSlot(paramIndex);
			infoSlot = parameterInfoSlots[paramIndex];
		} else {
			infoSlot->value = value;
		}
		
		// GUI writes are flushed once per update tick to keep OSC feedback cheap.
		queueGUIParameterUpdate(paramIndex, value, nodeID);
		
		// The propagation helper performs the eligibility check once.
		propagateParameterToOtherInstances(nodeID, paramIndex, value);
	}

	// A VST preset can report hundreds of parameters in one burst.  Send only
	// the latest value for each parameter and pack many pairs into each VST
	// command instead of emitting one OSC datagram per parameter/instance.
	flushPendingVSTGUIPropagation();
}

void scVST::queueGUIParameterUpdate(int paramIndex, float value, int sourceNodeID) {
	if(!pendingGUISeen[paramIndex]) {
		pendingGUISeen[paramIndex] = 1;
		pendingGUIParamIndices.push_back(paramIndex);
	}

	pendingGUIValues[paramIndex] = value;
	pendingGUINodeIDs[paramIndex] = sourceNodeID;
}

void scVST::flushPendingGUIParameterUpdates() {
	if(pendingGUIParamIndices.empty()) return;

	for(int paramIndex : pendingGUIParamIndices) {
		applyGUIParameterValueFromVST(paramIndex, pendingGUIValues[paramIndex], pendingGUINodeIDs[paramIndex]);
		pendingGUISeen[paramIndex] = 0;
	}

	pendingGUIParamIndices.clear();
}

void scVST::queueVSTParameterSet(int paramIndex, const vector<float>& values) {
	if(paramIndex < 0 || paramIndex >= 1024 || values.empty()) {
		return;
	}

	std::lock_guard<std::mutex> lock(pendingParameterSetMutex);
	if(!pendingParameterSetSeen[paramIndex]) {
		pendingParameterSetSeen[paramIndex] = 1;
		pendingParameterSetIndices.push_back(paramIndex);
	}
	pendingParameterSetValues[paramIndex] = values;
	pendingParameterSetWorkPending.store(true, std::memory_order_release);
}

void scVST::flushPendingVSTParameterSets() {
	static thread_local std::vector<int> indicesToFlush;
	static thread_local std::array<std::vector<float>, 1024> valuesToFlush;
	indicesToFlush.clear();

	{
		std::lock_guard<std::mutex> lock(pendingParameterSetMutex);
		indicesToFlush.swap(pendingParameterSetIndices);
		for(int paramIndex : indicesToFlush) {
			if(paramIndex < 0 || paramIndex >= 1024) continue;
			valuesToFlush[paramIndex].clear();
			valuesToFlush[paramIndex].swap(pendingParameterSetValues[paramIndex]);
			pendingParameterSetSeen[paramIndex] = 0;
		}
	}

	if(indicesToFlush.empty()) return;
	if(activeInstanceTargets.empty()) {
		return;
	}
	const bool trustSentValues = canTrustSentValues();

	static constexpr int MAX_PARAMS_PER_MESSAGE = 64;
	static constexpr int MAX_MESSAGES_PER_BUNDLE = 8;

	// One bundle per server, kept between flushes. clear() keeps a bundle's
	// message capacity, so after the first flush nothing reallocates -- and
	// that matters, because ofxOscMessage has no move constructor: every
	// reallocation deep-copies each message and every one of its arguments.
	// There are one to three servers, so a linear search beats the map that
	// used to be rebuilt, node by node, on every flush.
	if(pendingSetBundles.empty()) pendingSetBundles.reserve(4);
	auto slotFor = [this](ofxSCServer* server) -> PendingSetBundle& {
		for(auto& slot : pendingSetBundles) if(slot.server == server) return slot;
		pendingSetBundles.push_back(PendingSetBundle{server, ofxOscBundle(), 0});
		return pendingSetBundles.back();
	};
	auto flushSlot = [](PendingSetBundle& slot) {
		if(slot.messageCount == 0) return;
		slot.server->sendBundle(slot.bundle);
		slot.bundle.clear();
		slot.messageCount = 0;
	};

	for(size_t instanceIndex = 0; instanceIndex < activeInstanceTargets.size(); ++instanceIndex) {
		const auto& target = activeInstanceTargets[instanceIndex];
		if(target.server == nullptr || target.synth == nullptr) continue;

		PendingSetBundle& slot = slotFor(target.server);
		// Each message is built in place inside the bundle rather than assembled
		// on its own and then copied in, which allocated every argument twice.
		// A message is only opened once it has a pair to carry, so none is ever
		// left empty. The pointer is never held across another addMessage().
		ofxOscMessage* message = nullptr;
		int pairCount = 0;
		auto closeMessage = [&]() {
			if(message == nullptr) return;
			message = nullptr;
			if(++slot.messageCount >= MAX_MESSAGES_PER_BUNDLE) flushSlot(slot);
		};

		for(int paramIndex : indicesToFlush) {
			if(paramIndex < 0 || paramIndex >= 1024) continue;
			const auto& values = valuesToFlush[paramIndex];
			if(values.empty()) continue;

			// A scalar is broadcast.  A vector addresses actual VST instances;
			// shorter vectors retain the established last-value fallback.
			const float value = values.size() == 1 || instanceIndex >= values.size() ?
				values.back() : values[instanceIndex];

			// Already there: no /set, and no /vst_param echo coming back
			if(trustSentValues && instanceAlreadyHolds(paramIndex, instanceIndex, value)) continue;

			if(message == nullptr) {
				slot.bundle.addMessage(ofxOscMessage());
				message = &slot.bundle.getMessageAt(slot.bundle.getMessageCount() - 1);
				message->setAddress("/u_cmd");
				message->addIntArg(target.synth->nodeID);
				message->addIntArg(vstUGenIndex());
				message->addStringArg("/set");
				pairCount = 0;
			}
			message->addIntArg(paramIndex);
			message->addFloatArg(value);
			if(++pairCount >= MAX_PARAMS_PER_MESSAGE) closeMessage();
		}
		closeMessage();
	}

	for(auto& slot : pendingSetBundles) flushSlot(slot);
}

bool scVST::isFeedbackSuppressed(int paramIndex, uint64_t currentTime) const {
	return paramIndex >= 0 &&
		   paramIndex < 1024 &&
		   currentTime < feedbackSuppressUntil[paramIndex].load(std::memory_order_acquire);
}

void scVST::suppressFeedbackFor(int paramIndex, uint64_t untilTime) {
	if(paramIndex >= 0 && paramIndex < 1024) {
		feedbackSuppressUntil[paramIndex].store(untilTime, std::memory_order_release);
	}
}

void scVST::clearAllFeedbackSuppression() {
	for(auto& suppressUntil : feedbackSuppressUntil) {
		suppressUntil.store(0, std::memory_order_relaxed);
	}
}

bool scVST::canTrustSentValues() {
	// A preset, an FXP read or an instance sync rewrites the plugin's state
	// behind our back: send everything while that is in flight, as before,
	// and start a fresh record once it is over.
	if(isPresetLoading || oceanodePresetLoading || hasPendingPresetData ||
	   syncInProgress || isFXPLoading.load(std::memory_order_acquire)) {
		invalidateSentValues();
		return false;
	}
	return true;
}

bool scVST::instanceAlreadyHolds(int paramIndex, size_t instanceIndex, float value) {
	SentParameterValues& sent = sentParameterValues[paramIndex];
	if(sent.epoch != sentValuesEpoch) {
		sent.epoch = sentValuesEpoch;
		sent.values.assign(activeInstanceTargets.size(), 0.0f);
		sent.known.assign(activeInstanceTargets.size(), 0);
	}
	if(instanceIndex >= sent.known.size()) return false;
	if(sent.known[instanceIndex] && sent.values[instanceIndex] == value) return true;
	sent.values[instanceIndex] = value;
	sent.known[instanceIndex] = 1;
	return false;
}

void scVST::forgetSentValueOnFeedback(ofxOscMessage& msg) {
	// /vst_param and /vst_auto: nodeID, synthIndex, paramIndex, value, ...
	if(msg.getNumArgs() < 4) return;
	const int paramIndex = (int)msg.getArgAsFloat(2);
	if(paramIndex < 0 || paramIndex >= 1024) return;
	SentParameterValues& sent = sentParameterValues[paramIndex];
	if(sent.epoch != sentValuesEpoch) return;
	const int nodeID = msg.getArgAsInt32(0);
	const float reported = msg.getArgAsFloat(3);
	for(size_t i = 0; i < activeInstanceTargets.size() && i < sent.known.size(); ++i) {
		const auto* synth = activeInstanceTargets[i].synth;
		if(synth == nullptr || synth->nodeID != nodeID) continue;
		// Our own echo carries the value we sent. Anything else -- the editor,
		// automation, a plugin that quantises -- means we no longer know what
		// the instance holds, so the next value from Oceanode goes out again.
		if(sent.known[i] && std::abs(sent.values[i] - reported) > 1e-6f) {
			sent.known[i] = 0;
		}
	}
}

void scVST::refreshSentControls() {
	if(sentControlsEpoch == sentValuesEpoch) return;
	sentControlsEpoch = sentValuesEpoch;
	sentPitchBend = -1;
	sentModWheel = -1;
	sentMidiCC.fill(-1);
	sentMix = std::numeric_limits<float>::quiet_NaN();
}

bool scVST::controlAlreadySent(int& stored, int value) {
	refreshSentControls();
	if(stored == value) return true;
	stored = value;
	return false;
}

void scVST::flushMidiBatch() {
	for(auto& entry : midiBatchBundles) {
		if(entry.first != nullptr && entry.second.getMessageCount() > 0) {
			entry.first->sendBundle(entry.second);
		}
		entry.second.clear();
	}
}

void scVST::cacheParameterInfoSlot(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	auto it = parameterInfoMap.find(paramIndex);
	parameterInfoSlots[paramIndex] = it != parameterInfoMap.end() ? &it->second : nullptr;
}

void scVST::clearParameterInfoSlot(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	parameterInfoSlots[paramIndex] = nullptr;
}

void scVST::cacheDynamicScalarParameterSlot(int paramIndex, const shared_ptr<ofxOceanodeParameter<float>>& param) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	dynamicScalarParameterSlots[paramIndex] = param;
}

void scVST::cacheDynamicVectorParameterSlot(int paramIndex, const shared_ptr<ofxOceanodeParameter<vector<float>>>& param) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	dynamicVectorParameterSlots[paramIndex] = param;
}

void scVST::clearDynamicParameterSlots(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	dynamicScalarParameterSlots[paramIndex].reset();
	dynamicVectorParameterSlots[paramIndex].reset();
}

shared_ptr<ofxOceanodeParameter<float>> scVST::resolveDynamicScalarParameterSlot(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return nullptr;

	auto param = dynamicScalarParameterSlots[paramIndex];
	if(param) return param;

	auto it = dynamicParameters.find(paramIndex);
	if(it == dynamicParameters.end()) return nullptr;

	cacheDynamicScalarParameterSlot(paramIndex, it->second);
	return it->second;
}

shared_ptr<ofxOceanodeParameter<vector<float>>> scVST::resolveDynamicVectorParameterSlot(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return nullptr;

	auto param = dynamicVectorParameterSlots[paramIndex];
	if(param) return param;

	auto it = dynamicVectorParameters.find(paramIndex);
	if(it == dynamicVectorParameters.end()) return nullptr;

	cacheDynamicVectorParameterSlot(paramIndex, it->second);
	return it->second;
}

bool scVST::isParameterPublished(int paramIndex) {
	return resolveDynamicScalarParameterSlot(paramIndex) != nullptr ||
		   resolveDynamicVectorParameterSlot(paramIndex) != nullptr;
}

void scVST::cacheSavedParameterNameSlot(int paramIndex, const std::string& name) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	savedParameterNameSlots[paramIndex] = name;
	savedParameterNamePresent[paramIndex] = 1;
}

void scVST::clearSavedParameterNameSlot(int paramIndex) {
	if(paramIndex < 0 || paramIndex >= 1024) return;
	savedParameterNameSlots[paramIndex].clear();
	savedParameterNamePresent[paramIndex] = 0;
}

void scVST::clearAllParameterSlotCaches() {
	parameterInfoSlots.fill(nullptr);
	for(auto& scalarSlot : dynamicScalarParameterSlots) scalarSlot.reset();
	for(auto& vectorSlot : dynamicVectorParameterSlots) vectorSlot.reset();
	for(auto& savedName : savedParameterNameSlots) savedName.clear();
	savedParameterNamePresent.fill(0);
}

void scVST::loadSelectedPlugin() {
	if (currentPluginPath.empty()) {
		ofLogWarning("scVST") << "No plugin path set, skipping load";
		return;
	}
	
	// Clear existing parameter mappings
	parameterInfoMap.clear();
	for(int i = 0; i < 1024; ++i) {
		clearParameterInfoSlot(i);
		clearDynamicParameterSlots(i);
	}
	
	if (!isPresetLoading) {
		ofLogNotice("scVST") << "Removing existing GUI parameters before loading new plugin";
		removeAllDynamicParameters();
	} else {
		ofLogNotice("scVST") << "Preserving GUI parameters during preset loading";
	}
	
	// Clear readiness tracking - the handleVSTOpen will manage synchronization
	readyInstances.clear(); readyGeneration++;
	fxpAppliedInstances.clear();
	
	int totalInstances = 0;
	
	// OPTIMIZED PARALLEL APPROACH with event-driven synchronization
	// Phase 1: Send all close commands in parallel
	for(auto& serverInstances : synthInstances) {
		for(auto synth : serverInstances.second) {
			if(synth != nullptr) {
				totalInstances++;
				
				// Close current plugin if any - NO DELAYS
				ofxOscMessage closeMsg;
				closeMsg.setAddress("/u_cmd");
				closeMsg.addIntArg(synth->nodeID);
				closeMsg.addIntArg(vstUGenIndex());
				closeMsg.addStringArg("/close");
				invalidateSentValues();  // /close changes the plugin state
				serverInstances.first->sendMsg(closeMsg);
			}
		}
	}
	
	// Phase 2: Minimal processing for close commands
	for(int i = 0; i < 3; i++) {
		for(auto& serverInstances : synthInstances) {
			serverInstances.first->process();
		}
		ofSleepMillis(5); // Very brief delay
	}
	
	// Phase 3: Send all open commands in parallel
	ofLogNotice("scVST") << "🚀 Loading plugin on all " << totalInstances << " instances (parallel): " << currentPluginPath;
	
	for(auto& serverInstances : synthInstances) {
		for(auto synth : serverInstances.second) {
			if(synth != nullptr) {
				// Open new plugin - NO DELAYS
				ofxOscMessage openMsg;
				openMsg.setAddress("/u_cmd");
				openMsg.addIntArg(synth->nodeID);
				openMsg.addIntArg(vstUGenIndex());
				openMsg.addStringArg("/open");
				openMsg.addStringArg(pluginOpenTarget());
				openMsg.addIntArg(1); // Request GUI editor
				openMsg.addIntArg(enableMultithreading.get() ? 1 : 0);
				openMsg.addIntArg(openMode()); // own process when Sandbox is on
				invalidateSentValues();  // /open changes the plugin state
				serverInstances.first->sendMsg(openMsg);
			}
		}
	}
	
	// Phase 4: Minimal processing to kickstart opens
	for(int i = 0; i < 2; i++) {
		for(auto& serverInstances : synthInstances) {
			serverInstances.first->process();
		}
		ofSleepMillis(5);
	}
	
	// The handleVSTOpen callback will handle synchronization and FXP loading
	// when all instances report ready via /vst_open messages
	ofLogNotice("scVST") << "Plugin load commands sent - waiting for /vst_open confirmations...";
	
	fxpCacheValid = false;
	cachedFXP.clear();
	fxpCacheScheduled = false;
	pluginLoaded = true;
}

bool scVST::areAllInstancesReady() {
	// Every current instance must have reported /vst_open itself: ids of freed
	// synths left in readyInstances must not stand in for new ones, and having
	// no instances at all is not "ready".
	if(activeInstanceTargets.empty()) return false;
	for(const auto& target : activeInstanceTargets) {
		if(target.synth == nullptr || readyInstances.count(target.synth->nodeID) == 0) return false;
	}
	return true;
}

void scVST::handleVSTParam(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 4) {
		int nodeID = msg.getArgAsInt32(0);
		int paramIndex = (int)msg.getArgAsFloat(2);
		float value = msg.getArgAsFloat(3);
		
		if (!isMyVSTInstance(nodeID)) return;
		if (paramIndex < 0 || paramIndex >= 1024) return;
		
		bool useFXPLoading = isFXPLoading.load(std::memory_order_acquire);
		uint64_t currentTime = ofGetElapsedTimeMillis();
		
		if(useFXPLoading) {
			// During FXP recall we stay on the immediate path so state restoration
			// is not delayed by the normal steady-state batcher.
			bool isAlreadyPublished = isParameterPublished(paramIndex);
			
			if (!isAlreadyPublished) {
				lastTouchedIndex = paramIndex;
				lastTouchedTime = currentTime;
				if(scVSTVerbose()) {
					ofLogVerbose("scVST") << "VST Parameter " << paramIndex << " = " << value
					<< " from node " << nodeID << " (updating lastTouchedIndex for addLast)";
				}
			}
			
			auto infoSlot = parameterInfoSlots[paramIndex];
			if(infoSlot == nullptr) {
				VSTParameterInfo info;
				info.index = paramIndex;
				
				if(savedParameterNamePresent[paramIndex]) {
					info.displayName = savedParameterNameSlots[paramIndex];
				} else {
					info.displayName = "Param" + ofToString(paramIndex);
				}
				
				info.value = value;
				parameterInfoMap[paramIndex] = info;
				cacheParameterInfoSlot(paramIndex);
			} else {
				infoSlot->value = value;
			}
			
			updateParameterValueFromVST(paramIndex, value, nodeID);
			
			propagateParameterToOtherInstances(nodeID, paramIndex, value);
		} else {
			bool isAlreadyPublished = isParameterPublished(paramIndex);

			if(isAlreadyPublished) {
				// Published parameters need snappy GUI mirroring from the plugin editor,
				// so we always keep the latest value for the next flush.
				latestParameterValues[paramIndex].store(value, std::memory_order_release);
				latestParameterNodeIDs[paramIndex].store(nodeID, std::memory_order_release);
				markParameterDirty(paramIndex);
				parameterUpdateGeneration[paramIndex].store(currentTime, std::memory_order_release);
			} else {
				uint64_t lastUpdate = parameterUpdateGeneration[paramIndex].load(std::memory_order_acquire);
				
				if (currentTime - lastUpdate < PARAM_UPDATE_THROTTLE_MS) {
					return;
				}
				
				uint64_t expected = lastUpdate;
				if (!parameterUpdateGeneration[paramIndex].compare_exchange_weak(
																				 expected, currentTime, std::memory_order_release, std::memory_order_relaxed)) {
																					 return;
																				 }
				
				latestParameterValues[paramIndex].store(value, std::memory_order_release);
				latestParameterNodeIDs[paramIndex].store(nodeID, std::memory_order_release);
				markParameterDirty(paramIndex);
			}
			
			if (!isAlreadyPublished) {
				lastTouchedIndex = paramIndex;
				lastTouchedTime = currentTime;
				if(scVSTVerbose()) {
					ofLogVerbose("scVST") << "VST Parameter " << paramIndex << " = " << value
					<< " from node " << nodeID << " (updating lastTouchedIndex for addLast)";
				}
			}
		}
	}
}

void scVST::handleVSTAuto(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 4) {
		int nodeID = msg.getArgAsInt32(0);
		int paramIndex = (int)msg.getArgAsFloat(2);
		float value = msg.getArgAsFloat(3);
		
		if (!isMyVSTInstance(nodeID)) return;
		if (paramIndex < 0 || paramIndex >= 1024) return;
		
		bool useFXPLoading = isFXPLoading.load(std::memory_order_acquire);
		uint64_t currentTime = ofGetElapsedTimeMillis();
		
		if(useFXPLoading) {
			updateParameterValueFromVST(paramIndex, value, nodeID);
		} else {
			bool isAlreadyPublished = isParameterPublished(paramIndex);

			if(isAlreadyPublished) {
				latestParameterValues[paramIndex].store(value, std::memory_order_release);
				latestParameterNodeIDs[paramIndex].store(nodeID, std::memory_order_release);
				markParameterDirty(paramIndex);
				parameterUpdateGeneration[paramIndex].store(currentTime, std::memory_order_release);
			} else {
				uint64_t lastUpdate = parameterUpdateGeneration[paramIndex].load(std::memory_order_acquire);
				
				if (currentTime - lastUpdate < PARAM_UPDATE_THROTTLE_MS) {
					return;
				}
				
				uint64_t expected = lastUpdate;
				if (!parameterUpdateGeneration[paramIndex].compare_exchange_weak(
																				 expected, currentTime, std::memory_order_release, std::memory_order_relaxed)) {
																					 return;
																				 }
				
				latestParameterValues[paramIndex].store(value, std::memory_order_release);
				latestParameterNodeIDs[paramIndex].store(nodeID, std::memory_order_release);
				markParameterDirty(paramIndex);
			}
		}
		
		bool isAlreadyPublished = isParameterPublished(paramIndex);
		
		if (!isAlreadyPublished) {
			lastTouchedIndex = paramIndex;
			lastTouchedTime = currentTime;
		}
	}
}

void scVST::applyGUIParameterValueFromVST(int paramIndex, float value, int sourceNodeID) {
	auto vectorParam = resolveDynamicVectorParameterSlot(paramIndex);
	if(vectorParam) {
		auto& param = vectorParam->getParameter();
		const auto& currentValues = param.get();

		if(currentValues.size() == 1) {
			if(currentValues[0] != value) {
				static thread_local vector<float> scalarVec(1);
				scalarVec[0] = value;
				param.setWithoutEventNotifications(scalarVec);
			}
		} else {
			int instanceIndex = getInstanceIndexFromNodeID(sourceNodeID);
			if(instanceIndex >= 0 && instanceIndex < static_cast<int>(currentValues.size())) {
				if(currentValues[instanceIndex] != value) {
					static thread_local vector<float> vectorScratch;
					vectorScratch.assign(currentValues.begin(), currentValues.end());
					vectorScratch[instanceIndex] = value;
					param.setWithoutEventNotifications(vectorScratch);
				}
			}
		}
	}

	auto scalarParamSlot = resolveDynamicScalarParameterSlot(paramIndex);
	if(scalarParamSlot) {
		auto& scalarParam = scalarParamSlot->getParameter();
		if(scalarParam.get() != value) {
			scalarParam.setWithoutEventNotifications(value);
		}
	}
}

void scVST::updateParameterValueFromVST(int paramIndex, float value, int sourceNodeID) {
	applyGUIParameterValueFromVST(paramIndex, value, sourceNodeID);

	if(paramIndex >= 0 && paramIndex < 1024 && parameterInfoSlots[paramIndex] != nullptr) {
		parameterInfoSlots[paramIndex]->value = value;
	}
}

int scVST::getInstanceIndexFromNodeID(int nodeID) {
	auto it = nodeIDToInstanceIndex.find(nodeID);
	return it != nodeIDToInstanceIndex.end() ? it->second : -1;
}

void scVST::propagateParameterToOtherInstances(int sourceNodeID, int paramIndex, float value) {
	if(paramIndex < 0 || paramIndex >= 1024 ||
	   !shouldPropagateFromVSTGUI(paramIndex, sourceNodeID)) return;

	if(!pendingPropagationSeen[paramIndex]) {
		pendingPropagationSeen[paramIndex] = 1;
		pendingPropagationIndices.push_back(paramIndex);
	}
	pendingPropagationValues[paramIndex] = value;
	pendingPropagationSourceNodeIDs[paramIndex] = sourceNodeID;
}

void scVST::flushPendingVSTGUIPropagation() {
	if(pendingPropagationIndices.empty()) return;

	static constexpr int MAX_PARAMS_PER_MESSAGE = 64;
	static constexpr int MAX_MESSAGES_PER_BUNDLE = 8;
	const uint64_t suppressUntil = ofGetElapsedTimeMillis() + 75;

	for(int paramIndex : pendingPropagationIndices) {
		if(paramIndex >= 0 && paramIndex < 1024) {
			suppressFeedbackFor(paramIndex, suppressUntil);
			// The peers now take the editor's value, not the last one we sent
			forgetSentParameter(paramIndex);
		}
	}

	std::map<ofxSCServer*, ofxOscBundle> bundles;
	std::map<ofxSCServer*, int> bundleMessageCounts;

	auto flushServerBundle = [&](ofxSCServer* server) {
		if(server == nullptr || bundleMessageCounts[server] == 0) return;
		server->sendBundle(bundles[server]);
		bundles[server].clear();
		bundleMessageCounts[server] = 0;
	};

	for(const auto& target : activeInstanceTargets) {
		if(target.server == nullptr || target.synth == nullptr) continue;

		ofxOscMessage setMsg;
		int pairCount = 0;
		auto beginMessage = [&]() {
			setMsg.clear();
			setMsg.setAddress("/u_cmd");
			setMsg.addIntArg(target.synth->nodeID);
			setMsg.addIntArg(vstUGenIndex());
			setMsg.addStringArg("/set");
			pairCount = 0;
		};
		auto finishMessage = [&]() {
			if(pairCount == 0) return;
			bundles[target.server].addMessage(setMsg);
			if(++bundleMessageCounts[target.server] >= MAX_MESSAGES_PER_BUNDLE) {
				flushServerBundle(target.server);
			}
		};

		beginMessage();
		for(int paramIndex : pendingPropagationIndices) {
			if(paramIndex < 0 || paramIndex >= 1024) continue;
			if(pendingPropagationSourceNodeIDs[paramIndex] == target.synth->nodeID) continue;

			setMsg.addIntArg(paramIndex);
			setMsg.addFloatArg(pendingPropagationValues[paramIndex]);
			if(++pairCount >= MAX_PARAMS_PER_MESSAGE) {
				finishMessage();
				beginMessage();
			}
		}
		finishMessage();
	}

	for(auto& entry : bundles) flushServerBundle(entry.first);

	for(int paramIndex : pendingPropagationIndices) {
		if(paramIndex >= 0 && paramIndex < 1024) {
			pendingPropagationSeen[paramIndex] = 0;
			pendingPropagationSourceNodeIDs[paramIndex] = -1;
		}
	}
	pendingPropagationIndices.clear();
}

bool scVST::shouldPropagateFromVSTGUI(int paramIndex, int sourceNodeID) {
	if(isPresetLoading || hasPendingPresetData) {
		return false;
	}
	if(syncInProgress || isFXPLoading.load(std::memory_order_acquire) ||
	   activeInstanceTargets.size() < 2) {
		return false;
	}

	if(isFeedbackSuppressed(paramIndex, ofGetElapsedTimeMillis())) {
		return false;
	}
	
	if(firstInstanceNodeIDs.count(sourceNodeID) == 0) {
		return false;
	}
	
	auto vectorParam = resolveDynamicVectorParameterSlot(paramIndex);
	if(vectorParam) {
		const auto& values = vectorParam->getParameter().get();
		
		if(values.size() > 1) {
			return false;
		}
		
		return true;
	}
	
	return true;
}


void scVST::handleVSTOpen(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 5) {
		int nodeID = msg.getArgAsInt32(0);
		bool success = msg.getArgAsFloat(2) > 0.5f;
		bool hasEditor = msg.getArgAsFloat(3) > 0.5f;
		float latency = msg.getArgAsFloat(4);
		
		// Verify this is our VST instance
		if (!isMyVSTInstance(nodeID)) return;
		
		if(success) {
			readyInstances.insert(nodeID); readyGeneration++;
			// The watchdog: a new instance is watched until it is heard; one
			// opened again by it is watched once more.
			if(auto watched = instanceWatches.find(nodeID); watched != instanceWatches.end()) {
				if(watched->second.reviving) {
					watched->second.reviving = false;
					watched->second.silentSeconds = 0.0f;
					ofLogNotice("scVST") << getNodeCacheKey() << ": instance " << nodeID << " opened again in a sandbox";
				}
			} else {
				for(auto& serverInstances : synthInstances)
					for(auto* synth : serverInstances.second)
						if(synth != nullptr && synth->nodeID == nodeID) armWatch(serverInstances.first, synth);
			}
			
			// Enhanced progress tracking for parallel loading
			int totalExpectedInstances = 0;
			for(auto& serverInstances : synthInstances) {
				totalExpectedInstances += serverInstances.second.size();
			}
			
				ofLogVerbose("scVST") << "VST instance " << nodeID << " loaded successfully ("
									 << readyInstances.size() << "/" << totalExpectedInstances << " ready)";
			
			// When ALL instances are ready, apply FXP to all at once
			if(areAllInstancesReady()) {
					ofLogVerbose("scVST") << "All " << totalExpectedInstances
									 << " VST instances ready; applying state restoration";
				
				// CRITICAL: Stop the timer - event-driven approach takes over
				parameterTimerActive = false;
				
				// NEW SMART SOURCE SELECTION LOGIC
				std::string nodeKey = getNodeCacheKey();
				
				// Priority 1: During Oceanode preset loading - ALWAYS use preset FXP data
				if(oceanodePresetLoading && hasSavedFXPData) {
						ofLogVerbose("scVST") << "Restoring VST state from Oceanode preset FXP for node '"
										 << nodeKey << "'";
					for(auto& serverInstances : synthInstances) {
						for(auto synth : serverInstances.second) {
							if(synth != nullptr && fxpAppliedInstances.count(synth->nodeID) == 0) {
								applyFXPToInstance(synth->nodeID);
							}
						}
					}
				}
				// Priority 2: VST has been modified since preset load - use cached FXP data
				else if(shouldUseCachedFXP()) {
						ofLogVerbose("scVST") << "Restoring VST state from cache for node '"
										 << nodeKey << "' (" << cachedFXP.size() << " bytes)";
					
					string tempPath = createTempFXPPath();
					try {
						std::ofstream file(tempPath, std::ios::binary);
						if(file.is_open()) {
							file.write(reinterpret_cast<const char*>(cachedFXP.data()), cachedFXP.size());
							file.close();
							
							for(auto& serverInstances : synthInstances) {
								for(auto synth : serverInstances.second) {
									if(synth != nullptr) {
										ofxOscMessage readMsg;
										readMsg.setAddress("/u_cmd");
										readMsg.addIntArg(synth->nodeID);
										readMsg.addIntArg(vstUGenIndex());
										readMsg.addStringArg("/program_read");
										readMsg.addStringArg(tempPath);
										readMsg.addIntArg(1);
										invalidateSentValues();  // /program_read changes the plugin state
										serverInstances.first->sendMsg(readMsg);
									}
								}
							}
							
								ofLogVerbose("scVST") << "VST state restoration commands sent to all instances";
							
						}
					} catch(const std::exception& e) {
						ofLogError("scVST") << "Error applying cached FXP for node '" << nodeKey << "': " << e.what();
						fxpCacheValid = false;
					}
				}
				else if(shouldUsePresetFXP()) {
					if(hasSavedFXPData) {
						string tempPath = createTempFXPPath();
						std::ofstream file(tempPath, std::ios::binary);
						file.write(reinterpret_cast<const char*>(savedFXPData.data()), savedFXPData.size());
						file.close();
						
						for(auto& serverInstances : synthInstances) {
							for(auto synth : serverInstances.second) {
								if(synth != nullptr) {
									ofxOscMessage readMsg;
									readMsg.setAddress("/u_cmd");
									readMsg.addIntArg(synth->nodeID);
									readMsg.addIntArg(vstUGenIndex());
									readMsg.addStringArg("/program_read");
									readMsg.addStringArg(tempPath);
									readMsg.addIntArg(1);
									invalidateSentValues();  // /program_read changes the plugin state
									serverInstances.first->sendMsg(readMsg);
								}
							}
						}
					}
				}
				else {
						ofLogVerbose("scVST") << "No FXP to apply; using default VST state";
				}
				
				// Hold the immediate feedback path briefly so recall-driven parameter
				// messages land before steady-state batching resumes.
				if(hasSavedFXPData || fxpCacheValid) {
					ofSleepMillis(500);
						ofLogVerbose("scVST") << "FXP load complete; disabling blocking locks";
				}
				isFXPLoading.store(false, std::memory_order_release);
				if(fxpCacheSavePending.exchange(false, std::memory_order_acq_rel)) {
					scheduleImmediateFXPCache();
				}
				
				// GUI-side preset values are applied after the plugin state has settled.
				if(hasPendingPresetData) {
						ofLogVerbose("scVST") << "Applying pending GUI parameters after VST ready event";
					ofSleepMillis(200);
					applyPendingPresetData();
				}
			}
		} else {
			ofLogError("scVST") << "VST Plugin failed to open on node " << nodeID;
			// A watchdog's own re-open that failed: the watch goes on, so it is
			// tried once more and then given up (reviveInstance), not left
			// waiting for an answer that already came.
			if(auto watched = instanceWatches.find(nodeID); watched != instanceWatches.end() && watched->second.reviving) {
				watched->second.reviving = false;
				watched->second.silentSeconds = 0.0f;
			}
			// Opened by key (a file holding several plugins) and the server did
			// not know the key: once more by the file itself, as before keys.
			// Every instance failed alike; the first reply reopens them all.
			if(!currentPluginKey.empty()) {
				ofLogWarning("scVST") << "Plugin key '" << currentPluginKey << "' was not accepted; opening the file instead: " << currentPluginPath;
				currentPluginKey.clear();
				readyInstances.clear(); readyGeneration++;
				for(auto& serverInstances : synthInstances) {
					for(auto synth : serverInstances.second) {
						if(synth == nullptr) continue;
						ofxOscMessage openMsg;
						openMsg.setAddress("/u_cmd");
						openMsg.addIntArg(synth->nodeID);
						openMsg.addIntArg(vstUGenIndex());
						openMsg.addStringArg("/open");
						openMsg.addStringArg(currentPluginPath);
						openMsg.addIntArg(1);
						openMsg.addIntArg(enableMultithreading.get() ? 1 : 0);
						openMsg.addIntArg(openMode());
						invalidateSentValues();
						serverInstances.first->sendMsg(openMsg);
					}
				}
			}
		}
	}
}

bool scVST::nrtRestoreAlreadySent(int nodeID) const {
	return nrtRestoreSent.count(nodeID) != 0;
}

void scVST::prepareForNRTCapture() {
	invalidateSentValues();
	nrtRestoreSent.clear();
	// Pull the plugin's current program back out of the server while it can
	// still answer. saveFXPToCache() refreshes cachedFXP from the running
	// plugin, so an edit made in the plugin's own editor -- which Oceanode
	// never sees as a parameter change -- still reaches the render.
	nrtStatePath.clear();
	saveFXPToCache();
}

bool scVST::isNRTCapturePreparationPending() const {
	return fxpCacheSaveInProgress.load(std::memory_order_acquire);
}

bool scVST::sendNRTStateRestore(ofxSCServer* server, int nodeID) {
	if(server == nullptr) return false;
	nrtRestoreSent.insert(nodeID);

	// Prefer what the plugin is holding right now; fall back to the program
	// the Oceanode preset carried. A pointer, not a reference: a ternary
	// mixing these with an empty temporary would silently copy the blob.
	const std::vector<uint8_t>* state = nullptr;
	if(fxpCacheValid && !cachedFXP.empty()) state = &cachedFXP;
	else if(hasSavedFXPData && !savedFXPData.empty()) state = &savedFXPData;
	if(state == nullptr) {
		ofLogWarning("scVST") << "NRT capture: no stored plugin state for '"
							  << getNodeCacheKey() << "'; it will render at its defaults";
		return false;
	}

	// One file per capture, shared by every instance: the render runs later,
	// on another thread, so it has to outlive this function.
	if(nrtStatePath.empty()) {
		try {
			const std::string path = createTempFXPPath();
			std::ofstream file(path, std::ios::binary);
			if(!file.is_open()) {
				ofLogError("scVST") << "NRT capture: cannot write plugin state to " << path;
				return false;
			}
			file.write(reinterpret_cast<const char*>(state->data()), state->size());
			file.close();
			nrtStatePath = path;
		} catch(const std::exception& e) {
			ofLogError("scVST") << "NRT capture: error writing plugin state: " << e.what();
			return false;
		}
	}

	ofxOscMessage readMsg;
	readMsg.setAddress("/u_cmd");
	readMsg.addIntArg(nodeID);
	readMsg.addIntArg(vstUGenIndex());
	readMsg.addStringArg("/program_read");
	readMsg.addStringArg(nrtStatePath);
	readMsg.addIntArg(1); // async, as in realtime
	invalidateSentValues();  // /program_read changes the plugin state
	server->sendMsg(readMsg);
	return true;
}

void scVST::applyFXPToInstance(int nodeID) {
	// While capturing, the state was already written into the score right
	// after /open. The live server still answers /vst_open (the capture is no
	// longer send-suppressed), so this would append a second, redundant
	// /program_read at whatever time the reply happened to arrive.
	if(nrtRestoreAlreadySent(nodeID)) return;
	if(!hasSavedFXPData) {
		ofLogWarning("scVST") << "No FXP data to apply to instance " << nodeID;
		return;
	}
	
	// Find the server for this nodeID
	ofxSCServer* targetServer = nullptr;
	for(auto& serverInstances : synthInstances) {
		for(auto synth : serverInstances.second) {
			if(synth != nullptr && synth->nodeID == nodeID) {
				targetServer = serverInstances.first;
				break;
			}
		}
		if(targetServer) break;
	}
	
	if(!targetServer) {
		ofLogError("scVST") << "Could not find server for node " << nodeID;
		return;
	}
	
	//ofLogNotice("scVST") << "Applying FXP preset to instance " << nodeID
	//					<< " (" << savedFXPData.size() << " bytes)";
	
	try {
		// Create temporary file with FXP data
		tempFXPPath = createTempFXPPath();
		
		std::ofstream fxpFile(tempFXPPath, std::ios::binary);
		if(fxpFile.is_open()) {
			fxpFile.write(reinterpret_cast<const char*>(savedFXPData.data()), savedFXPData.size());
			fxpFile.close();
			
			// Send async program_read command to VST (no waiting)
			ofxOscMessage readMsg;
			readMsg.setAddress("/u_cmd");
			readMsg.addIntArg(nodeID);
			readMsg.addIntArg(vstUGenIndex());
			readMsg.addStringArg("/program_read");
			readMsg.addStringArg(tempFXPPath);
			readMsg.addIntArg(1); // async = true
			invalidateSentValues();  // /program_read changes the plugin state
			targetServer->sendMsg(readMsg);
			
			//ofLogNotice("scVST") << "Sent async FXP load to instance " << nodeID;
			
		} else {
			ofLogError("scVST") << "Could not create temporary FXP file: " << tempFXPPath;
		}
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error applying FXP to instance " << nodeID << ": " << e.what();
	}
}


uint64_t scVST::keyboardCaptureUntil = 0;



void scVST::setVSTParameterDirectToAll(int paramIndex, float value) {
	// OPTIMIZATION: Early validation with unlikely hint
	if(__builtin_expect(paramIndex < 0, 0)) {
		ofLogError("scVST") << "Invalid parameter index: " << paramIndex;
		return;
	}

	if(__builtin_expect(activeInstanceTargets.empty(), 0)) {
		ofLogVerbose("scVST") << "No VST instances available to set parameter";
		return;
	}

	// OPTIMIZATION: Pre-build OSC message template outside the loop
	// All instances get the same parameter value, so we can reuse the message structure
	static thread_local ofxOscMessage setMsg;

	// Apply parameter change to ALL instances WITHOUT feedback suppression
	for(const auto& target : activeInstanceTargets) {
		try {
			// OPTIMIZATION: Reuse message, only update nodeID
			setMsg.clear();
			setMsg.setAddress("/u_cmd");
			setMsg.addIntArg(target.synth->nodeID);
			setMsg.addIntArg(vstUGenIndex());
			setMsg.addStringArg("/set");
			setMsg.addIntArg(paramIndex);
			setMsg.addFloatArg(value);
			invalidateSentValues();  // set outside the batcher
			target.server->sendMsg(setMsg);
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error setting parameter on synth " << target.synth->nodeID << ": " << e.what();
		}
	}
}

void scVST::setVSTParameterVectorDirectToAll(int paramIndex, const vector<float>& values) {
	// OPTIMIZATION: Early validation
	if(__builtin_expect(paramIndex < 0, 0)) {
		ofLogError("scVST") << "Invalid parameter index: " << paramIndex;
		return;
	}

	if(__builtin_expect(activeInstanceTargets.empty(), 0)) {
		ofLogVerbose("scVST") << "No VST instances available to set parameter";
		return;
	}

	// OPTIMIZATION: Cache values size and compute fallback value once
	const size_t valuesSize = values.size();
	const float fallbackValue = valuesSize > 0 ? values.back() : 0.0f;

	// OPTIMIZATION: Pre-allocate message outside loop
	static thread_local ofxOscMessage setMsg;

	// Apply parameter changes to instances based on vector indices
	for(size_t instanceIndex = 0; instanceIndex < activeInstanceTargets.size(); ++instanceIndex) {
		const auto& target = activeInstanceTargets[instanceIndex];
		try {
			// OPTIMIZATION: Use array-style access when in bounds
			float value;
			if(__builtin_expect(instanceIndex < valuesSize, 1)) {
				value = values[instanceIndex];
			} else {
				value = fallbackValue;
			}

			// OPTIMIZATION: Reuse message object
			setMsg.clear();
			setMsg.setAddress("/u_cmd");
			setMsg.addIntArg(target.synth->nodeID);
			setMsg.addIntArg(vstUGenIndex());
			setMsg.addStringArg("/set");
			setMsg.addIntArg(paramIndex);
			setMsg.addFloatArg(value);
			invalidateSentValues();  // set outside the batcher
			target.server->sendMsg(setMsg);

		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error setting parameter on synth " << target.synth->nodeID << ": " << e.what();
		}
	}
}


void scVST::createVSTInstances(ofxSCServer* server) {
	int numInstances = calculateNumInstances();
	/*
	 ofLogNotice("scVST") << "Creating " << numInstances << " VST instances for "
	 << numChannels.get() << " channels (mono: "
	 << monoInstancing.get() << ")";
	 */
	// Clear existing instances
	freeVSTInstances(server);
	
	// Create new instances with appropriate SynthDef
	synthInstances[server].resize(numInstances);
	for(int i = 0; i < numInstances; i++) {
		// Choose the appropriate SynthDef based on instancing mode
		string synthDefName = matrixMode.get() ? matrixDefName() : (monoInstancing.get() ? "vstMono" : "vstStereo");
		synthInstances[server][i] = new ofxSCSynth(synthDefName, server);
		attachVSTFeedbackListener(synthInstances[server][i]);
		
			//ofLogNotice("scVST") << "Created VST instance " << i << " using " << synthDefName;
	}

	rebuildInstanceLookupCache();
}

void scVST::rebuildVSTInstances(ofxSCServer* server) {
	if(server == nullptr || synthInstances.count(server) == 0) return;

	// Preserve the graph routing owned by serverManager.  Rebuilding only the
	// plugin synths must not make them fall back to hardware bus zero.
	const auto savedOutputs = outputBuses[server];
	const auto savedInputs = inputBuses[server];
	const auto defaultInputIt = defaultInputBuses.find(server);
	const int savedDefaultInput = defaultInputIt != defaultInputBuses.end() ?
		defaultInputIt->second : 0;

	if(syncInProgress || activeFXPReadOperation != FXPReadOperation::None ||
	   activeFXPWriteOperation == FXPWriteOperation::SyncSave) {
		resetSyncFXPState(true);
	}
	pendingPropagationSeen.fill(0);
	pendingPropagationSourceNodeIDs.fill(-1);
	pendingPropagationIndices.clear();
	for(auto* synth : synthInstances[server]) {
		if(synth != nullptr && synth->nodeID > 0) {
			readyInstances.erase(synth->nodeID); readyGeneration++;
			fxpAppliedInstances.erase(synth->nodeID);
			nrtRestoreSent.erase(synth->nodeID);
		}
	}

	freeVSTInstances(server);
	createVSTInstances(server);

	for(const auto& output : savedOutputs) {
		setOutputBus(server, output.first, output.second);
	}
	if(savedInputs.empty()) {
		for(auto* synth : synthInstances[server]) {
			if(synth != nullptr) {
				synth->set("in", savedDefaultInput);
				synth->set("inChannels", 0);
			}
		}
	} else {
		for(const auto& input : savedInputs) {
			setInputBus(server, input.first, input.second);
		}
	}

	createSynth(server);
}

void scVST::freeVSTInstances(ofxSCServer* server) {
	if(!server) {
		ofLogWarning("scVST") << "Cannot free VST instances: server is null";
		return;
	}
	disarmWatches(server);
	
	if(synthInstances.count(server) == 0) {
		//ofLogNotice("scVST") << "No VST instances to free for this server";
		return;
	}
	
	//ofLogNotice("scVST") << "Freeing " << synthInstances[server].size() << " VST instances";
	
	// Create a copy of the instances vector to avoid iterator invalidation issues
	auto instancesCopy = synthInstances[server];
	
	// Clear the original vector immediately to prevent further access
	synthInstances[server].clear();
	rebuildInstanceLookupCache();
	
	// Now safely delete each instance
	for(auto synth : instancesCopy) {
		if(synth != nullptr) {
			try {
				// Detach before destroying the event owner.  Runtime topology
				// changes will attach a fresh listener to every replacement synth.
				vstFeedbackListeners.erase(synth);
				// The server may reuse this id for the replacement synth; it must
				// report /vst_open again before it counts as ready.
				readyInstances.erase(synth->nodeID); readyGeneration++;
				fxpAppliedInstances.erase(synth->nodeID);
				// First try to send a close message to the VST plugin
				try {
					ofxOscMessage closeMsg;
					closeMsg.setAddress("/u_cmd");
					closeMsg.addIntArg(synth->nodeID);
					closeMsg.addIntArg(vstUGenIndex());
					closeMsg.addStringArg("/close");
					invalidateSentValues();  // /close changes the plugin state
					server->sendMsg(closeMsg);
				} catch(const std::exception& e) {
					ofLogWarning("scVST") << "Error sending close message to VST: " << e.what();
				} catch(...) {
					ofLogWarning("scVST") << "Unknown error sending close message to VST";
				}
				
				// Small delay to let the close message be processed
				ofSleepMillis(10);
				
				// Free the synth node
				try {
					synth->free();
				} catch(const std::exception& e) {
					ofLogWarning("scVST") << "Error freeing synth node: " << e.what();
				} catch(...) {
					ofLogWarning("scVST") << "Unknown error freeing synth node";
				}
				
				// Delete the synth object
				try {
					delete synth;
				} catch(const std::exception& e) {
					ofLogError("scVST") << "Error deleting synth object: " << e.what();
				} catch(...) {
					ofLogError("scVST") << "Unknown error deleting synth object";
				}
				
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error during synth cleanup: " << e.what();
			} catch(...) {
				ofLogError("scVST") << "Unknown error during synth cleanup";
			}
		}
	}
	
	//ofLogNotice("scVST") << "Finished freeing VST instances";
}

void scVST::freeAll() {
	//ofLogNotice("scVST") << "Freeing all VST instances from all servers";
	
	// Create a copy of the server keys to avoid iterator invalidation
	std::vector<ofxSCServer*> servers;
	for(auto& serverInstances : synthInstances) {
		if(serverInstances.first != nullptr) {
			servers.push_back(serverInstances.first);
		}
	}
	
	// Free instances from each server safely
	for(auto server : servers) {
		try {
			freeVSTInstances(server);
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error freeing instances from server: " << e.what();
		} catch(...) {
			ofLogError("scVST") << "Unknown error freeing instances from server";
		}
	}
	
	// Clear the entire map
	synthInstances.clear();
	clearInstanceLookupCache();
	
	//ofLogNotice("scVST") << "Finished freeing all VST instances";
}

void scVST::free(ofxSCServer* server) {
	if(!server) {
		ofLogWarning("scVST") << "Cannot free VST instances: server is null";
		return;
	}
	
	try {
		freeVSTInstances(server);
		synthInstances.erase(server);
		rebuildInstanceLookupCache();
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error in free(): " << e.what();
	} catch(...) {
		ofLogError("scVST") << "Unknown error in free()";
	}
}

void scVST::rebuildInstanceLookupCache() {
	invalidateSentValues();
	ownedNodeIDs.clear();
	firstInstanceNodeIDs.clear();
	nodeIDToInstanceIndex.clear();
	activeInstanceTargets.clear();

	int instanceIndex = 0;
	for(auto& serverInstances : synthInstances) {
		if(serverInstances.first == nullptr) continue;
		bool firstForServer = true;
		for(auto synth : serverInstances.second) {
			if(synth == nullptr) continue;

			activeInstanceTargets.push_back({serverInstances.first, synth});
			if(synth->nodeID <= 0) continue;

			ownedNodeIDs.insert(synth->nodeID);
			nodeIDToInstanceIndex[synth->nodeID] = instanceIndex++;

			if(firstForServer) {
				firstInstanceNodeIDs.insert(synth->nodeID);
				firstForServer = false;
			}
		}
	}
}

void scVST::clearInstanceLookupCache() {
	invalidateSentValues();
	ownedNodeIDs.clear();
	firstInstanceNodeIDs.clear();
	nodeIDToInstanceIndex.clear();
	activeInstanceTargets.clear();
}

void scVST::attachVSTFeedbackListener(ofxSCSynth* synth) {
	if(synth == nullptr) return;
	vstFeedbackListeners.erase(synth);
	vstFeedbackListeners[synth] = synth->newFeedbackMessage.newListener(
		[this](ofxOscMessage& msg) { handleVSTFeedbackMessage(msg); });
}

void scVST::handleVSTFeedbackMessage(ofxOscMessage& msg) {
	try {
		const string& address = msg.getAddress();
		if(address.empty() || address[0] != '/') return;

		if(address == "/vst_param") {
			forgetSentValueOnFeedback(msg);
			handleVSTParam(msg);
			if(!oceanodePresetLoading && !hasPendingPresetData &&
			   msg.getNumArgs() >= 3) {
				int paramIndex = (int)msg.getArgAsFloat(2);
				if(!isFeedbackSuppressed(paramIndex, ofGetElapsedTimeMillis())) {
					vstStateModifiedSincePreset = true;
					scheduleParameterDebouncedCache();
				}
			}
		}
		else if(address == "/vst_auto") {
			forgetSentValueOnFeedback(msg);
			handleVSTAuto(msg);
			if(!oceanodePresetLoading && !hasPendingPresetData &&
			   msg.getNumArgs() >= 3) {
				int paramIndex = (int)msg.getArgAsFloat(2);
				if(!isFeedbackSuppressed(paramIndex, ofGetElapsedTimeMillis())) {
					vstStateModifiedSincePreset = true;
					scheduleParameterDebouncedCache();
				}
			}
		}
		else if(address == "/vst_transport") handleTransportPosition(msg);
		else if(address == "/vst_open") { invalidateSentValues(); handleVSTOpen(msg); }
		else if(address == "/vst_midi") handleVSTMidi(msg);
		else if(address == "/vst_program_index") {
			if(msg.getNumArgs() >= 3) {
				int nodeID = msg.getArgAsInt32(0);
				int programIndex = (int)msg.getArgAsFloat(2);
				if(isMyVSTInstance(nodeID)) invalidateSentValues();
				if(isMyVSTInstance(nodeID) && !oceanodePresetLoading) {
					vstProgram.setWithoutEventNotifications(programIndex);
					vstStateModifiedSincePreset = true;
					scheduleImmediateFXPCache();
				}
			}
		}
		else if(address == "/vst_program_write") handleVSTPresetWrite(msg);
		else if(address == "/vst_program_read") { invalidateSentValues(); handleVSTPresetRead(msg); }
		else if(address == "/vst_set") {
			if(msg.getNumArgs() >= 4) {
				int paramIndex = (int)msg.getArgAsFloat(2);
				float value = msg.getArgAsFloat(3);
				if(parameterInfoMap.count(paramIndex) == 0) {
					VSTParameterInfo info;
					info.index = paramIndex;
					info.displayName = "Param" + ofToString(paramIndex);
					info.value = value;
					parameterInfoMap[paramIndex] = info;
					cacheParameterInfoSlot(paramIndex);
				} else {
					parameterInfoMap[paramIndex].value = value;
				}
				updateParameterValue(paramIndex, value);
			}
		}
		else if(address == "/vst_update") {
			invalidateSentValues();
			handleVSTUpdate(msg);
			// A full-program update on the first instance is already copied by
			// the FXP sync path.  Do not also query and fan out hundreds of
			// individual parameters while that transfer is in flight.
			if(!oceanodePresetLoading && !hasPendingPresetData) {
				vstStateModifiedSincePreset = true;
				scheduleImmediateFXPCache();
			}
			if(!syncInProgress && msg.getNumArgs() >= 2) {
				int nodeID = msg.getArgAsInt32(0);
				if(isMyVSTInstance(nodeID)) queryVSTParametersAfterUpdate(nodeID);
			}
		}
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error in OSC feedback listener: " << e.what();
	} catch(...) {
		ofLogError("scVST") << "Unknown error in OSC feedback listener";
	}
}

void scVST::buildSynth(ofxSCServer* server) {
	createVSTInstances(server);
}

void scVST::queryVSTParametersAfterUpdate(int nodeID) {
	// Find the server for this nodeID
	ofxSCServer* targetServer = nullptr;
	for(auto& serverInstances : synthInstances) {
		for(auto synth : serverInstances.second) {
			if(synth != nullptr && synth->nodeID == nodeID) {
				targetServer = serverInstances.first;
				break;
			}
		}
		if(targetServer) break;
	}
	
	if(!targetServer) return;
	
	// Query a reasonable range of parameters to capture the preset changes
	ofxOscMessage paramQueryMsg;
	paramQueryMsg.setAddress("/u_cmd");
	paramQueryMsg.addIntArg(nodeID);
	paramQueryMsg.addIntArg(vstUGenIndex());
	paramQueryMsg.addStringArg("/param_query");
	paramQueryMsg.addIntArg(0);    // Start parameter index
	paramQueryMsg.addIntArg(128);  // Query first 128 parameters (reasonable for most VSTs)
	targetServer->sendMsg(paramQueryMsg);
}

void scVST::createSynth(ofxSCServer* server){
	if(synthInstances.count(server) == 0) return;
	
	// Canonical ordering (matches scSynthdef): queue correct bus params BEFORE /s_new
	// so they arrive as init-args and the node never runs with default out=0.
	resendParams.notify();
	
	// Phase 1: Create all synth nodes first (parallel)
	ofLogNotice("scVST") << "📤 Creating " << synthInstances[server].size() << " VST synth nodes (parallel)";
	for(int i = 0; i < synthInstances[server].size(); i++) {
		if(synthInstances[server][i] != nullptr) {
			// Create the synth on the server (no need to set channel params since they're fixed in the SynthDef)
            synthInstances[server][i]->createAndRun(0, 1, runsOn(server));
			/*
			 ofLogVerbose("scVST") << "Created VST instance " << i
			 << " with nodeID " << synthInstances[server][i]->nodeID
			 << " (" << (monoInstancing.get() ? "mono" : "stereo") << ")";
			 */
		}
	}

	rebuildInstanceLookupCache();
	
	// Phase 2: Load the selected plugin on all instances (parallel)
	if (!currentPluginPath.empty()) {
		ofLogNotice("scVST") << "📤 Loading plugin on all instances (parallel): " << currentPluginPath;
		
		// An NRT capture records these messages into a score instead of
		// sending them, so nothing ever replies and the /vst_open handshake
		// that normally restores the plugin's program cannot happen. The
		// state is written straight after each /open instead, and the
		// offline renderer has no use for an editor window.
		const bool capturing = server->isNRTCapturing();

		// Send all open commands without delays
		for(int i = 0; i < synthInstances[server].size(); i++) {
			if(synthInstances[server][i] != nullptr) {
				const int nodeID = synthInstances[server][i]->nodeID;
				// Open the VST plugin - NO DELAY between instances
				ofxOscMessage openMsg;
				openMsg.setAddress("/u_cmd");
				openMsg.addIntArg(nodeID);
				openMsg.addIntArg(vstUGenIndex()); // Keep synthIndex as 2 per Oceanode requirements
				openMsg.addStringArg("/open");
				openMsg.addStringArg(pluginOpenTarget());
				openMsg.addIntArg(capturing ? 0 : 1); // Request GUI editor
				// Offline there is no realtime deadline to meet, and VSTPlugin's
				// worker thread only adds a second clock to a render whose whole
				// point is determinism.
				openMsg.addIntArg((capturing || !enableMultithreading.get()) ? 0 : 1);
				openMsg.addIntArg(capturing ? 0 : openMode()); // own process when Sandbox is on (live only)
				invalidateSentValues();  // /open changes the plugin state
				server->sendMsg(openMsg);

				if(capturing) sendNRTStateRestore(server, nodeID);

				//ofLogVerbose("scVST") << "Sent plugin open to instance " << i;
			}
		}
		
		// Brief processing time to kickstart plugin loading. Pointless while
		// capturing: nothing was transmitted, so there is nothing to answer.
		if(!capturing) {
			for(int i = 0; i < 5; i++) {
				server->process();
				ofSleepMillis(10);
			}
		}
		
		pluginLoaded = true;
	}
}

void scVST::moveSynthBefore(ofxSCServer* server, int nodeID){
	if(!server) {
		ofLogWarning("scVST") << "moveSynthBefore: server is null";
		return;
	}
	
	// If we don't have instances for this server, nothing to do
	if(synthInstances.count(server) == 0) {
		//ofLogVerbose("scVST") << "moveSynthBefore: no instances for this server";
		return;
	}
	
	// Re-apply simple params (currently inChannels via resendParams)
	// This mirrors scSynthdef/scOutput behaviour where params are resent
	// before a graph move.
	resendParams.notify();
	
	// Move all instances before nodeID using reverse iteration so that
	// synthInstances[0] ends up as the most-upstream synth in SC's node
	// tree (matching creation order). Forward iteration would invert the
	// internal order because each moveBefore pushes previous synths back.
	auto &instances = synthInstances[server];
	for(int i = (int)instances.size() - 1; i >= 0; i--) {
		auto* synth = instances[i];
		if(synth != nullptr && synth->nodeID > 0) {
			try {
				synth->moveBefore(nodeID);
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error moving synth " << synth->nodeID
				<< " before node " << nodeID << ": " << e.what();
			} catch(...) {
				ofLogError("scVST") << "Unknown error moving synth before node";
			}
		}
	}
	placeWatches(server);
}

int scVST::getLastSynthID(ofxSCServer* server){
	if(!server) return -1;
	if(synthInstances.count(server) == 0) return -1;
	
	// moveSynthBefore uses reverse iteration, so synthInstances[0] ends up
	// as the most-upstream synth in SC's node tree. Return its nodeID so
	// that any node upstream of this VST is placed before the entire
	// instance group, not in the middle of it.
	for(auto* synth : synthInstances[server]) {
		if(synth != nullptr && synth->nodeID > 0) {
			return synth->nodeID;
		}
	}

	return -1;
}

void scVST::resetInputBusses(ofxSCServer* server, int targetBus){
	inputBuses[server].clear();
	defaultInputBuses[server] = targetBus;
	
	if(synthInstances.count(server) == 0) return;
	
	for(auto* synth : synthInstances[server]){
		if(synth != nullptr){
			synth->set("in", targetBus);
			synth->set("inChannels", 0);
		}
	}
}

void scVST::setOutputBus(ofxSCServer* server, int index, int bus){
	outputBuses[server][index] = bus;
	
	if (synthInstances.count(server) == 0) return;
	
	const int numInstances = synthInstances[server].size();
	
	for (int i = 0; i < numInstances; ++i) {
		if (synthInstances[server][i] == nullptr) continue;
		
		int channelsPerInstance = 2;
		const int instanceOutputBus = this->instanceOutputBus(server, i, bus, channelsPerInstance);
		
		// Tell the SuperCollider synth how many channels it should expose on 'out'
		synthInstances[server][i]->set("out",         instanceOutputBus);
		synthInstances[server][i]->set("outChannels", channelsPerInstance);
	}
}


void scVST::setInputBus(ofxSCServer* server, scNode* node, int bus){
	inputBuses[server][node] = bus;
	
	if (synthInstances.count(server) == 0) return;
	
	const int numInstances = synthInstances[server].size();
	
	for (int i = 0; i < numInstances; ++i) {
		if (synthInstances[server][i] == nullptr) continue;
		
		int instanceInputBus    = bus;
		int channelsPerInstance = 2;
		
		if (singleInstance.get() || matrixMode.get()) {
			instanceInputBus    = bus;
			channelsPerInstance = numChannels.get();   // e.g., 4/9/16…
		} else if (monoInstancing.get()) {
			instanceInputBus    = bus + i;
			channelsPerInstance = 1;
		} else {
			instanceInputBus    = bus + (i * 2);
			channelsPerInstance = 2;
		}
		
		synthInstances[server][i]->set("in",          instanceInputBus);
		synthInstances[server][i]->set("inChannels",  channelsPerInstance);
	}
}


int scVST::getOutputBusIndex(ofxSCServer* server, int index){
	if(outputBuses.count(server) > 0 && outputBuses[server].count(index) > 0) {
		return outputBuses[server][index];
	}
	return -1;
}

void scVST::handleDynamicParameterChange(int paramIndex, const vector<float>& values) {
	// OPTIMIZATION: Keep feedback suppression active for echoed VST messages,
	// but never drop fresh GUI/LFO-driven changes while suppression is active.
	suppressFeedbackFor(paramIndex, ofGetElapsedTimeMillis() + 100);

	queueVSTParameterSet(paramIndex, values);

}

// ════════════════════════════════════════════════════════════════════════════
// Plugin picker
// ════════════════════════════════════════════════════════════════════════════

// On the node, where the dropdown was: the plugin in use; a click opens the picker
void scVST::drawPluginButton() {
	const float zoom = ofxOceanodeShared::getZoomLevel();
	const std::string name = pluginPicker.label(currentPluginPath, currentPluginKey);
	if(ImGui::Button((name + "###pluginPicker").c_str(), ImVec2(240 * zoom, 0))) pluginPicker.toggle();
	if(ImGui::IsItemHovered()) ImGui::SetTooltip("Choose the plugin: search, favourites, by maker or tag");
}

void scVST::draw(ofEventArgs&) {
	if(!pluginPicker.isOpen()) return;
	scVSTPluginPicker::Host host;
	host.load = [this](const std::string& path, const std::string& key){ pickPlugin(path, key); };
	if(!synthInstances.empty()) {
		host.scan = [this](){ scanForNewPlugins(); };
		host.stopScan = [this](){ stopPluginScan(); };
	}
	const std::string title = "VST Plugins###vstPicker" + ofToString(getNumIdentifier());
	pluginPicker.draw(title.c_str(), currentPluginPath, currentPluginKey, host);
}

// A plugin chosen in the picker. The hidden dropdown follows without firing
// its listener, which knows files only and would drop the key.
void scVST::pickPlugin(const std::string& path, const std::string& key) {
	if(isPresetLoading) return;
	int index = -1;
	for(int i = 0; i < (int)pluginPaths.size(); i++) {
		if(pluginPaths[i] == path) { index = i; break; }
	}
	if(index < 0) {
		ofLogWarning("scVST") << "Picked plugin is not in the list: " << path;
		return;
	}
	pluginSelector.setWithoutEventNotifications(index);
	currentPluginPath = path;
	currentPluginKey = key;
	ofLogNotice("scVST") << "Loading picked plugin: " << pluginOpenTarget();
	loadSelectedPlugin();
}

// Has the server probe the plugins its cache does not describe yet, and write
// the cache; the picker re-reads that file when it changes. One at a time
// (no 0x4): probing in parallel can make the audio drop out.
// VSTPlugin black-lists a plugin whose probe fails or outlasts the timeout,
// and then refuses it until its cache file is removed: hence a long timeout
// (a sample library or a licence check can be slow), and the picker asks first.
void scVST::scanForNewPlugins() {
	if(synthInstances.empty()) return;
	ofxOscMessage m;
	m.setAddress("/cmd");
	m.addStringArg("/vst_search");
	m.addIntArg(0x2);       // write the results to the cache file
	m.addIntArg(-1);        // no result buffer or file
	m.addFloatArg(90.0f);   // seconds before a plugin counts as stuck
	m.addIntArg(0);         // the standard VST folders
	m.addIntArg(0);         // nothing excluded
	synthInstances.begin()->first->sendMsg(m);
	ofLogNotice("scVST") << "Asked the server to scan for VST plugins it has not probed yet";
}

void scVST::stopPluginScan() {
	if(synthInstances.empty()) return;
	ofxOscMessage m;
	m.setAddress("/cmd");
	m.addStringArg("/vst_search_stop");
	synthInstances.begin()->first->sendMsg(m);
}

void scVST::drawSeparator() {
	float zoom = ofxOceanodeShared::getZoomLevel();
	ImVec2 p = ImGui::GetCursorScreenPos();

	ImGui::GetWindowDrawList()->AddLine(
										ImVec2(p.x,     p.y),
										ImVec2(p.x + 240 * zoom, p.y),
										IM_COL32(200, 200, 200, 255),
										1.0f
										);

	ImGui::Dummy(ImVec2(0, 4 * zoom));
}

// The rest of scVST's member functions, by subject (same translation unit)
#include "scVSTParams.inl"
#include "scVSTPresets.inl"
#include "scVSTFxp.inl"
#include "scVSTMidi.inl"

// ── Watchdog: a plugin instance that opened silent ─────────────────────────

int scVST::instanceOutputBus(ofxSCServer* server, int index, int bus, int& channels) {
	if(singleInstance.get() || matrixMode.get()) {
		channels = numChannels.get();   // one instance sees the whole bus
		return bus;
	}
	if(monoInstancing.get()) {
		channels = 1;                   // one channel per instance, in a row
		return bus + index;
	}
	channels = 2;                       // two channels per instance
	return bus + index * 2;
}

void scVST::noteActivity(int nodeID, int status, int velocity) {
	if(watchCount.load(std::memory_order_relaxed) == 0) return;
	const int kind = status & 0xF0;
	if(kind != 0x90 && kind != 0x80) return;
	std::lock_guard<std::mutex> lock(noteActivityMutex);
	if(kind == 0x90 && velocity > 0) {
		heldNotes[nodeID]++;
		notesSinceReport.insert(nodeID);
	} else {
		auto held = heldNotes.find(nodeID);
		if(held != heldNotes.end() && held->second > 0) held->second--;
	}
}

void scVST::armWatch(ofxSCServer* server, ofxSCSynth* vst) {
	if(server == nullptr || vst == nullptr || vst->nodeID <= 0) return;
	if(server->isNRTCapturing() || instanceWatches.count(vst->nodeID) > 0) return;
	const auto out = outputBuses.find(server);
	if(out == outputBuses.end() || out->second.count(0) == 0) return;   // not wired yet: nothing to read
	const auto& instances = synthInstances[server];
	const auto at = std::find(instances.begin(), instances.end(), vst);
	if(at == instances.end()) return;
	int channels = 2;
	const int bus = instanceOutputBus(server, (int)(at - instances.begin()), out->second.at(0), channels);
	auto* watch = new ofxSCSynth("OceanodeVSTWatch", server);
	watch->set("bus", bus);
	watch->set("stereo", channels >= 2 ? 1 : 0);
	watch->create(3, vst->nodeID);   // right after the plugin: it reads what the plugin wrote
	const int nodeID = vst->nodeID;
	watchListeners[watch] = watch->newFeedbackMessage.newListener([this, nodeID](ofxOscMessage& m) {
		if(m.getAddress() == "/vst_watch" && m.getNumArgs() >= 3) handleWatchReport(nodeID, m.getArgAsFloat(2));
	});
	InstanceWatch& w = instanceWatches[nodeID];
	w.server = server;
	w.vst = vst;
	w.watch = watch;
	watchCount.fetch_add(1, std::memory_order_relaxed);
}

void scVST::disarmWatch(int nodeID) {
	auto found = instanceWatches.find(nodeID);
	if(found == instanceWatches.end()) return;
	if(found->second.watch != nullptr) {
		watchListeners.erase(found->second.watch);
		found->second.watch->free();
		delete found->second.watch;
	}
	instanceWatches.erase(found);
	watchCount.fetch_sub(1, std::memory_order_relaxed);
	std::lock_guard<std::mutex> lock(noteActivityMutex);
	heldNotes.erase(nodeID);
	notesSinceReport.erase(nodeID);
}

void scVST::disarmWatches(ofxSCServer* server) {
	std::vector<int> ids;
	for(const auto& entry : instanceWatches) if(entry.second.server == server) ids.push_back(entry.first);
	for(int id : ids) disarmWatch(id);
}

void scVST::placeWatches(ofxSCServer* server) {
	for(auto& entry : instanceWatches) {
		InstanceWatch& w = entry.second;
		if(w.server == server && w.watch != nullptr && w.vst != nullptr && w.vst->nodeID > 0) w.watch->moveAfter(w.vst->nodeID);
	}
}

void scVST::handleWatchReport(int nodeID, float peak) {
	auto found = instanceWatches.find(nodeID);
	if(found == instanceWatches.end()) return;
	InstanceWatch& w = found->second;
	if(w.done) return;
	if(peak > 0.000001f) {   // heard: nothing more to watch
		w.done = true;
		watchesToDisarm.push_back(nodeID);
		return;
	}
	if(w.reviving) return;
	bool played = false;
	{
		std::lock_guard<std::mutex> lock(noteActivityMutex);
		const auto held = heldNotes.find(nodeID);
		played = (held != heldNotes.end() && held->second > 0) || notesSinceReport.count(nodeID) > 0;
		notesSinceReport.erase(nodeID);
	}
	// Silence says nothing while it is not played, or while it is paused.
	if(!played || !runsOn(w.server)) return;
	w.silentSeconds += 0.25f;   // a report every quarter second
	if(w.silentSeconds >= 1.5f) reviveInstance(nodeID);
}

void scVST::reviveInstance(int nodeID) {
	auto found = instanceWatches.find(nodeID);
	if(found == instanceWatches.end()) return;
	InstanceWatch& w = found->second;
	if(w.revivals >= 2) {
		ofLogWarning("scVST") << getNodeCacheKey() << ": instance " << nodeID
							  << " is still silent while played after opening it again; leaving it";
		w.done = true;
		watchesToDisarm.push_back(nodeID);
		return;
	}
	w.revivals++;
	w.reviving = true;
	w.silentSeconds = 0.0f;
	ofLogWarning("scVST") << getNodeCacheKey() << ": instance " << nodeID << " of " << currentPluginPath
						  << " is silent while played; opening it again in a sandbox (" << w.revivals << ")";
	// As if it had never opened: the /vst_open that answers restores the
	// plugin's state (handleVSTOpen) and the sent values go out again.
	readyInstances.erase(nodeID); readyGeneration++;
	fxpAppliedInstances.erase(nodeID);
	ofxOscMessage closeMsg;
	closeMsg.setAddress("/u_cmd");
	closeMsg.addIntArg(nodeID);
	closeMsg.addIntArg(vstUGenIndex());
	closeMsg.addStringArg("/close");
	w.server->sendMsg(closeMsg);
	ofxOscMessage openMsg;
	openMsg.setAddress("/u_cmd");
	openMsg.addIntArg(nodeID);
	openMsg.addIntArg(vstUGenIndex());
	openMsg.addStringArg("/open");
	openMsg.addStringArg(pluginOpenTarget());
	openMsg.addIntArg(1);
	openMsg.addIntArg(enableMultithreading.get() ? 1 : 0);
	openMsg.addIntArg(1);   // a sandbox: a process of its own, opened afresh
	invalidateSentValues();
	w.server->sendMsg(openMsg);
}
