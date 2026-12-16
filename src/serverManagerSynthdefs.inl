//
//  serverManagerSynthdefs.inl
//  ofxOceanodeSuperCollider
//
//  serverManager: which SynthDefs are on the server (require, load, free, reload, preset preload).
//  Part of serverManager.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

bool serverManager::isInsideSynthdefRoot(const std::string& folder){
    const std::string root = ofFilePath::addTrailingSlash(ofToDataPath(SYNTHDEF_DIRECTORY, true));
    return ofFilePath::addTrailingSlash(folder).rfind(root, 0) == 0;
}

void serverManager::requireSynthdefFolder(const std::string& requested){
    const std::string folder = synthdefFolderKey(requested);
    if(folder.empty()) return;
    if(loadsUsedOnly() && !requiringForGraph){
        // A Box's setup() asks every server; this one loads the folder when
        // the Box enters a graph here (recomputeGraph), if it ever does
        const std::string defaults = synthdefFolderKey(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true)) + "/";
        if(folder.rfind(defaults, 0) == 0){
            const std::string name = folder.substr(defaults.size(), folder.find('/', defaults.size()) - defaults.size());
            if(scLazyDefaults::lazy().count(name)) return;
        }
    }
    // Still held back with its bank: loaded now like any other (below)
    deferredPreloadFolders.erase(folder);
    if(requiredSynthdefFolders.count(folder)){
        // Preloaded with its bank but maybe not read yet: a /sync after it,
        // which the graph waits for, answers once it is in. Asked once:
        // recomputeGraph() calls this for every node on every frame it waits.
        if(server != nullptr && initialized && preloadingFolders.erase(folder)){
            server->requestNRTSync();
            requestSynthdefSync();
        }
        return;
    }
    requiredSynthdefFolders.insert(folder);
    cancelSynthdefFrees(folder);   // on its way out: stays
    // Loaded by loadDefs() at boot, or already loaded with everything else
    // when the folder is inside the data folder and nothing is deferred to
    // preset load. A folder outside it (the addon's own compiled SynthDefs
    // during development) is never part of that scan.
    if(!preferences.loadOnPreset && isInsideSynthdefRoot(folder)) return;
    if(server == nullptr || !initialized){
        // Booting: loadDefs() may already have run; loaded on initialization
        foldersRequiredDuringInit.insert(folder);
        return;
    }
    ofxOscMessage m;
    m.setAddress("/d_loadDir");
    m.addStringArg(folder);
    server->sendMsg(m);
    // /synced arrives once every earlier asynchronous command has completed
    server->requestNRTSync();
    requestSynthdefSync();
}

void serverManager::requireLazyDefaultsFor(const std::string& nodeName){
    if(!loadsUsedOnly()) return;
    const auto& names = scLazyDefaults::foldersFor(nodeName);
    if(names.empty()) return;
    const std::string defaults = ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true);
    for(const auto& name : names) requireSynthdefFolder(defaults + "/" + name);
}

void serverManager::sendSynthdefLoad(const std::string& path){
    if(server == nullptr) return;
    const bool file = ofFilePath::getFileExt(path) == "scsyndef";
    if(file ? !ofFile::doesFileExist(path, false) : !ofDirectory::doesDirectoryExist(path, false)) return;
    ofxOscMessage m;
    m.setAddress(file ? "/d_load" : "/d_loadDir");
    m.addStringArg(path);
    server->sendMsg(m);
    stampSynthdefs(path);   // what the server has: reloadDefs() sends what differs
}

bool serverManager::isSynthdefFileRequired(const std::string& requested) const {
    if(!loadsUsedOnly()) return true;   // its folder, or everything, is loaded
    const std::string file = synthdefFolderKey(requested);
    if(requiredSynthdefFiles.count(file)) return true;
    return requiredSynthdefFolders.count(synthdefFolderKey(ofFilePath::getEnclosingDirectory(file, false))) > 0;
}

