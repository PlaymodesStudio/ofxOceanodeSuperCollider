//
//  scVSTMidi.inl
//  ofxOceanodeSuperCollider
//
//  scVST: keyboard, gates, MIDI, program changes and transport.
//  Part of scVST.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scVST::installKeyboardTap(){
#ifdef TARGET_OSX
	if(editorKeysTap) return;
	// A consuming tap needs Accessibility; retried while an editor has focus,
	// so granting it takes effect at once. Ad-hoc signed builds lose the grant
	// on every rebuild (macOS ties it to the binary's hash).
	editorKeysTap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault,
									 CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp) |
									 CGEventMaskBit(kCGEventFlagsChanged),
									 keyboardTapCallback, &keyboardCaptureUntil);
	if(!editorKeysTap) {
		static bool askedAccessibility = false;
		if(!askedAccessibility) {
			askedAccessibility = true;
			ofLogNotice("scVST") << "Keyboard Piano: allow this app in System Settings > Privacy & Security > "
								 << "Accessibility to play from plugin editors. After a rebuild, "
								 << "remove the app there and add it again";
			const void* keys[] = {kAXTrustedCheckOptionPrompt};
			const void* values[] = {kCFBooleanTrue};
			CFDictionaryRef options = CFDictionaryCreate(nullptr, keys, values, 1,
				&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
			AXIsProcessTrustedWithOptions(options);
			CFRelease(options);
		}
		return;
	}
	CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(nullptr, editorKeysTap, 0);
	CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
	CFRelease(source);
#endif
}

void scVST::updateKeyboard(){
	const uint64_t now = ofGetElapsedTimeMillis();
	bool selected = false;
	if(keyboardPiano.get() && !isPresetLoading) {
		if(!keyboardNode && now >= keyboardNodeSearch) {
			keyboardNodeSearch = now + 500;
			keyboardNode = findOceanodeNode(ofxOceanodeShared::getRootContainer(), this);
		}
		selected = keyboardNode && keyboardNode->getNodeGui().getSelected();
	}

	// The keys come from the focused Oceanode canvas (ImGui) or, on macOS,
	// from a plugin editor; any other window (a Box synth, a text field) keeps them.
	bool canvasKeys = false, editorKeys = false;
	bool appActive = true;
#ifdef TARGET_OSX
	// ofxImGui never reports focus changes, so io.AppFocusLost stays false and
	// the canvas still looks focused while another app (an editor) is in front.
	const pid_t front = selected ? frontmostProcess() : -1;
	appActive = front == getpid();
#endif
	if(selected && appActive && ImGui::GetCurrentContext()) {
		const auto& io = ImGui::GetIO();
		const ImGuiWindow* nav = ImGui::GetCurrentContext()->NavWindow;
		const std::string canvas = "###" + ofxOceanodeShared::getActiveCanvasUniqueID();
		const std::string name = nav && nav->RootWindow && nav->RootWindow->Name ? nav->RootWindow->Name : "";
		canvasKeys = !io.AppFocusLost && !io.WantTextInput && !ImGui::IsAnyItemActive() &&
			name.size() >= canvas.size() && name.compare(name.size() - canvas.size(), canvas.size(), canvas) == 0;
	}
#ifdef TARGET_OSX
	if(selected && !appActive && isDescendant(front)) {
		editorKeys = true;
		keyboardCaptureUntil = now + 250;
		static uint64_t nextTapAttempt = 0;
		if(!editorKeysTap && now >= nextTapAttempt) {
			nextTapAttempt = now + 1000;
			installKeyboardTap();
		}
	}
#endif
	auto keyDown = [&](ImGuiKey key){
		if(canvasKeys) return ImGui::IsKeyDown(key);
#ifdef TARGET_OSX
		if(editorKeys) return macKeyDown(key);
#endif
		return false;
	};
	bool modifier = false;
	if(canvasKeys) {
		const auto& io = ImGui::GetIO();
		modifier = io.KeyCtrl || io.KeySuper || io.KeyAlt || io.KeyShift;
	}
#ifdef TARGET_OSX
	// Shortcuts (Cmd+S, Shift+letter...) never play.
	if(editorKeys) modifier = macModifierFlags() & (kCGEventFlagMaskCommand | kCGEventFlagMaskControl |
													kCGEventFlagMaskAlternate | kCGEventFlagMaskShift);
#endif
	const bool enabled = (canvasKeys || editorKeys) && !modifier;
	const bool up = enabled && keyDown(ImGuiKey_UpArrow);
	const bool down = enabled && keyDown(ImGuiKey_DownArrow);
	if(up && !keyboardUpHeld) keyboardBase = std::min(96, keyboardBase + 12);
	if(down && !keyboardDownHeld) keyboardBase = std::max(0, keyboardBase - 12);
	keyboardUpHeld = up; keyboardDownHeld = down;

	if(!enabled) keyboardHeld.clear();
	keyboardHeld.erase(std::remove_if(keyboardHeld.begin(), keyboardHeld.end(), [&](const KeyboardNote& n){
		return !keyDown(static_cast<ImGuiKey>(n.key));
	}), keyboardHeld.end());
	if(enabled) for(const auto& mapping : scKeyboardPiano::keyMap) {
		const int key = static_cast<int>(mapping.key);
		if(!keyDown(mapping.key) || std::any_of(keyboardHeld.begin(), keyboardHeld.end(),
			[key](const KeyboardNote& n){ return n.key == key; })) continue;
		int note = std::min(127, keyboardBase + mapping.semitones);
		// Two keys share some pitches (",", "Q"); only the first one sounds.
		if(std::any_of(keyboardHeld.begin(), keyboardHeld.end(), [note](const KeyboardNote& n){ return n.note == note; })) note = -1;
		keyboardHeld.push_back({key, note});
	}
	applyKeyboardNotes();
}

