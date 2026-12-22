//
//  scVSTFxp.inl
//  ofxOceanodeSuperCollider
//
//  scVST: FXP state files: write / read, sync between instances, cache.
//  Part of scVST.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scVST::handleVSTPresetWrite(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 3) {
		int nodeID = msg.getArgAsInt32(0);
		bool success = msg.getArgAsFloat(2) > 0.5f;
		
		if (!isMyVSTInstance(nodeID)) return;

		if(activeFXPWriteOperation == FXPWriteOperation::None || nodeID != activeFXPWriteNodeID) return;
		lastFXPWriteSucceeded = success;

		switch(activeFXPWriteOperation) {
			case FXPWriteOperation::PresetSave:
				waitingForFXPSave = false;
				break;

			case FXPWriteOperation::CacheSave:
				if(success) {
					try {
						std::ifstream file(activeFXPWritePath, std::ios::binary | std::ios::ate);
						if(file.is_open()) {
							std::streamsize size = file.tellg();
							file.seekg(0, std::ios::beg);

							cachedFXP.resize(size);
							if(file.read(reinterpret_cast<char*>(cachedFXP.data()), size)) {
								fxpCacheValid = true;
								saveCacheToGlobal();
								ofLogVerbose("scVST") << "FXP cached successfully for node '"
													 << activeFXPWriteNodeKey << "' (" << size << " bytes)";
							}
							file.close();
						}
					} catch(const std::exception& e) {
						ofLogWarning("scVST") << "Error caching FXP for node '" << activeFXPWriteNodeKey
											 << "': " << e.what();
						fxpCacheValid = false;
					}
				}

				fxpCacheSaveInProgress.store(false, std::memory_order_release);
				try {
					if(!activeFXPWritePath.empty()) ofFile::removeFile(activeFXPWritePath);
				} catch(...) {}

				if(fxpCacheSavePending.exchange(false, std::memory_order_acq_rel)) {
					scheduleImmediateFXPCache();
				}
				break;

			case FXPWriteOperation::UserExport:
				if(!success) {
					ofLogWarning("scVST") << "Failed to export FXP preset to: " << activeFXPWritePath;
				}
				break;

			case FXPWriteOperation::SyncSave:
				waitingForSyncFXPSave = false;
				if(success) {
					applySyncFXPToAllOtherInstances();
				} else {
					ofLogError("scVST") << "❌ FXP sync save failed - aborting sync";
					resetSyncFXPState(true);
				}
				break;

			case FXPWriteOperation::None:
				break;
		}

		clearActiveFXPWriteState();
	}
}

void scVST::handleVSTPresetRead(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 3) {
		int nodeID = msg.getArgAsInt32(0);
		bool success = msg.getArgAsFloat(2) > 0.5f;
		
		if (!isMyVSTInstance(nodeID)) return;
		
		// FXP PRESET LOADING: Set flag when FXP load starts to enable blocking locks
		if(success) {
			ofLogNotice("scVST") << "FXP load started for node " << nodeID << " - enabling blocking locks";
			isFXPLoading.store(true, std::memory_order_release);
			fxpLoadStartTime = ofGetElapsedTimeMillis();
			
			fxpAppliedInstances.insert(nodeID);
			/*
			 ofLogNotice("scVST") << "FXP successfully applied to instance " << nodeID
			 << " (" << fxpAppliedInstances.size() << "/"
			 << readyInstances.size() << " instances have FXP)";
			 */
		}
		
		if(waitingForFXPLoad) {
			waitingForFXPLoad = false;
		}
		
		if(activeFXPReadOperation == FXPReadOperation::SyncLoad) {
			/*
			 ofLogNotice("scVST") << "🎯 Sync FXP load " << (success ? "succeeded" : "failed")
			 << " on instance " << nodeID;
			 */
			
			if(success) {
				syncFXPAppliedInstances.insert(nodeID);
				
				// Check if all instances have been synchronized
				int expectedInstances = 0;
				for(auto& serverInstances : synthInstances) {
					expectedInstances += serverInstances.second.size();
				}
				expectedInstances--; // Subtract 1 for the source instance
				/*
				 ofLogNotice("scVST") << "📊 Sync progress: " << syncFXPAppliedInstances.size()
				 << "/" << expectedInstances << " instances synchronized";
				 */
				
				if(syncFXPAppliedInstances.size() >= expectedInstances) {
					//ofLogNotice("scVST") << "🎉 All instances synchronized via FXP!";
					
					// FXP PRESET LOADING: Clear flag after brief delay to allow parameter processing
					ofSleepMillis(500); // Allow time for all parameter updates to be processed
					ofLogNotice("scVST") << "FXP load complete - disabling blocking locks";
					
					// Optional: Update GUI parameters to reflect the new state
					queryVSTParametersAfterSync();
					
					// Clean up and reset sync state
					resetSyncFXPState(true);
					
					//ofLogNotice("scVST") << "🔓 Sync complete - feedback protection disabled";
				}
			} else {
				ofLogError("scVST") << "❌ Sync FXP load failed on instance " << nodeID;
				resetSyncFXPState(true);
			}
		}
		
		
		
		// Clean up temp file after a delay
		if(success) {
			cleanupTempFXPFile();
		}
	}
}

