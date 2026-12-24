// PolyComb extras, compiled alongside polyCombParts.scd:
//
//   PCSpreadWide<C>  PolyCombSpread<C> for more than 16 voices: the voices
//                    (\voices of the 32 on \in) onto C speakers, the same
//                    placement and level compensation. Up to 16 voices the
//                    node keeps using PolyCombSpread<C>.
//   PCDelta<N>       the original PolyComb's DELTA source: how much a mix of
//                    two LFOs (\a, \b: control buses, N) moved over the last
//                    \window ms, |x - x(window ago)|, smoothed by a one-pole
//                    lowpass at 1000 / \window Hz, x \gain / 4 -> \out
//                    (control, N): a modulation source, 0 and up.
//   PCBlur<C>        Blur (Effect/Time/Delay/Blur.scd) as an insert: per
//                    channel an eight-stage allpass diffuser (stage delays
//                    \time ms x 1 .. 2.24, coefficient from \density), \blur
//                    sliding the wet tap from the input through the stages,
//                    \spread a fixed time offset per channel, \hipass /
//                    \lowpass on the wet, equal-power \mix. \on: dry.
(
var root, dir;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = root +/+ "PolyComb";
File.mkdir(root); File.mkdir(dir);

(1..16).do { |c|
    // Allocated only while morphing different voice counts. Each bank already
    // supplies its own pitch map, spatial placement and count compensation.
    SynthDef(("PCVoiceMorph" ++ c).asSymbol, {
        var inputs = NamedControl.kr(\inputs, 0 ! 33);
        var weights = NamedControl.kr(\weights, [1] ++ (0 ! 32)).lag(0.03);
        var sum = Mix(Array.fill(33, { |i| In.ar(inputs[i], c) * weights[i] }));
        Out.ar(\out.kr(0), sum);
    }).oceanodeShare(true).writeDefFile(dir);

    SynthDef(("PCSpreadWide" ++ c).asSymbol, {
        var v = \voices.kr(1).clip(1, 32);
        var sig = In.ar(\in.kr(0), 32).asArray;
        var pos = (NamedControl.kr(\pan, 0.5 ! 32) + Sanitize.kr(In.kr(\mpan.kr(0), 32))).asArray.collect { |p| p.lag(0.02) };
        var line = \line.kr(0).clip(0, 1);
        var comp = (v / c).max(1).sqrt.reciprocal;
        var out = 32.collect { |i|
            var x = sig[i] * (i < v);
            var p = pos[i];
            if(c == 1) { [x] } {
                if(c == 2) { Pan2.ar(x, (p.clip(0, 1) * 2) - 1) } {
                    PanAz.ar(c, x, ((p * 2) * (1 - line)) + ((p.clip(0, 1) * 2 * (c - 1) / c) * line), 1, 2, 0)
                }
            }
        }.sum;
        Out.kr(\vis.kr(0), pos);
        Out.ar(\out.kr(0), out * comp);
    }).oceanodeShare(true).writeDefFile(dir);
};

(1..32).do { |n|
    SynthDef(("PCDelta" ++ n).asSymbol, {
        var x = (In.kr(\a.kr(0), n) * \mixa.kr(0)) + (In.kr(\b.kr(0), n) * \mixb.kr(1));
        var win = \window.kr(1000).clip(1, 1000) / 1000;
        var moved = (x - DelayN.kr(x, 1, win)).abs;
        var smooth = OnePole.kr(moved, exp(-2pi * win.reciprocal / ControlRate.ir));
        Out.kr(\out.kr(0), Sanitize.kr(smooth * \gain.kr(3) * 0.25));
    }).oceanodeShare(true).writeDefFile(dir);
};
// PCEchoR<C>: the original PolyComb's delay (its Core cell): a line per
// speaker at \delay x (1 +- \spread) (alternating), each through a resonant
// peak-normalized 2-pole lowpass (\hi Hz, \res: -inf..0.98) and a one-pole
// highpass (\lo Hz); the lines' mean x \feed back into every line (the
// original: 0.5 x Feed x (L + R)); out: dry and the filtered lines crossfaded
// by \mix squared. \on: dry, the tail rings out.
(1..16).do { |c|
    SynthDef(("PCEchoR" ++ c).asSymbol, {
        var dry = In.ar(\in.kr(0), c).asArray;
        var on = \on.kr(1, 0.03);
        var t = \delay.kr(0.3, 0.05).clip(0.005, 4), lr = \spread.kr(0).clip(-0.33, 0.33);
        var times = if(c == 1, { [t] }, { c.collect { |i| t * (1 + (lr * (if(i.even, 1, -1)))) } });
        var fb = LocalIn.ar(1);
        var lines = c.collect { |i| DelayC.ar((dry[i] * on) + fb, 5.5, (times[i] - ControlDur.ir).max(0)) };
        var rq = (2 * (1 - \res.kr(0).clip(-4, 0.98).lag(0.03))).clip(0.04, 4);
        var hi = \hi.kr(8000).clip(20, SampleRate.ir * 0.45).lag(0.03);
        var lo = \lo.kr(40).clip(1, SampleRate.ir * 0.45).lag(0.03);
        // RLPF uses tan(pi * hi * rq / sr): rq up to 4 made that pole
        // mapping unstable within the Hi slider's range. RBJ's bilinear
        // lowpass is stable for every positive rq and cutoff below Nyquist.
        // Its resonant peak must also be <= 1 inside a feedback loop:
        // max |H| = 1/(rq * sqrt(1-rq^2/4)) when rq < sqrt(2), else 1.
        var peakGain = Select.kr(rq < 2.sqrt, [1, rq * (1 - (rq.squared * 0.25)).max(0).sqrt]);
        var wet = lines.collect { |x|
            var lp = BLowPass.ar(x, hi, rq) * peakGain;
            lp - OnePole.ar(lp, exp(-2pi * lo * SampleDur.ir))
        };
        var m = \mix.kr(0.3).clip(0, 1).squared * on;
        LocalOut.ar(Sanitize.ar(wet.sum / c * \feed.kr(0.5).clip(0, 0.98)));
        Out.ar(\out.kr(0), c.collect { |i| (dry[i] * (1 - m)) + (wet[i] * m) });
    }).oceanodeShare(true).writeDefFile(dir);
};
// PCCombR<N>: the original PolyComb's comb (ReaktorComb, OceanodeAnalog): the
// same note as PCComb (follows the note or fixed, + transpose, detune, \mcpitch),
// feedback up to 1.2 (the loop's saturator at \satlevel dB holds it), mix inside
// (dry / delayed, then the output saturator). \on: dry. It follows the note
// before PCPitch's glide (\note + 2n) and glides on its own (\combglide s).
// \combdamp 0..1: a one-pole low-pass in the loop (0: none, the comb as it was).
(1..32).do { |n|
    var kv = { |name, def| NamedControl.kr(name, def ! n) };
    var modIn = { |name| In.kr(NamedControl.kr(name, 0), n) };
    var raw = { In.kr(\note.kr(0) + (2 * n), n) };
    SynthDef(("PCCombR" ++ n).asSymbol, {
        var sig = In.ar(\in.kr(0), n);
        // Smooth pitch targets at audio rate so delay retuning has no GUI/control-block steps; the glide on top.
        // Fractional fixed-map contribution preserves live oscillator follow
        // while morphing between inherited and independent resonator maps.
        var cnote = Lag.ar(K2A.ar(kv.(\combpitch, 0) + kv.(\combtranspose, 0) + (raw.() * (1 - \combmode.kr(0).clip(0, 1)))), kv.(\combglide, 0).max(0.02)) +
            K2A.ar((({ Rand(-1, 1) } ! n) * kv.(\combdetune, 0)) + modIn.(\mcpitch));
        var rate = Lag.kr(kv.(\combvibrate, 5), 0.03) * (1 + (({ Rand(-1, 1) } ! n) * Lag.kr(kv.(\combvibrand, 0), 0.03).clip(0, 1)));
        var vibrato = SinOsc.kr(rate, { Rand(0, 2pi) } ! n) * Lag.kr(kv.(\combvibamt, 0), 0.03);
        var fc = (cnote + K2A.ar(vibrato)).clip(0, 135).midicps.clip(20, 20000);
        var fb = (kv.(\combfeed, 0.7) + modIn.(\mcfb)).clip(-1.2, 1.2);
        var level = Lag.kr(kv.(\satlevel, 48), 0.03).clip(0, 48).dbamp;
        var mix = (kv.(\combmix, 1) + modIn.(\mcmix)).clip(0, 1);
        var damp = Lag.kr(kv.(\combdamp, 0), 0.03).clip(0, 0.9999);
        var wet = Sanitize.ar(ReaktorComb.ar(sig, fc, fb, level, mix, 1, damp));
        Out.ar(\out.kr(0), LinXFade2.ar(sig, wet, \on.kr(1, 0.03) * 2 - 1));
    }).oceanodeShare(true).writeDefFile(dir);
};
// PCCombTwo<N> / PCCombColor<N>: the resonators of the later Reaktor PolyComb ensembles (7 .. 10), as PolycombBetaBox
// has them (Source/Special/polycombbetabox.scd: ReaktorComb2 / ReaktorColorComb, OceanodeAnalog), for the node's
// Resonator Model (Classic: PCCombR above, untouched). The note is PCCombR's (follows the note or fixed, transpose,
// detune, glide, vibrato, \mcpitch), and so are \combfeed (+ \mcfb), \combmix (+ \mcmix), \satlevel and \on.
//   PCCombTwo    "Comb2": y = x1 + gain * shelf(LP2(delay(y))), no saturator in the loop. gain: |\combfeed| through
//                the ensemble's Feed table (0.8 -> 0.994; 0.875 and above -> 0.9999, the comb rings for many
//                seconds), a negative feedback inverts the loop (odd harmonics). The loop's low-pass sits at
//                0.8 x note + 36 + 60 x (127 - \combcolor) / 127 semitones, with a low shelf of \combshelf dB below
//                131.7 Hz (the low teeth ring less). The input goes through the ensemble's 1-pole low-pass (set to
//                3464 Hz) and its 8 Hz high-pass; wet = the loop sum. The delay carries the ensemble's corrections
//                and its approximate pitch-to-frequency conversion (up to 5 cents, by pitch class).
//   PCCombColor  "Color": y = x + fb * sat(d), the line fed through a 2-pole low-pass at 127 - \combcolor
//                semitones; wet = the delayed signal d. sat: the loop's parabolic saturator at \satlevel dB, which is
//                what holds the loop once the feedback reaches 1 (it then howls at its pitch or sticks at a constant).
// Both: dry and wet through the ensemble's Crossfade (equal power: cos / sin of \combmix's quarter turn), then the
// ensemble's voice Saturator (+-2 out at +-4 in), which is what bounds a loop gain this close to 1.
(1..32).do { |n|
    var kv = { |name, def| NamedControl.kr(name, def ! n) };
    var modIn = { |name| In.kr(NamedControl.kr(name, 0), n) };
    var raw = { In.kr(\note.kr(0) + (2 * n), n) };
    // the resonators' note in semitones (audio rate), exactly as PCCombR works it out
    var combNote = {
        var cnote = Lag.ar(K2A.ar(kv.(\combpitch, 0) + kv.(\combtranspose, 0) + (raw.() * (1 - \combmode.kr(0).clip(0, 1)))), kv.(\combglide, 0).max(0.02)) +
            K2A.ar((({ Rand(-1, 1) } ! n) * kv.(\combdetune, 0)) + modIn.(\mcpitch));
        var rate = Lag.kr(kv.(\combvibrate, 5), 0.03) * (1 + (({ Rand(-1, 1) } ! n) * Lag.kr(kv.(\combvibrand, 0), 0.03).clip(0, 1)));
        var vibrato = SinOsc.kr(rate, { Rand(0, 2pi) } ! n) * Lag.kr(kv.(\combvibamt, 0), 0.03);
        (cnote + K2A.ar(vibrato)).clip(0, 135)
    };
    var feedback = { (kv.(\combfeed, 0.7) + modIn.(\mcfb)).clip(-1.2, 1.2) };
    var color = { Lag.kr(kv.(\combcolor, 8), 0.03).clip(0, 127) };
    // dry / wet (equal power), the voice Saturator, \on
    var finish = { |sig, wet|
        var m = (kv.(\combmix, 1) + modIn.(\mcmix)).clip(0, 1) * 0.5pi;
        var x = (sig * K2A.ar(m.cos)) + (wet * K2A.ar(m.sin));
        x = x.clip(-4, 4);
        x = x * (1 - (x.abs / 8));
        Out.ar(\out.kr(0), LinXFade2.ar(sig, Sanitize.ar(x), \on.kr(1, 0.03) * 2 - 1));
    };
    SynthDef(("PCCombTwo" ++ n).asSymbol, {
        var sig = In.ar(\in.kr(0), n);
        var note = combNote.(), pk = A2K.kr(note);
        // Reaktor's approximate pitch-to-frequency conversion (Core "Exp Approx"): its error in semitones, by pitch class
        var th = pk * (2pi / 12);
        var err = (0.092 + (5.039 * th.sin) - (0.588 * th.cos) - (0.716 * (2 * th).sin) + (0.463 * (2 * th).cos)) * 0.01;
        var fc = (note.midicps * K2A.ar(err.midiratio)).clip(20, 20000);
        var fb = feedback.();
        // the ensemble's Feed table (its Scanner and "Scale convex" macro), then the loop's own loss per turn (0.9995)
        var points = [0, 0.25, 0.6, 0.81, 0.88, 0.98, 0.99, 1.012];
        var p = (fb.abs * 8).clip(0, 7), k = p.floor.min(6);
        var lo = Select.kr(k, points), hi = Select.kr(k + 1, points);
        var x = 0.989 * (lo + ((p - k) * (hi - lo)));
        var gain = ((1 - ((10 ** (-7 * x / 20)) * (1 - x))) * 0.9995).clip(0, 0.9999) * fb.sign;
        var lp = ((0.8 * pk) + 36 + (60 * (127 - color.()) / 127)).clip(0, 140).midicps;
        var shelf = Lag.kr(kv.(\combshelf, -0.5), 0.03).clip(-12, 12);
        var xin = OnePole.ar(sig, 1 - (2pi * 3464 * SampleDur.ir));
        var y;
        xin = xin - OnePole.ar(xin, exp(-2pi * 8.18 * SampleDur.ir));
        y = ReaktorComb2.arExact(xin, fc, gain, lp, 131.7, shelf);
        finish.(sig, y - OnePole.ar(y, exp(-2pi * 8.18 * SampleDur.ir)));
    }).oceanodeShare(true).writeDefFile(dir);
    SynthDef(("PCCombColor" ++ n).asSymbol, {
        var sig = In.ar(\in.kr(0), n);
        var fc = combNote.().midicps.clip(20, 20000);
        var level = Lag.kr(kv.(\satlevel, 48), 0.03).clip(0, 48).dbamp;
        finish.(sig, ReaktorColorComb.arSat(sig, fc, feedback.(), (127 - color.()).clip(0, 140).midicps, 0, level));
    }).oceanodeShare(true).writeDefFile(dir);
};
// PCFilterR<N>: the original PolyComb's filters (ReaktorMulti4, OceanodeAnalog: a
// 4-pole ladder, its outputs mixed from the stages). \type: the node's filter type
// (0 .. 11, as its menu); the controls as PCFilter's.
(1..32).do { |n|
    var kv = { |name, def| NamedControl.kr(name, def ! n) };
    var modIn = { |name| In.kr(NamedControl.kr(name, 0), n) };
    var base = { In.kr(\note.kr(0) + n, n) };
    SynthDef(("PCFilterR" ++ n).asSymbol, {
        var sig = In.ar(\in.kr(0), n);
        var cut = kv.(\cutoff, 100) + (kv.(\keytrack, 0) * (base.() - 60)) + modIn.(\mcut);
        var fc = cut.clip(0, 135).midicps.clip(20, 20000);
        var wet = Sanitize.ar(ReaktorMulti4.ar(sig, fc, (kv.(\res, 0.3) + modIn.(\mres)).clip(0, 1), \type.kr(0)));
        Out.ar(\out.kr(0), LinXFade2.ar(sig, wet, \on.kr(1, 0.03) * 2 - 1));
    }).oceanodeShare(true).writeDefFile(dir);
};
// PCRingR<N>: the original PolyComb's ring modulator (its RingMod macro): a sine at
// the voice's note (+ a random detune per voice, \ringdetune st) x \ringratio, made
// unipolar and raised to a power set by \ringwidth (-1: 0, flat; 0: 1, the sine;
// 1: 8, narrow peaks), bipolar again; the voice multiplied by 1 - a + a x that
// (a: \ringmix, the amount, + its modulation).
(1..32).do { |n|
    var kv = { |name, def| NamedControl.kr(name, def ! n) };
    var modIn = { |name| In.kr(NamedControl.kr(name, 0), n) };
    var note = { In.kr(\note.kr(0), n) };
    SynthDef(("PCRingR" ++ n).asSymbol, {
        var sig = In.ar(\in.kr(0), n);
        var fixed = \ringmode.kr(0).clip(0,1);
        var pitch = ((1-fixed)*note.()) + (fixed*kv.(\ringpitch,72))
            + kv.(\ringtranspose, 0) + (({ Rand(-1, 1) } ! n) * kv.(\ringdetune, 0));
        var freq = (pitch.clip(0, 135).midicps * kv.(\ringratio, 1)).clip(0, SampleRate.ir * 0.45);
        var width = kv.(\ringwidth, 0).clip(-1, 1);
        var k = Select.kr(width > 0, [width + 1, 1 + (7 * width)]);
        var m = (((SinOsc.ar(freq) + 1) * 0.5).max(1.0e-9) ** k * 2) - 1;
        var a = (kv.(\ringmix, 1) + modIn.(\mrmix)).clip(0, 1);
        Out.ar(\out.kr(0), LinXFade2.ar(sig, sig * ((1 - a) + (a * m)), \on.kr(1, 0.03) * 2 - 1));
    }).oceanodeShare(true).writeDefFile(dir);
};
// PCBlur<C>: Blur's diffusion smear (Effect/Time/Delay/Blur.scd, the same
// network and ranges) as PolyComb's insert. No feedback loop and no echo:
// each allpass has its own tail, so attacks spread out in time.
(1..16).do { |c|
    SynthDef(("PCBlur" ++ c).asSymbol, {
        var maxStageDelay = 0.35;
        var stageRatios = [1.0, 1.12246205, 1.25992105, 1.41421356, 1.58740105, 1.78179744, 2.0, 2.24492410];
        var dry = In.ar(\in.kr(0), c).asArray;
        var time = \time.kr(8, 1/30).clip(0.1, 100);
        var blur = \blur.kr(0.75, 1/30).clip(0, 1);
        var coef = \density.kr(0.55, 1/30).clip(0, 1).linlin(0, 1, 0.25, 0.72);
        var spread = \spread.kr(1, 1/30).clip(0, 1);
        var hp = \hipass.kr(20, 1/30).clip(20, SampleRate.ir * 0.45);
        var lp = \lowpass.kr(20000, 1/30).clip(20, SampleRate.ir * 0.45).max(hp + 1);
        var mix = \mix.kr(0.5, 1/30).clip(0, 1) * \on.kr(1, 0.03);
        var out = c.collect { |i|
            var offset = if(c == 1) { 0 } { ((((i * 7) % 17) - 8) * 0.08) * spread };
            var base = (time * 0.001 * 2.pow(offset / 12)).clip(SampleDur.ir, maxStageDelay / stageRatios.last);
            var sig = dry[i], taps = [sig], wet;
            stageRatios.do { |ratio|
                var delay = (base * ratio).clip(SampleDur.ir, maxStageDelay);
                sig = AllpassC.ar(sig, maxStageDelay, delay, delay * (0.001.log / coef.clip(0.0001, 0.9999).log) * -1);
                taps = taps.add(sig);
            };
            wet = LPF.ar(HPF.ar(SelectX.ar(blur * (taps.size - 1), taps), hp), lp);
            (dry[i] * (1 - mix).sqrt) + (wet * mix.sqrt)
        };
        Out.ar(\out.kr(0), out);
    }).oceanodeShare(true).writeDefFile(dir);
};
"PolyComb extras written to ".post; dir.postln;
)
