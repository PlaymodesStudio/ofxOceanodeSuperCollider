//
//  scVST.h
//  ofxOceanodeSupercollider
//
//  Created by Eduard Frigola on 23/8/24.
//  Extended by Santi Vilanova on 25/7/25.
//

#ifndef scVST_h
#define scVST_h

#include "ofxOceanodeNodeModel.h"
#include "../../scNode.h"
#include "../boxSynths/shared/scGlobalPitch.h"
#include "scVSTPluginPicker.h"
#include "../../timing/scScheduledInputs.h"
#include "../../timing/scTransportSync.h"
#include "ofxOsc.h"
#include <array>
#include <mutex>
#include <set>
#include <map>
#include <atomic>
#include <unordered_map>
#include <unordered_set>

class ofxSCSynth;
class ofxSCServer;

// Simple structure to hold VST parameter information
struct VSTParameterInfo {
	int index;
	std::string displayName;  // User-editable name
	std::string originalName; // Original VST parameter name
	std::string registeredName; // Actual name registered in Oceanode parameter group
	float value;
	bool isConnected;  // Track if parameter has external connections
	bool isPersistent; // Track if parameter should persist across preset loads
	
	VSTParameterInfo() : index(-1), value(0.0f), isConnected(false), isPersistent(true) {}
	VSTParameterInfo(int idx, const std::string& name)
		: index(idx), displayName(name), originalName(name), registeredName(name), value(0.0f), isConnected(false), isPersistent(true) {}
};

class scVST: public scNode {
public:
	scVST();
	~scVST(){
		noteInputs.disable();   // no scheduled note may reach a node being torn down
		scGlobalPitch::unfollow(this);
		string nodeKey = "";
		try {
			nodeKey = getParameterGroup().getName();
		} catch(...) {
			nodeKey = "unknown";
		}
		
		ofLogNotice("scVST") << "Starting scVST destructor for node '" << nodeKey << "'";
		
		try {
			// Persist the last known FXP cache before tearing the node down.
			if(fxpCacheValid && !cachedFXP.empty()) {
				saveCacheToGlobal();
			}
			
			// Clear pending preset data before the backing JSON starts destructing.
			hasPendingPresetData = false;
			try {
				pendingPresetData.clear();
			} catch(...) {
				// Ignore JSON clearing errors during destruction
			}
			
			parameterTimerActive = false;
			
			// Listeners go first so callbacks cannot fire during cleanup.
			try {
				listeners.unsubscribeAll();
			} catch(const std::exception& e) {
				ofLogWarning("scVST") << "Error unsubscribing listeners: " << e.what();
			} catch(...) {
				ofLogWarning("scVST") << "Unknown error unsubscribing listeners";
			}
			
			// Remove GUI-owned parameters before freeing synth instances.
			try {
				removeAllDynamicParameters();
			} catch(const std::exception& e) {
				ofLogWarning("scVST") << "Error removing dynamic parameters: " << e.what();
			} catch(...) {
				ofLogWarning("scVST") << "Unknown error removing dynamic parameters";
			}
			
			try {
				freeAll();
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error freeing all VST instances: " << e.what();
			} catch(...) {
				ofLogError("scVST") << "Unknown error freeing all VST instances";
			}
			
			try {
				parameterInfoMap.clear();
				dynamicParameters.clear();
				dynamicFloatParameters.clear();
				dynamicStringParameters.clear();
				dynamicRemovalButtons.clear();
				outputBuses.clear();
				inputBuses.clear();
			} catch(const std::exception& e) {
				ofLogWarning("scVST") << "Error clearing maps: " << e.what();
			} catch(...) {
				ofLogWarning("scVST") << "Unknown error clearing maps";
			}

			try {
				midiCCParameters.clear();
				dynamicMidiCCParameters.clear();
				dynamicMidiCCFloatParameters.clear();
				dynamicMidiCCNameParameters.clear();
				dynamicMidiCCRemovalButtons.clear();
			} catch(const std::exception& e) {
				ofLogWarning("scVST") << "Error clearing MIDI CC maps: " << e.what();
			} catch(...) {
				ofLogWarning("scVST") << "Unknown error clearing MIDI CC maps";
			}
			
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error in scVST destructor: " << e.what();
		} catch(...) {
			ofLogError("scVST") << "Unknown error in scVST destructor";
		}
		
		ofLogNotice("scVST") << "Finished scVST destructor for node '" << nodeKey << "'";
	}
	
