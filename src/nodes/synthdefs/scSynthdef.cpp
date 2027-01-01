//
//  scSynthdef.cpp
//  Parallels
//
//  Created by Eduard Frigola Bagué on 24/11/22.
//

#include "../../ofxOceanodeSuperColliderConfig.h"
#include "scSynthdef.h"
#include "../../audio/scSynthControlBatch.h"
#include "../../synthdefs/scSynthdefOutputs.h"
#include "../boxSynths/shared/scGlobalPitch.h"
#include "ofxSCSynth.h"
#include "ofxSCServer.h"
#include "../../timing/scSchedulingCompat.h"
#include "ofxOceanodeShared.h"
#include "ofxOceanodeConnection.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {
// What each synth was last sent for one parameter. Oceanode connections pass
// the source value on every notification, changed or not, so a constant
// parameter downstream of anything that updates per frame used to send an
// /n_set every frame. Values are kept as double so every int32 compares exact.
struct scSentValueCache {
    // True when the value must go out: forced, a trigger control (those fire
    // on every set, equal value or not), or different from the last one sent
    // to this synth. Records it either way.
    // Compares in place: nothing is allocated while the value stands.
    template<typename T>
    bool shouldSend(uint64_t currentEpoch, ofxSCSynth* synth, const std::vector<T>& value, bool force){
        return check(currentEpoch, synth, value.data(), value.size(), force);
    }
    bool shouldSend(uint64_t currentEpoch, ofxSCSynth* synth, double value, bool force){
        return check(currentEpoch, synth, &value, 1, force);
    }
    // A timestamped send lands later than the sends around it, so what the
    // synth holds afterwards is no longer known here.
    void forget(){ values.clear(); }

    bool isTrigger = false;
    uint64_t epoch = 0;
    std::map<ofxSCSynth*, std::vector<double>> values;

private:
    template<typename T>
    bool check(uint64_t currentEpoch, ofxSCSynth* synth, const T* data, size_t count, bool force){
        if(epoch != currentEpoch){
            values.clear();
            epoch = currentEpoch;
        }
        if(isTrigger) return true;
        auto it = values.find(synth);
        if(it == values.end()){
            values.emplace(synth, std::vector<double>(data, data + count));
            return true;
        }
        auto& last = it->second;
        const bool same = last.size() == count
            && std::equal(data, data + count, last.begin(), [](T a, double b){ return (double)a == b; });
        if(!force && same) return false;
        if(!same) last.assign(data, data + count);
        return true;
    }
};
}


scSynthdef::scSynthdef(synthdefDesc _synthDescription) : synthDescription(_synthDescription), synthdefName(_synthDescription.name), scNode(_synthDescription.name + "*"){
    description = synthDescription.description;
    variableChanged = false;
    instances().insert(this);
}

std::set<scSynthdef*>& scSynthdef::instances(){
    static std::set<scSynthdef*> all;
    return all;
}

int scSynthdef::reloadAll(const std::string& name){
    int count = 0;
    // Copied: a reload can create or delete nothing, but stay safe if it did
    const std::set<scSynthdef*> all = instances();
    for(auto* node : all){
        if(node->synthdefName != name) continue;
        node->reloadDefinition();
        count++;
    }
    return count;
}

int scSynthdef::getOutputWrittenChannels(int index){
    // Off, its output is its input's bus, as wide as that is; while a build
    // is being compiled the synths wait on another one.
    if(!isAudioEnabled() || waitingForSynthdef) return -1;
    int at = 0;
    for(const auto& spec : synthDescription.params){
        const auto units = spec.second.find("units");
        if(units == spec.second.end() || units->second != "output") continue;
        if(at++ != index) continue;
        // Asked every frame by an Output (followInputWidth): the answer is
        // kept while the same build runs and no SynthDef was reloaded.
        const uint64_t generation = scSynthdefOutputs::generation();
        if(!builtSynthdef.empty() && writtenMemo.index == index && writtenMemo.generation == generation &&
           writtenMemo.build == builtSynthdef && ofGetElapsedTimef() < writtenMemo.until) return writtenMemo.width;
        const std::string build = builtSynthdef.empty() ? getSynthdefFilename() : builtSynthdef;
        bool missing = false;
        const int width = scSynthdefOutputs::width(synthdefFile(build), spec.first, &missing);
        if(!builtSynthdef.empty()){
            writtenMemo.index = index;
            writtenMemo.generation = generation;
            writtenMemo.build = builtSynthdef;
            writtenMemo.width = width;
            // (a file that is not there yet is looked for again in a second)
            writtenMemo.until = missing ? ofGetElapsedTimef() + 1.0f : std::numeric_limits<float>::max();
        }
        return width;
    }
    return -1;
}

// The single-type builds installed, by synth folder (read once; forgotten
// when SynthDefs are reloaded)
static std::map<std::string, std::set<std::string>>& typeBuildsByFolder(){
    static std::map<std::string, std::set<std::string>> builds;
    return builds;
}

// Counts the forgetTypeBuilds() calls (the map is emptied there)
static uint64_t& typeBuildsGeneration(){ static uint64_t generation = 1; return generation; }

void scSynthdef::forgetTypeBuilds(){ typeBuildsByFolder().clear(); ++typeBuildsGeneration(); }

// Whether this synth has any single-type build installed. Asked every frame
// (followTypeBuild): read again only after SynthDefs were reloaded.
bool scSynthdef::hasTypeBuilds(){
    if(typeBuildsKnown == typeBuildsGeneration()) return typeBuildsFound;
    typeBuildsKnown = typeBuildsGeneration();
    typeBuildsFound = false;
    const auto* names = typeBuildNames();
    if(names == nullptr){ typeBuildsKnown = 0; return false; }   // no file yet: asked again
    // "Name12@type3", "Name2_8@type0": the synth's name, then its sizes
    for(auto name = names->lower_bound(synthdefName); name != names->end(); ++name){
        if(name->compare(0, synthdefName.size(), synthdefName) != 0) break;
        const std::string sizes = name->substr(synthdefName.size(), name->find('@') - synthdefName.size());
        if(sizes.find_first_not_of("0123456789_.-") == std::string::npos){ typeBuildsFound = true; break; }
    }
    return typeBuildsFound;
}

// The single-type builds in this synth's folder, read at the first ask
const std::set<std::string>* scSynthdef::typeBuildNames(){
    if(synthDescription.filepath.empty()) return nullptr;
    const std::string folder = ofFilePath::getEnclosingDirectory(synthDescription.filepath, false);
    auto found = typeBuildsByFolder().find(folder);
    if(found == typeBuildsByFolder().end()){
        std::set<std::string> names;
        ofDirectory dir(folder);
        if(dir.exists()){
            dir.allowExt("scsyndef");
            dir.listDir();
            for(auto& file : dir.getFiles()){
                const std::string name = file.getBaseName();
                if(name.find('@') != std::string::npos) names.insert(name);
            }
        }
        found = typeBuildsByFolder().emplace(folder, std::move(names)).first;
    }
    return &found->second;
}