std::string scVST::createTempFXPPath() {
	std::string tempDir = ofFilePath::getUserHomeDir() + "/.tmp/";
	ofDirectory::createDirectory(tempDir, true, true);
	
	// Use node name + timestamp for uniqueness
	std::string safeName = getNodeCacheKey();
	// Replace any problematic characters in node name
	std::replace(safeName.begin(), safeName.end(), '/', '_');
	std::replace(safeName.begin(), safeName.end(), '\\', '_');
	std::replace(safeName.begin(), safeName.end(), ':', '_');
	std::replace(safeName.begin(), safeName.end(), ' ', '_');
	
	std::string filename = "oceanode_vst_" + safeName + "_" + uniqueTempSuffix() + ".fxp";
	return tempDir + filename;
}

void scVST::cleanupTempFXPFile() {
	if(!tempFXPPath.empty()) {
		try {
			ofFile::removeFile(tempFXPPath);
			//ofLogVerbose("scVST") << "Cleaned up temporary FXP file: " << tempFXPPath;
		} catch(const std::exception& e) {
			ofLogWarning("scVST") << "Could not remove temporary FXP file: " << e.what();
		}
		tempFXPPath.clear();
	}
}

void scVST::clearActiveFXPWriteState() {
	activeFXPWriteOperation = FXPWriteOperation::None;
	activeFXPWriteNodeID = -1;
	activeFXPWritePath.clear();
	activeFXPWriteNodeKey.clear();
	activeFXPWriteStartTime = 0;
}

void scVST::resetSyncFXPState(bool clearLoadingFlag) {
	waitingForSyncFXPSave = false;
	instancesBeingSynced.clear();
	syncFXPAppliedInstances.clear();
	syncInProgress = false;
	syncSourceNodeID = -1;
	activeFXPReadOperation = FXPReadOperation::None;
	cleanupTempSyncFXPFile();

	if(clearLoadingFlag) {
		isFXPLoading.store(false, std::memory_order_release);
	}

	if(fxpCacheSavePending.exchange(false, std::memory_order_acq_rel)) {
		scheduleImmediateFXPCache();
	}
}

void scVST::handleVSTUpdate(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 2) {
		int nodeID = msg.getArgAsInt32(0);
		
		if (!isMyVSTInstance(nodeID)) return;
		if (activeInstanceTargets.size() < 2) return;
		
		if (syncInProgress) {
			return;
		}
		
		if (isPresetLoading || hasPendingPresetData) {
			return;
		}
		
		if (instancesBeingSynced.count(nodeID) > 0) {
			return;
		}
		
		// Check if this is the first instance for its server (we only sync FROM those)
		if(firstInstanceNodeIDs.count(nodeID) > 0) {
			//ofLogNotice("scVST") << "🎯 Update came from first instance - syncing to all others via FXP";
			syncFirstInstanceToAllViaFXP(nodeID);
		} else {
			/*
			 ofLogNotice("scVST") << "ℹ️ Update came from non-first instance (node " << nodeID
			 << ") - ignoring to avoid conflicts";
			 */
		}
	}
}

