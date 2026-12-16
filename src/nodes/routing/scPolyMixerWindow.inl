//
//  scPolyMixerWindow.inl
//  ofxOceanodeSuperCollider
//
//  scPolyMixer: the mixer window and its strip widgets.
//  Part of scPolyMixer.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

void scPolyMixer::drawMixerWindow() {
	float zoom = ofxOceanodeShared::getZoomLevel();
	float w = mixerWindowWidth.get() * zoom;
	float h = mixerWindowHeight.get() * zoom;
	bool open = showMixerWindow.get();
	string title = getWindowId();

	ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_FirstUseEver);
	if(!ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
		ImGui::End();
		if(!open) showMixerWindow = false;
		return;
	}
	if(!open) {
		ImGui::End();
		showMixerWindow = false;
		return;
	}

	ImVec2 avail = ImGui::GetContentRegionAvail();
	if(avail.x < 160.0f * zoom || avail.y < 160.0f * zoom) {
		ImGui::End();
		return;
	}
	const float stripW = 92.0f * zoom;
	const float masterW = 108.0f * zoom;
	const float gap = 10.0f * zoom;
	const float stripH = std::max(1.0f, avail.y);

	drawMixerStrip(-1, masterW, stripH, true);

	ImGui::SameLine(0, gap);
	ImGui::BeginChild("##PolyMixerTracks", ImVec2(0, stripH), false, ImGuiWindowFlags_HorizontalScrollbar);
	for(int i = 0; i < numTracks.get(); i++) {
		ImGui::PushID(i);
		drawMixerStrip(i, stripW, stripH, false);
		ImGui::PopID();
		if(i < numTracks.get() - 1) ImGui::SameLine(0, 6.0f * zoom);
	}
	ImGui::EndChild();
	ImGui::End();
}