std::string scSynthdef::typeBuildSuffix(const std::string& build){
    const auto* installed = typeBuildNames();
    if(installed == nullptr) return {};
    const auto& names = *installed;
    if(names.empty()) return {};
    const std::string prefix = build + "@";
    auto first = names.lower_bound(prefix);
    if(first == names.end() || first->compare(0, prefix.size(), prefix) != 0) return {};
    // "type3" -> the control "type"
    std::string control = first->substr(prefix.size());
    while(!control.empty() && std::isdigit((unsigned char)control.back())) control.pop_back();
    if(control.empty()) return {};
    std::string shown = control;
    shown[0] = toupper(shown[0]);
    if(!getParameterGroup().contains(shown)) return {};
    auto* parameter = dynamic_cast<ofxOceanodeAbstractParameter*>(&getParameterGroup().get(shown));
    // A cable (values or audio) can ask for any type at any moment
    if(parameter == nullptr || parameter->hasInConnection() || parameter->valueType() != typeid(vector<int>).name()) return {};
    const vector<int>& types = parameter->cast<vector<int>>().getParameter().get();
    if(types.empty()) return {};
    for(int type : types) if(type != types[0]) return {};   // a type per channel
    const float now = ofGetElapsedTimef();
    if(types[0] != typeSeen){
        if(typeSeen >= 0 && typeChanges++ > 0 && now - typeChangedAt < 2.0f) typeHoldUntil = now + 10.0f;
        if(typeSeen >= 0) typeChangedAt = now;
        typeSeen = types[0];
    }
    if(now < typeHoldUntil) return {};
    const std::string suffix = "@" + control + ofToString(types[0]);
    return names.count(build + suffix) ? suffix : std::string();
}

void scSynthdef::followTypeBuild(){
    if(waitingForSynthdef || synths.empty() || !hasTypeBuilds()) return;
    const std::string wanted = getSynthdefFilename();
    if(wanted == builtSynthdef) return;
    // Only a change of type build: every other difference has its own path
    auto ordinary = [](const std::string& name){ return name.substr(0, name.find('@')); };
    if(ordinary(wanted) != ordinary(builtSynthdef)) return;
    variableChanged = true;
    numChannels = numChannels;   // replaces the synths in place
}

void scSynthdef::reloadDefinition(){
    scSynthdefOutputs::forget();   // the files may be new builds
    forgetTypeBuilds();
    if(synths.empty() || waitingForSynthdef) return;
    const std::string defName = getSynthdefFilename();
    if(!isSynthdefCompiled(defName)){
        waitForSynthdef(defName);   // rebuilds once compiled
        return;
    }
    replaceSynths();
}

