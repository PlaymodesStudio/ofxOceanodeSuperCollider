//
//  scFloatWav.h
//  ofxOceanodeSuperCollider
//
//  Writing 32-bit float WAV files, in one place: the files scsynth reads
//  with /b_allocRead (wavetables, data tables, decoded samples, bakes) and
//  the renders' mixes. Header only, standard library only.
//
//    write()        a whole file from samples in memory (16-byte fmt chunk)
//    writeHeader()  the header of a file whose samples the caller streams
//                   after it (18-byte fmt and a fact chunk, as float data
//                   wants)
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ostream>
#include <string>
#include <vector>

namespace scFloatWav {

inline void le16(std::ostream& out, std::uint16_t value) {
    const unsigned char raw[2] = {(unsigned char)(value & 0xFF), (unsigned char)(value >> 8)};
    out.write(reinterpret_cast<const char*>(raw), 2);
}
inline void le32(std::ostream& out, std::uint32_t value) {
    const unsigned char raw[4] = {(unsigned char)(value & 0xFF), (unsigned char)((value >> 8) & 0xFF),
                                  (unsigned char)((value >> 16) & 0xFF), (unsigned char)(value >> 24)};
    out.write(reinterpret_cast<const char*>(raw), 4);
}

// `samples` interleaved floats of `channels` channels. False when the file cannot be written.
inline bool write(const std::string& path, const float* data, std::size_t samples, int channels, int sampleRate) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if(!out) return false;
    const std::uint32_t dataBytes = (std::uint32_t)(samples * 4);
    out.write("RIFF", 4); le32(out, 36 + dataBytes); out.write("WAVE", 4);
    out.write("fmt ", 4); le32(out, 16);
    le16(out, 3);                                                   // IEEE float
    le16(out, (std::uint16_t)channels);
    le32(out, (std::uint32_t)sampleRate);
    le32(out, (std::uint32_t)(sampleRate * channels * 4));          // byte rate
    le16(out, (std::uint16_t)(channels * 4));                       // block align
    le16(out, 32);                                                  // bits per sample
    out.write("data", 4); le32(out, dataBytes);
    out.write(reinterpret_cast<const char*>(data), (std::streamsize)dataBytes);
    return (bool)out;
}
inline bool write(const std::string& path, const std::vector<float>& interleaved, int channels, int sampleRate) {
    return write(path, interleaved.data(), interleaved.size(), channels, sampleRate);
}

// The bytes of riffSize for `frames` frames with writeHeader's chunks: over
// 0xFFFFFFFF the file cannot be a WAV.
inline std::uint64_t riffSize(std::uint64_t frames, int channels) {
    return 4 + (8 + 18) + (8 + 4) + (8 + frames * (std::uint64_t)channels * 4ull);
}
// The header of a file of `frames` frames; the samples follow.
inline void writeHeader(std::ostream& out, int channels, std::uint32_t sampleRate, std::uint64_t frames) {
    out.write("RIFF", 4);
    le32(out, (std::uint32_t)riffSize(frames, channels));
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    le32(out, 18);
    le16(out, 3);                                                   // WAVE_FORMAT_IEEE_FLOAT
    le16(out, (std::uint16_t)channels);
    le32(out, sampleRate);
    le32(out, sampleRate * (std::uint32_t)channels * 4u);
    le16(out, (std::uint16_t)(channels * 4u));                      // block align
    le16(out, 32);
    le16(out, 0);                                                   // no extra format bytes
    out.write("fact", 4);
    le32(out, 4);
    le32(out, (std::uint32_t)frames);
    out.write("data", 4);
    le32(out, (std::uint32_t)(frames * (std::uint64_t)channels * 4ull));
}

} // namespace scFloatWav