void scPolyMixer::drawMixerStrip(int trackIndex, float stripWidth, float stripHeight, bool master) {
	float zoom = ofxOceanodeShared::getZoomLevel();
	stripWidth = std::max(stripWidth, 60.0f * zoom);
	stripHeight = std::max(stripHeight, 160.0f * zoom);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 start = ImGui::GetCursorScreenPos();
	ImVec2 end(start.x + stripWidth, start.y + stripHeight);

	ofColor trackColor(70, 70, 76);
	string label = "MASTER";
	if(!master && trackColorParams.count(trackIndex) > 0) {
		trackColor = trackColorParams[trackIndex]->get();
	}
	if(!master && trackNameParams.count(trackIndex) > 0) {
		label = trackNameParams[trackIndex]->get();
	}

	dl->AddRectFilled(start, end, IM_COL32(24, 24, 28, 255), 5.0f * zoom);
	dl->AddRect(start, end, IM_COL32(70, 70, 78, 220), 5.0f * zoom);

	ImU32 headerColor = master ? IM_COL32(180, 180, 188, 255) : IM_COL32(trackColor.r, trackColor.g, trackColor.b, 255);
	dl->AddRectFilled(start, ImVec2(end.x, start.y + 22.0f * zoom), headerColor, 5.0f * zoom);

	ImGui::SetCursorScreenPos(ImVec2(start.x + 5.0f * zoom, start.y + 3.0f * zoom));
	if(master) {
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(20, 20, 24, 255));
		ImGui::TextUnformatted(label.c_str());
		ImGui::PopStyleColor();
	} else {
		char nameBuffer[96];
		std::strncpy(nameBuffer, label.c_str(), sizeof(nameBuffer) - 1);
		nameBuffer[sizeof(nameBuffer) - 1] = '\0';
		ImGui::SetNextItemWidth(stripWidth - 10.0f * zoom);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
		if(ImGui::InputText("##trackname", nameBuffer, sizeof(nameBuffer))) {
			if(trackNameParams.count(trackIndex) > 0) {
				trackNameParams[trackIndex]->set(string(nameBuffer));
			}
		}
		ImGui::PopStyleColor(2);
	}

	float top = start.y + 32.0f * zoom;
	float bottom = end.y - 12.0f * zoom;
	float availableH = std::max(1.0f, bottom - top);
	float gapY = 8.0f * zoom;
	float buttonH = master ? 0.0f : 22.0f * zoom;
	float labelH = 18.0f * zoom;
	float knobBlockH = master ? 0.0f : 52.0f * zoom;
	float buttonBlockH = master ? 0.0f : buttonH + gapY;
	float vuH = ofClamp(availableH * 0.30f, 48.0f * zoom, 120.0f * zoom);
	float faderH = availableH - vuH - gapY - labelH - knobBlockH - buttonBlockH - (master ? 0.0f : gapY);
	faderH = std::max(44.0f * zoom, faderH);
	float centerX = start.x + stripWidth * 0.5f;

	meterDemand.markShown();
	vector<float> vu = master ? masterVUMeter.get() :
		(vuParameters.count(trackIndex) > 0 ? vuParameters[trackIndex].get() : vector<float>(numChannels.get(), 0.0f));
	ImVec2 vuPos(start.x + 14.0f * zoom, top);
	ImVec2 vuSize(stripWidth - 28.0f * zoom, vuH);
	vuSize.x = std::max(vuSize.x, 8.0f * zoom);
	vuSize.y = std::max(vuSize.y, 8.0f * zoom);
	drawMixerVUMeter(trackIndex, vu, vuPos, vuSize, master);

	float faderTop = vuPos.y + vuH + gapY;
	float level = 1.0f;
	if(master) {
		auto levels = masterLevel.get();
		level = levels.empty() ? 1.0f : levels[0];
	} else if(trackLevelParams.count(trackIndex) > 0) {
		auto levels = trackLevelParams[trackIndex]->get();
		level = levels.empty() ? 0.5f : levels[0];
	}

	ImGui::SetCursorScreenPos(ImVec2(centerX - 18.0f * zoom, faderTop));
	ImGui::PushID(master ? 90000 : trackIndex);
	if(ImGui::VSliderFloat("##vol", ImVec2(36.0f * zoom, faderH), &level, 0.0f, 2.0f, "")) {
		level = ofClamp(level, 0.0f, 2.0f);
		if(master) {
			masterLevel.set(vector<float>(1, level));
		} else if(trackLevelParams.count(trackIndex) > 0) {
			trackLevelParams[trackIndex]->set(vector<float>(1, level));
		}
	}
	{
		const std::string levelKey = master ? masterLevel.getEscapedName()
			: (trackLevelParams.count(trackIndex) && trackLevelParams[trackIndex] ? trackLevelParams[trackIndex]->getEscapedName() : std::string());
		if(!levelKey.empty()) timeline.nodeParameterMenu(levelKey, master ? "Master level" : "Level");
	}
	ImGui::PopID();

	char dbText[32];
	snprintf(dbText, sizeof(dbText), "%.1fdB", ampToDb(level));
	ImVec2 textSize = ImGui::CalcTextSize(dbText);
	float labelY = faderTop + faderH + 4.0f * zoom;
	dl->AddText(ImVec2(centerX - textSize.x * 0.5f, labelY), IM_COL32(210, 210, 215, 255), dbText);

	if(!master) {
		float pan = trackBalanceParams.count(trackIndex) > 0 ? trackBalanceParams[trackIndex]->get() : 0.0f;
		float panY = labelY + labelH + 2.0f * zoom;
		ImGui::SetCursorScreenPos(ImVec2(centerX - 22.0f * zoom, panY));
		if(drawPanKnob("##pan", pan, 20.0f * zoom) && trackBalanceParams.count(trackIndex) > 0) {
			trackBalanceParams[trackIndex]->set(ofClamp(pan, -1.0f, 1.0f));
		}

		float buttonY = panY + knobBlockH + 2.0f * zoom;
		float btnW = (stripWidth - 16.0f * zoom) * 0.5f;
		bool muted = trackMuteParams.count(trackIndex) > 0 && trackMuteParams[trackIndex]->get();
		bool soloed = trackSoloParams.count(trackIndex) > 0 && trackSoloParams[trackIndex]->get();

		ImGui::SetCursorScreenPos(ImVec2(start.x + 5.0f * zoom, buttonY));
		ImGui::PushStyleColor(ImGuiCol_Button, muted ? ImVec4(0.75f, 0.16f, 0.16f, 1.0f) : ImVec4(0.22f, 0.22f, 0.25f, 1.0f));
		if(ImGui::Button("M", ImVec2(btnW, buttonH)) && trackMuteParams.count(trackIndex) > 0) {
			trackMuteParams[trackIndex]->set(!muted);
		}
		ImGui::PopStyleColor();
		ImGui::SameLine(0, 4.0f * zoom);
		ImGui::PushStyleColor(ImGuiCol_Button, soloed ? ImVec4(0.82f, 0.72f, 0.18f, 1.0f) : ImVec4(0.22f, 0.22f, 0.25f, 1.0f));
		if(ImGui::Button("S", ImVec2(btnW, buttonH)) && trackSoloParams.count(trackIndex) > 0) {
			trackSoloParams[trackIndex]->set(!soloed);
		}
		ImGui::PopStyleColor();
	}

	ImGui::SetCursorScreenPos(start);
	ImGui::Dummy(ImVec2(stripWidth, stripHeight));
}