	void setup();
	void setupTransportListeners();        // (parts of setup)
	void setupPluginAndNoteListeners();
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override {
        auto& parameters = getParameterGroup();
        if(!parameters.contains("Gate") || !parameters.contains("Pitch") ||
           !parameters.contains("Velocity")) return false;
        out = {};
        out.gate = &static_cast<ofxOceanodeAbstractParameter&>(parameters.get("Gate"));
        out.pitch = &static_cast<ofxOceanodeAbstractParameter&>(parameters.get("Pitch"));
        // SCVST uses binary integer gates and a separate normalized velocity
        // (with Use Gate on; the piano roll needs it on).
        out.velocity = &static_cast<ofxOceanodeAbstractParameter&>(parameters.get("Velocity"));
        // No voice limit of its own: Pitch's size is the voice count, whatever
        // N Chan is, so a piano roll gets a voice per overlapping note. (Its
        // current size is no limit: the timeline writes it.)
        out.voices = 0;
        return true;
    }
#endif

	// Use the same editor action as the node's Editor button.
	void showEditor() { openEditor.trigger(); }
    bool canShowNodeWindow() override { return true; }
    void showNodeWindow() override { showEditor(); }

	
    void activate() override;
    
    void deactivate() override;
    void applyGraphSuspended(ofxSCServer* server, bool suspended) override;

	// Preset lifecycle methods - declared as overrides, implemented in .cpp
	void presetWillBeLoaded() override;
	void activateConnections() override;
	void presetHasLoaded() override;
	
	void presetSave(ofJson &json);
	void presetRecallAfterSettingParameters(ofJson &json);
	void loadBeforeConnections(ofJson &json);
	
	// Node creation and graph placement
	void buildSynth(ofxSCServer* server);
	void createSynth(ofxSCServer* server);
	void moveSynthBefore(ofxSCServer* server, int nodeID);

	void free(ofxSCServer* server);
	void freeAll();
	
	void setOutputBus(ofxSCServer* server, int index, int bus);
	void setInputBus(ofxSCServer* server, scNode* node, int bus);
	void resetInputBusses(ofxSCServer* server, int targetBus = 0) override;

	int getOutputBusIndex(ofxSCServer* server, int index);
	int getLastSynthID(ofxSCServer* server);

	void resendParametersForNRT() override;
	ofEvent<void> resendParams;
	
protected:
	
private:
	enum class FXPWriteOperation {
		None,
		PresetSave,
		CacheSave,
		UserExport,
		SyncSave
	};

	enum class FXPReadOperation {
		None,
		SyncLoad
	};

	
	struct MidiCCParameter {
		int ccNumber;
		float value;
		std::string displayName;
		bool enabled;
		
		MidiCCParameter() : ccNumber(0), value(0.0f), displayName(""), enabled(true) {}
		MidiCCParameter(int cc, const std::string& name)
			: ccNumber(cc), value(0.0f), displayName(name), enabled(true) {}
	};
	
	
	void searchForVSTPlugins();
	void loadSelectedPlugin();
	// The plugin picker: its window, the button on the node, what a pick does
	void draw(ofEventArgs&) override;
	void drawPluginButton();
	void pickPlugin(const std::string& path, const std::string& key);
	void scanForNewPlugins();
	void stopPluginScan();
	// What /open is sent: the file, or the plugin's key where a file holds
	// several (an instrument and its FX build in one .vst3)
	const std::string& pluginOpenTarget() const { return currentPluginKey.empty() ? currentPluginPath : currentPluginKey; }
	void addParameterToGUI(int paramIndex);
	void removeParameterFromGUI(int paramIndex);
	void updateParameterValue(int paramIndex, float value);
	void setVSTParameter(int paramIndex, float value);
	void applyPendingPresetData();
	void setupParameterTimer(int delayMs);
	
	// Multi-instance helpers
	int calculateNumInstances() const;
	void createVSTInstances(ofxSCServer* server);
	void freeVSTInstances(ofxSCServer* server);
	void rebuildVSTInstances(ofxSCServer* server);
	void attachVSTFeedbackListener(ofxSCSynth* synth);
	void handleVSTFeedbackMessage(ofxOscMessage& msg);
	bool isMyVSTInstance(int nodeID) const;
	void rebuildInstanceLookupCache();
	void clearInstanceLookupCache();
	
	// VST OSC message handlers
	void handleVSTParam(ofxOscMessage& msg);
	void handleVSTAuto(ofxOscMessage& msg);
	void handleVSTOpen(ofxOscMessage& msg);
	
	
	void setVSTProgram(int programIndex);
	void sendMidiProgramChange(int channel, int program, ofxSCServer* server, ofxSCSynth* synth);
	
