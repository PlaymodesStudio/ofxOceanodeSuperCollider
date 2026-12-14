// One SynthDef per (class, input slot its output shares a buffer with), plus one where it shares none.
var dir = thisProcess.argv[0];
var sig = {|i| SinOsc.ar(200 + (37 * i)) * 0.5 };
var freq = {|i| SinOsc.ar(3 + i).range(300, 2000) };
var small = {|i| SinOsc.ar(5 + i).range(0.01, 0.2) };
var unit = {|i| LFSaw.ar(7 + i).range(0.05, 0.95) };
var trig = {|i| Impulse.ar(50 + (i * 7)) };
var idx = {|i| LFSaw.ar(11 + i).range(0, 2.99) };
var cases = [
	[\Ringz, {|a| Ringz.ar(a[0], a[1], a[2]) }, [sig, freq, small]],
	[\Formlet, {|a| Formlet.ar(a[0], a[1], a[2], a[3]) }, [sig, freq, small, small]],
	[\BPF, {|a| BPF.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\BRF, {|a| BRF.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\RLPF, {|a| RLPF.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\RHPF, {|a| RHPF.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\Resonz, {|a| Resonz.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\LPF, {|a| LPF.ar(a[0], a[1]) }, [sig, freq]],
	[\HPF, {|a| HPF.ar(a[0], a[1]) }, [sig, freq]],
	[\BLowPass, {|a| BLowPass.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\BHiPass, {|a| BHiPass.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\BBandPass, {|a| BBandPass.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\BAllPass, {|a| BAllPass.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\BPeakEQ, {|a| BPeakEQ.ar(a[0], a[1], a[2], a[3] * 12) }, [sig, freq, unit, unit]],
	[\BLowShelf, {|a| BLowShelf.ar(a[0], a[1], a[2], a[3] * 12) }, [sig, freq, unit, unit]],
	[\BHiShelf, {|a| BHiShelf.ar(a[0], a[1], a[2], a[3] * 12) }, [sig, freq, unit, unit]],
	[\MidEQ, {|a| MidEQ.ar(a[0], a[1], a[2], a[3] * 12) }, [sig, freq, unit, unit]],
	[\Select, {|a| Select.ar(a[0], [a[1], a[2], a[3]]) }, [idx, sig, sig, sig]],
	[\Sweep, {|a| Sweep.ar(a[0], a[1]) }, [trig, unit]],
	[\Latch, {|a| Latch.ar(a[0], a[1]) }, [sig, trig]],
	[\Gate, {|a| Gate.ar(a[0], a[1] - 0.5) }, [sig, unit]],
	[\Lag, {|a| Lag.ar(a[0], a[1]) }, [sig, small]],
	[\Lag2, {|a| Lag2.ar(a[0], a[1]) }, [sig, small]],
	[\Lag3, {|a| Lag3.ar(a[0], a[1]) }, [sig, small]],
	[\LagUD, {|a| LagUD.ar(a[0], a[1], a[2]) }, [sig, small, small]],
	[\Lag2UD, {|a| Lag2UD.ar(a[0], a[1], a[2]) }, [sig, small, small]],
	[\Lag3UD, {|a| Lag3UD.ar(a[0], a[1], a[2]) }, [sig, small, small]],
	[\VarLag, {|a| VarLag.ar(a[0], a[1]) }, [sig, small]],
	[\Ramp, {|a| Ramp.ar(a[0], a[1]) }, [sig, small]],
	[\Slew, {|a| Slew.ar(a[0], a[1] * 100, a[2] * 100) }, [sig, unit, unit]],
	[\OnePole, {|a| OnePole.ar(a[0], a[1]) }, [sig, unit]],
	[\OneZero, {|a| OneZero.ar(a[0], a[1]) }, [sig, unit]],
	[\TwoPole, {|a| TwoPole.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\TwoZero, {|a| TwoZero.ar(a[0], a[1], a[2]) }, [sig, freq, unit]],
	[\FOS, {|a| FOS.ar(a[0], a[1], a[2], a[3]) }, [sig, unit, unit, unit]],
	[\SOS, {|a| SOS.ar(a[0], a[1], a[2], a[3], a[4] * 0.5, a[5] * 0.4) }, [sig, unit, unit, unit, unit, unit]],
	[\Integrator, {|a| Integrator.ar(a[0], a[1]) }, [sig, unit]],
	[\LeakDC, {|a| LeakDC.ar(a[0], a[1]) }, [sig, unit]],
	[\Decay, {|a| Decay.ar(a[0], a[1]) }, [trig, small]],
	[\Decay2, {|a| Decay2.ar(a[0], a[1] * 0.1, a[2]) }, [trig, small, small]],
	[\Slope, {|a| Slope.ar(a[0]) }, [sig]],
	[\HPZ1, {|a| HPZ1.ar(a[0]) }, [sig]],
	[\HPZ2, {|a| HPZ2.ar(a[0]) }, [sig]],
	[\LPZ1, {|a| LPZ1.ar(a[0]) }, [sig]],
	[\LPZ2, {|a| LPZ2.ar(a[0]) }, [sig]],
	[\SinOsc, {|a| SinOsc.ar(a[0], a[1]) }, [freq, unit]],
	[\FSinOsc, {|a| FSinOsc.ar(a[0]) }, [freq]],
	[\LFSaw, {|a| LFSaw.ar(a[0]) }, [freq]],
	[\LFPulse, {|a| LFPulse.ar(a[0], 0, a[1]) }, [freq, unit]],
	[\LFTri, {|a| LFTri.ar(a[0]) }, [freq]],
	[\LFPar, {|a| LFPar.ar(a[0]) }, [freq]],
	[\LFCub, {|a| LFCub.ar(a[0]) }, [freq]],
	[\VarSaw, {|a| VarSaw.ar(a[0], 0, a[1]) }, [freq, unit]],
	[\SyncSaw, {|a| SyncSaw.ar(a[0], a[1] * 2) }, [freq, freq]],
	[\Saw, {|a| Saw.ar(a[0]) }, [freq]],
	[\Pulse, {|a| Pulse.ar(a[0], a[1]) }, [freq, unit]],
	[\Blip, {|a| Blip.ar(a[0], a[1] * 20) }, [freq, unit]],
	[\Formant, {|a| Formant.ar(a[0], a[1] * 2, a[2] * 3) }, [freq, freq, freq]],
	[\Impulse, {|a| Impulse.ar(a[0], a[1]) }, [freq, unit]],
	[\Phasor, {|a| Phasor.ar(a[0], a[1], a[2] * 0.1, a[3] + 2, a[4]) }, [trig, unit, unit, unit, unit]],
	[\DelayN, {|a| DelayN.ar(a[0], 0.3, a[1]) }, [sig, small]],
	[\DelayL, {|a| DelayL.ar(a[0], 0.3, a[1]) }, [sig, small]],
	[\DelayC, {|a| DelayC.ar(a[0], 0.3, a[1]) }, [sig, small]],
	[\CombN, {|a| CombN.ar(a[0], 0.3, a[1], a[2]) }, [sig, small, unit]],
	[\CombL, {|a| CombL.ar(a[0], 0.3, a[1], a[2]) }, [sig, small, unit]],
	[\CombC, {|a| CombC.ar(a[0], 0.3, a[1], a[2]) }, [sig, small, unit]],
	[\AllpassN, {|a| AllpassN.ar(a[0], 0.3, a[1], a[2]) }, [sig, small, unit]],
	[\AllpassL, {|a| AllpassL.ar(a[0], 0.3, a[1], a[2]) }, [sig, small, unit]],
	[\AllpassC, {|a| AllpassC.ar(a[0], 0.3, a[1], a[2]) }, [sig, small, unit]],
	[\Trig, {|a| Trig.ar(a[0], a[1] * 0.05) }, [trig, small]],
	[\Trig1, {|a| Trig1.ar(a[0], a[1] * 0.05) }, [trig, small]],
	[\TDelay, {|a| TDelay.ar(a[0], a[1] * 0.05) }, [trig, small]],
	[\ToggleFF, {|a| ToggleFF.ar(a[0]) }, [trig]],
	[\SetResetFF, {|a| SetResetFF.ar(a[0], a[1]) }, [trig, trig]],
	[\PulseCount, {|a| PulseCount.ar(a[0], a[1]) }, [trig, trig]],
	[\PulseDivider, {|a| PulseDivider.ar(a[0], 3) }, [trig]],
	[\Stepper, {|a| Stepper.ar(a[0], a[1], 0, 7) }, [trig, trig]],
	[\Changed, {|a| Changed.ar(a[0]) }, [sig]],
	[\Schmidt, {|a| Schmidt.ar(a[0], a[1] * -0.2, a[2] * 0.2) }, [sig, unit, unit]],
	[\Peak, {|a| Peak.ar(a[0], a[1]) }, [sig, trig]],
	[\RunningMax, {|a| RunningMax.ar(a[0], a[1]) }, [sig, trig]],
	[\RunningMin, {|a| RunningMin.ar(a[0], a[1]) }, [sig, trig]],
	[\XFade2, {|a| XFade2.ar(a[0], a[1], a[2] * 2 - 1, a[3]) }, [sig, sig, unit, unit]],
	[\LinXFade2, {|a| LinXFade2.ar(a[0], a[1], a[2] * 2 - 1) }, [sig, sig, unit]],
	[\Clip, {|a| Clip.ar(a[0], a[1] * -0.3, a[2] * 0.3) }, [sig, unit, unit]],
	[\Wrap, {|a| Wrap.ar(a[0], a[1] * -0.3, a[2] * 0.3) }, [sig, unit, unit]],
	[\Fold, {|a| Fold.ar(a[0], a[1] * -0.3, a[2] * 0.3) }, [sig, unit, unit]],
	[\LinExp, {|a| LinExp.ar(a[0], -1 - a[1], 1 + a[2], a[3], 1 + a[4]) }, [sig, unit, unit, unit, unit]],
	[\InRange, {|a| InRange.ar(a[0], a[1] * -0.3, a[2] * 0.3) }, [sig, unit, unit]],
	[\MulAdd, {|a| MulAdd(a[0], a[1], a[2]) }, [sig, sig, sig]],
	[\Sum3, {|a| Sum3(a[0], a[1], a[2]) }, [sig, sig, sig]],
	[\Sum4, {|a| Sum4(a[0], a[1], a[2], a[3]) }, [sig, sig, sig, sig]],
	[\A2K, {|a| K2A.ar(A2K.kr(a[0])) }, [sig]],
	[\T2K, {|a| K2A.ar(T2K.kr(a[0])) }, [trig]],
	[\BufRd, {|a| BufRd.ar(1, LocalBuf.newFrom((0..63) / 64), a[0], 1, 2) }, [{|i| LFSaw.ar(7 + i).range(0, 63) }]],
	[\BufRd4, {|a| BufRd.ar(1, LocalBuf.newFrom((0..63) / 64), a[0], 1, 4) }, [{|i| LFSaw.ar(7 + i).range(0, 63) }]],
	[\BufRd1, {|a| BufRd.ar(1, LocalBuf.newFrom((0..63) / 64), a[0], 1, 1) }, [{|i| LFSaw.ar(7 + i).range(0, 63) }]],
	[\Hasher, {|a| Hasher.ar(a[0]) }, [sig]],
	[\HenonL, {|a| HenonL.ar(a[0], a[1], a[2]) }, [freq, {|i| SinOsc.ar(2 + i).range(1.2, 1.4) }, {|i| SinOsc.ar(2 + i).range(0.2, 0.3) }]],
	[\LorenzL, {|a| LorenzL.ar(a[0], a[1], a[2], a[3], a[4]) }, [freq, {|i| SinOsc.ar(2 + i).range(9, 11) }, {|i| SinOsc.ar(2 + i).range(27, 29) }, {|i| SinOsc.ar(2 + i).range(2.5, 2.8) }, {|i| SinOsc.ar(2 + i).range(0.04, 0.06) }]],
	[\QuadL, {|a| QuadL.ar(a[0], a[1], a[2], a[3]) }, [freq, {|i| SinOsc.ar(2 + i).range(0.9, 1.0) }, {|i| SinOsc.ar(2 + i).range(-1.0, -0.9) }, {|i| SinOsc.ar(2 + i).range(-0.75, -0.7) }]],
	[\StandardL, {|a| StandardL.ar(a[0], a[1]) }, [freq, {|i| SinOsc.ar(2 + i).range(0.9, 1.1) }]],
	[\EnvGenPositiveControl, {|a| EnvGen.ar(Env.perc(0.001, 0.02), a[0], a[1]) }, [trig, unit]]
];
[\add, \sub, \mul, \div, \mod, \min, \max, \lt, \gt, \le, \ge, \eq, \ne, \pow, \atan2, \hypot, \ring1, \ring2, \ring3, \ring4, \difsqr, \sumsqr, \sqrsum, \sqrdif, \absdif, \thresh, \amclip, \scaleneg, \clip2, \fold2, \wrap2, \excess, \round, \trunc, \roundUp, \bitAnd, \bitOr, \lcm, \gcd, \firstArg].do {|op, k|
	var sel = (add: '+', sub: '-', mul: '*', div: '/', mod: '%', lt: '<', gt: '>', le: '<=', ge: '>=', eq: '==', ne: '!=')[op] ? op;
	cases = cases.add([("Bin_" ++ op).asSymbol, {|a| BinaryOpUGen(sel, a[0], a[1] + 0.3) }, [sig, unit]]);
};
[\neg, \abs, \ceil, \floor, \frac, \sign, \squared, \cubed, \sqrt, \exp, \reciprocal, \midicps, \cpsmidi, \midiratio, \ratiomidi, \dbamp, \ampdb, \octcps, \cpsoct, \log, \log2, \log10, \sin, \cos, \tan, \asin, \acos, \atan, \sinh, \cosh, \tanh, \distort, \softclip, \bitNot].do {|op|
	cases = cases.add([("Un_" ++ op).asSymbol, {|a| UnaryOpUGen(op, a[0] + 0.6) }, [unit]]);
};
cases.do {|c|
	var name = c[0], make = c[1], kinds = c[2];
	(kinds.size + 1).do {|slot|
		// slot == kinds.size: no input dies at the UGen
		try { SynthDef(("AL_" ++ name ++ "_" ++ slot).asSymbol, {
			var ins = kinds.collect {|kind, i| kind.(i) };
			var x = make.(ins);
			var keep = Array.series(slot);   // slot == kinds.size: every input outlives the UGen
			// read after x: these inputs outlive it
			keep.do {|i| Out.ar(600 + i, ins[i] + x) };
			Out.ar(\out.kr(0), x);
		}).writeDefFile(dir) } { |e| ("AL_SKIP " ++ name ++ " " ++ slot ++ " " ++ e.errorString).postln };
	};
};
"AL_DONE".postln; 0.exit;