void scPolyMixer::drawMixerVUMeter(int trackIndex, const vector<float>& vuLevels, ImVec2 pos, ImVec2 size, bool master) {
	size.x = std::max(size.x, 1.0f);
	size.y = std::max(size.y, 1.0f);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	int channels = std::max(1, (int)vuLevels.size());
	float gap = 2.0f;
	float channelW = (size.x - gap * (channels - 1)) / channels;

	ImGui::SetCursorScreenPos(pos);
	ImGui::InvisibleButton(master ? "##mastervumix" : "##trackvumix", size);
	if(ImGui::IsItemClicked()) {
		resetMixerPeaks(trackIndex, master);
	}

	if(master && (masterPeakLevels.size() != channels || masterPeakDecayTimers.size() != channels)) {
		masterPeakLevels.assign(channels, -60.0f);
		masterPeakDecayTimers.assign(channels, 0.0f);
	}
	if(!master && (trackPeakLevels.count(trackIndex) == 0 || trackPeakLevels[trackIndex].size() != channels)) {
		trackPeakLevels[trackIndex].assign(channels, -60.0f);
		trackPeakDecayTimers[trackIndex].assign(channels, 0.0f);
	}

	dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(12, 12, 14, 255), 3.0f);
	dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(62, 62, 68, 255), 3.0f);

	for(int ch = 0; ch < channels; ch++) {
		float amp = ofClamp(ch < (int)vuLevels.size() ? vuLevels[ch] : 0.0f, 0.0f, 2.0f);
		float db = ampToDb(amp);
		vector<float>& peaks = master ? masterPeakLevels : trackPeakLevels[trackIndex];
		vector<float>& timers = master ? masterPeakDecayTimers : trackPeakDecayTimers[trackIndex];

		if(db > peaks[ch]) {
			peaks[ch] = db;
			timers[ch] = 1000.0f;
		} else {
			timers[ch] -= 16.67f;
			if(timers[ch] <= 0.0f) {
				float releaseCoeff = 1.0f - expf(-1000.0f / (std::max(masterVURelease.get(), 1.0f) * 60.0f));
				peaks[ch] = ofClamp(peaks[ch] - releaseCoeff * 0.5f, -60.0f, 6.0f);
			}
		}

		float x0 = pos.x + ch * (channelW + gap);
		ImVec2 c0(x0, pos.y);
		ImVec2 c1(x0 + channelW, pos.y + size.y);
		dl->AddRectFilled(c0, c1, IM_COL32(24, 24, 27, 255), 2.0f);

		float meterPos = dbToVUPosition(db, -60.0f, 6.0f);
		float meterH = size.y * meterPos;
		if(meterH > 0.5f) {
			dl->AddRectFilled(ImVec2(c0.x, c1.y - meterH), c1, getVUMeterColorDB(db), 2.0f);
		}

		float peakPos = dbToVUPosition(peaks[ch], -60.0f, 6.0f);
		if(peakPos > 0.01f) {
			float peakY = c1.y - size.y * peakPos;
			dl->AddLine(ImVec2(c0.x, peakY), ImVec2(c1.x, peakY), getVUMeterColorDB(peaks[ch]), master ? 2.0f : 1.5f);
		}

		float zeroY = c1.y - size.y * dbToVUPosition(0.0f, -60.0f, 6.0f);
		dl->AddLine(ImVec2(c0.x, zeroY), ImVec2(c1.x, zeroY), IM_COL32(235, 235, 240, 150), 1.0f);
	}
}