	// MIDI handling
	void processGates(vector<int>& gates);
	void sendMidiNoteOn(int channel, int pitch, int velocity, int instanceIndex = -1);
	void sendMidiNoteOff(int channel, int pitch, int instanceIndex = -1);
	void sendMidiToInstance(ofxSCServer* server, ofxSCSynth* synth, int channel, int status, int data1, int data2);
	void sendPitchBend(float value);
	void sendModWheel(float value);
		
	
	// Dynamic parameter lifecycle
	void removeAllDynamicParameters();
	void removeAllDynamicParametersForce(); // Force removal even during preset loading
	void clearParameterMaps(); // Clear all parameter tracking maps
	
	// Dynamic parameter feedback and propagation
	void handleDynamicParameterChange(int paramIndex, const vector<float>& values);
	void propagateParameterToOtherInstances(int sourceNodeID, int paramIndex, float value);
	void flushPendingVSTGUIPropagation();
	bool shouldPropagateFromVSTGUI(int paramIndex, int sourceNodeID);
	void applyGUIParameterValueFromVST(int paramIndex, float value, int sourceNodeID);
	void updateParameterValueFromVST(int paramIndex, float value, int sourceNodeID);
	void queueGUIParameterUpdate(int paramIndex, float value, int sourceNodeID);
	void flushPendingGUIParameterUpdates();
	bool isFeedbackSuppressed(int paramIndex, uint64_t currentTime) const;
	void suppressFeedbackFor(int paramIndex, uint64_t untilTime);
	void clearAllFeedbackSuppression();
	void cacheParameterInfoSlot(int paramIndex);
	void clearParameterInfoSlot(int paramIndex);
	// Fast-slot helpers fall back to the canonical maps when a cache entry is stale.
	void cacheDynamicScalarParameterSlot(int paramIndex, const shared_ptr<ofxOceanodeParameter<float>>& param);
	void cacheDynamicVectorParameterSlot(int paramIndex, const shared_ptr<ofxOceanodeParameter<vector<float>>>& param);
	void clearDynamicParameterSlots(int paramIndex);
	shared_ptr<ofxOceanodeParameter<float>> resolveDynamicScalarParameterSlot(int paramIndex);
	shared_ptr<ofxOceanodeParameter<vector<float>>> resolveDynamicVectorParameterSlot(int paramIndex);
	bool isParameterPublished(int paramIndex);
	void cacheSavedParameterNameSlot(int paramIndex, const std::string& name);
	void clearSavedParameterNameSlot(int paramIndex);
	void clearAllParameterSlotCaches();
	int getInstanceIndexFromNodeID(int nodeID);
		
	// Restore methods
	void queryVSTParametersAfterUpdate(int nodeID);
	
	// VST readiness tracking
	std::set<int> readyInstances;

	// Sandbox (inspector): the plugin runs in a process of its own
	// (VSTPlugin's sandbox mode), so opening it again starts it afresh.
	ofParameter<bool> sandbox;
	int openMode() const { return sandbox.get() ? 1 : 0; }   // VSTPlugin /open modes: 0 in process, 1 sandbox, 2 bridge

	// Watchdog. Some plugins open now and then without any error and stay
	// silent (SWAM: about one instance in a few, any of its instruments), and
	// so does every instance of that plugin opened again in the same process.
	// An OceanodeVSTWatch synth after each instance reports its output peak;
	// one that stays at exactly zero while it is sent notes is opened again,
	// in a sandbox (a fresh process brings it back), its state restored. The
	// watch goes as soon as the instance is heard. Offline renders have their
	// own probe (serverManager's NRT probe).
	struct InstanceWatch {
		ofxSCServer* server = nullptr;
		ofxSCSynth* vst = nullptr;
		ofxSCSynth* watch = nullptr;
		float silentSeconds = 0.0f;
		int revivals = 0;
		bool reviving = false;
		bool done = false;   // heard, or given up: taken away on the next update
	};
	std::map<int, InstanceWatch> instanceWatches;   // by the plugin synth's node
	std::map<ofxSCSynth*, ofEventListener> watchListeners;
	std::mutex noteActivityMutex;                   // notes go out from the scheduler's thread too
	std::map<int, int> heldNotes;                   // per plugin synth node
	std::set<int> notesSinceReport;
	std::atomic<int> watchCount{0};
	std::vector<int> watchesToDisarm;   // taken away on the next update, not inside their own reply
	void noteActivity(int nodeID, int status, int velocity);
	void armWatch(ofxSCServer* server, ofxSCSynth* vst);
	void disarmWatch(int nodeID);
	void disarmWatches(ofxSCServer* server);
	void placeWatches(ofxSCServer* server);
	void handleWatchReport(int nodeID, float peak);
	void reviveInstance(int nodeID);
	void sendPluginOpen(ofxSCServer* server, int nodeID, const std::string& target, bool editor, bool threaded, int mode);
	void sendPluginClose(ofxSCServer* server, int nodeID);
	int instanceOutputBus(ofxSCServer* server, int index, int bus, int& channels);
	bool areAllInstancesReady();
	