void scVST::applyKeyboardNotes(){
	std::vector<KeyboardNote> sounding;
	for(const auto& n : keyboardHeld) if(n.note >= 0) sounding.push_back(n);
	if(sounding.empty() && !keyboardPlaying) return;
	if(!keyboardPlaying) {
		keyboardSavedPitch = pitch.get();
		keyboardSavedGate = gate.get();
		keyboardSlots.assign(keyboardVoices, -1);
		keyboardPlaying = true;
	}
	// Held notes keep their voice; new notes take free ones. The newest notes
	// win when all voices are busy, as in the Box synths' piano.
	const int begin = std::max(0, (int)sounding.size() - keyboardVoices);
	auto heldFrom = [&](int key){
		for(int k = begin; k < (int)sounding.size(); ++k) if(sounding[k].key == key) return k;
		return -1;
	};
	std::vector<int> next(keyboardVoices, -1);
	for(int v = 0; v < keyboardVoices; ++v) if(keyboardSlots[v] >= 0 && heldFrom(keyboardSlots[v]) >= 0) next[v] = keyboardSlots[v];
	for(int k = begin; k < (int)sounding.size(); ++k) {
		if(std::find(next.begin(), next.end(), sounding[k].key) != next.end()) continue;
		for(auto& slot : next) if(slot < 0) { slot = sounding[k].key; break; }
	}

	// Close changed voices, move their pitch, then open them: the Gate
	// listener sends the note-ons with the new Pitch.
	auto p = pitch.get();
	p.resize(keyboardVoices, p.empty() ? 60.0f : p.back());
	std::vector<int> g(keyboardVoices, 0);
	for(int v = 0; v < keyboardVoices; ++v) g[v] = next[v] >= 0 && next[v] == keyboardSlots[v];
	if(g != gate.get()) gate.set(g);
	for(int v = 0; v < keyboardVoices; ++v) if(next[v] >= 0) p[v] = sounding[heldFrom(next[v])].note;
	if(p != pitch.get()) pitch.set(p);
	for(int v = 0; v < keyboardVoices; ++v) g[v] = next[v] >= 0;
	if(g != gate.get()) gate.set(g);
	keyboardSlots = std::move(next);

	if(sounding.empty()) {
		// Give Pitch and Gate back as they were before the first key.
		keyboardPlaying = false;
		keyboardSlots.clear();
		pitch.set(keyboardSavedPitch);
		gate.set(keyboardSavedGate);
	}
}

bool scVST::isMyVSTInstance(int nodeID) const {
	return ownedNodeIDs.count(nodeID) > 0;
}