bool scPolyMixer::drawPanKnob(const char* id, float& value, float radius) {
	radius = std::max(radius, 4.0f);
	ImVec2 pos = ImGui::GetCursorScreenPos();
	ImVec2 size(radius * 2.0f, radius * 2.0f + ImGui::GetTextLineHeight());
	ImGui::InvisibleButton(id, size);
	bool changed = false;
	if(ImGui::IsItemActive()) {
		value = ofClamp(value + ImGui::GetIO().MouseDelta.x * 0.01f - ImGui::GetIO().MouseDelta.y * 0.01f, -1.0f, 1.0f);
		changed = true;
	}
	if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
		value = 0.0f;
		changed = true;
	}

	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 center(pos.x + radius, pos.y + radius);
	dl->AddCircleFilled(center, radius, IM_COL32(38, 38, 43, 255), 32);
	dl->AddCircle(center, radius, IM_COL32(120, 120, 130, 255), 32, 1.5f);

	float angle = ofMap(value, -1.0f, 1.0f, -2.35f, 2.35f, true) - HALF_PI;
	ImVec2 indicator(center.x + cosf(angle) * radius * 0.72f, center.y + sinf(angle) * radius * 0.72f);
	dl->AddLine(center, indicator, IM_COL32(235, 235, 240, 255), 2.0f);

	const char* panText = value < -0.02f ? "L" : (value > 0.02f ? "R" : "C");
	ImVec2 textSize = ImGui::CalcTextSize(panText);
	dl->AddText(ImVec2(center.x - textSize.x * 0.5f, pos.y + radius * 2.0f + 1.0f), IM_COL32(205, 205, 210, 255), panText);
	return changed;
}

void scPolyMixer::resetMixerPeaks(int trackIndex, bool master) {
	if(master) {
		masterPeakLevels.assign(std::max(1, numChannels.get()), -60.0f);
		masterPeakDecayTimers.assign(std::max(1, numChannels.get()), 0.0f);
		return;
	}
	trackPeakLevels[trackIndex].assign(std::max(1, numChannels.get()), -60.0f);
	trackPeakDecayTimers[trackIndex].assign(std::max(1, numChannels.get()), 0.0f);
}

