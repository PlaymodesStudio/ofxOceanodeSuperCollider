//
//  ofxOceanodeSuperColliderControllerWav.inl
//  ofxOceanodeSuperCollider
//
//  ofxOceanodeSuperColliderController: float WAV helpers for the renders (sum, trim, DC offset).
//  Part of ofxOceanodeSuperColliderController.cpp, included at its end (one translation unit: the
//  anonymous helpers and statics there are visible here). Not compiled on its own.
//

bool ofxOceanodeSuperColliderController::sumFloatWavs(const std::vector<std::string>& inputs,
                                                      const std::string& output){
    if(inputs.empty()) return false;

    std::vector<std::ifstream> files;
    std::vector<floatWavLayout> layouts;
    files.reserve(inputs.size());
    layouts.reserve(inputs.size());
    for(const auto& path : inputs){
        files.emplace_back(path, std::ios::binary);
        floatWavLayout layout;
        if(!files.back().is_open() || !readFloatWavLayout(files.back(), layout)){
            ofLogWarning("ofxOceanodeSuperColliderController")
                << "WAV mix: cannot read " << path << " as a 32-bit float WAV";
            return false;
        }
        layouts.push_back(layout);
    }

    const std::uint16_t channels = layouts.front().channels;
    const std::uint32_t sampleRate = layouts.front().sampleRate;
    std::uint64_t frames = 0;
    for(std::size_t i = 0; i < layouts.size(); i++){
        if(layouts[i].channels != channels || layouts[i].sampleRate != sampleRate){
            ofLogWarning("ofxOceanodeSuperColliderController")
                << "WAV mix: " << inputs[i] << " has " << layouts[i].channels << " channels at "
                << layouts[i].sampleRate << " Hz, but " << inputs.front() << " has "
                << channels << " at " << sampleRate << " Hz";
            return false;
        }
        frames = std::max(frames, layouts[i].frames);
    }

    // RIFF with an 18-byte fmt chunk and a fact chunk, which is what the
    // format asks of anything that is not integer PCM.
    const std::uint64_t dataBytes = frames * (std::uint64_t)channels * 4ull;
    const std::uint64_t riffSize = 4 + (8 + 18) + (8 + 4) + (8 + dataBytes);
    if(riffSize > 0xFFFFFFFFull){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "WAV mix: " << output << " would pass the 4 GB limit of a WAV file";
        return false;
    }

    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if(!out.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV mix: cannot write " << output;
        return false;
    }
    out.write("RIFF", 4);
    writeLE32(out, (std::uint32_t)riffSize);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeLE32(out, 18);
    writeLE16(out, 3);                                  // WAVE_FORMAT_IEEE_FLOAT
    writeLE16(out, channels);
    writeLE32(out, sampleRate);
    writeLE32(out, sampleRate * (std::uint32_t)channels * 4u);
    writeLE16(out, (std::uint16_t)(channels * 4u));     // block align
    writeLE16(out, 32);
    writeLE16(out, 0);                                  // no extra format bytes
    out.write("fact", 4);
    writeLE32(out, 4);
    writeLE32(out, (std::uint32_t)frames);
    out.write("data", 4);
    writeLE32(out, (std::uint32_t)dataBytes);

    for(std::size_t i = 0; i < files.size(); i++){
        files[i].clear();
        files[i].seekg(layouts[i].dataStart, std::ios::beg);
    }

    // Each server's own safety clip keeps it at full scale or below, but the
    // device adds them after that, so the sum can go past it -- exactly as it
    // does live. The float file keeps it; converting to fixed point would not.
    double peak = 0.0;
    const std::size_t blockFrames = 16384;
    std::vector<float> sum(blockFrames * channels);
    std::vector<float> block(blockFrames * channels);
    std::uint64_t done = 0;
    while(done < frames){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, frames - done);
        std::fill(sum.begin(), sum.begin() + (std::ptrdiff_t)(count * channels), 0.0f);
        for(std::size_t i = 0; i < files.size(); i++){
            if(layouts[i].frames <= done) continue;   // this one has ended: silence
            const std::size_t available = (std::size_t)std::min<std::uint64_t>(count, layouts[i].frames - done);
            const std::streamsize bytes = (std::streamsize)(available * channels * sizeof(float));
            if(!files[i].read(reinterpret_cast<char*>(block.data()), bytes)){
                ofLogWarning("ofxOceanodeSuperColliderController") << "WAV mix: read failed in " << inputs[i];
                return false;
            }
            for(std::size_t s = 0; s < available * channels; s++) sum[s] += block[s];
        }
        for(std::size_t s = 0; s < count * channels; s++) peak = std::max(peak, (double)std::abs(sum[s]));
        out.write(reinterpret_cast<const char*>(sum.data()), (std::streamsize)(count * channels * sizeof(float)));
        done += count;
    }
    out.flush();
    if(peak > 1.0){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "WAV mix: " << output << " peaks at " << peak << " ("
            << (20.0 * std::log10(peak)) << " dBFS). The float file keeps it,"
            << " but converting to fixed point will clip.";
    }
    return out.good();
}