void scVST::processGates(vector<int> &gates){
	// Every note-on / note-off of this gate change leaves in one bundle per server
	MidiBatch batch(*this);
	// OPTIMIZATION: Cache parameter vectors to avoid repeated .get() calls
	const auto& currentPitch = pitch.get();
	const auto& currentVelocity = velocity.get();
	const auto& currentInstance = instance.get();

	// OPTIMIZATION: Cache sizes for bounds checking
	const size_t pitchSize = currentPitch.size();
	const size_t velocitySize = currentVelocity.size();
	const size_t instanceSize = currentInstance.size();
	const size_t gatesSize = gates.size();
	const int channelNum = midiChannel.get();

	// The source of truth for polyphony is the pitch vector size
	size_t numVoices = pitchSize;
	if (numVoices == 0) numVoices = 1; // Safety fallback

	// Resize our internal tracking vectors to match the polyphony count (Pitch Size)
	// We do NOT resize the 'gates' vector itself to preserve the GUI slider.
	if (previousGates.size() != numVoices) {
		// Release voices that disappear while their gates are still high.
		for(size_t i = numVoices; i < activeNotes.size(); ++i) {
			if(activeNotes[i] >= 0) {
				const int targetInstance = i < activeNoteInstances.size() ?
					activeNoteInstances[i] : -1;
				sendMidiNoteOff(channelNum, activeNotes[i], targetInstance);
			}
		}
		previousGates.resize(numVoices, 0);
		activeNotes.resize(numVoices, -1);
		activeNoteInstances.resize(numVoices, -1);
	}

	// OPTIMIZATION: Pre-compute scalar/broadcast values
	const bool gatesBroadcast = (gatesSize == 1);
	// Use Gate off: a voice sounds while its Velocity is above 0.
	const bool fromVelocity = velocityIsGate();
	const bool velocityBroadcast = (velocitySize == 1);
	const bool instanceBroadcast = (instanceSize == 1);
	const float scalarVelocity = velocitySize > 0 ? ofClamp(currentVelocity[0], 0.0f, 1.0f) : 0.5f;
	const int scalarInstance = instanceSize > 0 ?
		ofClamp(currentInstance[0], -1, MAX_NODE_CHANNELS - 1) : -1;

	// Process each voice based on the Pitch vector size. Releases first, then
	// attacks: MIDI goes by pitch, so a voice releasing a pitch in the same
	// change another voice starts it would otherwise cut the new note.
	for (int pass = 0; pass < 2; pass++)
	for (size_t i = 0; i < numVoices; i++) {

		// OPTIMIZATION: Determine the effective gate value for this voice
		int currentGate = 0;
		if (fromVelocity) {
			if (velocityBroadcast) currentGate = currentVelocity[0] > 0.0f;
			else if (i < velocitySize) currentGate = currentVelocity[i] > 0.0f;
		} else if (gatesBroadcast) {
			currentGate = gates[0];
		} else if (i < gatesSize) {
			currentGate = gates[i];
		}

		const int previousGate = previousGates[i];

		// Rising edge - gate went from 0 to 1
		if (pass == 1 && currentGate == 1 && previousGate == 0) {
			// OPTIMIZATION: Get pitch for this index with minimal branching
			float note = 60.0f;
			if (i < pitchSize) note = currentPitch[i];
			else if (pitchSize > 0) note = currentPitch[0];
			const int noteNumber = ofClamp(scGlobalPitch::apply(this, note, (int)i, false), 0, 127);   // truncated, as before

			// OPTIMIZATION: Get velocity using pre-computed values
			float vel = velocityBroadcast ? scalarVelocity :
						(i < velocitySize ? ofClamp(currentVelocity[i], 0.0f, 1.0f) : scalarVelocity);

			// OPTIMIZATION: Get instance using pre-computed values
			int targetInstance = instanceBroadcast ? scalarInstance :
								(i < instanceSize ?
								 ofClamp(currentInstance[i], -1, MAX_NODE_CHANNELS - 1) :
								 scalarInstance);

			int midiVelocity = static_cast<int>(vel * 127.0f);
			// A tiny velocity must still sound: MIDI velocity 0 is a note-off.
			if (fromVelocity) midiVelocity = std::max(1, midiVelocity);

			sendMidiNoteOn(channelNum, noteNumber, midiVelocity, targetInstance);
			activeNotes[i] = noteNumber;
			activeNoteInstances[i] = targetInstance;
		}

		// Falling edge - gate went from 1 to 0
		else if (pass == 0 && currentGate == 0 && previousGate == 1) {
			if (activeNotes[i] >= 0) {
				// Release the same target used by note-on even if Instance changed.
				const int targetInstance = activeNoteInstances[i];
				sendMidiNoteOff(channelNum, activeNotes[i], targetInstance);
				activeNotes[i] = -1;
				activeNoteInstances[i] = -1;
			}
		}

		// Update state for next frame
		if (pass == 1) previousGates[i] = currentGate;
	}
}

void scVST::sendMidiNoteOn(int channel, int pitch, int velocity, int instanceIndex) {
	// OPTIMIZATION: Early validation
	if(activeInstanceTargets.empty()) return;

	if(instanceIndex < 0) {
		for(const auto& target : activeInstanceTargets) {
			sendMidiToInstance(target.server, target.synth, channel, 0x90, pitch, velocity);
		}
	} else {
		const size_t targetIndex = static_cast<size_t>(instanceIndex);
		if(targetIndex < activeInstanceTargets.size()) {
			const auto& target = activeInstanceTargets[targetIndex];
			sendMidiToInstance(target.server, target.synth, channel, 0x90, pitch, velocity);
			return;
		}
		// Only log warning in verbose mode to reduce overhead
		ofLogVerbose("scVST") << "Instance " << instanceIndex << " not found for MIDI note on";
	}
}

void scVST::sendMidiNoteOff(int channel, int pitch, int instanceIndex) {
	// OPTIMIZATION: Early validation
	if(activeInstanceTargets.empty()) return;

	if(instanceIndex < 0) {
		for(const auto& target : activeInstanceTargets) {
			sendMidiToInstance(target.server, target.synth, channel, 0x80, pitch, 0x40);
		}
	} else {
		const size_t targetIndex = static_cast<size_t>(instanceIndex);
		if(targetIndex < activeInstanceTargets.size()) {
			const auto& target = activeInstanceTargets[targetIndex];
			sendMidiToInstance(target.server, target.synth, channel, 0x80, pitch, 0x40);
			return;
		}
		// Only log warning in verbose mode to reduce overhead
		ofLogVerbose("scVST") << "Instance " << instanceIndex << " not found for MIDI note off";
	}
}

