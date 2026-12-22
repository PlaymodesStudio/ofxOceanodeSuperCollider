//
//  ofxOceanodeSuperCollider.cpp
//
//
//  Created by Eduard Frigola Bagué on 14/01/2022.
//

#include "ofxOceanodeSuperCollider.h"
#include "ofxOceanodeSuperColliderConfig.h"
#include "ofxOceanode.h"
#include "scStart.h"
#include "nodes/synthdefs/scSynthdef.h"
#include "nodes/boxSynths/waspBox/scWaspBox.h"
#include "nodes/synthdefs/scSynthdefVoices.h"
#include "nodes/synthdefs/scOldSynthdef.h"
#include "scNode.h"
#include "integration/MacroMixerSCBus.h"
#include "integration/scTimelineChannels.h"   // timeline channel tracks (timeline builds only)
#include "integration/scTimelineAssistant.h"  // the timeline's composition assistant: notes, mixer, samples
#include "ofxOceanodeSuperColliderController.h"
#include "ofxSCServer.h"
#include "serverManager.h"
#include <cmath>
#include <filesystem>
#include "nodes/routing/scFeedbackNode.h"   // refreshSynthdefModels

namespace ofxOceanodeSuperCollider{

// ofxOceanodeSuperColliderNodes<Group>.cpp
void registerSynthNodes(ofxOceanode &o);
void registerEffectNodes(ofxOceanode &o);
void registerSequencerNodes(ofxOceanode &o);
void registerAnalysisNodes(ofxOceanode &o);
void registerUtilNodes(ofxOceanode &o);

void refreshSynthdefModels(ofxOceanode &o){
    std::map<std::string, std::string> synthdefFolders;
	std::function<void(ofDirectory dir)> readSynthdefsInDirectory = [&o, &readSynthdefsInDirectory, &synthdefFolders](ofDirectory dir){
		for(auto f : dir.getFiles()){
			if(f.isDirectory()){
				readSynthdefsInDirectory(ofDirectory(f.path()));
			}else{
				//Get synthdefs
				if(f.getExtension() == "txarcmeta"){
					synthdefDesc desc;
					try {
						desc = scSynthdef::readAndCreateSynthdef(f.getAbsolutePath());
					} catch(const std::exception& error) {
						// Not an Oceanode description (VSTPlugin writes its own .txarcmeta)
						ofLogWarning("ofxOceanodeSuperCollider") << "Skipping " << f.getAbsolutePath() << ": " << error.what();
						continue;
					}
					if(desc.type == "multi"){

					}else if(desc.type == "events"){

					}else if(desc.name == "RadioStation"){
						// Only the shared-memory reader that Radio Station VLC and
						// Pink Trombone create for themselves: as a node of its own
						// it has no source to read, so it gets no menu entry.
					}else{
						// Refreshed, not just registered: registerModel keeps the
						// first description of a name, so a SynthDef rebuilt with
						// other parameters (SC Code's Promote, Load Defs) went on
						// creating nodes with the old ones until a restart. The
						// name is the scNode's "SC <name>*".
						const std::string category = desc.category.empty() ? "SuperCollider" : "SuperCollider/" + desc.category;
						const std::string nodeName = "SC " + desc.name + "*";
						if(desc.name == "WaspBox"){
                            // its modulation and effect definitions are required on these servers
                            auto controller = o.getController<ofxOceanodeSuperColliderController>();
                            o.refreshModelNamed<scWaspBox>(nodeName, "SuperCollider/boxSynths", desc,
                                controller ? controller->getServers() : std::vector<serverManager*>());
                        }else if(desc.name == "FeedbackNode"){
							o.refreshModelNamed<scFeedbackNode>(nodeName, "SuperCollider/Routing", desc);
						}else if(scSynthdefVoices::isVoiceDef(desc)){
							// played as voices: one synth per note, any vector size
							o.refreshModelNamed<scSynthdefVoices>(nodeName, category, desc);
#if OFXOCEANODESC_HAS_TIMELINE
							scTimelineChannels::get().noteSynthdef(nodeName, desc);
#endif
						}else{
							o.refreshModelNamed<scSynthdef>(nodeName, category, desc);
#if OFXOCEANODESC_HAS_TIMELINE
							scTimelineChannels::get().noteSynthdef(nodeName, desc);
#endif
						}
					}
                    synthdefFolders[desc.name] = dir.getAbsolutePath();
				}
			}
		}
	};

	ofDirectory dir("Supercollider/Synthdefs");
	if(dir.exists()){
		readSynthdefsInDirectory(dir);
	}else{
		dir.create();
	}
	
	
	//Register old synthdef format
	ofJson json = ofLoadJson("Supercollider/Synthdefs.json");
	// Where each old SynthDef's .scsyndef is (OLD/, Source/..., Effect/...):
	// with Load On Preset the node asks for that folder (requiredSynthdefFolder)
	std::map<std::string, std::string> oldSynthdefFolders, oldSynthdefFoldersLower;
	if(!json.empty()){
		std::error_code error;
		const std::filesystem::path root = ofToDataPath(SYNTHDEF_DIRECTORY, true);
		for(auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, error);
			!error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)){
			if(!it->is_regular_file() || it->path().extension() != ".scsyndef") continue;
			const std::string stem = it->path().stem().string(), folder = it->path().parent_path().string();
			oldSynthdefFolders.emplace(stem, folder);
			oldSynthdefFoldersLower.emplace(ofToLower(stem), folder);
		}
	}
		for(ofJson::iterator it = json.begin(); it != json.end(); it++){
			oldSynthdefDesc currentDescription;
			currentDescription.name = it.key();
			if(auto exact = oldSynthdefFolders.find(it.key()); exact != oldSynthdefFolders.end()){
				currentDescription.filepath = exact->second;
			}else if(auto lower = oldSynthdefFoldersLower.find(ofToLower(it.key())); lower != oldSynthdefFoldersLower.end()){
				currentDescription.filepath = lower->second;
			}
			currentDescription.numInputs = it.value()["In"];
			currentDescription.numBuffers = it.value()["Buf"];
			currentDescription.numChannels = it.value()["Out_Size"];
			std::string params = it.value()["Params"];
			if(params != ""){
			std::vector<std::string> splittedParams = ofSplitString(params, ", ");
				for(string &s : splittedParams){
					vector<string> ss = ofSplitString(s, ":");
	//                if(ss[0] == "vi") currentDescription.params[ss[1]]["step"] = 1.0;
	//                else currentDescription.params[ss[1]]["step"] = 0.0;
					currentDescription.params[ss[1]]["type"] = ss[0];
					currentDescription.params[ss[1]]["default"] = ss[2];
					currentDescription.params[ss[1]]["minval"] = ss[3];
					currentDescription.params[ss[1]]["maxval"] = ss[4];
				}
			}
			
			
			o.registerModel<scOldSynthdef>("SuperCollider/Old",
										currentDescription);
		}
	
	auto controller = o.getController<ofxOceanodeSuperColliderController>();
    
    for(auto &server : controller->getServers()){
        server->setSynthdefFolders(synthdefFolders);
    }
}

