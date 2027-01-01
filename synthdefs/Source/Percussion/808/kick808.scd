(
~synthCreator.value("Kick808", {|n|
	var gate, midinote, decay, amp, att, tri;
	var freq, fenv, env, trienv, sig, sub, punch, pfenv, rel, oneshot, pick, phase;
	
	// Control parameters with appropriate ranges
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf");  // Changed from trigger to gate
	midinote = OceanodeParameterLag.ar(\pitch, 36, n, 0, 127, "vf", 1/30, true);
	decay = OceanodeParameterLag.kr(\decay, 1.5, n, 0.0001, 10, "vf", 1/30, true);
	att = OceanodeParameterLag.kr(\attack, 0.1, n, 0.0001, 1, "vf", 1/30, true);
	rel = OceanodeParameterLag.kr(\release, 0.1, n, 0.001, 1, "vf", 1/30, true);  // Added release parameter
	tri = OceanodeParameterLag.kr(\tri, 0.6, n, 0, 100, "vf", 1/30, true);
	
	// One shot: the kick of 2022-24. It falls by itself in Decay seconds however
	// long the gate lasts (Release does nothing).
	oneshot = OceanodeParameterDropdown.kr(\envmode, 0, n, "Gate:One shot").asArray;
	pick = { |a, b| Select.ar(oneshot, [a, b]) };
	phase = A2K.kr(gate) * oneshot * 0.5pi;

	// Calculate frequency from MIDI note
	freq = midinote.midicps;
	
	// Create envelopes with proper release stage
	// Using Env.asr instead of Env.perc to have a proper release stage
	env = pick.(
		EnvGen.ar(Env.asr(att, 1, rel, -4), gate),
		EnvGen.ar(Env.perc(att, decay, 1, -4), gate)
	);
	
	trienv = pick.(
		EnvGen.ar(Env.asr(att, tri, rel, -4), gate),
		EnvGen.ar(Env.perc(att, decay * 0.8, tri, -4), gate)
	);
	
	// Frequency envelopes with proper release
	// Using gate instead of trigger and adding a release stage
	fenv = Select.ar(
		gate,
		[
			// When gate is 0, use the current frequency
			DC.ar(freq),
			// When gate is 1, use the frequency envelope
			EnvGen.ar(
				Env([freq * 7, freq * 1.35, freq], [0.05, decay * 0.4], -14), // decay sets the pitch drop (default 1.5 -> 0.6 s, as before)
				Trig.ar(gate, 0.001),
				doneAction: 0
			)
		]
	);
	
	pfenv = Select.ar(
		gate,
		[
			// When gate is 0, use the current frequency
			DC.ar(freq),
			// When gate is 1, use the frequency envelope
			EnvGen.ar(
				Env([freq * 7, freq * 1.35, freq], [0.03, decay * 0.4], -10),
				Trig.ar(gate, 0.001),
				doneAction: 0
			)
		]
	);
	
	fenv = pick.(fenv, EnvGen.ar(Env(A2K.kr([freq * 7, freq * 1.35, freq]), [0.05, 0.6], -14), gate));
	pfenv = pick.(pfenv, EnvGen.ar(Env(A2K.kr([freq * 7, freq * 1.35, freq]), [0.03, 0.6], -10), gate));

	// Create the kick components
	sig = SinOsc.ar(fenv, phase) * env;
	sub = LFTri.ar(fenv) * trienv * 0.05;
	punch = SinOsc.ar(pfenv, phase) * env * 2;
	punch = HPF.ar(punch, 350);
	
	// Mix components and process
	sig = sig + sub + punch;
	sig = LeakDC.ar(sig);
	sig = Limiter.ar(sig, 0.5) * 2;
	
	// Apply level control with proper dB scaling
	sig = sig * OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true);
	
	// Output directly - no need for wrapExtend as multichannel expansion handles this
	OceanodeVoice.mark;
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "808 style kick drum with tone control", category: "Source/Percussion/808");
)