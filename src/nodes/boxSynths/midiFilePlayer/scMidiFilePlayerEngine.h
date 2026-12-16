//
//  scMidiFilePlayerEngine.h
//  ofxOceanodeSuperCollider
//
//  The MidiFile Player node's engine, free of openFrameworks (tested by
//  tools/midifile_test):
//
//  • parse(): a Standard MIDI File (formats 0, 1, 2) to notes in beats (a
//    quarter note = a beat, whatever tempo the file was written at). Every
//    track and channel in one list; controllers, programs, tempo and the
//    rest are skipped. The length is where the longest track ends (its
//    end-of-track, not its last note), so a one-bar file loops as one bar.
//  • listFolder(): the folder's .mid / .midi files in natural order
//    (1, 2, ... 10), the set an Index steps through.
//  • allocateVoices(): every note gets one of N voices and keeps it; a note
//    that finds none free takes the one whose note started first, which ends
//    there. Looped files are settled over two passes, so notes ringing over
//    the loop point count.
//  • Sequence: what plays when, in the player's beats: up to three segments
//    (file, start, origin), so a file change can wait for the loop's end.
//    events() gives the notes starting in a span.
//

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace midifile {

struct Note {
    double beat = 0.0;      // start, beats from the file's start
    double dur = 0.0;       // beats
    int pitch = 60;
    float velocity = 1.0f;  // 0..1
    int channel = 0;        // 0..15
    int voice = -1;         // set by allocateVoices
};

struct File {
    std::string path, name;
    std::vector<Note> notes;      // sorted by start, then pitch
    double endBeat = 0.0;         // where the longest track ends
    double bpm = 0.0;             // the file's first tempo (0: none), shown only
    int tracks = 0;
    int format = 0;
    int ticksPerBeat = 0;
    bool ok = false;
    std::string error;
    // The length it loops at: the end, up to the next whole beat (a file that
    // stops at its last note-off still loops on the beat); at least one beat.
    double lengthBeats() const { return std::max(1.0, std::ceil(endBeat - 1e-6)); }
    int lowest() const { int v = 127; for(const auto& n : notes) v = std::min(v, n.pitch); return notes.empty() ? 60 : v; }
    int highest() const { int v = 0; for(const auto& n : notes) v = std::max(v, n.pitch); return notes.empty() ? 60 : v; }
};

// False, with out.error saying why, when the bytes are no MIDI file this
// reads. A file cut short gives the notes that are whole.
inline bool parse(const std::vector<unsigned char>& bytes, File& out) {
    out.notes.clear(); out.endBeat = 0.0; out.bpm = 0.0; out.tracks = 0; out.ok = false; out.error.clear();
    auto fail = [&](const char* why){ out.error = why; return false; };
    const size_t size = bytes.size();
    auto be = [&](size_t at, int count){
        uint32_t v = 0;
        for(int i = 0; i < count; i++) v = (v << 8) | bytes[at + i];
        return v;
    };
    if(size < 14 || bytes[0] != 'M' || bytes[1] != 'T' || bytes[2] != 'h' || bytes[3] != 'd')
        return fail("Not a MIDI file");
    const uint32_t headerLength = be(4, 4);
    if(headerLength < 6 || headerLength > size - 8) return fail("Damaged header");
    out.format = (int)be(8, 2);
    const uint32_t division = be(12, 2);
    if(division & 0x8000) return fail("SMPTE time (frames, not beats) is not supported");
    if(division == 0) return fail("Damaged header (no ticks per beat)");
    out.ticksPerBeat = (int)division;
    const double tpb = (double)division;

    uint64_t lastTick = 0;
    size_t at = 8 + (size_t)headerLength;
    while(at <= size && size - at >= 8){
        const bool isTrack = bytes[at] == 'M' && bytes[at + 1] == 'T' && bytes[at + 2] == 'r' && bytes[at + 3] == 'k';
        const size_t chunkLength = std::min<size_t>(be(at + 4, 4), size - at - 8);
        size_t p = at + 8;
        const size_t end = p + chunkLength;
        at = end;
        if(!isTrack) continue;
        out.tracks++;

        struct Open { uint64_t tick; int velocity; };
        std::map<int, std::deque<Open>> open;   // channel * 128 + pitch -> sounding, oldest first
        uint64_t tick = 0;
        int running = 0;
        auto close = [&](int key, uint64_t offTick){
            auto found = open.find(key);
            if(found == open.end() || found->second.empty()) return;
            const Open on = found->second.front();
            found->second.pop_front();
            Note n;
            n.beat = on.tick / tpb;
            n.dur = std::max<uint64_t>(1, offTick > on.tick ? offTick - on.tick : 0) / tpb;
            n.pitch = key % 128;
            n.channel = key / 128;
            n.velocity = on.velocity / 127.0f;
            out.notes.push_back(n);
        };
        auto quantity = [&](uint32_t& value){   // variable-length; false at the chunk's end or past 4 bytes
            value = 0;
            for(int i = 0; i < 4; i++){
                if(p >= end) return false;
                const unsigned char b = bytes[p++];
                value = (value << 7) | (b & 0x7f);
                if(!(b & 0x80)) return true;
            }
            return false;
        };
        while(p < end){
            uint32_t delta = 0;
            if(!quantity(delta)) break;
            tick += delta;
            if(p >= end) break;
            int status = bytes[p];
            if(status == 0xff){                       // meta
                if(end - p < 2) break;
                const int type = bytes[p + 1];
                p += 2;
                uint32_t length = 0;
                if(!quantity(length) || length > end - p) break;
                if(type == 0x51 && length == 3 && out.bpm <= 0.0){
                    const uint32_t us = be(p, 3);
                    if(us > 0) out.bpm = 60000000.0 / us;
                }
                p += length;
                if(type == 0x2f) break;                // end of track
                continue;
            }
            if(status == 0xf0 || status == 0xf7){     // sysex
                p++;
                uint32_t length = 0;
                if(!quantity(length) || length > end - p) break;
                p += length;
                running = 0;
                continue;
            }
            if(status & 0x80){ running = status; p++; }
            else status = running;                     // running status
            if(!(status & 0x80)) break;                // data with no status: damaged
            if(status >= 0xf0){ running = 0; continue; }   // a stray system message: no data read
            const int kind = status & 0xf0, channel = status & 0x0f;
            const size_t dataBytes = (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
            if(end - p < dataBytes) break;
            const int d1 = bytes[p] & 0x7f, d2 = dataBytes > 1 ? bytes[p + 1] & 0x7f : 0;
            p += dataBytes;
            const int key = channel * 128 + d1;
            if(kind == 0x90 && d2 > 0) open[key].push_back({tick, d2});
            else if(kind == 0x80 || kind == 0x90) close(key, tick);
        }
        // notes never released: to the track's end
        for(auto& [key, list] : open) while(!list.empty()) close(key, std::max(tick, list.front().tick + 1));
        lastTick = std::max(lastTick, tick);
    }
    if(out.tracks == 0) return fail("No tracks in the file");
    out.endBeat = lastTick / tpb;
    for(const auto& n : out.notes) out.endBeat = std::max(out.endBeat, n.beat);
    std::stable_sort(out.notes.begin(), out.notes.end(), [](const Note& a, const Note& b){
        return a.beat != b.beat ? a.beat < b.beat : a.pitch < b.pitch;
    });
    out.ok = true;
    return true;
}

inline bool load(const std::string& path, File& out) {
    out = File();
    out.path = path;
    out.name = std::filesystem::path(path).filename().string();
    std::ifstream in(path, std::ios::binary);
    if(!in){ out.error = "Cannot open the file"; return false; }
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if(bytes.size() > (size_t)64 * 1024 * 1024){ out.error = "File too large"; return false; }
    return parse(bytes, out);
}

inline bool isMidiPath(const std::filesystem::path& p) {
    std::string e = p.extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c){ return (char)std::tolower(c); });
    return e == ".mid" || e == ".midi" || e == ".smf";
}