void serverManager::requireSynthdefFile(const std::string& requested){
    const std::string file = synthdefFolderKey(requested);
    if(file.empty()) return;
    if(!loadsUsedOnly()){
        requireSynthdefFolder(ofFilePath::getEnclosingDirectory(file, false));
        return;
    }
    const std::string folder = synthdefFolderKey(ofFilePath::getEnclosingDirectory(file, false));
    if(requiredSynthdefFolders.count(folder)){
        requireSynthdefFolder(folder);   // maybe still being preloaded: asks for its /sync
        return;
    }
    if(!requiredSynthdefFiles.insert(file).second) return;
    cancelSynthdefFrees(file);
    if(server == nullptr || !initialized){
        foldersRequiredDuringInit.insert(file);
        return;
    }
    sendSynthdefLoad(file);
    server->requestNRTSync();
    requestSynthdefSync();
}

// scsynth logged "SynthDef <name> not found" for a /s_new (scStart): a node
// made a synth of a SynthDef nobody had asked for (missing from
// scLazyDefaults.h, or made before its folder was read). What is missing is
// loaded and, once the server has it, the graph is built again
// (rebuildGraphAfterMissingSynthdef): the node plays without anyone looking
// at the log. Once per SynthDef and server boot.
void serverManager::synthdefNotFound(const std::string& name){
    if(name.empty()) return;
    // Rebuilt SynthDefs are off the server for a moment while they are
    // exchanged (reloadDefs): the graph is built again once they are back
    if(synthdefReloading){ rebuildAfterSynthdefLoad = true; return; }
    if(!reportedMissingSynthdefs.insert(name).second) return;
    if(!preferences.loadOnPreset || server == nullptr || !initialized) return;
    const auto found = scSynthdefIndex::find(name + ".scsyndef");
    if(found.empty()){
        ofLogWarning("serverManager") << "SynthDef " << name << " is not on the server and no installed build has that name";
        return;
    }
    const std::string folder = synthdefFolderKey(found.string());
    const std::string file = synthdefFolderKey((found / (name + ".scsyndef")).string());
    const std::string defaults = synthdefFolderKey(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true));
    const bool inDefaults = folder.rfind(defaults, 0) == 0;
    const bool asked = requiredSynthdefFolders.count(folder) || requiredSynthdefFiles.count(file);
    ofLogWarning("serverManager") << "SynthDef " << name << " was not on the server when a synth of it was made"
        << (asked ? " (it was still being read)" : " (nothing had asked for it" + std::string(inDefaults ? ": its node is missing from scLazyDefaults.h" : "") + ")")
        << ". Loading it and building the graph again.";
    if(!asked){
        // A Box's folder as a whole; one build of a generic SynthDef
        requiringForGraph = true;
        if(inDefaults || !loadsUsedOnly()) requireSynthdefFolder(folder);
        else requireSynthdefFile(file);
        requiringForGraph = false;
    }
    if(synthdefSyncID < 0){ server->requestNRTSync(); requestSynthdefSync(); }
    rebuildAfterSynthdefLoad = true;
}

void serverManager::rebuildGraphAfterMissingSynthdef(){
    if(unnamedSynthdefMissing){
        unnamedSynthdefMissing = false;
        if(loadsUsedOnly() && !everythingRequired && server != nullptr && initialized){
            everythingRequired = true;
            ofLogWarning("serverManager") << "A SynthDef was not on the server: loading every Box folder and the folders of the nodes in use, and building the graph again";
            const std::string defaults = ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true);
            requiringForGraph = true;
            for(const auto& name : scLazyDefaults::lazy()) requireSynthdefFolder(defaults + "/" + name);
            for(auto* node : nodesList) if(node != nullptr) requireSynthdefFolder(node->requiredSynthdefFolder());
            requiringForGraph = false;
            if(synthdefSyncID < 0){ server->requestNRTSync(); requestSynthdefSync(); }
            rebuildAfterSynthdefLoad = true;
        }
    }
    if(!rebuildAfterSynthdefLoad) return;
    if(server == nullptr || !initialized){ rebuildAfterSynthdefLoad = false; return; }
    // Not before the server has read it, and not in the middle of a load
    if(synthdefReloading || waitingForSynthdefs() || recomputePending || mixerGraphSyncID >= 0) return;
    if(ofxOceanodeShared::isPresetLoading() || server->isNRTCapturing()) return;
    rebuildAfterSynthdefLoad = false;
    if(++missingSynthdefRebuilds > 8){
        ofLogError("serverManager") << "SynthDefs keep missing after " << (missingSynthdefRebuilds - 1)
            << " rebuilds: the graph is left as it is. Turn off Load Only Used SynthDefs and restart the server.";
        return;
    }
    ofLogNotice("serverManager") << "Building the graph again with the SynthDefs that were missing";
    teardownGraphForPresetLoad(false);
    requestRecomputeGraph();
}

