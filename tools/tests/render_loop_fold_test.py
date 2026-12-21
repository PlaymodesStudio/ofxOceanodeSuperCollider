#!/usr/bin/env python3
"""Render Audio's Loopable cut: trimFloatWav with a fold (2026-12-21).

A loopable render is exactly In..Out long and the tail (what rings on past
Out) is added back onto its start, wrapping when the tail is longer than the
loop. The real code is compiled: the WAV helpers are cut out of
ofxOceanodeSuperColliderController.cpp and trimFloatWav out of its Wav.inl,
around stubs for openFrameworks' logging.

Checks, on a stereo file whose samples encode their own frame number:
  - without a fold: the plain cut, unchanged;
  - a fold shorter than the loop: start + tail, the rest untouched;
  - a fold longer than the loop: wraps, every pass added;
  - a fold past the input's end: only what exists is added;
  - the reported peak is the folded file's.
"""
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CPP = (ROOT / 'src/ofxOceanodeSuperColliderController.cpp').read_text()
INL = (ROOT / 'src/ofxOceanodeSuperColliderControllerWav.inl').read_text()

helpers = CPP[CPP.index('struct floatWavLayout {'):]
helpers = helpers[:helpers.index('} // namespace')]
start = INL.index('bool ofxOceanodeSuperColliderController::trimFloatWav(')
end = INL.index('bool ofxOceanodeSuperColliderController::removeDCOffsetInPlace(')
trim = INL[start:end]

source = r'''
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
struct ofLogWarning {
    explicit ofLogWarning(const char*) {}
    template<class T> ofLogWarning& operator<<(const T& v) { std::cerr << v; return *this; }
    ~ofLogWarning() { std::cerr << "\n"; }
};
struct ofxOceanodeSuperColliderController {
    static bool trimFloatWav(const std::string& input, const std::string& output,
                             double startSeconds, double seconds, double& peak, double foldSeconds = 0.0);
};
namespace {
''' + helpers + '''
}
''' + trim + r'''
int main(int argc, char** argv) {
    double peak = 0.0;
    const bool ok = ofxOceanodeSuperColliderController::trimFloatWav(argv[1], argv[2], std::atof(argv[3]),
                                                                     std::atof(argv[4]), peak, std::atof(argv[5]));
    std::printf("%d %.9g\n", ok ? 1 : 0, peak);
    return ok ? 0 : 1;
}
'''

RATE, CHANNELS = 1000, 2


def write_wav(path, frames):
    data = b''.join(struct.pack('<ff', *f) for f in frames)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 4 + 26 + 12 + 8 + len(data)) + b'WAVE')
        f.write(b'fmt ' + struct.pack('<IHHIIHHH', 18, 3, CHANNELS, RATE, RATE * CHANNELS * 4, CHANNELS * 4, 32, 0))
        f.write(b'fact' + struct.pack('<II', 4, len(frames)))
        f.write(b'data' + struct.pack('<I', len(data)) + data)


def read_wav(path):
    raw = Path(path).read_bytes()
    assert raw[:4] == b'RIFF' and raw[8:12] == b'WAVE'
    assert struct.unpack('<I', raw[4:8])[0] == len(raw) - 8, 'RIFF size'
    at = raw.index(b'data')
    size = struct.unpack('<I', raw[at + 4:at + 8])[0]
    assert at + 8 == 58 and at + 8 + size == len(raw), 'header layout'
    values = struct.unpack(f'<{size // 4}f', raw[at + 8:])
    return [values[i:i + 2] for i in range(0, len(values), 2)]


with tempfile.TemporaryDirectory(prefix='render-fold-') as directory:
    out = Path(directory)
    (out / 'fold.cpp').write_text(source)
    build = subprocess.run(['clang++', '-std=c++17', '-O1', '-Wall', '-o', str(out / 'fold'), str(out / 'fold.cpp')],
                           capture_output=True, text=True)
    assert build.returncode == 0, build.stderr
    # Frame n: left n / 1000, right -n / 1000 (exact in float for these sizes)
    total = 3000
    frames = [(n / 1000.0, -n / 1000.0) for n in range(total)]
    write_wav(out / 'in.wav', frames)

    def cut(start, seconds, fold):
        result = subprocess.run([str(out / 'fold'), str(out / 'in.wav'), str(out / 'out.wav'),
                                 str(start), str(seconds), str(fold)], capture_output=True, text=True)
        assert result.returncode == 0, result.stdout + result.stderr
        peak = float(result.stdout.split()[1])
        return read_wav(out / 'out.wav'), peak

    def expected(first, length, fold):
        wanted = [list(frames[first + i]) for i in range(length)]
        for i in range(fold):
            source = first + length + i
            if source >= total:
                break
            wanted[i % length][0] += frames[source][0]
            wanted[i % length][1] += frames[source][1]
        return wanted

    def check(name, start, seconds, fold):
        got, peak = cut(start, seconds, fold)
        want = expected(round(start * RATE), round(seconds * RATE), round(fold * RATE))
        assert len(got) == len(want), (name, len(got), len(want))
        for i, (g, w) in enumerate(zip(got, want)):
            assert abs(g[0] - w[0]) < 1e-4 and abs(g[1] - w[1]) < 1e-4, (name, i, g, w)
        top = max(max(abs(a), abs(b)) for a, b in want)
        assert abs(peak - top) < 1e-4, (name, peak, top)
        print(f'PASS: {name}')

    check('no fold: the plain cut', 0.1, 1.0, 0.0)
    check('fold shorter than the loop', 0.1, 1.0, 0.3)
    check('fold longer than the loop wraps', 0.25, 0.4, 1.0)
    check('fold past the end of the input', 1.5, 1.0, 2.0)
    check('loop up to the end, nothing to fold', 2.0, 1.0, 0.5)