bool ofxOceanodeSuperColliderController::trimFloatWav(const std::string& input, const std::string& output,
                                                      double startSeconds, double seconds, double& peak,
                                                      double foldSeconds){
    peak = 0.0;
    std::ifstream in(input, std::ios::binary);
    floatWavLayout layout;
    if(!in.is_open() || !readFloatWavLayout(in, layout)){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV trim: cannot read " << input << " as a 32-bit float WAV";
        return false;
    }
    const std::uint16_t channels = layout.channels;
    const std::uint64_t first = (std::uint64_t)std::llround(std::max(0.0, startSeconds) * (double)layout.sampleRate);
    const std::uint64_t frames = (std::uint64_t)std::llround(std::max(0.0, seconds) * (double)layout.sampleRate);
    if(frames == 0) return false;
    const std::uint64_t dataBytes = frames * (std::uint64_t)channels * 4ull;
    const std::uint64_t riffSize = 4 + (8 + 18) + (8 + 4) + (8 + dataBytes);
    if(riffSize > 0xFFFFFFFFull){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "WAV trim: " << output << " would pass the 4 GB limit of a WAV file";
        return false;
    }
    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if(!out.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV trim: cannot write " << output;
        return false;
    }
    // Same header as sumFloatWavs: float data wants the 18-byte fmt and a fact chunk.
    out.write("RIFF", 4);
    writeLE32(out, (std::uint32_t)riffSize);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeLE32(out, 18);
    writeLE16(out, 3);                                  // WAVE_FORMAT_IEEE_FLOAT
    writeLE16(out, channels);
    writeLE32(out, layout.sampleRate);
    writeLE32(out, layout.sampleRate * (std::uint32_t)channels * 4u);
    writeLE16(out, (std::uint16_t)(channels * 4u));
    writeLE16(out, 32);
    writeLE16(out, 0);
    out.write("fact", 4);
    writeLE32(out, 4);
    writeLE32(out, (std::uint32_t)frames);
    out.write("data", 4);
    writeLE32(out, (std::uint32_t)dataBytes);

    in.clear();
    in.seekg(layout.dataStart + (std::streamoff)(std::min(first, layout.frames) * channels * 4ull), std::ios::beg);
    const std::size_t blockFrames = 16384;
    std::vector<float> block(blockFrames * channels);
    std::uint64_t done = 0;
    while(done < frames){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, frames - done);
        const std::uint64_t at = first + done;
        const std::size_t available = at >= layout.frames ? 0
            : (std::size_t)std::min<std::uint64_t>(count, layout.frames - at);
        std::fill(block.begin(), block.begin() + (std::ptrdiff_t)(count * channels), 0.0f);
        if(available > 0 && !in.read(reinterpret_cast<char*>(block.data()), (std::streamsize)(available * channels * sizeof(float)))){
            ofLogWarning("ofxOceanodeSuperColliderController") << "WAV trim: read failed in " << input;
            return false;
        }
        for(std::size_t i = 0; i < count * channels; i++) peak = std::max(peak, (double)std::abs(block[i]));
        out.write(reinterpret_cast<const char*>(block.data()), (std::streamsize)(count * channels * sizeof(float)));
        done += count;
    }
    out.flush();
    if(!out.good()) return false;
    out.close();

    // The fold: what follows the copy in the input is added onto it from its
    // start, wrapping when the tail is longer than the copy. Frames counted
    // from the same rounded `first` and `frames`, so the master and its stems
    // fold alike, and the seam is sample-exact: the copy's last frame is
    // followed in the input by the frame that lands on its first.
    const std::uint64_t foldFrames = (std::uint64_t)std::llround(std::max(0.0, foldSeconds) * (double)layout.sampleRate);
    const std::uint64_t tailFirst = first + frames;
    const std::uint64_t tailFrames = tailFirst >= layout.frames ? 0 : std::min(foldFrames, layout.frames - tailFirst);
    if(tailFrames == 0) return true;
    std::fstream io(output, std::ios::in | std::ios::out | std::ios::binary);
    if(!io.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "WAV fold: cannot reopen " << output;
        return false;
    }
    // The header written above is 4+4+4 + 8+18 + 8+4 + 8 bytes
    const std::streamoff outData = 58;
    std::vector<float> mixed(blockFrames * channels);
    in.clear();
    in.seekg(layout.dataStart + (std::streamoff)(tailFirst * channels * 4ull), std::ios::beg);
    done = 0;
    while(done < tailFrames){
        const std::uint64_t at = done % frames;              // where it lands in the copy
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(
            std::min<std::uint64_t>(blockFrames, tailFrames - done), frames - at);
        const std::streamsize bytes = (std::streamsize)(count * channels * sizeof(float));
        if(!in.read(reinterpret_cast<char*>(block.data()), bytes)){
            ofLogWarning("ofxOceanodeSuperColliderController") << "WAV fold: read failed in " << input;
            return false;
        }
        const std::streamoff where = outData + (std::streamoff)(at * channels * 4ull);
        io.seekg(where, std::ios::beg);
        if(!io.read(reinterpret_cast<char*>(mixed.data()), bytes)){
            ofLogWarning("ofxOceanodeSuperColliderController") << "WAV fold: read failed in " << output;
            return false;
        }
        for(std::size_t i = 0; i < count * channels; i++) mixed[i] += block[i];
        io.seekp(where, std::ios::beg);
        io.write(reinterpret_cast<const char*>(mixed.data()), bytes);
        if(!io.good()) return false;
        done += count;
    }
    // The peak of the folded file: the sum can pass the copy's
    io.flush();
    io.seekg(outData, std::ios::beg);
    peak = 0.0;
    for(std::uint64_t left = frames; left > 0;){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, left);
        if(!io.read(reinterpret_cast<char*>(mixed.data()), (std::streamsize)(count * channels * sizeof(float)))) return false;
        for(std::size_t i = 0; i < count * channels; i++) peak = std::max(peak, (double)std::abs(mixed[i]));
        left -= count;
    }
    return true;
}