void scVST::syncFirstInstanceToAllViaFXP(int sourceNodeID) {
	// Prevent multiple concurrent syncs
	if (syncInProgress) {
		ofLogWarning("scVST") << "⚠️ Sync already in progress - ignoring new sync request";
		return;
	}

	if(activeFXPWriteOperation != FXPWriteOperation::None) {
		ofLogWarning("scVST") << "Cannot start FXP sync while another FXP write operation is active";
		return;
	}
	
	// Find the first instance and its server
	ofxSCSynth* firstInstance = nullptr;
	ofxSCServer* firstServer = nullptr;
	
	for(auto& serverInstances : synthInstances) {
		if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
			if(serverInstances.second[0]->nodeID == sourceNodeID) {
				firstInstance = serverInstances.second[0];
				firstServer = serverInstances.first;
				break;
			}
		}
	}
	
	if(!firstInstance || !firstServer) {
		ofLogError("scVST") << "Could not find first instance for FXP sync";
		return;
	}
	
	//ofLogNotice("scVST") << "🔄 Starting FXP sync from instance " << sourceNodeID;
	
	// Mark sync as in progress
	syncInProgress = true;
	
	// Create temporary FXP file for sync
	tempSyncFXPPath = createTempSyncFXPPath();
	waitingForSyncFXPSave = true;
	activeFXPWriteOperation = FXPWriteOperation::SyncSave;
	activeFXPWriteNodeID = sourceNodeID;
	activeFXPWritePath = tempSyncFXPPath;
	activeFXPWriteNodeKey = getNodeCacheKey();
	activeFXPWriteStartTime = ofGetElapsedTimeMillis();
	syncSourceNodeID = sourceNodeID;
	syncFXPAppliedInstances.clear();
	instancesBeingSynced.clear();
	
	// Pre-populate the list of instances that will receive the FXP
	bool skipFirst = true;
	for(auto& serverInstances : synthInstances) {
		for(auto synth : serverInstances.second) {
			if(synth != nullptr) {
				if(skipFirst) {
					skipFirst = false;
					continue;
				}
				instancesBeingSynced.insert(synth->nodeID);
			}
		}
	}
	/*
	 ofLogNotice("scVST") << "🔒 Marked " << instancesBeingSynced.size()
	 << " instances as being synced (feedback protection)";
	 */
	// Request first instance to save its current state to FXP
	ofxOscMessage writeMsg;
	writeMsg.setAddress("/u_cmd");
	writeMsg.addIntArg(firstInstance->nodeID);
	writeMsg.addIntArg(vstUGenIndex());
	writeMsg.addStringArg("/program_write");
	writeMsg.addStringArg(tempSyncFXPPath);
	writeMsg.addIntArg(1); // async = true
	firstServer->sendMsg(writeMsg);
	
	//ofLogNotice("scVST") << "📝 Requested FXP save from first instance";
}