void serverManager::cancelSynthdefFrees(const std::string& origin){
    if(synthdefsToFree.empty()) return;
    // A folder asked for again also keeps the single builds inside it
    const std::string inside = origin + "/";
    synthdefsToFree.erase(std::remove_if(synthdefsToFree.begin(), synthdefsToFree.end(),
        [&](const std::pair<std::string, std::string>& entry){
            return entry.second == origin || entry.second.rfind(inside, 0) == 0;
        }), synthdefsToFree.end());
}

void serverManager::sweepUnusedSynthdefs(){
    if(!sweepPending) return;
    if(!loadsUsedOnly() || server == nullptr || !initialized){ sweepPending = false; return; }
    // Once the preset's graph is up and nothing is being loaded or rebuilt
    if(recomputePending || synthdefSyncID >= 0 || mixerGraphSyncID >= 0 || preloadSyncID >= 0 || rebuildAfterSynthdefLoad){
        sweepNotBeforeMs = std::max<uint64_t>(sweepNotBeforeMs, ofGetElapsedTimeMillis() + 2000);
        return;
    }
    if(ofxOceanodeShared::isPresetLoading() || server->isNRTCapturing()) return;
    if(!graphBuiltSinceSweepAsked || ofGetElapsedTimeMillis() < sweepNotBeforeMs) return;
    sweepPending = false;

    // What the nodes of the graph ask for, as recomputeGraph() asks
    const std::string defaults = synthdefFolderKey(ofToDataPath(std::string(SYNTHDEF_DIRECTORY) + "/Defaults", true));
    std::set<std::string> files, folders;
    for(auto* node : nodesList){
        if(node == nullptr) continue;
        for(const auto& file : node->requiredSynthdefFiles()) files.insert(synthdefFolderKey(file));
        folders.insert(synthdefFolderKey(node->requiredSynthdefFolder()));
        for(const auto& name : scLazyDefaults::foldersFor(node->nodeName())) folders.insert(defaults + "/" + name);
    }

    int count = 0;
    for(auto it = requiredSynthdefFiles.begin(); it != requiredSynthdefFiles.end();){
        if(files.count(*it)){ ++it; continue; }
        synthdefsToFree.emplace_back(ofFilePath::getBaseName(*it), *it);
        count++;
        it = requiredSynthdefFiles.erase(it);
    }
    // Of the folders only the Box folders of Defaults: a node that needs one
    // again asks for it when it enters a graph, which waits. Other folders
    // (a Box's effects elsewhere, a preloaded bank) were asked for by their
    // nodes' setup() and nothing here could ask again.
    for(auto it = requiredSynthdefFolders.begin(); it != requiredSynthdefFolders.end();){
        const std::string folder = *it;
        const bool lazy = folder.rfind(defaults + "/", 0) == 0
            && scLazyDefaults::lazy().count(folder.substr(defaults.size() + 1));
        if(!lazy || folders.count(folder)){ ++it; continue; }
        std::error_code error;
        for(auto file = std::filesystem::recursive_directory_iterator(folder, error);
            !error && file != std::filesystem::recursive_directory_iterator(); file.increment(error)){
            if(!file->is_regular_file() || file->path().extension() != ".scsyndef") continue;
            synthdefsToFree.emplace_back(file->path().stem().string(), folder);
            count++;
        }
        it = requiredSynthdefFolders.erase(it);
    }
    if(count > 0) ofLogNotice("serverManager") << "Unloading " << count << " SynthDefs this preset does not use";
}