void registerModels(ofxOceanode &o){
    refreshSynthdefModels(o);
    registerSynthNodes(o);
    registerEffectNodes(o);
    registerSequencerNodes(o);
    registerAnalysisNodes(o);
    registerUtilNodes(o);
}

void registerType(ofxOceanode &o){
	o.registerType<nodePort>("ScBus");
    registerMacroMixerSCBus(o.getController<ofxOceanodeSuperColliderController>()->getServers());
}

void registerScope(ofxOceanode &o){
    const auto servers = o.getController<ofxOceanodeSuperColliderController>()->getServers();
    o.registerScope<nodePort>([servers](ofxOceanodeAbstractParameter* parameter, ImVec2 size){
        const auto pos = ImGui::GetCursorScreenPos();
        // The folded node can be outside the canvas viewport. Do not even
        // renew its capture lease unless its display is actually visible.
        if(!ImGui::IsRectVisible(size)) { ImGui::Dummy(size); return; }
        const auto port = parameter->cast<nodePort>().getParameter().get();
        const std::vector<float>* samples = nullptr;
        for(auto* manager : servers){
            samples = manager->requestFoldedWaveform(port);
            if(samples) break;
        }
        auto* draw = ImGui::GetWindowDrawList();
        const float middle = pos.y + size.y * 0.5f;
        draw->AddLine(ImVec2(pos.x, middle), ImVec2(pos.x + size.x, middle), IM_COL32(100, 110, 120, 70));
        if(samples && samples->size() > 1){
            // Fixed small stack buffer: no per-frame vectors, FBOs or textures.
            ImVec2 points[64];
            const int count = std::min(64, int(samples->size()));
            for(int i = 0; i < count; ++i){
                const float value = std::isfinite((*samples)[i]) ? ofClamp((*samples)[i], -1.0f, 1.0f) : 0;
                points[i] = ImVec2(pos.x + size.x * i / (count - 1), middle - value * size.y * 0.45f);
            }
            draw->AddPolyline(points, count, IM_COL32(100, 220, 175, 255), 0, 1.0f);
        }
        ImGui::Dummy(size);
    });
}

void registerCollection(ofxOceanode &o){
	auto controller = o.addController<ofxOceanodeSuperColliderController>();
	
	controller->createServers();
	auto refreshModels = [&o](){ refreshSynthdefModels(o); };
	controller->setSynthdefReloadCallback(refreshModels);
	for(auto *server : controller->getServers()) server->setSynthdefReloadCallback(refreshModels);
	
	registerModels(o);
	registerType(o);
	registerScope(o);
#if OFXOCEANODESC_HAS_TIMELINE
	// "+ Track > Instrument" on the timeline builds its channels here.
	scTimelineChannels::install();
	// The composition assistant reads node notes, Mixer Pro and the sample libraries from here.
	scTimelineAssistant::install(controller.get());
#endif
}

namespace {
// Keeps Oceanode's startup splash open until every server has initialized.
ofEventListeners startupSplashListeners;
}

void setup(ofxOceanode &o){
	auto controller = o.getController<ofxOceanodeSuperColliderController>();
	const auto servers = controller->getServers();
	auto label = [servers](size_t i){
		return "SC " + ofToString(i + 1) + " (:" + ofToString(servers[i]->preferences.udpPort) + ")";
	};
	for(size_t i = 0; i < servers.size(); ++i) ofLogNotice(label(i)) << "Starting server";
	controller->setup();
	// Subscribe after allocation, before the first OSC update.
	startupSplashListeners.unsubscribeAll();
	auto released = std::make_shared<std::vector<bool>>(servers.size(), false);
	for(size_t i = 0; i < servers.size(); ++i){
		auto *server = servers[i]->getServer();
		if(server == nullptr) continue;
		o.holdStartupSplash();
		// (ofxSCServer logs "Server <port> booted / initialized" itself)
		startupSplashListeners.push(server->serverInitializedEvent.newListener([&o, released, i]{
			if(!(*released)[i]){
				(*released)[i] = true;
				o.releaseStartupSplash();
			}
		}));
	}
}

void kill(ofxOceanode& o){
	startupSplashListeners.unsubscribeAll();
	o.getController<ofxOceanodeSuperColliderController>()->killServers();
}

}
