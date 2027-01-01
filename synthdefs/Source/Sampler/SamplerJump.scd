(
~synthCreator.value("SamplerJump", {|n|
	var trig, gain, buf, spd, loop, start, offset, fadetime, frames;
	var moving, settled, newOffset, oldOffset, fade, phase, read;

	trig = OceanodeParameter.ar(\trigger, 0, n, 0, 1, "vi").asArray;
	gain = OceanodeParameterLag.ar(\levels, 0, n, 0, 1, "vf", 1/30, true).asArray;
	buf = OceanodeParameter.kr(\bufnum, 0, n, 0, 1000, "vi").asArray;
	spd = OceanodeParameter.ar(\speed, 1, n, 0.25, 4, "vf").asArray;
	loop = OceanodeParameter.kr(\loop, 0, n, 0, 1, "vi").asArray;
	frames = BufFrames.kr(buf);
	start = OceanodeParameter.ar(\startpos, 0, n, 0, 1, "vf").asArray * frames;
	offset = OceanodeParameter.ar(\offset, 0, n, -1, 1, "vf").asArray;
	fadetime = OceanodeParameter.ar(\fadetime, 0.005, n, 0.001, 0.05, "vf").asArray;

	// A value from the node reaches audio rate as a ramp of one block: the jump
	// is taken when the offset has stopped moving, at the value it ended on (it
	// was latched on the ramp's first sample, 1/64 of the way).
	moving = (offset - Delay1.ar(offset)).abs > 1e-6;
	settled = Trig1.ar(1 - moving, SampleDur.ir);
	newOffset = Latch.ar(offset, settled);
	oldOffset = Latch.ar(Delay1.ar(newOffset), settled);

	// The old place fades out while the new one fades in. A Sweep: EnvGen
	// misreads envelope times at audio rate.
	// With a trigger there is nothing to fade from: the sample starts over anyway.
	fade = Sweep.ar(settled, 1 / fadetime).clip(0, 1).max(Latch.ar(Trig1.ar(trig, 0.004), settled));

	phase = Phasor.ar(trig, BufRateScale.kr(buf) * spd, start, frames);
	read = {|place| BufRd.ar(1, buf, Wrap.ar(phase + (place * frames), 0, frames), loop, 0) };

	Out.ar(OceanodeOutput.kr(\out), ((1 - fade) * read.(oldOffset) + (fade * read.(newOffset))) * gain);
},
description: "Click-free sampler: audio-rate cross-fade on offset jumps",
category: "Source/Sampler");
)