void serverManager::sendSynthdefFrees(){
    if(synthdefsToFree.empty()) return;
    if(server == nullptr || !initialized || server->isNRTCapturing()){ synthdefsToFree.clear(); return; }
    // Not while SynthDefs are being read or a graph built: the same queue
    // takes the SynthDefs a load replaces
    if(recomputePending || synthdefSyncID >= 0 || mixerGraphSyncID >= 0 || ofxOceanodeShared::isPresetLoading()) return;
    // 16 every 30 ms at most: far under 512 per hardware buffer whatever its size
    const uint64_t now = ofGetElapsedTimeMillis();
    if(now - lastSynthdefFreeMs < 30) return;
    lastSynthdefFreeMs = now;
    ofxOscMessage m;
    m.setAddress("/d_free");
    for(int i = 0; i < 16 && !synthdefsToFree.empty(); ++i){
        const std::string name = synthdefsToFree.front().first;
        synthdefsToFree.pop_front();
        m.addStringArg(name);
        reportedMissingSynthdefs.erase(name);   // missing again later: loaded and rebuilt again
    }
    server->sendMsg(m);
}

void serverManager::watchSynthdefSync(){
    synthdefSyncListener=server->newFeedbackMessage.newListener([this](ofxOscMessage& message){
        if(message.getAddress()=="/fail"){
            // A server this app did not launch: its console, which names the
            // SynthDef, is not read here, and /fail only says "SynthDef not
            // found". Everything the patch could need is loaded, once, and
            // the graph built again.
            // (Only noted here, as recomputePending is: acted on in update.)
            if(sc==nullptr && message.getNumArgs()>=2
               && message.getArgType(0)==OFXOSC_TYPE_STRING && message.getArgType(1)==OFXOSC_TYPE_STRING
               && message.getArgAsString(0)=="/s_new" && message.getArgAsString(1)=="SynthDef not found")
                unnamedSynthdefMissing=true;
            return;
        }
        if(message.getAddress()!="/synced" || message.getNumArgs()!=1) return;
        const int id=message.getArgAsInt(0);
        if(id==preloadSyncID){ preloadSyncID=-1; preloadingFolders.clear(); }
        if(id!=synthdefSyncID) return;
        synthdefSyncID=-1;
        recomputePending=true;   // the graph that waited for them
        recomputeRetryAt=0.0f;
    });
}

void serverManager::requestSynthdefSync(){
    if(server == nullptr || !initialized) return;
    // A capture that transmits nothing gets no answer; the score loads them in order
    if(server->isNRTCapturing() && server->isNRTCaptureOnly()) return;
    // Answered once every /d_loadDir sent before it has completed: only the
    // latest one matters
    synthdefSyncID=server->requestSync();
    synthdefSyncRequestMs=ofGetElapsedTimeMillis();
}

bool serverManager::waitingForSynthdefs(){
    if(synthdefSyncID < 0) return false;
    if(server->isNRTCapturing() && server->isNRTCaptureOnly()){ synthdefSyncID=-1; return false; }
    // A server that stopped answering must not keep the graph silent for good
    if(ofGetElapsedTimeMillis() - synthdefSyncRequestMs > 30000){
        ofLogWarning("serverManager") << "SynthDef folders not loaded after 30 s; building the graph anyway";
        synthdefSyncID=-1;
        return false;
    }
    return true;
}

void serverManager::loadSynthdefFile(const std::string& path){
    // A build made while running (compiled on demand): a restart loads it again
    if(loadsUsedOnly() && !requiredSynthdefFolders.count(synthdefFolderKey(ofFilePath::getEnclosingDirectory(path, false))))
        requiredSynthdefFiles.insert(synthdefFolderKey(path));
    if(server == nullptr || !initialized) return;
    ofxOscMessage m;
    m.setAddress("/d_load");
    m.addStringArg(path);
    server->sendMsg(m);
    server->requestNRTSync();
}

void serverManager::loadSynthdefFolder(const std::string& folder){
    if(server == nullptr || !initialized) return;
    ofxOscMessage m;
    m.setAddress("/d_loadDir");
    m.addStringArg(folder);
    server->sendMsg(m);
    server->requestNRTSync();
}

bool serverManager::hasSoundNodes() const {
    for(auto* node : nodesList){
        if(node == nullptr || node->isMacroMixerBridge()) continue;
        if(std::find(outputs.begin(), outputs.end(), node) != outputs.end()) continue;
        return true;
    }
    return false;
}