void scPolyMixer::drawCompactTrackWidget(int trackIndex) {
	float zoom = ofxOceanodeShared::getZoomLevel();

	// CRITICAL: Don't render if we're in the middle of updating tracks
	if(isUpdatingTracks) {
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}

	// Safety checks - return early if data not ready
	if (trackIndex < 0 || trackIndex >= numTracks.get()) {
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}

	if (vuParameters.count(trackIndex) == 0) {
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}

	if (trackMuteParams.count(trackIndex) == 0 || trackSoloParams.count(trackIndex) == 0) {
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}

	// CRITICAL: Check if peak tracking arrays exist and have correct size
	if(trackPeakLevels.count(trackIndex) == 0 ||
	   trackPeakLevels[trackIndex].size() != numChannels.get()) {
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}

	if(trackPeakDecayTimers.count(trackIndex) == 0 ||
	   trackPeakDecayTimers[trackIndex].size() != numChannels.get()) {
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}
	
	// NEW: Check if VU drawing is enabled
	if (!drawVU.get()) {
		// Only draw mute/solo buttons without VU meter
		ImVec2 cursorPos = ImGui::GetCursorScreenPos();
		const float buttonHeight = 16.0f * zoom;
		const float buttonWidth = 115.0f * zoom;
		const float spacing = 5.0f * zoom;

		ImGui::SetCursorScreenPos(cursorPos);

		bool isMuted = trackMuteParams[trackIndex]->get();
		bool isSoloed = trackSoloParams[trackIndex]->get();

		// Mute button
		ImGui::PushID(trackIndex * 1000 + 1);
		ImVec4 muteColor = isMuted ? ImVec4(0.8f, 0.2f, 0.2f, 1.0f) : ImVec4(0.3f, 0.3f, 0.3f, 1.0f);
		ImVec4 muteHover = isMuted ? ImVec4(0.9f, 0.3f, 0.3f, 1.0f) : ImVec4(0.4f, 0.4f, 0.4f, 1.0f);
		ImVec4 muteActive = isMuted ? ImVec4(0.7f, 0.1f, 0.1f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
		ImGui::PushStyleColor(ImGuiCol_Button, muteColor);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, muteHover);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, muteActive);
		if (ImGui::Button("MUTE", ImVec2(buttonWidth, buttonHeight))) {
			trackMuteParams[trackIndex]->set(!isMuted);
		}
		ImGui::PopStyleColor(3);
		ImGui::PopID();

		// Solo button
		ImGui::SameLine(0, spacing);
		ImGui::PushID(trackIndex * 1000 + 2);
		ImVec4 soloColor = isSoloed ? ImVec4(0.8f, 0.8f, 0.2f, 1.0f) : ImVec4(0.3f, 0.3f, 0.3f, 1.0f);
		ImVec4 soloHover = isSoloed ? ImVec4(0.9f, 0.9f, 0.3f, 1.0f) : ImVec4(0.4f, 0.4f, 0.4f, 1.0f);
		ImVec4 soloActive = isSoloed ? ImVec4(0.7f, 0.7f, 0.1f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
		ImGui::PushStyleColor(ImGuiCol_Button, soloColor);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, soloHover);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, soloActive);
		if (ImGui::Button("SOLO", ImVec2(buttonWidth, buttonHeight))) {
			trackSoloParams[trackIndex]->set(!isSoloed);
		}
		ImGui::PopStyleColor(3);
		ImGui::PopID();

		ImGui::SetCursorScreenPos(ImVec2(cursorPos.x, cursorPos.y + buttonHeight + spacing));
		ImGui::Dummy(ImVec2(240.0f * zoom, 2.0f));
		return;
	}
	
	// === FULL WIDGET WITH VU METER ===

	ImDrawList* drawList = ImGui::GetWindowDrawList();
	ImVec2 cursorPos = ImGui::GetCursorScreenPos();

	// Get VU meter data
	meterDemand.markShown();
	const vector<float>& vuLevels = vuParameters[trackIndex].get();
	int numChans = vuLevels.size();

	// Widget dimensions - compact design with vertical channel stacking
	const float widgetWidth = 240.0f * zoom;
	const float totalVUHeight = trackVUHeight.get() * zoom;
	const float channelHeight = totalVUHeight / numChans;
	const float vuHeight = totalVUHeight;
	const float buttonHeight = 16.0f * zoom;
	const float buttonWidth = 115.0f * zoom;
	const float spacing = 5.0f * zoom;
	const float totalHeight = vuHeight + spacing + buttonHeight + spacing;
	
	// === MULTICHANNEL VU METER (VERTICAL STACK) ===
	ImVec2 vuStart = cursorPos;
	ImVec2 vuEnd = ImVec2(vuStart.x + widgetWidth, vuStart.y + vuHeight);
	
	// Background for entire VU meter area
	drawList->AddRectFilled(vuStart, vuEnd, IM_COL32(20, 20, 20, 255));
	drawList->AddRect(vuStart, vuEnd, IM_COL32(80, 80, 80, 255), 0.0f, 0, 1.0f);
	
	// Peak line tracking coefficients. They depend only on the two settings,
	// not on the channel, so they are worked out once per meter rather than
	// once per channel (two expf calls each, every frame).
	float attackMs = masterVUAttack.get();
	float releaseMs = masterVURelease.get();
	float attackCoeff = 1.0f - expf(-1000.0f / (attackMs * 60.0f));
	float releaseCoeff = 1.0f - expf(-1000.0f / (releaseMs * 60.0f));

	// Draw each channel as a horizontal bar stacked vertically
	for (int ch = 0; ch < numChans; ch++) {
		float ampLevel = ofClamp(vuLevels[ch], 0.0f, 2.0f);
		float dbLevel = ampToDb(ampLevel);
		
		float channelY = vuStart.y + (ch * channelHeight);
		ImVec2 channelStart = ImVec2(vuStart.x, channelY);
		ImVec2 channelEnd   = ImVec2(vuStart.x + widgetWidth, channelY + channelHeight);
		
		drawList->AddRectFilled(channelStart, channelEnd, IM_COL32(30, 30, 30, 255));
		
		// Peak line tracking (coefficients computed above the loop)
		// CRITICAL: Extra bounds check before accessing array
		if (ch < trackPeakLevels[trackIndex].size() &&
			ch < trackPeakDecayTimers[trackIndex].size()) {
			
			if (dbLevel > trackPeakLevels[trackIndex][ch]) {
				trackPeakLevels[trackIndex][ch] = dbLevel;
				trackPeakDecayTimers[trackIndex][ch] = 1000.0f;
			} else {
				trackPeakDecayTimers[trackIndex][ch] -= 16.67f;
				if (trackPeakDecayTimers[trackIndex][ch] <= 0) {
					trackPeakLevels[trackIndex][ch] -= releaseCoeff * 0.5f;
					trackPeakLevels[trackIndex][ch] = ofClamp(trackPeakLevels[trackIndex][ch], -60.0f, 6.0f);
				}
			}
			
			// Draw the actual level meter
			if (dbLevel > -60.0f) {
				float meterPosition = dbToVUPosition(dbLevel, -60.0f, 6.0f);
				float meterWidth = (widgetWidth - 2) * meterPosition;
				ImVec2 meterEnd = ImVec2(channelStart.x + meterWidth, channelEnd.y);
				
				ImU32 meterColor = getVUMeterColorDB(dbLevel);
				drawList->AddRectFilled(channelStart, meterEnd, meterColor);
			}
			
			// Draw peak line
			float peakPosition = dbToVUPosition(trackPeakLevels[trackIndex][ch], -60.0f, 6.0f);
			if (peakPosition > 0.01f) {
				float peakX = channelStart.x + (widgetWidth - 2) * peakPosition;
				ImU32 peakColor = getVUMeterColorDB(trackPeakLevels[trackIndex][ch]);
				drawList->AddLine(
					ImVec2(peakX, channelStart.y),
					ImVec2(peakX, channelEnd.y),
					peakColor,
					2.0f
				);
			}
			
			// Draw 0dB reference line
			float zeroDbPosition = dbToVUPosition(0.0f, -60.0f, 6.0f);
			if (zeroDbPosition > 0.01f && zeroDbPosition < 0.99f) {
				float zeroDbX = channelStart.x + (widgetWidth - 2) * zeroDbPosition;
				drawList->AddLine(
					ImVec2(zeroDbX, channelStart.y),
					ImVec2(zeroDbX, channelEnd.y),
					IM_COL32(255, 255, 255, 180),
					1.0f
				);
			}
		}
	}
	
	// === MUTE & SOLO BUTTONS ===
	ImVec2 buttonsStart = ImVec2(cursorPos.x, cursorPos.y + vuHeight + spacing);
	ImGui::SetCursorScreenPos(buttonsStart);
	
	bool isMuted = trackMuteParams[trackIndex]->get();
	bool isSoloed = trackSoloParams[trackIndex]->get();
	
	// Mute button
	ImGui::PushID(trackIndex * 1000 + 1);
	ImVec4 muteColor = isMuted ? ImVec4(0.8f, 0.2f, 0.2f, 1.0f) : ImVec4(0.3f, 0.3f, 0.3f, 1.0f);
	ImVec4 muteHover = isMuted ? ImVec4(0.9f, 0.3f, 0.3f, 1.0f) : ImVec4(0.4f, 0.4f, 0.4f, 1.0f);
	ImVec4 muteActive = isMuted ? ImVec4(0.7f, 0.1f, 0.1f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_Button, muteColor);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, muteHover);
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, muteActive);
	if (ImGui::Button("MUTE", ImVec2(buttonWidth, buttonHeight))) {
		trackMuteParams[trackIndex]->set(!isMuted);
	}
	ImGui::PopStyleColor(3);
	ImGui::PopID();
	
	// Solo button
	ImGui::SameLine(0, spacing);
	ImGui::PushID(trackIndex * 1000 + 2);
	ImVec4 soloColor = isSoloed ? ImVec4(0.8f, 0.8f, 0.2f, 1.0f) : ImVec4(0.3f, 0.3f, 0.3f, 1.0f);
	ImVec4 soloHover = isSoloed ? ImVec4(0.9f, 0.9f, 0.3f, 1.0f) : ImVec4(0.4f, 0.4f, 0.4f, 1.0f);
	ImVec4 soloActive = isSoloed ? ImVec4(0.7f, 0.7f, 0.1f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_Button, soloColor);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, soloHover);
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, soloActive);
	if (ImGui::Button("SOLO", ImVec2(buttonWidth, buttonHeight))) {
		trackSoloParams[trackIndex]->set(!isSoloed);
	}
	ImGui::PopStyleColor(3);
	ImGui::PopID();
	
	ImGui::SetCursorScreenPos(ImVec2(cursorPos.x, cursorPos.y + totalHeight));
	ImGui::Dummy(ImVec2(widgetWidth, 2.0f * zoom));
}