// "2.MID" before "10.MID": digit runs compare as numbers, the rest without case
inline bool naturalLess(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while(i < a.size() && j < b.size()){
        if(std::isdigit((unsigned char)a[i]) && std::isdigit((unsigned char)b[j])){
            size_t i2 = i, j2 = j;
            while(i2 < a.size() && std::isdigit((unsigned char)a[i2])) i2++;
            while(j2 < b.size() && std::isdigit((unsigned char)b[j2])) j2++;
            std::string na = a.substr(i, i2 - i), nb = b.substr(j, j2 - j);
            na.erase(0, std::min(na.find_first_not_of('0'), na.size()));
            nb.erase(0, std::min(nb.find_first_not_of('0'), nb.size()));
            if(na.size() != nb.size()) return na.size() < nb.size();
            if(na != nb) return na < nb;
            i = i2; j = j2;
        }else{
            const int ca = std::tolower((unsigned char)a[i]), cb = std::tolower((unsigned char)b[j]);
            if(ca != cb) return ca < cb;
            i++; j++;
        }
    }
    return a.size() - i < b.size() - j;
}

// The MIDI files a path stands for: a folder's, or those beside a file
// (`selected`: that file's place among them, else 0). Empty: none found.
inline std::vector<std::string> listFolder(const std::string& path, int* selected = nullptr) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    if(selected) *selected = 0;
    std::error_code ec;
    const fs::path given(path);
    if(path.empty() || !fs::exists(given, ec)) return out;
    const bool isDir = fs::is_directory(given, ec);
    const fs::path dir = isDir ? given : given.parent_path();
    for(fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), last; !ec && it != last; it.increment(ec)){
        const fs::path& p = it->path();
        if(p.filename().string().rfind(".", 0) == 0) continue;
        std::error_code e2;
        if(fs::is_regular_file(p, e2) && isMidiPath(p)) out.push_back(p.string());
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b){
        return naturalLess(fs::path(a).filename().string(), fs::path(b).filename().string());
    });
    if(!isDir){
        const std::string name = given.filename().string();
        bool found = false;
        for(size_t i = 0; i < out.size(); i++)
            if(fs::path(out[i]).filename().string() == name){ if(selected) *selected = (int)i; found = true; break; }
        // a file with another extension, picked on purpose: it alone
        if(!found){ out.assign(1, given.string()); }
    }
    return out;
}

