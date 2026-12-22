//
//  scVSTPresets.inl
//  ofxOceanodeSuperCollider
//
//  scVST: preset save / load and the Oceanode preset hooks.
//  Part of scVST.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scVST::presetSave(ofJson &json) {
	string nodeKey = getParameterGroup().getName();
	//ofLogNotice("scVST") << "=== PRESET SAVE (WITH FXP DATA) for node '" << nodeKey << "' ===";
	
	// Create a node-specific section in the JSON
	if(!json.contains("vstNodes") || !json["vstNodes"].is_object()) {
		json["vstNodes"] = ofJson::object();
	}
	ofJson& nodeJson = json["vstNodes"][nodeKey];  // Namespace under vstNodes
	nodeJson = ofJson::object();
	
	// Save metadata
	nodeJson["currentPluginPath"] = currentPluginPath;
	// Only where the file holds several plugins; older patches have none
	if(!currentPluginKey.empty()) nodeJson["currentPluginKey"] = currentPluginKey;
	nodeJson["enableMultithreading"] = enableMultithreading.get();
	nodeJson["monoInstancing"] = monoInstancing.get();
	nodeJson["transportPlay"] = transportPlay.get();
	nodeJson["transportPosition"] = transportPosition.get();
	nodeJson["tempo"] = tempo.get();
	nodeJson["timeSignatureNum"] = timeSignatureNum.get();
	nodeJson["timeSignatureDenom"] = timeSignatureDenom.get();
	nodeJson["pitchBend"] = pitchBend.get();
	nodeJson["modWheel"] = modWheel.get();
	
	// Save FXP data from first instance if available
	if(!synthInstances.empty()) {
		ofxSCSynth* firstInstance = nullptr;
		ofxSCServer* firstServer = nullptr;
		bool canCaptureFXP = true;
		
		// Find first instance
		for(auto& serverInstances : synthInstances) {
			if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
				firstInstance = serverInstances.second[0];
				firstServer = serverInstances.first;
				break;
			}
		}
		
			if(firstInstance && firstServer) {
				//ofLogNotice("scVST") << "Saving FXP preset from first instance (node " << firstInstance->nodeID << ") for '" << nodeKey << "'";
				bool hasCacheFallback = fxpCacheValid && !cachedFXP.empty();

				if(activeFXPWriteOperation != FXPWriteOperation::None ||
				   activeFXPReadOperation != FXPReadOperation::None ||
				   syncInProgress ||
				   isFXPLoading.load(std::memory_order_acquire)) {
					int busyWaitCount = 0;
					int busyMaxWait = hasCacheFallback ? 3 : 50;
					while((activeFXPWriteOperation != FXPWriteOperation::None ||
						   activeFXPReadOperation != FXPReadOperation::None ||
						   syncInProgress ||
						   isFXPLoading.load(std::memory_order_acquire)) &&
						  busyWaitCount < busyMaxWait) {
						firstServer->process();
						ofSleepMillis(100);
						busyWaitCount++;
					}

					if(activeFXPWriteOperation != FXPWriteOperation::None ||
					   activeFXPReadOperation != FXPReadOperation::None ||
					   syncInProgress ||
					   isFXPLoading.load(std::memory_order_acquire)) {
						if(hasCacheFallback) {
							ofLogWarning("scVST") << "Preset save falling back to cached FXP for '"
												  << nodeKey << "' because another FXP operation is still active";
						} else {
							ofLogError("scVST") << "Timeout waiting for previous FXP operation before preset save for '" << nodeKey << "'";
						}
						canCaptureFXP = false;
					}
				}
				
				if(canCaptureFXP) {
					// Create temporary file for FXP data
					tempFXPPath = createTempFXPPath();
					waitingForFXPSave = true;
					lastFXPWriteSucceeded = false;
					activeFXPWriteOperation = FXPWriteOperation::PresetSave;
					activeFXPWriteNodeID = firstInstance->nodeID;
					activeFXPWritePath = tempFXPPath;
					activeFXPWriteNodeKey = nodeKey;
					activeFXPWriteStartTime = ofGetElapsedTimeMillis();
					
					// Request VST to write preset to file
					ofxOscMessage writeMsg;
					writeMsg.setAddress("/u_cmd");
					writeMsg.addIntArg(firstInstance->nodeID);
					writeMsg.addIntArg(vstUGenIndex());
					writeMsg.addStringArg("/program_write");
					writeMsg.addStringArg(tempFXPPath);
					writeMsg.addIntArg(1); // async = true
					firstServer->sendMsg(writeMsg);
					
					// Wait for write completion with timeout
					int maxWait = 50; // 5 seconds
					int waitCount = 0;
					
					while(waitingForFXPSave && waitCount < maxWait) {
						firstServer->process();
						ofSleepMillis(100);
						waitCount++;
					}
					
					if(!waitingForFXPSave && lastFXPWriteSucceeded) {
						// Successfully saved, read the file into memory
						try {
							std::ifstream file(tempFXPPath, std::ios::binary | std::ios::ate);
							if(file.is_open()) {
								std::streamsize size = file.tellg();
								file.seekg(0, std::ios::beg);
								
								std::vector<uint8_t> buffer(size);
								if(file.read(reinterpret_cast<char*>(buffer.data()), size)) {
									// Store as base64 encoded string in JSON
									string base64Data = base64Encode(buffer);
									nodeJson["fxpData"] = base64Data;
									nodeJson["fxpDataSize"] = size;
									
									// Store in memory for later use
									savedFXPData = buffer;
									hasSavedFXPData = true;
								} else {
									ofLogError("scVST") << "Error reading FXP file content for '" << nodeKey << "'";
								}
								file.close();
							} else {
								ofLogError("scVST") << "FXP file not found after write: " << tempFXPPath << " for '" << nodeKey << "'";
							}
						} catch(const std::exception& e) {
							ofLogError("scVST") << "Error reading FXP file for '" << nodeKey << "': " << e.what();
						}
						
						// Clean up temp file
						cleanupTempFXPFile();
					} else {
						if(waitingForFXPSave) {
							ofLogError("scVST") << "Timeout waiting for FXP save for '" << nodeKey << "'";
							waitingForFXPSave = false;
							clearActiveFXPWriteState();
						} else {
							ofLogError("scVST") << "FXP save failed for '" << nodeKey << "'";
						}

						cleanupTempFXPFile();
						canCaptureFXP = false;
					}
				}

				if(!canCaptureFXP && hasCacheFallback) {
					string base64Data = base64Encode(cachedFXP);
					nodeJson["fxpData"] = base64Data;
					nodeJson["fxpDataSize"] = cachedFXP.size();
					savedFXPData = cachedFXP;
					hasSavedFXPData = true;
					ofLogWarning("scVST") << "Using cached FXP fallback while saving preset for '" << nodeKey << "'";
				}
		}
	}
	
	// Save GUI parameter structure and values
	if(!dynamicVectorParameters.empty() || !dynamicParameters.empty()) {
		nodeJson["vstParameters"] = ofJson::object();
		
		// Save vector parameters with enhanced metadata
		for(auto& param : dynamicVectorParameters) {
			int paramIndex = param.first;
			try {
				ofJson paramData;
				paramData["index"] = paramIndex;
				paramData["isVector"] = true;
				paramData["vectorValue"] = param.second->getParameter().get();
				
				// Save display name, original name, and registered name
				if(parameterInfoMap.count(paramIndex) > 0) {
					paramData["name"] = parameterInfoMap[paramIndex].displayName;
					paramData["originalName"] = parameterInfoMap[paramIndex].originalName;
					paramData["registeredName"] = parameterInfoMap[paramIndex].registeredName;
					paramData["isConnected"] = parameterInfoMap[paramIndex].isConnected;
					paramData["isPersistent"] = parameterInfoMap[paramIndex].isPersistent;
				} else {
					paramData["name"] = "Param" + ofToString(paramIndex);
					paramData["originalName"] = "Param" + ofToString(paramIndex);
					paramData["registeredName"] = "Param" + ofToString(paramIndex);
					paramData["isConnected"] = false;
					paramData["isPersistent"] = true;
				}
				
				// Check if parameter has external connections
				if(param.second->getInConnection()) {
					paramData["hasExternalConnection"] = true;
				}
				
				if(!paramData["vectorValue"].empty()) {
					paramData["value"] = paramData["vectorValue"][0];
				}
				
				nodeJson["vstParameters"][ofToString(paramIndex)] = paramData;
				
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error saving vector parameter " << paramIndex << " for '" << nodeKey << "': " << e.what();
			}
		}
		
		// Save scalar parameters (legacy support)
		for(auto& param : dynamicParameters) {
			int paramIndex = param.first;
			if(dynamicVectorParameters.count(paramIndex) == 0) {
				try {
					ofJson paramData;
					paramData["index"] = paramIndex;
					paramData["isVector"] = false;
					paramData["value"] = param.second->getParameter().get();
					
					if(parameterInfoMap.count(paramIndex) > 0) {
						paramData["name"] = parameterInfoMap[paramIndex].displayName;
					} else {
						paramData["name"] = "Param" + ofToString(paramIndex);
					}
					
					nodeJson["vstParameters"][ofToString(paramIndex)] = paramData;
					
				} catch(const std::exception& e) {
					ofLogError("scVST") << "Error saving scalar parameter " << paramIndex << " for '" << nodeKey << "': " << e.what();
				}
			}
		}
		
		nodeJson["vstDataType"] = "fxp_plus_gui_parameters";
	} else {
		nodeJson["vstDataType"] = "fxp_only";
	}
	
	if(!midiCCParameters.empty()) {
		nodeJson["midiCCParameters"] = ofJson::object();
		
		for(auto& ccParam : midiCCParameters) {
			int ccNumber = ccParam.first;
			try {
				ofJson ccData;
				ccData["ccNumber"] = ccNumber;
				ccData["displayName"] = ccParam.second.displayName;
				ccData["enabled"] = ccParam.second.enabled;
				
				if(dynamicMidiCCParameters.count(ccNumber) > 0) {
					ccData["value"] = dynamicMidiCCParameters[ccNumber]->getParameter().get();
				} else {
					ccData["value"] = ccParam.second.value;
				}
				
				nodeJson["midiCCParameters"][ofToString(ccNumber)] = ccData;
				
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error saving MIDI CC parameter " << ccNumber << ": " << e.what();
			}
		}
	}
	
	//ofLogNotice("scVST") << "Finished preset save for node '" << nodeKey << "'";
}