void scVST::setVSTProgram(int programIndex) {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available";
		return;
	}
	
	programIndex = ofClamp(programIndex, 0, 127);
	
	//ofLogNotice("scVST") << "=== CHANGING PROGRAM TO " << programIndex << " ===";
	
	// Method 1: Try MIDI program change first (like most VST instruments expect)
	//ofLogNotice("scVST") << "Trying MIDI program change...";
	for(auto& serverInstances : synthInstances) {
		if(serverInstances.first == nullptr) continue;
		
		for(auto synth : serverInstances.second) {
			if(synth != nullptr) {
				sendMidiProgramChange(midiChannel.get(), programIndex, serverInstances.first, synth);
			}
		}
	}
	
	// Method 2: ALSO try direct VST program set (some VSTs might prefer this)
	//ofLogNotice("scVST") << "Also trying direct VST program set...";
	for(auto& serverInstances : synthInstances) {
		if(serverInstances.first == nullptr) continue;
		
		for(auto synth : serverInstances.second) {
			if(synth != nullptr) {
				ofxOscMessage m;
				m.setAddress("/u_cmd");
				m.addIntArg(synth->nodeID);
				m.addIntArg(vstUGenIndex());
				m.addStringArg("/program_set"); // Direct VST program change
				m.addIntArg(programIndex);
				invalidateSentValues();  // /program_set changes the plugin state
				serverInstances.first->sendMsg(m);
				/*
				 ofLogNotice("scVST") << "VST program_set: " << programIndex
				 << " -> Node" << synth->nodeID;
				 */
			}
		}
	}
	
	//ofLogNotice("scVST") << "=== PROGRAM CHANGE COMPLETE ===";
}

void scVST::sendMidiProgramChange(int channel, int program, ofxSCServer* server, ofxSCSynth* synth) {
	invalidateSentValues();
	if(!server || !synth || synth->nodeID <= 0) {
		ofLogError("scVST") << "Invalid server/synth for MIDI program change";
		return;
	}
	
	try {
		ofxOscMessage m;
		m.setAddress("/u_cmd");
		m.addIntArg(synth->nodeID);
		m.addIntArg(vstUGenIndex()); // synthIndex
		m.addStringArg("/midi_msg");
		
		// Follow SuperCollider's exact approach: Int8Array with 3 bytes
		// Even for program change, SC sends 3 bytes with the third as 0
		std::vector<int8_t> midiData;
		midiData.push_back(0xC0 | ((channel - 1) & 0x0F)); // Program change + channel
		midiData.push_back(program & 0x7F);                // Program number
		midiData.push_back(0);                              // Third byte (unused but sent)
		
		// Convert to the format VST expects (similar to SC's Int8Array)
		ofBuffer buffer;
		buffer.set(reinterpret_cast<const char*>(midiData.data()), midiData.size());
		m.addBlobArg(buffer);
		m.addFloatArg(0.0f); // detune
		
		server->sendMsg(m);
		/*
		 ofLogNotice("scVST") << "Sent MIDI program change: CH" << channel
		 << " PRG" << program << " -> Node" << synth->nodeID;
		 */
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "MIDI program change error: " << e.what();
	}
}

void scVST::sendMidiToInstance(ofxSCServer* server, ofxSCSynth* synth, int channel, int status, int data1, int data2) {
	// OPTIMIZATION: Use stack-allocated OSC message to avoid heap allocation
	noteActivity(synth->nodeID, status, data2);   // (the watchdog: is it being played?)
	ofxOscMessage m;
	m.setAddress("/u_cmd");
	m.addIntArg(synth->nodeID);
	m.addIntArg(vstUGenIndex()); // VSTPlugin synthIndex
	m.addStringArg("/midi_msg"); // MIDI command

	uint8_t midiBytes[3];
	size_t midiByteCount = 2;
	midiBytes[0] = status | ((channel - 1) & 0x0F); // Status + channel (0-based)
	midiBytes[1] = data1 & 0x7F; // Data 1
	if(status != 0xC0 && status != 0xD0) { // Program change and channel pressure have only 2 bytes
		midiBytes[2] = data2 & 0x7F; // Data 2
		midiByteCount = 3;
	}
	
	// Convert to buffer
	ofBuffer buffer;
	buffer.set(reinterpret_cast<const char*>(midiBytes), midiByteCount);
	m.addBlobArg(buffer);
	m.addFloatArg(0.0f); // detune
	if(midiBatchDepth > 0) {
		for(auto& entry : midiBatchBundles) {
			if(entry.first == server) { entry.second.addMessage(m); return; }
		}
		midiBatchBundles.emplace_back(server, ofxOscBundle());
		midiBatchBundles.back().second.addMessage(m);
		return;
	}
	server->sendMsg(m);
}

void scVST::sendPitchBend(float value) {
	// Value is 0.0 to 1.0, center is 0.5
	// MIDI pitch bend is 14-bit (0-16383), center is 8192
	int bendValue = (int)(ofClamp(value, 0.0f, 1.0f) * 16383.0f);
	if(controlAlreadySent(sentPitchBend, bendValue)) return;
	int lsb = bendValue & 0x7F;
	int msb = (bendValue >> 7) & 0x7F;
	MidiBatch batch(*this);
	
	// Send to all instances
	for(const auto& target : activeInstanceTargets) {
		sendMidiToInstance(target.server, target.synth, midiChannel.get(), 0xE0, lsb, msb);
	}
}

void scVST::sendModWheel(float value) {
	// Mod wheel is CC 1
	int ccValue = (int)(ofClamp(value, 0.0f, 1.0f) * 127.0f);
	if(controlAlreadySent(sentModWheel, ccValue)) return;
	MidiBatch batch(*this);
	
	// Send to all instances
	for(const auto& target : activeInstanceTargets) {
		sendMidiToInstance(target.server, target.synth, midiChannel.get(), 0xB0, 1, ccValue);
	}
}

