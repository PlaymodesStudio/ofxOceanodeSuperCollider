// MidiFile Player engine tests: parser, folder order, voices, sequence, chunks.
#include "../../src/nodes/boxSynths/midiFilePlayer/scMidiFilePlayerEngine.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(c) do { if(!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while(0)
static bool near(double a, double b, double eps = 1e-6){ return std::abs(a - b) < eps; }

using Bytes = std::vector<unsigned char>;
static void put(Bytes& b, std::initializer_list<int> v){ for(int x : v) b.push_back((unsigned char)x); }
static void vlq(Bytes& b, uint32_t v){
    unsigned char tmp[5]; int n = 0;
    tmp[n++] = v & 0x7f;
    while(v >>= 7) tmp[n++] = (v & 0x7f) | 0x80;
    while(n--) b.push_back(tmp[n]);
}
static Bytes track(const Bytes& body){
    Bytes t; put(t, {'M', 'T', 'r', 'k'});
    const uint32_t n = (uint32_t)body.size();
    put(t, {(int)(n >> 24), (int)(n >> 16) & 255, (int)(n >> 8) & 255, (int)n & 255});
    t.insert(t.end(), body.begin(), body.end());
    return t;
}
static Bytes header(int format, int tracks, int division){
    Bytes h; put(h, {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, format, 0, tracks, division >> 8, division & 255});
    return h;
}
// The user's 1.MID: a one-bar strummed chord at 960 ticks per beat
static Bytes strum(){
    Bytes b;
    struct E { int tick, status, d1, d2; };
    const E ev[] = {{0, 0x90, 38, 84}, {16, 0x90, 50, 101}, {48, 0x90, 53, 91}, {160, 0x90, 57, 104}, {168, 0x90, 69, 127},
                    {1804, 0x90, 81, 127}, {3600, 0x80, 38, 0}, {3616, 0x80, 50, 0}, {3648, 0x80, 53, 0}, {3724, 0x80, 81, 0},
                    {3760, 0x80, 57, 0}, {3778, 0x80, 69, 0}, {3840, 0xb0, 123, 0}};
    int last = 0, running = 0;
    for(const E& e : ev){
        vlq(b, e.tick - last); last = e.tick;
        if(e.status != running){ b.push_back((unsigned char)e.status); running = e.status; }
        put(b, {e.d1, e.d2});
    }
    put(b, {0, 0xff, 0x2f, 0});
    Bytes f = header(0, 1, 960);
    const Bytes t = track(b);
    f.insert(f.end(), t.begin(), t.end());
    return f;
}

static void testParser(){
    midifile::File f;
    CHECK(midifile::parse(strum(), f));
    CHECK(f.notes.size() == 6);
    CHECK(near(f.endBeat, 4.0) && near(f.lengthBeats(), 4.0));
    CHECK(f.notes[0].pitch == 38 && near(f.notes[0].beat, 0.0) && near(f.notes[0].dur, 3600 / 960.0));
    CHECK(f.notes[1].pitch == 50 && near(f.notes[1].beat, 16 / 960.0));
    CHECK(near(f.notes[0].velocity, 84 / 127.0f, 1e-5));
    CHECK(f.notes[5].pitch == 81 && near(f.notes[5].beat, 1804 / 960.0));

    // format 1: tempo track + two note tracks, note-on velocity 0 as off, sysex, a hanging note
    Bytes t0; put(t0, {0, 0xff, 0x51, 3, 0x07, 0xa1, 0x20, 0, 0xff, 0x2f, 0});
    Bytes t1; put(t1, {0, 0xf0, 3, 1, 2, 0xf7, 0, 0x91, 60, 100, 0x60, 60, 0, 0, 0xff, 0x2f, 0});
    Bytes t2; put(t2, {0x60, 0x92, 64, 50, 0x81, 0x40, 0xff, 0x2f, 0});
    Bytes file = header(1, 3, 96);
    for(const Bytes& t : {track(t0), track(t1), track(t2)}) file.insert(file.end(), t.begin(), t.end());
    CHECK(midifile::parse(file, f));
    CHECK(f.tracks == 3 && f.notes.size() == 2);
    CHECK(near(f.bpm, 120.0));
    CHECK(f.notes[0].pitch == 60 && f.notes[0].channel == 1 && near(f.notes[0].dur, 1.0));
    CHECK(f.notes[1].pitch == 64 && f.notes[1].channel == 2 && near(f.notes[1].beat, 1.0) && near(f.notes[1].dur, 2.0));
    CHECK(near(f.endBeat, 3.0));

    // damaged input must not crash: every truncation, and some noise
    const Bytes whole = strum();
    for(size_t n = 0; n <= whole.size(); n++){ Bytes cut(whole.begin(), whole.begin() + n); midifile::parse(cut, f); }
    unsigned seed = 7;
    for(int i = 0; i < 20000; i++){
        Bytes noisy = whole;
        for(int k = 0; k < 3; k++){ seed = seed * 1664525u + 1013904223u; noisy[14 + (seed >> 8) % (noisy.size() - 14)] = (unsigned char)(seed >> 20); }
        midifile::parse(noisy, f);
    }
    Bytes smpte = header(0, 1, 0xe728);
    CHECK(!midifile::parse(smpte, f) && !f.error.empty());
    CHECK(!midifile::parse(Bytes{'R', 'I', 'F', 'F'}, f));
}

