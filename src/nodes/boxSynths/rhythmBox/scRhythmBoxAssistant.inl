//
//  scRhythmBoxAssistant.inl
//  ofxOceanodeSuperCollider
//
//  The Rhythm Box for the timeline's composition assistant: its tracks and
//  the current slot's patterns as text (get_node), and a track's pattern set
//  from a request (the assistant's set_step_pattern). The Box plays itself;
//  this is the same data its window edits, sent the same way.
//
//  A pattern is one character a step, spaces ignored: X accent (volume 1),
//  x hit (0.75), o ghost (0.4), ? a hit on a 50% chance, . a rest. Shorter
//  than the track's steps: it repeats to fill them.
//

namespace {
const char* rhythmBoxAssistantType(scRhythmBox::TrackType type) {
    switch(type) {
        case scRhythmBox::TrackType::Slice: return "slice";
        case scRhythmBox::TrackType::Kick:  return "kick";
        case scRhythmBox::TrackType::Noise: return "noise";
        case scRhythmBox::TrackType::Snare: return "snare";
        case scRhythmBox::TrackType::Click: return "click";
        case scRhythmBox::TrackType::Sub:   return "sub";
        default: return "sample";
    }
}
}

std::string scRhythmBox::assistantDescription() {
    char number[32];
    auto num = [&](double v) { std::snprintf(number, sizeof(number), "%.3g", v); return std::string(number); };
    std::string out = "  Rhythm Box: a step sequencer that plays itself, in time with the transport (no notes from the timeline). Slot " +
                      std::to_string(currentSlotP.get() + 1) + " of " + std::to_string(MAX_SLOTS) + ", swing " + num(swingP.get()) + ", speed x" + num(speedXP.get()) +
                      ". Its tracks (X accent, x hit, o ghost, ? on a chance, . rest; a space every beat). Write one with set_step_pattern:\n";
    if(numTracks == 0) return out + "    (no tracks yet)\n";
    for(int ti = 0; ti < numTracks; ++ti) {
        const auto& tc = trackConfig(ti);
        const auto& td = track(ti);
        const int steps = tc.getNumSteps();
        std::string pattern;
        for(int s = 0; s < steps; ++s) {
            if(s > 0 && tc.stepsPerBeat > 0 && s % tc.stepsPerBeat == 0) pattern += ' ';
            const bool on = s < static_cast<int>(td.stepOn.size()) && td.stepOn[static_cast<size_t>(s)];
            const float volume = s < static_cast<int>(td.stepVol.size()) ? td.stepVol[static_cast<size_t>(s)] : 1.0f;
            const float chance = s < static_cast<int>(td.stepProb.size()) ? td.stepProb[static_cast<size_t>(s)] : 1.0f;
            pattern += !on ? '.' : chance < 0.999f ? '?' : volume >= 0.9f ? 'X' : volume >= 0.55f ? 'x' : 'o';
        }
        std::string file = ti < static_cast<int>(samplePaths.size()) ? samplePaths[static_cast<size_t>(ti)] : std::string();
        if(const auto slash = file.find_last_of('/'); slash != std::string::npos) file = file.substr(slash + 1);
        out += "    " + std::to_string(ti + 1) + " \"" + tc.name + "\" [" + rhythmBoxAssistantType(tc.type) + ", " + std::to_string(tc.numBeats) + " beats x " +
               std::to_string(tc.stepsPerBeat) + " steps, volume " + num(tc.globalVol) + (tc.muted ? ", MUTED" : "") + (tc.solo ? ", SOLO" : "") +
               (file.empty() ? "" : ", " + file) + "]: " + pattern + "\n";
    }
    return out;
}