	// FXP preset management
	std::vector<uint8_t> savedFXPData;  // Store FXP data as binary
	bool hasSavedFXPData;
	std::set<int> fxpAppliedInstances;   // Track which instances have received FXP data
	std::string tempFXPPath;             // Temporary file path for FXP operations
	bool waitingForFXPSave;              // Flag to track if we're waiting for FXP save completion
	bool waitingForFXPLoad;              // Flag to track if we're waiting for FXP load completion
	bool lastFXPWriteSucceeded;
	FXPWriteOperation activeFXPWriteOperation;
	FXPReadOperation activeFXPReadOperation;
	int activeFXPWriteNodeID;
	std::string activeFXPWritePath;
	std::string activeFXPWriteNodeKey;
	uint64_t activeFXPWriteStartTime;
	static const uint64_t FXP_WRITE_TIMEOUT_MS = 10000;

	void applyFXPToInstance(int nodeID);

	// --- Non-realtime capture -------------------------------------------
	// A VST's real state lives inside the plugin, and normally only reaches
	// the server through the /vst_open handshake. An NRT score has no
	// handshake, so the state has to be pulled back before capture starts
	// and written into the score unconditionally afterwards.
	void prepareForNRTCapture() override;
	bool isNRTCapturePreparationPending() const override;
	// Emits /program_read for nodeID straight after its /open, with no reply
	// awaited. Returns false when there is no state to restore.
	bool sendNRTStateRestore(ofxSCServer* server, int nodeID);
	bool nrtRestoreAlreadySent(int nodeID) const;
	std::string nrtStatePath;
	std::set<int> nrtRestoreSent;
	void handleVSTPresetWrite(ofxOscMessage& msg);
	void handleVSTPresetRead(ofxOscMessage& msg);
	std::string createTempFXPPath();
	void cleanupTempFXPFile();
	void clearActiveFXPWriteState();
	void resetSyncFXPState(bool clearLoadingFlag);
	
	// Base64 encoding/decoding helpers
	std::string base64Encode(const std::vector<uint8_t>& data);
	std::vector<uint8_t> base64Decode(const std::string& encoded);
	
	void createGUIParameterWithValues(int paramIndex, const string& paramName, const vector<float>& values);
	void addParameterNameEditor(int paramIndex, const string& paramName);
	void addParameterRemovalButton(int paramIndex, const string& paramName);
	void syncGUIParametersToVST(ofJson &json);
	void setVSTParameterDirectToAll(int paramIndex, float value);
	void setVSTParameterVectorDirectToAll(int paramIndex, const vector<float>& values);
	void activateParameterBindings();
	
	// FXP sync helpers
	void handleVSTUpdate(ofxOscMessage& msg);
	void syncFirstInstanceToAllViaFXP(int sourceNodeID);
	void applySyncFXPToAllOtherInstances();
	void queryVSTParametersAfterSync();
	std::string createTempSyncFXPPath();
	void cleanupTempSyncFXPFile();

	std::string tempSyncFXPPath;
	bool waitingForSyncFXPSave;
	std::set<int> syncFXPAppliedInstances;
	int syncSourceNodeID;
	bool syncInProgress;
	std::set<int> instancesBeingSynced;

	void checkAndConvertVectorToScalar(int paramIndex);
	void convertVectorParameterToScalar(int paramIndex, float scalarValue);
	std::map<int, bool> parameterHasVectorConnection;
	
	void saveFXPToUserChosenPath();
	ofParameter<void> saveFXPToDisk;
	
	// Cached FXP snapshots used for preset save and graph re-evaluation.
	std::vector<uint8_t> cachedFXP;
	bool fxpCacheValid;
	uint64_t fxpCacheScheduledTime;
	bool fxpCacheScheduled;
	 
