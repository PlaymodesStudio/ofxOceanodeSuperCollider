//
//  scSynthdefOutputs.h
//  ofxOceanodeSuperCollider
//
//  How many channels a compiled SynthDef writes to one of its outputs, read
//  from the .scsyndef itself. Every node output owns 128 buses, and nothing in
//  a SynthDef's metadata says how many of them it fills: N Chan is not it
//  (Panner13_2 writes 2, a mixer writes its own count). The Output node uses
//  this to run an output synth as wide as its signal instead of 128 channels.
//
//  The answer is only given when it is certain: every audio-rate Out,
//  OffsetOut, ReplaceOut or XOut whose bus is the output's control, taken
//  directly. A bus worked out from that control (out + 2) is not followed, and
//  the answer is then "unknown": a width that is too small would cut channels
//  off without a word.
//
//  Standard library only, so that it can be tested on its own
//  (tools/tests/synthdef_outputs_test.cpp).
//

#ifndef scSynthdefOutputs_h
#define scSynthdefOutputs_h

#include <atomic>
#include <cstdint>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace scSynthdefOutputs {

namespace detail {

struct Reader {
    const std::vector<unsigned char>& data;
    size_t pos = 0;
    bool ok = true;
    explicit Reader(const std::vector<unsigned char>& d) : data(d) {}
    bool need(size_t n) { if(!ok || pos + n > data.size()) ok = false; return ok; }
    int32_t i32() { if(!need(4)) return 0; uint32_t v = ((uint32_t)data[pos] << 24) | ((uint32_t)data[pos+1] << 16) | ((uint32_t)data[pos+2] << 8) | data[pos+3]; pos += 4; return (int32_t)v; }
    int16_t i16() { if(!need(2)) return 0; uint16_t v = (uint16_t)((data[pos] << 8) | data[pos+1]); pos += 2; return (int16_t)v; }
    int     i8()  { if(!need(1)) return 0; return (signed char)data[pos++]; }
    std::string pstring() { if(!need(1)) return {}; size_t n = data[pos++]; if(!need(n)) return {}; std::string s(data.begin() + pos, data.begin() + pos + n); pos += n; return s; }
    void skip(size_t n) { if(need(n)) pos += n; }
};

struct UGen {
    std::string name;
    int rate = 0, special = 0;
    std::vector<std::pair<int, int>> inputs;   // (ugen, output); ugen -1 = a constant
};

inline bool isControl(const std::string& name) {
    return name == "Control" || name == "LagControl" || name == "TrigControl" || name == "AudioControl";
}

// Whether what this input carries is worked out from the control
inline bool dependsOn(const std::vector<UGen>& ugens, std::pair<int, int> input, int control, std::vector<signed char>& memo) {
    if(input.first < 0 || input.first >= (int)ugens.size()) return false;
    const UGen& u = ugens[input.first];
    if(isControl(u.name)) return u.special + input.second == control;
    signed char& known = memo[input.first];
    if(known >= 0) return known == 1;
    known = 0;   // a UGen is listed after its inputs: no cycles
    for(const auto& in : u.inputs) if(dependsOn(ugens, in, control, memo)) { known = 1; break; }
    return known == 1;
}

// The first definition in the file; -1 when the file is not one this reads,
// or when the width cannot be told for certain; -2 when it cannot be opened.
inline int read(const std::string& file, const std::string& control) {
    std::ifstream in(file, std::ios::binary);
    if(!in) return -2;                             // not there (yet): not remembered
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Reader r(data);
    if(r.i32() != 0x53436766) return -1;          // "SCgf"
    if(r.i32() != 2) return -1;                    // version 2 only
    if(r.i16() < 1) return -1;
    r.pstring();
    const int numConstants = r.i32();
    if(!r.ok || numConstants < 0) return -1;
    r.skip((size_t)numConstants * 4);
    const int numParams = r.i32();
    if(!r.ok || numParams < 0) return -1;
    r.skip((size_t)numParams * 4);
    const int numNames = r.i32();
    if(!r.ok || numNames < 0) return -1;
    int controlIndex = -1;
    for(int i = 0; i < numNames && r.ok; i++) {
        const std::string name = r.pstring();
        const int index = r.i32();
        if(name == control) controlIndex = index;
    }
    if(!r.ok || controlIndex < 0) return -1;
    const int numUGens = r.i32();
    if(!r.ok || numUGens < 0 || (size_t)numUGens > data.size()) return -1;
    std::vector<UGen> ugens((size_t)numUGens);
    for(auto& u : ugens) {
        u.name = r.pstring();
        u.rate = r.i8();
        const int numInputs = r.i32(), numOutputs = r.i32();
        u.special = r.i16();
        if(!r.ok || numInputs < 0 || numOutputs < 0 || (size_t)numInputs > data.size() || (size_t)numOutputs > data.size()) return -1;
        u.inputs.resize((size_t)numInputs);
        for(auto& input : u.inputs) { input.first = r.i32(); input.second = r.i32(); }
        r.skip((size_t)numOutputs);
        if(!r.ok) return -1;
    }

    std::vector<signed char> memo(ugens.size(), -1);
    int width = -1;
    for(const auto& u : ugens) {
        const bool xout = u.name == "XOut";
        if(!(u.name == "Out" || u.name == "OffsetOut" || u.name == "ReplaceOut" || xout)) continue;
        if(u.rate != 2 || u.inputs.empty()) continue;          // audio rate only
        const auto bus = u.inputs[0];
        const bool direct = bus.first >= 0 && bus.first < (int)ugens.size() && isControl(ugens[bus.first].name)
                            && ugens[bus.first].special + bus.second == controlIndex;
        if(!direct) {
            if(dependsOn(ugens, bus, controlIndex, memo)) return -1;   // out + something: not followed
            continue;                                                    // another output's, or a fixed bus
        }
        const int channels = (int)u.inputs.size() - (xout ? 2 : 1);
        if(channels > width) width = channels;
    }
    return width > 0 ? width : -1;
}

struct Cache {
    std::mutex mutex;
    std::map<std::string, int> widths;
};
inline Cache& cache() { static Cache c; return c; }

} // namespace detail

// Channels the SynthDef in `file` writes at the bus its control `control`
// holds ("out"), or -1 when that cannot be told for certain. Read once per
// file and control; forget() after SynthDefs were rebuilt.
// `missing` (optional): set when the file could not be read, which is not
// remembered (it may be installed later).
inline int width(const std::string& file, const std::string& control, bool* missing = nullptr) {
    if(missing != nullptr) *missing = false;
    if(file.empty() || control.empty()) return -1;
    auto& c = detail::cache();
    const std::string key = file + "\n" + control;
    {
        std::lock_guard<std::mutex> lock(c.mutex);
        auto found = c.widths.find(key);
        if(found != c.widths.end()) return found->second;
    }
    const int result = detail::read(file, control);
    if(result == -2) { if(missing != nullptr) *missing = true; return -1; }
    std::lock_guard<std::mutex> lock(c.mutex);
    c.widths[key] = result;
    return result;
}

// Counts the forget() calls: what a caller remembers of width() holds while
// this stays the same.
inline std::atomic<uint64_t>& generation() { static std::atomic<uint64_t> g{1}; return g; }

inline void forget() {
    auto& c = detail::cache();
    std::lock_guard<std::mutex> lock(c.mutex);
    c.widths.clear();
    ++generation();
}

} // namespace scSynthdefOutputs

#endif /* scSynthdefOutputs_h */
