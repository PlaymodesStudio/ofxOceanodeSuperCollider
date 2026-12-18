#include "../../../audio/scSynthControlBatch.h"
//
//  scPulsarBox.h
//  ofxOceanodeSuperCollider
//
//  PulsarBox: pulsar synthesis (Curtis Roads), with the nuPG table library
//  (Marcin Pietruszewski, MIT).
//
//  • Every voice emits pulses at its Fundamental (below ~20 Hz a rhythm, above
//    a pitch). Each pulse holds 1..4 formant layers: a pulsaret table read at
//    the layer's formant (Hz, or a ratio of the fundamental) under an envelope
//    table lasting Cycles periods of the formant. The formant sets where the
//    spectrum peaks, the fundamental the harmonics under that peak, Cycles the
//    peak's width (fewer cycles: a wider, brighter peak).
//  • Masking removes pulses: Probability, Burst / Rest and a Sieve of up to 32
//    steps. Every pulse can land on another output (Voice, Cycle, Random,
//    Layer), with per-pulse jitter of rate, formant, level and output.
//  • Synths: one PulsarBox_<voices>_<outputs> (synthdefs/Defaults/PulsarBox,
//    stock GrainBuf). The 8 tables (4 layers x pulsaret / envelope) are held
//    here as 2048 points and written into the server's buffers with /b_setn.
//  • GUI: the node shows Show / Voices / Outputs and what is published
//    (Fundamental and Levels by default). The window shows what is heard: the
//    masking pattern, the pulse train and one pulse drawn from the very tables
//    and values sent, and the pulsar's spectrum (formant peaks over the
//    harmonics). Right-click a control there to publish it to the node.
//  • Modulation: the shared LFOs / envelopes / routing (scModulation), in a
//    group before the synth; targets per voice: Pitch, Formant, Cycles, Level,
//    Probability, Pan (any other control: right-click it, Modulate with). An
//    envelope routed to Level replaces the ASR (a VCA, on the Gate).
//  • Preset bank: data/nodeSnapshots/PulsarBox/Presets.
//

#pragma once
#include "../shared/scDroneMode.h"
#include "../shared/scVoicePool.h"

#include "../../../scNode.h"
#include "../shared/scKeyboardPiano.h"
#include "../shared/scConfigurationMorph.h"
#include "../../../ui/scTimelineMenu.h"
#include "ofxSCSynth.h"
#include "ofxSCBuffer.h"
#include "ofxSCBus.h"
#include "ofxSCGroup.h"
#include "ofxSCServer.h"
#include "../shared/scModulation.h"
#include "../shared/scAudioParam.h"
#include "../shared/scGlobalPitch.h"
#include "../../../timing/scScheduledInputs.h"
#include "../../../ui/scEnvelopeCurve.h"
#include "../shared/scSnapshots.h"
#include "../shared/scBoxMacroMorph.h"
#include "../../../ui/scDropdowns.h"
#include "ofxOceanodeShared.h"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <vector>

class serverManager;