	// Per-plugin cache keeps the last known good state when instances are rebuilt.
	std::map<std::string, std::vector<uint8_t>> cachedFXPs;
	std::atomic<bool> fxpCacheSaveInProgress;
	std::atomic<bool> fxpCacheSavePending;
	
	// State used to choose between preset FXP data and the live cache.
	bool oceanodePresetLoading;
	bool vstStateModifiedSincePreset;
	uint64_t lastParameterChangeTime;
	uint64_t parameterDebounceDelay;
	bool parameterCacheScheduled;
	
	// FXP recall temporarily switches parameter feedback to the immediate path.
	std::atomic<bool> isFXPLoading;
	uint64_t fxpLoadStartTime;
	static const uint64_t FXP_LOAD_TIMEOUT_MS = 10000;
	
	void scheduleImmediateFXPCache();
	void updateFXPCacheIfNeeded();
	void saveFXPToCache();
		
	void scheduleParameterDebouncedCache();
	void updateParameterDebouncedCacheIfNeeded();
	bool shouldUsePresetFXP() const;
	bool shouldUseCachedFXP() const;
	void resetVSTModificationTracking();
		

	// Global cache preserves the last state for each node key across instance rebuilds.
	static std::map<std::string, std::vector<uint8_t>> globalFXPCache;
	static std::map<std::string, bool> globalFXPCacheValid;
	static std::mutex globalCacheMutex;

	std::string getNodeCacheKey();
	void loadCacheFromGlobal();
	void saveCacheToGlobal();
	
	// Transport control parameters
	ofParameter<bool> transportPlay;
	ofParameter<float> transportPosition;
	ofParameter<void> transportReset;
	ofParameter<float> tempo;
	ofParameter<int> timeSignatureNum;
	ofParameter<int> timeSignatureDenom;
	ofParameter<void> queryTransportPos;  // Button to manually query position

	// Transport state management
	bool transportFeedbackSuppressed;
	uint64_t transportFeedbackClearTime;
	float lastKnownPosition;
	bool isTransportQuerying;

	// Transport control methods
	void setTransportPlay(bool playing);
	void setTransportPosition(float position);
	void resetTransport();
	void setTempo(float bpm);
	void setTimeSignature(int num, int denom);
	void queryTransportPosition();
	void handleTransportPosition(ofxOscMessage& msg);
	void sendTransportCommandToAllInstances(const std::string& command, const std::vector<float>& args);



	static void drawSeparator();

	
	ofEventListeners listeners;
	int oldNumChannels = 0;
	
	// Multi-instance VST support - each server can have multiple VST instances
	struct InstanceSendTarget {
		ofxSCServer* server;
		ofxSCSynth* synth;
	};
	std::map<ofxSCServer*, std::vector<ofxSCSynth*>> synthInstances;
	std::unordered_set<int> ownedNodeIDs;
	std::unordered_set<int> firstInstanceNodeIDs;
	std::unordered_map<int, int> nodeIDToInstanceIndex;
	std::vector<InstanceSendTarget> activeInstanceTargets;
	std::map<ofxSCSynth*, ofEventListener> vstFeedbackListeners;
	
	// Core parameters
	ofParameter<int> numChannels;
	ofParameter<int> pluginSelector;
	ofParameter<float> mix;
	
	// VST management
	ofParameter<void> openEditor;
	ofParameter<void> addLastTouched;
	ofParameter<int> vstProgram;
	ofParameter<void> propagateParams;
	
