(
// PolycombBetaBox — the signal path of the Reaktor ensemble PolyComb 10 ("espills quad cristalls"), voice for voice,
// decoded from the ensemble's structure and checked against renders of the ensemble (tools/sandglassdust). It is its own
// synth and leaves PolyCombBox alone. 24 voices, one played note; per voice:
//
//   source (8 of them) -> shaper -> x LFO1 share x key scaling -> PRE-CUT (Reaktor's Multi/LP 4-Pole, any of its six outputs)
//   -> pre tremolo -> resonator (dry / wet) x Damp2 -> POST-CUT (same filter; cutoff envelope) -> saturator
//   -> post tremolo x LFO1 share -> / voices -> random place on the outputs (linear panning)
//   then all voices: amp envelope (velocity) x level -> 8 Hz high-pass.
// Levels are the ensemble's own: a source of amplitude 1, velocity / 127 on the two envelopes, nothing fitted.
// Sources (PolyCombOsc): Saw, SawFM, Pulse, Triangle, Sine, Noise (one sequence for every voice), Geiger clicks, Impulse;
//   the shaper is sign(x) |x|^y; FM is a sine at the voice's pitch + ratio, depth in Hz. Every voice starts at phase 0.
//
// Resonator, two circuits of the ensemble:
//   Comb2  y = x1 + gain * shelf(LP2(delay(y))): no saturator, loop gain just under 1 (the comb rings for many seconds), loop low-pass at 0.8 * pitch + 36 + 60 * (127 - color) / 127 semitones,
//          input through Reaktor's 1-pole low-pass set to 3464 Hz, wet = the loop sum (input included).
//   Color  y = x + fb * sat(d), the line fed through a 2-pole low-pass at 127 - color semitones, wet = the delayed signal d;
//          sat = the loop's parabolic saturator at combsat dB (48: out of the way unless the feedback reaches 1).
//   Both loop low-passes are Reaktor's own Multi 2-Pole (its coefficient tables), and the Comb2 delay has the ensemble's
//   corrections and its approximate pitch-to-frequency conversion: pitch and ring of both loops are the ensemble's
//   (checked: within a cent and a fraction of a dB). With a feedback of 1 or more the Color loop is held only by its
//   saturator: it either howls at its own pitch or sticks at a constant level that silences the voice, as in Reaktor.
// Pitches: the ensemble's two Pitch Sets (oscillator, resonator), its two sequencers and its Global Pitch: see the
//   PITCH block below. In short: a Mapping gives every voice an index (a wave over the voices x Step + a random
//   0 .. Rndm, drawn again on every note); Tonal Mode turns it into a pitch, "Sequence" through a scale table (index =
//   scale degree, octave by octave) or "Harmonic" as a harmonic number over a base pitch; then the played note counted
//   from 60, the pitch knobs, a detune draw per voice (the same draw for a voice's oscillator and its resonator),
//   LFO2 and a slow sine per voice.
//   The older ensemble PolyComb 1.7 has another law (no Mapping, no sequencer: the voice's number x Step, bent, into a
//   12-note table by pitch class or a harmonic series; its own detune draws): Tonal Mode "Manual 1.7" / "Scales 1.7" /
//   "Harmonic 1.7" of either set plays it, see the PITCH block.
// Modulators: the ensemble's POLY LFO 1 / 2 (one value per voice, 0..1) and MONO LFO 1 / 2 (one value for all voices,
//   each sent to one destination): see the MODULATORS block below.
// Vib A / Vib F / Fine / Bend / Detune are the ensemble's Global Pitch knobs in their own 0..1 ranges.
// Defaults: the ensemble's state "A" of the sandglassdust project.
~synthCreator.value("PolycombBetaBox", {|n|
	var nv = 24;
	var f = { |name, def, lo, hi| OceanodeParameter.kr(name, def, 1, lo, hi, "f").asArray[0] };
	var vnum = (1 .. nv);
	var pitch, gate, transpose, cut, viba, vibf, fine, bend, detune, level, attack, release, bps;
	var combtype, combgain, combfb, combshelf, color, combmix, combmixmod, combkey, mixlaw;
	var osckey, osclevel, pitchPart, first;
	var precut, premod1, premod2, postres, postmod2;
	var pretrem, pretremrate, posttrem, posttremrate;
	var lfo1, lfo2, mono1, mono2, lfo1gated, lfo1gthresh, lfo1gdec, lfo1grel, mono1dest, mono2dest;
	var lfoWaves, rndLevels, brownSeq, rndSeq1, rndSeq2, lfoFlip, polyLfo, monoLfo, monoTo, um1, um2;
	var monoCut, monoPitchSt, monoTransDeg, monoIntervalSt;
	var gateK, redraw, onepole;
	var oscPitch, combPitch, oscFreq, combFreq;
	var u1, u2, sig, x1, wetA, wetB, wet, mix, pre, post, pos, outs, env;
	var oscwave, oscshape, oscpw, fmratio, fmamp, fmlfo2, osclfo1, velocity, voices, stereo, decay, sustain, ampcurve;
	var pretype, preres, posttype, postmod1, postenv, postenva, postenvd, postenvs, postenvr, postrnd;
	var pretremlfo1, posttremlfo1, combmixlfo1, combsat;
	var monoFm, monoPw, monoMix, monoPre, monoAmp, combPt;
	var vel, nvoices, adsr, penv, pw, shapeExp, fmFreqRatio, satL, p2fErr, oscErrOn;
	var modon, mIn, mPitch, mCut, mPre, mRes, mMix, mComb, mDet, mVib, mLevel, mAmp;
	var modOn, modCh, mOne, cutV, detV, vibaV, resV, mixV, modGain, modLvl;
	var combpostsat, combextra, combdc, combOutL, presatlfo1, ringamt, ringratio, ringshape, ringdet, ringExp;
	var oscsinevib, oscsinevibrate, sublevel, suboct, subsemi, panlaw, panTrig, lfo1index, lfo1rndlp, lfo2rndlp;
	var lfo1am, lfo2am, deltalfo1, deltalfo2, deltatime, deltagain, postdelta, oscdelta, combdelta, delta;
	var monoRing, monoAm1, monoAm2, legacyComb, gpAll, subSine, oscDetDraw;
	var started, gateRise, redrawL, gatetrns, oscLaw17, combLaw17;
	var deltapow, deltalp, comblfo1to, subrelease, outgain, monoSub, lfo1Mix, lfo1Wet, lfo1Col;

	pitch = OceanodeParameter.kr(\pitch, 57, 1, 0, 127, "vf").asArray[0];
	gate = OceanodeParameter.kr(\gate, 1, 1, 0, 1, "vf").asArray[0];
	transpose = f.(\transpose, 0, -48, 48);
	cut = f.(\cut, 0.17, 0, 1);                 // POST-CUT "Cut": 20 + 100 * cut semitones
	viba = f.(\viba, 0, 0, 1);                  // Global Pitch: vibrato +- viba semitones, one LFO for everything
	vibf = f.(\vibf, 0, 0, 1);                  //   its rate 0.0625 .. 16 Hz
	fine = f.(\fine, 0.5, 0, 1);                //   +- 1 semitone
	bend = f.(\bend, 0.5, 0, 1);                //   +- 12 semitones
	detune = f.(\detune, 0, 0, 1);              //   added to both detune amounts
	level = f.(\level, 0.99, 0, 4);                // Amp: the envelope times this, to the power of Amp Curve
	velocity = f.(\velocity, 96, 0, 127);          // the note's velocity: both envelopes peak at velocity / 127
	attack = f.(\attack, 0.001, 0.001, 10);        // seconds, a straight line (the ensemble's 0..80 knob: 0.001 * 10^(x / 20))
	decay = f.(\decay, 0.001, 0.001, 10);          // time constant of the fall to Sustain
	sustain = f.(\sustain, 1, 0, 1);
	release = f.(\release, 0.355, 0.001, 20);      // time constant of the fall to silence
	ampcurve = f.(\ampcurve, 1, 0.1, 10);
	voices = f.(\voices, 24, 1, 24);               // how many of the 24 voices sound (each at 1 / voices)
	stereo = f.(\stereo, 1, 0, 1);                 // how far along the outputs the voices spread (0: all on the first)
	bps = f.(\bpm, 80, 20, 300) / 60;

	combtype = OceanodeParameterDropdown.kr(\combtype, 0, 1, "Comb2:Color:Loop 1.7").asArray[0];
	combgain = f.(\combgain, 0.994, 0, 0.9999);      // Comb2: loop gain = the ensemble's Feed through its table, times 0.9995 (measured: the loop loses that much more per turn); Feed 0.8 -> 0.994, Feed 0.875 and above -> 0.99989
	combfb = f.(\combfb, 0.99, -1, 1.2);             // Color: feedback (the ensemble's Feed as it is)
	combsat = f.(\combsat, 48, 0, 48);              // Color: level in dB of the saturator in its loop (what holds it when the feedback reaches 1)
	combshelf = f.(\combshelf, -0.5, -6, 6);         // Comb2: dB of the low shelf in the loop (below 132 Hz): the low teeth ring less
	color = f.(\color, 8, 0, 127);
	combmix = f.(\combmix, 0.68, 0, 1);
	combmixlfo1 = f.(\combmixlfo1, 0, 0, 1);         // share of the mix that follows LFO1
	combmixmod = f.(\combmixmod, 0.3, 0, 1);         // share of the mix that follows LFO2
	combkey = f.(\combkey, 0.6, 0, 1);               // "Damp2": the voice (dry and wet) falls with the resonator's place in its pitch set (36 .. 96)
	mixlaw = OceanodeParameterDropdown.kr(\mixlaw, 1, 1, "Linear:Equal power").asArray[0];
	combpostsat = OceanodeParameterDropdown.kr(\combpostsat, 1, 1, "Off:On").asArray[0];   // Loop 1.7: the saturator after the dry / wet mix (PolyComb 1.7 has it, 6 / 7 do not)
	combextra = f.(\combextra, 0, 0, 2);            // Loop 1.7 and Color: samples added to the loop (PolyComb 6 / 7 / 8: 1, their loops are one sample longer than the period)
	combdc = f.(\combdc, 0, 0, 20);                 // Loop 1.7: Hz of a high-pass on what goes round the loop (0: none, as the ensemble; 0.05 keeps a voice from sticking at a constant level when the feedback is above 1)

	oscwave = OceanodeParameterDropdown.kr(\oscwave, 0, 1, "Saw:SawFM:Pulse:Triangle:Sine:Noise:Geiger:Impulse:2 Saws").asArray[0];
	oscshape = OceanodeParameterDropdown.kr(\oscshape, 1, 1, "Direct:Shaped").asArray[0];
	oscpw = f.(\oscpw, 0, -1, 1);                   // "PWm": the shaper's exponent (below 0: 1 + pw, above: 1 + 15 pw), the Pulse's width, the Geiger's regularity
	fmratio = f.(\fmratio, -12, -72, 72);           // FM (SawFM, Pulse, Triangle, Sine): the modulating sine, semitones from the voice's pitch
	fmamp = f.(\fmamp, 0, 0, 5000);                 //   depth in Hz
	fmlfo2 = f.(\fmlfo2, 371, 0, 5000);             //   depth in Hz x LFO2
	osclfo1 = f.(\osclfo1, 1, 0, 1);                // share of the source's level that follows LFO1
	osckey = f.(\osckey, 0.46, 0, 1);                // source level 1 - osckey * pitch / 127
	osclevel = f.(\osclevel, 1, 0, 4);               // source level into the chain (1 = the ensemble's; the saturator after the post filter depends on it)

	pretype = OceanodeParameterDropdown.kr(\pretype, 2, 1, "HP2:BP2:LP2:BP4:BL4:LP4").asArray[0];
	precut = f.(\precut, 107, 0, 135);
	preres = f.(\preres, 0, 0, 0.98);
	premod1 = f.(\premod1, 41.5, -100, 100);         // semitones x LFO1
	premod2 = f.(\premod2, 0, -100, 100);            // semitones x LFO2
	posttype = OceanodeParameterDropdown.kr(\posttype, 2, 1, "HP2:BP2:LP2:BP4:BL4:LP4").asArray[0];
	postrnd = OceanodeParameterDropdown.kr(\postrnd, 0, 1, "Off:On").asArray[0];   // "rndm": each voice its own place between the six filter types, drawn again on every note
	postres = f.(\postres, 0.42, 0, 1);
	postmod1 = f.(\postmod1, 0, -100, 100);          // semitones x LFO1
	postmod2 = f.(\postmod2, 54, -100, 100);
	postenv = f.(\postenv, 0, -100, 100);            // semitones x the cutoff envelope (one for all voices, peak = velocity / 127)
	postenva = f.(\postenva, 1, 0.001, 10);          //   its attack, seconds (a straight line)
	postenvd = f.(\postenvd, 0.282, 0.001, 10);      //   decay: time constant of the fall to its sustain
	postenvs = f.(\postenvs, 1, 0, 1);
	postenvr = f.(\postenvr, 0.501, 0.001, 10);      //   release: time constant
	pretrem = f.(\pretrem, 0.76, 0, 1);
	pretremrate = f.(\pretremrate, 5.75, 0, 20);     // each voice at a random rate up to this
	pretremlfo1 = f.(\pretremlfo1, 0, 0, 1);         // share of the level after PRE-CUT that follows LFO1
	posttrem = f.(\posttrem, 0.7, 0, 1);
	posttremrate = f.(\posttremrate, 2.75, 0, 20);
	posttremlfo1 = f.(\posttremlfo1, 1, 0, 1);       // share of the voice's output level that follows LFO1

	// ── PolyComb 1.7 (and 6 / 7): what the older ensembles had and today's has not (see the LEGACY block); all off by default ──
	presatlfo1 = f.(\presatlfo1, 0, 0, 1);           // share of the level after POST-CUT, BEFORE the saturator, that follows LFO1 (1.7: 1)
	ringamt = f.(\ringamt, 0, 0, 1);                 // RingMod: the source times a sine, from 1 (0) to the shaped sine -1..1 (1)
	ringratio = f.(\ringratio, 1, 0, 32);            //   the sine's frequency over the voice's
	ringshape = f.(\ringshape, 0, -1, 1);            //   the sine (0..1) to a power: below 0: 1 + shape, above: 1 + 7 shape
	ringdet = f.(\ringdet, 0, 0, 1);                 //   each voice's sine off by this times the voice's own detune draw (-1..1), semitones, on top of the oscillator's detune
	oscsinevib = f.(\oscsinevib, 0, 0, 1);           // the oscillators' own vibrato: one sine for all voices, semitones
	oscsinevibrate = f.(\oscsinevibrate, 6, 0.0625, 16);   //   its rate, Hz
	sublevel = f.(\sublevel, 0, 0, 4);               // SubOSC: a sine on each output, as loud as this times that output's peak level
	suboct = f.(\suboct, 1, 0, 4);                   //   its pitch: the Global Pitch (the note counted from 60 + its knobs) + 12 + 12 x this
	subsemi = f.(\subsemi, 0, 0, 12);                //   + this
	panlaw = OceanodeParameterDropdown.kr(\panlaw, 0, 1, "Outputs:Stereo 1.7:Stereo 1.7 Notes").asArray[0];   // Stereo 1.7: voice V at V / Voices between the first two outputs, moved by a random -Stereo .. Stereo, drawn when Stereo moves (Notes: and on every note)
	lfo1index = OceanodeParameterDropdown.kr(\lfo1index, 0, 1, "From 1:From 0").asArray[0];   // LFO 1 counts the voices from 1 (today) or from 0 (1.7)
	lfo1rndlp = f.(\lfo1rndlp, 0, 0, 9999);          // LFO 1's Random wave through a low-pass at 1000 / this Hz before Pow (0: none)
	lfo2rndlp = f.(\lfo2rndlp, 0, 0, 9999);
	// "AM per voice" of each POLY LFO: [amount, wave, length, phase, power, invert]
	lfo1am = [
		f.(\lfo1am, 0, 0, 1),                        // the LFO of voice V times (1 - amount) + amount x a profile over the voices
		OceanodeParameterDropdown.kr(\lfo1amwave, 0, 1, "Sine:Saw:Saw Down:Gate").asArray[0],   // the profile: of ph = (V - 1) / Voices x Length + Phase + 1/4 (LFO 2: V / Voices; Gate: 1 where its fraction is above Power / 10)
		f.(\lfo1amlen, 1, 0, 8),
		f.(\lfo1amphase, 0, 0, 1),
		f.(\lfo1ampow, 1, 0, 10),                    // the profile (0..1) to this power
		OceanodeParameterDropdown.kr(\lfo1aminv, 0, 1, "Off:On").asArray[0]                    // 1 - profile
	];
	lfo2am = [
		f.(\lfo2am, 0, 0, 1),
		OceanodeParameterDropdown.kr(\lfo2amwave, 0, 1, "Sine:Saw:Saw Down:Gate").asArray[0],
		f.(\lfo2amlen, 1, 0, 8),
		f.(\lfo2amphase, 0, 0, 1),
		f.(\lfo2ampow, 1, 0, 10),
		OceanodeParameterDropdown.kr(\lfo2aminv, 0, 1, "Off:On").asArray[0]
	];
	// DELTA: how fast the POLY LFOs move, per voice: gain / 4 x low-pass(|x(t) - x(t - time)|), x = LFO 1 x its share + LFO 2 x its share
	deltalfo1 = f.(\deltalfo1, 0, 0, 1);
	deltalfo2 = f.(\deltalfo2, 1, 0, 1);
	deltatime = f.(\deltatime, 1, 0, 1);             // seconds (also the low-pass: 1 / time Hz)
	deltagain = f.(\deltagain, 0, 0, 10);
	postdelta = f.(\postdelta, 0, -100, 100);        // "D>C": semitones of POST-CUT x DELTA
	oscdelta = f.(\oscdelta, 0, -64, 64);            // "D>P": semitones of the oscillator's pitch x DELTA
	combdelta = f.(\combdelta, 0, -64, 64);          //   and of the resonator's
	deltapow = f.(\deltapow, 1, 0, 10);              //   (PolyComb 6) DELTA to this power
	deltalp = f.(\deltalp, 0, 0, 10);                //   (PolyComb 6) Hz of a low-pass on DELTA (0: none)
	// ── PolyComb 6 / 7 / 8 (see the LEGACY block): what those versions had beyond 1.7; all off by default ──
	comblfo1to = OceanodeParameterDropdown.kr(\comblfo1to, 0, 1, "Mix:Wet:Color").asArray[0];   // what Comb Mix LFO 1 moves. Mix: the dry / wet position (today, since PolyComb 9). Wet: the wet signal's level (PolyComb 8). Color: the loops' low-pass, opened by 127 semitones x the share x LFO 1 (PolyComb 7)
	subrelease = f.(\subrelease, 1, 0.001, 10);      // SubOSC: time constant, seconds, of the fall of the level it follows (1.7: 1 s; PolyComb 6's "release" R: 0.001 x 10^(R / 20))
	outgain = f.(\outgain, 0, -60, 48);              // dB on the output, after Amp (PolyComb 6 / 7's Volume; what a preset's effects ask of the level beyond Level's range)

	// ── POLY LFO 1 / 2 and MONO LFO 1 / 2 (see the MODULATORS block): each a list of
	//    [wave, beats, rate random, phase, sync, spread, phase random, symmetry, wrap, invert, width, exponent, steps, scale, offset, smooth] ──
	lfo1 = [
		OceanodeParameterDropdown.kr(\lfo1wave, 6, 1, "Saw:Saw Down:Pulse:Triangle:Sine:Random:Brown").asArray[0],
		f.(\lfo1beats, 8, 0.0625, 128),              // beats per cycle (the ensemble's BPM/ over BPM*)
		f.(\lfo1rnd, 0, 0, 1),                       // "Frndm": Hz added to the rate, times a random square per voice
		f.(\lfo1phase, 0, 0, 1),                     // "Phase": where the cycle starts (at the synth's start and at a sync)
		OceanodeParameterDropdown.kr(\lfo1sync, 0, 1, "Off:Gate").asArray[0],   // Gate: every note restarts the cycle at Phase
		f.(\lfo1spread, 0, 0, 16),                   // "Length": cycles of phase across the sounding voices (voice V is V / Voices of it along)
		f.(\lfo1phrand, 40, 0, 40),                  // "Rndm": each voice's place among the voices moved by a random -1..1 times this
		f.(\lfo1symm, 80, 1, 80),                    // "Symm": the voice numbers fold back at this one (80: no fold)
		nil,                                         // (LFO 2 only: Wrap)
		OceanodeParameterDropdown.kr(\lfo1inv, 0, 1, "Off:On").asArray[0],      // "Inv": the voices counted from the last
		f.(\lfo1width, 0, -1, 1),                    // "pwm": the Pulse is high for (1 + width) / 2 of the cycle
		f.(\lfo1exp, 0.8327, 0, 100),                // "Pow": the wave (0..1) to this power (the ensemble's knob P: P up to 1, then 1 + 99 (P - 1))
		f.(\lfo1steps, 0, 0, 64),                    // "Q": rounded to this many steps (0: off)
		f.(\lfo1scale, 1, -1, 1),                    // "Scale": times this,
		f.(\lfo1offset, 0, -1, 1),                   //   plus "offset", held in 0..1
		f.(\lfo1smooth, 0.005, 0.001, 10)            // "ease", seconds: low-pass at 1 / this Hz
	];
	lfo1gated = OceanodeParameterDropdown.kr(\lfo1gated, 0, 1, "Off:On").asArray[0];   // "Gated": LFO 1 becomes a pluck (peak 1) each time it rises through Threshold
	lfo1gthresh = f.(\lfo1gthresh, 0.01, 0, 1);
	lfo1gdec = f.(\lfo1gdec, 0.282, 0.001, 10);      //   the pluck's decay to 0 while the LFO stays above: time constant, seconds
	lfo1grel = f.(\lfo1grel, 0.112, 0.001, 10);      //   and once it is below again
	lfo2 = [
		OceanodeParameterDropdown.kr(\lfo2wave, 6, 1, "Saw:Saw Down:Pulse:Triangle:Sine:Random:Brown").asArray[0],
		f.(\lfo2beats, 12, 0.0625, 128),
		f.(\lfo2rnd, 0, 0, 1),
		f.(\lfo2phase, 0.02, 0, 1),
		OceanodeParameterDropdown.kr(\lfo2sync, 0, 1, "Off:Gate").asArray[0],
		f.(\lfo2spread, 0.976, 0, 16),
		f.(\lfo2phrand, 32, 0, 40),
		f.(\lfo2symm, 80, 1, 80),
		f.(\lfo2wrap, 80, 1, 80),                    // "%": the voice numbers start again at this one (80: never)
		OceanodeParameterDropdown.kr(\lfo2inv, 0, 1, "Off:On").asArray[0],
		f.(\lfo2width, 0, -1, 1),
		f.(\lfo2exp, 1, 0, 10),                      // "Pow": the exponent itself
		f.(\lfo2steps, 0, 0, 64),
		f.(\lfo2scale, 1, -1, 1),
		f.(\lfo2offset, 0, -1, 1),
		f.(\lfo2smooth, 0.005, 0.001, 10)
	];
	// [wave, beats, width, steps, ease, gate, amount]
	mono1 = [
		OceanodeParameterDropdown.kr(\mono1wave, 4, 1, "Saw:Saw Down:Pulse:Triangle:Sine:Random:Brown").asArray[0],
		f.(\mono1beats, 16, 0.0625, 128),            // beats per cycle
		f.(\mono1width, 0.68, -1, 1),                // "Width": the Pulse's width, and the exponent of every wave (below 0: 1 + width, above: 1 + 7 width)
		f.(\mono1steps, 0, 0, 24),                   // "Q": rounded to this many steps (0: off)
		f.(\mono1ease, 0.82, 0, 2),                  // "Easing": low-pass at 3 - 2 E Hz up to 1, then down to 0.01 Hz at 2 (0: off)
		OceanodeParameterDropdown.kr(\mono1gate, 1, 1, "Off:On").asArray[0],    // "gate": every note restarts the cycle
		f.(\mono1amt, 0, 0, 1)                       // "Amount": the LFO (0..1) times this
	];
	mono1dest = OceanodeParameterDropdown.kr(\mono1dest, 9, 1, "Off:Post Cut:FM:Reso Mix:Transpose:Interval:Pitch:PWM:Pre Cut:Amp:Ring Mod:LFO 1 AM Phase:LFO 2 AM Phase:Sub Level").asArray[0];   // "send to" (the last four: PolyComb 1.7 .. 7)
	mono2 = [
		OceanodeParameterDropdown.kr(\mono2wave, 6, 1, "Saw:Saw Down:Pulse:Triangle:Sine:Random:Brown").asArray[0],
		f.(\mono2beats, 4, 0.0625, 128),
		f.(\mono2width, 0, -1, 1),
		f.(\mono2steps, 0, 0, 24),
		f.(\mono2ease, 0, 0, 2),
		OceanodeParameterDropdown.kr(\mono2gate, 1, 1, "Off:On").asArray[0],
		f.(\mono2amt, 0.7, 0, 1)
	];
	mono2dest = OceanodeParameterDropdown.kr(\mono2dest, 1, 1, "Off:Post Cut:FM:Reso Mix:Transpose:Interval:Pitch:PWM:Pre Cut:Ring Mod:LFO 1 AM Phase:LFO 2 AM Phase:Sub Level").asArray[0];

	// ── modulation inputs (the polycombBetaBox node's shared LFOs / envelopes / matrix): one control bus per target,
	//    24 channels wide (one per modulation voice), the values in the target's own units. \modon says how they are read:
	//      0  not at all (the generic node "SC PolycombBetaBox*");
	//      1  every voice reads the first channel: one value for all voices (what this input was before the voices had
	//         their own modulation; still understood, the node no longer sends it);
	//      2  each voice its own (the polycombBetaBox node): the sounding voice V (1 .. Voices) reads channel floor((V - 1) x 24 / Voices), so the
	//         node's 24 modulation voices always span the voices that sound (Voices 24: voice V reads channel V - 1;
	//         Voices 8: every third channel). An LFO's phase spread, the Voice source's ramp and so on cover what is heard.
	//    (The mode shares \modon because the SynthDef is at sclang's limit of 255 control names.)
	//    Every voice does the old sums with its own value, so with the same value on every channel (or \modon 1) the
	//    samples are what they were. What is one thing for all voices takes the first voice's value: the SubOSC's pitch
	//    and the Global Pitch itself (the other voices add their difference to it). Level and Amp: see modGain.
	//    Sample for sample: sclang folds a sum with a product used once into MulAdd, which changes how the rest of that
	//    sum rounds, so every read keeps the shape the sum had: a product used once (mIn, mOne), and Pre Cut, which all
	//    voices shared, a value that does not fold (Select). ──
	modon = \modon.kr(0);
	modOn = modon.clip(0, 1);
	modCh = {
		var each = modon > 1.5, count = voices.round.clip(1, nv);
		vnum.collect { |v, i| (i * nv / count).floor.min(nv - 1) * each }
	}.value;
	mIn = { |name| modCh.collect { |ch| In.kr(NamedControl.kr(name, 0) + ch, 1).asArray[0] * modOn } };
	mOne = { |name| In.kr(NamedControl.kr(name, 0), 1).asArray[0] * modOn };     // the first channel, read again for one sum
	mPitch = mIn.(\mpitch); mCut = mIn.(\mcut);
	mPre = mIn.(\mprecut).collect { |m| Select.kr(modOn, [0, m]) };     // (all voices shared it: not folded into the sum)
	mRes = mIn.(\mres); mMix = mIn.(\mmix);
	mComb = mIn.(\mcombpitch); mDet = mIn.(\mdetune); mVib = mIn.(\mviba); mLevel = mIn.(\mlevel); mAmp = mIn.(\mamp);
	// the modulated controls, one value per voice
	cutV = mCut.collect { |m| (cut + m).clip(0, 1) }; detV = mDet.collect { |m| (detune + m).clip(0, 1) };
	vibaV = mVib.collect { |m| (viba + m).clip(0, 2) };
	resV = mRes.collect { |m| (postres + m).clip(0, 1) }; mixV = mMix.collect { |m| (combmix + m).clip(0, 1) };

	// ── a note: the gate rising or the pitch changing draws the random things again ──
	gateK = gate > 0;                              // any level opens it (the Box's gate carries velocity)
	first = Impulse.kr(0);                         // the synth's first control block
	gateRise = (gateK - Delay1.kr(gateK)).max(0);
	redraw = Trig1.kr(Changed.kr(pitch) + gateRise + first, ControlDur.ir);
	// `redraw` is already high when the synth is made, so what it triggers in the first block is done while the UGens
	// are set up: a draw is made, but a Latch on it holds nothing (it keeps 0 until the next note). `started` steps
	// from 0 to 1 in the first block: an edge every UGen sees. `redrawL` is `redraw` with that edge: for Latch.
	started = Sweep.kr(0, 1) > (0.5 * ControlDur.ir);
	redrawL = (Changed.kr(pitch) + gateRise + Trig1.kr(started, ControlDur.ir)) > 0;
	nvoices = voices.round.clip(1, nv);

	onepole = { |x, hz| OnePole.kr(x, exp(-2pi * hz / ControlRate.ir)) };

	// ══ MODULATORS (decoded from the ensemble and checked against it: spec mod.md) ══════════════════════════════════
	// All of them at control rate. A phase p runs 0..1 once per `beats` beats, from the synth's start (no song position).
	// The seven waves, -1..1:  Saw 2p - 1 | Saw Down | Pulse: high while p <= (1 + width) / 2 | Triangle: lowest at the
	//   cycle's start | Sine: -cos, lowest at the start | Random: a new level at the start of each cycle, and in the POLY
	//   LFOs at its middle too; the POLY one draws from the 21 levels the ensemble's generator can give (it is seeded
	//   with a whole number -10 .. 10 before every draw: measured, they come in five clusters, the highest 0.986 of full
	//   scale, which is what a large Exp leaves of it) | Brown (the ensemble's "bRWN2"): one random level per cycle,
	//   joined by a cubic through the last four.
	//   The MONO LFOs' random levels are not random in the ensemble: its generator starts from the same seed every time
	//   it is loaded, so Brown and Random always play the same sequence (measured: after a first flat cycle at the middle
	//   Brown goes to 0.65, 0.63, 0.02, 0.59 ...). The same sequences are played here, from the synth's start (a restart
	//   by a note starts the cycle again, not the sequence).
	// POLY LFO 1 / 2, per voice:  rate = tempo / beats + Rate Random x (a random 0..1 per voice, squared) Hz
	//   phase  = the running phase (from Phase; with Sync a note starts it again there) + the voice's own offset:
	//            (k + Phase Random x a random -1..1 per voice) / Voices x Spread cycles, k = the voice's number (LFO 1:
	//            1 .., LFO 2: 0 ..; Invert: from the last), folded back at Symmetry, LFO 2: starting again at Wrap
	//            (LFO 1 has the same "%" knob in the ensemble; no preset sets it below the number of voices)
	//   value  = ((wave + 1) / 2) ^ Exp -> rounded to Steps -> x Scale + Offset, held in 0..1 -> low-pass at 1 / Smooth Hz
	//   LFO 1 "Gated": the value is replaced by a pluck: an envelope (1 ms up to 1, then down to 0 with the time constant
	//            Decay while the LFO stays above Threshold, Release once it is below) started each time the LFO rises through it.
	//   LFO 1 goes to the source's level, the levels after PRE-CUT and at the voice's output (their "LFO 1" shares), both
	//   cutoffs and the resonator's mix; LFO 2 to both cutoffs, the resonator's mix, the FM depth and both pitches.
	// MONO LFO 1 / 2, one for all voices:  rate = tempo / beats; with Gate a note starts the cycle again
	//   value  = ((wave + 1) / 2) ^ y (y from Width) -> rounded to Steps -> x Amount -> Easing low-pass
	//   "send to" one destination, with the ensemble's factor: Post Cut 60 st, FM 5000 Hz, Reso Mix 1, Transpose 24
	//   degrees (the oscillators 48), Interval 12 (Mapping Step), Pitch 12 st, PWM 2, Pre Cut 100 st, Amp 1 (LFO 1 only;
	//   added to Level). The ensemble's other entries (ringmod, LFO AM ph, subosc vol) reach nothing there: Off here.
	// The random draws per voice (rate, phase offset) are made once, when the synth starts (the ensemble: when it is loaded).
	// A "note" is what `redraw` is: the gate rising or the pitch changing.
	// PolyComb 1.7 (LEGACY block below): LFO 1 can count the voices from 0, the Random wave has its own low-pass, each
	//   POLY LFO can be scaled by a profile over the voices ("AM per voice"), and DELTA is a modulator made of both.
	// Read off the ensemble voice by voice (a sine per voice, LFO 1 on its level, LFO 2 on its pitch) and the same here:
	// every wave, the rates, each voice's phase offset (Spread, Symmetry, Invert through the host's parameter), Exp, Steps,
	// Scale / Offset, Smooth, the pluck's shape, the restarts by notes, the MONO LFOs' curves and their nine destinations.

	// the seven waves of a phase p (0..1). `random`: the Random wave's level, given the triggers at the cycle's start
	// (p falling below 0.5) and at its middle; `draw`: Brown's next level, given the trigger at the cycle's start
	lfoWaves = { |p, width, wave, random, draw|
		var saw = (2 * p) - 1;
		var half = p >= 0.5, was = Delay1.kr(half);
		var start = was > half;
		var r3 = draw.(start);
		var r2 = Latch.kr(Delay1.kr(r3), start);
		var r1 = Latch.kr(Delay1.kr(r2), start);
		var r0 = Latch.kr(Delay1.kr(r1), start);
		var brown = (r1 + (0.5 * p * ((r2 - r0) + (p * (((2 * r0) - (5 * r1) + (4 * r2) - r3) + (p * ((3 * (r1 - r2)) + r3 - r0))))))).clip(-1, 1);
		Select.kr(wave, [saw, saw.neg, ((p <= (0.5 + (0.5 * width))) * 2) - 1, 1 - (2 * saw.abs), (saw * pi).cos, random.(start, half > was), brown])
	};
	// the POLY Random wave's levels (-1..1): the ensemble's generator, (seed * 1103515245 + 12345) as a signed 32-bit
	// number / 2^31, for the seeds -10 .. 10
	rndLevels = LocalBuf.newFrom([0.861362, -0.624773, -0.110909, 0.402955, 0.916820, -0.569316, -0.055452,
		0.458413, 0.972277, -0.513859, 0.000006, 0.513870, -0.972266, -0.458401,
		0.055463, 0.569327, -0.916808, -0.402944, 0.110920, 0.624785, -0.861351]);
	// the MONO LFOs' levels (-1..1): the same generator run on from its fixed seed, 256 draws (then again from the first).
	// Brown: from 32768 in both LFOs; Random: from 5 in MONO LFO 1, from 0 in MONO LFO 2 (all three read off the ensemble)
	brownSeq = LocalBuf.newFrom([0.3064, 0.2583, -0.9580, 0.1713, -0.6111, -0.1398, -0.1860, -0.5259, -0.5713, 0.6259, -0.6323, 0.0138, -0.3786, 0.5404, 0.7007, -0.7015,
		0.2522, 0.3266, 0.2922, -0.5652, -0.0562, 0.0321, -0.6779, -0.8721, -0.5974, 0.9024, 0.1860, -0.1727, 0.1310, -0.3649, -0.4769, 0.8627,
		0.0761, -0.3912, 0.4770, -0.0859, -0.3178, -0.8195, 0.4073, 0.6601, -0.6836, 0.6449, -0.2284, 0.9466, 0.5360, 0.9494, -0.6044, 0.3216,
		-0.8330, 0.7591, 0.8511, -0.7210, -0.3396, -0.0350, 0.1598, 0.0542, -0.3014, -0.7707, 0.5424, 0.3176, -0.4830, 0.6614, -0.5690, 0.6071,
		-0.0883, 0.2187, 0.4643, -0.1547, 0.4016, -0.0740, 0.6835, 0.7838, 0.5135, -0.4939, 0.6487, 0.7202, 0.6586, 0.5176, 0.6933, 0.3286,
		0.5704, -0.4089, 0.0364, 0.9505, 0.7709, 0.8595, 0.9712, 0.1880, 0.0356, -0.8248, -0.1517, -0.8568, -0.6752, -0.7924, 0.0724, 0.1482,
		0.1510, -0.9834, -0.1681, -0.6713, 0.8499, 0.1929, 0.7792, -0.1541, -0.2750, 0.1613, -0.6185, -0.8405, -0.4662, -0.2602, 0.1598, -0.8441,
		-0.7154, 0.5479, -0.4647, -0.5148, 0.8122, 0.3590, 0.5023, -0.0480, -0.8974, -0.0113, -0.1541, -0.6990, 0.8333, 0.8155, -0.8771, -0.7557,
		-0.8998, -0.4753, 0.1262, 0.0721, -0.2019, 0.1715, -0.9506, -0.3091, 0.6245, -0.8438, -0.9286, -0.5666, -0.8249, 0.2046, 0.5802, -0.5160,
		0.1002, -0.0513, -0.2460, 0.2628, 0.7899, 0.2003, -0.2823, -0.3875, 0.5576, 0.5124, -0.0044, -0.8685, -0.2096, 0.1204, -0.5233, 0.4980,
		-0.9654, -0.1412, -0.3872, 0.1272, -0.5136, 0.1458, 0.0682, 0.0069, -0.1458, 0.6303, 0.5384, 0.0541, 0.0646, 0.5945, -0.0419, 0.8371,
		-0.2232, 0.7061, -0.1830, -0.9934, -0.8217, 0.2144, -0.1994, -0.7205, -0.9726, -0.8174, -0.5230, 0.3190, 0.4125, 0.8517, -0.7532, -0.6450,
		0.1980, 0.7288, -0.7242, -0.1109, -0.3767, 0.4934, 0.6283, 0.3260, -0.9746, 0.3167, 0.3213, 0.8779, -0.8468, 0.6855, -0.4840, -0.4169,
		-0.9573, 0.3270, -0.4319, -0.2162, -0.0793, 0.3259, 0.1533, 0.9071, 0.1073, 0.0294, -0.8117, -0.1084, -0.6149, -0.1676, -0.2349, 0.1054,
		0.8031, -0.5619, 0.8179, 0.0968, -0.6135, -0.3142, -0.2588, 0.0239, 0.7177, -0.4578, 0.6777, -0.8952, -0.1393, -0.6525, -0.3051, 0.9337,
		0.5948, 0.9115, -0.4307, -0.9947, 0.4287, 0.5530, 0.3965, 0.2927, 0.3617, 0.6764, -0.2536, 0.2212, -0.1379, 0.9792, -0.4179, -0.1174]);
	rndSeq1 = LocalBuf.newFrom([0.5693, -0.7419, 0.3240, 0.9728, -0.6889, -0.2076, 0.5525, -0.2777, -0.0060, -0.4031, 0.9228, 0.6459, 0.6952, -0.3509, 0.3431, 0.5184,
		0.8772, -0.9699, 0.9787, 0.7452, 0.6128, 0.7597, 0.3118, 0.7083, -0.1836, -0.7301, 0.8170, 0.1722, 0.0742, 0.2359, -0.4052, 0.2193,
		-0.8322, 0.9829, -0.1908, -0.3164, -0.1146, -0.8116, -0.7293, -0.4492, 0.2133, -0.9022, -0.9901, -0.7059, -0.4972, -0.0272, 0.1852, 0.6142,
		0.7043, 0.9900, -0.8317, -0.4470, 0.2644, 0.3108, 0.1504, -0.5522, 0.7788, -0.4609, 0.1149, 0.6973, 0.9946, 0.2864, 0.5183, 0.8064,
		-0.7446, -0.9365, -0.4763, -0.3213, -0.0149, 0.2168, 0.1311, 0.6265, 0.3004, 0.1284, -0.9518, -0.9342, -0.6499, -0.6015, 0.6444, 0.3658,
		0.4711, -0.7706, -0.1664, -0.1783, -0.2428, -0.2714, -0.7728, -0.7815, 0.1338, -0.6485, -0.5965, -0.0437, -0.4678, 0.2007, 0.6354, 0.2044,
		-0.7432, -0.5978, -0.0787, -0.9465, 0.1402, 0.2759, 0.6618, 0.1346, -0.4218, 0.5204, -0.1726, 0.6737, 0.0406, 0.1293, 0.9596, -0.5493,
		-0.8509, -0.7400, 0.8504, 0.6311, 0.9181, -0.2293, -0.7578, -0.0600, -0.7488, -0.3518, 0.3942, -0.8540, 0.2874, -0.9591, 0.8569, 0.3252,
		-0.3098, 0.1196, -0.7004, 0.8722, 0.4745, 0.4826, -0.2654, -0.2708, 0.4636, -0.6757, 0.9810, 0.7992, -0.0284, -0.9132, 0.7136, -0.9850,
		-0.1966, 0.8118, -0.0619, 0.0299, -0.8323, 0.9135, -0.7609, 0.0008, 0.5946, 0.5892, -0.3574, -0.5676, 0.4543, 0.5881, 0.4375, 0.5493,
		-0.8322, -0.4445, -0.1999, -0.8322, 0.7056, -0.3274, -0.4350, -0.4670, 0.4670, 0.8096, 0.9865, 0.0925, 0.1339, -0.0888, -0.1672, -0.3261,
		-0.4069, -0.1662, 0.6600, -0.9647, -0.4795, -0.6482, -0.3945, 0.2581, -0.2785, -0.4468, 0.5478, -0.0502, -0.1793, -0.6579, 0.9755, -0.2737,
		0.3952, 0.2682, -0.5923, 0.9421, 0.1446, 0.4003, -0.2875, 0.1378, 0.1926, 0.4641, -0.8353, -0.8275, 0.1123, 0.9618, 0.5876, -0.4891,
		-0.2293, 0.4939, 0.4231, -0.3665, 0.5846, 0.9997, 0.0724, 0.0378, -0.7171, -0.8626, -0.6472, -0.1983, 0.7683, 0.5213, 0.4131, 0.1741,
		0.1721, -0.9653, -0.0486, 0.1654, -0.3033, 0.9390, -0.9199, 0.6036, -0.6615, 0.9946, -0.3194, 0.6267, 0.0853, -0.6836, -0.4080, 0.0787,
		-0.3173, -0.8216, 0.4780, 0.7792, 0.5619, -0.5104, -0.2852, -0.8654, -0.9762, -0.8418, -0.8558, 0.0599, 0.2723, 0.0630, -0.9639, -0.3204]);
	rndSeq2 = LocalBuf.newFrom([0.0000, -0.3448, -0.6952, -0.3250, 0.1068, -0.4834, 0.4897, -0.3975, -0.6300, 0.2567, -0.6258, 0.8256, -0.8273, 0.2978, 0.6435, 0.7897,
		0.9878, -0.1994, -0.5357, 0.5390, -0.3745, -0.7500, 0.7039, 0.7163, 0.9795, -0.6710, -0.5545, -0.2916, 0.7399, -0.8272, 0.0157, 0.7826,
		0.0412, -0.4026, 0.2457, 0.5565, -0.4848, -0.6025, -0.8174, 0.6460, 0.7165, 0.3049, -0.0285, -0.1655, -0.6099, -0.2951, -0.8745, -0.3922,
		0.5491, -0.3001, 0.9040, -0.6031, 0.8323, 0.6185, -0.9838, -0.6250, -0.8904, 0.5603, -0.6298, 0.1499, -0.1963, 0.0722, -0.9143, 0.1970,
		0.8984, 0.5492, 0.4889, -0.6238, 0.0999, 0.4534, 0.3085, 0.3771, 0.1227, 0.9454, -0.2081, -0.5657, -0.4346, 0.0211, 0.9603, -0.8404,
		-0.6510, -0.2513, -0.2799, -0.1679, 0.1831, 0.6985, 0.0522, 0.9912, 0.0305, -0.8396, 0.9945, 0.6767, 0.0392, 0.2414, -0.3608, -0.8421,
		0.9091, -0.5611, 0.8623, -0.5017, -0.8366, 0.7809, 0.0037, 0.7966, 0.2932, -0.8701, 0.2181, -0.5502, -0.7567, -0.2587, -0.2861, -0.7182,
		0.2097, -0.3277, -0.4000, 0.8805, -0.7854, -0.8665, 0.5579, -0.0124, 0.4315, 0.3782, 0.0604, 0.2856, 0.7254, -0.7777, -0.6482, -0.5760,
		0.3798, -0.2113, 0.9125, 0.6305, -0.5231, 0.5701, 0.6235, -0.2510, 0.9016, -0.5959, 0.3513, -0.9502, 0.4373, 0.4542, 0.1715, 0.6549,
		-0.0782, -0.2102, 0.9495, -0.0783, 0.9325, -0.3396, -0.5021, 0.6305, -0.0295, -0.9438, 0.0285, -0.6828, -0.3898, -0.3497, -0.8823, -0.4025,
		-0.4143, -0.2854, 0.9050, 0.8242, -0.7196, 0.1049, 0.7420, 0.9224, 0.5904, -0.0925, -0.9883, 0.7467, -0.3704, 0.8421, 0.3365, 0.8029,
		-0.7551, -0.9859, 0.8934, 0.6792, -0.1888, 0.1101, 0.0554, -0.9700, -0.7258, -0.3693, 0.0783, -0.5441, 0.9101, -0.7453, -0.9500, -0.8754,
		0.7706, -0.0736, -0.1762, 0.4747, 0.2825, -0.2369, -0.8483, -0.1511, 0.9705, 0.3732, 0.7379, 0.3967, -0.2291, 0.6812, -0.5686, 0.0938,
		0.9072, 0.8517, -0.7247, -0.7799, -0.2062, 0.4071, -0.3673, -0.8600, -0.0618, 0.1318, -0.8921, -0.2703, -0.6896, 0.8584, 0.4804, 0.2948,
		0.1472, -0.2725, -0.6282, 0.3212, -0.3390, 0.0160, 0.8642, -0.0957, 0.6218, 0.1280, -0.2123, -0.8002, 0.2811, 0.8413, -0.1026, -0.2607,
		-0.3941, -0.5969, 0.6573, -0.0448, 0.2921, 0.5697, -0.1495, 0.7580, 0.5265, 0.1831, -0.2656, 0.5105, -0.0349, 0.3783, -0.0405, 0.2419]);
	monoLfo = { |c, rndSeq|
		var wave = c[0], beats = c[1], width = c[2], steps = c[3], ease = c[4], gateOn = c[5], amt = c[6];
		var rst = redraw * gateOn;
		var p = Phasor.kr(rst, bps / beats.max(0.01) * ControlDur.ir, 0, 1, 0);
		var y = (1 + width.min(0)) + (7 * width.max(0));
		var st = steps.max(1);
		var u = ((lfoWaves.(p, width, wave, { |start| WrapIndex.kr(rndSeq, PulseCount.kr(start + rst)) },
			{ |start| WrapIndex.kr(brownSeq, PulseCount.kr(start)) }) + 1) * 0.5).max(0).pow(y);
		u = (Select.kr(steps > 0.5, [u, (u * st).round / st]) * amt).clip(0, 1);
		Select.kr(ease > 0, [u, onepole.(u, Select.kr(ease > 1, [3 - (2 * ease), 1 - (0.99 * (ease - 1))]))])
	};
	um1 = monoLfo.(mono1, rndSeq1);
	um2 = monoLfo.(mono2, rndSeq2);
	// "send to": the sum of the two LFOs that go to destination `index`
	monoTo = { |index| (um1 * InRange.kr(mono1dest, index - 0.5, index + 0.5)) + (um2 * InRange.kr(mono2dest, index - 0.5, index + 0.5)) };
	monoCut = 60 * monoTo.(1);              // semitones on POST-CUT
	monoFm = 5000 * monoTo.(2);             // Hz of FM depth
	monoMix = monoTo.(3);                   // on Comb Mix
	monoTransDeg = 24 * monoTo.(4);         // scale degrees (the PITCH block)
	monoIntervalSt = 12 * monoTo.(5);       // on the Mapping Step of both pitch sets
	monoPitchSt = 12 * monoTo.(6);          // semitones on the Global Pitch
	monoPw = 2 * monoTo.(7);                // on PWm
	monoPre = 100 * monoTo.(8);             // semitones on PRE-CUT
	monoAmp = um1 * InRange.kr(mono1dest, 8.5, 9.5);   // on Level
	// PolyComb 1.7 .. 7: "ringmod" (on the RingMod amount), "LFO1 AM ph" / "LFO2 AM ph" (the AM profile's phase moves back by the LFO)
	monoRing = (um1 * InRange.kr(mono1dest, 9.5, 10.5)) + (um2 * InRange.kr(mono2dest, 8.5, 9.5));
	monoAm1 = (um1 * InRange.kr(mono1dest, 10.5, 11.5)) + (um2 * InRange.kr(mono2dest, 9.5, 10.5));
	monoAm2 = (um1 * InRange.kr(mono1dest, 11.5, 12.5)) + (um2 * InRange.kr(mono2dest, 10.5, 11.5));
	monoSub = (um1 * InRange.kr(mono1dest, 12.5, 13.5)) + (um2 * InRange.kr(mono2dest, 11.5, 12.5));      // "subosc vol": on the SubOSC's level


	lfoFlip = vnum.collect { |v| nvoices + (1 - (2 * v)) };     // Invert: what it adds to a voice's number
	polyLfo = { |c, firstIndex, rndlp, am, amPhase, amFirst|
		var wave = c[0], beats = c[1], rnd = c[2], phase = c[3], sync = c[4], spread = c[5], phrand = c[6], symm = c[7];
		var wrap = c[8], inv = c[9], width = c[10], expo = c[11], steps = c[12], scale = c[13], offset = c[14], smooth = c[15];
		var inc = bps / beats.max(0.01) * ControlDur.ir, incRnd = rnd * ControlDur.ir;
		var rst = redraw * sync, perVoice = spread / nvoices;
		var stepsOn = steps > 0.5, st = steps.max(1);
		var coef = exp(-2pi * ControlDur.ir / smooth.max(0.001));
		// (1.7) the Random wave's own low-pass at 1000 / rndlp Hz; 0: none (a coefficient of 0 passes the level as it is)
		var rndCoef = (rndlp > 0) * exp(-2000pi * ControlDur.ir / rndlp.max(0.1));
		var amPh = am[3] + 0.25 - amPhase;
		vnum.collect { |v, i|
			var fold = ((v - 1 + firstIndex) + (inv * lfoFlip[i])).fold(0, symm.max(1));
			var k = if(wrap.notNil) { fold % wrap.max(1) } { fold };
			var p = (Phasor.kr(rst, inc + (incRnd * Rand(0, 1).squared), 0, 1, 0)
				+ ((k + (phrand * Rand(-1, 1))) * perVoice) + phase).frac;
			var u = ((lfoWaves.(p, width, wave, { |start, middle| OnePole.kr(Index.kr(rndLevels, TIRand.kr(0, 20, start + middle)), rndCoef) },
				{ |start| TRand.kr(-1, 1, start) }) + 1) * 0.5).max(0).pow(expo);
			u = Select.kr(stepsOn, [u, (u * st).round / st]);
			PolyCombAM.kr(OnePole.kr(((u * scale) + offset).clip(0, 1), coef), v + amFirst, nvoices, am[0], am[1], am[2], amPh, am[4], am[5])
		}
	};
	u1 = polyLfo.(lfo1, 1 - lfo1index, lfo1rndlp, lfo1am, monoAm1, 0).collect { |u|
		Select.kr(lfo1gated, [u, EnvGen.kr(Env([0, 1, 0, 0], [0.001, lfo1gdec * 7, lfo1grel * 7], [\lin, -7, -7], 2), u > lfo1gthresh)])
	};
	u2 = polyLfo.(lfo2, 0, lfo2rndlp, lfo2am, monoAm2, 1);      // (LFO 2's profile counts the voices from 1, LFO 1's from 0: so the ensemble)
	// (1.7) DELTA, per voice
	delta = vnum.collect { |v, i| PolyCombDelta.krPow(u1[i], u2[i], deltalfo1, deltalfo2, deltatime, deltagain, deltapow, deltalp) };


	// ══ PITCH (decoded and checked against the ensemble voice by voice: spec pitch.md) ══════════════════════════════
	// The pitch of voice V (1 .. Voices), for the oscillator and for the resonator, each from its own Pitch Set:
	//   Mapping     index m = round(Step x W(V) + Rndm x u). W = a wave over the voices (Saw: V - 1, Triangle, Sinus;
	//               Length = its cycles across the voices), u = a random 0..1 per voice, drawn again on every note (and
	//               on every tick of the oscillator's clock with "Rndm Tick"). Invert: Step x Voices - index. Q: rounded
	//               to a multiple of Q.
	//   Tonal Mode  Sequence: m + Trans + Global Trans + Key is a scale degree: 12 x its octave + the table's semitones
	//                 (+ the table's own key and transpose) + 12 x Octave + the random octave, through the Gliss low-pass.
	//               Harmonic: m is a harmonic number over 60 + Trans (semitones here) + the RESONATOR's octave and random
	//                 octave (for both sets): + 12 log2(m), held at 127; m = 0 plays the base.
	//   then        + Pitch + 12 x "8" + Fine + the played note - 60 + Global Pitch (knob, fine, bend, vibrato)
	//               + detune x a draw -1..1 per voice (the SAME draw for the voice's oscillator and resonator; drawn again
	//               on every note and, with "Detune Tick", on the oscillator clock's ticks) + LFO2 amount x LFO2 + the
	//               voice's own slow sine (Tr-Poly).
	// Clocks: each sequencer ticks every `tick` beats, counted from the synth's start (the first tick at once). The
	//   oscillator's clock redraws things (detune, Rndm, its random octave / key / transpose when their "step" is on); it
	//   never changes the table (in the ensemble its step number is stuck at 0). The resonator's clock also steps through
	//   its tables (Slots = the ensemble's Len: 1 = always the first table; 2: the two in turn; the ensemble has four
	//   tables, of which no preset reaches the last two in Sequence mode: steps 3 and 4 play the second here) and, with
	//   more than one slot, draws its random octave and key again each time the step returns to the first.
	// Random octave ("8rnd" R): 12 x |round(U(-R, R))|, one value for all voices unless "poly". Random key: round(U(-K, K))
	//   degrees. Random transpose: U(-T, T) rounded to a multiple of its Q, semitones (also added to the resonator's index).
	//   A value that is never drawn again (step off) is what the ensemble drew when it was loaded: the "Draw" controls
	//   (defaults: what the offline renders of the ensemble always give: one octave up on both sets, resonator key + 2).
	// Scale tables: rows of `tabs` below (the tables the ensemble's presets use, and a few common ones).
	//
	// PolyComb 1.7's pitch law (the older ensemble; each set on its own: Tonal Mode "Manual 1.7", "Scales 1.7" or
	// "Harmonic 1.7"; decoded from PolyComb_1.7.ens and checked against it voice by voice: spec neutral_old.md 3.8).
	// No Mapping, no sequencer. For voice V (1 .. Voices):
	//   place   W = V, or with Map Wave "Triangle" (1.7's "circular") 1 + Voices / 2 - |V - Voices / 2|;
	//           bent: Wc = Voices x (W / Voices) ^ Map Bend
	//   index   Map Step x Wc (Step -12 .. 12, hundredths; nothing is rounded)
	//   X       index + 60 + Trans + Global Trans (semitones here)
	//   Manual  12 x octave of X + the table's value for the whole part of X in its octave (the row of Scale)
	//   Scales  X + the row's offset for the pitch class of X rounded (halves to the even number): a fractional X keeps
	//           its fraction
	//   Harmonic  the index is a harmonic number over Harmonic Base: Base + 12 log2(index), below 0: Base - 12 log2|index|,
	//           0: Base; held in -127 .. 127. Trans and Global Trans are not used.
	//   then    as above: + detune + Pitch + Fine + the played note - 60 + Global Pitch + LFO 2 + the sine vibrato.
	//           Pitch Quantize (PolyComb 6): Tonal Mode + detune rounded to a multiple of it, before the rest.
	//   Detune  1.7 draws from a generator that starts from the same seed every time the ensemble is loaded and takes
	//           25 values at loading and at every note-on and note-off (voice V gets the V-th after the first; the
	//           oscillator, the resonator and the RingMod have one generator each: the same values). So a note after
	//           loading always has the same detune pattern, the next ones go on through the sequence, and the pattern
	//           changes when a note ends (measured on 1.7). Played here from a table of the first 16 draws, then again.
	//   Gate Trans  ("gate trns") the played note counted from 60 goes to Global Trans, not to the Global Pitch: the
	//           note moves the voices through the table instead of transposing them (both laws; measured on 1.7).
	//   MONO LFO "Transpose" reaches only the oscillators' X (24 x LFO), "Interval" only their Step (12 x LFO).
	//
	// PolyComb 6 / 7 (the versions between 1.7 and today's; read from their structure, spec era_bc.md 7; they cannot
	// be rendered, so this part is checked against the spec's reference script, not against Reaktor):
	//   Index Law   "PolyComb 6": the index is rounded: the oscillators' is Step x round(Wc / Repeat) ("rept": each
	//               index for that many voices), the resonators' round(Step x Wc) (their own rept is not here: no
	//               preset uses it; their Harmonic number stays Step x Wc, unrounded). "PolyComb 7": and the
	//               oscillators' place is W = V - 1. "Circular" does nothing in 6 / 7.
	//   Tonal Mode  "Scales Chords 6": PolyComb 6's sequencer. The index + Trans + Global Trans is a degree of the
	//               table of the clock's step (up to four tables, each with its key and trans; the "SC ..." rows
	//               are what its table builder makes of its chord list); a fraction is cut off. Then + the played
	//               note counted from 60 (so the voices move two semitones per key), + trans + the random
	//               transpose, through the Gliss low-pass, and after it + 12 x Octave + the random octave; the first
	//               voice can sit Seq Sub octaves lower. Its draws: random key, transpose and octave on every tick
	//               (the Step switches on) and, late in PolyComb 6, transpose and octave on every note (Seq Note Draw).
	//               "Sequence 7": today's sequencer as it is, fed with the legacy index instead of the Mapping
	//               (also PolyComb 6's sequencer switched off: with the Chromatic table it passes the index).
	//   Osc Slots   the oscillator's clock steps through the tables as the resonator's does (PolyComb 6 .. 10
	//               before "quad 24"; in today's ensemble its step is stuck at the first), and with more than one
	//               slot it draws its random octave, key and transpose again at each step back to the first.
	//               Steps 2 .. 4 share their tables with the resonators (no preset has them apart, but for one trans).
	pitchPart = {
		var gpitch, gtrans, glide;
		var oscmode, osctrans, oscpitch, oscoct8, oscfine, osclfo2, oscdet, oscdetrnd, oscdettick, oscvib, oscvibrate;
		var oscmapwave, oscstep, oscrand, oscinv, oscmaplen, oscmapq, oscrandtick;
		var oscscale, oscscalekey, oscscaletrans, oscoct, oscoctrand, oscoctstep, oscoctpoly, oscoctdraw;
		var osckeyrand, osckeystep, osctrrand, osctrq, osctrstep, oscgliss, osctick;
		var combmode, combtrans, combpitch, comboct8, combfine, comblfo2, combdet, combdetrnd, combdettick, combvib, combvibrate;
		var combmapwave, combstep, combrand, combinv, combmaplen, combmapq, combrandtick;
		var combscale, combscalekey, combscaletrans, combscale2, combscale2key, combscale2trans, combslots;
		var comboct, comboctrand, comboctstep, comboctpoly, comboctdraw, combkeyrand, combkeydraw, combgliss, combtick;
		var monoPitch, monoTrans, monoInterval;
		var ext, tabs, tab, sizes, names, glissCoef, mapping, octaves, tone, harmonic, vibs;
		var gp, oscTick, combTick, combLen, combStep, combWrap, slot2, cTab, cKey, cTr, t;
		var oscM, combM, oscOct, combOct, oscKey, oscTr, combKey, oscSeq, combSeq, oscTM, combTM;
		var detDraw, oscDetTrig, combDetTrig, oscDetAmt, combDetAmt, oscVib, combVib, oscAdd, combAdd, oscDet;
		var oscbase, combbase, oscmapbend, combmapbend, oscquant, combquant;
		var noteRel, gtr, law17, det17, draws17, events17, osc17, comb17, quant, combDet;
		var vibSin, modPitch, modComb;
		var maplaw, oscmaprept, oscslots, oscscale2trans, seqscale3, seqscale3key, seqscale3trans, seqscale4, seqscale4key, seqscale4trans;
		var oscseqsub, combseqsub, seqnotedraw;
		var legIdx, oscIdx, combIdx, oscLen, oscStep, oscWrap, oTab, oKey, oTr, oscLegSeq, combLegSeq, osc5, comb5, noteRaw, noteDrawO, noteDrawC, tab17;

		tabs = [
			["Hirajoshi", [0, 2, 3, 7, 8]], ["Kumai", [0, 2, 3, 7, 9]], ["Min Pent", [0, 3, 5, 7, 10]], ["Maj Pent", [0, 2, 4, 7, 9]],
			["Whole", [0, 2, 4, 6, 8, 10]], ["Major", [0, 2, 4, 5, 7, 9, 11]], ["Minor", [0, 2, 3, 5, 7, 8, 10]],
			["Spanish", [0, 1, 4, 5, 7, 8, 10]], ["Chromatic", (0 .. 11)],
			["Chord Major", [0, 4, 7]], ["Chord 9+5", [0, 1, 10]], ["Chord m7", [0, 3, 7, 10]], ["Chord M7", [0, 4, 7, 11]],
			["Chord m7b5", [0, 3, 6, 10]], ["User 8", [0, 2, 3, 7, 8, 0, 0, 0]],
			// PolyComb 1.7's tables, twelve values each, read by pitch class (see the 1.7 law below). "Fit ...": what its
			// Scale Fitter makes of the twelve pitch classes (class + the offset measured on the ensemble), one row per
			// list entry its presets use; its "chromatic" is Chromatic above. "Man ...": the Manual tables its presets store.
			["Fit Ionian", [0,2,2,4,4,5,7,7,9,9,11,11]],
			["Fit Aeolian", [0,2,2,3,5,5,7,7,8,10,10,12]],
			["Fit Dorian", [0,2,2,3,5,5,7,7,7,9,10,12]],
			["Fit Lydian", [0,2,2,4,4,6,6,7,9,9,11,11]],
			["Fit Maj Pent", [0,0,2,2,4,4,7,7,7,9,9,12]],
			["Fit Min Pent", [0,0,3,3,3,5,5,7,7,10,10,10]],
			["Fit Japan", [0,1,1,1,5,5,5,7,8,8,12,12]],
			["Fit Whole Tone", [0,2,2,4,4,6,6,8,8,10,10,12]],
			["Fit Dim", [0,0,3,3,3,6,6,6,9,9,9,11]],
			["Fit Octave", [0,0,0,0,0,0,0,12,12,12,12,12]],
			["Man 0 0 4 4 7 7 11 11 9 9 2 2", [0,0,4,4,7,7,11,11,9,9,2,2]],
			["Man 0 0 0 2 2 2 3 3 3 7 7 7", [0,0,0,2,2,2,3,3,3,7,7,7]],
			["Man 0 0 0 0 3 3 3 3 7 7 7 7", [0,0,0,0,3,3,3,3,7,7,7,7]],
			["Man 0 0 0 0 0 0 0 0 0 0 0 0", [0,0,0,0,0,0,0,0,0,0,0,0]],
			["Man 0 0 2 2 3 3 5 5 7 7 11 11", [0,0,2,2,3,3,5,5,7,7,11,11]],
			["Man 0 3 3 7 7 12 12 3 3 7 7 0", [0,3,3,7,7,12,12,3,3,7,7,0]],
			["Man 0 0 3 3 5 5 8 8 10 10 12 12", [0,0,3,3,5,5,8,8,10,10,12,12]],
			["Man 0 0 8 1 5 5 7 7 10 10 4 8", [0,0,8,1,5,5,7,7,10,10,4,8]],
			["Man 0 0 2 2 3 3 7 7 9 9 12 12", [0,0,2,2,3,3,7,7,9,9,12,12]],
			["Man 0 0 4 4 7 7 10 10 12 12 0 0", [0,0,4,4,7,7,10,10,12,12,0,0]],
			["Man 0 0 2 2 3 3 6 6 7 7 11 11", [0,0,2,2,3,3,6,6,7,7,11,11]],
			["Man 0 0 0 4 4 4 7 7 7 11 11 11", [0,0,0,4,4,4,7,7,7,11,11,11]],
			["Man 0 0 0 0 4 4 4 4 7 7 7 7", [0,0,0,0,4,4,4,4,7,7,7,7]],
			["Man 0 0 4 4 7 7 10 10 8 8 5 5", [0,0,4,4,7,7,10,10,8,8,5,5]],
			["Man 0 0 2 3 3 6 6 7 7 9 10 10", [0,0,2,3,3,6,6,7,7,9,10,10]],
			["Man 0 2 3 3 6 6 7 7 9 10 10 12", [0,2,3,3,6,6,7,7,9,10,10,12]],
			["Man 0 3 7 10 2 5 7 10 3 7 10 2", [0,3,7,10,2,5,7,10,3,7,10,2]],
			["Man 0 12 0 12 0 12 0 12 0 12 0 12", [0,12,0,12,0,12,0,12,0,12,0,12]],
			["Man 0 2 3 7 10 12 2 5 7 7 10 10", [0,2,3,7,10,12,2,5,7,7,10,10]],
			["Man 0 0 3 3 7 7 10 10 8 8 5 5", [0,0,3,3,7,7,10,10,8,8,5,5]],
			["Man 0 0 3 3 7 7 8 8 10 10 12 12", [0,0,3,3,7,7,8,8,10,10,12,12]],
			["Man 0 0 4 4 7 7 12 12 7 7 4 4", [0,0,4,4,7,7,12,12,7,7,4,4]],
			["Man 0 0 1 1 5 5 7 7 10 10 4 4", [0,0,1,1,5,5,7,7,10,10,4,4]],
			// chords and a user table of PolyComb 7 .. 10 that the presets with several oscillator slots play
			["Chord Minor", [0, 3, 7]], ["Chord Sus2", [0, 2, 7]], ["Chord 7", [0, 4, 7, 10]], ["User 8 b", [0, 1, 3, 5, 7, 10, 12, 12]],
			// PolyComb 6's Scales&Chords: what its table builder makes of a list entry (the row moved up 4 semitones and
			// sorted from 0; a row without the moved fifth gets its first note again an octave up: spec era_bc.md 7.4)
			["SC Min7", [2, 4, 7, 11]], ["SC Maj7", [3, 4, 8, 11]], ["SC Min6", [1, 4, 7, 11]], ["SC Maj9", [3, 4, 6, 8, 11]],
			["SC Whole Tone", [0, 2, 4, 6, 8, 10, 12]], ["SC Sus2", [4, 6, 11]], ["SC Maj Min7", [4, 6, 7, 11]],
			// Microtuning with 8 steps to the octave (a Tone slot's fourth type; root 0)
			["Micro 8", [0, 1.5, 3, 4.5, 6, 7.5, 9, 10.5]],
			// the two tables the user edits (the Box's Pitch tab): these rows are only what they hold until \ext arrives
			["User A", [0, 2, 4, 5, 7, 9, 11]], ["User B", [0, 3, 7]]
		];
		names = tabs.collect { |t| t[0] }.join(":");       // must be the option list of the three Scale dropdowns below
		sizes = tabs.collect { |t| t[1].size };
		tab = LocalBuf.newFrom(tabs.collect { |t| t[1] ++ (0 ! (12 - t[1].size)) }.flat);
		// \ext, one array (the SynthDef is at sclang's limit of control names): [0] Incoming Pitches 0 off, 1 the oscillators,
		//   2 the resonators, 3 both; [1] User A's size, [2..13] its notes; [14] User B's size, [15..26] its notes;
		//   [27..50] the incoming pitch of each voice. Its defaults leave everything as it was.
		ext = \ext.kr([0, 7, 0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0, 3, 0, 3, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0] ++ (60 ! nv));
		12.do { |i|
			BufWr.kr(ext[2 + i], tab, ((tabs.size - 2) * 12) + i);
			BufWr.kr(ext[15 + i], tab, ((tabs.size - 1) * 12) + i);
		};
		sizes = sizes.drop(-2) ++ [ext[1].round.clip(1, 12), ext[14].round.clip(1, 12)];

		// Global Pitch
		gpitch = f.(\gpitch, -15, -24, 24);            // Global Pitch "Pitch": semitones on both pitch sets
		gtrans = f.(\gtrans, 0, -12, 12);              // Global Pitch "Trans": scale degrees on both sets (Sequence mode only)
		glide = f.(\glide, 0.0017, 0.0005, 0.2);       // seconds: time constant of the played note's glide (the ensemble's Glide knob P: 1 / (2 pi 8.1758 x 2^(P / 12)))
		// Oscillator Pitch Set
		oscmode = OceanodeParameterDropdown.kr(\oscmode, 0, 1, "Sequence:Harmonic:Manual 1.7:Scales 1.7:Harmonic 1.7:Scales Chords 6:Sequence 7").asArray[0];   // Tonal Mode; from the third on: the older ensembles' pitch laws for this set (1.7; PolyComb 6's Scales&Chords sequencer; PolyComb 7's Sequence)
		osctrans = f.(\osctrans, -5, -24, 24);         // "trans": scale degrees in Sequence mode, semitones in Harmonic mode
		oscpitch = f.(\oscpitch, 0, -12, 12);          // "Pitch": semitones
		oscoct8 = f.(\oscoct8, 0, -8, 8);              // "8": octaves
		oscfine = f.(\oscfine, 0, -1, 1);              // semitones
		osclfo2 = f.(\osclfo2, 0, -64, 64);            // semitones x LFO2
		oscdet = f.(\oscdet, 0.16, 0, 1);              // "det": each voice a random -1..1 times this, semitones
		oscdetrnd = f.(\oscdetrnd, 0, 0, 24);          // "rndm": the same draw, wide (added to det)
		oscdettick = OceanodeParameterDropdown.kr(\oscdettick, 1, 1, "Off:On").asArray[0];   // the detune is drawn again on every tick of the oscillator's clock
		oscvib = f.(\oscvib, 0.14, 0, 2);              // Tr-Poly: each voice's own slow pitch sine, semitones
		oscvibrate = f.(\oscvibrate, 1.375, 0, 20);    //   each voice at a random rate up to this, Hz
		oscmapwave = OceanodeParameterDropdown.kr(\oscmapwave, 0, 1, "Saw:Triangle:Sinus").asArray[0];   // Mapping: the wave over the voices
		oscstep = f.(\oscstep, 0, -12, 12);            // Mapping "Step": index steps per wave unit (Saw, 1: voice V plays index V - 1); below 0: only in the 1.7 law
		oscrand = f.(\oscrand, 23, 0, 127);            // Mapping "Rndm": each voice a random 0 .. this added to its index
		oscinv = OceanodeParameterDropdown.kr(\oscinv, 0, 1, "Off:On").asArray[0];           // Mapping "Invert": Step x Voices - index
		oscmaplen = f.(\oscmaplen, 1, 0.1, 16);        // Mapping "Length": cycles of the wave across the voices
		oscmapq = f.(\oscmapq, 0, 0, 12);              // Mapping "Q": the index rounded to a multiple of this (0: off)
		oscrandtick = OceanodeParameterDropdown.kr(\oscrandtick, 0, 1, "Off:On").asArray[0]; // Rndm is drawn again on every tick of the oscillator's clock
		// Sequence OSC
		oscscale = OceanodeParameterDropdown.kr(\oscscale, 0, 1, "Hirajoshi:Kumai:Min Pent:Maj Pent:Whole:Major:Minor:Spanish:Chromatic:Chord Major:Chord 9+5:Chord m7:Chord M7:Chord m7b5:User 8:Fit Ionian:Fit Aeolian:Fit Dorian:Fit Lydian:Fit Maj Pent:Fit Min Pent:Fit Japan:Fit Whole Tone:Fit Dim:Fit Octave:Man 0 0 4 4 7 7 11 11 9 9 2 2:Man 0 0 0 2 2 2 3 3 3 7 7 7:Man 0 0 0 0 3 3 3 3 7 7 7 7:Man 0 0 0 0 0 0 0 0 0 0 0 0:Man 0 0 2 2 3 3 5 5 7 7 11 11:Man 0 3 3 7 7 12 12 3 3 7 7 0:Man 0 0 3 3 5 5 8 8 10 10 12 12:Man 0 0 8 1 5 5 7 7 10 10 4 8:Man 0 0 2 2 3 3 7 7 9 9 12 12:Man 0 0 4 4 7 7 10 10 12 12 0 0:Man 0 0 2 2 3 3 6 6 7 7 11 11:Man 0 0 0 4 4 4 7 7 7 11 11 11:Man 0 0 0 0 4 4 4 4 7 7 7 7:Man 0 0 4 4 7 7 10 10 8 8 5 5:Man 0 0 2 3 3 6 6 7 7 9 10 10:Man 0 2 3 3 6 6 7 7 9 10 10 12:Man 0 3 7 10 2 5 7 10 3 7 10 2:Man 0 12 0 12 0 12 0 12 0 12 0 12:Man 0 2 3 7 10 12 2 5 7 7 10 10:Man 0 0 3 3 7 7 10 10 8 8 5 5:Man 0 0 3 3 7 7 8 8 10 10 12 12:Man 0 0 4 4 7 7 12 12 7 7 4 4:Man 0 0 1 1 5 5 7 7 10 10 4 4:Chord Minor:Chord Sus2:Chord 7:User 8 b:SC Min7:SC Maj7:SC Min6:SC Maj9:SC Whole Tone:SC Sus2:SC Maj Min7:Micro 8:User A:User B").asArray[0];
		oscscalekey = f.(\oscscalekey, 0, -12, 12);    // the table's "key": degrees added to the index
		oscscaletrans = f.(\oscscaletrans, 0, -12, 12);   // the table's "trans": semitones
		oscoct = f.(\oscoct, 3, 0, 8);                 // Sequence "octave": x 12 semitones
		oscoctrand = f.(\oscoctrand, 2, 0, 4);         // "8rnd": random octave 0 .. this (2: none 1/4, one 1/2, two 1/4), one for all voices
		oscoctstep = OceanodeParameterDropdown.kr(\oscoctstep, 0, 1, "Off:On").asArray[0];   // the random octave is drawn again on every tick (off: never, it stays at Octave Draw)
		oscoctpoly = OceanodeParameterDropdown.kr(\oscoctpoly, 0, 1, "Off:On").asArray[0];   // every voice draws its own random octave
		oscoctdraw = f.(\oscoctdraw, 1, 0, 4);         // the random octave before its first draw (what the ensemble drew when it was loaded)
		osckeyrand = f.(\osckeyrand, 0, 0, 12);        // Key "rndm": a random whole number of degrees -K .. K for all voices
		osckeystep = OceanodeParameterDropdown.kr(\osckeystep, 0, 1, "Off:On").asArray[0];   // the random key is drawn on every tick (off: it stays 0)
		osctrrand = f.(\osctrrand, 0, 0, 12);          // Transpose "rndm": random semitones -T .. T for all voices, rounded to Q
		osctrq = f.(\osctrq, 3, 0, 12);                //   its quantum
		osctrstep = OceanodeParameterDropdown.kr(\osctrstep, 1, 1, "Off:On").asArray[0];     // the random transpose is drawn on every tick (off: it stays 0)
		oscgliss = f.(\oscgliss, 0.126, 0.0001, 8);    // "gliss": the Sequence pitch through a low-pass at 1 / gliss Hz
		osctick = f.(\osctick, 16, 0.04, 16);          // beats per tick of the oscillator's clock (the ensemble: round(3 x 2^mult / div) / 24)
		oscmapbend = f.(\oscmapbend, 1, 1, 6);         // 1.7 law: "bend", the power the voices' places are raised to (1: evenly spaced)
		oscbase = f.(\oscbase, 60, 0, 127);            // 1.7 law, Harmonic: the pitch of harmonic 1
		oscquant = f.(\oscquant, 0, 0, 12);            // Pitch Quantize: Tonal Mode + detune rounded to a multiple of this, semitones (0: off)
		// Resonator Pitch Set
		combmode = OceanodeParameterDropdown.kr(\combmode, 0, 1, "Sequence:Harmonic:Manual 1.7:Scales 1.7:Harmonic 1.7:Scales Chords 6:Sequence 7").asArray[0];
		combtrans = f.(\combtrans, -5, -24, 24);
		combpitch = f.(\combpitch, 0, -12, 12);
		comboct8 = f.(\comboct8, 0, -8, 8);
		combfine = f.(\combfine, 0, -1, 1);
		comblfo2 = f.(\comblfo2, 0, -64, 64);
		combdet = f.(\combdet, 0.14, 0, 1);
		combdetrnd = f.(\combdetrnd, 0, 0, 48);
		combdettick = OceanodeParameterDropdown.kr(\combdettick, 1, 1, "Off:On").asArray[0];
		combvib = f.(\combvib, 0.12, 0, 2);
		combvibrate = f.(\combvibrate, 1.5625, 0, 20);
		combmapwave = OceanodeParameterDropdown.kr(\combmapwave, 0, 1, "Saw:Triangle:Sinus").asArray[0];
		combstep = f.(\combstep, 0, -12, 12);
		combrand = f.(\combrand, 23, 0, 127);
		combinv = OceanodeParameterDropdown.kr(\combinv, 0, 1, "Off:On").asArray[0];
		combmaplen = f.(\combmaplen, 1, 0.1, 16);
		combmapq = f.(\combmapq, 0, 0, 12);
		combrandtick = OceanodeParameterDropdown.kr(\combrandtick, 0, 1, "Off:On").asArray[0];
		// Sequence RESO
		combscale = OceanodeParameterDropdown.kr(\combscale, 0, 1, "Hirajoshi:Kumai:Min Pent:Maj Pent:Whole:Major:Minor:Spanish:Chromatic:Chord Major:Chord 9+5:Chord m7:Chord M7:Chord m7b5:User 8:Fit Ionian:Fit Aeolian:Fit Dorian:Fit Lydian:Fit Maj Pent:Fit Min Pent:Fit Japan:Fit Whole Tone:Fit Dim:Fit Octave:Man 0 0 4 4 7 7 11 11 9 9 2 2:Man 0 0 0 2 2 2 3 3 3 7 7 7:Man 0 0 0 0 3 3 3 3 7 7 7 7:Man 0 0 0 0 0 0 0 0 0 0 0 0:Man 0 0 2 2 3 3 5 5 7 7 11 11:Man 0 3 3 7 7 12 12 3 3 7 7 0:Man 0 0 3 3 5 5 8 8 10 10 12 12:Man 0 0 8 1 5 5 7 7 10 10 4 8:Man 0 0 2 2 3 3 7 7 9 9 12 12:Man 0 0 4 4 7 7 10 10 12 12 0 0:Man 0 0 2 2 3 3 6 6 7 7 11 11:Man 0 0 0 4 4 4 7 7 7 11 11 11:Man 0 0 0 0 4 4 4 4 7 7 7 7:Man 0 0 4 4 7 7 10 10 8 8 5 5:Man 0 0 2 3 3 6 6 7 7 9 10 10:Man 0 2 3 3 6 6 7 7 9 10 10 12:Man 0 3 7 10 2 5 7 10 3 7 10 2:Man 0 12 0 12 0 12 0 12 0 12 0 12:Man 0 2 3 7 10 12 2 5 7 7 10 10:Man 0 0 3 3 7 7 10 10 8 8 5 5:Man 0 0 3 3 7 7 8 8 10 10 12 12:Man 0 0 4 4 7 7 12 12 7 7 4 4:Man 0 0 1 1 5 5 7 7 10 10 4 4:Chord Minor:Chord Sus2:Chord 7:User 8 b:SC Min7:SC Maj7:SC Min6:SC Maj9:SC Whole Tone:SC Sus2:SC Maj Min7:Micro 8:User A:User B").asArray[0];
		combscalekey = f.(\combscalekey, 0, -12, 12);
		combscaletrans = f.(\combscaletrans, 0, -12, 12);
		combscale2 = OceanodeParameterDropdown.kr(\combscale2, 12, 1, "Hirajoshi:Kumai:Min Pent:Maj Pent:Whole:Major:Minor:Spanish:Chromatic:Chord Major:Chord 9+5:Chord m7:Chord M7:Chord m7b5:User 8:Fit Ionian:Fit Aeolian:Fit Dorian:Fit Lydian:Fit Maj Pent:Fit Min Pent:Fit Japan:Fit Whole Tone:Fit Dim:Fit Octave:Man 0 0 4 4 7 7 11 11 9 9 2 2:Man 0 0 0 2 2 2 3 3 3 7 7 7:Man 0 0 0 0 3 3 3 3 7 7 7 7:Man 0 0 0 0 0 0 0 0 0 0 0 0:Man 0 0 2 2 3 3 5 5 7 7 11 11:Man 0 3 3 7 7 12 12 3 3 7 7 0:Man 0 0 3 3 5 5 8 8 10 10 12 12:Man 0 0 8 1 5 5 7 7 10 10 4 8:Man 0 0 2 2 3 3 7 7 9 9 12 12:Man 0 0 4 4 7 7 10 10 12 12 0 0:Man 0 0 2 2 3 3 6 6 7 7 11 11:Man 0 0 0 4 4 4 7 7 7 11 11 11:Man 0 0 0 0 4 4 4 4 7 7 7 7:Man 0 0 4 4 7 7 10 10 8 8 5 5:Man 0 0 2 3 3 6 6 7 7 9 10 10:Man 0 2 3 3 6 6 7 7 9 10 10 12:Man 0 3 7 10 2 5 7 10 3 7 10 2:Man 0 12 0 12 0 12 0 12 0 12 0 12:Man 0 2 3 7 10 12 2 5 7 7 10 10:Man 0 0 3 3 7 7 10 10 8 8 5 5:Man 0 0 3 3 7 7 8 8 10 10 12 12:Man 0 0 4 4 7 7 12 12 7 7 4 4:Man 0 0 1 1 5 5 7 7 10 10 4 4:Chord Minor:Chord Sus2:Chord 7:User 8 b:SC Min7:SC Maj7:SC Min6:SC Maj9:SC Whole Tone:SC Sus2:SC Maj Min7:Micro 8:User A:User B").asArray[0];
		combscale2key = f.(\combscale2key, 0, -12, 12);
		combscale2trans = f.(\combscale2trans, -1, -12, 12);
		combslots = f.(\combslots, 1, 1, 4);           // "Len": steps of the resonator's clock, each with its own table (Comb Scale, Comb Scale 2, Seq Scale 3, Seq Scale 4)
		comboct = f.(\comboct, 3, 0, 8);               // also the base octave of both sets in Harmonic mode
		comboctrand = f.(\comboctrand, 2, 0, 4);
		comboctstep = OceanodeParameterDropdown.kr(\comboctstep, 0, 1, "Off:On").asArray[0];  // drawn again on every tick (off: when the step returns to the first, with more than one slot; else never)
		comboctpoly = OceanodeParameterDropdown.kr(\comboctpoly, 0, 1, "Off:On").asArray[0];
		comboctdraw = f.(\comboctdraw, 1, 0, 4);
		combkeyrand = f.(\combkeyrand, 3, 0, 12);      // drawn when the step returns to the first, with more than one slot; else never
		combkeydraw = f.(\combkeydraw, 2, -12, 12);    // the random key before its first draw (what the ensemble drew when it was loaded)
		combgliss = f.(\combgliss, 0.0631, 0.0001, 8);
		combtick = f.(\combtick, 16, 0.04, 16);        // beats per tick of the resonator's clock
		combmapbend = f.(\combmapbend, 1, 1, 6);
		combbase = f.(\combbase, 60, 0, 127);
		combquant = f.(\combquant, 0, 0, 12);
		gatetrns = OceanodeParameterDropdown.kr(\gatetrns, 0, 1, "Off:On").asArray[0];   // "gate trns": the played note moves Global Trans instead of the Global Pitch
		// PolyComb 6 .. 10 (see "PolyComb 6 / 7" at the head of this block): the legacy index, the oscillators' slots, the sequencers' older habits
		// (a SynthDef holds 255 named controls at most and this one is at 254: hence the shared tables below)
		maplaw = OceanodeParameterDropdown.kr(\maplaw, 0, 1, "1.7:PolyComb 6:PolyComb 7").asArray[0];   // the legacy Tonal Modes' index. 1.7: Step x place. PolyComb 6: the place rounded (oscillators Step x round(place / Repeat), resonators round(Step x place)). PolyComb 7: and the oscillators' voices count from 0
		oscmaprept = f.(\oscmaprept, 1, 1, 6);         // "rept" of the oscillators' PolyComb 6 / 7 index: each index for this many voices
		oscslots = f.(\oscslots, 1, 1, 4);             // "Len" of the oscillator's clock: steps through the tables (1: always Osc Scale, as today's ensemble, whose oscillator clock is stuck there). Its steps 2 .. 4 play the resonators' Scale 2 (with its key; trans: Osc Scale 2 Trans) and Seq Scale 3 / 4
		oscscale2trans = f.(\oscscale2trans, 0, -12, 12);
		seqscale3 = OceanodeParameterDropdown.kr(\seqscale3, 12, 1, "Hirajoshi:Kumai:Min Pent:Maj Pent:Whole:Major:Minor:Spanish:Chromatic:Chord Major:Chord 9+5:Chord m7:Chord M7:Chord m7b5:User 8:Fit Ionian:Fit Aeolian:Fit Dorian:Fit Lydian:Fit Maj Pent:Fit Min Pent:Fit Japan:Fit Whole Tone:Fit Dim:Fit Octave:Man 0 0 4 4 7 7 11 11 9 9 2 2:Man 0 0 0 2 2 2 3 3 3 7 7 7:Man 0 0 0 0 3 3 3 3 7 7 7 7:Man 0 0 0 0 0 0 0 0 0 0 0 0:Man 0 0 2 2 3 3 5 5 7 7 11 11:Man 0 3 3 7 7 12 12 3 3 7 7 0:Man 0 0 3 3 5 5 8 8 10 10 12 12:Man 0 0 8 1 5 5 7 7 10 10 4 8:Man 0 0 2 2 3 3 7 7 9 9 12 12:Man 0 0 4 4 7 7 10 10 12 12 0 0:Man 0 0 2 2 3 3 6 6 7 7 11 11:Man 0 0 0 4 4 4 7 7 7 11 11 11:Man 0 0 0 0 4 4 4 4 7 7 7 7:Man 0 0 4 4 7 7 10 10 8 8 5 5:Man 0 0 2 3 3 6 6 7 7 9 10 10:Man 0 2 3 3 6 6 7 7 9 10 10 12:Man 0 3 7 10 2 5 7 10 3 7 10 2:Man 0 12 0 12 0 12 0 12 0 12 0 12:Man 0 2 3 7 10 12 2 5 7 7 10 10:Man 0 0 3 3 7 7 10 10 8 8 5 5:Man 0 0 3 3 7 7 8 8 10 10 12 12:Man 0 0 4 4 7 7 12 12 7 7 4 4:Man 0 0 1 1 5 5 7 7 10 10 4 4:Chord Minor:Chord Sus2:Chord 7:User 8 b:SC Min7:SC Maj7:SC Min6:SC Maj9:SC Whole Tone:SC Sus2:SC Maj Min7:Micro 8:User A:User B").asArray[0];      // the table of both clocks' step 3 (and 4, below)
		seqscale3key = f.(\seqscale3key, 0, -12, 12);
		seqscale3trans = f.(\seqscale3trans, 0, -12, 12);
		seqscale4 = OceanodeParameterDropdown.kr(\seqscale4, 12, 1, "Hirajoshi:Kumai:Min Pent:Maj Pent:Whole:Major:Minor:Spanish:Chromatic:Chord Major:Chord 9+5:Chord m7:Chord M7:Chord m7b5:User 8:Fit Ionian:Fit Aeolian:Fit Dorian:Fit Lydian:Fit Maj Pent:Fit Min Pent:Fit Japan:Fit Whole Tone:Fit Dim:Fit Octave:Man 0 0 4 4 7 7 11 11 9 9 2 2:Man 0 0 0 2 2 2 3 3 3 7 7 7:Man 0 0 0 0 3 3 3 3 7 7 7 7:Man 0 0 0 0 0 0 0 0 0 0 0 0:Man 0 0 2 2 3 3 5 5 7 7 11 11:Man 0 3 3 7 7 12 12 3 3 7 7 0:Man 0 0 3 3 5 5 8 8 10 10 12 12:Man 0 0 8 1 5 5 7 7 10 10 4 8:Man 0 0 2 2 3 3 7 7 9 9 12 12:Man 0 0 4 4 7 7 10 10 12 12 0 0:Man 0 0 2 2 3 3 6 6 7 7 11 11:Man 0 0 0 4 4 4 7 7 7 11 11 11:Man 0 0 0 0 4 4 4 4 7 7 7 7:Man 0 0 4 4 7 7 10 10 8 8 5 5:Man 0 0 2 3 3 6 6 7 7 9 10 10:Man 0 2 3 3 6 6 7 7 9 10 10 12:Man 0 3 7 10 2 5 7 10 3 7 10 2:Man 0 12 0 12 0 12 0 12 0 12 0 12:Man 0 2 3 7 10 12 2 5 7 7 10 10:Man 0 0 3 3 7 7 10 10 8 8 5 5:Man 0 0 3 3 7 7 8 8 10 10 12 12:Man 0 0 4 4 7 7 12 12 7 7 4 4:Man 0 0 1 1 5 5 7 7 10 10 4 4:Chord Minor:Chord Sus2:Chord 7:User 8 b:SC Min7:SC Maj7:SC Min6:SC Maj9:SC Whole Tone:SC Sus2:SC Maj Min7:Micro 8:User A:User B").asArray[0];
		seqscale4key = f.(\seqscale4key, 0, -12, 12);
		seqscale4trans = f.(\seqscale4trans, 0, -12, 12);
		oscseqsub = f.(\oscseqsub, 0, 0, 4);           // Sequence "sub": the first voice this many octaves lower
		combseqsub = f.(\combseqsub, 0, 0, 4);
		seqnotedraw = OceanodeParameterDropdown.kr(\seqnotedraw, 0, 1, "Off:Oscillator:Both").asArray[0];   // the sequencers' random octave (and the oscillators' random transpose) drawn again on every note (PolyComb 6, late)

		if(names != "Hirajoshi:Kumai:Min Pent:Maj Pent:Whole:Major:Minor:Spanish:Chromatic:Chord Major:Chord 9+5:Chord m7:Chord M7:Chord m7b5:User 8:Fit Ionian:Fit Aeolian:Fit Dorian:Fit Lydian:Fit Maj Pent:Fit Min Pent:Fit Japan:Fit Whole Tone:Fit Dim:Fit Octave:Man 0 0 4 4 7 7 11 11 9 9 2 2:Man 0 0 0 2 2 2 3 3 3 7 7 7:Man 0 0 0 0 3 3 3 3 7 7 7 7:Man 0 0 0 0 0 0 0 0 0 0 0 0:Man 0 0 2 2 3 3 5 5 7 7 11 11:Man 0 3 3 7 7 12 12 3 3 7 7 0:Man 0 0 3 3 5 5 8 8 10 10 12 12:Man 0 0 8 1 5 5 7 7 10 10 4 8:Man 0 0 2 2 3 3 7 7 9 9 12 12:Man 0 0 4 4 7 7 10 10 12 12 0 0:Man 0 0 2 2 3 3 6 6 7 7 11 11:Man 0 0 0 4 4 4 7 7 7 11 11 11:Man 0 0 0 0 4 4 4 4 7 7 7 7:Man 0 0 4 4 7 7 10 10 8 8 5 5:Man 0 0 2 3 3 6 6 7 7 9 10 10:Man 0 2 3 3 6 6 7 7 9 10 10 12:Man 0 3 7 10 2 5 7 10 3 7 10 2:Man 0 12 0 12 0 12 0 12 0 12 0 12:Man 0 2 3 7 10 12 2 5 7 7 10 10:Man 0 0 3 3 7 7 10 10 8 8 5 5:Man 0 0 3 3 7 7 8 8 10 10 12 12:Man 0 0 4 4 7 7 12 12 7 7 4 4:Man 0 0 1 1 5 5 7 7 10 10 4 4:Chord Minor:Chord Sus2:Chord 7:User 8 b:SC Min7:SC Maj7:SC Min6:SC Maj9:SC Whole Tone:SC Sus2:SC Maj Min7:Micro 8:User A:User B") {
			Error("PolycombBetaBox: the Scale dropdowns do not list the rows of tabs").throw
		};

		// from the MODULATORS block (Mono LFO 1 / 2 "send to" pitch destinations; 0..1 x amount x the factor):
		monoPitch = monoPitchSt;        // semitones, "pitch" (autopitch + autopitch2): added to the Global Pitch
		monoTrans = monoTransDeg;       // scale degrees, "trans" (autotrans + autotrans2): added to Global Trans; the oscillator's index gets it twice
		monoInterval = monoIntervalSt;  // "interval" (autointerval + autointerv2): added to the Mapping Step of both sets

		// ── the played note and the Global Pitch (the note counted from 60) ──
		noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
		gp = (noteRel * (1 - gatetrns))
			+ transpose + mOne.(\mpitch) + gpitch + monoPitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24)
			+ (vibaV[0] * (vibSin = SinOsc.kr(0.0625 + (15.9375 * vibf))));
		// per-voice modulation of Pitch and Vib A: what a voice has beyond the first voice's (which is in gp), and of Comb Pitch
		modPitch = vnum.collect { |v, i| if(i == 0) { 0 } { (mPitch[i] - mPitch[0]) + ((vibaV[i] - vibaV[0]) * vibSin) } };
		modComb = vnum.collect { |v, i| if(i == 0) { 0 } { mComb[i] - mComb[0] } };
		gtr = gtrans + (noteRel * gatetrns);            // Global Trans (Gate Trans: with the played note)

		// ── the two clocks ──
		oscTick = Impulse.kr(bps / osctick.max(0.04));
		combTick = Impulse.kr(bps / combtick.max(0.04));
		combLen = combslots.round.clip(1, 4);
		combStep = (PulseCount.kr(combTick) - 1).max(0) % combLen;
		combWrap = (combStep < 0.5) * (combLen > 1.5);          // the step back at the first of several
		oscLen = oscslots.round.clip(1, 4);
		oscStep = (PulseCount.kr(oscTick) - 1).max(0) % oscLen;
		oscWrap = (oscStep < 0.5) * (oscLen > 1.5);
		// the Tonal Modes that feed the sequencer with the legacy index (5 Scales&Chords 6, 6 Sequence 7)
		oscLegSeq = oscmode > 4.5; combLegSeq = combmode > 4.5;
		osc5 = InRange.kr(oscmode, 4.5, 5.5); comb5 = InRange.kr(combmode, 4.5, 5.5);
		noteRaw = pitch - 60;
		noteDrawO = redraw * (seqnotedraw > 0.5); noteDrawC = redraw * (seqnotedraw > 1.5);

		// ── the legacy index of every voice (1.7, 6, 7): [1.7's own, the one Index Law picks] ──
		legIdx = { |osc, wave, step, bend, rept|
			var circ = InRange.kr(wave, 0.5, 1.5);            // Map Wave "Triangle": 1.7's "circular"
			var half = nvoices * 0.5, r = rept.max(1);
			var rounded = maplaw > 0.5, from0 = if(osc) { maplaw > 1.5 } { 0 };
			vnum.collect { |v|
				var w = Select.kr(circ, [DC.kr(v), (1 + half) - (v - half).abs]);
				var plain = step * nvoices * (w / nvoices).pow(bend);
				var wc = nvoices * ((w - from0) / nvoices).pow(bend);
				var q = if(osc) { step * (wc / r).round } { ((step * wc) / r).round };
				[plain, Select.kr(rounded, [plain, q])]
			}
		};
		oscIdx = legIdx.(true, oscmapwave, oscstep + monoInterval, oscmapbend, oscmaprept);
		combIdx = legIdx.(false, combmapwave, combstep, combmapbend, 1);

		// ── Mapping: voice -> index ──
		mapping = { |reso, wave, step, rnd, inv, len, q, trig|
			var st = (step + monoInterval).max(0), l = len.max(0.1);
			var k = nvoices / (2 * l), half = nvoices * 0.5, pd = st * nvoices;
			vnum.collect { |v|
				var p = (((v - 1) / nvoices) * l).frac;
				var saw = (2 * p) - 1;
				var sel = Select.kr(wave, [saw, saw.abs, (2pi * p).sin * 0.5]);
				var w = if(reso) { ((sel * k) + half).round } { ((sel + 1) * k).round };
				var x = (TRand.kr(0, 1, trig) * rnd) + (w * st);
				(Select.kr(inv, [x, pd - x]) % 128).round.round(q)
			}
		};
		oscM = mapping.(false, oscmapwave, oscstep, oscrand, oscinv, oscmaplen, oscmapq, redraw + (oscTick * oscrandtick));
		combM = mapping.(true, combmapwave, combstep, combrand, combinv, combmaplen, combmapq, redraw + (oscTick * combrandtick));

		// ── the sequencers' random octave, key and transpose ──
		// 12 x (octave + random octave) per voice; before the first draw the random octave is `frozen`
		octaves = { |oct, rnd, trig, poly, frozen|
			var has = SetResetFF.kr(trig, 0);
			var draw = { TRand.kr(rnd.neg, rnd, trig).round.abs };
			var common = Select.kr(has, [frozen, draw.value]);
			var own = poly * has, base = 12 * oct;
			vnum.collect { (12 * Select.kr(own, [common, draw.value])) + base }
		};
		// (the oscillator's clock with more than one slot draws at the step back to the first, as the resonator's;
		// Scales&Chords 6 draws the resonators' random key on every tick; Seq Note Draw: on every note too)
		oscOct = octaves.(oscoct, oscoctrand, (oscTick * (oscoctstep + oscWrap).min(1)) + noteDrawO, oscoctpoly, oscoctdraw);
		combOct = octaves.(comboct, comboctrand, (combTick * (comboctstep + combWrap).min(1)) + noteDrawC, comboctpoly, comboctdraw);
		t = oscTick * (osckeystep + oscWrap).min(1);
		oscKey = TRand.kr(osckeyrand.neg, osckeyrand, t).round * SetResetFF.kr(t, 0);
		t = (oscTick * (osctrstep + oscWrap).min(1)) + noteDrawO;
		oscTr = TRand.kr(osctrrand.neg, osctrrand, t).round(osctrq) * SetResetFF.kr(t, 0);
		t = combTick * (combWrap + comb5).min(1);
		combKey = Select.kr(SetResetFF.kr(t, 0), [combkeydraw, TRand.kr(combkeyrand.neg, combkeyrand, t).round]);

		// ── Tonal Mode ──
		glissCoef = { |gliss| exp(-2pi / (gliss.max(0.0001) * ControlRate.ir)) * (1 - first) };
		// Sequence: index + add = scale degree in the table at `base` of `n` notes; + octs + post semitones; the Gliss low-pass
		// `late` (Scales&Chords 6): the octaves are added after the low-pass; `sub`: the first voice that many octaves lower
		tone = { |m, add, base, n, octs, post, coef, late, sub|
			m.collect { |mi, i|
				var x = mi + add;
				var o = (x / n).floor;
				var oc = if(i == 0) { octs[i] - (12 * sub) } { octs[i] };
				OnePole.kr((12 * o) + Index.kr(tab, base + (x - (n * o))) + (oc * (1 - late)) + post, coef) + (oc * late)
			}
		};
		// Harmonic: harmonic number m over the base p0 (60 + trans + the resonator's octaves)
		harmonic = { |m, trans|
			var base = 60 + trans;
			m.collect { |mi, i|
				var p0 = combOct[i] + base;
				Select.kr(mi > 0, [p0, (p0 + (12 * mi.max(1).log2)).clip(-127, 127)])
			}
		};
		oTab = Select.kr(oscStep, [oscscale, combscale2, seqscale3, seqscale4]);
		oKey = Select.kr(oscStep, [oscscalekey, combscale2key, seqscale3key, seqscale4key]);
		oTr = Select.kr(oscStep, [oscscaletrans, oscscale2trans, seqscale3trans, seqscale4trans]);
		cTab = Select.kr(combStep, [combscale, combscale2, seqscale3, seqscale4]);
		cKey = Select.kr(combStep, [combscalekey, combscale2key, seqscale3key, seqscale4key]);
		cTr = Select.kr(combStep, [combscaletrans, combscale2trans, seqscale3trans, seqscale4trans]);
		// (the legacy sequencer modes: the index is the legacy law's, a fraction is cut off by the table (a hair added:
		// a whole index stays whole in single precision, as in the 1.7 law's Manual tables); the MONO LFO's "Transpose"
		// reaches the oscillators once and the resonators not at all, as in the 1.7 law)
		oscSeq = tone.(oscM.collect { |m, i| Select.kr(oscLegSeq, [m, oscIdx[i][1]]) },
			oscKey + osctrans + gtr + (monoTrans * (2 - oscLegSeq)) + oKey + (0.0001 * oscLegSeq), oTab * 12, Select.kr(oTab, sizes),
			oscOct, oTr + oscTr + (noteRaw * osc5), glissCoef.(oscgliss), osc5, oscseqsub);
		combSeq = tone.(combM.collect { |m, i| Select.kr(combLegSeq, [m, combIdx[i][1]]) },
			combKey + combtrans + gtr + (monoTrans * (1 - combLegSeq)) + oscTr + cKey + (0.0001 * combLegSeq), cTab * 12, Select.kr(cTab, sizes),
			combOct, cTr + (noteRaw * comb5), glissCoef.(combgliss), comb5, combseqsub);
		t = InRange.kr(oscmode, 0.5, 1.5);
		oscTM = harmonic.(oscM, osctrans).collect { |h, i| Select.kr(t, [oscSeq[i], h]) };
		t = InRange.kr(combmode, 0.5, 1.5);
		combTM = harmonic.(combM, combtrans).collect { |h, i| Select.kr(t, [combSeq[i], h]) };

		// ── PolyComb 1.7's law (Tonal Mode 2 Manual, 3 Scales, 4 Harmonic): see the head of this block ──
		// (`harmPlain`: the resonators' harmonic number is 1.7's index whatever Index Law says: it is taken before the rounding)
		law17 = { |mode, idxs, harmPlain, trans, base, row|
			var add = 60 + trans + gtr, tb = row * 12;
			var which = (mode - 2).clip(0, 2);
			idxs.collect { |pair|
				var idx = pair[1];
				var hidx = if(harmPlain) { pair[0] } { idx };
				var x = idx + add;
				// Manual: the table by the whole part of X in its octave (a hair added: a whole X stays whole in single precision)
				var xe = x + 0.0001, o = (xe / 12).floor;
				var man = (12 * o) + Index.kr(tab, tb + (xe - (12 * o)).floor.clip(0, 11));
				// Scales: the offset of the nearest pitch class (a half goes to the even one, as the ensemble's rounding)
				var lo = x.floor;
				var xr = Select.kr(((x - lo) - 0.5).abs < 0.0002, [(x + 0.5).floor, 2 * ((lo + 1) * 0.5).floor]);
				var c = (xr - (12 * (xr / 12).floor)).clip(0, 11);
				var fit = x + Index.kr(tab, tb + c) - c;
				var harm = (base + (12 * hidx.abs.max(1e-9).log2 * hidx.sign)).clip(-127, 127);
				Select.kr(which, [man, fit, harm])
			}
		};
		osc17 = oscmode > 1.5;             // every legacy mode: the legacy detune draws, no clock redraw
		comb17 = combmode > 1.5;
		t = law17.(oscmode, oscIdx, false, osctrans + monoTrans, oscbase, oscscale);
		tab17 = InRange.kr(oscmode, 1.5, 4.5);
		oscTM = oscTM.collect { |x, i| Select.kr(tab17, [x, t[i]]) };
		t = law17.(combmode, combIdx, true, combtrans, combbase, combscale);
		tab17 = InRange.kr(combmode, 1.5, 4.5);
		combTM = combTM.collect { |x, i| Select.kr(tab17, [x, t[i]]) };
		// Incoming Pitches: the voice's own note in place of the set's Tonal Mode (and of the played note: what follows
		// adds it, so it is taken off here); tuning, detune and vibrato stay
		t = ext[0].round;
		oscTM = oscTM.collect { |x, i| Select.kr(InRange.kr(t, 0.5, 1.5) + (t > 2.5), [x, ext[27 + i] - (noteRel * (1 - gatetrns))]) };
		combTM = combTM.collect { |x, i| Select.kr(t > 1.5, [x, ext[27 + i] - (noteRel * (1 - gatetrns))]) };
		// its detune draws: the ensemble's generator (seed 9; x 1103515245 + 12345 as a signed 32-bit number / 2^31),
		// 25 values per event (loading, then every note-on and note-off); row = the event, column = the voice
		draws17 = LocalBuf.newFrom([
			-0.65956, 0.33935, 0.41112, 0.67450, 0.41303, -0.59725, 0.21810, 0.49332, -0.93085, -0.23837, 0.90214, -0.88673, -0.06986, -0.29731, -0.49866, -0.01135, 0.41369, 0.19019, -0.28986, -0.59738, 0.36746, -0.00181, -0.89811, -0.71403,
			-0.88582, 0.94318, -0.45833, 0.68639, -0.74194, 0.56867, 0.46907, -0.70878, -0.13998, -0.21465, -0.61852, -0.97889, -0.65884, 0.27468, -0.98922, -0.26784, -0.95936, 0.46167, 0.79299, 0.98708, 0.63304, -0.18061, -0.37159, -0.77797,
			0.07787, 0.21004, 0.86468, -0.94227, 0.30602, 0.51427, -0.87780, -0.08927, 0.33528, -0.45273, -0.34216, 0.46442, 0.49394, -0.05889, -0.12499, -0.44848, -0.87936, -0.50685, 0.02755, 0.38920, 0.82599, -0.75741, -0.12520, 0.05315,
			-0.82211, 0.10051, -0.80824, -0.66918, 0.16875, -0.78597, 0.32435, -0.58663, 0.21648, 0.15273, 0.56712, -0.59976, 0.61648, 0.30437, 0.13061, 0.17996, -0.87341, 0.16809, -0.56766, -0.55843, 0.73500, -0.62718, -0.83152, 0.29760,
			0.27194, -0.81175, 0.40497, -0.59370, 0.83276, -0.48524, 0.05282, 0.27846, 0.03973, 0.35616, -0.81421, -0.89936, 0.53008, -0.54929, 0.83163, -0.91914, 0.68056, 0.58959, -0.09809, -0.89300, -0.13576, 0.66127, -0.16561, 0.33698,
			0.06098, -0.95390, -0.86143, 0.78440, 0.80930, 0.66560, 0.47258, 0.81265, 0.22340, 0.51334, -0.68683, -0.33951, -0.51522, -0.20120, -0.80105, 0.79278, -0.05272, 0.50318, 0.50879, 0.02931, -0.47098, 0.91640, 0.55587, -0.88409,
			0.29709, -0.90601, 0.21562, -0.26609, -0.87550, 0.32957, 0.53838, -0.90673, 0.91078, 0.03341, -0.17175, 0.91611, -0.95725, -0.15429, 0.92676, -0.17649, -0.37845, 0.36824, -0.86883, -0.63372, 0.76921, 0.13737, -0.43355, 0.62990,
			-0.92833, -0.71040, -0.32670, -0.27985, 0.48795, 0.34525, -0.35453, 0.04064, -0.72066, -0.50891, 0.92349, 0.34496, -0.65076, -0.18800, 0.11587, 0.60765, 0.89488, 0.94164, 0.27481, -0.28408, -0.36571, 0.11013, 0.16119, -0.83118,
			-0.26324, -0.09389, 0.99309, 0.38545, 0.78626, -0.08741, -0.15539, 0.06149, 0.60758, -0.65868, 0.76414, 0.81729, -0.52619, 0.02408, -0.44388, -0.04128, -0.45803, -0.85130, 0.25921, 0.73460, -0.54842, -0.44079, -0.32253, -0.20794,
			0.01502, 0.44072, -0.67463, 0.07736, -0.74720, -0.43690, -0.48814, -0.31206, -0.80518, 0.96825, 0.32869, 0.09651, 0.14763, -0.04982, -0.65577, 0.99864, 0.33458, -0.96164, -0.42219, -0.17445, -0.39379, 0.23588, -0.97847, -0.06169,
			0.09943, 0.91804, 0.21076, 0.69746, -0.37024, -0.61221, 0.71978, -0.38985, 0.44153, 0.49976, 0.76179, 0.95844, 0.18111, 0.37920, 0.91415, 0.66675, -0.33875, -0.55365, 0.36023, 0.53106, -0.31873, -0.62039, 0.19690, 0.79836,
			0.89721, 0.94320, -0.32617, 0.44099, -0.04907, -0.03105, -0.90042, -0.43347, -0.57433, 0.06197, -0.35147, -0.05720, 0.93867, -0.14720, 0.87733, 0.41145, 0.83202, 0.31553, 0.98197, -0.63171, -0.04763, -0.93640, -0.90002, 0.50738,
			-0.34079, -0.89731, 0.00052, -0.77893, 0.65524, -0.77834, 0.58116, 0.99691, 0.58824, -0.64732, -0.49870, -0.17620, 0.64144, -0.61859, 0.83020, 0.87737, 0.19636, -0.62590, 0.06361, 0.29503, -0.00812, -0.02256, 0.51234, 0.09046,
			0.87101, 0.43887, -0.39487, -0.49678, 0.61633, -0.58930, 0.59065, -0.70600, 0.74606, -0.16067, 0.51585, -0.45470, 0.43724, -0.82652, 0.19211, 0.74089, -0.38776, -0.28461, -0.68917, 0.68212, -0.18883, 0.52887, 0.98675, -0.97614,
			-0.59204, -0.09903, -0.83199, -0.58487, 0.37484, 0.13715, -0.26691, 0.01690, -0.32421, 0.30501, -0.68129, 0.68137, 0.74401, -0.95546, -0.21614, -0.81154, 0.09784, -0.49508, 0.75745, -0.37837, -0.35652, 0.89174, -0.39986, -0.73426,
			0.67639, 0.53604, 0.02633, -0.23029, 0.56121, 0.17311, -0.78584, -0.63963, 0.79433, 0.13097, 0.03878, -0.90171, 0.92790, 0.99484, -0.34524, 0.33078, 0.61330, -0.68548, 0.10444, -0.65114, -0.47267, 0.86685, -0.99907, -0.35504]);
		events17 = PulseCount.kr(gateK * started) + PulseCount.kr(Changed.kr(pitch) * gateK * Delay1.kr(gateK))
			+ PulseCount.kr((Delay1.kr(gateK) - gateK).max(0));
		t = (events17 % 16) * 24;
		det17 = vnum.collect { |v, i| Index.kr(draws17, t + i) };
		// Pitch Quantize (PolyComb 6): Tonal Mode + detune, rounded
		quant = { |x, q| Select.kr(q > 0, [x, (x / q.max(0.01)).round * q]) };

		// ── detune (one draw per voice for both sets), Tr-Poly, the sum ──
		detDraw = vnum.collect { TRand.kr(-1, 1, redraw + oscTick) };
		oscDetTrig = redrawL + (oscTick * oscdettick);
		combDetTrig = redrawL + (oscTick * combdettick);
		oscDetAmt = detV.collect { |d| oscdet + oscdetrnd + d };
		combDetAmt = detV.collect { |d| combdet + combdetrnd + d };
		vibs = { |amt, rate| vnum.collect { onepole.(amt * SinOsc.kr(Rand(0, 1) * rate, Rand(0, 2pi)), 8.18) } };
		oscVib = vibs.(oscvib, oscvibrate);
		combVib = vibs.(combvib, combvibrate);
		oscAdd = gp + oscpitch + (12 * oscoct8) + oscfine + (oscsinevib * SinOsc.kr(oscsinevibrate));   // (the sine: PolyComb 1.7's oscillator vibrato)
		combAdd = gp + combpitch + (12 * comboct8) + combfine + mOne.(\mcombpitch);
		oscDet = vnum.collect { |v, i| Select.kr(osc17, [Latch.kr(detDraw[i], oscDetTrig), det17[i]]) };      // the oscillators' detune draw (1.7's RingMod detunes by the same one)
		combDet = vnum.collect { |v, i| Select.kr(comb17, [Latch.kr(detDraw[i], combDetTrig), det17[i]]) };
		[
			vnum.collect { |v, i| quant.(oscTM[i] + (oscDetAmt[i] * oscDet[i]), oscquant) + oscAdd + (osclfo2 * u2[i]) + oscVib[i] + (oscdelta * delta[i]) + modPitch[i] },
			vnum.collect { |v, i| quant.(combTM[i] + (combDetAmt[i] * combDet[i]), combquant) + combAdd + (comblfo2 * u2[i]) + combVib[i] + (combdelta * delta[i]) + modPitch[i] + modComb[i] },
			combTM,      // Damp2 reads the Resonator Pitch Set's own pitch: its Tonal Mode output
			gp,          // the Global Pitch (the note counted from 60 + the knobs; the first voice's modulation): the SubOSC's pitch
			oscDet,
			osc17, comb17
		]
	}.value;
	oscPitch = pitchPart[0]; combPitch = pitchPart[1]; combPt = pitchPart[2]; gpAll = pitchPart[3]; oscDetDraw = pitchPart[4];
	oscLaw17 = pitchPart[5]; combLaw17 = pitchPart[6];
	// (the 1.7 law has voices far below pitch 0: negative steps. 1.7 does not hold them: an oscillator there is as good
	// as standing still, and its comb's delay goes on up to one second: so the legacy loop here, ReaktorComb.arLegacy)
	oscFreq = oscPitch.clip(oscLaw17 * -140, 135).midicps;
	combFreq = combPitch.clip(combLaw17 * -37, 135).midicps;

	// ══ AUDIO PATH (decoded and checked against the ensemble: spec osc_filters.md) ══════════════════════════════════
	// From the MODULATORS block, Mono LFO 1 / 2 by destination (0..1 x amount x the factor given):
	//   monoFm   Hz, "fm": 5000 x mono LFO, added to the FM depth
	//   monoPw   "pwm": 2 x mono LFO, added to PWm (shaper exponent and pulse width, not the Geiger's regularity)
	//   monoMix  "resomix": 1 x mono LFO, added to Comb Mix before its two LFO shares
	//   monoPre  semitones, "pre-cut": 100 x mono LFO;   monoCut  semitones, "post-cut": 60 x mono LFO
	//   monoAmp  "amp": 1 x mono LFO 1, added to Level
	// (Damp2 reads the Resonator Pitch Set's own pitch, its Tonal Mode output: combPt, from the PITCH block)

	// ── envelopes: the ensemble's ADSR (one for all voices). Attack a straight line; decay and release exponential,
	//    the knob being the time constant (a segment 7 time constants long with curve -7 is that exponential) ──
	vel = velocity / 127;
	adsr = { |a, d, s, r| EnvGen.kr(Env([0, 1, s, 0], [a, d * 7, r * 7], [\lin, -7, -7], 2), gateK) };
	penv = adsr.(postenva, postenvd, postenvs, postenvr) * vel;

	// ── source: shaper exponent and FM, the same for every voice ──
	pw = (oscpw + monoPw).clip(-1, 1);
	shapeExp = Select.kr(oscshape, [DC.kr(1), (1 + pw.min(0)) + (15 * pw.max(0))]);
	fmFreqRatio = fmratio.midiratio;                         // 2 ^ (fmratio / 12)
	satL = combsat.dbamp;
	// Reaktor's approximate pitch-to-frequency conversion (Core "Exp Approx", order 2), used by the SawFM / Pulse /
	// Triangle / Sine sources, the FM sine and the Comb2 delay (the Saw and the Color loop convert exactly): the
	// error in semitones by pitch class, measured on the ensemble (0 at C, +0.049 near D#, -0.053 near A)
	p2fErr = { |p|
		var th = p * (2pi / 12);
		(0.092 + (5.039 * th.sin) - (0.588 * th.cos) - (0.716 * (2 * th).sin) + (0.463 * (2 * th).cos)) * 0.01
	};
	oscErrOn = (oscwave >= 1) * (oscwave <= 4);

	// ══ LEGACY: PolyComb 1.7 (spec neutral_old.md; each piece checked against renders of PolyComb_1.7.ens) ═══════════
	// The older ensemble's voice, where it is not today's (every switch below is off by default):
	//   source x RingMod -> PRE-CUT -> comb loop (Comb Type "Loop 1.7") -> POST-CUT -> x LFO 1 -> saturator -> / voices
	//   -> stereo panner -> all voices + SubOSC -> Amp.
	// RingMod      the source times (1 - m) + m (2 w - 1), w = ((sine + 1) / 2) ^ e, the sine at Ratio x the voice's
	//              frequency, detuned by Ring Detune x the SAME draw that detunes the voice's oscillator (measured:
	//              with both detunes equal and Ratio 1/2 the difference tone of every voice lands on one pitch).
	// Loop 1.7     y = x + Feedback x sat(d), d = y one period ago; no filter in the loop. sat is the parabolic
	//              saturator at Comb Saturation dB: with a feedback above 1 the loop howls at its pitch, held by it.
	//              out = Saturator(dry / wet mix of x and d) (Comb Post Sat; the mix by Comb Mix Law, no LFO shares).
	//              Checked on 1.7 with noise, saw, sine and impulses in, feedback 0.5 .. 1.01: level within 0.1 dB,
	//              bands within 1 dB up to feedback 1, ring-out and pitch the same; at 1.01 level and pitch the same,
	//              which partials carry the howl differs. With a feedback above 1 a constant offset in the source (FM,
	//              RingMod at a whole ratio) can take the loop over: the voice sticks at a constant and is silent.
	//              The ensemble does that too and comes out of it after some seconds; here it would stay: Comb DC
	//              Block (0.05 Hz is enough) keeps the constant out of the loop.
	// LFO 1        multiplies the voice after POST-CUT, before the saturator (Pre Sat LFO 1), not the source.
	// Panner       two outputs; voice V at V / Voices from the first to the second, moved by a random -Stereo .. Stereo
	//              (folded back at either end); linear.
	// SubOSC       a sine per output whose level follows that output's peak (1 s release, 8 Hz low-pass), before Amp.
	// Sources      "2 Saws": two ramps, the second (PW + 1) / 2 of a period late, added. 1.7's "Saw" is SawFM here.
	// Pitch        the oscillators' vibrato: one sine for all voices (Osc Sine Vibrato).
	// Modulators   see the MODULATORS block.
	// PolyComb 6 / 7 / 8 (spec era_bc.md; structure only: those versions cannot be rendered):
	//   comb         6 / 7's macro is the 1.7 loop without the Saturator after the mix and one sample longer (Comb Post
	//                Sat off, Comb Extra Samples 1); later with the Color low-pass in it (Comb Type Color + Extra Samples
	//                1) or Comb2. 8 still has the extra sample in the Color loop.
	//   LFO 1        the share Comb Mix LFO 1 moved the loops' low-pass in 7 and the wet signal's level in 8 (Comb LFO 1 To).
	//   DELTA        6: to a power, then a low-pass (Delta Power, Delta Low Pass).
	//   SubOSC       6: its follower's release (Sub Release); the MONO LFOs can move its level ("Sub Level").
	//   Volume       6 / 7: a gain after everything (Output Gain).
	ringExp = (1 + ringshape.min(0)) + (7 * ringshape.max(0));
	ringamt = (ringamt + monoRing).clip(0, 1);
	legacyComb = combtype > 1.5;
	// Comb Mix LFO 1 by what it moves (Comb LFO 1 To)
	lfo1Mix = combmixlfo1 * (comblfo1to < 0.5); lfo1Wet = combmixlfo1 * InRange.kr(comblfo1to, 0.5, 1.5); lfo1Col = combmixlfo1 * (comblfo1to > 1.5);
	combOutL = Select.kr(combpostsat, [DC.kr(1e9), DC.kr(2)]);       // the Saturator's level: +-2 out at +-4 in; off: far away
	panTrig = first + Changed.kr(stereo) + (redraw * (panlaw > 1.5));  // the 1.7 panner draws when Stereo moves

	// ── per-voice Level and Amp (modulation). Each is a factor per voice, (1 + Level).max(0) and (1 + Amp).clip(0, 2).
	//    The largest factor among the sounding voices stays where the one factor for all voices was (in Amp, after the
	//    SubOSC); each voice is scaled by its own factor over that one, before the voices are added. With the same value
	//    for every voice that is 1 per voice and the old factor in Amp: the same samples. While the largest is 0 the voices
	//    keep 1 (Amp silences them, as before, and the SubOSC's follower still hears them). modGain: [in Amp, per voice] ──
	modGain = [mLevel.collect { |m| (1 + m).max(0) }, mAmp.collect { |m| (1 + m).clip(0, 2) }].collect { |g|
		var top = g.collect { |x, i| if(i == 0) { x } { x * (vnum[i] <= nvoices) } }.reduce(\max);
		[top, g.collect { |x| Select.kr(top > 0, [1, x / top.max(1e-9)]) }]
	};
	modLvl = vnum.collect { |v, i| modGain[0][1][i] * modGain[1][1][i] };

	// ── the voices ──
	sig = vnum.collect { |v, i|
		// the ensemble's eight sources and its shaper sign(x) |x|^y (PolyCombOsc), amplitude 1
		var of = oscFreq[i] * (p2fErr.(oscPitch[i]) * oscErrOn).midiratio;
		var x = PolyCombOsc.ar(of, oscwave, pw, shapeExp, of * fmFreqRatio,
			fmamp + monoFm + (fmlfo2 * u2[i]), (oscpw + 1) * 0.5);
		// the tremolos: a sine per voice at a random rate up to `rate`, through the ensemble's 8.18 Hz one-pole, times the LFO1 share
		var tre = { |depth, rate, share|
			onepole.((1 - depth) + (depth * (SinOsc.kr(Rand(0, 1) * rate, Rand(0, 2pi)) + 1) * 0.5), 8.18)
				* ((1 - share) + (share * u1[i]))
		};
		var pr = combPitch[i];
		var col = color - (127 * lfo1Col * u1[i]);        // (PolyComb 7) LFO 1 opens the loops' low-pass
		var lpA = ((0.8 * pr) + 36 + (60 * (127 - col) / 127)).clip(0, 140).midicps;   // above Nyquist: the loop filter is out of the way
		var xin, y, wA, wB, wC, m, w;
		x = x * osclevel * ((1 - osclfo1) + (osclfo1 * u1[i])) * (1 - (osckey * oscPitch[i] / 127));
		// (1.7) RingMod, before PRE-CUT
		x = PolyCombRing.ar(x, oscFreq[i], ringratio, ringdet * oscDetDraw[i], ringExp, ringamt);
		// PRE-CUT: no key tracking; the type is the filter's output (HP2 BP2 LP2 BP4 BL4 LP4)
		x = ReaktorSVF4.ar(x, (precut + mPre[i] + monoPre + (premod1 * u1[i]) + (premod2 * u2[i])).clip(0, 136).midicps, preres, pretype);
		x = x * tre.(pretrem, pretremrate, pretremlfo1);
		// Comb2 (its input low-pass is Reaktor's HP/LP 1-Pole at 3464 Hz: y += w (x - y) with w = 2 pi f / SR, which is 4775 Hz in effect)
		xin = OnePole.ar(x, 1 - (2pi * 3464 * SampleDur.ir));
		xin = xin - OnePole.ar(xin, exp(-2pi * 8.18 * SampleDur.ir));
		y = ReaktorComb2.arExact(xin, combFreq[i] * p2fErr.(pr).midiratio, combgain, lpA, 131.7, combshelf);
		wA = y - OnePole.ar(y, exp(-2pi * 8.18 * SampleDur.ir));
		// Color (its output is the delayed signal, the ensemble's wet tap)
		// (Comb Extra Samples: PolyComb 6 .. 8 set the line to the whole period, so the loop is that much longer)
		wB = ReaktorColorComb.arSat(x, combFreq[i] / (1 + (combextra * combFreq[i] * SampleDur.ir)), combfb, (127 - col).clip(0, 140).midicps, 0, satL);
		w = Select.ar(combtype, [wA, wB]);
		w = w * ((1 - lfo1Wet) + (lfo1Wet * u1[i]));      // (PolyComb 8) LFO 1 on the wet signal
		// dry / wet: the position times its LFO1 and LFO2 shares; then Damp2 on the whole voice
		m = ((mixV[i] + monoMix) * ((1 - lfo1Mix) + (lfo1Mix * u1[i])) * ((1 - combmixmod) + (combmixmod * u2[i]))).clip(0, 1);
		// (1.7) the comb loop with its own dry / wet mix and the Saturator after it
		wC = ReaktorComb.arLegacy(x, combFreq[i], combfb, satL, m, combOutL, mixlaw, combextra, combdc);
		// (the ensemble's Crossfade module, measured: dry cos, wet sin of the position's quarter turn)
		x = Select.ar(mixlaw, [(x * (1 - m)) + (w * m), (x * (m * 0.5pi).cos) + (w * (m * 0.5pi).sin)]);
		x = Select.ar(legacyComb, [x, wC]);
		x = x * (1 - (combkey * (combPt[i].clip(36, 96) - 36) / 60));
		// POST-CUT: cutoff + LFO2 + LFO1 + envelope + mono LFO; "rndm": the voice's own place between the six outputs
		x = ReaktorSVF4.arMix(x,
			(20 + (100 * cutV[i]) + (postmod2 * u2[i]) + (postmod1 * u1[i]) + (postenv * penv) + monoCut + (postdelta * delta[i])).clip(0, 136).midicps,
			resV[i], Select.kr(postrnd, [posttype, TRand.kr(0, 5, redraw)]));
		x = x * ((1 - presatlfo1) + (presatlfo1 * u1[i]));     // (1.7) LFO 1 into the saturator
		x = x.clip(-4, 4);
		x = x * (1 - (x.abs / 8));                      // the ensemble's Saturator: +-2 out at +-4 in
		x * tre.(posttrem, posttremrate, posttremlfo1) * ((v <= nvoices) * modLvl[i]) / nvoices   // (modLvl: the voice's Level / Amp modulation)
	};

	// ── each voice at a random place along the outputs (from the first, as far as `stereo`), drawn again on every
	//    note; linear between the two outputs it falls between, as the ensemble's panner ──
	outs = Mix(vnum.collect { |v, i|
		var p = TRand.kr(0, 1, redraw) * (n - 1).max(0) * stereo;
		// (1.7) the stereo panner: V / Voices along the first two outputs, moved by a draw -Stereo .. Stereo; a place
		// beyond either output comes back by as much (measured: no voice ever sits on an output because of it)
		if(n > 1) { p = Select.kr(panlaw, [p, ((v / nvoices) + (TRand.kr(-1, 1, panTrig) * stereo)).fold(0, 1)]) };
		n.collect { |c| sig[i] * if(n > 1) { (1 - (p - c).abs).max(0) } { 1 } }
	});
	// ── Amp: (envelope x velocity x level) ^ curve ──
	// ── (1.7) SubOSC: on each output a sine as loud as Sub Level x that output's peak (the ensemble's Peak Detector:
	//    1 s release; then its 8 Hz one-pole), added before Amp ──
	subSine = SinOsc.ar((gpAll + 12 + (12 * suboct) + subsemi).clip(0, 135).midicps);
	outs = outs.asArray.collect { |o|
		o + (subSine * (sublevel + monoSub) * OnePole.ar(PeakFollower.ar(o, exp(-1 / (subrelease * SampleRate.ir))), exp(-2pi * 8.18 * SampleDur.ir)))
	};
	env = (adsr.(attack, decay, sustain, release) * vel * (level + monoAmp).max(0)).pow(ampcurve)
		* modGain[0][0] * modGain[1][0];
	outs = outs * (env * outgain.dbamp);
	outs = outs - OnePole.ar(outs, exp(-2pi * 8.18 * SampleDur.ir));
	Out.ar(OceanodeOutput.kr(\out), outs.asArray);
}, description: "The Reaktor PolyComb 10 ensemble's voice chain: 24 voices (eight sources) and resonators on a scale, two comb circuits", category: "Source/Special");
)
