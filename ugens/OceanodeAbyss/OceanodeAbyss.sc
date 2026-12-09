// The sound engine of ABYSS (Tentacletunes, GPL-3.0-only): see OceanodeAbyss.cpp.
// AbyssVoice: one voice before its amp envelope. pitch: oscillator 1's note
// (MIDI; audio or control). tune2 / tune3: semitones from it. wave: 0 sine,
// 1 triangle, 2 saw, 3 square. g1..gnoise: the mixer. ntype: 0 white, 1 pink,
// 2 brown, 3 digital, 4 metal, 5 crackle. fm, xmod, ring, chaos, res: 0..1.
// sync: 0 off, 1 osc 2, 2 osc 3, 3 both. cutoff: Hz (the filter's real corner,
// up to 8.8 kHz). ftype: 0 low, 1 band, 2 high. slot (read once): the voice's
// place among ABYSS's four, which sets where its oscillators start.
AbyssVoice : UGen {
    *ar { arg pitch = 57, tune2 = 12, tune3 = -12, wave1 = 2, wave2 = 3, wave3 = 2, pw = 0.5,
            g1 = 0.8, g2 = 0.7, g3 = 0.7, gsub = 0, gnoise = 0, ntype = 0,
            fm = 0, xmod = 0, ring = 0, sync = 0, chaos = 0, cutoff = 4000, res = 0.15, ftype = 0, slot = 0;
        ^this.multiNew('audio', pitch, tune2, tune3, wave1, wave2, wave3, pw, g1, g2, g3, gsub, gnoise, ntype,
            fm, xmod, ring, sync, chaos, cutoff, res, ftype, slot)
    }
}
// type: 0 soft, 1 hard, 2 fold, 3 fuzz, 4 crush, 5 decimate. drive, mix: 0..1. tone: Hz (18000: open).
AbyssDrive : UGen {
    *ar { arg in = 0, type = 0, drive = 0, tone = 10200, mix = 1;
        ^this.multiNew('audio', in, type, drive, tone, mix)
    }
    checkInputs { ^this.checkValidInputs }
}
// Two feedback delays. times in seconds (0.02 .. 1.4), fb 0..1.1, wobble 0..1,
// xfb 0..1, tone Hz, mode 0 series (1 into 2) / 1 parallel. lofi 1: the lines store every other
// sample, as ABYSS (dark); 0: every sample. Outputs [tap 1, tap 2].
AbyssDelays : MultiOutUGen {
    *ar { arg in = 0, time1 = 0.21, fb1 = 0.35, wobble1 = 0.1, time2 = 0.38, fb2 = 0.35, wobble2 = 0.1,
            xfb = 0, tone = 3900, mode = 0, lofi = 1;
        ^this.multiNew('audio', in, time1, fb1, wobble1, time2, fb2, wobble2, xfb, tone, mode, lofi)
    }
    init { arg ... theInputs;
        inputs = theInputs;
        ^this.initOutputs(2, rate)
    }
    checkInputs { ^this.checkValidInputs }
}
// ABYSS's REVERB. size 0..1 (decay 0.8 .. 60 s; 1: FREEZE), tone 0..1 (damping 500 Hz .. 10 kHz; 1: open),
// mod 0..1, shimmer 0..1 (the tail fed back an octave up). in: mono. Outputs [wet left, wet right].
AbyssReverb : MultiOutUGen {
    *ar { arg in = 0, size = 0.6, tone = 0.55, mod = 0.3, shimmer = 0;
        ^this.multiNew('audio', in, size, tone, mod, shimmer)
    }
    init { arg ... theInputs;
        inputs = theInputs;
        ^this.initOutputs(2, rate)
    }
    checkInputs { ^this.checkValidInputs }
}