void scSynthdef::setup(){
    // Keep metadata-backed descriptions available in the inspector even if the
    // model lifecycle changes and setup() runs after construction-only state.
    description = synthDescription.description;

    // Host control: never forwarded to the SynthDef as an /n_set argument.
    ofxOceanodeParameterFlags onFlags = ofxOceanodeParameterFlags_DisableOutConnection;
#ifdef OFXOCEANODE_HAS_HEADER_TOGGLE
    onFlags |= ofxOceanodeParameterFlags_HeaderToggle;
#endif
    addParameter(synthOn.set("On", true), onFlags);
    listeners.push(synthOn.newListener([this](bool&){
        // Propagate the topology notification through ordinary cables, routers
        // and macros. Each connected Output coalesces it into one graph update.
        for(auto& output : outputs) output = output;
    }));

    //First check for inputs
    for(auto spec : synthDescription.params){
        auto specMap = spec.second;
        if(specMap["units"] == "input"){
            string paramName = spec.first;
            //Modify name to have capital letters
            //TODO: make pattern like master_level be converted to Master Level
            paramName[0] = toupper(paramName[0]);
            scNode::addInput(paramName);
        }
    }
    
    addParameter(numChannels.set("N Chan", 1, 1, MAX_NODE_CHANNELS));
    
    oldNumChannels = numChannels;
    listeners.push(numChannels.newListener([this](int &i){
        if(i < 1 || i > MAX_NODE_CHANNELS) return;
        if(oldNumChannels != numChannels || variableChanged){
            oldNumChannels = numChannels;
            variableChanged = false;
            resizeAudioInputs();
            const std::string defName = getSynthdefFilename();
            if(!isSynthdefCompiled(defName)){
                waitForSynthdef(defName);
                return;
            }
            // Load Only Used SynthDefs: compiled, but the server has not read
            // it. Waits like a build being compiled; this runs again then.
            if(hasLiveSynths() && !isSynthdefLoaded(defName)){
                waitForSynthdefLoad(defName);
                return;
            }
            if(waitingForSynthdef){
                scSynthdefCompiler::get().cancel(this);
                waitingForSynthdef = false;
            }
            replaceSynths();
        }
        oldNumChannels = numChannels;
        variableChanged = false;
    }));
    
    
    for(size_t variableIndex = 0; variableIndex < synthDescription.variables.size(); variableIndex++){
        const auto variable = synthDescription.variables[variableIndex];
        if(!hasVariableParameter(variable.first)){
            lastVariableValues[variable.first] = variableValue(variable.first);
            continue;
        }
        ofParameter<int> var;
        addParameter(var.set(variable.first, synthDescription.variableDefault(variableIndex), 1, variable.second));
        lastVariableValues[variable.first] = var;
        
        const std::string name = variable.first;
        listeners.push(var.newListener([this, name](int &i){
            if(lastVariableValues[name] != i){
                lastVariableValues[name] = i;
                variableChanged = true;
                numChannels = numChannels; //To trigger recreation of synth
            }
        }));
    }
    builtSynthdef = getSynthdefFilename();
    builtNumChannels = numChannels;
    builtVariables = lastVariableValues;
    
    // Global Transpose / Scale: the sends of the pitch parameters (see `transposed`)
    std::vector<std::function<void(bool force)>> transposeSends;
    bool transposeByDefault = true;
    
    for(auto spec : synthDescription.params){
        auto specMap = spec.second;
        string paramName = spec.first;
        string toSendName = ofToLower(paramName);
        //Modify name to have capital letters
        //TODO: make pattern like master_level be converted to Master Level
        paramName[0] = toupper(paramName[0]);
        
        bool hasAudioRate = false;
        string unitWithoutAudio = specMap["units"];
        shared_ptr<ofxOceanodeAbstractParameter> parameterReference = nullptr;
        if(specMap["units"][0] == 'a'){ //Audio rate
            unitWithoutAudio = specMap["units"].substr(1, specMap["units"].size()-1);
            hasAudioRate = true;
        }
        
        // force: send even if each synth already holds this value (synth
        // creation, NRT state at time zero).
        std::function<void(bool force)> setValuesToSynths;
        auto sentCache = std::make_shared<scSentValueCache>();
        sentCache->isTrigger = toSendName.rfind("t_", 0) == 0;
        // The same send, for a value that is not (yet) the parameter's own:
        // the timeline hands a value here before the playhead reaches it, and
        // it goes out inside an ofxSCServer::ScopedTimetag, so scsynth applies
        // it at that exact instant instead of on arrival.
        std::function<void(const std::string&)> setScheduledValueToSynths;
        // Set below for trigger-like parameters; true when the change was a
        // void bang and has been sent as a pulse.
        auto handleVoidBang = std::make_shared<std::function<bool()>>();
        // Global Pitch: a pitch value (MIDI notes) is quantized, transposed and
        // detuned (scGlobalPitch::isPitchControl); one that can go below 0 is a
        // shift amount and starts left out
        const bool transposed = scGlobalPitch::isPitchControl(toSendName)
                             && (unitWithoutAudio == "vf" || unitWithoutAudio == "f");
        if(transposed && ofToFloat(specMap["minval"]) < 0) transposeByDefault = false;
        const float pitchLo = ofToFloat(specMap["minval"]), pitchHi = ofToFloat(specMap["maxval"]);
        
        if(unitWithoutAudio == "vi"){
            ofParameter<vector<int>> vi;
            
            parameterReference = addParameter(vi.set(paramName,
                                vector<int>(1, ofToInt(specMap["default"])),
                                vector<int>(1, ofToInt(specMap["minval"])),
                                vector<int>(1, ofToInt(specMap["maxval"]))));
            
            // A buffer-number control (bufnum, buf) always gets exactly one
            // number per channel: a list of another size is repeated in turn
            // (one stereo file into four channels plays L R L R). /n_setn
            // writes only as many channels as it is given, so a shorter list
            // left the others on what they held: buffer 0 on a new synth, the
            // previous file's numbers on a running one, either way some other
            // sound. scsynth has no "no buffer" number to send instead: its
            // buffer UGens read buffer 0 for any number out of range.
            const bool bufferNumbers = toSendName.rfind("buf", 0) == 0;
            auto perChannel = [this, bufferNumbers](const std::vector<int>& values){
                const int n = numChannels.get();
                if(!bufferNumbers || values.size() < 2 || (int)values.size() == n || n < 1) return values;
                std::vector<int> fitted(n);
                for(int i = 0; i < n; i++) fitted[i] = values[i % values.size()];
                return fitted;
            };
            
            setValuesToSynths = [this, toSendName, vi, sentCache, perChannel](bool force){
                // No NaN check: these are integers, and std::isnan(int)
                // is always false, so the loop that stood here never fired.
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    // (a change of N Chan recreates the synth and resends with force, so the list is fitted again)
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, vi.get(), force)) continue;
                    if(vi->size() == 1) synthServer.second->setMultiple(toSendName, vi->at(0), numChannels);
                    else synthServer.second->set(toSendName, perChannel(vi.get()));
                }
            };
            
            setScheduledValueToSynths = [this, toSendName, sentCache, perChannel](const std::string& text){
                sentCache->forget();
                std::vector<int> values;
                for(const auto& token : ofSplitString(text, ",", true, true)) values.push_back(ofToInt(token));
                if(values.empty()) return;
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(values.size() == 1) synthServer.second->setMultiple(toSendName, values[0], numChannels.get());
                    else synthServer.second->set(toSendName, perChannel(values));
                }
            };

            listeners.push(vi.newListener([setValuesToSynths, handleVoidBang](vector<int> &vi_){
                if(scScheduling::isBackendSendSuppressed()) return;
                if(*handleVoidBang && (*handleVoidBang)()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio == "vf"){
            ofParameter<vector<float>> vf;
            parameterReference = addParameter(vf.set(paramName,
                                vector<float>(1, ofToFloat(specMap["default"])),
                                vector<float>(1, ofToFloat(specMap["minval"])),
                                vector<float>(1, ofToFloat(specMap["maxval"]))));
            
            setValuesToSynths = [this, toSendName, vf, sentCache, transposed, pitchLo, pitchHi](bool force){
                for(auto f : vf.get()) {
                    if(std::isnan(f)){
                        ofLog() << "Trying to send a nan value";
                        return;
                    }
                }
                // copied only when transposed: otherwise the parameter's own values go out
                std::vector<float> transposedValues;
                if(transposed){
                    transposedValues = vf.get();
                    // Global Detune gives each channel its own value
                    if(transposedValues.size() == 1 && scGlobalPitch::spread(this)) transposedValues.assign(std::max(1, numChannels.get()), transposedValues[0]);
                    for(size_t i = 0; i < transposedValues.size(); i++) transposedValues[i] = scGlobalPitch::applyInRange(this, transposedValues[i], (int)i, pitchLo, pitchHi);
                }
                const std::vector<float>& values = transposed ? transposedValues : vf.get();
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, values, force)) continue;
                    if(values.size() == 1) synthServer.second->setMultiple(toSendName, values[0], numChannels);
                    else synthServer.second->set(toSendName, values);
                }
            };
            
            setScheduledValueToSynths = [this, toSendName, sentCache, transposed, pitchLo, pitchHi](const std::string& text){
                sentCache->forget();
                std::vector<float> values;
                for(const auto& token : ofSplitString(text, ",", true, true)) values.push_back(ofToFloat(token));
                if(values.empty()) return;
                if(transposed){
                    // Global Detune gives each channel its own value
                    if(values.size() == 1 && scGlobalPitch::spread(this)) values.assign(std::max(1, numChannels.get()), values[0]);
                    for(size_t i = 0; i < values.size(); i++) values[i] = scGlobalPitch::applyInRange(this, values[i], (int)i, pitchLo, pitchHi);
                }
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(values.size() == 1) synthServer.second->setMultiple(toSendName, values[0], numChannels.get());
                    else synthServer.second->set(toSendName, values);
                }
            };

            listeners.push(vf.newListener([setValuesToSynths](vector<float> &vf_){
                if(scScheduling::isBackendSendSuppressed()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio == "i"){
            ofParameter<int> i;
            
            parameterReference = addParameter(i.set(paramName,
                                ofToInt(specMap["default"]),
                                ofToInt(specMap["minval"]),
                                ofToInt(specMap["maxval"])));
            
            setValuesToSynths = [this, toSendName, i, sentCache](bool force){
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, (double)i.get(), force)) continue;
                    synthServer.second->set(toSendName, i);
                }
            };
            
            setScheduledValueToSynths = [this, toSendName, sentCache](const std::string& text){
                sentCache->forget();
                const int value = ofToInt(text);
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths) synthServer.second->set(toSendName, value);
            };

            listeners.push(i.newListener([setValuesToSynths, handleVoidBang](int &i_){
                if(scScheduling::isBackendSendSuppressed()) return;
                if(*handleVoidBang && (*handleVoidBang)()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio == "f"){
            ofParameter<float> f;
            parameterReference = addParameter(f.set(paramName,
                                ofToFloat(specMap["default"]),
                                ofToFloat(specMap["minval"]),
                                ofToFloat(specMap["maxval"])));
            
            setValuesToSynths = [this, toSendName, f, sentCache, transposed, pitchLo, pitchHi](bool force){
                if(std::isnan(f.get())){
                    ofLog() << "Trying to send a nan value";
                    return;
                }
                const float value = transposed ? scGlobalPitch::applyInRange(this, f.get(), 0, pitchLo, pitchHi) : f.get();
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, (double)value, force)) continue;
                    synthServer.second->set(toSendName, value);
                }
            };
            
            setScheduledValueToSynths = [this, toSendName, sentCache, transposed, pitchLo, pitchHi](const std::string& text){
                sentCache->forget();
                const double value = transposed ? scGlobalPitch::applyInRange(this, ofToFloat(text), 0, pitchLo, pitchHi) : ofToFloat(text);
                if(std::isnan(value)) return;
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths) synthServer.second->set(toSendName, value);
            };

            listeners.push(f.newListener([setValuesToSynths](float &f_){
                if(scScheduling::isBackendSendSuppressed()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio == "b"){
            ofParameter<bool> b;
            parameterReference = addParameter(b.set(paramName,
                                ofToBool(specMap["default"]),
                                ofToBool(specMap["minval"]),
                                ofToBool(specMap["maxval"])));
            
            setValuesToSynths = [this, toSendName, b, sentCache](bool force){
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, (b.get() ? 1.0 : 0.0), force)) continue;
                    synthServer.second->set(toSendName, b);
                }
            };
            
            setScheduledValueToSynths = [this, toSendName, sentCache](const std::string& text){
                sentCache->forget();
                const int value = ofToBool(text) ? 1 : 0;
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths) synthServer.second->set(toSendName, value);
            };

            listeners.push(b.newListener([this, setValuesToSynths, handleVoidBang](bool &b_){
                if(scScheduling::isBackendSendSuppressed()) return;
                if(*handleVoidBang && (*handleVoidBang)()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio == "v"){ // OceanodeParameterVoid: a trigger control
            ofParameter<void> v;
            addParameter(v.set(paramName));
            listeners.push(v.newListener([this, toSendName](){
                if(ofxOceanodeShared::isPresetLoading() || scScheduling::isBackendSendSuppressed()) return;
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths) synthServer.second->set(toSendName, 1);
                // A trigger control drops back by itself; a plain one would not.
                pendingTriggerRestores.push_back({ofGetFrameNum(), [this, toSendName](bool){
                    const auto stateLock = ofxSCServer::lockState();
                    for(auto synthServer : synths) synthServer.second->set(toSendName, 0);
                }});
            }));
        }
        else if(unitWithoutAudio == "buffer"){
            ofParameter<vector<int>> vi;
            addParameter(vi.set(paramName, {-1}, {-1}, {INT_MAX}));
            
            setValuesToSynths = [this, toSendName, vi, sentCache](bool force){
                // No NaN check: these are integers, and std::isnan(int)
                // is always false, so the loop that stood here never fired.
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, vi.get(), force)) continue;
                    if(vi->size() == 1) synthServer.second->setMultiple(toSendName, vi->at(0), numChannels);
                    else synthServer.second->set(toSendName, vi);
                }
            };
            
            listeners.push(vi.newListener([setValuesToSynths](vector<int> &vi_){
                if(scScheduling::isBackendSendSuppressed()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio.substr(0, 2) == "d:"){ //Is dropdown
            ofParameter<vector<int>> vi;
            vector<string> splitString = ofSplitString(specMap["units"], ":");
            splitString.erase(splitString.begin());
            parameterReference = addParameterDropdown(vi, paramName, ofToInt(specMap["default"]), splitString);
            // OceanodeTime's Sec / Beats switch: this synth reads the tempo (\tbpm)
            if(splitString == std::vector<std::string>{"Sec", "Beats"}){
                tempoAware = true;
                tempoUnitParams.push_back(paramName);
            }
            
            setValuesToSynths = [this, toSendName, vi, sentCache](bool force){
                // No NaN check: these are integers, and std::isnan(int)
                // is always false, so the loop that stood here never fired.
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, vi.get(), force)) continue;
                    if(vi->size() == 1) synthServer.second->setMultiple(toSendName, vi->at(0), numChannels);
                    else synthServer.second->set(toSendName, vi);
                }
            };
            
            listeners.push(vi.newListener([this, setValuesToSynths](vector<int> &vi_){
                if(scScheduling::isBackendSendSuppressed()) return;
                setValuesToSynths(false);
            }));
        }
        else if(unitWithoutAudio.substr(0, 3) == "df:"){ //Is dropdown
            ofParameter<vector<float>> vf;
            vector<string> splitString = ofSplitString(specMap["units"], ":");
            splitString.erase(splitString.begin());
//            vector<string> options = ofSplitString(splitString[1], ", ");
            parameterReference = addParameterDropdown(vf, paramName, ofToInt(specMap["default"]), splitString);
            
            setValuesToSynths = [this, toSendName, vf, sentCache](bool force){
                for(auto f : vf.get()) {
                    if(std::isnan(f)){
                        ofLog() << "Trying to send a nan value";
                        return;
                    }
                }
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(!sentCache->shouldSend(sendCacheEpoch, synthServer.second, vf.get(), force)) continue;
                    if(vf->size() == 1) synthServer.second->setMultiple(toSendName, vf->at(0), numChannels);
                    else synthServer.second->set(toSendName, vf);
                }
            };
            
            listeners.push(vf.newListener([this, setValuesToSynths](vector<float> &vf_){
                if(scScheduling::isBackendSendSuppressed()) return;
                setValuesToSynths(false);
            }));
        }
        // Void outputs connect to any parameter, but a bang only re-sets the
        // value it already holds, which never reaches the synth. On a 0..1
        // integer / bool input (Trigger, Reset, Reseed...) it becomes a pulse.
        const bool isTriggerLike = (unitWithoutAudio == "vi" || unitWithoutAudio == "i" || unitWithoutAudio == "b")
            && ofToFloat(specMap["minval"]) == 0 && ofToFloat(specMap["maxval"]) == 1;
        if(isTriggerLike && parameterReference != nullptr){
            ofxOceanodeAbstractParameter* parameter = parameterReference.get();
            const bool isVector = unitWithoutAudio == "vi";
            *handleVoidBang = [this, parameter, isVector, toSendName, setValuesToSynths, sentCache]() -> bool {
                if(ofxOceanodeShared::isPresetLoading() || !parameter->hasInConnection()) return false;
                auto& source = parameter->getInConnection()->getSourceParameter();
                if(dynamic_cast<ofxOceanodeParameter<void>*>(&source) == nullptr) return false;
                sentCache->forget();
                const auto stateLock = ofxSCServer::lockState();
                for(auto synthServer : synths){
                    if(isVector) synthServer.second->setMultiple(toSendName, 1, numChannels);
                    else synthServer.second->set(toSendName, 1);
                }
                pendingTriggerRestores.push_back({ofGetFrameNum(), setValuesToSynths});
                return true;
            };
        }
        if(hasAudioRate && parameterReference != nullptr){
            auto availableInput = availableInputs.emplace_back(std::make_shared<nodePort>());
            parameterReference->addReceiveFunc<nodePort>([this, toSendName, availableInput](nodePort const &port){
                //TODO: Check why it triggers to times
                *availableInput = port;
                for(auto &output : outputs) output = output;
            });
            parameterReference->addDisconnectFunc([this, toSendName, availableInput](){
                *availableInput = nodePort();
                for(auto &output : outputs) output = output;
            });
            
            
            listeners.push(resetAudioRateBusAssignments.newListener([this, toSendName, availableInput](std::pair<ofxSCServer*, int> busAssignmentInfo){
                // find(), not []: [] inserted a null synth and dereferenced it
                auto synth = synths.find(busAssignmentInfo.first);
                if(synth == synths.end() || synth->second == nullptr) return;
                synth->second->set(toSendName + "_sel", 0);
                synth->second->mapan(toSendName + "_ar", busAssignmentInfo.second, MAX_NODE_CHANNELS);
                audioRateState[busAssignmentInfo.first][toSendName] = {0, busAssignmentInfo.second};
            }));
            
            listeners.push(setAudioRateBusAssignment.newListener([this, toSendName, availableInput](std::tuple<ofxSCServer*, scNode*, int> busAssignmentInfo){
                const auto [server, node, bus] = busAssignmentInfo;
                auto synth = synths.find(server);
                // the graph names the source node, not its port: a source with
                // several outputs (a sequencer's Gate and Pitch) is told apart
                // by the bus of the port this input is wired to
                const nodePort& wiring = scNode::getGraphInputPort();
                const bool thisPort = wiring.getNodeRef() == nullptr || *availableInput == wiring;
                if(availableInput->getNodeRef() == node && thisPort && synth != synths.end() && synth->second != nullptr){
                    synth->second->set(toSendName + "_sel", 1);
                    synth->second->mapan(toSendName + "_ar", bus, MAX_NODE_CHANNELS);
                    audioRateState[server][toSendName] = {1, bus};
                }
            }));
        }
        // Timestamped path. The timeline calls this with the value a discrete
        // lane will hold at an exact instant, shortly before that instant; the
        // parameter itself is still set on the frame the playhead crosses the
        // event, with its own send suppressed (see the listeners above) so the
        // value is not also sent untimed.
        if(parameterReference != nullptr && setScheduledValueToSynths){
            scScheduling::registerParameterTarget(parameterReference.get(), this,
                [this, toSendName, setScheduledValueToSynths](uint64_t dueSteadyTimeUs, const std::string& value) -> bool {
                    ofxSCServer::ScopedTimetag timetag(
                        ofxSCServer::timetagForSteadyTimeUs(dueSteadyTimeUs));
                    if(sendScheduledValue(toSendName, value)) return true;
                    if(synths.empty()) return false;
                    setScheduledValueToSynths(value);
                    return true;
                });
        }

        if(setValuesToSynths){
            listeners.push(resendParams.newListener([setValuesToSynths]{
                setValuesToSynths(true);
            }));
            if(transposed) transposeSends.push_back(setValuesToSynths);
        }
    }
    if(!transposeSends.empty()){
        // a pitch cable gets Global Pitch in the synth (OceanodeGlobalPitch in
        // oceanodeParameter.sc): it reads the block of buses this node follows
        auto sendBus = [this](){
            const auto stateLock = ofxSCServer::lockState();
            for(auto synthServer : synths) synthServer.second->set("gtrbus", scGlobalPitch::bus(this, synthServer.first));
        };
        scGlobalPitch::follow(this, transposeByDefault,
            [transposeSends, sendBus](){ for(auto& send : transposeSends) send(true); sendBus(); },
            [transposeSends](){ for(auto& send : transposeSends) send(false); });
        listeners.push(resendParams.newListener([sendBus]{ sendBus(); }));
    }
    
    listeners.push(resendParams.newListener([this](){
        const auto stateLock = ofxSCServer::lockState();
        for(auto synthServer : synths){
            resendBusesToSynth(synthServer.first);
        }
    }));

    // Times in beats (OceanodeTime): a new synth gets the tempo at once
    if(tempoAware){
        listeners.push(resendParams.newListener([this](){ sendTempo(true); }));
    }

    // Sync To Transport: only for a SynthDef written for it (OceanodeTransport)
    for(const auto& spec : synthDescription.params){
        const auto units = spec.second.find("units");
        if(units != spec.second.end() && units->second == "transport") transportAware = true;
    }
    if(transportAware){
        addInspectorParameter(syncToTransport.set("Sync To Transport", false));
        addTimeSourceParameter(syncToTransport);
        listeners.push(syncToTransport.newListener([this](bool& enabled){
            if(enabled) requestTransportAnchor();
            else for(auto synthServer : synths) synthServer.second->set("tsync", 0.0f);
        }));
        // A new synth knows nothing yet: tell it the mode, then where the transport is.
        listeners.push(resendParams.newListener([this](){
            const auto stateLock = ofxSCServer::lockState();
            for(auto synthServer : synths) synthServer.second->set("tsync", syncToTransport.get() ? 1.0f : 0.0f);
            requestTransportAnchor();
        }));
    }
    
    //Last check for outputs
    for(auto spec : synthDescription.params){
        auto specMap = spec.second;
        if(specMap["units"] == "output"){
            string paramName = spec.first;
            //Modify name to have capital letters
            //TODO: make pattern like master_level be converted to Master Level
            paramName[0] = toupper(paramName[0]);
            scNode::addOutput(paramName);
        }
    }
    // Creation can request a missing default build too, before any parameter
    // has changed. Use the same confirmation flow as N Chan / variables.
    if(!isSynthdefCompiled(getSynthdefFilename())) waitForSynthdef(getSynthdefFilename());
}

