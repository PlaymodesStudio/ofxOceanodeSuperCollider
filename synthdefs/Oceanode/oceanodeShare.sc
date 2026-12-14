// Smaller SynthDefs with the same output, sample for sample.
//
// sclang builds one UGen for every expression it meets: the same product
// written inside a loop over channels becomes one multiplier per channel, all
// fed the same inputs and all putting out the same signal. A SynthDef whose
// source has the line
//
//     OceanodeShare.mark;
//
// is cleaned once it is built (by ~synthCreator; a Defaults script calls
// .oceanodeShare(true) on its SynthDef before writing it):
//
//   - UGens of the same kind, rate and inputs become one, read by everything
//     that read the copies;
//   - UGens that nothing reads are dropped.
//
// Only UGens whose output depends on nothing but their inputs take part (the
// list below): never a random one, never one that reads or writes a bus or a
// buffer, never a demand-rate one. What is left runs in the same order and
// does the same arithmetic. The pass runs on the finished graph, after
// sclang's own rewrites (MulAdd, Sum3, Sum4).
//
// One more thing decides whether the output is the same. scsynth gives a
// UGen's output the buffer of an input that this UGen is the last to read. A
// UGen that reads an input again after it began writing its output then hears
// its own output there: EnvGen.ar with audio-rate inputs does, and so do
// BLowPass, BHiPass, BBandPass, BAllPass, BPeakEQ, BLowShelf and BHiShelf
// with audio-rate frequency, rq or db. Merging the copies of a signal changes
// who reads it last, so it can change what such a UGen does (WoodBlock's
// EnvGen). Hence:
//
//   - every class in the list gave the same samples whichever input its
//     output shared a buffer with (tools/synthdef_share/alias_test.py, whose
//     notes list the few input slots it could not set up); the B* filters
//     failed and are not in it. Run that test before adding a class.
//   - the pass checks every build: for each audio UGen outside the list it
//     works out which inputs die at it, before and after. If any differs the
//     graph is left exactly as sclang built it, and a line says so. UGens
//     scsynth never lets share a buffer (cantAlias) and those the test found
//     indifferent (indifferent) are not looked at.
//   - tools/synthdef_share/equivalence.py builds a source from git HEAD and
//     from the working tree and proves the two graphs equal from outside.
OceanodeShare {
	classvar marked, <names, <cantAlias, <indifferent;

	*initClass {
		marked = IdentitySet.new;
		names = Set.newFrom(#[
			// arithmetic
			"BinaryOpUGen", "UnaryOpUGen", "MulAdd", "Sum3", "Sum4",
			"Clip", "Wrap", "Fold", "LinExp", "Select", "InRange",
			// rate changes and constants
			"K2A", "A2K", "T2A", "T2K", "DC",
			"SampleRate", "SampleDur", "ControlRate", "ControlDur", "RadiansPerSample", "BlockSize",
			// smoothing and filters
			"Lag", "Lag2", "Lag3", "LagUD", "Lag2UD", "Lag3UD", "Ramp", "Slew",
			"OnePole", "OneZero", "TwoPole", "TwoZero", "FOS", "SOS", "Integrator", "LeakDC",
			"LPF", "HPF", "BPF", "BRF", "RLPF", "RHPF", "Resonz", "Ringz", "Formlet",
			"MidEQ",
			"Decay", "Decay2", "Slope", "HPZ1", "HPZ2", "LPZ1", "LPZ2",
			// oscillators without a table or a random start
			"SinOsc", "FSinOsc", "LFSaw", "LFPulse", "LFTri", "LFPar", "LFCub", "VarSaw", "SyncSaw",
			"Saw", "Pulse", "Blip", "Formant", "Impulse", "Phasor", "Sweep",
			// delays (each has its own line)
			"DelayN", "DelayL", "DelayC", "CombN", "CombL", "CombC", "AllpassN", "AllpassL", "AllpassC",
			// triggers and holds
			"Latch", "Gate", "Trig", "Trig1", "TDelay", "ToggleFF", "SetResetFF", "PulseCount",
			"PulseDivider", "Stepper", "Changed", "Schmidt", "Peak", "RunningMax", "RunningMin",
			// mixing
			"XFade2", "LinXFade2"
		]);
		this.initLists;
	}

	*initLists {
		// DefineSimpleCantAliasUnit / DefineDtorCantAliasUnit in the server's plugins
		cantAlias = Set.newFrom(#["Balance2", "BeatTrack", "BeatTrack2", "DecodeB2", "Demand", "DemandEnvGen", "Duty",
			"GrainBuf", "GrainFM", "GrainIn", "GrainSin", "PanAz", "PanB2", "PartConv", "PlayBuf", "TDuty", "TGrains", "Warp1"]);
		// Same samples with and without a shared buffer (tools/synthdef_share/alias_test.py)
		indifferent = Set.newFrom(#["BufRd", "Hasher", "HenonL", "LorenzL", "QuadL", "StandardL"]);
	}

	// Which inputs of each audio UGen outside the list are read for the last
	// time by that UGen, in scsynth's order (SC_GraphDef.cpp, DoBufferColoring):
	// its outputs take those buffers.
	*dying { |ugens, inputsOf|
		var refs = Dictionary.new, result = IdentityDictionary.new;
		var keyOf = { |input|
			case
			{ input.isKindOf(OutputProxy) } { (input.source.synthIndex * 4096) + input.outputIndex }
			{ input.isKindOf(UGen) } { input.synthIndex * 4096 }
			{ nil }
		};
		ugens.do { |ugen|
			inputsOf.(ugen).do { |input|
				var key = keyOf.(input);
				if(key.notNil) { refs[key] = (refs[key] ? 0) + 1 };
			};
		};
		ugens.do { |ugen|
			var inputs = inputsOf.(ugen), last = Array.new;
			if(ugen.rate != \demand) {
				inputs.size.reverseDo { |i|
					var input = inputs[i], key = keyOf.(input);
					if(key.notNil and: { input.rate == \audio }) {
						refs[key] = refs[key] - 1;
						if(refs[key] == 0) { last = last.add(i) };
					};
				};
				if(ugen.rate == \audio and: { this.shares(ugen).not } and: {
					cantAlias.includes(ugen.name.asString).not } and: { indifferent.includes(ugen.name.asString).not }) {
					result[ugen] = last.sort.keep(ugen.numOutputs);
				};
			};
		};
		^result
	}

	*mark {
		if(UGen.buildSynthDef.notNil) { marked.add(UGen.buildSynthDef) };
	}

	*isMarked { |def| ^marked.includes(def) }
	*forget { |def| marked.remove(def) }

	// One output, and its class is in the list
	*shares { |ugen|
		^ugen.isKindOf(MultiOutUGen).not and: { names.includes(ugen.name.asString) }
	}
}

