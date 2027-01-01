(
~synthCreator.value("TB303", {|n|
	var freq, wave, ctf, res, sus, dec, env, gate, vol;
	var filEnv, volEnv, waves, sig, velocity;

	// Parameters
	freq = OceanodeParameter.ar(\pitch, 36, n, 24, 96, "vf").midicps;
	wave = OceanodeParameterDropdown.kr(\wavetype, 0, n, "Saw:Pulse");
	ctf = OceanodeParameter.ar(\cutoff, 48, n, 1, 135, "vf").midicps;
	res = 1-(OceanodeParameter.ar(\resonance, 0.2, n, 0, 0.99, "vf"));
	// Envelope times at control rate: EnvGen can write over audio-rate ones
	// before it reads them
	sus = A2K.kr(OceanodeParameter.ar(\sustain, 0, n, 0, 4, "vf"));
	dec = A2K.kr(OceanodeParameter.ar(\decay, 1, n, 0.01, 4, "vf"));
	env = OceanodeParameter.ar(\envelope, 1000, n, 0, 5000, "vf");
	// The trigger is a level: how loud the note is. A trigger of 1 plays as it always did.
	gate = OceanodeParameter.ar(\trigger, 0, n, 0, 1, "vf").asArray.collect { |g| OceanodeLevelGate.ar(g) }.flop;
	velocity = gate[1];
	gate = gate[0];
	vol = OceanodeParameter.ar(\level, 0, n, 0, 1, "vf");

	// VCA: gated envelope — holds at peak while gate is high, decays on gate release
	// One shot: it does not wait for the release, as the TB303 of 2022-24
	volEnv = Select.ar(OceanodeParameterDropdown.kr(\envmode, 0, n, "Gate:One shot"), [
		EnvGen.ar(Env.new([10e-10, 1, 1, 10e-10], [0.01, sus, dec], 'exp', releaseNode: 2), gate: gate),
		EnvGen.ar(Env.new([10e-10, 1, 1, 10e-10], [0.01, sus, dec], 'exp'), gate: gate)
	]);
	// VCF: one-shot per trigger — filter always sweeps down regardless of gate duration
	filEnv = EnvGen.ar(Env.new([10e-10, 1, 10e-10], [0.01, dec], 'exp'), gate: Trig.ar(gate, 0.01));

	// Oscillators
	waves = [
		Saw.ar(freq),
		Pulse.ar(freq, 0.5)
	];

	// Filter and output - apply envelopes separately
	sig = Select.ar(wave, waves) * volEnv;
	sig = RLPF.ar(sig, ctf + (filEnv * env), res) * vol * velocity;

	// Output
	OceanodeVoice.mark(velocity: false);   // it takes the trigger's level itself
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "TB-303 bass synthesizer emulation with acid filter envelope", category: "Source/Special");
)