void scVST::setTransportPlay(bool playing) {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for transport control";
		return;
	}
	
	ofLogNotice("scVST") << "Setting transport " << (playing ? "PLAY" : "STOP");
	
	// Send to all instances
	std::vector<float> args = {playing ? 1.0f : 0.0f};
	sendTransportCommandToAllInstances("/transport_play", args);
}

void scVST::setTransportPosition(float position) {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for transport control";
		return;
	}
	
	// Prevent feedback from our own changes
	transportFeedbackSuppressed = true;
	transportFeedbackClearTime = ofGetElapsedTimeMillis() + 100; // 100ms delay
	
	ofLogNotice("scVST") << "Setting transport position to " << position << " beats";
	
	std::vector<float> args = {position};
	sendTransportCommandToAllInstances("/transport_set", args);
	
	lastKnownPosition = position;
}

void scVST::resetTransport() {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for transport control";
		return;
	}
	
	ofLogNotice("scVST") << "Resetting transport (position=0, play=true)";
	
	// Prevent feedback
	transportFeedbackSuppressed = true;
	transportFeedbackClearTime = ofGetElapsedTimeMillis() + 200; // Longer delay for multiple commands
	
	// Set position to 0
	std::vector<float> posArgs = {0.0f};
	sendTransportCommandToAllInstances("/transport_set", posArgs);
	
	// Start playing
	std::vector<float> playArgs = {1.0f};
	sendTransportCommandToAllInstances("/transport_play", playArgs);
	
	// Update GUI parameters without triggering events
	transportPosition.setWithoutEventNotifications(0.0f);
	transportPlay.setWithoutEventNotifications(true);
	
	lastKnownPosition = 0.0f;
}

void scVST::setTempo(float bpm) {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for tempo control";
		return;
	}
	
	//ofLogNotice("scVST") << "Setting tempo to " << bpm << " BPM";
	
	std::vector<float> args = {bpm};
	sendTransportCommandToAllInstances("/tempo", args);
}

void scVST::setTimeSignature(int num, int denom) {
	if(activeInstanceTargets.empty()) {
		ofLogWarning("scVST") << "No VST instances available for time signature control";
		return;
	}
	
	//ofLogNotice("scVST") << "Setting time signature to " << num << "/" << denom;
	
	// Note: /time_sig takes int arguments, not float
	static thread_local ofxOscMessage timeSigMsg;
	for(const auto& target : activeInstanceTargets) {
		try {
			timeSigMsg.clear();
			timeSigMsg.setAddress("/u_cmd");
			timeSigMsg.addIntArg(target.synth->nodeID);
			timeSigMsg.addIntArg(vstUGenIndex());
			timeSigMsg.addStringArg("/time_sig");
			timeSigMsg.addIntArg(num);
			timeSigMsg.addIntArg(denom);
			target.server->sendMsg(timeSigMsg);
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error setting time signature on synth "
								<< target.synth->nodeID << ": " << e.what();
		}
	}
}

void scVST::queryTransportPosition() {
	if(synthInstances.empty()) {
		ofLogWarning("scVST") << "No VST instances available for transport query";
		return;
	}
	
	// Query from first instance only
	for(auto& serverInstances : synthInstances) {
		if(!serverInstances.second.empty() && serverInstances.second[0] != nullptr) {
			try {
				isTransportQuerying = true;
				
				ofxOscMessage queryMsg;
				queryMsg.setAddress("/u_cmd");
				queryMsg.addIntArg(serverInstances.second[0]->nodeID);
				queryMsg.addIntArg(vstUGenIndex());
				queryMsg.addStringArg("/transport_get");
				serverInstances.first->sendMsg(queryMsg);
				
				ofLogNotice("scVST") << "Querying transport position from first instance";
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error querying transport position: " << e.what();
				isTransportQuerying = false;
			}
			break; // Only query from first server
		}
	}
}

void scVST::handleTransportPosition(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 3) {
		int nodeID = msg.getArgAsInt32(0);
		float position = msg.getArgAsFloat(2);
		
		// Verify this is our VST instance
		if (!isMyVSTInstance(nodeID)) return;
		
		//ofLogVerbose("scVST") << "Transport position received: " << position << " beats from node " << nodeID;
		
		// Update GUI parameter if not suppressed and position changed significantly
		if(!transportFeedbackSuppressed && !isPresetLoading) {
			float positionDiff = abs(position - lastKnownPosition);
			if(positionDiff > 0.01f) { // Only update if position changed by > 0.01 beats
				transportPosition.setWithoutEventNotifications(position);
				lastKnownPosition = position;
			}
		}
		
		// Clear querying flag
		isTransportQuerying = false;
	}
}

void scVST::sendTransportCommandToAllInstances(const std::string& command, const std::vector<float>& args) {
	static thread_local ofxOscMessage transportMsg;
	for(const auto& target : activeInstanceTargets) {
		try {
			transportMsg.clear();
			transportMsg.setAddress("/u_cmd");
			transportMsg.addIntArg(target.synth->nodeID);
			transportMsg.addIntArg(vstUGenIndex());
			transportMsg.addStringArg(command);
			
			// Add arguments
			for(float arg : args) {
				transportMsg.addFloatArg(arg);
			}
			
			target.server->sendMsg(transportMsg);
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error sending transport command " << command
								<< " to synth " << target.synth->nodeID << ": " << e.what();
		}
	}
}