void scVST::applySyncFXPToAllOtherInstances() {
	//ofLogNotice("scVST") << "🔄 Applying sync FXP to all other instances";
		
	int appliedCount = 0;
	bool skipFirst = true;
	activeFXPReadOperation = FXPReadOperation::SyncLoad;
		
	for(auto& serverInstances : synthInstances) {
		if(serverInstances.first == nullptr) continue;
		
		for(auto synth : serverInstances.second) {
			if(synth != nullptr) {
				// Skip the first instance (source of the sync)
				if(skipFirst) {
					skipFirst = false;
					//ofLogVerbose("scVST") << "⏭️ Skipping source instance " << synth->nodeID;
					continue;
				}
				
				//ofLogNotice("scVST") << "📤 Applying FXP to instance " << synth->nodeID;
				
				// Send program_read command to load the FXP
				ofxOscMessage readMsg;
				readMsg.setAddress("/u_cmd");
				readMsg.addIntArg(synth->nodeID);
				readMsg.addIntArg(vstUGenIndex());
				readMsg.addStringArg("/program_read");
				readMsg.addStringArg(tempSyncFXPPath);
				readMsg.addIntArg(1); // async = true
				invalidateSentValues();  // /program_read changes the plugin state
				serverInstances.first->sendMsg(readMsg);
				
				appliedCount++;
			}
		}
	}
	
	//ofLogNotice("scVST") << "✅ Sent FXP load commands to " << appliedCount << " instances";
	
	if(appliedCount == 0) {
		// No other instances to sync to - clean up immediately and reset sync state
		resetSyncFXPState(false);
		
		//ofLogNotice("scVST") << "🔓 No instances to sync - feedback protection disabled";
	}
	// Otherwise, cleanup will happen when all instances confirm they've loaded
}

void scVST::queryVSTParametersAfterSync() {
	// Query parameters from first instance to update GUI
	for(auto& serverInstances : synthInstances) {
		if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
			ofxOscMessage paramQueryMsg;
			paramQueryMsg.setAddress("/u_cmd");
			paramQueryMsg.addIntArg(serverInstances.second[0]->nodeID);
			paramQueryMsg.addIntArg(vstUGenIndex());
			paramQueryMsg.addStringArg("/param_query");
			paramQueryMsg.addIntArg(0);    // Start parameter index
			paramQueryMsg.addIntArg(128);  // Query first 128 parameters
			serverInstances.first->sendMsg(paramQueryMsg);
			
			//ofLogNotice("scVST") << "🔍 Querying parameters after FXP sync to update GUI";
			break; // Only query from first server
		}
	}
}

std::string scVST::createTempSyncFXPPath() {
	std::string tempDir = ofFilePath::getUserHomeDir() + "/.tmp/";
	ofDirectory::createDirectory(tempDir, true, true);
	
	std::string safeName = getNodeCacheKey();
	std::replace(safeName.begin(), safeName.end(), '/', '_');
	std::replace(safeName.begin(), safeName.end(), '\\', '_');
	std::replace(safeName.begin(), safeName.end(), ':', '_');
	std::replace(safeName.begin(), safeName.end(), ' ', '_');
	
	std::string filename = "oceanode_vst_sync_" + safeName + "_" + uniqueTempSuffix() + ".fxp";
	return tempDir + filename;
}
void scVST::cleanupTempSyncFXPFile() {
	if(!tempSyncFXPPath.empty()) {
		try {
			ofFile::removeFile(tempSyncFXPPath);
			//ofLogVerbose("scVST") << "🗑️ Cleaned up temporary sync FXP file: " << tempSyncFXPPath;
		} catch(const std::exception& e) {
			ofLogWarning("scVST") << "Could not remove temporary sync FXP file: " << e.what();
		}
		tempSyncFXPPath.clear();
	}
}