+ SynthDef {
	oceanodeShare { |force = false|
		var seen, replaced, kept, users, alive, newInputs, result, before, after, changed;
		if(force.not and: { OceanodeShare.isMarked(this).not }) { ^this };
		OceanodeShare.forget(this);

		// 1. One UGen for every set of identical ones (nothing is changed yet)
		seen = Dictionary.new;
		replaced = IdentityDictionary.new;
		newInputs = IdentityDictionary.new;
		kept = Array.new(children.size);
		children.do { |ugen|
			var key, inputs = (ugen.inputs ? #[]).collect { |input| replaced[input] ? input };
			newInputs[ugen] = inputs;
			if(OceanodeShare.shares(ugen)) {
				key = String.new;
				key = key ++ ugen.name ++ "|" ++ ugen.rate ++ "|" ++ ugen.specialIndex;
				inputs.do { |input|
					key = key ++ case
					{ input.isKindOf(OutputProxy) } { "|p" ++ input.source.synthIndex ++ "." ++ input.outputIndex }
					{ input.isKindOf(UGen) } { "|u" ++ input.synthIndex }
					{ "|c" ++ input.asFloat.as32Bits };
				};
				if(seen[key].notNil) {
					replaced[ugen] = seen[key];
				} {
					seen[key] = ugen;
					kept.add(ugen);
				};
			} {
				kept.add(ugen);
			};
		};

		// 2. Drop what nothing reads
		users = IdentityDictionary.new;
		kept.do { |ugen|
			newInputs[ugen].do { |input|
				var source = if(input.isKindOf(OutputProxy)) { input.source } { input };
				if(source.isKindOf(UGen)) { users[source] = (users[source] ? 0) + 1 };
			};
		};
		alive = IdentitySet.new;
		kept.reverseDo { |ugen|
			if((users[ugen] ? 0) > 0 or: { OceanodeShare.shares(ugen).not }) {
				alive.add(ugen);
			} {
				newInputs[ugen].do { |input|
					var source = if(input.isKindOf(OutputProxy)) { input.source } { input };
					if(source.isKindOf(UGen)) { users[source] = users[source] - 1 };
				};
			};
		};
		result = kept.select { |ugen| alive.includes(ugen) };

		// 3. The UGens outside the list must keep the buffers they had
		before = OceanodeShare.dying(children, { |ugen| ugen.inputs ? #[] });
		after = OceanodeShare.dying(result, { |ugen| newInputs[ugen] });
		changed = before.keys.detect { |ugen| before[ugen] != after[ugen] };
		if(changed.notNil) {
			("OceanodeShare: " ++ name ++ " left as built (" ++ changed.name
				++ " would share its buffers differently)").postln;
			^this
		};

		result.do { |ugen| if(ugen.inputs.notNil) { ugen.inputs = newInputs[ugen] } };
		children = result;
		children.do { |ugen, index| ugen.synthIndex = index };
	}
}