void scSynthdef::loadBeforeConnections(ofJson& json){
    // Restore compile-time dimensions together, before resolving saved pins.
    // The normal parameter load happens later and must see these same values.
    auto restore = [&](ofParameter<int>& parameter){
        const auto key = parameter.getEscapedName();
        if(!json.contains(key) || json[key].is_null()) return;
        const int value = json[key].is_string() ? ofToInt(json[key].get<std::string>()) : json[key].get<int>();
        parameter.setWithoutEventNotifications(ofClamp(value, parameter.getMin(), parameter.getMax()));
    };
    restore(numChannels);
    for(const auto& variable : synthDescription.variables){
        if(!hasVariableParameter(variable.first)){
            lastVariableValues[variable.first] = variableValue(variable.first);
            continue;
        }
        auto& parameter = getParameter<int>(variable.first);
        restore(parameter);
        lastVariableValues[variable.first] = parameter;
    }
    variableChanged = true;
    numChannels = numChannels;
}

#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
bool scSynthdef::getTimelineInstrument(ofxOceanodeTimelineInstrument& out){
    // Numeric controls only (a trigger t_gate is not a held gate).
    // The timeline asks for this several times a frame, so names are compared
    // ASCII case-insensitively in place: ofToLower builds a std::locale per
    // call, which made this lookup most of a frame on large patches.
    auto sameName = [](const std::string& a, const char* b){
        const size_t n = std::strlen(b);
        if(a.size() != n) return false;
        for(size_t i = 0; i < n; ++i){
            char c = a[i];
            if(c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if(c != b[i]) return false;
        }
        return true;
    };
    auto find = [this, &sameName](std::initializer_list<const char*> names) -> ofxOceanodeAbstractParameter* {
        for(const char* name : names){
            for(auto& entry : getParameterGroup()){
                if(!sameName(entry->getName(), name)) continue;
                auto parameter = std::dynamic_pointer_cast<ofxOceanodeAbstractParameter>(entry);
                if(!parameter) continue;
                const std::string type = parameter->valueType();
                if(type == typeid(float).name() || type == typeid(std::vector<float>).name() ||
                   type == typeid(int).name() || type == typeid(std::vector<int>).name()) return parameter.get();
            }
        }
        return nullptr;
    };
    out.gate = find({"gate"});
    out.pitch = find({"pitch", "note", "midinote"});
    if(out.gate == nullptr || out.pitch == nullptr) return false;
    out.velocity = find({"velocity", "vel"});
    out.voices = numChannels.get();
    return true;
}
#endif

void scSynthdef::requestTransportAnchor(){
    transportFollower.reset();
    transportForceHard = true;
}

// The synth's clock stays inside SuperCollider, sample accurate; each anchor
// says "at this instant the transport is at this beat, moving this fast" and
// goes out timetagged (scTransportSync.h). The beat is sent in two parts so a
// long session keeps its precision in float32 (OceanodeTransport.phase).
void scSynthdef::sendTransportAnchors(){
    if(!transportAware || !syncToTransport.get() || synths.empty() || waitingForSynthdef) return;
    const auto anchors = transportFollower.poll(getFrameTransportState());
    for(const auto& a : anchors){
        const double beat = std::max(0.0, a.beat);
        const double hi = std::floor(beat / 1024.0) * 1024.0;
        // Crossing into the next 1024-beat block rebases the position: a jump
        // for the synth too (between jumps it never lets its position go back)
        const bool hard = a.discontinuity || transportForceHard || hi != transportLastHi;
        transportForceHard = false;
        transportLastHi = hi;
        transportAnchorId = transportAnchorId % (1 << 20) + 1;
        if(hard) transportHardId = transportHardId % (1 << 20) + 1;
        bool pending = false;
        scTransportSync::AnchorScope scope(a);
        const auto stateLock = ofxSCServer::lockState();
        for(auto synthServer : synths){
            ofxSCSynth* synth = synthServer.second;
            if(synth == nullptr) continue;
            // Sets stored on a synth not confirmed yet would go out with its
            // creation: untimed, and unseen by the synth as a change.
            if(!synth->isCreated()){ pending = true; continue; }
            scSynthControlBatch controls(synth, synthServer.first);
            controls.set("tsync", 1.0f);
            controls.set("tbpm", a.bpm);
            controls.set("trate", a.playing ? a.bpm / 60.0f : 0.0f);
            controls.set("tposhi", static_cast<float>(hi));
            controls.set("tposlo", static_cast<float>(beat - hi));
            controls.set("thard", static_cast<float>(transportHardId));
            controls.set("tanchor", static_cast<float>(transportAnchorId));   // last: starts the new anchor
            controls.send();
        }
        if(pending) requestTransportAnchor();
    }
}

// OceanodeTime turns beats into seconds inside the synth, at the tempo sent
// here: on every change of the transport's tempo (automation included), sync
// or no sync. Synced, the anchors send it too, timetagged; the same value.
void scSynthdef::sendTempo(bool force){
    if(!tempoAware || synths.empty() || waitingForSynthdef) return;
    const float bpm = std::max(1.0f, getFrameTransportState().current.bpm);
    if(!force && bpm == sentTempo) return;
    sentTempo = bpm;
    const auto stateLock = ofxSCServer::lockState();
    for(auto synthServer : synths) synthServer.second->set("tbpm", bpm);
}

// A preset saved before a time control had its Sec / Beats switch loads in
// seconds, as it was saved, also into a node that was left on Beats.
void scSynthdef::presetRecallBeforeSettingParameters(ofJson& json){
    loadBeforeConnections(json);
    for(const auto& name : tempoUnitParams){
        if(!getParameterGroup().contains(name)) continue;
        const auto key = getParameterGroup().get(name).getEscapedName();
        if(!json.contains(key)) json[key] = 0;
    }
}

void scSynthdef::update(ofEventArgs &e){
    sendTempo(false);
    sendTransportAnchors();
    followTypeBuild();
    if(pendingTriggerRestores.empty()) return;
    const uint64_t frame = ofGetFrameNum();
    std::vector<PendingTriggerRestore> due;
    auto notYet = std::stable_partition(pendingTriggerRestores.begin(), pendingTriggerRestores.end(),
        [frame](const PendingTriggerRestore& restore){ return restore.frame >= frame; });
    due.assign(std::make_move_iterator(notYet), std::make_move_iterator(pendingTriggerRestores.end()));
    pendingTriggerRestores.erase(notYet, pendingTriggerRestores.end());
    for(auto& restore : due) restore.resend(true);
}

void scSynthdef::resizeAudioInputs(){
    // The visible patch exists independently of the server-side build. In
    // particular, preset wires must resolve while compilation awaits approval.
    if(synthdefName != "AudioMerge") return;
    const int count = getParameter<int>("nInputs");
    suppressInputRefresh = true;
    while(inputs.size() > count) removeInput(int(inputs.size()) - 1);
    while(inputs.size() < count) addInput("In" + ofToString(inputs.size() + 1));
    suppressInputRefresh = false;
    std::vector<std::string> order = {"On"};
    for(int i = 1; i <= count; ++i) order.push_back("In" + ofToString(i));
    order.insert(order.end(), {"N Chan", "nInputs", "Out"});
    getParameterGroup().reorder(order);
    parameterGroupChanged.notify(this);
}

void scSynthdef::replaceSynths(){
    const auto stateLock = ofxSCServer::lockState();
    std::vector<std::pair<ofxSCServer*, ofxSCSynth*>> replaced;
    for(auto &synth : synths){
        replaced.emplace_back(synth.first, synth.second);
        synth.second = new ofxSCSynth(getSynthdefFilename(), synth.first);
    }
    builtSynthdef = getSynthdefFilename();
    builtNumChannels = numChannels;
    builtVariables = lastVariableValues;
    sendCacheEpoch++;
    resendParams.notify();
    for(auto &[server, oldSynth] : replaced){
        ofxSCSynth *newSynth = synths[server];
        for(auto &[name, state] : audioRateState[server]){
            newSynth->set(name + "_sel", state.first);
            newSynth->mapan(name + "_ar", state.second, MAX_NODE_CHANNELS);
        }
        const bool wasLatency = server->getBLatency();
        if(!oldSynth->isCreated()) server->setBLatency(true);
        // A missing default may have kept this synth entirely uncreated.
        const bool hasTarget = oldSynth->isCreated() || oldSynth->nodeID != 0;
        newSynth->createAndRun(hasTarget ? 4 : 0, hasTarget ? oldSynth->nodeID : 1,
                              shouldRun(server));
        server->setBLatency(wasLatency);
        delete oldSynth;
    }
    if(synthdefName == "AudioMerge") for(auto& output : outputs) output = output;
}

bool scSynthdef::isSynthdefCompiled(const std::string& defName) const {
    if(synthDescription.filepath.empty()) return true;
    const std::string folder = ofFilePath::getEnclosingDirectory(synthDescription.filepath, false);
    return ofFile::doesFileExist(ofFilePath::join(folder, defName + ".scsyndef"), false);
}

std::string scSynthdef::synthdefFile(const std::string& defName) const {
    if(synthDescription.filepath.empty()) return {};
    return ofFilePath::join(ofFilePath::getEnclosingDirectory(synthDescription.filepath, false), defName + ".scsyndef");
}

std::vector<std::string> scSynthdef::requiredSynthdefFiles(){
    // What buildSynth() will make: the current build, or while that one is
    // being compiled the one still running
    std::vector<std::string> files;
    for(const auto& defName : {getSynthdefFilename(), builtSynthdef}){
        const std::string file = synthdefFile(defName);
        if(file.empty() || !ofFile::doesFileExist(file, false)) continue;
        if(std::find(files.begin(), files.end(), file) == files.end()) files.push_back(file);
    }
    return files;
}

bool scSynthdef::isSynthdefLoaded(const std::string& defName) const {
    const std::string file = synthdefFile(defName);
    return file.empty() || scSynthdefCompiler::get().isLoaded(file, liveServers());
}

void scSynthdef::waitForSynthdefLoad(const std::string& defName){
    // As while a build is compiled: the synths took parameters sized for the
    // count that was asked for, so they are paused until they are replaced
    // (a few milliseconds: one file to read)
    waitingForSynthdef = true;
    for(auto &synth : synths) synth.second->run(false);
    scSynthdefCompiler::get().load(this, defName, synthdefFile(defName), liveServers(), [this, defName](scSynthdefCompiler::Result){
        if(!waitingForSynthdef || getSynthdefFilename() != defName) return;   // superseded
        waitingForSynthdef = false;
        variableChanged = true;
        numChannels = numChannels;   // read by now: build it
    });
}

void scSynthdef::waitForSynthdef(const std::string& defName){
    waitingForSynthdef = true;
    for(auto &synth : synths) synth.second->run(false);

    scSynthdefCompiler::Target target;
    target.synthName = synthdefName;
    target.defName = defName;
    target.numChannels = synthdefBuildChannels();
    for(auto &variable : synthDescription.variables){
        target.variables.push_back(lastVariableValues[variable.first]);
    }
    target.synthFolder = ofFilePath::getEnclosingDirectory(synthDescription.filepath, false);
    scSynthdefCompiler::get().request(this, target, [this, defName](scSynthdefCompiler::Result result){
        // Superseded by a later change: that one has its own request.
        if(!waitingForSynthdef || getSynthdefFilename() != defName) return;
        waitingForSynthdef = false;
        if(result == scSynthdefCompiler::Result::Ready){
            variableChanged = true;
            numChannels = numChannels; // now compiled: build it
        }else{
            revertToBuiltSynthdef();
        }
    });
}

void scSynthdef::revertToBuiltSynthdef(){
    if(!isSynthdefCompiled(builtSynthdef)){
        // No valid fallback on first creation: keep the node silent after a
        // declined/failed build instead of immediately prompting again.
        waitingForSynthdef = true;
        return;
    }
    for(auto &[name, value] : builtVariables){
        lastVariableValues[name] = value;
        setVariableValueSilently(name, value);
    }
    // Replaces the paused synths too: they took parameters sized for the
    // count that was asked for.
    variableChanged = true;
    numChannels = builtNumChannels;
}

void scSynthdef::activate(){
    transportFollower.requestAnchor();   // its clock stood still while it was off
    if(waitingForSynthdef) return;
    for(auto &synth : synths) synth.second->run(synthOn && !isGraphSuspended(synth.first));
}

void scSynthdef::deactivate(){
    for(auto &synth : synths) synth.second->run(false);
}

bool scSynthdef::shouldRun(ofxSCServer* server){
    return getActive() && synthOn && !waitingForSynthdef && !isGraphSuspended(server);
}

// Mixer Pro "Mute Pauses Sources" (scNode.h)
void scSynthdef::applyGraphSuspended(ofxSCServer* server, bool suspended){
    setGraphSuspendedFlag(server, suspended);
    applyAudioEnabled(server);
}

void scSynthdef::applyAudioEnabled(ofxSCServer* server){
    auto synth = synths.find(server);
    if(synth != synths.end())
        synth->second->run(shouldRun(server));
    transportFollower.requestAnchor();   // a paused synth's clock stands still
}

void scSynthdef::buildSynth(ofxSCServer* server){
    const auto stateLock = ofxSCServer::lockState();
    if(!waitingForSynthdef && !isSynthdefCompiled(getSynthdefFilename()))
        waitForSynthdef(getSynthdefFilename());
    // While a definition is being compiled, keep building what exists.
    if(!waitingForSynthdef) builtSynthdef = getSynthdefFilename();
    synths[server] = new ofxSCSynth(builtSynthdef, server);
    sendCacheEpoch++;
}

void scSynthdef::createSynth(ofxSCServer* server){
    const auto stateLock = ofxSCServer::lockState();
    if(synths.count(server) == 0 || !isSynthdefCompiled(builtSynthdef)) return;
    resendParams.notify();
    synths[server]->createAndRun(0, 1, shouldRun(server));
}

void scSynthdef::moveSynthBefore(ofxSCServer* server, int nodeID){
    const auto stateLock = ofxSCServer::lockState();
    if(synths.count(server) == 0) return;
    // The synth already exists and holds every parameter it was sent: only
    // the bus wiring can have changed with the graph. A full resendParams here
    // re-sent every parameter of every node (on every server) for each cable
    // change anywhere in the patch.
    resendBusesToSynth(server);
    synths[server]->moveBefore(nodeID);
}

void scSynthdef::resendBusesToSynth(ofxSCServer* server){
    const auto stateLock = ofxSCServer::lockState();
    auto synthIt = synths.find(server);
    if(synthIt == synths.end() || synthIt->second == nullptr) return;
    ofxSCSynth* synth = synthIt->second;
    synth->set("inChannels", numChannels);
    auto& serverInputBuses = inputBuses[server];
    for(int i = 0; i < inputs.size(); i++){
        auto bus = serverInputBuses.find(i);
        if(bus != serverInputBuses.end()){
            synth->set(ofToLower(inputs[i].getName()), bus->second);
        }
    }
    auto& serverOutputBuses = outputBuses[server];
    for(int i = 0; i < outputs.size(); i++){
        auto bus = serverOutputBuses.find(outputs[i]->getIndex());
        if(bus != serverOutputBuses.end()){
            synth->set(ofToLower(outputs[i].getName()), bus->second);
        }
    }
}

void scSynthdef::free(ofxSCServer* server){
    const auto stateLock = ofxSCServer::lockState();
    bypassedOutputBuses.erase(server);
    if(synths.count(server) == 1){
        synths[server]->free();
        delete synths[server];
        synths.erase(server);
    }
    sendCacheEpoch++;
}

void scSynthdef::freeAll(){
    const auto stateLock = ofxSCServer::lockState();
    while(!synths.empty()) free(synths.begin()->first);
    sendCacheEpoch++;
}

void scSynthdef::setOutputBus(ofxSCServer* server, int index, int bus){
    outputBuses[server][index] = bus;
    for(int i = 0; i < outputs.size(); i++){
        if(outputs[i]->getIndex() == index){
            string paramName = ofToLower(outputs[i].getName());
            if(synths.count(server) != 0){
                synths[server]->set(paramName, bus);
            }
        }
    }
}

void scSynthdef::setInputBus(ofxSCServer* server, scNode* node, int bus){
    for(int i = 0; i < inputs.size(); i++){
        // several inputs from one multi-output source: each takes its own port's bus
        const nodePort& wiring = scNode::getGraphInputPort();
        const bool thisPort = wiring.getNodeRef() == nullptr || inputs[i].get() == wiring;
        if(inputs[i]->getNodeRef() == node && thisPort){
            inputBuses[server][i] = bus;
            string paramName = ofToLower(inputs[i].getName());
            if(synths.count(server) != 0){
                synths[server]->set(paramName, bus);
            }
        }
    }
    auto args = std::make_tuple(server, node, bus);
    setAudioRateBusAssignment.notify(args);
}

void scSynthdef::resetInputBusses(ofxSCServer* server, int targetBus){
    inputBuses[server].clear();   // also in Voice Mode, where there is no single synth
    if(synths.count(server) == 0) return;
    for(int i = 0; i < inputs.size(); i++){
        string paramName = ofToLower(inputs[i].getName());
        synths[server]->set(paramName, targetBus);
    }
    auto args = std::make_pair(server, targetBus);
    resetAudioRateBusAssignments.notify(args);
}

int scSynthdef::getOutputBusIndex(ofxSCServer* server, int index){
    if(!synthOn){
        auto node = bypassedOutputBuses.find(server);
        if(node != bypassedOutputBuses.end() && node->second.count(index)) return node->second.at(index);
    }
    // -1 = unknown, never 0 (the hardware output): consumers that fall back
    // on this bus would otherwise read and feed back the master
    auto perServer = outputBuses.find(server);
    if(perServer == outputBuses.end()) return -1;
    auto bus = perServer->second.find(index);
    return bus == perServer->second.end() ? -1 : bus->second;
}

int scSynthdef::getLastSynthID(ofxSCServer* server){
    if(synths.count(server) == 0) return -1;
    return synths[server]->nodeID;
}

synthdefDesc scSynthdef::readAndCreateSynthdef(string file){
    ofBuffer fileBuffer = ofBufferFromFile(file);
    
    auto lineIterator = fileBuffer.getLines().begin();
    std::string lineString = (*lineIterator);
    ofStringReplace(lineString, "var ", "");
    ofStringReplace(lineString, " ", "");
    ofStringReplace(lineString, ";", "");
    vector<string> vars = ofSplitString(lineString, ",");
    
    //next line
    lineIterator++;
    
    //o
    bool varFound = false;
    while(!varFound){
        if(ofStringTimesInString(*lineIterator, "o = ") == 1){
            varFound = true;
        }
        lineIterator++;
    }
    string oarray = *lineIterator;
    while((*++lineIterator) != "];"){
        oarray += (*lineIterator);
    }
    ofStringReplace(oarray, "\t", "");
    ofStringReplace(oarray, " ", "");
    vector<string> odata = ofSplitString(oarray, ",");
    for(int i = 0; i < odata.size(); i++){
        if(ofStringTimesInString(odata[i], "\"") > 0){
            ofStringReplace(odata[i], "\"", "");
        }else{
            odata[i] = "p[" + ofToString(i) + "]";
        }
    }
    
    //p
    lineIterator++;
    lineIterator++;
    // skip event line
    vector<vector<string>> pStringData;
    string array;
    while((*++lineIterator) != "];"){
        if(ofStringTimesInString(*lineIterator, "//") == 1){
            ofStringReplace(array, " [ ", "");
            ofStringReplace(array, " ], ", "");
            ofStringReplace(array, " ]", "");
            ofStringReplace(array, "\t", "");
            ofStringReplace(array, "\'", "");
            ofStringReplace(array, "\'", "");
            ofStringReplace(array, " ", "");
            string arrayId = ofSplitString(array, ",").front();
            array.erase(0, arrayId.length()+1);
            pStringData.resize(ofToInt(arrayId)+1);
            pStringData[ofToInt(arrayId)] = ofSplitString(array, ",");
            array = "";
        }else{
            array += (*lineIterator);
        }
    }
    ofStringReplace(array, " [ ", "");
    ofStringReplace(array, " ], ", "");
    ofStringReplace(array, " ]", "");
    ofStringReplace(array, "\t", "");
    ofStringReplace(array, "\'", "");
    ofStringReplace(array, "\'", "");
    ofStringReplace(array, " ", "");
    string arrayId = ofSplitString(array, ",").front();
    array.erase(0, arrayId.length()+1);
    pStringData.resize(ofToInt(arrayId)+1);
    pStringData[ofToInt(arrayId)] = ofSplitString(array, ",");
    
    
    // Numeric arrays are archive objects too, not key/value dictionaries.
    // ControlSpec defaults (ChannelMapper/DBAP) can refer to these objects.
    auto isNumericArray = [](const vector<string>& values){
        if(values.empty()) return false;
        for(const auto& value : values){
            if(value == "nil") continue;
            char* end = nullptr;
            std::strtod(value.c_str(), &end);
            if(end == value.c_str() || *end != '\0') return false;
        }
        return true;
    };
    vector<map<string, string>> pdata;
    pdata.resize(pStringData.size());
    for(int i = 0; i < pStringData.size(); i++){
        if(pStringData[i].size() == 0 || isNumericArray(pStringData[i])) continue;
        if(ofStringTimesInString(pStringData[i][0], ":")){
            for(auto comb : pStringData[i]){
                auto split = ofSplitString(comb, ":");
                if(split[0] != "nil")
                    pdata[i][split[0]] = split[1];
             }
        }else if (pStringData[i].size()>=2) //
		{
            for(int j = 0; j < pStringData[i].size(); j = j+2){
                if(pStringData[i][j] != "nil")
                    pdata[i][pStringData[i][j]] = pStringData[i][j+1];
            }
        }
		else ofLog()<< "readAndCreateSynthdef : Error in file : " << file;
    }
    
    std::function<string(string)> getStringFromData = [odata, pdata, pStringData, isNumericArray, &getStringFromData](string checkvalue) -> string{
        if(ofStringTimesInString(checkvalue, "o[")){
            checkvalue.erase(0, 2); //remove o[
            checkvalue.erase(checkvalue.length()-1); //remove ]
            return getStringFromData(odata[ofToInt(checkvalue)]);
        }else if(ofStringTimesInString(checkvalue, "p[")){
            checkvalue.erase(0, 2); //remove o[
            checkvalue.erase(checkvalue.length()-1); //remove ]
            const int index = ofToInt(checkvalue);
            if(index < 0 || index >= pStringData.size() || !isNumericArray(pStringData[index])) return "";
            string values;
            for(const auto& value : pStringData[index]){
                if(!values.empty()) values += ",";
                values += value == "nil" ? "0" : value;
            }
            return values;
        }
        return checkvalue;
    };
    
    std::function<std::map<string, string>(string)> getMapFromData = [odata, pdata, &getMapFromData](string checkvalue) -> std::map<string, string>{
        if(ofStringTimesInString(checkvalue, "o[")){
            checkvalue.erase(0, 2); //remove o[
            checkvalue.erase(checkvalue.length()-1); //remove ]
            return getMapFromData(odata[ofToInt(checkvalue)]);
        }else if(ofStringTimesInString(checkvalue, "p[")){
            checkvalue.erase(0, 2); //remove o[
            checkvalue.erase(checkvalue.length()-1); //remove ]
            return pdata[ofToInt(checkvalue)];
        }
        return map<string, string>();
    };
    
    //We are interested in pdata[1]?
    synthdefDesc currentDescription;
    currentDescription.filepath = file;
    currentDescription.name = getStringFromData(pdata[1]["name"]);
    currentDescription.type = getStringFromData(pdata[1]["type"]);
    currentDescription.description = getStringFromData(pdata[1]["description"]);
    ofStringReplace(currentDescription.description, "_", " ");
    ofStringReplace(currentDescription.description, "|", ",");
    currentDescription.category = getStringFromData(pdata[1]["category"]);
    vector<string> variableNames = ofSplitString(getStringFromData(pdata[1]["variables"]), ":");
    vector<string> variableDimensions = ofSplitString(getStringFromData(pdata[1]["variableDimensions"]), ":");
    if(!variableNames.empty() && variableNames.size() == variableDimensions.size() && variableNames[0] != ""){
        currentDescription.variables.resize(variableNames.size());
        for(int i = 0; i < currentDescription.variables.size(); i++){
            currentDescription.variables[i] = std::make_pair(variableNames[i], ofToInt(variableDimensions[i]));
        }
        // "64:8", or nothing in metadata written before variables had defaults
        const vector<string> variableDefaults = ofSplitString(getStringFromData(pdata[1]["variableDefaults"]), ":");
        if(variableDefaults.size() == variableNames.size() && variableDefaults[0] != ""){
            for(const auto& value : variableDefaults) currentDescription.variableDefaults.push_back(ofToInt(value));
        }
    }
    if(pdata.size() > 5){
        const auto specsEvent = getMapFromData(pdata[1]["specs"]);
        const auto array = specsEvent.find("array");
        const auto specsList = array == specsEvent.end() ? map<string, string>() : getMapFromData(array->second);
        for(auto spec : specsList){
            currentDescription.params[spec.first] = getMapFromData(spec.second);
            // Resolve literal/array defaults as well as units through archive references.
            currentDescription.params[spec.first]["default"] = getStringFromData(currentDescription.params[spec.first]["default"]);
            currentDescription.params[spec.first]["units"] = getStringFromData(currentDescription.params[spec.first]["units"]);
        }
    }
    return currentDescription;
}

string scSynthdef::getSynthdefFilename(){
    string filename = synthdefName + ofToString(numChannels);
    for(auto variable : synthDescription.variables){
        filename += "_" + ofToString(variableValue(variable.first));
    }
    return filename + typeBuildSuffix(filename);
}