	// MIDI parameters (integrated from scVSTI)
	ofParameter<vector<int>> gate;
	ofParameter<bool> useGate;
	// Notes come from Velocity (> 0 = on) instead of Gate. The keyboard piano
	// writes Gate, so it keeps Gate in charge while keys are held.
	bool velocityIsGate() const { return !useGate.get() && !keyboardPlaying; }
	ofParameter<vector<float>> pitch;
	ofParameter<vector<float>> velocity;
	ofParameter<float> pitchBend;
	ofParameter<float> modWheel;
	ofParameter<int> midiChannel;
	ofParameter<vector<int>> instance;
	ofParameter<bool> singleInstance;   // one plugin instance handles all channels

	
	// Inspector parameters
	ofParameter<bool> enableMultithreading;
	ofParameter<bool> monoInstancing;
	// Matrix Mode: one plugin instance on the whole bus (N Chan wide), the
	// plugin seeing Plugin Channels in and out, as stereo buses or one wide
	// bus (defs vstMatrix<N>_<P>s / w). Three maps say how the bus channels
	// reach the plugin and come back, the way a DAW's pin connector does:
	//   In Map   P x N  plugin input p  <- the bus channels
	//   Out Map  N x P  bus channel c   <- the plugin's outputs
	//   Thru Map N x N  bus channel c   <- the input bus channels (dry)
	// A map of another size is taken as its default (straight through for In
	// and Out, nothing for Thru). The multi-instancing modes are untouched.
	ofParameter<bool> matrixMode;
	ofParameter<int> matrixPluginChannels;
	ofParameter<bool> matrixWideBus;     // off: stereo buses, on: one wide bus
	ofParameter<vector<float>> matrixInMap;
	ofParameter<vector<float>> matrixOutMap;
	ofParameter<vector<float>> matrixThruMap;
	int matrixBusChannels() const { return ofClamp(numChannels.get(), 1, 16); }
	int matrixPlugChannels() const { return ofClamp((matrixPluginChannels.get() + 1) / 2 * 2, 2, 16); }
	std::string matrixDefName() const;
	// Where the VSTPlugin UGen sits in the SynthDef in use (/u_cmd needs it):
	// 2 in the mono and stereo defs, read from the matrix defs' index.json
	int vstUGenIndex() const;
	int lookUpVstUGenIndex() const;
	mutable std::atomic<int64_t> ugenIndexKept{-1};   // (size << 16) | index
	void sendMatrixMaps(ofxSCSynth* synth);
	void rebuildAllVSTInstances();

	// Timeline notes: Gate, Pitch and Velocity take scheduled values, so the
	// MIDI leaves stamped with the note's own instant instead of the frame's.
	scScheduledInputs noteInputs;

	// Sync To Transport: the plugin's host tempo, position and play state
	// follow the node's time source (Beat Offset is added to the position).
	ofParameter<bool> syncToTransport;
	ofParameter<float> transportBeatOffset;
	scTransportSync::Follower transportFollower;
	bool transportSyncSent = false;
	bool transportSyncPlaying = false;
	float transportSyncBpm = 0.0f;
	// Counts every change of readyInstances: a plugin can close and reopen
	// inside one call, leaving the same number ready.
	uint64_t readyGeneration = 0;
	uint64_t transportSyncReadyGeneration = 0;
	// An offline capture has no dependable /vst_open: what is sent is written
	// to the score whether or not the live plugin has answered yet.
	bool isCapturingNRT() const;
	void followTransport();
	ofParameter<bool> keyboardPiano;
	ofParameter<void> removeAllParams;
	
	// Plugin discovery
	vector<string> availablePlugins;
	vector<string> pluginPaths;
	string currentPluginPath;
	string currentPluginKey;   // empty unless the file holds several plugins
	scVSTPluginPicker pluginPicker;
	
	// Parameter management
	std::map<int, VSTParameterInfo> parameterInfoMap;
	std::map<int, shared_ptr<ofxOceanodeParameter<float>>> dynamicParameters;           // Scalar parameters
	std::map<int, shared_ptr<ofxOceanodeParameter<vector<float>>>> dynamicVectorParameters;
	std::map<int, shared_ptr<ofParameter<float>>> dynamicFloatParameters; // Keep parameters alive
	std::map<int, shared_ptr<ofParameter<vector<float>>>> dynamicVectorFloatParameters; // Keep parameters alive
	std::map<int, shared_ptr<ofParameter<string>>> dynamicStringParameters; // Keep name editors alive
	std::map<int, shared_ptr<ofParameter<void>>> dynamicRemovalButtons; // Remove parameter buttons
	
	// Store saved parameter names during preset loading to restore after VST queries
	std::map<int, std::string> savedParameterNames;
	std::array<VSTParameterInfo*, 1024> parameterInfoSlots;
	std::array<shared_ptr<ofxOceanodeParameter<float>>, 1024> dynamicScalarParameterSlots;
	std::array<shared_ptr<ofxOceanodeParameter<vector<float>>>, 1024> dynamicVectorParameterSlots;
	std::array<std::string, 1024> savedParameterNameSlots;
	std::array<uint8_t, 1024> savedParameterNamePresent;
	
	std::array<std::atomic<uint64_t>, 1024> feedbackSuppressUntil;
	
	// Last touched parameter tracking
	int lastTouchedIndex;
	uint64_t lastTouchedTime;  // Track when parameter was last touched for better filtering
	
	// State management
	bool isPresetLoading;
	bool pluginLoaded;
	