static void testOrder(){
    CHECK(midifile::naturalLess("2.MID", "10.MID"));
    CHECK(!midifile::naturalLess("10.MID", "2.MID"));
    CHECK(midifile::naturalLess("a2.mid", "A10.mid"));
    CHECK(midifile::naturalLess("1.MID", "1b.MID"));
    CHECK(!midifile::naturalLess("7.MID", "7.MID"));
}

static void testVoices(){
    midifile::File f;
    midifile::parse(strum(), f);
    auto v = midifile::allocateVoices(f.notes, 4.0, 8, true);
    CHECK(v.size() == 6);
    std::vector<int> used;
    for(const auto& n : v){ CHECK(n.voice >= 0 && n.voice < 8); used.push_back(n.voice); }
    std::sort(used.begin(), used.end());
    CHECK(std::unique(used.begin(), used.end()) == used.end());   // six overlapping notes: six voices
    // two voices: later notes steal, the stolen ones end where they were stolen
    v = midifile::allocateVoices(f.notes, 4.0, 2, true);
    for(size_t i = 0; i < v.size(); i++) for(size_t j = i + 1; j < v.size(); j++)
        if(v[i].voice == v[j].voice) CHECK(v[i].beat + v[i].dur <= v[j].beat + 1e-9);
    // a channel filter
    CHECK(midifile::allocateVoices(f.notes, 4.0, 8, true, 2).empty());
    CHECK(midifile::allocateVoices(f.notes, 4.0, 8, true, 1).size() == 6);
}