// The notes of `source` on `channel` (0: every channel; 1..16), each on one of
// `voices` voices, ready to play over `length` beats (looped or once).
inline std::vector<Note> allocateVoices(const std::vector<Note>& source, double length, int voices, bool loop, int channel = 0) {
    voices = std::max(1, voices);
    std::vector<Note> notes;
    for(const auto& n : source)
        if((channel <= 0 || n.channel == channel - 1) && n.beat < length - 1e-9) notes.push_back(n);
    struct Slot { double start = -1e18, end = -1e18; int note = -1; int pass = -1; };
    std::vector<Slot> slots(voices);
    const int passes = loop ? 2 : 1;
    for(int pass = 0; pass < passes; pass++){
        for(size_t i = 0; i < notes.size(); i++){
            Note& n = notes[i];
            const double start = pass * length + n.beat;
            int pick = -1;
            // settled the pass before: the same voice again while it is free
            // (a loop then repeats itself exactly)
            if(n.voice >= 0 && slots[n.voice].end <= start + 1e-9) pick = n.voice;
            if(pick < 0){
                double best = 1e18;
                for(int v = 0; v < voices; v++)        // free the longest
                    if(slots[v].end <= start + 1e-9 && slots[v].end < best){ best = slots[v].end; pick = v; }
            }
            if(pick < 0){                              // none free: the one that started first
                double first = 1e18;
                for(int v = 0; v < voices; v++) if(slots[v].start < first){ first = slots[v].start; pick = v; }
                Slot& s = slots[pick];
                // the stolen note ends here (only the pass kept needs it)
                if(s.note >= 0) notes[s.note].dur = std::max(1e-4, std::min(notes[s.note].dur, start - s.start));
            }
            n.voice = pick;
            slots[pick] = {start, start + n.dur, (int)i, pass};
        }
    }
    return notes;
}

// One note to play, in the player's beats
struct Event {
    double beat = 0.0, dur = 0.0;
    float pitch = 60.0f, velocity = 1.0f;
    int voice = 0;
};

// A file prepared for playing: its notes on their voices, and its loop length
struct Prepared {
    std::vector<Note> notes;
    double length = 4.0;     // file beats
    bool valid = false;
};

class Sequence {
public:
    struct Segment {
        double start = -std::numeric_limits<double>::infinity();   // player beats
        int file = -1;
        double origin = 0.0;                                         // where a pass of the file starts
    };
    double speed = 1.0;       // file beats per player beat
    double gate = 1.0;        // note lengths x this
    bool loop = true;