bool serverManager::areRequiredSynthdefsLoading() const {
    return server != nullptr && server->isNRTSyncPending();
}

std::set<std::string> serverManager::synthdefPathsToLoad(bool loadAll) const {
    const std::string root = ofToDataPath(SYNTHDEF_DIRECTORY, true);
    std::set<std::string> folders;

    if(loadAll || !preferences.loadOnPreset){
        // Every folder holding compiled definitions, including definitions
        // without a .txarcmeta descriptor.
        std::function<void(const std::string&)> collect = [&](const std::string& path){
            ofDirectory dir(path);
            if(!dir.exists()) return;
            for(const auto& file : dir.getFiles()){
                if(file.isDirectory()) collect(file.getAbsolutePath());
                else if(file.getExtension() == "scsyndef") folders.insert(path);
            }
        };
        collect(root);
        for(const auto& folder : requiredSynthdefFolders)
            if(!isInsideSynthdefRoot(folder)) folders.insert(folder);
    }else{
        if(preferences.loadUsedOnly){
            // Defaults without the folders only some nodes need (those come
            // with requiredSynthdefFolders once such a node is in a graph),
            // and the single builds the SynthDef nodes asked for
            ofDirectory defaults(root + "/Defaults");
            if(defaults.exists()){
                for(const auto& entry : defaults.getFiles()){
                    if(entry.isDirectory()){
                        if(!scLazyDefaults::lazy().count(entry.getFileName())) folders.insert(entry.getAbsolutePath());
                    }else if(entry.getExtension() == "scsyndef") folders.insert(entry.getAbsolutePath());
                }
            }
            folders.insert(requiredSynthdefFiles.begin(), requiredSynthdefFiles.end());
        }else{
            // /d_loadDir recurses: Defaults brings its subfolders (Defaults/dyngen
            // included) along.
            folders.insert(root + "/Defaults");
        }
        folders.insert(requiredSynthdefFolders.begin(), requiredSynthdefFolders.end());
        // Data folders from before dyngen moved into Defaults
        const std::string dyngenDir = root + "/dyngen";
        if(ofDirectory::doesDirectoryExist(dyngenDir)) folders.insert(dyngenDir);
    }

    return folders;
}

// Everything the server should have, sent as it is: for a server that has
// nothing yet (boot, the start of an NRT score). One that is running takes
// reloadDefs().
void serverManager::loadDefs(bool loadAll){
    // Everything required so far is loaded below
    foldersRequiredDuringInit.clear();
    synthdefStamps.clear();
    synthdefFilesToLoad.clear();
    synthdefReloadFrees.clear();
    for(const auto& path : synthdefPathsToLoad(loadAll)) sendSynthdefLoad(path);
}

void serverManager::stampSynthdefs(const std::string& path){
    eachSynthdefFile(path, [this](const std::filesystem::path& file){ synthdefStamps[file.string()] = synthdefStampOf(file); });
}

// A running server: only the builds that are new or were rebuilt since the
// server read them (sendSynthdefReloads). A SynthDef the server already has
// is freed first and loaded afterwards: scsynth does not give back the
// memory of a SynthDef that a load replaces, however slowly they come
// (measured 2026-12-14 on PulsarBox's 512 builds: replaced one every 20 ms,
// 281 -> 379 -> 474 MB; freed 16 every 30 ms and then loaded, 474 -> 478 ->
// 480 MB). Between the two a synth of one of them cannot be made; the ones
// playing go on.
void serverManager::reloadDefs(std::function<void()> done){
    if(server == nullptr || !initialized){ if(done) done(); return; }
    int fresh = 0, rebuilt = 0;
    for(const auto& path : synthdefPathsToLoad(false)){
        eachSynthdefFile(path, [&](const std::filesystem::path& file){
            const auto known = synthdefStamps.find(file.string());
            if(known != synthdefStamps.end() && known->second == synthdefStampOf(file)) return;
            if(std::find(synthdefFilesToLoad.begin(), synthdefFilesToLoad.end(), file.string()) != synthdefFilesToLoad.end()) return;
            synthdefFilesToLoad.push_back(file.string());
            if(known != synthdefStamps.end()){
                // (a file is one SynthDef of its own name, but for the two
                // mixer files of 128: those are replaced as before)
                synthdefReloadFrees.push_back(file.stem().string());
                rebuilt++;
            }else fresh++;
        });
    }
    if(fresh + rebuilt > 0) ofLogNotice("serverManager") << "Loading " << fresh << " new and " << rebuilt << " rebuilt SynthDefs";
    if(done) synthdefReloadCallbacks.push_back(std::move(done));
    synthdefReloading = true;
}

