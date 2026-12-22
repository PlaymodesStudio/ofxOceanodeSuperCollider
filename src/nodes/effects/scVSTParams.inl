//
//  scVSTParams.inl
//  ofxOceanodeSuperCollider
//
//  scVST: the plugin's parameters on the node (add, remove, rename, sync with the plugin).
//  Part of scVST.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scVST::addParameterToGUI(int paramIndex) {
	// Safety check
	if(paramIndex < 0) {
		ofLogError("scVST") << "Invalid parameter index: " << paramIndex;
		return;
	}
	
	// CRITICAL FIX: First check if parameter already exists in ANY form
	// This prevents duplication when loading presets
	if((paramIndex >= 0 && paramIndex < 1024 &&
		(dynamicScalarParameterSlots[paramIndex] || dynamicVectorParameterSlots[paramIndex])) ||
	   dynamicParameters.count(paramIndex) > 0 || dynamicVectorParameters.count(paramIndex) > 0) {
		// Parameter already exists, just update its value AND send to VST
		auto infoSlot = (paramIndex >= 0 && paramIndex < 1024) ? parameterInfoSlots[paramIndex] : nullptr;
		if(infoSlot != nullptr) {
			if(paramIndex >= 0 && paramIndex < 1024 && dynamicScalarParameterSlots[paramIndex]) {
				float value = infoSlot->value;
				dynamicScalarParameterSlots[paramIndex]->getParameter().setWithoutEventNotifications(value);
				// Send to VST
				setVSTParameter(paramIndex, value);
			}
			if(paramIndex >= 0 && paramIndex < 1024 && dynamicVectorParameterSlots[paramIndex]) {
				float value = infoSlot->value;
				dynamicVectorParameterSlots[paramIndex]->getParameter().setWithoutEventNotifications({value});
				// Send to VST
				setVSTParameter(paramIndex, value);
			}
		}
		ofLogVerbose("scVST::addParameterToGUI") << "Parameter " << paramIndex << " already exists, updated value only";
		return;
	}
	
	// CRITICAL FIX: Also check if a parameter with this name already exists in the parameter group
	// This catches cases where the parameter exists but isn't in our tracking maps
	auto infoSlot = (paramIndex >= 0 && paramIndex < 1024) ? parameterInfoSlots[paramIndex] : nullptr;
	if(infoSlot != nullptr) {
		string paramName = infoSlot->displayName;
		
		// Check for any variant of this parameter name in the group
		for(int i = 0; i < getParameterGroup().size(); i++) {
			string existingName = getParameterGroup().get(i).getName();
			// Check if this is the same parameter (with or without suffix)
			if(existingName == paramName || existingName.find(paramName + "_") == 0) {
				ofLogWarning("scVST::addParameterToGUI") << "Parameter '" << paramName
				<< "' (index " << paramIndex << ") already exists in group as '"
				<< existingName << "' - skipping creation";
				
				// Try to update the value if we can find it
				try {
					float value = infoSlot->value;
					// Try to find and update the existing parameter
					for(auto& param : dynamicVectorFloatParameters) {
						if(param.second && param.second->getName() == existingName) {
							param.second->setWithoutEventNotifications({value});
							setVSTParameter(paramIndex, value);
							break;
						}
					}
					for(auto& param : dynamicFloatParameters) {
						if(param.second && param.second->getName() == existingName) {
							param.second->setWithoutEventNotifications(value);
							setVSTParameter(paramIndex, value);
							break;
						}
					}
				} catch(...) {}
				
				return;
			}
		}
	}
	
	// Create parameter info if it doesn't exist
	if(infoSlot == nullptr) {
		VSTParameterInfo info;
		info.index = paramIndex;
		info.displayName = "Param" + ofToString(paramIndex);
		info.value = 0.0f;
		parameterInfoMap[paramIndex] = info;
		cacheParameterInfoSlot(paramIndex);
		//ofLogNotice("scVST") << "Created parameter info for index " << paramIndex;
	}
	
	// Create new parameter - now as VECTOR parameter to support both scalar and vector values
	infoSlot = (paramIndex >= 0 && paramIndex < 1024) ? parameterInfoSlots[paramIndex] : nullptr;
	string paramName = infoSlot != nullptr ? infoSlot->displayName : "Param" + ofToString(paramIndex);
	
	// Ensure parameter name is unique
	string uniqueParamName = paramName;
	int nameCounter = 1;
	while(getParameterGroup().contains(uniqueParamName)) {
		uniqueParamName = paramName + "_" + ofToString(nameCounter);
		nameCounter++;
	}
	
	// Create VECTOR parameter instead of scalar
	auto newParam = std::make_shared<ofParameter<vector<float>>>();
	newParam->set(uniqueParamName, {infoSlot != nullptr ? infoSlot->value : 0.0f}, {0.0f}, {1.0f});
	
	// Store the parameter to keep it alive BEFORE adding to GUI
	dynamicVectorFloatParameters[paramIndex] = newParam;
	
	// CRITICAL: Store the actual registered name
	parameterInfoMap[paramIndex].registeredName = uniqueParamName;
	ofLogVerbose("scVST") << "Registered parameter " << paramIndex
	<< " with name '" << uniqueParamName
	<< "' (display: " << parameterInfoMap[paramIndex].displayName << ")";
	cacheParameterInfoSlot(paramIndex);
	
	try {
		auto oceanodeParam = addParameter(*newParam);
		dynamicVectorParameters[paramIndex] = oceanodeParam;
		cacheDynamicVectorParameterSlot(paramIndex, oceanodeParam);
		
		//ofLogNotice("scVST") << "Successfully added vector parameter " << uniqueParamName << " to GUI";
		
		// Listen on the registered Oceanode parameter so restored connections
		// keep driving the VST after preset reload.
		listeners.push(oceanodeParam->getParameter().newListener([this, paramIndex](vector<float> &values) -> void {
			try {
				if(this == nullptr) return;
				
				// Always update parameter info regardless of state
				if(parameterInfoMap.count(paramIndex) > 0 && !values.empty()) {
					parameterInfoMap[paramIndex].value = values[0];
				}
				
				// Check if this parameter should be converted from vector to scalar
				checkAndConvertVectorToScalar(paramIndex);
				
				// Only send to VST if conditions are met
				if(!isPresetLoading &&
				   !synthInstances.empty() &&
				   (areAllInstancesReady() || isCapturingNRT()) &&
				   parameterInfoMap.count(paramIndex) > 0) {
					
					/*
					 ofLogNotice("scVST") << "🎛️ GUI parameter " << paramIndex
					 << " changed by user - sending to VST ("
					 << values.size() << " values)";
					 */
					handleDynamicParameterChange(paramIndex, values);
					
				} else {
					/*
					 if(isPresetLoading) {
					 ofLogVerbose("scVST") << "⏳ GUI parameter " << paramIndex
					 << " changed during preset loading - not sending to VST yet";
					 } else if(synthInstances.empty()) {
					 ofLogVerbose("scVST") << "❌ GUI parameter " << paramIndex
					 << " changed but no VST instances available";
					 } else if(!areAllInstancesReady()) {
					 ofLogVerbose("scVST") << "⏳ GUI parameter " << paramIndex
					 << " changed but VST instances not ready yet";
					 }
					 */
				}
				
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error in parameter listener for index " << paramIndex << ": " << e.what();
			} catch(...) {
				ofLogError("scVST") << "Unknown error in parameter listener for index " << paramIndex;
			}
		}));
		
		// IMPORTANT: Send the initial value to the VST after creating the GUI parameter
		float initialValue = parameterInfoSlots[paramIndex] != nullptr ? parameterInfoSlots[paramIndex]->value : 0.0f;
		if(initialValue != 0.0f || !isPresetLoading) { // Always send during preset loading
			/*
			 ofLogNotice("scVST") << "Sending initial value " << initialValue
			 << " for parameter " << paramIndex << " to VST";
			 */
			setVSTParameter(paramIndex, initialValue);
		}
		
		// ADD NAME EDITOR TO INSPECTOR
		string nameEditorName = uniqueParamName + "_Name";
		string uniqueNameEditorName = nameEditorName;
		int nameEditorCounter = 1;
		while(getInspectorParameterGroup().contains(uniqueNameEditorName)) {
			uniqueNameEditorName = nameEditorName + "_" + ofToString(nameEditorCounter);
			nameEditorCounter++;
		}
		
		auto nameEditor = std::make_shared<ofParameter<string>>();
		nameEditor->set(uniqueNameEditorName, parameterInfoMap[paramIndex].displayName);
		
		// Store the name editor to keep it alive
		dynamicStringParameters[paramIndex] = nameEditor;
		
		// Add to inspector
		addInspectorParameter(*nameEditor);
		
		// Set up name change listener
		listeners.push(nameEditor->newListener([this, paramIndex](string &newName) -> void {
			if(this == nullptr) return; // Safety check
			
			if(!newName.empty() && parameterInfoMap.count(paramIndex) > 0) {
				string oldName = parameterInfoMap[paramIndex].displayName;
				parameterInfoMap[paramIndex].displayName = newName;
				cacheParameterInfoSlot(paramIndex);
				
				//ofLogNotice("scVST") << "Renamed parameter " << paramIndex << " from '" << oldName << "' to '" << newName << "'";
				
				// Update the actual parameter name in the GUI
				if(dynamicVectorParameters.count(paramIndex) > 0) {
					// We need to remove and re-add the parameter with the new name
					// This is tricky because we need to preserve the value and connections
					
					// Get current value
					vector<float> currentValue = dynamicVectorParameters[paramIndex]->getParameter().get();
					
					// Remove the old parameter
					try {
						removeParameter(oldName);
					} catch(...) {
						// If removal fails, try with various suffixes that might have been added
						for(int suffix = 1; suffix <= 10; suffix++) {
							try {
								removeParameter(oldName + "_" + ofToString(suffix));
								break;
							} catch(...) {
								continue;
							}
						}
					}
					
					// Create new parameter with the new name
					string newUniqueName = newName;
					int counter = 1;
					while(getParameterGroup().contains(newUniqueName)) {
						newUniqueName = newName + "_" + ofToString(counter);
						counter++;
					}
					
					auto newParam = std::make_shared<ofParameter<vector<float>>>();
					newParam->set(newUniqueName, currentValue, {0.0f}, {1.0f});
					
					// Store the new parameter
					dynamicVectorFloatParameters[paramIndex] = newParam;
					
					try {
						auto oceanodeParam = addParameter(*newParam);
						dynamicVectorParameters[paramIndex] = oceanodeParam;
						cacheDynamicVectorParameterSlot(paramIndex, oceanodeParam);
						
						// Re-setup the parameter listener on the registered parameter.
						listeners.push(oceanodeParam->getParameter().newListener([this, paramIndex](vector<float> &values) -> void {
							if(this == nullptr) return;
							if(!isPresetLoading && parameterInfoMap.count(paramIndex) > 0) {
								handleDynamicParameterChange(paramIndex, values);
								if(!values.empty()) {
									parameterInfoMap[paramIndex].value = values[0];
								}
							}
						}));
						
						//ofLogNotice("scVST") << "Successfully renamed parameter to " << newUniqueName;
						
					} catch(const std::exception& e) {
						ofLogError("scVST") << "Error re-adding parameter with new name: " << e.what();
					}
				}
			}
		}));
		
		// ADD INDIVIDUAL REMOVAL BUTTON TO INSPECTOR
		string removeButtonName = "Remove " + uniqueParamName;
		string uniqueRemoveButtonName = removeButtonName;
		int removeNameCounter = 1;
		while(getInspectorParameterGroup().contains(uniqueRemoveButtonName)) {
			uniqueRemoveButtonName = removeButtonName + "_" + ofToString(removeNameCounter);
			removeNameCounter++;
		}
		
		auto removeButton = std::make_shared<ofParameter<void>>();
		removeButton->set(uniqueRemoveButtonName);
		
		// Store the button to keep it alive
		dynamicRemovalButtons[paramIndex] = removeButton;
		
		// Add to inspector
		addInspectorParameter(*removeButton);
		
		// Set up removal listener
		listeners.push(removeButton->newListener([this, paramIndex](){
			//ofLogNotice("scVST") << "Removing parameter " << paramIndex << " via individual button";
			removeParameterFromGUI(paramIndex);
		}));
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error adding parameter to GUI: " << e.what();
		// Clean up on error
		dynamicVectorFloatParameters.erase(paramIndex);
		dynamicVectorParameters.erase(paramIndex);
	}
}

