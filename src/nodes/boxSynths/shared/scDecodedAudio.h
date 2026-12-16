#pragma once
//
//  scDecodedAudio.h
//  ofxOceanodeSuperCollider
//
//  An audio file decoded on a worker thread (scAudioDecode::decodeFile, in
//  scAudioDecode.h): SlicerBox, SampleBox and DrumKitBox. Only the type, so
//  the node headers stay free of AudioToolbox.
//

#include <string>
#include <vector>

struct scDecodedAudio {
    std::string path;           // as chosen
    std::string playPath;       // what scsynth reads (the file, or a temporary WAV)
    std::vector<float> mono;    // mixdown, for the waveform and the transients
    int channels = 0;           // of the played file: 1 or 2
    int frames = 0;
    float sampleRate = 44100;
    std::vector<float> flux;    // spectral flux per hop (onset strength), 0..1
    int fluxHop = 256, fluxSize = 1024;
    std::string error;
};