bool scRhythmBox::assistantSetPattern(const ofJson& request, std::string& result, std::string& error, std::function<void()>& undo) {
    auto text = [&](const char* key) { return request.contains(key) && request[key].is_string() ? request[key].get<std::string>() : std::string(); };
    auto number = [&](const char* key, double fallback) { return request.contains(key) && request[key].is_number() ? request[key].get<double>() : fallback; };
    auto lower = [](std::string s) { for(auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    // The Box's own settings.
    if(request.contains("swing") && request["swing"].is_number() && request["swing"].get<double>() >= 0.0) {
        const float before = swingP.get();
        swingP.set(std::clamp(static_cast<float>(request["swing"].get<double>()), 0.0f, 0.5f));
        undo = [this, before]() { swingP.set(before); };
        result = "Swing " + ofToString(swingP.get(), 2) + ". ";
    }
    const std::string wanted = text("track");
    const std::string typeText = lower(text("type"));
    if(wanted.empty() && typeText.empty()) {
        if(result.empty()) { error = "Name a track (its name or number), or give a type to add one."; return false; }
        return true;
    }
    // The track: its name or number; with a type and no such track, a new one.
    int ti = -1;
    for(int i = 0; i < numTracks; ++i) if(lower(trackConfig(i).name) == lower(wanted)) ti = i;
    if(ti < 0 && !wanted.empty()) {
        char* end = nullptr;
        const long n = std::strtol(wanted.c_str(), &end, 10);
        if(end != nullptr && *end == '\0' && n >= 1 && n <= numTracks) ti = static_cast<int>(n - 1);
    }
    bool added = false;
    if(ti < 0) {
        static const std::map<std::string, TrackType> types = {{"sample", TrackType::Sample}, {"kick", TrackType::Kick}, {"snare", TrackType::Snare},
            {"noise", TrackType::Noise}, {"click", TrackType::Click}, {"sub", TrackType::Sub}};
        const auto type = types.find(typeText);
        if(type == types.end()) {
            error = wanted.empty() ? "type is sample, kick, snare, noise, click or sub." :
                    "No track \"" + wanted + "\" (it has " + std::to_string(numTracks) + "). To add one, give its type: sample, kick, snare, noise, click or sub.";
            return false;
        }
        if(numTracks >= MAX_TRACKS) { error = "The Rhythm Box is full (" + std::to_string(MAX_TRACKS) + " tracks)."; return false; }
        addTrack(type->second);
        ti = numTracks - 1;
        added = true;
        if(!wanted.empty()) {
            trackConfig(ti).name = wanted;
            std::snprintf(nameEditBuf[ti], sizeof(nameEditBuf[ti]), "%s", wanted.c_str());
        }
    }
    auto& tc = trackConfig(ti);
    auto& td = track(ti);
    // What the request's undo puts back.
    const TrackConfig configBefore = tc;
    const TrackData dataBefore = td;
    const std::string sampleBefore = ti < static_cast<int>(samplePaths.size()) ? samplePaths[static_cast<size_t>(ti)] : std::string();
    const auto earlier = undo;

    const int beats = static_cast<int>(std::lround(number("beats", 0.0))), perBeat = static_cast<int>(std::lround(number("steps_per_beat", 0.0)));
    if(beats > 0) tc.numBeats = std::clamp(beats, 1, 64);
    if(perBeat > 0) tc.stepsPerBeat = std::clamp(perBeat, 1, 16);
    if(tc.numBeats * tc.stepsPerBeat > MAX_STEPS) {
        tc = configBefore;
        if(added) removeTrack(ti);
        error = "A track has " + std::to_string(MAX_STEPS) + " steps at most (beats x steps per beat).";
        return false;
    }
    td.resizeSteps();
    const int steps = tc.getNumSteps();
    std::string pattern;
    for(char c : text("steps")) if(!std::isspace(static_cast<unsigned char>(c)) && c != '|') pattern += c;
    if(!pattern.empty()) {
        for(char c : pattern)
            if(std::string("XxoO?.-").find(c) == std::string::npos) {
                tc = configBefore; td = dataBefore;
                if(added) removeTrack(ti);
                error = std::string("Unreadable step '") + c + "': write X (accent), x (hit), o (ghost), ? (a hit on a chance) or . (rest), one a step.";
                return false;
            }
        if(static_cast<int>(pattern.size()) > steps) {
            tc = configBefore; td = dataBefore;
            if(added) removeTrack(ti);
            error = "The pattern has " + std::to_string(pattern.size()) + " steps and the track " + std::to_string(steps) + " (" + std::to_string(tc.numBeats) + " beats x " +
                    std::to_string(tc.stepsPerBeat) + "): give beats and steps_per_beat that fit it.";
            return false;
        }
        for(int s = 0; s < steps; ++s) {
            const char c = pattern[static_cast<size_t>(s) % pattern.size()];
            const bool on = c != '.' && c != '-';
            td.stepOn[static_cast<size_t>(s)] = on;
            if(!on) continue;
            td.stepVol[static_cast<size_t>(s)] = c == 'X' ? 1.0f : c == 'o' || c == 'O' ? 0.4f : 0.75f;
            td.stepProb[static_cast<size_t>(s)] = c == '?' ? 0.5f : 1.0f;
        }
    }
    if(request.contains("volume") && request["volume"].is_number() && request["volume"].get<double>() >= 0.0)
        tc.globalVol = std::clamp(static_cast<float>(request["volume"].get<double>()), 0.0f, 1.0f);
    const std::string mute = lower(text("mute"));
    if(mute == "on" || mute == "off") tc.muted = mute == "on";
    const std::string name = text("name");
    if(!name.empty()) { tc.name = name; std::snprintf(nameEditBuf[ti], sizeof(nameEditBuf[ti]), "%s", name.c_str()); }
    const std::string sample = text("sample");
    if(!sample.empty()) {
        if(tc.type != TrackType::Sample && tc.type != TrackType::Slice) result += "(\"" + tc.name + "\" is a synth track: the sample was not loaded.) ";
        else loadSampleForTrack(ti, sample);
    }
    trackControlsDirty = true;   // (sent in the next update, as a window edit is)
    updateActiveStates();

    undo = [this, ti, added, configBefore, dataBefore, sampleBefore, earlier]() {
        if(earlier) earlier();
        if(ti >= numTracks) return;
        if(added) { removeTrack(ti); return; }
        trackConfig(ti) = configBefore;
        track(ti) = dataBefore;
        std::snprintf(nameEditBuf[ti], sizeof(nameEditBuf[ti]), "%s", configBefore.name.c_str());
        const std::string now = ti < static_cast<int>(samplePaths.size()) ? samplePaths[static_cast<size_t>(ti)] : std::string();
        if(now != sampleBefore && !sampleBefore.empty()) loadSampleForTrack(ti, sampleBefore);
        trackControlsDirty = true;
        updateActiveStates();
    };
    int hits = 0;
    for(int s = 0; s < steps; ++s) hits += td.stepOn[static_cast<size_t>(s)] ? 1 : 0;
    result += std::string(added ? "Added track " : "Track ") + std::to_string(ti + 1) + " \"" + tc.name + "\" (" + rhythmBoxAssistantType(tc.type) + "): " +
              std::to_string(steps) + " steps (" + std::to_string(tc.numBeats) + " beats x " + std::to_string(tc.stepsPerBeat) + "), " + std::to_string(hits) + " hits" +
              (tc.muted ? ", muted" : "") + ". It plays with the transport; its sound (envelope, pitch, filter) is set in its window.";
    return true;
}