void scVST::addMidiCCParameter(int ccNumber) {
	// Validate CC number
	if(ccNumber < 1 || ccNumber > 127) {
		ofLogError("scVST") << "Invalid MIDI CC number: " << ccNumber << " (must be 1-127)";
		return;
	}
	
	if(midiCCParameters.count(ccNumber) > 0) {
		ofLogWarning("scVST") << "MIDI CC " << ccNumber << " already exists, updating value";
		// Update existing parameter value and send to VST
		if(dynamicMidiCCParameters.count(ccNumber) > 0) {
			float currentValue = dynamicMidiCCParameters[ccNumber]->getParameter().get();
			sendMidiCC(ccNumber, currentValue);
		}
		return;
	}
	
	ofLogNotice("scVST") << "Adding MIDI CC " << ccNumber << " parameter";
	
	// Create MIDI CC parameter info
	MidiCCParameter ccParam;
	ccParam.ccNumber = ccNumber;
	ccParam.value = 0.0f;
	ccParam.displayName = "CC" + ofToString(ccNumber);
	ccParam.enabled = true;
	midiCCParameters[ccNumber] = ccParam;
	
	// Create GUI parameter
	string paramName = "CC" + ofToString(ccNumber);
	
	// Ensure parameter name is unique
	string uniqueParamName = paramName;
	int nameCounter = 1;
	while(getParameterGroup().contains(uniqueParamName)) {
		uniqueParamName = paramName + "_" + ofToString(nameCounter);
		nameCounter++;
	}
	
	// Create float parameter
	auto newParam = std::make_shared<ofParameter<float>>();
	newParam->set(uniqueParamName, 0.0f, 0.0f, 1.0f);
	
	// Store parameter to keep it alive
	dynamicMidiCCFloatParameters[ccNumber] = newParam;
	
	try {
		auto oceanodeParam = addParameter(*newParam);
		dynamicMidiCCParameters[ccNumber] = oceanodeParam;
		
		ofLogNotice("scVST") << "Successfully added MIDI CC parameter " << uniqueParamName;
		
		// Set up listener to send MIDI CC when parameter changes
		listeners.push(newParam->newListener([this, ccNumber](float &value) -> void {
			try {
				if(this == nullptr) return;
				
				// Update parameter info
				if(midiCCParameters.count(ccNumber) > 0) {
					midiCCParameters[ccNumber].value = value;
				}
				
				// Send MIDI CC if VST instances are available and not during preset loading
				if(!isPresetLoading &&
				   !synthInstances.empty() &&
				   (areAllInstancesReady() || isCapturingNRT())) {
					
					//ofLogVerbose("scVST") << "Sending MIDI CC " << ccNumber
					//					 << " = " << value << " to VST";
					sendMidiCC(ccNumber, value);
				}
				
			} catch(const std::exception& e) {
				ofLogError("scVST") << "Error in MIDI CC listener for CC " << ccNumber << ": " << e.what();
			} catch(...) {
				ofLogError("scVST") << "Unknown error in MIDI CC listener for CC " << ccNumber;
			}
		}));
		
		// Add name editor and removal button
		addMidiCCNameEditor(ccNumber, uniqueParamName);
		addMidiCCRemovalButton(ccNumber, uniqueParamName);
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error adding MIDI CC parameter: " << e.what();
		// Clean up on error
		dynamicMidiCCFloatParameters.erase(ccNumber);
		dynamicMidiCCParameters.erase(ccNumber);
		midiCCParameters.erase(ccNumber);
	}
}