static void testSequence(){
    midifile::File f;
    midifile::parse(strum(), f);
    std::vector<midifile::Prepared> files(2);
    for(auto& p : files){ p.notes = midifile::allocateVoices(f.notes, 4.0, 8, true); p.length = 4.0; p.valid = true; }
    for(auto& n : files[1].notes) n.pitch += 12;
    midifile::Sequence s;
    s.setAll(0);
    // every bar the same six notes, wherever the span is cut
    CHECK(s.events(0, 4, files).size() == 6);
    CHECK(s.events(400, 404, files).size() == 6);
    size_t total = 0;
    for(double b = 0; b < 8; b += 0.37) total += s.events(b, std::min(8.0, b + 0.37), files).size();
    CHECK(total == 12);
    CHECK(near(s.events(4, 8, files)[1].beat, 4 + 16 / 960.0));
    // once
    s.loop = false;
    CHECK(s.events(0, 100, files).size() == 6 && s.events(4, 100, files).empty());
    s.loop = true;
    // half speed: a pass takes 8 beats
    s.speed = 0.5;
    CHECK(s.events(0, 8, files).size() == 6 && near(s.events(0, 8, files)[5].beat, 2 * 1804 / 960.0));
    s.speed = 1.0;
    // the next file from the next pass
    const double at = s.switchAtNextPass(5.0, files[0], 1);
    CHECK(near(at, 8.0));
    for(const auto& e : s.events(5, 8, files)) CHECK(e.pitch < 82);
    auto after = s.events(8, 12, files);
    CHECK(after.size() == 6 && after[0].pitch == 50);
    CHECK(s.fileAt(6.0) == 0 && s.fileAt(8.0) == 1 && s.lastFile() == 1);
    // behind the playhead the new file already stands (a transport loop restarting there)
    CHECK(s.events(0, 4, files)[0].pitch == 50);
    // at once
    s.setAll(0);
    s.switchNow(5.0, 1);
    CHECK(s.fileAt(5.0) == 1 && s.events(4, 8, files)[0].pitch == 50);
    // a change seen just after the bar line: the strum's first notes are not lost
    s.setAll(0);
    s.switchNow(4.02, 1);
    s.setCatch(4.02 - 0.2, 4.02 + 0.08, files);
    auto caught = s.events(4.02, 8, files);
    CHECK(caught.size() == 6);
    CHECK(near(caught[0].beat, 4.10) && near(caught[1].beat, 4.10 + 16 / 960.0));
    CHECK(s.events(3.5, 4.02, files).empty() || s.events(3.5, 4.02, files).back().beat < 3.9);
    CHECK(near(s.phaseAt(5.0, files), 0.25));
}

static void testChunk(){
    midifile::File f;
    midifile::parse(strum(), f);
    std::vector<midifile::Prepared> files(1);
    files[0].notes = midifile::allocateVoices(f.notes, 4.0, 16, true);
    files[0].length = 4.0; files[0].valid = true;
    midifile::Sequence s;
    s.setAll(0);
    std::vector<float> data;
    const int voices = 16, chunk = 384, tpb = 48;
    const auto frames = midifile::writeChunk(data, s, files, 384, chunk, tpb, voices, 0.0);   // beats 8..16: two bars
    CHECK(data.size() == (size_t)chunk * voices * 4);
    int notes = 0;
    for(int t = 0; t < chunk; t++) for(int v = 0; v < voices; v++) if(data[(t * voices + v) * 4] > 0) notes++;
    CHECK(notes == 12);
    // tick 0 holds the notes at file ticks 0 and 16 (0.8 of a player tick), the strum kept as offsets
    int inFirst = 0; float offsets = 0;
    for(int v = 0; v < voices; v++) if(data[v * 4] > 0){ inFirst++; offsets += data[v * 4 + 3]; }
    CHECK(inFirst == 2 && near(offsets, 0.8, 1e-4));
    CHECK(!frames.empty() && frames.front() == 0);
    for(int fr : frames){ bool any = false; for(int v = 0; v < voices; v++) any = any || data[(fr * voices + v) * 4] > 0; CHECK(any); }
    // durations in ticks
    for(int v = 0; v < voices; v++) if(data[v * 4] > 0 && near(data[v * 4 + 3], 0.0, 1e-6)) CHECK(near(data[v * 4 + 1], 3600 / 960.0 * 48, 1e-3));
}

int main(int argc, char** argv){
    testParser();
    testOrder();
    testVoices();
    testSequence();
    testChunk();
    if(argc > 1){
        int selected = 0;
        const auto paths = midifile::listFolder(argv[1], &selected);
        std::printf("%zu files (selected %d)\n", paths.size(), selected);
        for(const auto& p : paths){
            midifile::File f;
            const bool ok = midifile::load(p, f);
            std::printf("  %-12s %s  format %d, %d tracks, %d ppq, %zu notes, ends %.3f, loops %.0f beats, pitches %d..%d\n",
                        f.name.c_str(), ok ? "ok" : f.error.c_str(), f.format, f.tracks, f.ticksPerBeat, f.notes.size(),
                        f.endBeat, f.lengthBeats(), f.lowest(), f.highest());
        }
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