void scPolyMixer::drawMasterVUWidget() {
	float zoom = ofxOceanodeShared::getZoomLevel();

	// NEW: Check if VU drawing is enabled
	if (!drawVU.get()) {
		ImVec2 cursorPos = ImGui::GetCursorScreenPos();
		ImGui::SetCursorScreenPos(cursorPos);
		ImGui::Dummy(ImVec2(240.0f * zoom, 4.0f * zoom));
		return;
	}

	// === FULL MASTER VU WIDGET ===

	ImDrawList* drawList = ImGui::GetWindowDrawList();
	ImVec2 cursorPos = ImGui::GetCursorScreenPos();

	// Get master VU meter data
	meterDemand.markShown();
	const vector<float>& masterVULevels = masterVUMeter.get();
	int numChans = masterVULevels.size();

	// Master VU widget dimensions - bigger than track widgets
	const float widgetWidth = 240.0f * zoom;
	const float totalVUHeight = masterVUHeight.get() * zoom;
	const float channelHeight = (totalVUHeight / numChans);
	const float vuHeight = totalVUHeight;
	const float spacing = 2.0f * zoom;
	const float totalHeight = spacing + vuHeight + spacing;
	
	// === MASTER VU METER (VERTICAL STACK) ===
	ImVec2 vuStart = ImVec2(cursorPos.x, cursorPos.y + spacing);
	ImVec2 vuEnd = ImVec2(vuStart.x + widgetWidth, vuStart.y + vuHeight);
	
	// Background for entire VU meter area
	drawList->AddRectFilled(vuStart, vuEnd, IM_COL32(15, 15, 15, 255));
	drawList->AddRect(vuStart, vuEnd, IM_COL32(100, 100, 100, 255), 0.0f, 0, 2.0f);
	
	// Initialize master peak tracking if needed
	if (masterPeakLevels.size() != numChans) {
		masterPeakLevels.resize(numChans, -60.0f);
		masterPeakDecayTimers.resize(numChans, 0.0f);
	}
	
	// Draw each channel as a horizontal bar stacked vertically
	for (int ch = 0; ch < numChans; ch++) {
		float ampLevel = ofClamp(masterVULevels[ch], 0.0f, 2.0f); // Allow up to +6dB
		float dbLevel = ampToDb(ampLevel);
		
		// Calculate position for this channel
		float channelY = vuStart.y + (ch * channelHeight);
		ImVec2 channelStart = ImVec2(vuStart.x, channelY);
		ImVec2 channelEnd   = ImVec2(vuStart.x + widgetWidth, channelY + channelHeight);
		
		// Draw channel background (darker than track VUs)
		drawList->AddRectFilled(channelStart, channelEnd, IM_COL32(25, 25, 25, 255));
		
		// Update master peak tracking using configurable attack/release timing
		// Master VU meter data comes from summed track levels (already processed by SuperCollider)
		float masterAttackMs = masterVUAttack.get();
		float masterReleaseMs = masterVURelease.get();
		
		// Calculate coefficients based on master VU timing controls
		float masterAttackCoeff = 1.0f - expf(-1000.0f / (masterAttackMs * 60.0f));
		float masterReleaseCoeff = 1.0f - expf(-1000.0f / (masterReleaseMs * 60.0f));
		
		if (dbLevel > masterPeakLevels[ch]) {
			masterPeakLevels[ch] = dbLevel;
			masterPeakDecayTimers[ch] = masterReleaseMs * 5.0f; // Hold peak for 5x release time
		} else {
			masterPeakDecayTimers[ch] -= 16.67f; // ~60fps
			if (masterPeakDecayTimers[ch] <= 0) {
				masterPeakLevels[ch] -= masterReleaseCoeff * 0.5f; // Use configurable release
				masterPeakLevels[ch] = ofClamp(masterPeakLevels[ch], -60.0f, 6.0f);
			}
		}
		
		// Draw the actual level meter for this channel (dB-based)
		float meterPosition = 0.0f;
		if (dbLevel > -60.0f) {
			meterPosition = dbToVUPosition(dbLevel, -60.0f, 6.0f);
			float meterWidth = (widgetWidth - 4) * meterPosition;
			ImVec2 meterEnd = ImVec2(channelStart.x + meterWidth, channelEnd.y);
			
			// Master VU uses more intense colors based on dB
			ImU32 meterColor = getVUMeterColorDB(dbLevel);
			
			drawList->AddRectFilled(channelStart, meterEnd, meterColor);
		}
		
		// Draw master peak line (thicker than track peaks)
		float peakPosition = dbToVUPosition(masterPeakLevels[ch], -60.0f, 6.0f);
		if (peakPosition > 0.01f) {
			float peakX = channelStart.x + (widgetWidth - 4) * peakPosition;
			ImU32 peakColor = getVUMeterColorDB(masterPeakLevels[ch]);
			drawList->AddLine(
				ImVec2(peakX, channelStart.y),
				ImVec2(peakX, channelEnd.y),
				peakColor,
				3.0f // Thicker line for master
			);
		}
		
		// Draw 0dB reference line (permanent visual indicator) - more prominent for master
		float zeroDbPosition = dbToVUPosition(0.0f, -60.0f, 6.0f);
		if (zeroDbPosition > 0.01f && zeroDbPosition < 0.99f) {
			float zeroDbX = channelStart.x + (widgetWidth - 4) * zeroDbPosition;
			drawList->AddLine(
				ImVec2(zeroDbX, channelStart.y),
				ImVec2(zeroDbX, channelEnd.y),
				IM_COL32(255, 255, 255, 220), // Brighter white line for master 0dB reference
				1.5f // Slightly thicker for master
			);
		}
	}
	
	// Add some spacing after the master widget
	ImGui::SetCursorScreenPos(ImVec2(cursorPos.x, cursorPos.y + totalHeight));
	ImGui::Dummy(ImVec2(widgetWidth, 4.0f * zoom)); // Spacing for next widget
}
