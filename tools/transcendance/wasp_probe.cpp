// Offline 32-bit Windows render driver for Mickey Perry's ReWasp FLHost.
// Run beside Plugins/Fruity/Generators/Wasp, with the supplied score filenames.
#include "flhost.h"
#include <algorithm>
#include <fstream>
#include <iterator>

extern float g_fcut,g_fres;
static int render(const std::string &base) {
    std::ifstream score(base + ".txt"), state(base + ".bin", std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(state)), {});
    int rate, frames;
    double bpm;
    if (!(score >> rate >> bpm >> frames) || bytes.size() != 169 || frames <= 0)
        return 2;
    FLHost host;
    host.SetSampleRate(rate);
    host.SetTempo(bpm);
    host.SetBlockSize(256);
    wchar_t path[MAX_PATH];
    DWORD size =
        GetFullPathNameW(L"Plugins\\Fruity\\Generators\\Wasp\\Wasp_Eng.dll", MAX_PATH, path, nullptr);
    if (!size || size >= MAX_PATH || !host.Load(path))
        return 3;
    // Engine v1 ignores SaveRestoreState. ProcessParam always writes, even
    // for REC_GetValue. Never query it with zero after setting up the voice.
    if (host.plug->Info->NumParams != 41 || bytes[0] != 1)
        return 4;
    std::ofstream log(base + ".params");
    for (int i = 0; i < 41; ++i) {
        int value;
        memcpy(&value, bytes.data() + 4 + i * 4, 4);
        char name[256] = {};
        host.plug->GetName(0, i, 0, name);
        log << i << "\t" << name << "\t" << value << "\n";
        host.plug->ProcessParam(i, value, REC_UpdateValue);
    }
    fprintf(stderr, "%s: %s, sent 41 controls\n", base.c_str(), host.plug->Info->LongName);
    host.SetPlaying(true);
    std::ofstream out(base + ".f32", std::ios::binary);
    float buf[512];
    int pos = 0, at, note;
    float vel;
    fprintf(stderr,"UseVoiceLevels %d %d\n",(int)host.plug->Dispatcher(FPD_UseVoiceLevels,0,0),(int)host.plug->Dispatcher(FPD_UseVoiceLevels,1,0));
    auto advance = [&](int end) {
        while (pos < end) {
            int n = std::min(end - pos, 256);
            host.Render(buf, n);
            out.write(reinterpret_cast<char *>(buf), n * 2 * sizeof(float));
            pos += n;
        }
    };
    while (score >> at >> note >> vel >> g_fcut >> g_fres) {
        if (at < pos || at > frames || note < 0 || note > 127 || vel < 0 || vel > 1)
            return 8;
        advance(at);
        if (vel > 0)
            host.NoteOn(note, vel);
        else
            host.NoteOff(note);
    }
    if (!score.eof())
        return 9;
    advance(frames);
    host.SetPlaying(false);
    return out.flush() ? 0 : 10;
}

int main(int argc, char **argv) {
    if (argc < 2 || FAILED(CoInitialize(nullptr)))
        return 1;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    for (int i = 1; i < argc; ++i) {
        int result = render(argv[i]);
        if (result) {
            fprintf(stderr, "render error %d\n", result);
            return result;
        }
    }
    CoUninitialize();
    return 0;
}
