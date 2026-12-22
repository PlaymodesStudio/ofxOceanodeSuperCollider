// AnalogBox's UGens: see OceanodeAnalog.cpp.
// MorphOsc: the LFOs' Width / Skew / Round shape as a band-limited oscillator
// (2x oversampled, polyBLEP / polyBLAMP, halfband), with phase modulation and hard sync.
MorphOsc : UGen {
    *ar { arg freq = 440.0, pm = 0.0, skew = 0.0, round = 0.5, pw = 0.5, centered = 1, syncFreq = 0.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', freq, pm, skew, round, pw, centered, syncFreq).madd(mul, add)
    }
}
// AnalogFilter: ZDF SVF / ladder, 2 or 4 poles (mode 0 SVF2, 1 SVF4, 2 Ladder2, 3 Ladder4),
// type 0 LP, 1 BP, 2 HP, 3 notch; drive (input gain into tanh), sat (tanh in the loop), feedback.
// mode 4 Comb: one period of freq, res its gain; type 0 feedback +, 1 feedback -, 2 feedforward +,
// 3 feedforward -; feedback damps the loop.
AnalogFilter : UGen {
    *ar { arg in = 0.0, freq = 1000.0, res = 0.0, mode = 3, type = 0, drive = 1.0, sat = 0.0, feedback = 0.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, res, mode, type, drive, sat, feedback).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}
// ReaktorComb: the original PolyComb's comb: one period of freq, feedback fb through a
// parabolic saturator at level (full saturation there; fb may exceed 1), out: dry and
// the delayed signal crossfaded by mix, through the same saturator at outLevel.
// damp 0..1: one-pole low-pass in the loop (0: none).
ReaktorComb : UGen {
    *ar { arg in = 0.0, freq = 440.0, fb = 0.9, level = 1.0, mix = 1.0, outLevel = 1.0, damp = 0.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, fb, level, mix, outLevel, damp).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}

// ReaktorMulti4: the original PolyComb's filters (Reaktor's Multi/LP 4-Pole): a 4-pole
// ladder, res 0..1 (1: self-oscillation), its outputs mixed from the stages; type as
// PolyComb's: 0 LP4, 1 HP2, 2 BP2, 3 notch, 4 LP2, 5 LP4, 6 HP2, 7 HP4, 8 BP2, 9 BP4, 10 BL4, 11 notch
ReaktorMulti4 : UGen {
    *ar { arg in = 0.0, freq = 1000.0, res = 0.0, type = 0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, res, type).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}

// ReaktorColorComb: one voice of NI's Resonator macro: y = in + fb * delay(LP(y)), one period
// of freq in the loop, LP the macro's Color filter (2-pole state-variable low-pass at color Hz,
// res 0..1 as Reaktor's: 0 is Q 0.5). Out: y.
ReaktorColorComb : UGen {
    *ar { arg in = 0.0, freq = 440.0, fb = 0.9, color = 4000.0, res = 0.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, fb, color, res).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}

// ReaktorComb2: the Comb2 resonator of the Reaktor PolyComb ensembles: y = in + gain * shelf(LP2(delay(y))),
// one period of freq in the loop, LP2 at lpfreq (Q 0.5), a first-order low shelf of shelfdb dB below
// shelffreq. gain is the loop gain itself (below 1). Out: y, the loop sum.
ReaktorComb2 : UGen {
    *ar { arg in = 0.0, freq = 440.0, gain = 0.99, lpfreq = 10000.0, shelffreq = 130.0, shelfdb = 0.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, gain, lpfreq, shelffreq, shelfdb).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}

// ReaktorSVF4: Reaktor 6's Multi/LP 4-Pole exactly (two Chamberlin SVFs in series, Reaktor's
// coefficient tables). freq Hz, res 0..1; out: 0 HP2 1 BP2 2 LP2 3 BP4 4 BL4 5 LP4
ReaktorSVF4 : UGen {
    *ar { arg in = 0.0, freq = 1000.0, res = 0.0, out = 3, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, res, out).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}

// PhaserStages: first-order allpasses (TPT, safe when swept) with one-sample feedback from the
// chain's output (soft clipped). stages 1..16, feedback -0.98..0.98, spread octaves across the
// stages. Out: the chain's output (add the dry for the notches).
PhaserStages : UGen {
    *ar { arg in = 0.0, freq = 1000.0, stages = 6, feedback = 0.0, spread = 0.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, stages, feedback, spread).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}