void scVST::saveFXPToUserChosenPath() {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for FXP save";
		return;
	}

	if(activeFXPWriteOperation != FXPWriteOperation::None ||
	   activeFXPReadOperation != FXPReadOperation::None ||
	   syncInProgress) {
		ofLogWarning("scVST") << "Cannot export FXP while another FXP operation is active";
		return;
	}
	
	// Find first instance
	ofxSCSynth* firstInstance = nullptr;
	ofxSCServer* firstServer = nullptr;
	
	for(auto& serverInstances : synthInstances) {
		if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
			firstInstance = serverInstances.second[0];
			firstServer = serverInstances.first;
			break;
		}
	}
	
	if(!firstInstance || !firstServer) {
		ofLogError("scVST") << "Could not find VST instance for FXP save";
		return;
	}
	
	// Get plugin name for default filename
	string defaultFilename = "preset.fxp";
	if(!currentPluginPath.empty()) {
		string pluginName = ofFilePath::getBaseName(currentPluginPath);
		defaultFilename = pluginName + "_preset.fxp";
	}
	
	// Open file dialog
	ofFileDialogResult result = ofSystemSaveDialog(defaultFilename, "Save VST Preset as FXP");
	
	if(result.bSuccess) {
		string savePath = result.getPath();
		
		// Ensure .fxp extension
		if(ofToLower(ofFilePath::getFileExt(savePath)) != "fxp") {
			savePath += ".fxp";
		}
		
		//ofLogNotice("scVST") << "Saving FXP preset to: " << savePath;

		activeFXPWriteOperation = FXPWriteOperation::UserExport;
		activeFXPWriteNodeID = firstInstance->nodeID;
		activeFXPWritePath = savePath;
		activeFXPWriteNodeKey.clear();
		activeFXPWriteStartTime = ofGetElapsedTimeMillis();
		
		// Send the write command
		ofxOscMessage writeMsg;
		writeMsg.setAddress("/u_cmd");
		writeMsg.addIntArg(firstInstance->nodeID);
		writeMsg.addIntArg(vstUGenIndex());
		writeMsg.addStringArg("/program_write");
		writeMsg.addStringArg(savePath);
		writeMsg.addIntArg(1); // async = true
		firstServer->sendMsg(writeMsg);
	}
}

void scVST::scheduleImmediateFXPCache() {
	if(!pluginLoaded || synthInstances.empty() || oceanodePresetLoading || hasPendingPresetData) {
		return;
	}
	
	fxpCacheScheduledTime = ofGetElapsedTimeMillis() + 100;
	fxpCacheScheduled = true;
}

// NEW: Debounced parameter caching method
void scVST::scheduleParameterDebouncedCache() {
	if(!pluginLoaded || synthInstances.empty() || oceanodePresetLoading || hasPendingPresetData) {
		return;
	}
	
	lastParameterChangeTime = ofGetElapsedTimeMillis();
	parameterCacheScheduled = true;
}

// NEW: Update debounced parameter cache
void scVST::updateParameterDebouncedCacheIfNeeded() {
	if(!parameterCacheScheduled) return;
	
	uint64_t currentTime = ofGetElapsedTimeMillis();
	if(currentTime >= (lastParameterChangeTime + parameterDebounceDelay)) {
		parameterCacheScheduled = false;
		
		std::string nodeKey = getNodeCacheKey();
		ofLogVerbose("scVST") << "Debounce period elapsed for node '" << nodeKey
							 << "'; saving FXP to cache";
		
		saveFXPToCache();
	}
}

void scVST::updateFXPCacheIfNeeded() {
	if(!fxpCacheScheduled) return;
	
	uint64_t currentTime = ofGetElapsedTimeMillis();
	if(currentTime >= fxpCacheScheduledTime) {
		fxpCacheScheduled = false;
		saveFXPToCache();
	}
}

// NEW: Helper methods for smart source selection
bool scVST::shouldUsePresetFXP() const {
	return hasSavedFXPData && !vstStateModifiedSincePreset && !oceanodePresetLoading;
}

bool scVST::shouldUseCachedFXP() const {
	return fxpCacheValid && vstStateModifiedSincePreset && !oceanodePresetLoading;
}

void scVST::resetVSTModificationTracking() {
	vstStateModifiedSincePreset = false;
	lastParameterChangeTime = 0;
	parameterCacheScheduled = false;
	
}