void scVST::removeParameterFromGUI(int paramIndex) {
	ofLogNotice("scVST::removeParameterFromGUI") << "Removing parameter " << paramIndex << " from GUI";
	
	// CRITICAL FIX: Force removal even during preset loading
	// Store the current preset loading state and temporarily disable it
	bool wasPresetLoading = isPresetLoading;
	bool wasOceanodePresetLoading = oceanodePresetLoading;
	isPresetLoading = false;
	oceanodePresetLoading = false;
	
	// Get parameter info if available
	string paramName = "Param" + ofToString(paramIndex);
	string registeredName = "";
	string originalName = "";
	string actualParameterNameInGroup = "";  // The actual name found in the parameter group
	
	if(parameterInfoMap.count(paramIndex) > 0) {
		// Use the actual registered name if available
		if(!parameterInfoMap[paramIndex].registeredName.empty()) {
			registeredName = parameterInfoMap[paramIndex].registeredName;
			ofLogNotice("scVST") << "Using registered name '" << registeredName
			<< "' for removing parameter " << paramIndex;
		}
		paramName = parameterInfoMap[paramIndex].displayName;
		originalName = parameterInfoMap[paramIndex].originalName;
		ofLogNotice("scVST") << "Parameter " << paramIndex << " info: displayName='" << paramName
		<< "', originalName='" << originalName
		<< "', registeredName='" << registeredName << "'";
	}
	
	// DEBUG: List all parameters in the group to see what's actually there
	ofLogNotice("scVST") << "Current parameters in group:";
	for(int i = 0; i < getParameterGroup().size(); i++) {
		ofLogNotice("scVST") << "  [" << i << "] " << getParameterGroup().get(i).getName();
	}
	
	// FIX: Check if parameter exists in our tracking maps
	bool parameterTracked = (dynamicParameters.count(paramIndex) > 0 ||
							 dynamicVectorParameters.count(paramIndex) > 0);
	
	// CRITICAL FIX: Search for VST parameters by their index pattern
	// VST parameters are typically at the end of the parameter group after the fixed parameters
	// We need to find parameters that could be VST parameter 861
	bool parameterFoundInGroup = false;
	
	// First, try to find by VST parameter index pattern
	// VST parameters typically start after the fixed parameters
	// Look for any parameter that could be index 861
	for(int i = 0; i < getParameterGroup().size(); i++) {
		string currentName = getParameterGroup().get(i).getName();
		
		// Skip empty names and fixed parameters
		if(currentName.empty()) continue;
		
		// Check if this could be a VST parameter
		// VST parameters are typically after the fixed ones (after index ~28)
		if(i >= 28) {  // Approximate start of VST parameters
			// This could be our parameter if:
			// 1. It matches any of our known names
			// 2. It's at a position that could correspond to parameter 861
			// 3. It's not one of the fixed parameter names
			
			// List of fixed parameter names to exclude
			vector<string> fixedParams = {
				"In", "Out", "N Chan", "Mix", "Plugin", "Editor", "Add Last", "Propagate",
				"Program", "Instance", "MIDI Chan", "Pitch", "Velocity", "Gate", "Use Gate", "PitchBend",
				"ModWheel", "Play", "Position", "Reset", "BPM", "Note Out", "CC Out"
			};
			
			bool isFixedParam = false;
			for(const string& fixed : fixedParams) {
				if(currentName == fixed) {
					isFixedParam = true;
					break;
				}
			}
			
			if(!isFixedParam) {
				// This is likely a VST parameter
				// For parameter 861, it's likely one of the first VST parameters added
				ofLogNotice("scVST") << "Found potential VST parameter at index " << i << ": " << currentName;
				
				// Check if this matches our parameter by various criteria
				bool matches = false;
				
				// Check if it matches the original VST name
				if(!originalName.empty()) {
					string lowerCurrent = currentName;
					string lowerOriginal = originalName;
					std::transform(lowerCurrent.begin(), lowerCurrent.end(), lowerCurrent.begin(), ::tolower);
					std::transform(lowerOriginal.begin(), lowerOriginal.end(), lowerOriginal.begin(), ::tolower);
					if(lowerCurrent == lowerOriginal || lowerCurrent.find(lowerOriginal) != string::npos) {
						matches = true;
						ofLogNotice("scVST") << "Matched by original name: " << originalName;
					}
				}
				
				// Check common VST parameter names for index 861
				// Index 861 often corresponds to filter cutoff in many VSTs
				vector<string> commonNames = {"CutOff", "cutoff", "Cutoff", "Filter", "filter", "Freq", "freq"};
				if(!matches) {
					for(const string& common : commonNames) {
						if(currentName == common || currentName.find(common) != string::npos) {
							matches = true;
							ofLogNotice("scVST") << "Matched by common name: " << common;
							break;
						}
					}
				}
				
				// If we found a match, use this parameter
				if(matches) {
					actualParameterNameInGroup = currentName;
					parameterFoundInGroup = true;
					ofLogNotice("scVST") << "✓ Identified parameter to remove: " << actualParameterNameInGroup;
					break;
				}
			}
		}
	}
	
	// If not found by VST index pattern, try other methods
	if(!parameterFoundInGroup) {
		// Build list of names to try
		vector<string> namesToTry;
		
		// Priority 1: Registered name
		if(!registeredName.empty()) {
			namesToTry.push_back(registeredName);
		}
		
		// Priority 2: Original VST name
		if(!originalName.empty()) {
			namesToTry.push_back(originalName);
		}
		
		// Priority 3: Display name (if it's not the generic Param name)
		if(!paramName.empty() && paramName != "Param" + ofToString(paramIndex)) {
			namesToTry.push_back(paramName);
		}
		
		// Priority 4: Generic name
		namesToTry.push_back("Param" + ofToString(paramIndex));
		
		// Search through all parameters
		for(int i = 0; i < getParameterGroup().size(); i++) {
			string currentName = getParameterGroup().get(i).getName();
			
			// Check against known names
			for(const string& tryName : namesToTry) {
				if(currentName == tryName ||
				   currentName.find(tryName + "_") == 0) {
					actualParameterNameInGroup = currentName;
					parameterFoundInGroup = true;
					ofLogNotice("scVST") << "Found parameter by name search: " << actualParameterNameInGroup;
					break;
				}
			}
			
			if(parameterFoundInGroup) break;
		}
	}
	
	// Remove the parameter from the group if found
	if(parameterFoundInGroup && !actualParameterNameInGroup.empty()) {
		try {
			ofLogNotice("scVST") << "Removing parameter from group: " << actualParameterNameInGroup;
			removeParameter(actualParameterNameInGroup);
			
			// Verify removal
			if(!getParameterGroup().contains(actualParameterNameInGroup)) {
				ofLogNotice("scVST") << "✅ Successfully removed parameter from group: " << actualParameterNameInGroup;
			} else {
				ofLogError("scVST") << "❌ Failed to remove parameter from group: " << actualParameterNameInGroup;
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Exception removing parameter: " << e.what();
		}
	} else if(!parameterTracked) {
		ofLogWarning("scVST") << "Parameter " << paramIndex << " not found in group or tracking maps";
	}
	
	// Clean up tracking maps (always do this, even if parameter wasn't in group)
	if(dynamicParameters.count(paramIndex) > 0) {
		dynamicParameters.erase(paramIndex);
		clearDynamicParameterSlots(paramIndex);
		ofLogNotice("scVST") << "Removed from dynamicParameters";
	}
	
	if(dynamicVectorParameters.count(paramIndex) > 0) {
		dynamicVectorParameters.erase(paramIndex);
		clearDynamicParameterSlots(paramIndex);
		ofLogNotice("scVST") << "Removed from dynamicVectorParameters";
	}
	
	// Remove stored float parameters
	dynamicFloatParameters.erase(paramIndex);
	dynamicVectorFloatParameters.erase(paramIndex);
	
	// Remove inspector parameters using the actual parameter name found
	string nameForInspector = !actualParameterNameInGroup.empty() ? actualParameterNameInGroup : paramName;
	
	// Remove name editor from inspector
	if(dynamicStringParameters.count(paramIndex) > 0) {
		vector<string> nameEditorVariations = {
			nameForInspector + "_Name",
			paramName + "_Name",
			"Param" + ofToString(paramIndex) + "_Name"
		};
		
		bool removedNameEditor = false;
		for(const string& editorName : nameEditorVariations) {
			if(getInspectorParameterGroup().contains(editorName)) {
				try {
					removeInspectorParameter(editorName);
					ofLogNotice("scVST") << "Removed name editor: " << editorName;
					removedNameEditor = true;
					break;
				} catch(...) {}
			}
		}
		
		// If not found with exact names, search for it
		if(!removedNameEditor) {
			for(int i = getInspectorParameterGroup().size() - 1; i >= 0; i--) {
				string currentName = getInspectorParameterGroup().get(i).getName();
				if(currentName.find("_Name") != string::npos &&
				   (currentName.find(nameForInspector) == 0 ||
					currentName.find(paramName) == 0 ||
					currentName.find("Param" + ofToString(paramIndex)) == 0)) {
					try {
						removeInspectorParameter(currentName);
						ofLogNotice("scVST") << "Removed name editor by search: " << currentName;
						break;
					} catch(...) {}
				}
			}
		}
		
		dynamicStringParameters.erase(paramIndex);
	}
	
	// Remove removal button from inspector
	if(dynamicRemovalButtons.count(paramIndex) > 0) {
		vector<string> removalButtonVariations = {
			"Remove " + nameForInspector,
			"Remove " + paramName,
			"Remove Param" + ofToString(paramIndex)
		};
		
		bool removedButton = false;
		for(const string& buttonName : removalButtonVariations) {
			if(getInspectorParameterGroup().contains(buttonName)) {
				try {
					removeInspectorParameter(buttonName);
					ofLogNotice("scVST") << "Removed removal button: " << buttonName;
					removedButton = true;
					break;
				} catch(...) {}
			}
		}
		
		// If not found with exact names, search for it
		if(!removedButton) {
			for(int i = getInspectorParameterGroup().size() - 1; i >= 0; i--) {
				string currentName = getInspectorParameterGroup().get(i).getName();
				if(currentName.find("Remove ") == 0 &&
				   (currentName.find(nameForInspector) != string::npos ||
					currentName.find(paramName) != string::npos ||
					currentName.find("Param" + ofToString(paramIndex)) != string::npos)) {
					try {
						removeInspectorParameter(currentName);
						ofLogNotice("scVST") << "Removed removal button by search: " << currentName;
						break;
					} catch(...) {}
				}
			}
		}
		
		dynamicRemovalButtons.erase(paramIndex);
	}
	
	// Remove from parameter info map
	parameterInfoMap.erase(paramIndex);
	clearParameterInfoSlot(paramIndex);
	
	// CRITICAL FIX: Restore the preset loading flags
	isPresetLoading = wasPresetLoading;
	oceanodePresetLoading = wasOceanodePresetLoading;
	
	// FINAL VERIFICATION: Check if the parameter was actually removed
	if(parameterFoundInGroup && !actualParameterNameInGroup.empty()) {
		if(getParameterGroup().contains(actualParameterNameInGroup)) {
			ofLogError("scVST") << "❌ FAILED to remove parameter " << paramIndex
			<< " - still exists as '" << actualParameterNameInGroup << "' in parameter group!";
		} else {
			ofLogNotice("scVST") << "✅ Successfully removed parameter " << paramIndex << " from GUI";
		}
	} else {
		ofLogNotice("scVST") << "Parameter " << paramIndex << " removal completed (was not in group)";
	}
	
	// CRITICAL FIX: Search for all possible parameter names in the GUI
	vector<string> possibleParamNames;
	// Priority 1: Use the registered name if we have it
	if(!registeredName.empty()) {
		possibleParamNames.push_back(registeredName);
	}
	// Priority 2: Try the display name
	possibleParamNames.push_back(paramName);
	
	// Add numbered suffixes that might have been added
	for(int suffix = 1; suffix <= 20; suffix++) {
		possibleParamNames.push_back(paramName + "_" + ofToString(suffix));
	}
	
	// Also search by the generic "Param" + index name
	string genericName = "Param" + ofToString(paramIndex);
	if(genericName != paramName) {
		possibleParamNames.push_back(genericName);
		for(int suffix = 1; suffix <= 20; suffix++) {
			possibleParamNames.push_back(genericName + "_" + ofToString(suffix));
		}
	}
	
	// Remove main parameter (scalar)
	if(dynamicParameters.count(paramIndex) > 0) {
		bool removed = false;
		for(const string& possibleName : possibleParamNames) {
			try {
				if(getParameterGroup().contains(possibleName)) {
					ofLogNotice("scVST") << "Attempting to remove scalar parameter: " << possibleName;
					removeParameter(possibleName);
					// Verify it was actually removed
					if(!getParameterGroup().contains(possibleName)) {
						ofLogNotice("scVST") << "✅ Successfully removed scalar parameter: " << possibleName;
						removed = true;
						break;
					} else {
						ofLogError("scVST") << "❌ Failed to remove scalar parameter: " << possibleName << " - still exists!";
					}
				}
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Exception removing parameter " << possibleName << ": " << e.what();
			}
		}
		
		if(!removed) {
			// Last resort: iterate through all parameters to find one that matches
			for(int i = getParameterGroup().size() - 1; i >= 0; i--) {
				string currentName = getParameterGroup().get(i).getName();
				if(currentName.find(paramName) == 0 || currentName.find(genericName) == 0) {
					try {
						removeParameter(currentName);
						ofLogNotice("scVST") << "Removed scalar parameter by search: " << currentName;
						break;
					} catch(...) {}
				}
			}
		}
		dynamicParameters.erase(paramIndex);
		clearDynamicParameterSlots(paramIndex);
	}
	
	// Remove main parameter (vector)
	if(dynamicVectorParameters.count(paramIndex) > 0) {
		bool removed = false;
		for(const string& possibleName : possibleParamNames) {
			try {
				if(getParameterGroup().contains(possibleName)) {
					ofLogNotice("scVST") << "Attempting to remove vector parameter: " << possibleName;
					removeParameter(possibleName);
					// Verify it was actually removed
					if(!getParameterGroup().contains(possibleName)) {
						ofLogNotice("scVST") << "✅ Successfully removed vector parameter: " << possibleName;
						removed = true;
						break;
					} else {
						ofLogError("scVST") << "❌ Failed to remove vector parameter: " << possibleName << " - still exists!";
					}
				}
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Exception removing parameter " << possibleName << ": " << e.what();
			}
		}
		
		if(!removed) {
			// Last resort: iterate through all parameters to find one that matches
			for(int i = getParameterGroup().size() - 1; i >= 0; i--) {
				string currentName = getParameterGroup().get(i).getName();
				if(currentName.find(paramName) == 0 || currentName.find(genericName) == 0) {
					try {
						removeParameter(currentName);
						ofLogNotice("scVST") << "Removed vector parameter by search: " << currentName;
						break;
					} catch(...) {}
				}
			}
		}
		dynamicVectorParameters.erase(paramIndex);
		clearDynamicParameterSlots(paramIndex);
	}
	
	// Remove stored float parameter
	dynamicFloatParameters.erase(paramIndex);
	
	// Remove stored vector float parameter
	dynamicVectorFloatParameters.erase(paramIndex);
	
	// Remove name editor from inspector
	if(dynamicStringParameters.count(paramIndex) > 0) {
		// Build list of possible name editor names
		vector<string> possibleNameEditors;
		for(const string& baseName : possibleParamNames) {
			possibleNameEditors.push_back(baseName + "_Name");
			for(int suffix = 1; suffix <= 10; suffix++) {
				possibleNameEditors.push_back(baseName + "_Name_" + ofToString(suffix));
			}
		}
		
		bool removed = false;
		for(const string& possibleName : possibleNameEditors) {
			try {
				if(getInspectorParameterGroup().contains(possibleName)) {
					removeInspectorParameter(possibleName);
					ofLogNotice("scVST") << "Removed name editor: " << possibleName;
					removed = true;
					break;
				}
			} catch(...) {}
		}
		
		if(!removed) {
			// Search for any name editor that might be related
			for(int i = getInspectorParameterGroup().size() - 1; i >= 0; i--) {
				string currentName = getInspectorParameterGroup().get(i).getName();
				if((currentName.find(paramName + "_Name") == 0) ||
				   (currentName.find(genericName + "_Name") == 0)) {
					try {
						removeInspectorParameter(currentName);
						ofLogNotice("scVST") << "Removed name editor by search: " << currentName;
						break;
					} catch(...) {}
				}
			}
		}
		dynamicStringParameters.erase(paramIndex);
	}
	
	// Remove removal button from inspector
	if(dynamicRemovalButtons.count(paramIndex) > 0) {
		// Build list of possible removal button names
		vector<string> possibleRemovalButtons;
		for(const string& baseName : possibleParamNames) {
			possibleRemovalButtons.push_back("Remove " + baseName);
			for(int suffix = 1; suffix <= 10; suffix++) {
				possibleRemovalButtons.push_back("Remove " + baseName + "_" + ofToString(suffix));
			}
		}
		
		bool removed = false;
		for(const string& possibleName : possibleRemovalButtons) {
			try {
				if(getInspectorParameterGroup().contains(possibleName)) {
					removeInspectorParameter(possibleName);
					ofLogNotice("scVST") << "Removed removal button: " << possibleName;
					removed = true;
					break;
				}
			} catch(...) {}
		}
		
		if(!removed) {
			// Search for any removal button that might be related
			for(int i = getInspectorParameterGroup().size() - 1; i >= 0; i--) {
				string currentName = getInspectorParameterGroup().get(i).getName();
				if((currentName.find("Remove " + paramName) == 0) ||
				   (currentName.find("Remove " + genericName) == 0)) {
					try {
						removeInspectorParameter(currentName);
						ofLogNotice("scVST") << "Removed removal button by search: " << currentName;
						break;
					} catch(...) {}
				}
			}
		}
		dynamicRemovalButtons.erase(paramIndex);
	}
	
	// Remove from parameter info map
	parameterInfoMap.erase(paramIndex);
	clearParameterInfoSlot(paramIndex);
	
	// CRITICAL FIX: Restore the preset loading flags
	isPresetLoading = wasPresetLoading;
	oceanodePresetLoading = wasOceanodePresetLoading;
	
	// FINAL VERIFICATION: Check if the parameter was actually removed
	bool stillExists = false;
	string foundName = "";
	
	// Check if any variant of the parameter still exists in the group
	for(int i = 0; i < getParameterGroup().size(); i++) {
		string currentName = getParameterGroup().get(i).getName();
		// Check against all possible names
		if(!registeredName.empty() && currentName == registeredName) {
			stillExists = true;
			foundName = currentName;
			break;
		}
		if(currentName == paramName ||
		   currentName.find(paramName + "_") == 0 ||
		   currentName == "Param" + ofToString(paramIndex) ||
		   currentName.find("Param" + ofToString(paramIndex) + "_") == 0) {
			stillExists = true;
			foundName = currentName;
			break;
		}
	}
	
	if(stillExists) {
		ofLogError("scVST") << "❌ FAILED to remove parameter " << paramIndex
		<< " - still exists as '" << foundName << "' in parameter group!";
		ofLogError("scVST") << "   Tried to remove: registeredName='" << registeredName
		<< "', displayName='" << paramName << "'";
	} else {
		ofLogNotice("scVST") << "✅ Successfully removed parameter " << paramIndex << " from GUI";
	}
}

void scVST::removeAllDynamicParameters() {
	ofLogNotice("scVST::removeAllDynamicParameters") << "Starting removal of all dynamic parameters";
	ofLogNotice("scVST::removeAllDynamicParameters") << "Current counts - scalar: " << dynamicParameters.size()
	<< ", vector: " << dynamicVectorParameters.size()
	<< ", paramInfo: " << parameterInfoMap.size();
	
	removeAllMidiCCParameters();
	
	try {
		// Create a copy of the keys to avoid iterator invalidation
		vector<int> paramIndices;
		
		// Collect scalar parameter indices
		for(auto& param : dynamicParameters) {
			paramIndices.push_back(param.first);
		}
		
		// Collect vector parameter indices
		for(auto& param : dynamicVectorParameters) {
			if(std::find(paramIndices.begin(), paramIndices.end(), param.first) == paramIndices.end()) {
				paramIndices.push_back(param.first);
			}
		}
		
		// Remove each parameter individually using the safe removal function
		for(int paramIndex : paramIndices) {
			try {
				removeParameterFromGUI(paramIndex);
			} catch(const std::exception& e) {
				ofLogWarning("scVST") << "Error removing parameter " << paramIndex << ": " << e.what();
				// Continue with other parameters
			} catch(...) {
				ofLogWarning("scVST") << "Unknown error removing parameter " << paramIndex;
				// Continue with other parameters
			}
		}
		
		// Force clear all maps as a safety measure
		try {
			dynamicParameters.clear();
			dynamicVectorParameters.clear();
			dynamicFloatParameters.clear();
			dynamicVectorFloatParameters.clear();
			dynamicStringParameters.clear();
			dynamicRemovalButtons.clear();
			for(int i = 0; i < 1024; ++i) {
				clearDynamicParameterSlots(i);
			}
		} catch(...) {
			ofLogError("scVST::removeAllDynamicParameters") << "Error clearing parameter maps";
		}
		
		ofLogNotice("scVST::removeAllDynamicParameters") << "Finished removing all dynamic parameters";
		ofLogNotice("scVST::removeAllDynamicParameters") << "Final counts - scalar: " << dynamicParameters.size()
		<< ", vector: " << dynamicVectorParameters.size()
		<< ", paramInfo: " << parameterInfoMap.size();
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error in removeAllDynamicParameters: " << e.what();
	} catch(...) {
		ofLogError("scVST") << "Unknown error in removeAllDynamicParameters";
	}
}

void scVST::removeAllDynamicParametersForce() {
	ofLogNotice("scVST::removeAllDynamicParametersForce") << "Force removing all dynamic parameters (ignoring preset loading state)";
	ofLogNotice("scVST::removeAllDynamicParametersForce") << "Initial counts - scalar: " << dynamicParameters.size()
	<< ", vector: " << dynamicVectorParameters.size()
	<< ", paramInfo: " << parameterInfoMap.size();
	
	// Temporarily disable preset loading flag to allow removal
	bool wasPresetLoading = isPresetLoading;
	bool wasOceanodePresetLoading = oceanodePresetLoading;
	isPresetLoading = false;
	oceanodePresetLoading = false;
	
	removeAllMidiCCParameters();
	
	try {
		// Create a copy of all parameter indices
		vector<int> allParamIndices;
		
		// Collect ALL parameter indices from all maps
		for(auto& param : dynamicParameters) {
			allParamIndices.push_back(param.first);
		}
		for(auto& param : dynamicVectorParameters) {
			if(std::find(allParamIndices.begin(), allParamIndices.end(), param.first) == allParamIndices.end()) {
				allParamIndices.push_back(param.first);
			}
		}
		for(auto& param : parameterInfoMap) {
			if(std::find(allParamIndices.begin(), allParamIndices.end(), param.first) == allParamIndices.end()) {
				allParamIndices.push_back(param.first);
			}
		}
		
		// Remove each parameter forcefully
		for(int paramIndex : allParamIndices) {
			try {
				removeParameterFromGUI(paramIndex);
			} catch(...) {
				// Continue even if individual removal fails
			}
		}
		
		// Force clear all maps
		clearParameterMaps();
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error in removeAllDynamicParametersForce: " << e.what();
	}
	
	// Restore preset loading flags
	isPresetLoading = wasPresetLoading;
	oceanodePresetLoading = wasOceanodePresetLoading;
	
	ofLogNotice("scVST::removeAllDynamicParametersForce") << "Force removal complete";
	ofLogNotice("scVST::removeAllDynamicParametersForce") << "Final counts - scalar: " << dynamicParameters.size()
	<< ", vector: " << dynamicVectorParameters.size()
	<< ", paramInfo: " << parameterInfoMap.size();
}

void scVST::clearParameterMaps() {
	ofLogNotice("scVST") << "Clearing all parameter tracking maps";
	
	try {
		// Clear all parameter-related maps
		parameterInfoMap.clear();
		dynamicParameters.clear();
		dynamicVectorParameters.clear();
		dynamicFloatParameters.clear();
		dynamicVectorFloatParameters.clear();
		dynamicStringParameters.clear();
		dynamicRemovalButtons.clear();
		savedParameterNames.clear();
		clearAllParameterSlotCaches();
		
		// Clear feedback tracking
		clearAllFeedbackSuppression();
		
		// Clear parameter throttling
		// Old throttle map cleanup no longer needed with atomic approach
		
		ofLogNotice("scVST") << "All parameter maps cleared";
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error clearing parameter maps: " << e.what();
	}
}

void scVST::updateParameterValue(int paramIndex, float value) {
	// Update scalar parameter if it exists (without triggering events)
	auto scalarParam = (paramIndex >= 0 && paramIndex < 1024) ? dynamicScalarParameterSlots[paramIndex] : nullptr;
	if(scalarParam) {
		scalarParam->getParameter().setWithoutEventNotifications(value);
	}
	
	// Update vector parameter if it exists (set as single-element vector, without triggering events)
	auto vectorParam = (paramIndex >= 0 && paramIndex < 1024) ? dynamicVectorParameterSlots[paramIndex] : nullptr;
	if(vectorParam) {
		vectorParam->getParameter().setWithoutEventNotifications({value});
	}
	
	if(paramIndex >= 0 && paramIndex < 1024 && parameterInfoSlots[paramIndex] != nullptr) {
		parameterInfoSlots[paramIndex]->value = value;
	}
}

void scVST::setVSTParameter(int paramIndex, float value) {
	// Safety checks
	if(paramIndex < 0 || paramIndex >= 1024) {
		ofLogError("scVST") << "Invalid parameter index: " << paramIndex;
		return;
	}
	
	if(activeInstanceTargets.empty()) {
		ofLogWarning("scVST") << "No VST instances available to set parameter";
		return;
	}

	suppressFeedbackFor(paramIndex, ofGetElapsedTimeMillis() + 50);
	
	// Mark parameter as recently updated
	parameterUpdateGeneration[paramIndex].store(ofGetElapsedTimeMillis(), std::memory_order_release);
	
	// Apply parameter change to ALL instances
	static thread_local ofxOscMessage setMsg;
	for(const auto& target : activeInstanceTargets) {
		try {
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

void scVST::setupParameterTimer(int delayMs) {
	// Now this timer is just a backup timeout protection
	int timeoutDelay = delayMs; // Give more time since we're primarily waiting for the event
	if(timeoutDelay < 1000) timeoutDelay = 1000;   // Minimum 2s timeout
	if(timeoutDelay > 5000) timeoutDelay = 5000; // Maximum 10s timeout
	
	parameterTimerStart = ofGetElapsedTimeMillis();
	parameterTimerDelay = timeoutDelay;
	parameterTimerActive = true;
	
	//ofLogNotice("scVST") << "Set up parameter timeout protection for " << timeoutDelay << "ms (will wait for VST open confirmation)";
}

void scVST::createGUIParameterWithValues(int paramIndex, const string& paramName, const vector<float>& values) {
	// FIX: Validate parameter name to prevent empty names
	string validParamName = paramName;
	if(validParamName.empty()) {
		validParamName = "Param" + ofToString(paramIndex);
		ofLogWarning("scVST") << "Empty parameter name detected for index " << paramIndex << ", using: " << validParamName;
	}
	
	// FIX: Check if parameter already exists with this index
	if((paramIndex >= 0 && paramIndex < 1024 &&
		(dynamicVectorParameterSlots[paramIndex] || dynamicScalarParameterSlots[paramIndex])) ||
	   dynamicVectorParameters.count(paramIndex) > 0 || dynamicParameters.count(paramIndex) > 0) {
		ofLogWarning("scVST") << "Parameter " << paramIndex << " already exists, skipping creation";
		return;
	}
	
	// FIX: Remove any existing parameter with the same name to prevent duplicates
	string uniqueParamName = validParamName;
	if(getParameterGroup().contains(uniqueParamName)) {
		ofLogWarning("scVST") << "Parameter name '" << uniqueParamName << "' already exists in group";
		// Try to find and remove the existing parameter
		bool removed = false;
		for(int i = getParameterGroup().size() - 1; i >= 0; i--) {
			if(getParameterGroup().get(i).getName() == uniqueParamName) {
				try {
					ofLogWarning("scVST") << "Attempting to remove existing parameter: " << uniqueParamName;
					removeParameter(uniqueParamName);
					if(!getParameterGroup().contains(uniqueParamName)) {
						ofLogNotice("scVST") << "Successfully removed existing parameter: " << uniqueParamName;
						removed = true;
					}
					break;
				} catch(const std::exception& e) {
					ofLogError("scVST") << "Failed to remove existing parameter: " << e.what();
				}
			}
		}
		
		if(!removed) {
			// If removal fails, we need to use a different name
			int nameCounter = 1;
			while(getParameterGroup().contains(uniqueParamName)) {
				uniqueParamName = validParamName + "_" + ofToString(nameCounter);
				nameCounter++;
				if(nameCounter > 10) {
					ofLogError("scVST") << "Too many duplicate parameters with name: " << validParamName;
					return;
				}
			}
			ofLogWarning("scVST") << "Could not remove existing parameter, using alternative name: " << uniqueParamName;
		}
	}
	
	// Create VECTOR parameter with the loaded values
	auto newParam = std::make_shared<ofParameter<vector<float>>>();
	newParam->set(uniqueParamName, values, {0.0f}, {1.0f});
	
	// Store the parameter to keep it alive BEFORE adding to GUI
	dynamicVectorFloatParameters[paramIndex] = newParam;
	
	// CRITICAL: Store the actual registered name in parameterInfoMap
	// This MUST be done whether the parameter info exists or not
	if(parameterInfoMap.count(paramIndex) == 0) {
		// Create parameter info if it doesn't exist
		VSTParameterInfo info;
		info.index = paramIndex;
		info.displayName = validParamName;
		info.originalName = validParamName;
		info.registeredName = uniqueParamName;
		info.value = values.empty() ? 0.0f : values[0];
		parameterInfoMap[paramIndex] = info;
		cacheParameterInfoSlot(paramIndex);
		ofLogNotice("scVST") << "Created parameter info for " << paramIndex
		<< " with registered name '" << uniqueParamName << "'";
	} else {
		// Update the registered name for existing parameter info
		parameterInfoMap[paramIndex].registeredName = uniqueParamName;
		ofLogNotice("scVST") << "Updated registered name to '" << uniqueParamName
		<< "' for parameter " << paramIndex
		<< " (display name: " << parameterInfoMap[paramIndex].displayName << ")";
	}
	cacheParameterInfoSlot(paramIndex);
	
	try {
		auto oceanodeParam = addParameter(*newParam);
		dynamicVectorParameters[paramIndex] = oceanodeParam;
		cacheDynamicVectorParameterSlot(paramIndex, oceanodeParam);
		
		/*
		 ofLogVerbose("scVST") << "Created GUI parameter " << uniqueParamName
		 << " (index " << paramIndex << ") with " << values.size() << " values";
		 */
		
		// Listen on the registered Oceanode parameter so restored connections
		// keep driving the VST after preset reload.
		listeners.push(oceanodeParam->getParameter().newListener([this, paramIndex](vector<float> &values) -> void {
			try {
				if(this == nullptr) return;
				
				// Always update parameter info regardless of state
				if(parameterInfoMap.count(paramIndex) > 0 && !values.empty()) {
					parameterInfoMap[paramIndex].value = values[0];
				}
				
				// Only send to VST if:
				// 1. Not during preset loading
				// 2. We have VST instances
				// 3. VST instances are ready
				if(!isPresetLoading &&
				   !synthInstances.empty() &&
				   (areAllInstancesReady() || isCapturingNRT()) &&
				   parameterInfoMap.count(paramIndex) > 0) {
					
					/*
					 ofLogNotice("scVST") << "🎛️ GUI parameter " << paramIndex
					 << " changed by user - sending to VST ("
					 << values.size() << " values)";
					 */
					handleDynamicParameterChange(paramIndex, values);
					
				} else {
					// Log why we're not sending
					/*
					 if(isPresetLoading) {
					 ofLogVerbose("scVST") << "⏳ GUI parameter " << paramIndex
					 << " changed during preset loading - not sending to VST yet";
					 } else if(synthInstances.empty()) {
					 ofLogVerbose("scVST") << "❌ GUI parameter " << paramIndex
					 << " changed but no VST instances available";
					 } else if(!areAllInstancesReady()) {
					 ofLogVerbose("scVST") << "⏳ GUI parameter " << paramIndex
					 << " changed but VST instances not ready yet";
					 }
					 */
				}
				
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error in parameter listener for index " << paramIndex << ": " << e.what();
			} catch(...) {
				ofLogError("scVST") << "Unknown error in parameter listener for index " << paramIndex;
			}
		}));
		
		// Add name editor and removal button
		addParameterNameEditor(paramIndex, uniqueParamName);
		addParameterRemovalButton(paramIndex, uniqueParamName);
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error adding GUI parameter: " << e.what();
		dynamicVectorFloatParameters.erase(paramIndex);
		dynamicVectorParameters.erase(paramIndex);
		clearDynamicParameterSlots(paramIndex);
	}
}

void scVST::addParameterNameEditor(int paramIndex, const string& paramName) {
	string nameEditorName = paramName + "_Name";
	string uniqueNameEditorName = nameEditorName;
	int nameEditorCounter = 1;
	while(getInspectorParameterGroup().contains(uniqueNameEditorName)) {
		uniqueNameEditorName = nameEditorName + "_" + ofToString(nameEditorCounter);
		nameEditorCounter++;
	}
	
	auto nameEditor = std::make_shared<ofParameter<string>>();
	nameEditor->set(uniqueNameEditorName, parameterInfoMap[paramIndex].displayName);
	
	dynamicStringParameters[paramIndex] = nameEditor;
	addInspectorParameter(*nameEditor);
	
	// Set up name change listener (simplified)
	listeners.push(nameEditor->newListener([this, paramIndex](string &newName) -> void {
		if(this == nullptr) return;
		
		if(!newName.empty() && parameterInfoMap.count(paramIndex) > 0) {
			parameterInfoMap[paramIndex].displayName = newName;
			//ofLogNotice("scVST") << "Renamed parameter " << paramIndex << " to '" << newName << "'";
		}
	}));
}

void scVST::addParameterRemovalButton(int paramIndex, const string& paramName) {
	string removeButtonName = "Remove " + paramName;
	string uniqueRemoveButtonName = removeButtonName;
	int removeNameCounter = 1;
	while(getInspectorParameterGroup().contains(uniqueRemoveButtonName)) {
		uniqueRemoveButtonName = removeButtonName + "_" + ofToString(removeNameCounter);
		removeNameCounter++;
	}
	
	auto removeButton = std::make_shared<ofParameter<void>>();
	removeButton->set(uniqueRemoveButtonName);
	
	dynamicRemovalButtons[paramIndex] = removeButton;
	addInspectorParameter(*removeButton);
	
	listeners.push(removeButton->newListener([this, paramIndex](){
		//ofLogNotice("scVST") << "Removing parameter " << paramIndex << " via individual button";
		removeParameterFromGUI(paramIndex);
	}));
}

void scVST::applyPendingPresetData() {
	if(!hasPendingPresetData) return;
	
	//ofLogNotice("scVST") << "=== APPLYING PENDING PRESET DATA (SYNC TO VST) ===";
	
	// Check if all VST instances are ready
	if(!areAllInstancesReady()) {
		//ofLogNotice("scVST") << "Not all VST instances ready yet, will wait for VST open confirmation";
		return;
	}
	
	//ofLogNotice("scVST") << "All VST instances ready, syncing GUI parameters to VST and activating bindings";
	
	ofJson json = pendingPresetData;
	hasPendingPresetData = false;
	pendingPresetData.clear();
	
	// Stop the parameter timer since we're applying now
	parameterTimerActive = false;
	
	// Wait a bit more to ensure all FXP data has been applied
	//ofSleepMillis(1000);
	
	// Phase 1: Send current GUI parameter values to VST (while listeners are still disabled)
	if(json.contains("vstParameters")) {
		syncGUIParametersToVST(json);
	}
	
	// Phase 2: Wait a bit for all VST messages to be processed
	for(int i = 0; i < 10; i++) {
		for(auto& serverInstances : synthInstances) {
			serverInstances.first->process();
		}
		ofSleepMillis(50);
	}
	
	// Phase 3: Activate parameter bindings for future changes
	activateParameterBindings();
	
	// Phase 4: Final verification - trigger presetHasLoaded to ensure state is consistent
	presetHasLoaded();
	
	//ofLogNotice("scVST") << "🎉 Preset restoration complete - GUI parameters now bound to VST";
}

void scVST::activateParameterBindings() {
	//ofLogNotice("scVST") << "🔗 Activating GUI parameter bindings to VST";
	
	// CRITICAL: Now we can finally set both preset loading flags to false
	isPresetLoading = false;
	oceanodePresetLoading = false;  // NEW: Also clear Oceanode preset loading flag
	resetVSTModificationTracking(); // NEW: Reset modification tracking after successful VST sync
	//ofLogNotice("scVST") << "🔓 Set both preset loading flags = FALSE, reset VST modification tracking - parameter listeners now active";
	
	// No wait here. This used to sleep 100 ms "to ensure the flag change is
	// processed", but the flags are plain members read on this same thread --
	// scVST starts no threads, and server replies are handled on the main
	// thread -- so there is nothing to wait for. Nothing is sent before the
	// test below, and that only queues a set for the next batch flush.
	
	// Test the bindings
	int testParameterIndex = -1;
	for(auto& param : dynamicVectorParameters) {
		testParameterIndex = param.first;
		break;
	}
	
	if(testParameterIndex >= 0) {
		//ofLogNotice("scVST") << "🧪 Testing parameter binding on parameter " << testParameterIndex;
		
		auto currentValues = dynamicVectorParameters[testParameterIndex]->getParameter().get();
		if(!currentValues.empty()) {
			float testValue = currentValues[0];
			
			// Trigger the listener
			dynamicVectorParameters[testParameterIndex]->getParameter().set(currentValues);
			/*
			 ofLogNotice("scVST") << "🧪 Triggered test change on parameter " << testParameterIndex
			 << " with value " << testValue;
			 */
		}
	}
	
	// Log final status
	int boundParameters = 0;
	for(auto& param : dynamicVectorParameters) {
		int paramIndex = param.first;
		if(parameterInfoMap.count(paramIndex) > 0) {
			// Only the size is logged, so read it through the reference rather
			// than copying the whole vector for every bound parameter.
			if(scVSTVerbose()) {
				ofLogVerbose("scVST") << "Parameter " << paramIndex << " bound with "
				<< param.second->getParameter().get().size() << " values";
			}
			boundParameters++;
		}
	}
	
	//ofLogNotice("scVST") << "✅ " << boundParameters << " GUI parameters now bound to VST";
}

// First, let's add debugging to see what's happening:

void scVST::syncGUIParametersToVST(ofJson &nodeJson) {
	string nodeKey = getParameterGroup().getName();
	ofLogNotice("scVST") << "🎯 Syncing GUI parameter values to loaded VST for node '" << nodeKey << "'";
	
	if(!nodeJson.contains("vstParameters") || nodeJson["vstParameters"].is_null()) {
		ofLogWarning("scVST") << "❌ No vstParameters found in JSON for node '" << nodeKey << "'!";
		return;
	}
	
	ofLogNotice("scVST") << "📄 JSON contains " << nodeJson["vstParameters"].size() << " saved parameters for '" << nodeKey << "'";
	ofLogNotice("scVST") << "🎛️ Currently have " << dynamicVectorParameters.size() << " GUI vector parameters for '" << nodeKey << "'";
	ofLogNotice("scVST") << "🎛️ Currently have " << dynamicParameters.size() << " GUI scalar parameters for '" << nodeKey << "'";
	
	// Clear feedback suppression
	clearAllFeedbackSuppression();
	
	int sentCount = 0;
	int skippedCount = 0;
	
	for(auto& item : nodeJson["vstParameters"].items()) {
		try {
			const int sentBefore = sentCount;
			int paramIndex = ofToInt(item.key());
			if(item.value().is_object()) {
				
				// Check if GUI parameter exists
				if(dynamicVectorParameters.count(paramIndex) > 0) {
					vector<float> currentValues = dynamicVectorParameters[paramIndex]->getParameter().get();
					ofLogNotice("scVST") << "✅ Found GUI parameter " << paramIndex << " with " << currentValues.size() << " values for '" << nodeKey << "'";
					
					// Update parameter info to ensure VST linkage is maintained
					if(parameterInfoMap.count(paramIndex) > 0) {
						// Restore the VST parameter index mapping
						parameterInfoMap[paramIndex].index = paramIndex;
						if(!currentValues.empty()) {
							parameterInfoMap[paramIndex].value = currentValues[0];
						}
						
						// Check if we need to restore the name from JSON
						if(item.value().contains("name") && !item.value()["name"].is_null()) {
							string savedName = item.value()["name"];
							if(parameterInfoMap[paramIndex].displayName != savedName) {
								parameterInfoMap[paramIndex].displayName = savedName;
							}
						}
					}
					
					if(currentValues.size() == 1) {
						// Scalar mode - send to all instances
						float value = currentValues[0];
						ofLogNotice("scVST") << "📤 Sending scalar parameter " << paramIndex << " = " << value << " to all VST instances for '" << nodeKey << "'";
						setVSTParameterDirectToAll(paramIndex, value);
					} else {
						// Vector mode - send per-instance values
						ofLogNotice("scVST") << "📤 Sending vector parameter " << paramIndex << " with " << currentValues.size() << " values to VST instances for '" << nodeKey << "'";
						setVSTParameterVectorDirectToAll(paramIndex, currentValues);
					}
					
					sentCount++;
				} else {
					// FIX: Don't recreate parameters during sync - they should have been created in loadBeforeConnections
					// If they're missing, it's likely because they were intentionally removed or the plugin doesn't support them
					ofLogWarning("scVST") << "⚠️ Parameter " << paramIndex << " exists in JSON but not in GUI for '" << nodeKey << "' - skipping";
					skippedCount++;
				}
				
				// Pause after every fifth parameter actually sent. Testing
				// sentCount alone also slept after any skipped parameter that
				// happened to land while sentCount sat on a multiple of five --
				// including every skip before the first send -- yet a skip sends
				// nothing, so there was nothing to pace.
				if(sentCount > sentBefore && sentCount % 5 == 0) {
					for(auto& serverInstances : synthInstances) {
						serverInstances.first->process();
					}
					ofSleepMillis(50);
				}
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error syncing parameter " << item.key() << " to VST for '" << nodeKey << "': " << e.what();
		}
	}
	
	ofLogNotice("scVST") << "✅ Synced " << sentCount << " GUI parameter values to VST for '" << nodeKey << "'";
	if(skippedCount > 0) {
		ofLogWarning("scVST") << "⚠️ Skipped " << skippedCount << " missing parameters for '" << nodeKey << "'";
	}
	
	// Final processing burst
	for(int i = 0; i < 5; i++) {
		for(auto& serverInstances : synthInstances) {
			serverInstances.first->process();
		}
		ofSleepMillis(100);
	}
	
	// Clear feedback suppression after delay
	auto clearTime = ofGetElapsedTimeMillis() + 200;
	for(auto& item : nodeJson["vstParameters"].items()) {
		try {
			int paramIndex = ofToInt(item.key());
			suppressFeedbackFor(paramIndex, clearTime);
		} catch(...) {}
	}
}

void scVST::checkAndConvertVectorToScalar(int paramIndex) {
	if(dynamicVectorParameters.count(paramIndex) == 0) return;
	
	auto vectorParam = dynamicVectorParameters[paramIndex];
	const auto& currentValues = vectorParam->getParameter().get();
	
	// Check if this parameter has any connections
	bool hasConnections = vectorParam->hasInConnection();
	
	// Track connection state
	bool hadConnection = parameterHasVectorConnection[paramIndex];
	parameterHasVectorConnection[paramIndex] = hasConnections;
	
	// If parameter was disconnected (had connection but now doesn't)
	if(hadConnection && !hasConnections) {
		/*
		 ofLogNotice("scVST") << "🔄 Vector parameter " << paramIndex
		 << " disconnected - converting to scalar mode";
		 */
		// Get the current first value to use as scalar
		float scalarValue = currentValues.empty() ? 0.0f : currentValues[0];
		
		// Convert to scalar (single-element vector) and propagate to all instances
		convertVectorParameterToScalar(paramIndex, scalarValue);
	}
	
	// If parameter has multiple values but no connections, also convert to scalar
	else if(!hasConnections && currentValues.size() > 1) {
		/*
		 ofLogNotice("scVST") << "🔄 Vector parameter " << paramIndex
		 << " has multiple values but no connections - converting to scalar";
		 */
		float scalarValue = currentValues[0];
		convertVectorParameterToScalar(paramIndex, scalarValue);
	}
}

void scVST::convertVectorParameterToScalar(int paramIndex, float scalarValue) {
	if(dynamicVectorParameters.count(paramIndex) == 0) {
		//ofLogWarning("scVST") << "Cannot convert parameter " << paramIndex << " - not found";
		return;
	}
	/*
	 ofLogNotice("scVST") << "Converting parameter " << paramIndex
	 << " from vector to scalar with value " << scalarValue;
	 */
	// Update the vector parameter to single-element (scalar mode)
	try {
		// Set as single-element vector (this is scalar mode for our system)
		vector<float> scalarVector = {scalarValue};
		dynamicVectorParameters[paramIndex]->getParameter().setWithoutEventNotifications(scalarVector);
		
		// Update parameter info
		if(parameterInfoMap.count(paramIndex) > 0) {
			parameterInfoMap[paramIndex].value = scalarValue;
		}
		
		// Propagate this scalar value to ALL VST instances
		if(!synthInstances.empty() && areAllInstancesReady()) {
			/*
			 ofLogNotice("scVST") << "📡 Broadcasting scalar value " << scalarValue
			 << " to all VST instances";
			 */
			// Use direct method to ensure all instances get the same value
			setVSTParameterDirectToAll(paramIndex, scalarValue);
		}
		/*
		 ofLogNotice("scVST") << "✅ Successfully converted parameter " << paramIndex
		 << " to scalar mode and propagated to all instances";
		 */
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error converting parameter " << paramIndex
		<< " to scalar: " << e.what();
	}
}