	// Preset restoration
	ofJson pendingPresetData;
	bool hasPendingPresetData;
	
	// Timer for delayed parameter application
	uint64_t parameterTimerStart;
	int parameterTimerDelay;
	bool parameterTimerActive;
	
	// MIDI state tracking (from scVSTI)
	vector<int> previousGates;
	vector<int> activeNotes; // Store currently playing notes to send note offs
	vector<int> activeNoteInstances; // Exact zero-based target used by each note-on
	
	// Bus management - now handles multiple instances per server
	std::map<ofxSCServer*, std::map<int, int>> outputBuses;
	std::map<ofxSCServer*, std::map<scNode*, int>> inputBuses;
	std::map<ofxSCServer*, int> defaultInputBuses;
	
	//MIDI CC
	std::map<int, MidiCCParameter> midiCCParameters; // CC number -> parameter info
	std::map<int, shared_ptr<ofxOceanodeParameter<float>>> dynamicMidiCCParameters; // CC -> GUI parameter
	std::map<int, shared_ptr<ofParameter<float>>> dynamicMidiCCFloatParameters; // Keep parameters alive
	std::map<int, shared_ptr<ofParameter<string>>> dynamicMidiCCNameParameters; // CC name editors
	std::map<int, shared_ptr<ofParameter<void>>> dynamicMidiCCRemovalButtons; // CC removal buttons
	
	// MIDI CC control parameters
	ofParameter<void> addMidiCC;
	ofParameter<int> midiCCToAdd;
	ofParameter<void> removeAllMidiCC;
	
	// MIDI CC methods (add to private section)
	void addMidiCCParameter(int ccNumber);
	void removeMidiCCParameter(int ccNumber);
	void removeAllMidiCCParameters();
	void sendMidiCC(int ccNumber, float value);
	void addMidiCCNameEditor(int ccNumber, const string& paramName);
	void addMidiCCRemovalButton(int ccNumber, const string& paramName);
	
	void propagateFirstInstanceViaFXP();
	
	// MIDI Output parameters
	ofParameter<vector<float>> noteOut;    // 128 elements: note velocity (0=off, >0=velocity)
	ofParameter<vector<float>> ccOut;      // 128 elements: CC values (0.0-1.0)

	// MIDI output 
	vector<float> currentNoteStates;       // Track current note velocities
	vector<float> currentCCStates;         // Track current CC values
	void handleVSTMidi(ofxOscMessage& msg);
	
	// MIDI output batching
	std::atomic<bool> midiOutputDirty;
	uint64_t lastMidiUpdateTime;
	std::mutex midiUpdateMutex;
	void updateMidiOutputs();

	// Update scheduling
	uint64_t lastMaintenanceTime;
	uint64_t maintenanceIntervalMs;

	// Hot-path parameter feedback state
	std::atomic<uint64_t> parameterUpdateGeneration[1024];
	std::atomic<bool> parameterDirty[1024];
	std::atomic<bool> dirtyParameterWorkPending;
	std::mutex dirtyParameterMutex;
	std::vector<int> dirtyParameterIndices;
	static const uint64_t PARAM_UPDATE_THROTTLE_MS = 16;
	
	// Batched GUI mirroring of VST feedback
	static const uint64_t BATCH_PROCESS_INTERVAL_MS = 8;
	uint64_t lastBatchProcessTime;
	std::array<std::atomic<float>, 1024> latestParameterValues;
	std::array<std::atomic<int>, 1024> latestParameterNodeIDs;
	std::array<float, 1024> pendingGUIValues;
	std::array<int, 1024> pendingGUINodeIDs;
	std::array<uint8_t, 1024> pendingGUISeen;
	std::vector<int> pendingGUIParamIndices;

	// GUI edits from the first plugin instance are coalesced once per update
	// tick, then sent to every peer instance using multi-pair /set messages.
	std::array<float, 1024> pendingPropagationValues;
	std::array<int, 1024> pendingPropagationSourceNodeIDs;
	std::array<uint8_t, 1024> pendingPropagationSeen;
	std::vector<int> pendingPropagationIndices;

	// Batched outgoing VST parameter sets
	std::array<std::vector<float>, 1024> pendingParameterSetValues;
	std::array<uint8_t, 1024> pendingParameterSetSeen;
	std::vector<int> pendingParameterSetIndices;
	std::atomic<bool> pendingParameterSetWorkPending;
	std::mutex pendingParameterSetMutex;
	// Reused by flushPendingVSTParameterSets() so each flush builds into
	// storage that already has capacity instead of allocating afresh.
	struct PendingSetBundle {
		ofxSCServer* server = nullptr;
		ofxOscBundle bundle;
		int messageCount = 0;
	};
	std::vector<PendingSetBundle> pendingSetBundles;
	