    // A change made just after the notes it was meant for (an Index stepped on
    // the bar line is seen a frame later): the notes that began in
    // [catchFrom, catchTo) play from catchTo on, together, keeping their spacing.
    void setCatch(double from, double to, const std::vector<Prepared>& files){
        clearCatch();
        changed++;
        const auto missed = events(from, to, files);
        if(missed.empty()) return;
        catchFrom = from; catchTo = to; catchDelta = to - missed.front().beat;
    }
    void clearCatch(){ catchFrom = catchTo = catchDelta = 0.0; changed++; }
    // Counts the changes to the segments and the catch (speed, gate and loop
    // are fields: compare them)
    uint64_t version() const { return changed; }
    bool catching() const { return catchTo > catchFrom; }

    const std::vector<Segment>& segments() const { return segs; }
    // The file from everywhere: one segment, its passes counted from `origin`
    void setAll(int file, double origin = 0.0){ changed++; segs.assign(1, Segment{-std::numeric_limits<double>::infinity(), file, origin}); }
    int fileAt(double beat) const { const Segment* s = segmentAt(beat); return s ? s->file : -1; }
    int lastFile() const { return segs.empty() ? -1 : segs.back().file; }
    // Player beats one pass of a file takes
    double passBeats(const Prepared& p) const { return std::max(1e-3, p.length / std::max(1e-6, speed)); }
    // Where the pass playing at `beat` began, and the next one begins
    double passStart(double beat, const Prepared& p, double origin) const {
        const double len = passBeats(p);
        return origin + std::floor((beat - origin) / len + 1e-9) * len;
    }
    // `file` takes over when the pass playing at `beat` ends (`current`: the
    // file playing now, prepared). Behind the playhead the new file already
    // stands, so a transport loop that restarts there plays it.
    // Returns the beat of the change.
    double switchAtNextPass(double beat, const Prepared& current, int file, double behindOrigin = 0.0){
        const Segment* now = segmentAt(beat);
        if(!now || !loop || !current.valid){ setAll(file, now ? now->origin : 0.0); return beat; }
        const Segment cur = *now;
        const double next = passStart(beat, current, cur.origin) + passBeats(current);
        changed++;
        segs.clear();
        segs.push_back({-std::numeric_limits<double>::infinity(), file, behindOrigin});
        segs.push_back({beat - 0.5, cur.file, cur.origin});
        segs.push_back({next, file, next});
        return next;
    }
    // `file` takes over now, at the same place in the pass
    void switchNow(double beat, int file){
        const Segment* now = segmentAt(beat);
        setAll(file, now ? now->origin : 0.0);
    }

    // The notes starting in [from, to), in start order. files[i]: file i prepared.
    std::vector<Event> events(double from, double to, const std::vector<Prepared>& files, double transpose = 0.0) const {
        std::vector<Event> out;
        for(size_t si = 0; si < segs.size(); si++){
            const Segment& s = segs[si];
            const double a = std::max(from, s.start);
            const double b = std::min(to, si + 1 < segs.size() ? segs[si + 1].start : std::numeric_limits<double>::infinity());
            if(!(a < b) || s.file < 0 || s.file >= (int)files.size() || !files[s.file].valid) continue;
            const Prepared& p = files[s.file];
            const double len = passBeats(p), sp = std::max(1e-6, speed);
            const double back = catching() ? catchDelta : 0.0;
            int64_t k0 = (int64_t)std::floor((a - back - s.origin) / len) - 1, k1 = (int64_t)std::floor((b - s.origin) / len);
            if(!loop){ k0 = std::max<int64_t>(k0, 0); k1 = std::min<int64_t>(k1, 0); }
            for(int64_t k = k0; k <= k1; k++){
                const double base = s.origin + k * len;
                for(const Note& n : p.notes){
                    double start = base + n.beat / sp;
                    if(start < s.start) continue;
                    if(catching() && start >= catchFrom && start < catchTo) start += catchDelta;
                    if(start < a - 1e-9 || start >= b - 1e-9) continue;
                    Event e;
                    e.beat = start;
                    e.dur = std::max(1e-3, n.dur / sp * gate);
                    e.pitch = (float)(n.pitch + transpose);
                    e.velocity = n.velocity;
                    e.voice = n.voice;
                    out.push_back(e);
                }
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const Event& x, const Event& y){ return x.beat < y.beat; });
        return out;
    }
    // Place in the pass playing at `beat`, 0..1 (once, not looping: 1 after its end)
    double phaseAt(double beat, const std::vector<Prepared>& files) const {
        const Segment* s = segmentAt(beat);
        if(!s || s->file < 0 || s->file >= (int)files.size() || !files[s->file].valid) return 0.0;
        const double len = passBeats(files[s->file]);
        const double x = (beat - s->origin) / len;
        if(!loop) return std::clamp(x, 0.0, 1.0);
        return x - std::floor(x);
    }
private:
    const Segment* segmentAt(double beat) const {
        const Segment* found = nullptr;
        for(const auto& s : segs) if(s.start <= beat) found = &s;
        return found ? found : (segs.empty() ? nullptr : &segs.front());
    }
    std::vector<Segment> segs;
    double catchFrom = 0.0, catchTo = 0.0, catchDelta = 0.0;
    uint64_t changed = 0;
};