void scVST::saveFXPToCache() {
	std::string nodeKey = getNodeCacheKey();
	ofLogVerbose("scVST") << "saveFXPToCache called for node '" << nodeKey
						 << "' - current fxpCacheValid:" << fxpCacheValid;
	
	if(synthInstances.empty() || oceanodePresetLoading || hasPendingPresetData) {
		ofLogVerbose("scVST") << "saveFXPToCache blocked for node '" << nodeKey << "'";
		return;
	}

	if(syncInProgress ||
	   activeFXPReadOperation != FXPReadOperation::None ||
	   isFXPLoading.load(std::memory_order_acquire)) {
		fxpCacheSavePending.store(true, std::memory_order_release);
		ofLogVerbose("scVST") << "saveFXPToCache deferred for node '" << nodeKey
							 << "' until FXP loading/sync completes";
		return;
	}

	if(fxpCacheSaveInProgress.load(std::memory_order_acquire) ||
	   activeFXPWriteOperation != FXPWriteOperation::None) {
		fxpCacheSavePending.store(true, std::memory_order_release);
		ofLogVerbose("scVST") << "saveFXPToCache deferred for node '" << nodeKey
							 << "' because another FXP write operation is already in progress";
		return;
	}
	
	// Find first instance
	ofxSCSynth* firstInstance = nullptr;
	ofxSCServer* firstServer = nullptr;
	
	for(auto& serverInstances : synthInstances) {
		if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
			firstInstance = serverInstances.second[0];
			firstServer = serverInstances.first;
			break;
		}
	}
	
	if(!firstInstance || !firstServer) {
		return;
	}

	ofLogVerbose("scVST") << "💾 Saving current VST state to cache for node '" << nodeKey << "'";
	fxpCacheSaveInProgress.store(true, std::memory_order_release);
	string tempPath = createTempFXPPath();
	activeFXPWriteOperation = FXPWriteOperation::CacheSave;
	activeFXPWriteNodeID = firstInstance->nodeID;
	activeFXPWritePath = tempPath;
	activeFXPWriteNodeKey = nodeKey;
	activeFXPWriteStartTime = ofGetElapsedTimeMillis();

	// Send async write command
	ofxOscMessage writeMsg;
	writeMsg.setAddress("/u_cmd");
	writeMsg.addIntArg(firstInstance->nodeID);
	writeMsg.addIntArg(vstUGenIndex());
	writeMsg.addStringArg("/program_write");
	writeMsg.addStringArg(tempPath);
	writeMsg.addIntArg(1); // async = true
	firstServer->sendMsg(writeMsg);
}

std::string scVST::getNodeCacheKey() {
	// Node names repeat across Macros ("SC VST 1" in two of them), so the canvas
	// path keeps one node's cached plugin state from reaching another.
	const std::string name = getParameterGroup().getName();
	const std::string parents = getParents();
	return parents.empty() ? name : parents + "/" + name;
}

void scVST::loadCacheFromGlobal() {
	std::lock_guard<std::mutex> lock(globalCacheMutex);
	std::string key = getNodeCacheKey();
	
	if(globalFXPCache.count(key) > 0 && globalFXPCacheValid.count(key) > 0 && globalFXPCacheValid[key]) {
		cachedFXP = globalFXPCache[key];
		fxpCacheValid = true;
		ofLogNotice("scVST") << "📥 Loaded cached FXP for node '" << key << "' (" << cachedFXP.size() << " bytes)";
	} else {
		fxpCacheValid = false;
		ofLogVerbose("scVST") << "📭 No cached FXP found for node '" << key << "'";
	}
}

void scVST::saveCacheToGlobal() {
	if(!fxpCacheValid || cachedFXP.empty()) return;
	
	std::lock_guard<std::mutex> lock(globalCacheMutex);
	std::string key = getNodeCacheKey();
	
	globalFXPCache[key] = cachedFXP;
	globalFXPCacheValid[key] = true;
	
	ofLogNotice("scVST") << "📤 Saved FXP cache for node '" << key << "' (" << cachedFXP.size() << " bytes)";
}

void scVST::propagateFirstInstanceViaFXP() {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for propagation";
		return;
	}
	
	// Find first instance
	ofxSCSynth* firstInstance = nullptr;
	ofxSCServer* firstServer = nullptr;
	
	for(auto& serverInstances : synthInstances) {
		if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
			firstInstance = serverInstances.second[0];
			firstServer = serverInstances.first;
			break;
		}
	}
	
	if(!firstInstance || !firstServer) {
		ofLogError("scVST") << "Could not find first VST instance for propagation";
		return;
	}
	
	ofLogNotice("scVST") << "Propagating complete VST state from instance " << firstInstance->nodeID;
	syncFirstInstanceToAllViaFXP(firstInstance->nodeID);
}
