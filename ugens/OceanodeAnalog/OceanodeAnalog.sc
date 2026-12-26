// AnalogBox's UGens: see OceanodeAnalog.cpp.
// MorphOsc: the LFOs' Width / Skew / Round shape as a band-limited oscillator
// (2x oversampled, polyBLEP / polyBLAMP, halfband), with phase modulation and hard sync.
MorphOsc : UGen {
    // awake: a block with every sample <= 0 computes nothing and holds the last value (a silent voice)
    *ar { arg freq = 440.0, pm = 0.0, skew = 0.0, round = 0.5, pw = 0.5, centered = 1, syncFreq = 0.0, awake = 1, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', freq, pm, skew, round, pw, centered, syncFreq, awake).madd(mul, add)
    }
}
// AnalogFilter: ZDF SVF / ladder, 2 or 4 poles (mode 0 SVF2, 1 SVF4, 2 Ladder2, 3 Ladder4),
// type 0 LP, 1 BP, 2 HP, 3 notch; drive (input gain into tanh), sat (tanh in the loop), feedback.
// mode 4 Comb: one period of freq, res its gain; type 0 feedback +, 1 feedback -, 2 feedforward +,
// 3 feedforward -; feedback damps the loop.
AnalogFilter : UGen {
    // awake: as MorphOsc's (a block all <= 0: nothing computed, the last value held, the state kept)
    *ar { arg in = 0.0, freq = 1000.0, res = 0.0, mode = 3, type = 0, drive = 1.0, sat = 0.0, feedback = 0.0, awake = 1, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, res, mode, type, drive, sat, feedback, awake).madd(mul, add)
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
    // PolyComb 1.7 / 6 / 7: law 0 linear, 1 equal power (dry / wet); extra: samples added to the loop;
    // dc: Hz of a high-pass on what goes round the loop (0: none). This variant's line reaches one second (freq down to 1 Hz)
    // active: at or below 0.5 the UGen outputs zeros and computes nothing (its state kept)
    // damp (2026-12-26, after active): the loop's one-pole low-pass, as ar's damp (PolycombBox's Comb Damp; 0: none, the
    // same samples). The plugin always had the input here; the class passed 0
    *arLegacy { arg in = 0.0, freq = 440.0, fb = 0.9, level = 1.0, mix = 1.0, outLevel = 1.0, law = 0, extra = 0, dc = 0, active, damp = 0;
        ^if(active.isNil) { this.multiNew('audio', in, freq, fb, level, mix, outLevel, damp, law, extra, dc) }
            { this.multiNew('audio', in, freq, fb, level, mix, outLevel, damp, law, extra, dc, active) }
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
    // the ensemble's loop exactly: its saturator in front of the feedback, level satlevel (linear: 1 = 0 dB),
    // Reaktor's own Multi 2-Pole as the loop filter (color up to Nyquist); the output is the delayed signal
    // itself (the ensemble's wet tap), not the loop sum
    // active: at or below 0.5 the UGen outputs zeros and computes nothing (its state kept)
    *arSat { arg in = 0.0, freq = 440.0, fb = 0.9, color = 4000.0, res = 0.0, satlevel = 1.0, active;
        ^if(active.isNil) { this.multiNew('audio', in, freq, fb, color, res, satlevel) }
            { this.multiNew('audio', in, freq, fb, color, res, satlevel, active) }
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
    // the ensemble's loop exactly: Reaktor's own Multi 2-Pole as the loop filter (lpfreq up to Nyquist: no loss,
    // no delay there) and its two delay corrections (the table by the filter's pitch, one sample less the gain)
    // active: at or below 0.5 the UGen outputs zeros and computes nothing (its state kept)
    *arExact { arg in = 0.0, freq = 440.0, gain = 0.99, lpfreq = 10000.0, shelffreq = 130.0, shelfdb = 0.0, active;
        ^if(active.isNil) { this.multiNew('audio', in, freq, gain, lpfreq, shelffreq, shelfdb, 1) }
            { this.multiNew('audio', in, freq, gain, lpfreq, shelffreq, shelfdb, 1, active) }
    }
    checkInputs { ^this.checkValidInputs }
}

// ReaktorSVF4: Reaktor 6's Multi/LP 4-Pole exactly (two Chamberlin SVFs in series, Reaktor's
// coefficient tables). freq Hz, res 0..1; out: 0 HP2 1 BP2 2 LP2 3 BP4 4 BL4 5 LP4; out (or pos) below -0.5: idle
// (zeros, the filter not computed, its state kept)
ReaktorSVF4 : UGen {
    *ar { arg in = 0.0, freq = 1000.0, res = 0.0, out = 3, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, res, out).madd(mul, add)
    }
    // pos: a position 0..5 along the six outputs, linear between neighbours (Reaktor's Selector / Scanner)
    *arMix { arg in = 0.0, freq = 1000.0, res = 0.0, pos = 2.0;
        ^this.multiNew('audio', in, freq, res, pos, 1)
    }
    checkInputs { ^this.checkValidInputs }
}

// PolyCombOsc: the Osc macro of the Reaktor PolyComb 10 ensemble, one voice. wave: 0 Saw 1 SawFM 2 Pulse
// 3 Triangle 4 Sine 5 Noise 6 Geiger 7 Impulse 8 2 Saws (PolyComb 1.7); PolycombBox's 9 SuperSaw 10 White 11 Dust;
// pw -1..1 (pulse width; Dust: its rate freq * 2^(10 pw), -1..0); exponent y of the shaper
// sign(x) |x|^y (1 = off); FM (waves 1..4 and 9): a sine of fmfreq Hz times fmdepth Hz added to freq;
// regular 0..1: the Geiger's regularity, the SuperSaw's detune (PolycombBox's SS Detune).
PolyCombOsc : UGen {
    *ar { arg freq = 440.0, wave = 0, pw = 0.0, exponent = 1.0, fmfreq = 440.0, fmdepth = 0.0, regular = 1.0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', freq, wave, pw, exponent, fmfreq, fmdepth, regular).madd(mul, add)
    }
    // Source 2 of polycombBetaBox: in x (1 - mix) + this oscillator x mix (mix, active: control rate). While active is 0
    // or below: in as it is, the oscillator computes and draws nothing (no cost). Calls without it (*ar) are as they were.
    *arMix { arg in = 0.0, mix = 0.0, active = 1.0, freq = 440.0, wave = 0, pw = 0.0, exponent = 1.0, fmfreq = 440.0, fmdepth = 0.0, regular = 1.0;
        ^this.multiNew('audio', freq, wave, pw, exponent, fmfreq, fmdepth, regular, active, in, mix)
    }
}

// PolyCombBoxFilter: PolycombBox's filters with SC's own UGens' arithmetic, only the selected type computed.
// freq Hz, res 0..1, type (control rate, rounded): -1 (below -0.5) the input as it is; 0 LP 1 HP (LPF / HPF
// crossfaded into BLowPass4 / BHiPass4 by res, PCFilter) 2 BP 3 notch (BPF / BRF); 4..11 PCFilterSlopes: 4 BLowPass
// 5 BLowPass4 6 BHiPass 7 BHiPass4 8 BPF 9 BPF x2 10 four one-poles (6 dB HP + 18 dB LP) 11 BRF x2 (freq clipped to
// 20 .. min(0.45 SR, 20000)); 12..23 ReaktorMulti4's types 0..11
PolyCombBoxFilter : UGen {
    *ar { arg in = 0.0, freq = 1000.0, res = 0.0, type = 0, mul = 1.0, add = 0.0;
        ^this.multiNew('audio', in, freq, res, type).madd(mul, add)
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

// PolyComb 1.7's RingMod macro: in * ((1 - amount) + amount * (2 w - 1)), w = ((sin + 1) / 2) ^ exponent,
// the sine at freq * ratio * 2^(detune / 12) Hz. amount 0: the input as it is.
PolyCombRing : UGen {
    *ar { arg in = 0.0, freq = 440.0, ratio = 1.0, detune = 0.0, exponent = 1.0, amount = 0.0;
        ^this.multiNew('audio', in, freq, ratio, detune, exponent, amount)
    }
    checkInputs { ^this.checkValidInputs }
}

// PolyComb 1.7's "AM per voice" of a POLY LFO: in * ((1 - amount) + amount * a), a = w ^ power (invert: 1 - a),
// w from ph = (voice - 1) / voices * length + phase by wave: 0 (1 + sin 2 pi ph) / 2, 1 frac ph, 2 1 - frac ph,
// 3 frac ph > power / 10.
PolyCombAM : UGen {
    *kr { arg in = 0.0, voice = 1, voices = 24, amount = 0.0, wave = 0, length = 1.0, phase = 0.0, power = 1.0, invert = 0;
        ^this.multiNew('control', in, voice, voices, amount, wave, length, phase, power, invert)
    }
}

// PolyComb 1.7's DELTA: gain / 4 * LP1(|x(t) - x(t - time)|), x = amountA a + amountB b, the low-pass at
// 1 / time Hz; time in seconds, up to 1.
PolyCombDelta : UGen {
    *kr { arg a = 0.0, b = 0.0, amountA = 0.0, amountB = 1.0, time = 1.0, gain = 0.0;
        ^this.multiNew('control', a, b, amountA, amountB, time, gain)
    }
    // PolyComb 6: the result to a power, then through a one-pole low-pass at lowpass Hz (0: none)
    *krPow { arg a = 0.0, b = 0.0, amountA = 0.0, amountB = 1.0, time = 1.0, gain = 0.0, power = 1.0, lowpass = 0.0;
        ^this.multiNew('control', a, b, amountA, amountB, time, gain, power, lowpass)
    }
}

// PolyCombShaper: PolycombBox's sine shaper, XFade2(in, sin(in x drive), pan), computed only while on > 0.5
// (otherwise the input passes): drive 0..30, pan -1..1 (dry .. shaped, equal power).
PolyCombShaper : UGen {
    *ar { arg in = 0.0, drive = 1.0, pan = 1.0, on = 1;
        ^this.multiNew('audio', in, drive, pan, on)
    }
    checkInputs { ^this.checkValidInputs }
}

// PolyCombEnd: polycombBetaBox's end stage, only the chosen one computed: mode 0 the ensemble's Saturator
// (c = in.clip(-4, 4); c * (1 - |c| / 8)), 1 PolyCombShaper (the sine shaper: drive, pan), 2 the input as it is
PolyCombEnd : UGen {
    *ar { arg in = 0.0, drive = 1.0, pan = 1.0, mode = 0;
        ^this.multiNew('audio', in, drive, pan, mode)
    }
    checkInputs { ^this.checkValidInputs }
}

// OnePoleGate: SC's OnePole (coef at control rate) sample for sample while on > 0.5; at or below: zeros, nothing
// computed, its state kept
OnePoleGate : UGen {
    *ar { arg in = 0.0, coef = 0.5, on = 1;
        ^this.multiNew('audio', in, coef, on)
    }
    checkInputs { ^this.checkValidInputs }
}

// ShareOut / ShareIn: control values a synth makes for synths after it in its group (polycombBetaBox's shared synth for
// its voices). The bus holds 2 x n channels: this block's values, then the block before's. ShareIn reads this block's,
// and when its synth is made the block before's (scsynth makes a synth at its first block, after the synths before it
// have run theirs): so a synth made with the writer starts from what the writer's units started from.
ShareOut : Out {}
ShareIn : MultiOutUGen {
    *kr { arg bus = 0, numChannels = 1;
        ^this.multiNew('control', numChannels, bus)
    }
    init { arg numChannels ... argBus;
        inputs = argBus.asArray;
        ^this.initOutputs(numChannels, rate)
    }
}