void scVST::loadBeforeConnections(ofJson &json) {
	string nodeKey = getParameterGroup().getName();
	//ofLogNotice("scVST") << "=== LOAD BEFORE CONNECTIONS (CREATE GUI PARAMETERS) for node '" << nodeKey << "' ===";
	
	// Check if we have node-specific data
	if(!json.contains("vstNodes") || !json["vstNodes"].contains(nodeKey)) {
		ofLogWarning("scVST") << "❌ No VST data found for node '" << nodeKey << "' in preset JSON!";
		isPresetLoading = false;
		return;
	}
	
	ofJson& nodeJson = json["vstNodes"][nodeKey];
	
	// FIRST: Set the loading flag to prevent plugin selector from triggering
	isPresetLoading = true;
	//ofLogNotice("scVST") << "🔒 Set isPresetLoading = TRUE to prevent plugin selector triggering for '" << nodeKey << "'";
	
	// Deserialize basic parameters first
	deserializeParameter(nodeJson, enableMultithreading);
	deserializeParameter(nodeJson, monoInstancing);
	deserializeParameter(nodeJson, transportPlay);
	deserializeParameter(nodeJson, transportPosition);
	deserializeParameter(nodeJson, tempo);
	deserializeParameter(nodeJson, timeSignatureNum);
	deserializeParameter(nodeJson, timeSignatureDenom);
	deserializeParameter(nodeJson, pitchBend);
	deserializeParameter(nodeJson, modWheel);
	
	// NEW: Backward compatibility - only deserialize mix if it exists in the preset
	// Old presets won't have this parameter, so we skip it to avoid crashes
	if(nodeJson.contains("Mix") && !nodeJson["Mix"].is_null()) {
		try {
			deserializeParameter(nodeJson, mix);
			// Validate the deserialized value
			float mixValue = mix.get();
			if(std::isnan(mixValue) || std::isinf(mixValue) || mixValue < 0.0f || mixValue > 1.0f) {
				ofLogWarning("scVST") << "Invalid mix value detected (" << mixValue << "), resetting to 1.0";
				mix.setWithoutEventNotifications(1.0f);
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error deserializing mix parameter: " << e.what() << " - using default";
			mix.setWithoutEventNotifications(1.0f);
		}
	} else {
		// Set default value for old presets (100% wet)
		mix.setWithoutEventNotifications(1.0f);
		ofLogNotice("scVST") << "Old preset detected - setting mix to default value (1.0)";
	}
	
	if(nodeJson.contains("currentPluginPath") && !nodeJson["currentPluginPath"].is_null()) {
		string savedPluginPath = static_cast<string>(nodeJson["currentPluginPath"]);
		
		ofLogNotice("scVST") << "🔍 Preset contains plugin path: " << savedPluginPath;
		
		// CRITICAL: Set currentPluginPath FIRST - this is the authoritative source from the preset
		currentPluginPath = savedPluginPath;
		currentPluginKey = nodeJson.contains("currentPluginKey") && nodeJson["currentPluginKey"].is_string()
			? nodeJson["currentPluginKey"].get<std::string>() : std::string();
		
		// Now find the correct index for GUI display
		int foundIndex = -1;
		
		// Normalize the saved path for comparison (remove trailing slashes, normalize separators)
		string normalizedSavedPath = savedPluginPath;
		while(!normalizedSavedPath.empty() && (normalizedSavedPath.back() == '/' || normalizedSavedPath.back() == '\\')) {
			normalizedSavedPath.pop_back();
		}
		
		// First try: exact path match (with normalization)
		for(int i = 0; i < pluginPaths.size(); i++) {
			string normalizedCurrentPath = pluginPaths[i];
			while(!normalizedCurrentPath.empty() && (normalizedCurrentPath.back() == '/' || normalizedCurrentPath.back() == '\\')) {
				normalizedCurrentPath.pop_back();
			}
			
			if(normalizedCurrentPath == normalizedSavedPath) {
				foundIndex = i;
				currentPluginPath = pluginPaths[i]; // Use the exact path from the list
				ofLogNotice("scVST") << "✅ Found exact plugin path match at index " << i;
				break;
			}
		}
		
		// Second try: case-insensitive path match
		if(foundIndex < 0) {
			string lowerSavedPath = ofToLower(normalizedSavedPath);
			for(int i = 0; i < pluginPaths.size(); i++) {
				string normalizedCurrentPath = pluginPaths[i];
				while(!normalizedCurrentPath.empty() && (normalizedCurrentPath.back() == '/' || normalizedCurrentPath.back() == '\\')) {
					normalizedCurrentPath.pop_back();
				}
				
				if(ofToLower(normalizedCurrentPath) == lowerSavedPath) {
					foundIndex = i;
					currentPluginPath = pluginPaths[i];
					ofLogNotice("scVST") << "✅ Found case-insensitive path match at index " << i;
					break;
				}
			}
		}
		
		// Third try: match by filename only (plugin may have moved to different folder)
		if(foundIndex < 0) {
			string savedPluginName = ofFilePath::getBaseName(savedPluginPath);
			string savedPluginExt = ofToLower(ofFilePath::getFileExt(savedPluginPath));
			
			ofLogNotice("scVST") << "⚠️ Path not found, searching by filename: " << savedPluginName << " (ext: " << savedPluginExt << ")";
			
			// First try to match with same extension
			for(int i = 0; i < pluginPaths.size(); i++) {
				string currentPluginName = ofFilePath::getBaseName(pluginPaths[i]);
				string currentPluginExt = ofToLower(ofFilePath::getFileExt(pluginPaths[i]));
				
				if(currentPluginName == savedPluginName && currentPluginExt == savedPluginExt) {
					foundIndex = i;
					currentPluginPath = pluginPaths[i];
					ofLogWarning("scVST") << "⚠️ Plugin found at different location:";
					ofLogWarning("scVST") << "   Old: " << savedPluginPath;
					ofLogWarning("scVST") << "   New: " << pluginPaths[i];
					break;
				}
			}
		}
		
		// Fourth try: match by filename, any extension (handles .vst vs .vst3)
		if(foundIndex < 0) {
			string savedPluginName = ofFilePath::getBaseName(savedPluginPath);
			
			for(int i = 0; i < pluginPaths.size(); i++) {
				string currentPluginName = ofFilePath::getBaseName(pluginPaths[i]);
				
				if(ofToLower(currentPluginName) == ofToLower(savedPluginName)) {
					foundIndex = i;
					currentPluginPath = pluginPaths[i];
					ofLogWarning("scVST") << "⚠️ Plugin found with different extension:";
					ofLogWarning("scVST") << "   Old: " << savedPluginPath;
					ofLogWarning("scVST") << "   New: " << pluginPaths[i];
					break;
				}
			}
		}
		
		// Fifth try: match by display name in availablePlugins (handles subfolder prefixes)
		if(foundIndex < 0) {
			string savedPluginName = ofFilePath::getBaseName(savedPluginPath);
			
			ofLogNotice("scVST") << "⚠️ Trying display name match for: " << savedPluginName;
			
			for(int i = 0; i < availablePlugins.size(); i++) {
				// availablePlugins might have format "Folder/PluginName" or just "PluginName"
				string displayName = availablePlugins[i];
				
				// Check if display name ends with the saved plugin name
				size_t slashPos = displayName.rfind('/');
				string pluginNameOnly = (slashPos != string::npos) ? displayName.substr(slashPos + 1) : displayName;
				
				if(ofToLower(pluginNameOnly) == ofToLower(savedPluginName)) {
					foundIndex = i;
					currentPluginPath = pluginPaths[i];
					ofLogWarning("scVST") << "⚠️ Plugin found via display name match:";
					ofLogWarning("scVST") << "   Looking for: " << savedPluginName;
					ofLogWarning("scVST") << "   Found: " << displayName << " -> " << pluginPaths[i];
					break;
				}
			}
		}
		
		// Update the selector index for GUI display
		if(foundIndex >= 0) {
			pluginSelector.setWithoutEventNotifications(foundIndex);
			ofLogNotice("scVST") << "✅ Plugin selector set to index " << foundIndex;
			ofLogNotice("scVST") << "   Display name: " << (foundIndex < availablePlugins.size() ? availablePlugins[foundIndex] : "N/A");
			ofLogNotice("scVST") << "   Path: " << currentPluginPath;
		} else {
			ofLogError("scVST") << "❌ Could not find saved plugin in current plugin list!";
			ofLogError("scVST") << "   Saved path: " << savedPluginPath;
			ofLogError("scVST") << "   Available plugins:";
			for(int i = 0; i < std::min((int)availablePlugins.size(), 10); i++) {
				ofLogError("scVST") << "     [" << i << "] " << availablePlugins[i] << " -> " << pluginPaths[i];
			}
			if(availablePlugins.size() > 10) {
				ofLogError("scVST") << "     ... and " << (availablePlugins.size() - 10) << " more";
			}
			
			// Keep currentPluginPath as savedPluginPath - might still work
			// Set selector to 0 to avoid undefined state
			if(!pluginPaths.empty()) {
				pluginSelector.setWithoutEventNotifications(0);
				ofLogWarning("scVST") << "⚠️ Selector defaulted to index 0, but will load: " << currentPluginPath;
			}
		}
		
		ofLogNotice("scVST") << "📝 Final state:";
		ofLogNotice("scVST") << "   currentPluginPath: " << currentPluginPath;
		ofLogNotice("scVST") << "   pluginSelector: " << pluginSelector.get();
	}
	
	// Load FXP data if available (but don't apply yet)
	if(nodeJson.contains("fxpData") && !nodeJson["fxpData"].is_null()) {
		try {
			string base64Data = nodeJson["fxpData"];
			savedFXPData = base64Decode(base64Data);
			hasSavedFXPData = true;
			
			//ofLogNotice("scVST") << "Loaded FXP data for later application (" << savedFXPData.size() << " bytes) for '" << nodeKey << "'";
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error loading FXP data for '" << nodeKey << "': " << e.what();
			hasSavedFXPData = false;
		}
	} else {
		hasSavedFXPData = false;
	}
	
	// Debug the JSON structure
	if(nodeJson.contains("vstParameters") && !nodeJson["vstParameters"].is_null()) {
		//ofLogNotice("scVST") << "📄 JSON contains " << nodeJson["vstParameters"].size() << " parameters to restore for '" << nodeKey << "'";
		
		// Create GUI parameters immediately so connections can be restored
		//ofLogNotice("scVST") << "🔧 Creating GUI parameters for connection restoration for '" << nodeKey << "'";
		
		// FIX: Only clear parameters if we're loading a different plugin
		// Don't clear if parameters were already created for this preset
		bool shouldClearParameters = false;
		
		// Check if we have a plugin mismatch
		if(!currentPluginPath.empty() && nodeJson.contains("currentPluginPath")) {
			string savedPluginPath = nodeJson["currentPluginPath"];
			if(savedPluginPath != currentPluginPath) {
				shouldClearParameters = true;
				ofLogWarning("scVST") << "⚠️ Plugin mismatch detected, clearing existing parameters";
			}
		}
		
		// Only clear if necessary
		if(shouldClearParameters && (!dynamicParameters.empty() || !dynamicVectorParameters.empty() || !parameterInfoMap.empty())) {
			ofLogWarning("scVST") << "⚠️ Clearing existing parameters before loading new plugin parameters";
			removeAllDynamicParametersForce();
			clearParameterMaps();
		}
		
		int createdCount = 0;
		int skippedCount = 0;
		
		for(auto& item : nodeJson["vstParameters"].items()) {
			try {
				int paramIndex = ofToInt(item.key());
				if(item.value().is_object()) {
					
					// Skip if parameter already exists
					if(dynamicVectorParameters.count(paramIndex) > 0 ||
					   dynamicParameters.count(paramIndex) > 0) {
						skippedCount++;
						//ofLogVerbose("scVST") << "⏭️ Skipping existing parameter " << paramIndex << " for '" << nodeKey << "'";
						continue;
					}
					
					// Extract parameter info from preset with enhanced metadata
					string paramName = "Param" + ofToString(paramIndex);
					string originalName = paramName;
					string registeredName = "";  // Will be set when parameter is created
					bool isConnected = false;
					bool isPersistent = true;
					
					if(item.value().contains("name") && !item.value()["name"].is_null()) {
						paramName = item.value()["name"];
					}
					
					if(item.value().contains("originalName") && !item.value()["originalName"].is_null()) {
						originalName = item.value()["originalName"];
					}
					
					// Load the registered name if available (for proper removal later)
					if(item.value().contains("registeredName") && !item.value()["registeredName"].is_null()) {
						registeredName = item.value()["registeredName"];
					}
					
					if(item.value().contains("isConnected")) {
						isConnected = static_cast<bool>(item.value()["isConnected"]);
					}
					
					if(item.value().contains("isPersistent")) {
						isPersistent = static_cast<bool>(item.value()["isPersistent"]);
					}
					
					vector<float> initialValues = {0.0f};
					if(item.value().contains("isVector") && static_cast<bool>(item.value()["isVector"])) {
						if(item.value().contains("vectorValue") && !item.value()["vectorValue"].empty()) {
							auto jsonArray = item.value()["vectorValue"];
							initialValues.clear();
							for(auto& val : jsonArray) {
								initialValues.push_back(static_cast<float>(val));
							}
						}
					} else if(item.value().contains("value")) {
						initialValues = {static_cast<float>(item.value()["value"])};
					}
					
					// Create/update parameter info BEFORE creating GUI parameter
					VSTParameterInfo info;
					info.index = paramIndex;
					info.displayName = paramName;
					info.originalName = originalName;
					info.registeredName = registeredName;
					info.value = initialValues[0];
					info.isConnected = isConnected;
					info.isPersistent = isPersistent;
					parameterInfoMap[paramIndex] = info;
					cacheParameterInfoSlot(paramIndex);
					
					// Store the saved name for later restoration if needed
					savedParameterNames[paramIndex] = paramName;
					cacheSavedParameterNameSlot(paramIndex, paramName);
					
					// Create GUI parameter with the loaded values
					createGUIParameterWithValues(paramIndex, paramName, initialValues);
					
					// Verify it was created
					if(dynamicVectorParameters.count(paramIndex) > 0) {
						createdCount++;
						//ofLogNotice("scVST") << "✅ Successfully created parameter " << paramIndex << " for '" << nodeKey << "'";
					} else {
						ofLogError("scVST") << "❌ Failed to create parameter " << paramIndex << " for '" << nodeKey << "'";
					}
				}
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error creating GUI parameter " << item.key() << " for '" << nodeKey << "': " << e.what();
			}
		}
		
		//ofLogNotice("scVST") << "✅ Created " << createdCount << " GUI parameters (" << skippedCount << " skipped) for '" << nodeKey << "'";
	} else {
		ofLogWarning("scVST") << "❌ No vstParameters found in JSON for node '" << nodeKey << "'!";
	}
	
	// Add to loadBeforeConnections() method after creating VST parameters:
	
	// Load MIDI CC parameters if available
	if(nodeJson.contains("midiCCParameters") && !nodeJson["midiCCParameters"].is_null()) {
		ofLogNotice("scVST") << "📄 JSON contains " << nodeJson["midiCCParameters"].size()
		<< " MIDI CC parameters to restore for '" << nodeKey << "'";
		
		int createdCCCount = 0;
		
		for(auto& item : nodeJson["midiCCParameters"].items()) {
			try {
				int ccNumber = ofToInt(item.key());
				if(item.value().is_object() && ccNumber >= 1 && ccNumber <= 127) {
					
					// Skip if CC parameter already exists
					if(midiCCParameters.count(ccNumber) > 0) {
						ofLogVerbose("scVST") << "⏭️ Skipping existing MIDI CC " << ccNumber;
						continue;
					}
					
					// Extract CC parameter info
					string displayName = "CC" + ofToString(ccNumber);
					if(item.value().contains("displayName") && !item.value()["displayName"].is_null()) {
						displayName = item.value()["displayName"];
					}
					
					float value = 0.0f;
					if(item.value().contains("value")) {
						value = static_cast<float>(item.value()["value"]);
					}
					
					// Create MIDI CC parameter
					addMidiCCParameter(ccNumber);
					
					// Set the loaded value
					if(dynamicMidiCCParameters.count(ccNumber) > 0) {
						dynamicMidiCCParameters[ccNumber]->getParameter().setWithoutEventNotifications(value);
					}
					
					// Update display name
					if(midiCCParameters.count(ccNumber) > 0) {
						midiCCParameters[ccNumber].displayName = displayName;
						midiCCParameters[ccNumber].value = value;
					}
					
					createdCCCount++;
					ofLogNotice("scVST") << "✅ Successfully restored MIDI CC " << ccNumber
					<< " (" << displayName << ") = " << value;
				}
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error restoring MIDI CC parameter " << item.key() << ": " << e.what();
			}
		}
		
		ofLogNotice("scVST") << "✅ Restored " << createdCCCount << " MIDI CC parameters for '" << nodeKey << "'";
	}
	
	// Store the full preset data for later VST synchronization
	pendingPresetData = nodeJson; // Store only this node's data
	hasPendingPresetData = true;
	fxpAppliedInstances.clear();
	
	//ofLogNotice("scVST") << "Finished load before connections for node '" << nodeKey << "'";
}

void scVST::presetRecallAfterSettingParameters(ofJson &json) {
	string nodeKey = getParameterGroup().getName();
	ofLogNotice("scVST") << "=== PRESET RECALL AFTER SETTING PARAMETERS for node '" << nodeKey << "' ===";
	ofLogNotice("scVST") << "currentPluginPath = " << currentPluginPath;
	
	// Verify currentPluginPath is valid before loading
	if(currentPluginPath.empty()) {
		ofLogError("scVST") << "❌ No plugin path set - cannot load plugin!";
		isPresetLoading = false;
		return;
	}
	
	// Check if the plugin file actually exists
	ofFile pluginFile(currentPluginPath);
	if(!pluginFile.exists()) {
		ofLogError("scVST") << "❌ Plugin file does not exist: " << currentPluginPath;
		ofLogError("scVST") << "   The plugin may have been moved or uninstalled.";
		// Still try to proceed - maybe it's a bundle that exists as a directory
	}
	
	// Load the plugin now (isPresetLoading is still true, so it will preserve parameters)
	ofLogNotice("scVST") << "🔄 Loading plugin: " << currentPluginPath;
	loadSelectedPlugin();
	setupParameterTimer(5000);
}

std::string scVST::base64Encode(const std::vector<uint8_t>& data) {
	const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string result;
	int val = 0, valb = -6;
	
	for (uint8_t c : data) {
		val = (val << 8) + c;
		valb += 8;
		while (valb >= 0) {
			result.push_back(chars[(val >> valb) & 0x3F]);
			valb -= 6;
		}
	}
	
	if (valb > -6) {
		result.push_back(chars[((val << 8) >> (valb + 8)) & 0x3F]);
	}
	
	while (result.size() % 4) {
		result.push_back('=');
	}
	
	return result;
}

std::vector<uint8_t> scVST::base64Decode(const std::string& encoded) {
	const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::vector<uint8_t> result;
	int val = 0, valb = -8;
	
	for (char c : encoded) {
		if (c == '=') break;
		auto pos = chars.find(c);
		if (pos == std::string::npos) continue;
		
		val = (val << 6) + pos;
		valb += 6;
		if (valb >= 0) {
			result.push_back(char((val >> valb) & 0xFF));
			valb -= 8;
		}
	}
	
	return result;
}

void scVST::presetWillBeLoaded(){
	invalidateSentValues();
	isPresetLoading = true;
	oceanodePresetLoading = true;  // NEW: Track Oceanode preset loading specifically
	
	// CRITICAL FIX: Clear all dynamic parameters before loading preset
	// This prevents parameter duplication and ensures clean state
	ofLogNotice("scVST::presetWillBeLoaded") << "🧹 Clearing all dynamic parameters before preset load";
	
	// Clear saved parameter names from previous preset
	savedParameterNames.clear();
	for(int i = 0; i < 1024; ++i) {
		clearSavedParameterNameSlot(i);
	}
	
	// Use the force removal to ensure parameters are cleared even during preset loading
	removeAllDynamicParametersForce();
	
	//ofLogNotice("scVST") << "🔒 Oceanode preset loading started - both flags = TRUE";
}

void scVST::activateConnections(){
	// CRITICAL: Keep preset loading active - don't change the flag here!
	// The base class might be expecting us to change it, but we need it to stay true
	// until VST synchronization is complete
	//ofLogNotice("scVST") << "🔗 Connections activated - keeping isPresetLoading = TRUE until VST sync";
	// DO NOT SET isPresetLoading = false here!
}

void scVST::presetHasLoaded(){
	invalidateSentValues();
	// Still keep preset loading active if we have pending VST data
	if(!hasPendingPresetData) {
		isPresetLoading = false;
		oceanodePresetLoading = false;
		resetVSTModificationTracking();
	}
}
