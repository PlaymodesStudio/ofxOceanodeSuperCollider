#pragma once
//
//  scAudioDecode.h
//  ofxOceanodeSuperCollider
//
//  Decodes an audio file for SlicerBox, SampleBox and DrumKitBox (on a
//  worker thread): a mono mixdown, what scsynth should read, and optionally
//  the spectral flux SlicerBox finds its transients in. Include it only from
//  the .cpp that decodes (it brings AudioToolbox); headers use
//  scDecodedAudio.h.
//

#include "scDecodedAudio.h"
#include "ofUtils.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>

#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#endif

namespace scAudioDecode {

namespace detail {
inline std::string lower(std::string s){
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return std::tolower(c); });
    return s;
}

// 32-bit float WAV
inline bool writeWav(const std::string& path, const std::vector<float>& interleaved, int channels, float sampleRate){
    std::ofstream out(path, std::ios::binary);
    if(!out) return false;
    auto u32 = [&](uint32_t v){ out.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v){ out.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t dataBytes = (uint32_t)(interleaved.size() * sizeof(float));
    out.write("RIFF", 4); u32(36 + dataBytes); out.write("WAVE", 4);
    out.write("fmt ", 4); u32(16); u16(3); u16((uint16_t)channels); u32((uint32_t)sampleRate);
    u32((uint32_t)(sampleRate * channels * 4)); u16((uint16_t)(channels * 4)); u16(32);
    out.write("data", 4); u32(dataBytes);
    out.write(reinterpret_cast<const char*>(interleaved.data()), dataBytes);
    return (bool)out;
}

// In-place radix-2 FFT
inline void fft(std::vector<std::complex<float>>& a){
    const int n = (int)a.size();
    for(int i = 1, j = 0; i < n; i++){
        int bit = n >> 1;
        for(; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if(i < j) std::swap(a[i], a[j]);
    }
    for(int len = 2; len <= n; len <<= 1){
        const float angle = -2.0f * (float)M_PI / len;
        const std::complex<float> step(std::cos(angle), std::sin(angle));
        for(int i = 0; i < n; i += len){
            std::complex<float> w(1.0f, 0.0f);
            for(int j = 0; j < len / 2; j++){
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= step;
            }
        }
    }
}
}

// The file at path, decoded. A file scsynth cannot read itself (or with more
// than two channels) is written to tmpDir as a WAV of its first two channels.
// analyse = false skips the spectral flux (no transients wanted).
inline scDecodedAudio decodeFile(std::string path, std::string tmpDir, bool analyse = true){
    namespace fs = std::filesystem;
    scDecodedAudio a;
    a.path = path;
#ifdef __APPLE__
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8*)path.c_str(), (CFIndex)path.size(), false);
    if(!url){ a.error = "bad path"; return a; }
    ExtAudioFileRef file = nullptr;
    OSStatus status = ExtAudioFileOpenURL(url, &file);
    CFRelease(url);
    if(status != noErr || !file){ a.error = "cannot open this file as audio"; return a; }

    AudioStreamBasicDescription format{};
    UInt32 size = sizeof(format);
    ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileDataFormat, &size, &format);
    const int channels = std::max(1, (int)format.mChannelsPerFrame);
    a.sampleRate = format.mSampleRate > 0 ? (float)format.mSampleRate : 44100.0f;

    AudioStreamBasicDescription client{};
    client.mSampleRate = format.mSampleRate;
    client.mFormatID = kAudioFormatLinearPCM;
    client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    client.mBitsPerChannel = 32;
    client.mChannelsPerFrame = channels;
    client.mFramesPerPacket = 1;
    client.mBytesPerFrame = 4 * channels;
    client.mBytesPerPacket = 4 * channels;
    if(ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client) != noErr){
        ExtAudioFileDispose(file);
        a.error = "cannot decode this file";
        return a;
    }
    std::vector<float> interleaved;
    std::vector<float> chunk(8192 * channels);
    while(true){
        AudioBufferList list;
        list.mNumberBuffers = 1;
        list.mBuffers[0].mNumberChannels = channels;
        list.mBuffers[0].mDataByteSize = (UInt32)(chunk.size() * sizeof(float));
        list.mBuffers[0].mData = chunk.data();
        UInt32 frames = 8192;
        if(ExtAudioFileRead(file, &frames, &list) != noErr || frames == 0) break;
        interleaved.insert(interleaved.end(), chunk.begin(), chunk.begin() + frames * channels);
    }
    ExtAudioFileDispose(file);
    a.frames = (int)(interleaved.size() / channels);
    if(a.frames < 2){ a.error = "the file holds no audio"; return a; }

    a.mono.resize(a.frames);
    for(int f = 0; f < a.frames; f++){
        float sum = 0;
        for(int c = 0; c < channels; c++) sum += interleaved[(size_t)f * channels + c];
        a.mono[f] = sum / channels;
    }

    // scsynth reads WAV / AIFF / FLAC itself; anything else (and more than two
    // channels) goes to it as a temporary WAV of the first two
    a.channels = std::min(channels, 2);
    const std::string ext = detail::lower(fs::path(path).extension().string());
    const bool readable = ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
    if(readable && channels <= 2){
        a.playPath = path;
    }else{
        std::vector<float> played((size_t)a.frames * a.channels);
        for(int f = 0; f < a.frames; f++)
            for(int c = 0; c < a.channels; c++) played[(size_t)f * a.channels + c] = interleaved[(size_t)f * channels + c];
        std::error_code ec;
        fs::create_directories(tmpDir, ec);
        a.playPath = (fs::path(tmpDir) / ("slicerbox_" + ofToString(std::hash<std::string>{}(path)) + ".wav")).string();
        if(!detail::writeWav(a.playPath, played, a.channels, a.sampleRate)){ a.error = "cannot write " + a.playPath; return a; }
    }

    if(!analyse) return a;
    // Spectral flux of the mixdown: how much each band grows from one hop to
    // the next, on a log magnitude (onsets of quiet and loud sounds alike)
    const int N = a.fluxSize, H = a.fluxHop;
    std::vector<float> window(N);
    for(int i = 0; i < N; i++) window[i] = 0.5f - 0.5f * std::cos(2.0f * (float)M_PI * i / (N - 1));
    std::vector<float> prev(N / 2, 0.0f), mag(N / 2);
    std::vector<std::complex<float>> frame(N);
    for(int start = 0; start + N <= a.frames; start += H){
        for(int i = 0; i < N; i++) frame[i] = std::complex<float>(a.mono[start + i] * window[i], 0.0f);
        detail::fft(frame);
        float flux = 0;
        for(int k = 1; k < N / 2; k++){
            mag[k] = std::log1p(100.0f * std::abs(frame[k]));
            flux += std::max(0.0f, mag[k] - prev[k]);
        }
        prev = mag;
        a.flux.push_back(flux);
    }
    const float peak = a.flux.empty() ? 0.0f : *std::max_element(a.flux.begin(), a.flux.end());
    if(peak > 0) for(auto& v : a.flux) v /= peak;
#else
    a.error = "decoding audio files is only implemented on macOS";
#endif
    return a;
}

}