void serverManager::sendSynthdefReloads(){
    if(!synthdefReloading) return;
    const uint64_t now = ofGetElapsedTimeMillis();
    if(server == nullptr || !initialized){
        synthdefFilesToLoad.clear();
        synthdefReloadFrees.clear();
    }else if(!synthdefReloadFrees.empty()){
        // 16 every 30 ms, as sendSynthdefFrees
        if(now - lastSynthdefReloadMs < 30) return;
        lastSynthdefReloadMs = now;
        ofxOscMessage m;
        m.setAddress("/d_free");
        for(int i = 0; i < 16 && !synthdefReloadFrees.empty(); ++i){
            m.addStringArg(synthdefReloadFrees.front());
            synthdefReloadFrees.pop_front();
        }
        server->sendMsg(m);
        return;
    }else if(!synthdefFilesToLoad.empty()){
        if(now - lastSynthdefReloadMs < 30) return;
        lastSynthdefReloadMs = now;
        for(int i = 0; i < 32 && !synthdefFilesToLoad.empty(); ++i){
            sendSynthdefLoad(synthdefFilesToLoad.front());
            synthdefFilesToLoad.pop_front();
        }
        synthdefReloadSyncAsked = false;
        return;
    }else if(!synthdefReloadSyncAsked){
        server->requestNRTSync();   // answered once the last of them has been read
        synthdefReloadSyncAsked = true;
        return;
    }else if(server->isNRTSyncPending()){
        return;
    }
    synthdefReloading = false;
    synthdefReloadSyncAsked = false;
    std::vector<std::function<void()>> callbacks;
    callbacks.swap(synthdefReloadCallbacks);
    for(auto& callback : callbacks) callback();
}