// events(from, to) of a window that slides forward frame by frame, kept
// between calls: the same list, in the same order, reading only the span that
// is new ([last to, to)) and dropping what fell behind `from`. Anything else
// (the window going back or leaping, the sequence, its speed / gate / loop,
// the files (`filesGeneration`: the caller counts their changes) or the
// transpose changed) reads the whole window again.
class SlidingEvents {
public:
    const std::deque<Event>& get(double from, double to, const Sequence& seq, const std::vector<Prepared>& files,
                                 double transpose, uint64_t filesGeneration){
        const bool same = valid && seq.version() == version && seq.speed == speed && seq.gate == gate &&
                          seq.loop == loop && transpose == shownTranspose && filesGeneration == generation &&
                          &files == filesSeen && files.size() == filesCount;
        if(same && from >= lastFrom && to >= lastTo && to - lastTo < to - from){
            if(to > lastTo) for(const Event& e : seq.events(lastTo, to, files, transpose)) list.push_back(e);
        }else{
            const auto all = seq.events(from, to, files, transpose);
            list.assign(all.begin(), all.end());
            valid = true;
            version = seq.version(); speed = seq.speed; gate = seq.gate; loop = seq.loop;
            shownTranspose = transpose; generation = filesGeneration; filesSeen = &files; filesCount = files.size();
        }
        // the lower bound events() applies (start >= from - 1e-9)
        while(!list.empty() && list.front().beat < from - 1e-9) list.pop_front();
        lastFrom = from; lastTo = to;
        return list;
    }
    void reset(){ valid = false; list.clear(); }
private:
    std::deque<Event> list;
    bool valid = false, loop = true;
    uint64_t version = 0, generation = 0;
    double speed = 1.0, gate = 1.0, shownTranspose = 0.0, lastFrom = 0.0, lastTo = 0.0;
    const std::vector<Prepared>* filesSeen = nullptr;
    size_t filesCount = 0;
};

// The buffer the player reads: `voices` x [level, duration, pitch, offset]
// per tick. Fills `data` (chunkTicks x voices x 4, zeroed here) with the
// events of the ticks [firstTick, firstTick + chunkTicks); durations and
// offsets in ticks. Returns the frames written (tick, within the chunk).
inline std::vector<int> writeChunk(std::vector<float>& data, const Sequence& seq, const std::vector<Prepared>& files,
                                   int64_t firstTick, int chunkTicks, int ticksPerBeat, int voices, double transpose) {
    const int ch = 4;
    data.assign((size_t)chunkTicks * voices * ch, 0.0f);
    std::vector<int> frames;
    const double from = (double)firstTick / ticksPerBeat, to = (double)(firstTick + chunkTicks) / ticksPerBeat;
    // a little wider: a note a hair before a tick belongs to that tick
    for(const Event& e : seq.events(from - 1.0 / ticksPerBeat, to + 1.0 / ticksPerBeat, files, transpose)){
        double tick = e.beat * ticksPerBeat;
        double whole = std::floor(tick + 1e-6);
        double offset = std::max(0.0, tick - whole);
        const int64_t local = (int64_t)whole - firstTick;
        if(local < 0 || local >= chunkTicks || e.voice < 0 || e.voice >= voices) continue;
        const size_t at = ((size_t)local * voices + e.voice) * ch;
        if(data[at] > 0.0f) continue;   // the voice already starts a note in this tick
        data[at] = std::max(1.0f / 127.0f, e.velocity);
        data[at + 1] = (float)(e.dur * ticksPerBeat);
        data[at + 2] = e.pitch;
        data[at + 3] = (float)offset;
        if(frames.empty() || frames.back() != (int)local) frames.push_back((int)local);
    }
    std::sort(frames.begin(), frames.end());
    frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
    return frames;
}

} // namespace midifile
