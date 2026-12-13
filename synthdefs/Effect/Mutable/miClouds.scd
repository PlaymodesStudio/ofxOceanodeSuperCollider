(
~synthCreator.value("MiClouds", {|n|
	var input, transpose, pos, size, dens, tex, mix, inGain, spread, rvb, fb;
	var freeze, mode, lofi, trig, amp, sig;

	input = In.ar(OceanodeInput.kr(\in), n);
	mode = OceanodeParameterDropdown.ar(\mode, 0, n, "Granular:Stretch:LoopingDelay:Spectral");
	// Playback transposition in semitones (not a note: Global Pitch leaves it alone)
	transpose = OceanodeParameterLag.ar(\transpose, 0, n, -48, 48, "vf", 1/30, true);
	pos = OceanodeParameterLag.ar(\pos, 0.5, n, 0, 1, "vf", 1/30, true);
	size = OceanodeParameterLag.ar(\size, 0.25, n, 0, 1, "vf", 1/30, true);
	// Density: 0.5 = no grains, below: periodic grains, above: random grains
	dens = OceanodeParameterLag.ar(\dens, 0.4, n, 0, 1, "vf", 1/30, true);
	tex = OceanodeParameterLag.ar(\tex, 0.5, n, 0, 1, "vf", 1/30, true);
	mix = OceanodeParameterLag.ar(\mix, 0.5, n, 0, 1, "vf", 1/30, true);
	inGain = OceanodeParameterLag.ar(\ingain, 1, n, 0.125, 8, "vf", 1/30, true);
	spread = OceanodeParameterLag.ar(\spread, 0.5, n, 0, 1, "vf", 1/30, true);
	rvb = OceanodeParameterLag.ar(\rvb, 0, n, 0, 1, "vf", 1/30, true);
	fb = OceanodeParameterLag.ar(\fb, 0, n, 0, 1, "vf", 1/30, true);
	freeze = OceanodeParameter.ar(\freeze, 0, n, 0, 1, "vi");
	// Lo-fi: a 4 s buffer instead of 1 s (switching it clears the buffer)
	lofi = OceanodeParameter.ar(\lofi, 0, n, 0, 1, "vi");
	// A rise fires a single grain
	trig = OceanodeParameter.ar(\trig, 0, n, 0, 1, "vf");
	amp = OceanodeParameterLag.ar(\amp, 1, n, 0, 1, "vf", 1/30, true);

	sig = n.collect { |c|
		var o = MiClouds.ar(input[c], transpose[c], pos[c], size[c], dens[c], tex[c], mix[c],
			inGain[c], spread[c], rvb[c], fb[c], freeze[c], mode[c], lofi[c], trig[c]);
		// stereo out: odd channels take the left side, even ones the right
		o[c % 2]
	};
	sig = sig * amp;

	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Clouds granular texture processor: granular, stretch, looping delay and spectral modes", category: "Effect/Mutable");
)
