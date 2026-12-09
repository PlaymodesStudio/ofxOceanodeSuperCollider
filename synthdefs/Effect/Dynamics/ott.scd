(
// OTT — 3-band upward + downward compressor, after the "OTT" multiband preset.
// Each band is squeezed from both sides into a few dB around -40 dBFS and then made up:
// loud parts are pushed down (almost a limiter), quiet parts are pulled up, so every detail of
// the sound ends at the same level. Per band (low / mid / high):
//     downward above  -33.8 / -30.2 / -35.5 dB   ratio 66:1 / 66:1 / inf:1
//     upward below    -40.8 / -41.8 / -40.8 dB   ratio 4.2:1
//     attack           48 / 22 / 13.5 ms          release 282 / 282 / 132 ms
//     make-up         \lowgain \midgain \highgain (10.3 / 5.7 / 10.3 dB)
//  * \depth       how much of the computed gain change is applied (0 = only the band gains).
//  * \time        scales every attack and release.
//  * \upward \downward  how much of each direction.
//  * \threshold   moves all thresholds together (dB): lower it for quiet material.
//  * \ingain      level into the detector and the bands; \outgain after everything. Hot material
//                 comes out near -24 dBFS RMS whatever went in: the default +9 dB brings a full
//                 mix or a bass back to about where it was.
//  * \upmax       ceiling of the upward boost. The boost also fades out below -80..-68 dB, so
//                 silence and the noise floor are not pulled up.
//  * \link        On: all channels share the loudest channel's gain (keeps a stereo image).
//  * \clip        Soft: a soft clip at 0 dBFS after \outgain (linear below -6 dBFS).
//  * \mix         against the dry signal, phase-matched to the band split.
// Split: Linkwitz-Riley 4 with allpass compensation; the bands sum flat.
// 2026-12-09: rebuilt. The old controls (outputvol preclip targetamp upratio downratio upthresh
// downthresh attack release) are gone: at their defaults the output was 27 dB under the input
// and the thresholds (linear, -40..-6 dB / -10..-1 dB) could not reach these settings.
~synthCreator.value("OTT", {|n|
	var input, dry, low, mid, high, rest, bands, wet, linked;
	var depth, time, upward, downward, threshold, inGain, outGain, upMax, link, clip, mix;
	var lowFreq, highFreq, bandGain;
	var spec = [   // down thresh, down slope, up thresh, up slope, attack, release
		[-33.8, 0.985, -40.8, 0.76, 0.0478, 0.282],
		[-30.2, 0.985, -41.8, 0.76, 0.0224, 0.282],
		[-35.5, 1.0,   -40.8, 0.76, 0.0135, 0.132]
	];

	depth     = OceanodeParameterLag.kr(\depth, 1, n, 0, 1, "vf", 1/30, true).asArray;
	time      = OceanodeParameter.kr(\time, 1, n, 0.1, 10, "vf").asArray;
	upward    = OceanodeParameterLag.kr(\upward, 1, n, 0, 1, "vf", 1/30, true).asArray;
	downward  = OceanodeParameterLag.kr(\downward, 1, n, 0, 1, "vf", 1/30, true).asArray;
	threshold = OceanodeParameterLag.kr(\threshold, 0, n, -24, 24, "vf", 1/30, true).asArray;
	inGain    = OceanodeParameterLag.ar(\ingain, 0, n, -24, 24, "vf", 1/30, true).dbamp;
	outGain   = OceanodeParameterLag.ar(\outgain, 9, n, -24, 24, "vf", 1/30, true).dbamp;
	lowFreq   = OceanodeParameter.kr(\lowfreq, 88, n, 40, 500, "vf");
	highFreq  = OceanodeParameter.kr(\highfreq, 2500, n, 1000, 8000, "vf").max(lowFreq * 1.5);
	bandGain  = [
		OceanodeParameterLag.kr(\lowgain, 10.3, n, -24, 24, "vf", 1/30, true).asArray,
		OceanodeParameterLag.kr(\midgain, 5.7, n, -24, 24, "vf", 1/30, true).asArray,
		OceanodeParameterLag.kr(\highgain, 10.3, n, -24, 24, "vf", 1/30, true).asArray
	];
	upMax     = OceanodeParameter.kr(\upmax, 36, n, 0, 48, "vf").asArray;
	link      = OceanodeParameterDropdown.kr(\link, 0, n, "Off:On").asArray;
	clip      = OceanodeParameterDropdown.kr(\clip, 1, n, "Off:Soft");
	mix       = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);

	input = In.ar(OceanodeInput.kr(\in), n) * inGain;

	low  = BAllPass.ar(LPF.ar(LPF.ar(input, lowFreq), lowFreq), highFreq, 2.sqrt);
	rest = HPF.ar(HPF.ar(input, lowFreq), lowFreq);
	mid  = LPF.ar(LPF.ar(rest, highFreq), highFreq);
	high = HPF.ar(HPF.ar(rest, highFreq), highFreq);
	dry  = low + mid + high;

	bands = [low, mid, high].collect { |band, b|
		var dt, ds, ut, us, att, rel;
		var env, lvl;
		#dt, ds, ut, us, att, rel = spec[b];
		band = band.asArray;
		// a fast peak follower; the attack and release are on the gain
		env = n.collect { |c| Amplitude.ar(band[c], 0.0005, 0.02) };
		linked = env.reduce(\max);
		n.collect { |c|
			var e = (env[c] * (1 - link[c])) + (linked * link[c]);
			var up, down, fade, gain;
			lvl  = e.max(-120.dbamp).ampdb - threshold[c];
			fade = ((lvl + threshold[c] + 80) / 12).clip(0, 1);
			up   = ((ut - lvl).max(0) * us * upward[c]).min(upMax[c]) * fade;
			down = (lvl - dt).max(0) * ds * downward[c];
			// the gain falls with the attack and recovers with the release
			gain = LagUD.ar((up - down) * depth[c], rel * time[c], att * time[c]);
			band[c] * (gain + bandGain[b][c]).dbamp
		}
	};

	wet = bands.sum * outGain;
	wet = Select.ar(clip, [wet, wet.softclip]);

	Out.ar(OceanodeOutput.kr(\out), LinXFade2.ar(dry / inGain.max(0.001), wet, mix.linlin(0, 1, -1, 1)));
}, description: "OTT style three band upward and downward compressor with depth time band gains and link", category: "Effect/Dynamics");
)