void scVST::removeMidiCCParameter(int ccNumber) {
	ofLogNotice("scVST") << "Removing MIDI CC " << ccNumber << " parameter";
	
	if(midiCCParameters.count(ccNumber) == 0) {
		ofLogWarning("scVST") << "MIDI CC " << ccNumber << " not found";
		return;
	}
	
	string paramName = midiCCParameters[ccNumber].displayName;
	
	// Remove main parameter
	if(dynamicMidiCCParameters.count(ccNumber) > 0) {
		try {
			string actualParamName = paramName;
			if(!getParameterGroup().contains(actualParamName)) {
				// Parameter might have been renamed, search for it
				for(int i = 0; i < getParameterGroup().size(); i++) {
					string currentName = getParameterGroup().get(i).getName();
					if(currentName.find("CC" + ofToString(ccNumber)) == 0) {
						actualParamName = currentName;
						break;
					}
				}
			}
			
			if(getParameterGroup().contains(actualParamName)) {
				removeParameter(actualParamName);
				ofLogNotice("scVST") << "Removed main MIDI CC parameter: " << actualParamName;
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error removing MIDI CC parameter: " << e.what();
		}
		dynamicMidiCCParameters.erase(ccNumber);
	}
	
	// Remove stored float parameter
	if(dynamicMidiCCFloatParameters.count(ccNumber) > 0) {
		dynamicMidiCCFloatParameters.erase(ccNumber);
	}
	
	// Remove name editor from inspector
	if(dynamicMidiCCNameParameters.count(ccNumber) > 0) {
		try {
			vector<string> possibleNames = {
				"CC" + ofToString(ccNumber) + "_Name",
				"CC" + ofToString(ccNumber) + "_Name_1",
				"CC" + ofToString(ccNumber) + "_Name_2"
			};
			
			bool removed = false;
			for(const string& possibleName : possibleNames) {
				if(getInspectorParameterGroup().contains(possibleName)) {
					removeInspectorParameter(possibleName);
					ofLogNotice("scVST") << "Removed CC name editor: " << possibleName;
					removed = true;
					break;
				}
			}
			
			if(!removed) {
				ofLogWarning("scVST") << "Could not find CC name editor to remove for CC " << ccNumber;
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error removing CC name editor: " << e.what();
		}
		dynamicMidiCCNameParameters.erase(ccNumber);
	}
	
	// Remove removal button from inspector
	if(dynamicMidiCCRemovalButtons.count(ccNumber) > 0) {
		try {
			vector<string> possibleNames = {
				"Remove CC" + ofToString(ccNumber),
				"Remove CC" + ofToString(ccNumber) + "_1",
				"Remove CC" + ofToString(ccNumber) + "_2"
			};
			
			bool removed = false;
			for(const string& possibleName : possibleNames) {
				if(getInspectorParameterGroup().contains(possibleName)) {
					removeInspectorParameter(possibleName);
					ofLogNotice("scVST") << "Removed CC removal button: " << possibleName;
					removed = true;
					break;
				}
			}
			
			if(!removed) {
				ofLogWarning("scVST") << "Could not find CC removal button to remove for CC " << ccNumber;
			}
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error removing CC removal button: " << e.what();
		}
		dynamicMidiCCRemovalButtons.erase(ccNumber);
	}
	
	// Remove from parameter info map
	midiCCParameters.erase(ccNumber);
	
	ofLogNotice("scVST") << "Finished removing MIDI CC " << ccNumber;
}

void scVST::removeAllMidiCCParameters() {
	ofLogNotice("scVST") << "Removing all MIDI CC parameters";
	
	try {
		// Create a copy of the keys to avoid iterator invalidation
		vector<int> ccNumbers;
		for(auto& ccParam : midiCCParameters) {
			ccNumbers.push_back(ccParam.first);
		}
		
		// Remove each CC parameter individually
		for(int ccNumber : ccNumbers) {
			try {
				removeMidiCCParameter(ccNumber);
			} catch(const std::exception& e) {
				ofLogWarning("scVST") << "Error removing MIDI CC " << ccNumber << ": " << e.what();
			} catch(...) {
				ofLogWarning("scVST") << "Unknown error removing MIDI CC " << ccNumber;
			}
		}
		
		// Force clear all maps as safety measure
		try {
			midiCCParameters.clear();
			dynamicMidiCCParameters.clear();
			dynamicMidiCCFloatParameters.clear();
			dynamicMidiCCNameParameters.clear();
			dynamicMidiCCRemovalButtons.clear();
		} catch(...) {}
		
		ofLogNotice("scVST") << "Finished removing all MIDI CC parameters";
		
	} catch(const std::exception& e) {
		ofLogError("scVST") << "Error in removeAllMidiCCParameters: " << e.what();
	} catch(...) {
		ofLogError("scVST") << "Unknown error in removeAllMidiCCParameters";
	}
}

void scVST::sendMidiCC(int ccNumber, float value) {
	// Safety checks
	if(ccNumber < 1 || ccNumber > 127) {
		ofLogError("scVST") << "Invalid MIDI CC number: " << ccNumber;
		return;
	}
	
	if(activeInstanceTargets.empty()) {
		ofLogWarning("scVST") << "No VST instances available for MIDI CC";
		return;
	}
	
	// Convert float (0.0-1.0) to MIDI value (0-127)
	int midiValue = (int)(ofClamp(value, 0.0f, 1.0f) * 127.0f);
	if(controlAlreadySent(sentMidiCC[ccNumber], midiValue)) return;
	MidiBatch batch(*this);
	
	if(scVSTVerbose()) {
		ofLogVerbose("scVST") << "Sending MIDI CC " << ccNumber << " = " << midiValue
		<< " (float: " << value << ") to all VST instances";
	}
	
	// Send to all instances
	for(const auto& target : activeInstanceTargets) {
		try {
			// Use existing sendMidiToInstance method with CC message (0xB0)
			sendMidiToInstance(target.server, target.synth, midiChannel.get(), 0xB0, ccNumber, midiValue);
		} catch(const std::exception& e) {
			ofLogError("scVST") << "Error sending MIDI CC to synth "
								<< target.synth->nodeID << ": " << e.what();
		}
	}
}

void scVST::addMidiCCNameEditor(int ccNumber, const string& paramName) {
	string nameEditorName = paramName + "_Name";
	string uniqueNameEditorName = nameEditorName;
	int nameEditorCounter = 1;
	while(getInspectorParameterGroup().contains(uniqueNameEditorName)) {
		uniqueNameEditorName = nameEditorName + "_" + ofToString(nameEditorCounter);
		nameEditorCounter++;
	}
	
	auto nameEditor = std::make_shared<ofParameter<string>>();
	nameEditor->set(uniqueNameEditorName, midiCCParameters[ccNumber].displayName);
	
	dynamicMidiCCNameParameters[ccNumber] = nameEditor;
	addInspectorParameter(*nameEditor);
	
	// Set up name change listener
	listeners.push(nameEditor->newListener([this, ccNumber](string &newName) -> void {
		if(this == nullptr) return;
		
		if(!newName.empty() && midiCCParameters.count(ccNumber) > 0) {
			string oldName = midiCCParameters[ccNumber].displayName;
			midiCCParameters[ccNumber].displayName = newName;
			ofLogNotice("scVST") << "Renamed MIDI CC " << ccNumber << " from '" << oldName << "' to '" << newName << "'";
		}
	}));
}

void scVST::addMidiCCRemovalButton(int ccNumber, const string& paramName) {
	string removeButtonName = "Remove " + paramName;
	string uniqueRemoveButtonName = removeButtonName;
	int removeNameCounter = 1;
	while(getInspectorParameterGroup().contains(uniqueRemoveButtonName)) {
		uniqueRemoveButtonName = removeButtonName + "_" + ofToString(removeNameCounter);
		removeNameCounter++;
	}
	
	auto removeButton = std::make_shared<ofParameter<void>>();
	removeButton->set(uniqueRemoveButtonName);
	
	dynamicMidiCCRemovalButtons[ccNumber] = removeButton;
	addInspectorParameter(*removeButton);
	
	listeners.push(removeButton->newListener([this, ccNumber](){
		ofLogNotice("scVST") << "Removing MIDI CC " << ccNumber << " via individual button";
		removeMidiCCParameter(ccNumber);
	}));
}

void scVST::handleVSTMidi(ofxOscMessage& msg) {
	if (msg.getNumArgs() >= 4) {
		int nodeID = msg.getArgAsInt32(0);
		
		// PERFORMANCE: Quick checks without logging
		if (!isMyVSTInstance(nodeID)) return;
		
		int instanceIndex = getInstanceIndexFromNodeID(nodeID);
		if(instanceIndex != 0) return; // Only first instance
		
		int numMidiArgs = msg.getNumArgs() - 2;
		if(numMidiArgs >= 2) {
			// MIDI messages handled here are at most three relevant bytes. Reading
			// them directly avoids a heap allocation for every feedback event.
			uint8_t status = static_cast<uint8_t>(msg.getArgAsFloat(2));
			uint8_t data1 = static_cast<uint8_t>(msg.getArgAsFloat(3));
			uint8_t data2 = numMidiArgs >= 3 ?
				static_cast<uint8_t>(msg.getArgAsFloat(4)) : 0;
			uint8_t statusType = status & 0xF0;
			
			// PERFORMANCE: Skip timing messages early
			if(status >= 0xF8) return;
			
			bool dataChanged = false;
			
			{
				// PERFORMANCE: Try lock to avoid blocking audio thread
				std::unique_lock<std::mutex> lock(midiUpdateMutex, std::try_to_lock);
				if(!lock.owns_lock()) {
					// Skip this MIDI message if we can't get the lock immediately
					return;
				}
				
				if(statusType == 0x90 && numMidiArgs >= 3) {
					// Note On
					uint8_t note = data1 & 0x7F;
					uint8_t velocity = data2 & 0x7F;
					
					if(note < 128) {
						float newValue = (velocity > 0) ? (velocity / 127.0f) : 0.0f;
						if(currentNoteStates[note] != newValue) {
							currentNoteStates[note] = newValue;
							dataChanged = true;
						}
					}
				}
				else if(statusType == 0x80 && numMidiArgs >= 3) {
					// Note Off
					uint8_t note = data1 & 0x7F;
					
					if(note < 128 && currentNoteStates[note] != 0.0f) {
						currentNoteStates[note] = 0.0f;
						dataChanged = true;
					}
				}
				else if(statusType == 0xB0 && numMidiArgs >= 3) {
					// Control Change
					uint8_t ccNumber = data1 & 0x7F;
					uint8_t ccValue = data2 & 0x7F;
					
					if(ccNumber < 128) {
						float newValue = ccValue / 127.0f;
						if(abs(currentCCStates[ccNumber] - newValue) > 0.001f) {
							currentCCStates[ccNumber] = newValue;
							dataChanged = true;
						}
					}
				}
				
				if(dataChanged) {
					midiOutputDirty = true;
				}
			}
		}
	}
}

void scVST::updateMidiOutputs() {
	// PERFORMANCE: Early exit with relaxed memory ordering (no fence needed)
	if(!midiOutputDirty.load(std::memory_order_relaxed)) return;
	
	uint64_t currentTime = ofGetElapsedTimeMillis();
	
	// PERFORMANCE: Limit updates to ~60fps (16ms intervals) to match Oceanode's refresh
	if(currentTime - lastMidiUpdateTime < 16) return;
	
	{
		// PERFORMANCE: Try lock to avoid blocking if another thread is updating
		std::unique_lock<std::mutex> lock(midiUpdateMutex, std::try_to_lock);
		if(!lock.owns_lock()) {
			// Another thread is updating, skip this frame
			return;
		}
		
		if(midiOutputDirty.load(std::memory_order_relaxed)) {
			// OPTIMIZATION: Update both parameters in one batch
			// Use move semantics to avoid deep copy if possible
			noteOut = currentNoteStates;
			ccOut = currentCCStates;
			
			midiOutputDirty.store(false, std::memory_order_relaxed);
			lastMidiUpdateTime = currentTime;
		}
	}
}