	// --- What each plugin instance was last sent ---------------------------
	// Oceanode connections pass a value on every notification, changed or
	// not, and VSTPlugin answers every /set with a /vst_param per parameter
	// and instance. A value an instance already holds is therefore not sent
	// again. The plugin can change its own state without us (FXP / program
	// loads, its editor, a /vst_update), so the record is only trusted while
	// nothing like that has happened: invalidateSentValues() drops all of it,
	// forgetSentParameter() one parameter, and feedback reporting a different
	// value drops that slot. While a preset or an FXP transfer is in flight
	// nothing is recorded and everything is sent, as before.
	struct SentParameterValues {
		uint64_t epoch = 0;          // valid only when == sentValuesEpoch
		std::vector<float> values;   // per activeInstanceTargets index
		std::vector<uint8_t> known;
	};
	std::array<SentParameterValues, 1024> sentParameterValues;
	uint64_t sentValuesEpoch = 1;
	void invalidateSentValues() { ++sentValuesEpoch; }
	void forgetSentParameter(int paramIndex) {
		if(paramIndex >= 0 && paramIndex < 1024) sentParameterValues[paramIndex].epoch = 0;
	}
	bool canTrustSentValues();
	// True when the instance already holds value; otherwise records it.
	bool instanceAlreadyHolds(int paramIndex, size_t instanceIndex, float value);
	void forgetSentValueOnFeedback(ofxOscMessage& msg);

	// Single-valued controls sent to every instance: mix (a synth control),
	// pitch bend and mod wheel (as the MIDI values actually sent), MIDI CCs.
	// Reset by the same invalidations.
	uint64_t sentControlsEpoch = 0;
	float sentMix = 0.0f;
	int sentPitchBend = -1;
	int sentModWheel = -1;
	std::array<int, 128> sentMidiCC;
	void refreshSentControls();
	bool controlAlreadySent(int& stored, int value);

	// --- MIDI batching ------------------------------------------------------
	// While a MidiBatch is alive, sendMidiToInstance() appends to one bundle
	// per server instead of sending a datagram per message and instance. Same
	// messages, same order, same send moment.
	std::vector<std::pair<ofxSCServer*, ofxOscBundle>> midiBatchBundles;
	int midiBatchDepth = 0;
	struct MidiBatch {
		explicit MidiBatch(scVST& o) : owner(o) { owner.midiBatchDepth++; }
		~MidiBatch() { if(--owner.midiBatchDepth == 0) owner.flushMidiBatch(); }
		MidiBatch(const MidiBatch&) = delete;
		MidiBatch& operator=(const MidiBatch&) = delete;
		scVST& owner;
	};
	void flushMidiBatch();

	// --- Keyboard piano while the node is selected ---------------------------
	// Plays the scKeyboardPiano layout into Pitch and Gate, borrowing
	// keyboardVoices voices until every key is up, while this node is selected
	// and an Oceanode canvas or a plugin editor has the keys. The editor is a
	// window of scsynth (or VSTPlugin's bridge host), so on macOS an event tap
	// reads its keys and keeps the piano keys from it (it beeps at them).
	static constexpr int keyboardVoices = 10;
	static uint64_t keyboardCaptureUntil;    // ms; the tap keeps piano keys until then
	static void installKeyboardTap();
	struct KeyboardNote { int key; int note; };  // note -1: pitch already held
	std::vector<KeyboardNote> keyboardHeld;     // oldest first
	std::vector<int> keyboardSlots;             // key per borrowed voice, -1 free
	std::vector<float> keyboardSavedPitch;
	std::vector<int> keyboardSavedGate;
	bool keyboardPlaying = false;
	int keyboardBase = 60;
	bool keyboardUpHeld = false, keyboardDownHeld = false;
	ofxOceanodeNode* keyboardNode = nullptr;    // this node's canvas entry, found lazily
	uint64_t keyboardNodeSearch = 0;
	void updateKeyboard();
	void applyKeyboardNotes();

	// Internal batch helpers
	void markParameterDirty(int paramIndex);
	void processPendingParameterUpdates();
	void queueVSTParameterSet(int paramIndex, const vector<float>& values);
	void flushPendingVSTParameterSets();

};

#endif /* scVST_h */
