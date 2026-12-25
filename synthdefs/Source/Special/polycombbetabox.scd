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
// Pitches: two pitch maps (oscillators, resonators), the sequencers and the Global Pitch, all under one law (PolyComb
//   10's): see the PITCH block below. In short: every voice gets an index (a shape over the voices x Step + a random
//   0 .. Random, drawn again on every note; or Custom: each voice's own step and offset); the map's law turns it into a
//   pitch: a scale degree (octave by octave), a harmonic number over a base pitch, or a key of a 12-key map; then the
//   played note counted from 60, the pitch knobs, a detune draw per voice (the same draw for a voice's oscillator and
//   its resonator), LFO2 and a slow sine per voice. The node computes the static part (scPolycombBetaPitch.h); the
//   presets of the older ensembles (PolyComb 1.7 .. 7) come in through its migration, voice for voice.
// Modulators: the ensemble's POLY LFO 1 / 2 (one value per voice, 0..1) and MONO LFO 1 / 2 (one value for all voices,
//   each sent to one destination): see the MODULATORS block below.
// Vib A / Vib F / Fine / Bend / Detune are the ensemble's Global Pitch knobs in their own 0..1 ranges.
// PolycombBox's engine (tools/polycombbeta/santi1/REPORT.md; the node's Engine chip sets these switches together, each
//   at the ensemble's behaviour by default, so every older sound plays as before): sources SuperSaw / White (each voice
//   its own) / Dust (Osc Wave 9 / 10 / 11, PolyCombOsc), FM Index (+ 8 x index x the voice's Hz of FM depth),
//   PolycombBox's Classic and 1.7 filters at PRE-CUT / POST-CUT or none (Pre / Post Type "Off", "Box ...":
//   PolyCombBoxFilter), the Classic comb's output saturator (Comb Post Saturator "Classic" on Loop 1.7), the sine
//   shaper or no saturator (Shaper), PolycombBox's tremolo law (Trem Law), its fixed equal-power spread with LeakDC
//   (Pan Law "Box spread"), its pitch motion (\pmot: per-voice glide, detune drawn once, its vibrato law), per-voice
//   targets FM / Pan / Trem Depth / Trem Rate (\mbox) and \modon 3 (voice V reads channel V - 1).
// Defaults: the ensemble's state "A" of the sandglassdust project.
// The polycombBetaBox node plays this chain as one synth per voice (synthdefs/Defaults/PolycombBetaBox/
//   polycombBetaParts.scd, 2026-12-25: only the voices that sound, the same samples to rounding of the voice sum with the
//   draws off): a change to the chain here is made there too. This one stays for the generic node "SC PolycombBetaBox*".
//   Only the resonator circuit that is heard runs (comb2On / colorOn / legacyComb: OceanodeAnalog's active inputs).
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
	var started, gateRise, redrawL, gatetrns, oscLow, combLow;
	var deltapow, deltalp, comblfo1to, subrelease, outgain, monoSub, lfo1Mix, lfo1Wet, lfo1Col;
	var shaper, drive, shapermix, preOff, postOff, xs;
	var tremlaw, tremrand, tremround, preF, postF, comb2On, colorOn;
	var fmindex, mBox, mFm, mPan, mTD, mTR, boxPan, boxGains, hpCoef, shaperOn, trR, trInv, preSvfT, preBoxT, postBoxT;
	var probe = (~pitchProbe == true), probeU = List[], probeOct = List[], probeRest;   // the probe build (tools/polycombbeta/pitchdesign/probe.py)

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
	combpostsat = OceanodeParameterDropdown.kr(\combpostsat, 1, 1, "Off:On:Classic").asArray[0];   // Loop 1.7: the saturator after the dry / wet mix (PolyComb 1.7 has it, 6 / 7 do not; Classic: PolycombBox's Classic comb, +-1 out at +-2 in)
	combextra = f.(\combextra, 0, 0, 2);            // Loop 1.7 and Color: samples added to the loop (PolyComb 6 / 7 / 8: 1, their loops are one sample longer than the period)
	combdc = f.(\combdc, 0, 0, 20);                 // Loop 1.7: Hz of a high-pass on what goes round the loop (0: none, as the ensemble; 0.05 keeps a voice from sticking at a constant level when the feedback is above 1)

	oscwave = OceanodeParameterDropdown.kr(\oscwave, 0, 1, "Saw:SawFM:Pulse:Triangle:Sine:Noise:Geiger:Impulse:2 Saws:SuperSaw:White:Dust").asArray[0];
	oscshape = OceanodeParameterDropdown.kr(\oscshape, 1, 1, "Direct:Shaped").asArray[0];
	oscpw = f.(\oscpw, 0, -1, 1);                   // "PWm": the shaper's exponent (below 0: 1 + pw, above: 1 + 15 pw), the Pulse's width, the Geiger's regularity
	fmratio = f.(\fmratio, -12, -72, 72);           // FM (SawFM, Pulse, Triangle, Sine): the modulating sine, semitones from the voice's pitch
	fmamp = f.(\fmamp, 0, 0, 5000);                 //   depth in Hz
	fmlfo2 = f.(\fmlfo2, 371, 0, 5000);             //   depth in Hz x LFO2
	osclfo1 = f.(\osclfo1, 1, 0, 1);                // share of the source's level that follows LFO1
	osckey = f.(\osckey, 0.46, 0, 1);                // source level 1 - osckey * pitch / 127
	osclevel = f.(\osclevel, 1, 0, 4);               // source level into the chain (1 = the ensemble's; the saturator after the post filter depends on it)

	pretype = OceanodeParameterDropdown.kr(\pretype, 2, 1, "HP2:BP2:LP2:BP4:BL4:LP4:Off:Box LP:Box HP:Box BP:Box Notch:Box LP12:Box LP24:Box HP12:Box HP24:Box BP2:Box BP4:Box BL4:Box Notch4:Box 1.7 LP:Box 1.7 HP:Box 1.7 BP:Box 1.7 Notch:Box 1.7 LP12:Box 1.7 LP24:Box 1.7 HP12:Box 1.7 HP24:Box 1.7 BP2:Box 1.7 BP4:Box 1.7 BL4:Box 1.7 Notch4").asArray[0];   // the filter's output (HP2 .. LP4); Off: no filter; Box ...: PolycombBox's filters (Classic, then its 1.7 model), PolyCombBoxFilter
	precut = f.(\precut, 107, 0, 135);
	preres = f.(\preres, 0, 0, 0.98);
	premod1 = f.(\premod1, 41.5, -100, 100);         // semitones x LFO1
	premod2 = f.(\premod2, 0, -100, 100);            // semitones x LFO2
	posttype = OceanodeParameterDropdown.kr(\posttype, 2, 1, "HP2:BP2:LP2:BP4:BL4:LP4:Off:Box LP:Box HP:Box BP:Box Notch:Box LP12:Box LP24:Box HP12:Box HP24:Box BP2:Box BP4:Box BL4:Box Notch4:Box 1.7 LP:Box 1.7 HP:Box 1.7 BP:Box 1.7 Notch:Box 1.7 LP12:Box 1.7 LP24:Box 1.7 HP12:Box 1.7 HP24:Box 1.7 BP2:Box 1.7 BP4:Box 1.7 BL4:Box 1.7 Notch4").asArray[0];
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
	panlaw = OceanodeParameterDropdown.kr(\panlaw, 0, 1, "Outputs:Stereo 1.7:Stereo 1.7 Notes:Box spread").asArray[0];   // Stereo 1.7: voice V at V / Voices between the first two outputs, moved by a random -Stereo .. Stereo, drawn when Stereo moves (Notes: and on every note)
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
	outgain = f.(\outgain, 0, -60, 48);
	// ── PolycombBox's engine (the node's Engine chip sets these together; each defaults to the ensemble's) ──
	shaper = OceanodeParameterDropdown.kr(\shaper, 0, 1, "Saturator:Sine shaper:Off").asArray[0];   // after POST-CUT: the ensemble's Saturator (+-2 out at +-4 in), PolycombBox's sine shaper, or nothing
	drive = f.(\drive, 1, 0, 30);                  // sine shaper: sin(x x drive)
	shapermix = f.(\shapermix, 1, 0, 1);           //   dry / shaped (equal power, as PolycombBox)
	tremlaw = OceanodeParameterDropdown.kr(\tremlaw, 0, 1, "Ensemble:PolycombBox").asArray[0];   // the post tremolo: the ensemble's (a random rate up to Rate, 8.18 Hz smoothing) or PolycombBox's (Rate x (1 +- random), Roundness, no smoothing)
	tremrand = f.(\tremrand, 0, 0, 1);             //   PolycombBox: each voice's rate Rate x (1 + a random -this .. this)
	tremround = f.(\tremround, 1, 0, 1);           //   PolycombBox: 1 a sine, towards 0 a square (the sine / this, clipped)
	fmindex = f.(\fmindex, 0, 0, 2);               // FM, PolycombBox's law: + 8 x this x the voice's own frequency in Hz of depth (added to FM Depth)              // dB on the output, after Amp (PolyComb 6 / 7's Volume; what a preset's effects ask of the level beyond Level's range)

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
	//      3  each voice its own, voice V reading channel V - 1 (the node's modulation then runs as many voices as
	//         sound: PolycombBox's engine, whose LFO phase spreads, Quantize / Modulo and noise fields count the
	//         voices that sound, so a converted PolycombBox sound gets exactly its LFO values).
	//    (The mode shares \modon because the SynthDef was at sclang's limit of 255 control names.)
	//    Every voice does the old sums with its own value, so with the same value on every channel (or \modon 1) the
	//    samples are what they were. What is one thing for all voices takes the first voice's value: the SubOSC's pitch
	//    and the Global Pitch itself (the other voices add their difference to it). Level and Amp: see modGain.
	//    Sample for sample: sclang folds a sum with a product used once into MulAdd, which changes how the rest of that
	//    sum rounds, so every read keeps the shape the sum had: a product used once (mIn, mOne), and Pre Cut, which all
	//    voices shared, a value that does not fold (Select). ──
	modon = \modon.kr(0);
	modOn = modon.clip(0, 1);
	modCh = {
		var each = modon > 1.5, count = voices.round.clip(1, nv), own = modon > 2.5;
		vnum.collect { |v, i| Select.kr(own, [(i * nv / count).floor.min(nv - 1) * each, i]) }
	}.value;
	mIn = { |name| modCh.collect { |ch| In.kr(NamedControl.kr(name, 0) + ch, 1).asArray[0] * modOn } };
	mOne = { |name| In.kr(NamedControl.kr(name, 0), 1).asArray[0] * modOn };     // the first channel, read again for one sum
	mPitch = mIn.(\mpitch); mCut = mIn.(\mcut);
	mPre = mIn.(\mprecut).collect { |m| Select.kr(modOn, [0, m]) };     // (all voices shared it: not folded into the sum)
	mRes = mIn.(\mres); mMix = mIn.(\mmix);
	mComb = mIn.(\mcombpitch); mDet = mIn.(\mdetune); mVib = mIn.(\mviba); mLevel = mIn.(\mlevel); mAmp = mIn.(\mamp);
	// the targets added for PolycombBox's engine: one block from \mbox, 24 channels each (the node's target buses are
	// contiguous): FM (index), Pan, Trem Depth, Trem Rate (Hz)
	// (\mbox -1, its default: none; a node that does not send it reads nothing, not bus 0)
	mBox = { var on = modOn * (\mbox.kr(-1) >= 0), b = \mbox.kr(-1).max(0);
		{ |k| var base = b + (k * nv); modCh.collect { |ch| In.kr(base + ch, 1).asArray[0] * on } } }.value;
	mFm = mBox.(0); mPan = mBox.(1); mTD = mBox.(2); mTR = mBox.(3);
	// the modulated controls, one value per voice
	// (a Box filter after the comb reaches PolycombBox's range of Cut: 0 .. 135 semitones)
	cutV = { var box = posttype > 6.5; mCut.collect { |m| (cut + m).clip(Select.kr(box, [0, -0.2]), Select.kr(box, [1, 1.15])) } }.value; detV = mDet.collect { |m| (detune + m).clip(0, 1) };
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


	// ══ PITCH: one law (PolyComb 10's), from the node's pitch map (src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h) ═══
	// The pitch of voice V (1 .. Voices), for the oscillator and for the resonator, each from its own map:
	//   index   the node's place of the voice (\pgeo: Ramp / Triangle / Sinus over the voices, rounded) x Step + a random
	//           0 .. Random x u (u drawn again on every note, and on every tick of the oscillators' clock with "random index
	//           on clock"); Reverse: Step x Voices - index; modulo 128, rounded, rounded to Group. Custom: + the voice's own
	//           step (\pgeo) x Step, as it is (a fraction or a negative step stays). Step (at least 0 for the shapes) gets the
	//           Mono LFO's "Interval" (12 x LFO) on the oscillators' map.
	//   law     Scale steps: index + Shift + key (+ the step's inversion, + the oscillators' random transpose for the
	//             resonators) is a degree of the step's table: 12 x its octave + the table's semitones + 12 x Octave + the
	//             random octave + the step's root (+ the oscillators' random transpose for the oscillators; + the played
	//             note once more with Key follow 2), through the Gliss low-pass.
	//           Harmonic series: the index is a harmonic number over 60 + Shift + the set's octave and random octave:
	//             + 12 log2|index| (a negative index sounds below the base, 0 the base), held in -127 .. 127.
	//           Key map: index + 60 + Shift (semitones) lands on what the table gives its key (the nearest of the 12, a half
	//             to the even one; a fraction is kept; with Whole keys the key below, the fraction dropped), + 12 x Octave
	//             + the random octave.
	//           The Mono LFO's "Transpose" (24 x LFO) moves the oscillators' index (scale degrees / key map semitones).
	//   then    + the voice's offset (\poff, semitones) + Pitch + 12 x "8" + Fine + the played note - 60 + Global Pitch
	//           (knob, fine, bend, vibrato) + detune x a draw -1..1 per voice (the SAME draw for the voice's oscillator and
	//           resonator; drawn again on every note and, with "detune on clock", on the oscillators' clock) + LFO2 amount x
	//           LFO2 + the voice's own slow sine (Tr-Poly); never below the set's Lowest note (\pset slot 9). Round pitch:
	//           the law + offset + detune rounded to a multiple of it (\pset slot 27), before the tuning.
	// Older presets (PolyComb 1.7, 6, 7: their places from 1, circles and bends, rounded places, first voice lower, round
	// pitch, 1.7's own harmonic base) were turned into this law by the node, voice for voice (scPolycombBetaPitch.h migrate()).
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
	pitchPart = {
		var gpitch, glide, oscpitch, oscoct8, oscfine, osclfo2, oscdet, oscvib, oscvibrate;
		var combpitch, comboct8, combfine, comblfo2, combdet, combvib, combvibrate;
		var monoPitch, monoTrans, monoInterval;
		var ext, tabs, tab, dtab, pgeo, poff, pset, pseq, ptab, os, cs, gatetrns, oscMode, combMode;
		var glissCoef, mapping, octaves, tone, harmonic, keymap, vibs, stepOf, buffer;
		var gp, oscTick, combTick, combLen, combStep, combWrap, t;
		var oscM, combM, oscOct, combOct, oscKey, oscTr, combKey, oscSeq, combSeq, oscTM, combTM;
		var detDraw, oscDetTrig, combDetTrig, oscDetAmt, combDetAmt, oscVib, combVib, oscAdd, combAdd, oscDet;
		var noteRel, gtr, combDet, noteRaw, quant;
		var pmot, glideOn, settled, oscGT, combGT, detOnce, onceTrig, oscQ, combQ, oscS, combS, staticOf, glided;
		var vibSin, modPitch, modComb, oscLen, oscStep, oscWrap, noteDrawO, noteDrawC;
		var oAddr, oSize, oKey, oTr, cAddr, cSize, cKey, cTr, oBuf, cBuf;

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
			// what User A / B held before user tables moved to \ptab (kept: the rows' numbers stay the same)
			["User A", [0, 2, 4, 5, 7, 9, 11]], ["User B", [0, 3, 7]]
		];
		tab = LocalBuf.newFrom(tabs.collect { |t| t[1] ++ (0 ! (12 - t[1].size)) }.flat);
		// \ext, per note (the node sends it with the note): [0] Played notes: 0 off, 1 the oscillators, 2 the resonators,
		//   3 both (every voice of that set plays its own note instead of its law); [1 .. 15] (the held notes as a table:
		//   later); [16 .. 39] each voice's note; [40, 41] spare. Its defaults leave everything as it was.
		// \ext, per note (the node sends it with the note): [0] Played notes: 0 off, 1 the oscillators, 2 the resonators,
		//   3 both (every voice of that set plays its own note instead of its law); [1 .. 15] (the held notes as a table:
		//   later); [16 .. 39] each voice's note; [40, 41] spare. Its defaults leave everything as it was.
		ext = \ext.kr([0, 0, 0] ++ (0 ! 12) ++ [0] ++ (60 ! nv) ++ [0, 0]);
		// The pitch map, packed (the polycombBetaBox node computes these from its pitch map at frame rate:
		// src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h, which names every slot; the defaults: state "A").
		//   \pgeo  per voice: [0 .. 23] the oscillators, [24 .. 47] the resonators: the shape's place, or Custom's own step
		//   \poff  per voice, the same layout: semitones added to the voice's note after the law (Custom's offsets)
		//   \pset  32 settings per set (the oscillators' at 0, the resonators' at 32):
		//          0 law (0 scale steps, 1 harmonic series, 2 key map) | 1 Custom (\pgeo is each voice's own step) | 2 Step |
		//          3 random index | 4 reverse | 5 group | 6 random index on the clock | 7 Shift (degrees or semitones) |
		//          8 octave | 9 lowest note | 10 Key follow - 1 (scale steps: the played note added once more) | 11 key map: whole keys | 12 .. 15 random octave: range, start, on the clock, each voice |
		//          16 random octave (and transpose) on every note | 17 .. 19 random key: range, start, on the clock (the
		//          resonators: of their clock) | 20 .. 22 random transpose: range, quantum, on the clock | 23 glide between
		//          scale notes | 24 detune on the clock | 25 steps this set walks (1: its own scale only) | 26 detune wide
		//          (semitones, added to the set's Detune) | 27 round pitch | 28 .. 31 spare
		//   \pseq  0 beats per tick of the resonators' clock | 1 of the oscillators' clock | 2 Gate Trans | 3 .. 5 spare |
		//          6 + 8 step + 4 set + [table address, table size, inversion (degrees), root (semitones)], steps 1 .. 8
		//          (step 1: each set's own scale) | 70 .. 79 spare
		//   \ptab  12 tables x (size, 32 values): user tables. A table's address: a row r of `tabs` at 12 r, \ptab's
		//          table t at 744 + 33 t + 1 (read from the buffer below at address - 744).
		pgeo = \pgeo.kr(((0 .. 23) ! 2).flat);
		poff = \poff.kr(0 ! 48);
		pset = \pset.kr([0, 0, 0, 23, 0, 0, 0, -5, 3, 0, 0, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 3, 1, 0.126, 1, 1, 0, 0, 0, 0, 0, 0,
			0, 0, 0, 23, 0, 0, 0, -5, 3, 0, 0, 0, 2, 1, 0, 0, 0, 3, 2, 0, 0, 3, 0, 0.0631, 1, 1, 0, 0, 0, 0, 0, 0]);
		pseq = \pseq.kr([16, 16, 0, 0, 0, 0] ++ [0, 5, 0, 0, 0, 5, 0, 0, 144, 4, 0, 0, 144, 4, 0, -1] ++ ([144, 4, 0, 0] ! 4).flat
			++ ([0, 5, 0, 0] ! 8).flat ++ (0 ! 10));
		ptab = \ptab.kr(0 ! 396);
		//   \pmot  PolycombBox's pitch motion (the node's pitch map, Motion): [0] the oscillators' glide, seconds (0: none),
		//          [1] the resonators' own glide (they do not follow the oscillators'), [2] vibrato law (0 the ensemble's
		//          Tr-Poly: a random rate up to Rate, 8.18 Hz smoothing; 1 PolycombBox's: Rate x (1 +- random), no
		//          smoothing), [3] / [4] the oscillators' / resonators' vibrato random (law 1), [5] detune drawn once (at
		//          the synth's start, as PolycombBox) instead of on every note, [6 .. 7] spare
		pmot = \pmot.kr(0 ! 8);
		dtab = LocalBuf(1, 396);
		ClearBuf(dtab);
		BufWr.kr(ptab, dtab, 0);
		os = { |k| pset[k] }; cs = { |k| pset[32 + k] };
		oscMode = os.(0).round.clip(0, 2); combMode = cs.(0).round.clip(0, 2);
		gatetrns = pseq[2];
		// the table a set reads: [buffer, the address there]
		buffer = { |address| var dyn = address > 743.5; [Select.kr(dyn, [tab, dtab]), address - (744 * dyn)] };

		// Global Pitch
		gpitch = f.(\gpitch, -15, -24, 24);            // Global Pitch "Pitch": semitones on both pitch sets
		glide = f.(\glide, 0.0017, 0.0005, 0.2);       // seconds: time constant of the played note's glide (the ensemble's Glide knob P: 1 / (2 pi 8.1758 x 2^(P / 12)))
		// each voice of the oscillators / resonators, after the law
		oscpitch = f.(\oscpitch, 0, -12, 12);          // "Pitch": semitones
		oscoct8 = f.(\oscoct8, 0, -8, 8);              // "8": octaves
		oscfine = f.(\oscfine, 0, -1, 1);              // semitones
		osclfo2 = f.(\osclfo2, 0, -64, 64);            // semitones x LFO2
		oscdet = f.(\oscdet, 0.16, 0, 1);              // "det": each voice a random -1..1 times this (+ Detune Wide), semitones
		oscvib = f.(\oscvib, 0.14, 0, 2);              // Tr-Poly: each voice's own slow pitch sine, semitones
		oscvibrate = f.(\oscvibrate, 1.375, 0, 20);    //   each voice at a random rate up to this, Hz
		combpitch = f.(\combpitch, 0, -12, 12);
		comboct8 = f.(\comboct8, 0, -8, 8);
		combfine = f.(\combfine, 0, -1, 1);
		comblfo2 = f.(\comblfo2, 0, -64, 64);
		combdet = f.(\combdet, 0.14, 0, 1);
		combvib = f.(\combvib, 0.12, 0, 2);
		combvibrate = f.(\combvibrate, 1.5625, 0, 20);

		// from the MODULATORS block (Mono LFO 1 / 2 "send to" pitch destinations; 0..1 x amount x the factor):
		monoPitch = monoPitchSt;        // semitones, "pitch" (autopitch + autopitch2): added to the Global Pitch
		monoTrans = monoTransDeg;       // "trans" (autotrans + autotrans2): the oscillators' index, scale degrees / key map semitones
		monoInterval = monoIntervalSt;  // "interval" (autointerval + autointerv2): added to the oscillators' Step

		// ── the played note and the Global Pitch (the note counted from 60) ──
		noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
		gp = (noteRel * (1 - gatetrns))
			+ transpose + mOne.(\mpitch) + gpitch + monoPitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24)
			+ (vibaV[0] * (vibSin = SinOsc.kr(0.0625 + (15.9375 * vibf))));
		// per-voice modulation of Pitch and Vib A: what a voice has beyond the first voice's (which is in gp), and of Comb Pitch
		modPitch = vnum.collect { |v, i| if(i == 0) { 0 } { (mPitch[i] - mPitch[0]) + ((vibaV[i] - vibaV[0]) * vibSin) } };
		modComb = vnum.collect { |v, i| if(i == 0) { 0 } { mComb[i] - mComb[0] } };
		gtr = noteRel * gatetrns;            // Gate Trans: the played note as scale degrees (Global Trans itself is in Shift)

		// ── the two clocks ──
		oscTick = Impulse.kr(bps / pseq[1].max(0.04));
		combTick = Impulse.kr(bps / pseq[0].max(0.04));
		combLen = cs.(25).round.clip(1, 8);
		combStep = (PulseCount.kr(combTick) - 1).max(0) % combLen;
		combWrap = (combStep < 0.5) * (combLen > 1.5);          // the step back at the first of several
		oscLen = os.(25).round.clip(1, 8);
		oscStep = (PulseCount.kr(oscTick) - 1).max(0) % oscLen;
		oscWrap = (oscStep < 0.5) * (oscLen > 1.5);
		noteDrawO = redraw * os.(16); noteDrawC = redraw * cs.(16);

		// ── the index: voice -> step (the node's place of each voice x Step + the random index; Custom: + its own step) ──
		mapping = { |step, interval, rnd, inv, q, trig, geo, custom|
			var stu = step + interval, st = stu.max(0), pd = st * nvoices, shaped = 1 - custom;
			vnum.collect { |v, i|
				var w = geo[i];
				var r = TRand.kr(0, 1, trig);
				var x = (r * rnd) + ((w * st) * shaped);
				if(probe) { probeU.add(r) };
				(Select.kr(inv, [x, pd - x]) % 128).round.round(q) + ((w * stu) * custom)
			}
		};
		oscM = mapping.(os.(2), monoInterval, os.(3), os.(4), os.(5), redraw + (oscTick * os.(6)), pgeo[0 .. 23], os.(1));
		combM = mapping.(cs.(2), 0, cs.(3), cs.(4), cs.(5), redraw + (oscTick * cs.(6)), pgeo[24 .. 47], cs.(1));

		// ── the sequencers' random octave, key and transpose ──
		// 12 x (octave + random octave) per voice; before the first draw the random octave is `frozen`
		octaves = { |oct, rnd, trig, poly, frozen|
			var has = SetResetFF.kr(trig, 0);
			var draw = { TRand.kr(rnd.neg, rnd, trig).round.abs };
			var common = Select.kr(has, [frozen, draw.value]);
			var own = poly * has, base = 12 * oct;
			vnum.collect { var r = Select.kr(own, [common, draw.value]); if(probe) { probeOct.add(r) }; (12 * r) + base }
		};
		// (the oscillator's clock with more than one step draws at the step back to the first, as the resonator's; the
		// resonators' random key "on the clock" on every tick of theirs; "on every note": on every note too)
		// (made in this order so that scsynth runs the random draws in the order the builds before the pitch map did:
		// with the server's generator seeded, the null renders compare them sample for sample)
		t = combTick * (combWrap + cs.(19)).min(1);
		combKey = Select.kr(SetResetFF.kr(t, 0), [cs.(18), TRand.kr(cs.(17).neg, cs.(17), t).round]);
		t = oscTick * (os.(19) + oscWrap).min(1);
		oscKey = TRand.kr(os.(17).neg, os.(17), t).round * SetResetFF.kr(t, 0);
		oscOct = octaves.(os.(8), os.(12), (oscTick * (os.(14) + oscWrap).min(1)) + noteDrawO, os.(15), os.(13));
		t = (oscTick * (os.(22) + oscWrap).min(1)) + noteDrawO;
		oscTr = TRand.kr(os.(20).neg, os.(20), t).round(os.(21)) * SetResetFF.kr(t, 0);
		combOct = octaves.(cs.(8), cs.(12), (combTick * (cs.(14) + combWrap).min(1)) + noteDrawC, cs.(15), cs.(13));

		// ── the law ──
		glissCoef = { |gliss| exp(-2pi / (gliss.max(0.0001) * ControlRate.ir)) * (1 - first) };
		// Scale steps: index + add = scale degree in the table at `base` of `n` notes; + octs + post semitones; the Gliss low-pass
		tone = { |m, add, buf, base, n, octs, post, coef|
			m.collect { |mi, i|
				var x = mi + add;
				var o = (x / n).floor;
				OnePole.kr((12 * o) + Index.kr(buf, base + (x - (n * o))) + octs[i] + post, coef)
			}
		};
		// Harmonic series: harmonic number m over the base p0 (60 + trans + the set's octaves); below 0: below the base
		harmonic = { |m, trans, octs|
			var base = 60 + trans;
			m.collect { |mi, i|
				var p0 = octs[i] + base;
				(p0 + (12 * mi.abs.max(1e-9).log2 * mi.sign)).clip(-127, 127)
			}
		};
		// Key map: index + add (semitones) -> the note the table gives the nearest key (a half to the even one), its fraction kept
		keymap = { |m, add, buf, base, octs, whole|
			m.collect { |mi, i|
				var x0 = mi + add, x = Select.kr(whole, [x0, (x0 + 0.0001).floor]);      // (Whole keys: the key below)
				var lo = x.floor;
				var xr = Select.kr(((x - lo) - 0.5).abs < 0.0002, [(x + 0.5).floor, 2 * ((lo + 1) * 0.5).floor]);
				var c = (xr - (12 * (xr / 12).floor)).clip(0, 11);
				x + Index.kr(buf, base + c) - c + octs[i]
			}
		};
		// the step each set is on: its table (address, size), inversion and root
		stepOf = { |s, step, field| Select.kr(step, (0 .. 7).collect { |k| pseq[6 + (8 * k) + (4 * s) + field] }) };
		oAddr = stepOf.(0, oscStep, 0); oSize = stepOf.(0, oscStep, 1); oKey = stepOf.(0, oscStep, 2); oTr = stepOf.(0, oscStep, 3);
		cAddr = stepOf.(1, combStep, 0); cSize = stepOf.(1, combStep, 1); cKey = stepOf.(1, combStep, 2); cTr = stepOf.(1, combStep, 3);
		oBuf = buffer.(oAddr); cBuf = buffer.(cAddr);
		// (post: + the played note once more with Key follow 2, \pset slot 10)
		noteRaw = pitch - 60;
		oscSeq = tone.(oscM, oscKey + os.(7) + gtr + monoTrans + oKey, oBuf[0], oBuf[1], oSize, oscOct, oTr + oscTr + (noteRaw * os.(10)), glissCoef.(os.(23)));
		combSeq = tone.(combM, combKey + cs.(7) + gtr + oscTr + cKey, cBuf[0], cBuf[1], cSize, combOct, cTr + (noteRaw * cs.(10)), glissCoef.(cs.(23)));
		oscTM = [oscSeq, harmonic.(oscM, os.(7), oscOct), keymap.(oscM, 60 + (os.(7) + monoTrans) + gtr, oBuf[0], oBuf[1], oscOct, os.(11))].flop
			.collect { |x, i| Select.kr(oscMode, x) + poff[i] };
		combTM = [combSeq, harmonic.(combM, cs.(7), combOct), keymap.(combM, 60 + cs.(7) + gtr, cBuf[0], cBuf[1], combOct, cs.(11))].flop
			.collect { |x, i| Select.kr(combMode, x) + poff[24 + i] };
		// Played notes: the voice's own note in place of the set's law (and of the played note: what follows adds it, so it
		// is taken off here); tuning, detune and vibrato stay
		t = ext[0].round;
		oscTM = oscTM.collect { |x, i| Select.kr(InRange.kr(t, 0.5, 1.5) + (t > 2.5), [x, ext[16 + i] - (noteRel * (1 - gatetrns))]) };
		combTM = combTM.collect { |x, i| Select.kr(t > 1.5, [x, ext[16 + i] - (noteRel * (1 - gatetrns))]) };

		// ── detune (one draw per voice for both sets), Tr-Poly, the sum ──
		detDraw = vnum.collect { TRand.kr(-1, 1, redraw + oscTick) };
		oscDetTrig = redrawL + (oscTick * os.(24));
		combDetTrig = redrawL + (oscTick * cs.(24));
		oscDetAmt = detV.collect { |d| oscdet + os.(26) + d };      // (+ Detune Wide)
		combDetAmt = detV.collect { |d| combdet + cs.(26) + d };
		// (both laws from the same two draws per voice, made in the order they always were)
		vibs = { |amt, rate, rnd| vnum.collect {
			var r = Rand(0, 1), ens = r * rate, ph = Rand(0, 2pi);
			var s = amt * SinOsc.kr(Select.kr(pmot[2], [ens, rate * (1 + (((2 * r) - 1) * rnd))]), ph);
			Select.kr(pmot[2], [onepole.(s, 8.18), s])
		} };
		oscVib = vibs.(oscvib, oscvibrate, pmot[3].clip(0, 1));
		combVib = vibs.(combvib, combvibrate, pmot[4].clip(0, 1));
		// detune drawn once: the draw latched on the synth's first block only
		detOnce = pmot[5] > 0.5;
		onceTrig = Trig1.kr(started, ControlDur.ir);
		oscDetTrig = Select.kr(detOnce, [oscDetTrig, onceTrig]);
		combDetTrig = Select.kr(detOnce, [combDetTrig, onceTrig]);
		oscAdd = gp + oscpitch + (12 * oscoct8) + oscfine + (oscsinevib * SinOsc.kr(oscsinevibrate));   // (the sine: PolyComb 1.7's oscillator vibrato)
		combAdd = gp + combpitch + (12 * comboct8) + combfine + mOne.(\mcombpitch);
		oscDet = vnum.collect { |v, i| Latch.kr(detDraw[i], oscDetTrig) };      // the oscillators' detune draw (1.7's RingMod detunes by the same one)
		combDet = vnum.collect { |v, i| Latch.kr(detDraw[i], combDetTrig) };
		if(probe) { probeRest = [oscKey, combKey, oscTr, oscStep, combStep] };
		// Round pitch: the law + offset + detune rounded
		quant = { |x, q| Select.kr(q > 0, [x, (x / q.max(0.01)).round * q]) };
		oscQ = vnum.collect { |v, i| quant.(oscTM[i] + (oscDetAmt[i] * oscDet[i]), os.(27)) };
		combQ = vnum.collect { |v, i| quant.(combTM[i] + (combDetAmt[i] * combDet[i]), cs.(27)) };
		// PolycombBox's glide per voice (Lag, 60 dB time, at least 0.02 s): on what stays put between notes, the law + detune +
		// the played note + the pitch knobs, not on vibrato, LFO 2, DELTA or modulation. Added as (lagged - unlagged): with
		// the glide off the lag time is 0 and that is exactly 0. (No glide in the first blocks: a voice starts on its note.)
		settled = Sweep.kr(0, 1) > (2.5 * ControlDur.ir);
		oscGT = Select.kr((pmot[0] > 0) * settled, [0, pmot[0].max(0.02)]);
		combGT = Select.kr((pmot[1] > 0) * settled, [0, pmot[1].max(0.02)]);
		staticOf = { |p, oct, fn| (noteRel * (1 - gatetrns)) + transpose + gpitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24) + p + (12 * oct) + fn };
		oscS = staticOf.(oscpitch, oscoct8, oscfine);
		combS = staticOf.(combpitch, comboct8, combfine);
		glided = { |q, st, time| var x = q + st; Lag.kr(x, time) - x };
		[
			vnum.collect { |v, i| (oscQ[i] + oscAdd + (osclfo2 * u2[i]) + oscVib[i] + (oscdelta * delta[i]) + modPitch[i]) + glided.(oscQ[i], oscS, oscGT) },
			vnum.collect { |v, i| (combQ[i] + combAdd + (comblfo2 * u2[i]) + combVib[i] + (combdelta * delta[i]) + modPitch[i] + modComb[i]) + glided.(combQ[i], combS, combGT) },
			combTM,      // Damp2 reads the Resonator Pitch Set's own pitch: its law's output
			gp,          // the Global Pitch (the note counted from 60 + the knobs; the first voice's modulation): the SubOSC's pitch
			oscDet,
			os.(9), cs.(9)   // the lowest notes
		]
	}.value;
	oscPitch = pitchPart[0]; combPitch = pitchPart[1]; combPt = pitchPart[2]; gpAll = pitchPart[3]; oscDetDraw = pitchPart[4];
	oscLow = pitchPart[5]; combLow = pitchPart[6];
	// The probe build (~pitchProbe = true, never installed): every voice's pitches and what was drawn, into the buffer
	// \probebuf, one frame per quarter second of the synth's life (the last block of it)
	if(probe) {
		BufWr.kr(oscPitch ++ combPitch ++ probeU.asArray ++ probeOct.asArray ++ probeRest, \probebuf.kr(0),
			(Sweep.kr(0, 1) / 0.25).floor.clip(0, 63), 0);
	};
	// (each set's Lowest note: 0, or for the presets of PolyComb 1.7 .. 7, which let a voice fall far below pitch 0 with
	// negative steps, -140 / -37: an oscillator there is as good as standing still, and its comb's delay goes on up to one
	// second: so the legacy loop here, ReaktorComb.arLegacy)
	oscFreq = oscPitch.clip(oscLow, 135).midicps;
	combFreq = combPitch.clip(combLow, 135).midicps;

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
	// only the circuit that is heard runs (the others output zeros, their UGens idle: OceanodeAnalog's active inputs).
	// Heard: Comb2 where Select.ar(combtype, ...) takes the first input (below 1), Color up to 1.5, Loop 1.7 above
	comb2On = combtype < 1; colorOn = (combtype >= 1) * (1 - legacyComb);
	// Comb Mix LFO 1 by what it moves (Comb LFO 1 To)
	lfo1Mix = combmixlfo1 * (comblfo1to < 0.5); lfo1Wet = combmixlfo1 * InRange.kr(comblfo1to, 0.5, 1.5); lfo1Col = combmixlfo1 * (comblfo1to > 1.5);
	combOutL = Select.kr(combpostsat, [DC.kr(1e9), DC.kr(2), DC.kr(1)]);       // the Saturator's level: +-2 out at +-4 in (Classic: +-1 at +-2); off: far away
	// Off (PolycombBox sounds without a filter there): the filter is passed by, and told to rest (type -1)
	preOff = pretype > 5.5; postOff = posttype > 5.5;
	preSvfT = Select.kr(preOff, [pretype, -1]); preBoxT = Select.kr(preOff, [-1, pretype - 7]); postBoxT = Select.kr(postOff, [-1, posttype - 7]);
	shaperOn = InRange.kr(shaper, 0.5, 1.5);      // (the sine shaper computes only while chosen)
	trR = tremrand.clip(0, 1); trInv = 1 / tremround.clip(0.01, 1);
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
			fmamp + monoFm + (fmlfo2 * u2[i]) + (8 * of * (fmindex + mFm[i]).clip(0, 2)), (oscpw + 1) * 0.5);
		// the tremolos: a sine per voice at a random rate up to `rate`, through the ensemble's 8.18 Hz one-pole, times the LFO1 share
		var tre = { |depth, rate, share|
			onepole.((1 - depth) + (depth * (SinOsc.kr(Rand(0, 1) * rate, Rand(0, 2pi)) + 1) * 0.5), 8.18)
				* ((1 - share) + (share * u1[i]))
		};
		// the post tremolo: the ensemble's law or PolycombBox's (its depth and rate also follow the Trem Depth / Trem
		// Rate targets); both from the same two random draws per voice, made in the order the ensemble's always were
		var trePost = { |depth, rate, share|
			var r = Rand(0, 1), ens = r * rate, ph = Rand(0, 2pi);
			var box = rate * (1 + (((2 * r) - 1) * trR));
			var s = SinOsc.kr(Select.kr(tremlaw, [ens, box]), ph);
			var w = (s * trInv).clip(-1, 1);
			Select.kr(tremlaw, [onepole.((1 - depth) + (depth * (s + 1) * 0.5), 8.18), 1 - (((w + 1) * 0.5) * depth.clip(0, 1))])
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
		preF = (precut + mPre[i] + monoPre + (premod1 * u1[i]) + (premod2 * u2[i])).clip(0, 136).midicps;
		x = Select.ar(preOff, [ReaktorSVF4.ar(x, preF, preres, preSvfT), PolyCombBoxFilter.ar(x, preF.clip(20, 20000), preres, preBoxT)]);
		x = x * tre.(pretrem, pretremrate, pretremlfo1);
		// Comb2 (its input low-pass is Reaktor's HP/LP 1-Pole at 3464 Hz: y += w (x - y) with w = 2 pi f / SR, which is 4775 Hz in effect)
		xin = OnePoleGate.ar(x, 1 - (2pi * 3464 * SampleDur.ir), comb2On);
		xin = xin - OnePoleGate.ar(xin, exp(-2pi * 8.18 * SampleDur.ir), comb2On);
		y = ReaktorComb2.arExact(xin, combFreq[i] * p2fErr.(pr).midiratio, combgain, lpA, 131.7, combshelf, comb2On);
		wA = y - OnePoleGate.ar(y, exp(-2pi * 8.18 * SampleDur.ir), comb2On);
		// Color (its output is the delayed signal, the ensemble's wet tap)
		// (Comb Extra Samples: PolyComb 6 .. 8 set the line to the whole period, so the loop is that much longer)
		wB = ReaktorColorComb.arSat(x, combFreq[i] / (1 + (combextra * combFreq[i] * SampleDur.ir)), combfb, (127 - col).clip(0, 140).midicps, 0, satL, colorOn);
		w = Select.ar(combtype, [wA, wB]);
		w = w * ((1 - lfo1Wet) + (lfo1Wet * u1[i]));      // (PolyComb 8) LFO 1 on the wet signal
		// dry / wet: the position times its LFO1 and LFO2 shares; then Damp2 on the whole voice
		m = ((mixV[i] + monoMix) * ((1 - lfo1Mix) + (lfo1Mix * u1[i])) * ((1 - combmixmod) + (combmixmod * u2[i]))).clip(0, 1);
		// (1.7) the comb loop with its own dry / wet mix and the Saturator after it
		wC = ReaktorComb.arLegacy(x, combFreq[i], combfb, satL, m, combOutL, mixlaw, combextra, combdc, legacyComb);
		// (the ensemble's Crossfade module, measured: dry cos, wet sin of the position's quarter turn)
		x = Select.ar(mixlaw, [(x * (1 - m)) + (w * m), (x * (m * 0.5pi).cos) + (w * (m * 0.5pi).sin)]);
		x = Select.ar(legacyComb, [x, wC]);
		x = x * (1 - (combkey * (combPt[i].clip(36, 96) - 36) / 60));
		// POST-CUT: cutoff + LFO2 + LFO1 + envelope + mono LFO; "rndm": the voice's own place between the six outputs
		xs = x;
		postF = (20 + (100 * cutV[i]) + (postmod2 * u2[i]) + (postmod1 * u1[i]) + (postenv * penv) + monoCut + (postdelta * delta[i])).clip(0, 136).midicps;
		x = ReaktorSVF4.arMix(x, postF, resV[i], Select.kr(postOff, [Select.kr(postrnd, [posttype, TRand.kr(0, 5, redraw)]), -1]));
		x = Select.ar(postOff, [x, PolyCombBoxFilter.ar(xs, postF.clip(20, 20000), resV[i], postBoxT)]);
		x = x * ((1 - presatlfo1) + (presatlfo1 * u1[i]));     // (1.7) LFO 1 into the saturator
		xs = x.clip(-4, 4);
		xs = xs * (1 - (xs.abs / 8));                   // the ensemble's Saturator: +-2 out at +-4 in
		// or PolycombBox's sine shaper (dry / sin(x drive), equal power), or nothing
		x = Select.ar(shaper, [xs, PolyCombShaper.ar(x, drive.clip(0, 30), (shapermix.clip(0, 1) * 2) - 1, shaperOn), x]);
		x * trePost.(posttrem + mTD[i], posttremrate + mTR[i], posttremlfo1) * ((v <= nvoices) * modLvl[i]) / nvoices   // (modLvl: the voice's Level / Amp modulation)
	};

	// ── each voice at a random place along the outputs (from the first, as far as `stereo`), drawn again on every
	//    note; linear between the two outputs it falls between, as the ensemble's panner ──
	// (Box spread, PolycombBox's: voice V at a fixed place, Stereo wide, + the Pan target; equal power (Pan2's law) on
	// two outputs, PanAz's (width 2) around the ring on more; the voices at 1 / sqrt(max(Voices / outputs, 1))
	// instead of 1 / Voices. The gains at control rate.)
	boxPan = panlaw > 2.5;
	boxGains = {
	var comp = nvoices / (nvoices / n).max(1).sqrt;      // (the voice is already / Voices)
	var den = (nvoices - 1).max(1), half = 0.5 * (nvoices < 1.5);   // (one voice: in the middle)
	vnum.collect { |v, i|
		var t = ((v - 1) + half) / den;
		case
		{ n == 1 } { [comp] }
		{ n == 2 } {
			var a = (0.5 + ((t - 0.5) * stereo) + mPan[i]).clip(0, 1) * 0.5pi;
			[a.cos * comp, a.sin * comp]
		}
		{ true } {
			var pos = (((v - 1) / nvoices * stereo) + mPan[i]) * n + 1;    // PanAz: pos x 2 x 0.5 x outputs + width / 2
			n.collect { |c|
				var cp = (pos - c) * 0.5;
				cp = cp - ((n / 2) * (cp / (n / 2)).floor);
				(cp < 1) * (cp * pi).sin * comp
			}
		}
	} }.value;
	outs = Mix(vnum.collect { |v, i|
		var p = TRand.kr(0, 1, redraw) * (n - 1).max(0) * stereo;
		// (1.7) the stereo panner: V / Voices along the first two outputs, moved by a draw -Stereo .. Stereo; a place
		// beyond either output comes back by as much (measured: no voice ever sits on an output because of it)
		if(n > 1) { p = Select.kr(panlaw, [p, ((v / nvoices) + (TRand.kr(-1, 1, panTrig) * stereo)).fold(0, 1)]) };
		n.collect { |c| sig[i] * Select.kr(boxPan, [if(n > 1) { (1 - (p - c).abs).max(0) } { 1 }, boxGains[i][c]]) }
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
	// the outputs' 8.18 Hz high-pass; Box spread: PolycombBox's LeakDC (0.995), which is x - OnePole(x, 0.995) over 0.995
	hpCoef = Select.kr(boxPan, [exp(-2pi * 8.18 * SampleDur.ir), 0.995]);
	outs = (outs - OnePole.ar(outs, hpCoef)) * Select.kr(boxPan, [1, 1 / 0.995]);
	Out.ar(OceanodeOutput.kr(\out), outs.asArray);
}, description: "The Reaktor PolyComb 10 ensemble's voice chain: 24 voices (eight sources) and resonators on a scale, two comb circuits", category: "Source/Special");
)
