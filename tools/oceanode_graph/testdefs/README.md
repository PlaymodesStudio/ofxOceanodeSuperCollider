Helper SynthDefs for nulltest.py, compiled with the app's sclang (2026-12-26):

    SynthDef(\BenchSeed, { RandSeed.ir(1, \seed.ir(1234)) })
    SynthDef(\BenchTapK16, { Out.ar(0, K2A.ar(In.kr(\in.kr(0), 16))) })
    SynthDef(\BenchGate16, { Out.ar(\out.kr(0), 16.collect { |i| LFPulse.ar(0.37 + (i * 0.11), 0, 0.4 + (i * 0.02)) }) })
    SynthDef(\BenchClock, { var b = Sweep.kr(0, \bpm.kr(120) / 60); ReplaceOut.kr(\out.kr(0), [b, 1, 0, b * 1.37 + 3]) })