namespace pulsarbox {

constexpr int TABLE_N = 2048;

inline const std::vector<std::string>& pulsaretNames(){
    static const std::vector<std::string> n = {"Sine", "Sine x2", "Sine x3", "Saw", "Square", "Triangle",
                                               "Pulse 25%", "Sinc", "Spike", "Noise"};
    return n;
}
inline const std::vector<std::string>& envelopeNames(){
    static const std::vector<std::string> n = {"Hann", "Gauss", "Expodec", "Rexpodec", "Rect", "Trapezoid",
                                               "Tukey", "Blackman", "Linear Decay"};
    return n;
}
inline const std::vector<std::string>& formantModeNames(){ static const std::vector<std::string> n = {"Hz", "x Fund"}; return n; }
inline const std::vector<std::string>& panModeNames(){ static const std::vector<std::string> n = {"Voice", "Cycle", "Random", "Layer"}; return n; }

inline bool isBuiltin(const std::string& name, bool envelope){
    const auto& names = envelope ? envelopeNames() : pulsaretNames();
    return std::find(names.begin(), names.end(), name) != names.end();
}

// A built-in table, n points over one cycle (pulsaret) or the whole pulse (envelope)
inline std::vector<float> builtin(const std::string& name, bool envelope, int n = TABLE_N){
    constexpr float pi = 3.14159265358979f;
    std::vector<float> t(n);
    uint32_t seed = 22222;
    for(int i = 0; i < n; i++){
        const float x = float(i) / n;                    // pulsaret: one period, 0..1 excluded
        const float e = float(i) / (n - 1);              // envelope: 0..1 included
        float y = 0;
        if(!envelope){
            if(name == "Sine x2") y = std::sin(2 * pi * 2 * x);
            else if(name == "Sine x3") y = std::sin(2 * pi * 3 * x);
            else if(name == "Saw") y = 1.0f - 2.0f * x;
            else if(name == "Square") y = x < 0.5f ? 1.0f : -1.0f;
            else if(name == "Triangle") y = x < 0.25f ? 4 * x : x < 0.75f ? 2 - 4 * x : 4 * x - 4;
            else if(name == "Pulse 25%") y = x < 0.25f ? 1.0f : -1.0f / 3.0f;
            else if(name == "Sinc"){ const float u = (x - 0.5f) * 16 * pi; y = std::abs(u) < 1e-6f ? 1.0f : std::sin(u) / u; }
            else if(name == "Spike"){ const float u = (x - 0.5f) * 40; y = std::exp(-u * u); }
            else if(name == "Noise"){ seed = seed * 1664525u + 1013904223u; y = (seed >> 8) / float(1 << 24) * 2 - 1; }
            else y = std::sin(2 * pi * x);
        } else {
            if(name == "Gauss"){ const float u = (e - 0.5f) * 6; y = std::exp(-0.5f * u * u); }
            else if(name == "Expodec") y = std::exp(-6 * e) * std::min(1.0f, e * 200);
            else if(name == "Rexpodec") y = std::exp(-6 * (1 - e)) * std::min(1.0f, (1 - e) * 200);
            else if(name == "Rect") y = 1;
            else if(name == "Trapezoid") y = std::min({1.0f, e * 5, (1 - e) * 5});
            else if(name == "Tukey") y = e < 0.25f ? 0.5f - 0.5f * std::cos(4 * pi * e) : e > 0.75f ? 0.5f - 0.5f * std::cos(4 * pi * (1 - e)) : 1;
            else if(name == "Blackman") y = 0.42f - 0.5f * std::cos(2 * pi * e) + 0.08f * std::cos(4 * pi * e);
            else if(name == "Linear Decay") y = (1 - e) * std::min(1.0f, e * 200);
            else y = 0.5f - 0.5f * std::cos(2 * pi * e);
        }
        t[i] = y;
    }
    return t;
}

inline uint16_t rd16(const unsigned char* p){ return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t rd32(const unsigned char* p){ return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

// First channel of a WAV (8/16/24/32-bit PCM or 32-bit float), empty if unreadable
inline std::vector<float> readWav(const std::string& path){
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if(!file) return {};
    const size_t size = size_t(file.tellg());
    if(size < 44 || size > 64 * 1024 * 1024) return {};
    std::vector<unsigned char> b(size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(b.data()), std::streamsize(size));
    if(!file || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) return {};
    uint16_t format = 0, channels = 0, bits = 0;
    size_t data = 0, dataSize = 0;
    for(size_t i = 12; i + 8 <= size;){
        const size_t len = rd32(b.data() + i + 4), body = i + 8;
        if(!std::memcmp(b.data() + i, "fmt ", 4) && len >= 16 && body + 16 <= size){
            format = rd16(b.data() + body);
            channels = rd16(b.data() + body + 2);
            bits = rd16(b.data() + body + 14);
            if(format == 0xFFFE && len >= 26 && body + 26 <= size) format = rd16(b.data() + body + 24);
        }
        if(!std::memcmp(b.data() + i, "data", 4)){ data = body; dataSize = std::min(len, size - body); break; }
        i = body + len + (len & 1);
    }
    const int width = bits / 8;
    if(!data || channels < 1 || width < 1) return {};
    if(!((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32))) return {};
    const size_t frames = dataSize / (size_t(width) * channels);
    std::vector<float> out(frames);
    for(size_t f = 0; f < frames; f++){
        const unsigned char* p = b.data() + data + f * width * channels;
        float x;
        if(format == 3) std::memcpy(&x, p, 4);
        else if(bits == 8) x = (int(p[0]) - 128) / 128.0f;
        else if(bits == 16) x = int16_t(rd16(p)) / 32768.0f;
        else if(bits == 24){ int32_t v = int32_t(p[0] | (p[1] << 8) | (p[2] << 16)); if(v & 0x800000) v |= ~0xffffff; x = v / 8388608.0f; }
        else x = int32_t(rd32(p)) / 2147483648.0f;
        out[f] = std::isfinite(x) ? x : 0.0f;
    }
    return out;
}

inline std::vector<float> resample(const std::vector<float>& v, int n){
    std::vector<float> out(n, 0.0f);
    if(v.empty()) return out;
    for(int i = 0; i < n; i++){
        const float p = float(i) * (v.size() - 1) / std::max(1, n - 1);
        const size_t a = size_t(p), c = std::min(a + 1, v.size() - 1);
        out[i] = v[a] + (v[c] - v[a]) * (p - a);
    }
    return out;
}

inline void normalize(std::vector<float>& v){
    float peak = 0;
    for(float x : v) peak = std::max(peak, std::abs(x));
    if(peak > 1e-6f) for(float& x : v) x /= peak;
}

// Linear interpolation: a pulsaret wraps (x = cycles), an envelope holds (x = 0..1)
inline float wrapRead(const std::vector<float>& t, double x){
    const double p = (x - std::floor(x)) * t.size();
    const size_t a = size_t(p) % t.size(), c = (a + 1) % t.size();
    return t[a] + (t[c] - t[a]) * float(p - std::floor(p));
}
inline float clampRead(const std::vector<float>& t, double x){
    const double p = std::clamp(x, 0.0, 1.0) * (t.size() - 1);
    const size_t a = size_t(p), c = std::min(a + 1, t.size() - 1);
    return t[a] + (t[c] - t[a]) * float(p - a);
}

inline std::string noteName(float hz){
    if(hz < 16.0f) return "";
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int m = int(std::round(69.0f + 12.0f * std::log2(hz / 440.0f)));
    return std::string(names[((m % 12) + 12) % 12]) + ofToString(m / 12 - 1);
}

inline std::string timeText(float s){
    if(s >= 1.0f) return ofToString(s, 2) + " s";
    if(s >= 0.01f) return ofToString(s * 1000.0f, 1) + " ms";
    return ofToString(s * 1000.0f, 2) + " ms";
}

// Text <-> value for the typed-value popup ("0.2" or "0.1, 0.5, 0.9")
inline std::string toText(float v){ return ofToString(v); }
inline std::string toText(int v){ return ofToString(v); }
inline std::string toText(bool v){ return v ? "1" : "0"; }
inline std::string toText(const std::string& v){ return v; }
template<typename T>
std::string toText(const std::vector<T>& v){
    std::string s;
    for(size_t i = 0; i < v.size(); i++) s += (i ? ", " : "") + ofToString(v[i]);
    return s;
}
inline void fromText(const std::string& s, float& v){ v = ofToFloat(s); }
inline void fromText(const std::string& s, int& v){ v = ofToInt(s); }
inline void fromText(const std::string& s, bool& v){ v = ofToBool(s) || ofToInt(s) != 0; }
inline void fromText(const std::string& s, std::string& v){ v = s; }
template<typename T>
void fromText(const std::string& s, std::vector<T>& v){
    v.clear();
    for(auto& item : ofSplitString(s, ",", true, true)){ T x; fromText(item, x); v.push_back(x); }
}

template<typename T>
T valueFor(const std::vector<T>& v, int i, T fallback){ return v.empty() ? fallback : v[i % v.size()]; }

inline ImU32 layerColor(int g, float alpha = 1.0f){
    static const float c[4][3] = {{0.33f, 0.86f, 0.82f}, {0.95f, 0.64f, 0.34f}, {0.70f, 0.55f, 0.96f}, {0.55f, 0.88f, 0.42f}};
    return ImGui::GetColorU32(ImVec4(c[g][0], c[g][1], c[g][2], alpha));
}

} // namespace pulsarbox

class scPulsarBox : public scNode {
    scKeyboardPiano keyboardPiano;
public:
    // its window (SC Mixer Pro's "Go to origin synth window" opens and focuses it)
    std::string getWindowTitle() override { return (canvasID == "Canvas" ? "" : canvasID + "/") + "PulsarBox " + ofToString(getNumIdentifier()); }
    ofParameter<bool>* getWindowToggle() override { return &showWindow; }
private:
public:
    static constexpr int MAX_VOICES = 8;     // PulsarBox_<v>_<o>: v = 1..8
    static constexpr int MAX_OUTPUTS = 16;   //                    o = 1..16
    static constexpr int LAYERS = 4;
    static constexpr int SIEVE_MAX = 32;
    static constexpr int TABLE_N = pulsarbox::TABLE_N;

    explicit scPulsarBox(std::vector<serverManager*>);

    ~scPulsarBox() override;

    // ════════════════════════════════════════════════════════════════════════
    // Setup
    // ════════════════════════════════════════════════════════════════════════

    void setup() override;

    // ════════════════════════════════════════════════════════════════════════
    // Frame
    // ════════════════════════════════════════════════════════════════════════

    void update(ofEventArgs&) override;

    void draw(ofEventArgs&) override;

    // ════════════════════════════════════════════════════════════════════════
    // scNode
    // ════════════════════════════════════════════════════════════════════════

    void buildSynth(ofxSCServer* server) override;
    void createSynth(ofxSCServer* server) override;
    void free(ofxSCServer* server) override;
    void setOutputBus(ofxSCServer* server, int index, int bus) override;
    int getOutputBusIndex(ofxSCServer* server, int index) override;
    void moveSynthBefore(ofxSCServer* server, int nodeID) override;
    int getLastSynthID(ofxSCServer* server) override;
    void setInputBus(ofxSCServer* server, scNode* node, int bus) override;
    void resetInputBusses(ofxSCServer* server, int) override;
    // Every top-level node of the box on `server`: running only while the node
    // is activated, switched On and heard (scNode::runsOn)
    void applyRunState(ofxSCServer* server);
    void activate() override { for(auto& [s, st] : states) applyRunState(s); }
    void deactivate() override { for(auto& [s, st] : states) applyRunState(s); }
    // The On switch and Mixer Pro "Mute Pauses Sources" (scNode.h)
    void applyGraphSuspended(ofxSCServer* server, bool suspended) override;
    // A published LFO output is read back from the server: keep running
    bool keepsGraphAlive() const override { return mod.hasLfoOutputs(); }
    void resendParametersForNRT() override;
    void setBpm(float bpm) override { mod.setBpm(bpm); currentBpm = bpm; }

    // ════════════════════════════════════════════════════════════════════════
    // Presets
    // ════════════════════════════════════════════════════════════════════════

    void presetSave(ofJson& json) override;
    void loadBeforeConnections(ofJson& json) override;
    void presetRecallBeforeSettingParameters(ofJson& json) override { loadBeforeConnections(json); }
#ifdef OFXOCEANODE_HAS_TIMELINE_INSTRUMENT
    // Gate (its level is the velocity) and Pitch, one note per voice
    bool getTimelineInstrument(ofxOceanodeTimelineInstrument& out) override;
#endif
    void presetRecallAfterSettingParameters(ofJson& json) override;

    // ── MacroMixer: a saved sound blends on the running synths ─────────────
    MorphKeys morphKeys() const override;
    MorphHint morphHint(const ofxOceanodeAbstractParameter& p) const override;
    bool morphCheck(const ofJson& target, std::string& reason) const override;
    bool morphBegin(const ofJson& target, std::string& reason) override;
    void morphApply(float t, bool switched) override { macroMorph.apply(snaps, t, switched); }
    void morphEnd(bool completed) override { macroMorph.end(snaps, completed); }

private:
    // ════════════════════════════════════════════════════════════════════════
    // Synth values
    // ════════════════════════════════════════════════════════════════════════

    struct RenderBank {
        ofxSCSynth* synth=nullptr;
        float weight=1;
        std::map<std::string,std::vector<float>> sent;
        int mappedPitch=-2;   // the pitch cable bus last mapped
    };
    struct ServerState {
        std::map<std::pair<int,int>,RenderBank> banks;
        ofxSCSynth* synth = nullptr;
        int outBus = -1;
        int builtVoices = 0, builtOutputs = 0, builtLayers = 0;
        std::array<ofxSCBuffer*, 2 * LAYERS> bufs{};   // layer g: pulsaret 2g, envelope 2g + 1
        bool bufsPending = false;
        float allocTime = 0;
        std::array<std::vector<float>, 2 * LAYERS> sentTables;
        std::map<std::string, std::vector<float>> sent;
        // modulation: a group at the head (gates, LFOs and envelopes, then routes)
        ofxSCGroup* modGroup = nullptr;
        ofxSCGroup* modSources = nullptr;
        ofxSCGroup* modRoutes = nullptr;
        ofxSCSynth* gateS = nullptr;   // ModGate<voices> (pooled: ModGateAlloc<voices>_<n()>): the gates the envelopes follow
        std::string gateDef;           // the def gateS was made from
        int gateInputs = 1;            // its inputs (voices() then)
        ofxSCBus* gateBus = nullptr;   // audio, 16
        ofxSCBus* poolPitch = nullptr; // audio, MAX_VOICES: the pool voices' pitches (ModGateAlloc \pitchout)
        bool builtPooled = false;      // the banks were built at the pool's size
        std::vector<float> sentPoolPitch;   // the allocator's \pitch last sent
        bool modCreated = false;
    };

    std::shared_ptr<ofxOceanodeAbstractParameter> voiceCountHandle;
    bool soundDriven(const std::string& key) const;
    static constexpr const char* bankMetadata="_pulsarConfigurations";
    scConfigurationMorph::Weights bankWeights;
    float bankRetireAt=-1;
    int bankCapacity=0;
    std::vector<scConfigurationMorph::Field> bankFields() const;
    static void clearBanks(ServerState& st);
    int voices() const { return std::clamp(std::max(numVoices.get(),bankCapacity), 1, MAX_VOICES); }
    // Extra Voices (scVoicePool): voices() stays the Gate / Pitch inputs (the
    // timeline, the piano, the allocator's inputs); pooled, the synths run
    // n() = min(8, 2 x inputs) voices and ModGateAlloc hands each new note the
    // next one, its pitch through \pitch_ar. Not while droning or at 8 voices.
    // The bank keys stay in inputs (snapshots, the configuration morph own
    // them): bankVoices(v, pooled) is a bank's synth size. What goes to a
    // running synth follows how it was built (st.builtPooled), not the live switch.
    int nIn() const { return voices(); }
    bool allocating() const { return scVoicePool::active(extraVoices.get(), !ampGated(), nIn(), MAX_VOICES); }
    int n() const { return scVoicePool::size(allocating(), nIn(), MAX_VOICES); }
    static int bankVoices(int v, bool pooled) { return pooled ? std::min(MAX_VOICES, 2 * v) : v; }
    std::string bankDef(int v, int l, bool pooled) const { return "PulsarBox_" + ofToString(bankVoices(v, pooled)) + "_" + ofToString(outputs()) + "_" + ofToString(l); }
    static bool isAlloc(const std::string& gateDef) { return gateDef.rfind("ModGateAlloc", 0) == 0; }
    std::string gateDef() const { return allocating() ? scVoicePool::def(nIn(), n()) : "ModGate" + ofToString(voices()); }
    // The allocator's pitch per input (MIDI notes before \tr, as the synth's \fund path)
    std::vector<float> poolPitches() const;
    int outputs() const { return std::clamp(numOutputs.get(), 1, MAX_OUTPUTS); }
    int layers() const { return std::clamp(numLayers.get(), 1, LAYERS); }
    std::string defName() const;
    // "Load Only Used SynthDefs": of the folder's 512 builds (voices x
    // outputs x layers) only the 32 of this Outputs count are loaded. A morph
    // plays several voices / layers builds at once and changes them while
    // playing, so those are all there; a new Outputs count waits for its own
    // (synthdefsReady) before the structure changes.
    std::vector<std::string> requiredSynthdefFiles() override;
    bool synthdefsReady();
    bool synthdefsAsked = false;
    // The Amp Envelope controls note playback unless Drone is enabled.
    bool ampGated() const { return !drone.get(); }
    // 1 - Drone's activation: a snapshot morph to / from Drone crossfades the envelope
    float ampGatedAmount() const { return 1.0f - snaps.morph.activation(drone); }

    float voiceFund(int v) const;
    float shiftFactor() const { return std::pow(2.0f, formantShift.get() / 12.0f); }
    float layerHz(int g, float fund) const;
    float layerCycles(int g) const { return std::max(0.01f, cycles[g].get() * cyclesScale.get()); }
    int sieveLength() const { return std::clamp(int(sieve.get().size()), 1, SIEVE_MAX); }
    bool sieveStep(int j) const;
    // Pulse j (0 = the first) survives the sieve and burst / rest
    bool pulseOn(int j) const;

    template<class P> std::vector<float> bankValues(const P& p,int n) const {
        std::vector<float> out(n);for(int v=0;v<n;++v)out[v]=mod.voiceValue(p,v);return out;
    }
    std::map<std::string, std::vector<float>> synthValues(const ServerState& st,int V) const;

    void sendAll(ofxSCServer* server, bool force, bool includeGate=false);

    // Preserve every contributing graph, including during a reversed or stored
    // morph. A zero-weight graph stays alive until its output lag has settled.
    void applyStructure();

    // ════════════════════════════════════════════════════════════════════════
    // Modulation (the shared LFOs, envelopes and routing)
    // ════════════════════════════════════════════════════════════════════════

    enum { TGT_PITCH, TGT_FORMANT, TGT_CYCLES, TGT_LEVEL, TGT_PROB, TGT_PAN, NUM_TARGETS };

    template<typename T>
    void regMod(ofParameter<T>& p, std::function<void()> send){
        addPublishAction(p);
        listeners.push(p.newListener([send](T&){ send(); }));
    }
    void setupModulation();
    void createGate(ofxSCServer* server, ServerState& st);
    // A scheduled note (inside its timetag): only what a note changes.
    void sendNotes(bool gateChanged);
    void sendGate(ofxSCServer* server, ServerState& st, bool notesOnly=false);
    void createMod(ofxSCServer* server, ServerState& st);
    void freeMod(ofxSCServer* server, ServerState& st, bool sendFree);
    // 0: Fundamental, 1: Pitch (values), 2: Pitch (a cable)
    int pitchMode(ofxSCServer* server) const;
    void sendModArgs(ofxSCServer* server, ServerState& st);
    void loadModulation(const ofJson& json);

    // Saved before the Amp Envelope: an envelope routed to Level replaced the
    // ASR (it was the VCA); it becomes the Amp Envelope, played Gated
    void migrateAmpEnvelope(const ofJson& json);

    // ════════════════════════════════════════════════════════════════════════
    // Tables
    // ════════════════════════════════════════════════════════════════════════

    std::string relativeToData(const std::string& path) const;
    std::string resolvePath(const std::string& name) const;
    // 2048 points, peak 1 (the default table if the name is unknown or unreadable)
    const std::vector<float>& tableFor(const std::string& name, bool envelope);
    bool tableFailed(const std::string& name, bool envelope) const;
    void refreshTables();

    // One buffer per table, allocated once per server; written when scsynth has them
    void ensureBuffers(ofxSCServer* server);
    void uploadTables(ofxSCServer* server, bool force);

    void scanLibrary();

    // ════════════════════════════════════════════════════════════════════════
    // View: what the synth makes, computed from the same values and tables
    // ════════════════════════════════════════════════════════════════════════

    static constexpr int TRAIN_COLS = 480, PULSE_COLS = 300, SPEC_POINTS = 240;
    struct LayerView { bool on = false; float hz = 0, dur = 0, delay = 0, amp = 0, overlap = 0; };
    struct View {
        float fund = 110, period = 1.0f / 110, train = 0, pulse = 0;   // train / pulse: shown spans (s)
        std::array<LayerView, LAYERS> layer;
        std::array<std::vector<float>, LAYERS> trainLo, trainHi, ghostLo, ghostHi, pulseLo, pulseHi, pulseEnv;
        float trainPeak = 1, pulsePeak = 1;
        std::vector<float> specHz, specDb;   // the spectrum of one pulse
        std::vector<uint8_t> pattern;        // 1 on, 0 sieve, 2 rest
    } view;

    float grain(int g, const LayerView& l, double t) const;

    void computeView();

    // ════════════════════════════════════════════════════════════════════════
    // Publishing window controls into the node (as in GrainBox / AdditiveBox)
    // ════════════════════════════════════════════════════════════════════════

    struct PublishAction {
        std::string key;
        ofAbstractParameter* param = nullptr;
        bool isVector = false;
        std::function<std::shared_ptr<ofxOceanodeAbstractParameter>()> publish;
        std::function<void(ofJson&)> save;
        std::function<void(const ofJson&)> load;
        std::function<void()> reset;
        std::function<std::string()> valueText;
        std::function<void(const std::string&)> applyText;
    };

    template<typename T>
    void addPublishAction(ofParameter<T>& parameter, std::vector<std::string> dropdown = {}){
        auto* p = &parameter;
        const std::string key = parameter.getEscapedName();
        PublishAction a;
        a.key = key;
        a.param = p;
        a.isVector = std::is_same<T, std::vector<float>>::value || std::is_same<T, std::vector<int>>::value;
        a.publish = [this, p, dropdown]() -> std::shared_ptr<ofxOceanodeAbstractParameter> {
            auto handle = addParameter(*p);
            if(!dropdown.empty()) handle->setDropdownOptions(dropdown);
            return handle;
        };
        a.save = [key, p](ofJson& json){ json[key] = p->get(); };
        a.load = [p](const ofJson& value){ try { p->set(value.get<T>()); } catch(...) {} };
        const T initial = p->get();
        a.reset = [p, initial](){ p->set(initial); };
        a.valueText = [p](){ return pulsarbox::toText(p->get()); };
        a.applyText = [p](const std::string& text){ T v; pulsarbox::fromText(text, v); p->set(v); };
        publishActions.push_back(std::move(a));
    }

    void initializePublishActions();
    const PublishAction* findPublishAction(const std::string& key) const;
    bool isPublished(const std::string& key) const { return publishedHandles.count(key) != 0; }
    bool hasPublishedConnection(const std::string& key) const;
    bool publishByKey(const std::string& key);
    bool unpublishByKey(const std::string& key);
    void syncPublished(const std::vector<std::string>& keys);
    void controlMenu(const std::string& key);

    // ════════════════════════════════════════════════════════════════════════
    // Snapshots and named presets (data/nodeSnapshots/PulsarBox/Presets): the sound as json
    // ════════════════════════════════════════════════════════════════════════

    // Played, not part of a sound: a preset leaves them as they are
    bool notInPresets(const std::string& key) const;
    // The sound (a snapshot / a named preset): Voices, every control a preset holds, the modulation
    ofJson captureSound() const;
    // A saved patch as a sound: the same keys, in the controls' own format
    // (Oceanode saves a published control as a string, a one-value vector as a number)
    static ofJson nativeValue(const ofAbstractParameter& p, const ofJson& v){ return scBoxMacroMorph::nativeValue(p, v); }
    ofJson snapshotOf(const ofJson& j) const;
    // Every control back to its default, then the sound's values; the synth
    // is replaced once afterwards if the voice count changed
    void loadSound(const ofJson& jsonSaved);
    // Numbers and evaluated tables glide; graph configurations use temporary
    // weighted banks so resizing never replaces a contributing graph.
    void applySound(const ofJson& aSaved, const ofJson& bSaved, float t, bool sw);
    const ofJson* modSource = nullptr;   // the routing switched to (a blend's side)
    float currentBpm = 120.0f;

    // ════════════════════════════════════════════════════════════════════════
    // Window
    // ════════════════════════════════════════════════════════════════════════

    void drawWindow();

    void drawHeader();

    // ── The views ──────────────────────────────────────────────────────────
    void drawViews(float w, float h);

    static void panel(ImDrawList* dl, ImVec2 o, ImVec2 s, const std::string& title, const std::string& sub);

    void drawPatternLane(ImDrawList* dl, ImVec2 o, ImVec2 s);

    void drawTrain(ImDrawList* dl, ImVec2 o, ImVec2 s);

    void drawPulse(ImDrawList* dl, ImVec2 o, ImVec2 s);

    void drawSpectrum(ImDrawList* dl, ImVec2 o, ImVec2 s);

    // ── Controls ───────────────────────────────────────────────────────────
    bool sliderFloat(ofParameter<float>& p, const char* format = "%.3f", bool logarithmic = false, const char* label = nullptr);
    bool sliderInt(ofParameter<int>& p, const char* label = nullptr);
    bool sliderVector(ofParameter<std::vector<float>>& p, const char* format = "%.3f", bool logarithmic = false);
    bool combo(ofParameter<int>& p, const std::vector<std::string>& options);
    static void heading(const char* title){ ImGui::TextDisabled("%s", title); ImGui::Separator(); }

    // A table thumbnail; a click opens the browser for it
    void tableThumb(int g, int kind, ImVec2 size);

    void drawFormantsTab();

    // The Envelopes tab's lead card: Drone and the Amp Envelope
    void drawAmpCard(float cw);

    void drawPulseTab();

    void drawMaskingTab();

    void drawSieveEditor();

    void drawSpaceTab();

    // The outputs on a ring, and where the next pulses of the viewed voice land
    void drawOutputRing(ImVec2 size);

    // ── Table browser ──────────────────────────────────────────────────────
    void drawTableBrowser();

    // ════════════════════════════════════════════════════════════════════════
    // Members
    // ════════════════════════════════════════════════════════════════════════

    // Node
    ofParameter<bool> showWindow;
    ofParameter<int> numVoices, numOutputs;
    // Pulse / voice
    ofParameter<std::vector<float>> fundamental, levels, gate, pitchP;
    scScheduledInputs noteInputs;    // the timeline's notes, timetagged
    scAudioParam gateIn, pitchIn;
    bool pitchTouched = false;
    void refreshOutputs() { for(auto& output : scNode::outputs) output = output; }
    ofParameter<float> transpose, glide, attack, release, volume, rateJitter;
    ofParameter<float> decay, sustain, attackCurve, decayCurve, releaseCurve;
    ofParameter<bool> drone;
    ofParameter<bool> extraVoices;   // "Extra Voices": a voice pool (scVoicePool), default off
    float ampGatedSent = -1;
    // Formants
    ofParameter<int> numLayers;
    ofParameter<float> formantShift, cyclesScale, formantJitter, levelJitter;
    std::array<ofParameter<int>, LAYERS> formantMode;
    std::array<ofParameter<float>, LAYERS> formantHz, formantRatio, cycles, layerLevel, layerDelay, layerPan;
    std::array<ofParameter<std::string>, LAYERS> pulsaret, envelope;
    // Masking
    ofParameter<float> probability;
    ofParameter<int> burst, rest;
    ofParameter<std::vector<int>> sieve;
    // Space
    ofParameter<int> panMode;
    ofParameter<float> rotate, panJitter;

    // State
    std::map<ofxSCServer*, ServerState> states;
    std::array<std::array<std::vector<float>, 2>, LAYERS> tables;   // [layer][pulsaret, envelope]
    std::map<std::string, std::vector<float>> tableCache;
    std::set<std::string> failedTables;
    bool controlsDirty = true, tablesDirty = false, structureDirty = false, viewDirty = true, modDirty = false;
    scModulation mod;
    float lastViewTime = -1;
    int viewVoice = 0;
    float viewHeight = 330.0f;
    int pendingDialog = 0;
    int sievePaint = 1, euclidHits = 3;

    // Table browser
    bool browseOpen = false;
    int browseLayer = 0, browseKind = 0;
    std::string browseHover;
    std::vector<std::string> library;
    bool libraryScanned = false;
    std::array<char, 96> librarySearch{};

    // Publishing and presets
    std::vector<PublishAction> publishActions;
    std::vector<std::string> publishedKeys;
    scTimelineMenu timeline;              // "Add to Timeline" from the window
    std::map<std::string, std::shared_ptr<ofxOceanodeAbstractParameter>> publishedHandles;
    bool publishedSeparatorAdded = false;
    // Snapshots and named presets (data/nodeSnapshots/PulsarBox/Presets): scSnapshots
    scSnapshots snaps;
    scBoxMacroMorph macroMorph;           // a MacroMixer morph: the start, the arrival
    bool loadingBankPreset = false;   // a whole sound is being set (structure changes wait)

    ofEventListeners listeners;
};