void serverManager::loadSynthdefsFromPreset(const std::string& path, bool forceLoad){
    // The SC synths of a preset and of every Macro in it (local or global).
    // A folder is read once: a Macro used twice, or Macros pointing at each
    // other, are not scanned again.
    std::set<std::string> visited;
    std::function<void(const std::string&, std::set<std::string>&)> checkSynthsInPreset;
    checkSynthsInPreset = [&](const std::string& path, std::set<std::string>& synthsList){
        if(!visited.insert(ofFilePath::removeTrailingSlash(ofToDataPath(path, true))).second) return;
        ofJson json = ofLoadJson(path + "/modules.json");
        if(json.empty() || !json.is_object()) return;

        for (ofJson::iterator node = json.begin(); node != json.end(); ++node) {
            if(node.key().rfind("SC ", 0) == 0){
                std::string synthdefName = node.key();
                bool version2 = ofStringTimesInString(node.key(), "*") == 1;
                ofStringReplace(synthdefName, "SC ", "");
                ofStringReplace(synthdefName, "*", "");
                if(version2) synthsList.insert(synthdefName);
            }
            else if(node.key() == "Macro"){
                for (ofJson::iterator nodeID = node.value().begin(); nodeID != node.value().end(); ++nodeID) {
                    int id = ofToInt(nodeID.key());
                    ofJson macroJson = ofLoadJson(path + "/Macro_" + ofToString(id) + ".json");
                    if(macroJson.empty() || !macroJson.is_object()) continue;

                    if(macroJson.value("LocalPreset", true)){
                        checkSynthsInPreset(path + "/Macro_" + ofToString(id), synthsList);
                    }else{
                        // The Macro folder, from its "Macros/" segment on
                        std::string macroPath = macroJson.value("MacroPath", std::string());
                        std::vector<std::string> macroPathSplit = ofSplitString(macroPath, "/");
                        std::string recreatedMacroPath = "";
                        for(auto it = macroPathSplit.rbegin(); it !=macroPathSplit.rend(); it++){
                            recreatedMacroPath = *it + "/" + recreatedMacroPath;
                            if(*it == "Macros"){
                                checkSynthsInPreset(recreatedMacroPath, synthsList);
                                continue;
                            }
                        }
                    }
                }
            }
        }
    };
    auto folderOf = [this](const std::string& synthdef){
        auto folder = synthdefFolders.find(synthdef);
        return folder == synthdefFolders.end() ? std::string() : folder->second;
    };

    std::set<std::string> synthsList;
    checkSynthsInPreset(path, synthsList);

    for(auto &synthdef : synthsList){
        const std::string folder = folderOf(synthdef);
        if(folder.empty()){
            ofLogWarning("serverManager") << "Could not find SynthDef folder for " << synthdef;
            continue;
        }
        // Load Only Used SynthDefs: each node asks for its own build when the
        // graph is built (recomputeGraph), not the folder of all its builds
        if(!forceLoad && preferences.loadUsedOnly) continue;
        if(!forceLoad){
            // Once per folder, sent again by loadDefs() after a server restart,
            // and followed by the /sync the graph waits for (this replaced
            // a blocking sleep of 100 ms per synth, ~7 s for a large preset)
            requireSynthdefFolder(folder);
            continue;
        }
        ofxOscMessage m;
        m.setAddress("/d_loadDir");
        m.addStringArg(folder);
        server->sendMsg(m);
    }
    if(forceLoad || !preferences.preloadBank) return;

    // Bank preload: the SynthDefs of the other presets in this preset's bank
    // (its folder). A show changes presets by OSC (/presetLoadi/<bank> <n>),
    // and the first change to each one would otherwise wait for its folders.
    // Held back until this preset's graph has been running a while
    // (sendDeferredPreload), with no /sync the graph waits for. Each bank
    // once per session.
    if(server == nullptr || server->isNRTCapturing()) return;
    const std::string bank = ofFilePath::getEnclosingDirectory(ofFilePath::removeTrailingSlash(ofToDataPath(path, true)), false);
    if(bank.empty() || !preloadedBanks.insert(bank).second) return;
    std::set<std::string> bankSynths;
    std::error_code error;
    for(auto it = std::filesystem::directory_iterator(bank, error); !error && it != std::filesystem::directory_iterator(); it.increment(error)){
        if(it->is_directory() && std::filesystem::exists(it->path() / "modules.json")) checkSynthsInPreset(it->path().string(), bankSynths);
    }
    for(auto &synthdef : bankSynths){
        const std::string folder = synthdefFolderKey(folderOf(synthdef));
        if(folder.empty() || requiredSynthdefFolders.count(folder)) continue;
        deferredPreloadFolders.insert(folder);
    }
    deferPreload();   // not before this preset's graph is up
}

void serverManager::deferPreload(){ preloadNotBeforeMs=ofGetElapsedTimeMillis()+3000; }

void serverManager::sendDeferredPreload(){
    if(deferredPreloadFolders.empty()) return;
    if(server == nullptr || !initialized || server->isNRTCapturing()) return;
    // The previous chunk is still being read, or a graph is being built
    if(preloadSyncID >= 0 || recomputePending || synthdefSyncID >= 0 || mixerGraphSyncID >= 0) return;
    if(ofxOceanodeShared::isPresetLoading()) return;
    if(ofGetElapsedTimeMillis() < preloadNotBeforeMs) return;
    // A few folders at a time: a preset change meanwhile waits behind one
    // chunk, not the whole bank
    constexpr int chunk = 8;
    int sent = 0;
    for(auto it = deferredPreloadFolders.begin(); it != deferredPreloadFolders.end() && sent < chunk; it = deferredPreloadFolders.erase(it)){
        const std::string folder = *it;
        if(requiredSynthdefFolders.count(folder) || !ofDirectory::doesDirectoryExist(folder)) continue;
        // Required, so a server restart (loadDefs) loads it again
        requiredSynthdefFolders.insert(folder);
        ofxOscMessage m;
        m.setAddress("/d_loadDir");
        m.addStringArg(folder);
        server->sendMsg(m);
        preloadingFolders.insert(folder);
        sent++;
    }
    if(sent > 0 && !server->isNRTCaptureOnly()) preloadSyncID = server->requestSync();
}