bool ofxOceanodeSuperColliderController::removeDCOffsetInPlace(const std::string& wavPath,
                                                               double cornerHz){
    std::fstream file(wavPath, std::ios::in | std::ios::out | std::ios::binary);
    if(!file.is_open()){
        ofLogWarning("ofxOceanodeSuperColliderController") << "DC removal: cannot open " << wavPath;
        return false;
    }

    auto readU32 = [&file](std::uint32_t& value){
        unsigned char raw[4];
        if(!file.read(reinterpret_cast<char*>(raw), 4)) return false;
        value = (std::uint32_t)raw[0] | ((std::uint32_t)raw[1] << 8)
              | ((std::uint32_t)raw[2] << 16) | ((std::uint32_t)raw[3] << 24);
        return true;
    };
    auto readU16 = [&file](std::uint16_t& value){
        unsigned char raw[2];
        if(!file.read(reinterpret_cast<char*>(raw), 2)) return false;
        value = (std::uint16_t)((std::uint32_t)raw[0] | ((std::uint32_t)raw[1] << 8));
        return true;
    };

    char riff[4], wave[4];
    std::uint32_t riffSize = 0;
    if(!file.read(riff, 4) || !readU32(riffSize) || !file.read(wave, 4)) return false;
    if(std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(wave, "WAVE", 4) != 0){
        ofLogWarning("ofxOceanodeSuperColliderController") << "DC removal: not a RIFF/WAVE file: " << wavPath;
        return false;
    }

    // Walk the chunks: scsynth writes fmt before data, but never assume it.
    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t sampleRate = 0;
    std::streamoff dataStart = 0;
    std::uint64_t dataBytes = 0;
    for(;;){
        char id[4];
        std::uint32_t size = 0;
        if(!file.read(id, 4) || !readU32(size)) break;
        const std::streamoff body = file.tellg();
        if(std::memcmp(id, "fmt ", 4) == 0 && size >= 16){
            std::uint16_t ignored16 = 0;
            std::uint32_t ignored32 = 0;
            if(!readU16(format) || !readU16(channels) || !readU32(sampleRate) ||
               !readU32(ignored32) || !readU16(ignored16) || !readU16(bits)) return false;
        }else if(std::memcmp(id, "data", 4) == 0){
            dataStart = body;
            dataBytes = size;
            break;
        }
        file.clear();
        file.seekg(body + (std::streamoff)size + (std::streamoff)(size & 1), std::ios::beg);
    }

    // WAVE_FORMAT_IEEE_FLOAT, which is what scsynth writes for "WAVE float".
    if(dataStart == 0 || channels == 0 || format != 3 || bits != 32){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "DC removal: skipping " << wavPath << " (format " << format
            << ", " << bits << " bit, " << channels << " ch)";
        return false;
    }

    const std::uint64_t frames = dataBytes / ((std::uint64_t)channels * 4ull);
    if(frames == 0) return true;

    // y[n] = x[n] - x[n-1] + coef * y[n-1], per channel, exactly LeakDC -- but
    // with the coefficient solved from the corner frequency and this file's
    // own rate, so a 48k or 96k render gets the same filter, not a different
    // one. The clamp keeps a silly corner from making the filter unstable or
    // a no-op.
    const double rate = sampleRate > 0 ? (double)sampleRate : 44100.0;
    const double twoPi = 6.283185307179586;
    const double coef = std::min(0.9999999,
                                 std::max(0.9, 1.0 - twoPi * std::max(0.0, cornerHz) / rate));
    std::vector<double> lastIn((std::size_t)channels, 0.0);
    std::vector<double> lastOut((std::size_t)channels, 0.0);
    // Taking an offset out lifts the waveform off centre, so a file that
    // already sat near full scale can end up past it. The float file holds it
    // fine, but converting to 16- or 24-bit later would clip, so say so.
    double peak = 0.0;

    const std::size_t blockFrames = 16384;
    std::vector<float> block(blockFrames * (std::size_t)channels);
    std::uint64_t done = 0;
    while(done < frames){
        const std::size_t count = (std::size_t)std::min<std::uint64_t>(blockFrames, frames - done);
        const std::streamoff offset = dataStart + (std::streamoff)(done * (std::uint64_t)channels * 4ull);
        const std::streamsize bytes = (std::streamsize)(count * (std::size_t)channels * sizeof(float));

        file.clear();
        file.seekg(offset, std::ios::beg);
        if(!file.read(reinterpret_cast<char*>(block.data()), bytes)) return false;

        for(std::size_t frame = 0; frame < count; frame++){
            for(std::size_t channel = 0; channel < (std::size_t)channels; channel++){
                const std::size_t i = frame * (std::size_t)channels + channel;
                const double in = (double)block[i];
                const double out = in - lastIn[channel] + coef * lastOut[channel];
                lastIn[channel] = in;
                lastOut[channel] = out;
                block[i] = (float)out;
                peak = std::max(peak, std::abs(out));
            }
        }

        file.clear();
        file.seekp(offset, std::ios::beg);
        if(!file.write(reinterpret_cast<const char*>(block.data()), bytes)) return false;
        done += count;
    }

    file.flush();
    if(peak > 1.0){
        ofLogWarning("ofxOceanodeSuperColliderController")
            << "DC removal: " << wavPath << " now peaks at " << peak
            << " (" << (20.0 * std::log10(peak)) << " dBFS). The float file keeps it,"
            << " but converting to fixed point will clip.";
    }
    return file.good();
}
