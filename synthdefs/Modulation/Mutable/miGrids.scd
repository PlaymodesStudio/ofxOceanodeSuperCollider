(
~synthCreator.value("MiGrids", {|n|
	var run, bpm, mapX, mapY, chaos, bdDens, sdDens, hhDens, mode, swing, config, reset, gateMs, outs, sig;

	// One Grids: its outputs go round the channels. Channels 1-3: Kick, Snare and
	// Hi-hat gates. 4-6: their accents (or, with Config Clock Info: accent, clock, reset).
	// Channel 7 is output 1 again. N Chan 3 = the three drums, 6 = with accents.
	run = OceanodeParameter.ar(\run, 1, 1, 0, 1, "i")[0];
	bpm = OceanodeParameterLag.ar(\bpm, 120, 1, 20, 511, "f", 1/30, true)[0];
	// Drums mode: position on the drum map. Euclidean mode: Map X, Map Y and Chaos are
	// the lengths of the three sequences, the densities their fill.
	mapX = OceanodeParameterLag.ar(\mapx, 0.5, 1, 0, 1, "f", 1/30, true)[0];
	mapY = OceanodeParameterLag.ar(\mapy, 0.5, 1, 0, 1, "f", 1/30, true)[0];
	chaos = OceanodeParameterLag.ar(\chaos, 0, 1, 0, 1, "f", 1/30, true)[0];
	bdDens = OceanodeParameterLag.ar(\bddens, 0.25, 1, 0, 1, "f", 1/30, true)[0];
	sdDens = OceanodeParameterLag.ar(\sddens, 0.25, 1, 0, 1, "f", 1/30, true)[0];
	hhDens = OceanodeParameterLag.ar(\hhdens, 0.25, 1, 0, 1, "f", 1/30, true)[0];
	mode = OceanodeParameterDropdown.ar(\mode, 0, 1, "Drums:Euclidean")[0];
	// Swing on: Chaos sets the swing amount instead (Drums mode only)
	swing = OceanodeParameter.ar(\swing, 0, 1, 0, 1, "i")[0];
	config = OceanodeParameterDropdown.ar(\config, 0, 1, "Accents:ClockInfo")[0];
	reset = OceanodeParameterVoid.ar(\reset);
	// Grids' triggers are 12 samples long: each becomes a gate this long
	gateMs = OceanodeParameter.kr(\gatems, 20, 1, 1, 1000, "f")[0];

	outs = MiGrids.ar(run, bpm, mapX, mapY, chaos, bdDens, sdDens, hhDens,
		0, reset, 0, mode, swing, config, 2);
	sig = n.collect { |c| Trig1.ar(outs[c % 6], gateMs * 0.001) };

	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Grids: topographic drum sequencer, kick / snare / hi-hat gates and accents", category: "Modulation/Mutable");
)
