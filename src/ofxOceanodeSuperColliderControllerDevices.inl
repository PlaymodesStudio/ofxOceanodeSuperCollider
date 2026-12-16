//
//  ofxOceanodeSuperColliderControllerDevices.inl
//  ofxOceanodeSuperCollider
//
//  ofxOceanodeSuperColliderController: audio devices, sample rate and the saved configuration.
//  Part of ofxOceanodeSuperColliderController.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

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
        s->setAudioDeviceNames(deviceName, inputDeviceName, inputChannels, outputChannels);
        s->setHardwareSampleRate(selectedSampleRate);
    }

    if(restartServers){
        for(auto s : outputServers) s->prepareForRestart();
        for(auto s : outputServers) s->boot();
    }
}
