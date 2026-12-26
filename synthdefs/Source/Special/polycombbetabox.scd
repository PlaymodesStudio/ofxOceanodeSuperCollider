(
// PolycombBetaBox — the signal path of the Reaktor ensemble PolyComb 10 ("espills quad cristalls"), voice for voice,
// decoded from the ensemble's structure and checked against renders of the ensemble (tools/sandglassdust). It is its own
// synth and leaves PolyCombBox alone. 24 voices, one played note; per voice:
//
//   source (8 of them) -> shaper -> x Osc Level x key scaling -> PRE-CUT (Reaktor's Multi/LP 4-Pole, any of its six outputs)
//   -> pre tremolo x Pre Level -> resonator (dry / wet) x Damp2 -> POST-CUT (same filter; cutoff envelope) -> x Saturator
//   -> saturator -> post tremolo -> / voices -> random place on the outputs (linear panning)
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
//   its resonator), the Osc Pitch / Comb Pitch targets and a slow sine per voice. The node computes the static part (scPolycombBetaPitch.h); the
//   presets of the older ensembles (PolyComb 1.7 .. 7) come in through its migration, voice for voice.
// Modulators: none of its own since 2026-12-25. The ensemble's POLY LFO 1 / 2 and MONO LFO 1 / 2 are the node's shared
//   modulation (scModulation LFOs in ModLfoXE, routed by its matrix to the targets read below: \mpostcut, \moscpitch ...);
//   the node converts an older sound's LFO settings into them (scPolycombBetaBox.h migrateLfos, tools/polycombbeta/
//   lfobanks.py). DELTA is a source of the node's (PolycombBetaDelta in polycombBetaParts.scd) reading two of those
//   LFOs; its controls stay here so the node has them. The generic node "SC PolycombBetaBox*" (\modon 0) plays the
//   chain without any of it.
// Vib A / Vib F / Fine / Bend / Detune are the ensemble's Global Pitch knobs in their own 0..1 ranges.
// PolycombBox's engine (tools/polycombbeta/santi1/REPORT.md; the node's Engine chip sets these switches together, each
//   at the ensemble's behaviour by default, so every older sound plays as before): sources SuperSaw / White (each voice
//   its own) / Dust (Osc Wave 9 / 10 / 11, PolyCombOsc), FM Index (+ 8 x index x the voice's Hz of FM depth),
//   PolycombBox's Classic and 1.7 filters at PRE-CUT / POST-CUT or none (Pre / Post Type "Off", "Box ...":
//   PolyCombBoxFilter), the Classic comb's output saturator (Comb Post Saturator "Classic" on Loop 1.7), the sine
//   shaper or no saturator (Shaper), PolycombBox's tremolo law (Trem Law), its fixed equal-power spread with LeakDC
//   (Pan Law "Box spread"), its pitch motion (\pmot: per-voice glide, detune drawn once, its vibrato law), per-voice
//   targets FM / Pan / Trem Depth / Trem Rate (\mbox) and \modon 3 (voice V reads channel V - 1). 2026-12-26: its amp
//   envelope (Amp Law: Env.adsr with curves), Gate Level (the gate's level scales the note), Voice Gates (the node's voice
//   synths only: PolycombBetaVoiceEnv), Comb Own Detune (Comb Detune) and Comb Damp, its Sub (Sub Law), and the end
//   stage in one unit (PolyCombEnd: only the chosen of Saturator / sine shaper / nothing runs).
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
	var combtype, combgain, combfb, combshelf, color, combmix, combkey, mixlaw;
	var osckey, osclevel, pitchPart, first;
	var precut, postres;
	var pretrem, pretremrate, posttrem, posttremrate;
	var gateK, redraw, onepole;
	var oscPitch, combPitch, oscFreq, combFreq;
	var sig, x1, wetA, wetB, wet, mix, pre, post, pos, outs, env;
	var oscwave, oscshape, oscpw, fmratio, fmamp, velocity, voices, stereo, decay, sustain, ampcurve;
	var pretype, preres, posttype, postenv, postenva, postenvd, postenvs, postenvr, postrnd;
	var combsat, combPt;
	var mPostCut, mOscPitch, mFmDepth, mOscLevel, mPreLevel, mCombWet, mCombColor, mSat, mPwm, mRing;
	var vel, nvoices, adsr, penv, pw, shapeExp, fmFreqRatio, satL, p2fErr, oscErrOn;
	var modon, mIn, mPitch, mCut, mPre, mRes, mMix, mComb, mDet, mVib, mLevel, mAmp;
	var modOn, modCh, mOne, cutV, detV, vibaV, resV, mixV, modGain, modLvl;
	var combpostsat, combextra, combdc, combOutL, ringamt, ringratio, ringshape, ringdet, ringExp;
	var oscsinevib, oscsinevibrate, sublevel, suboct, subsemi, panlaw, panTrig;
	var legacyComb, gpAll, subSine, oscDetDraw;
	var started, gateRise, redrawL, gatetrns, oscLow, combLow;
	var subrelease, outgain;
	var shaper, drive, shapermix, preOff, postOff, xs;
	var tremlaw, tremrand, tremround, preF, postF, comb2On, colorOn;
	var fmindex, mBox, mFm, mPan, mTD, mTR, boxPan, boxGains, hpCoef, shaperOn, trR, trInv, preSvfT, preBoxT, postBoxT;
	var osc2on, osc2wave, osc2mix, osc2pitch, osc2ratio;
	var amplaw, ampca, ampcd, ampcr, gatelevel, voicegates, combowndet, combdamp;
	var sublaw, subtrans, subatk, subdec, subsus, subrel, subca, subcd, subcr, subvelsens;
	var ampK, ampE, velA, subOn, subE, subA, subG, onV;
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
	osckey = f.(\osckey, 0.46, 0, 1);                // source level 1 - osckey * pitch / 127
	osclevel = f.(\osclevel, 1, 0, 4);               // source level into the chain (1 = the ensemble's; the saturator after the post filter depends on it)
	// Source 2 (2026-12-26): a second source per voice, for PolycombBox's mixed sources (SuperSaw + White). Off: nothing of it
	// runs (PolyCombOsc.arMix: inactive, it passes the first source as it is)
	osc2on = OceanodeParameterDropdown.kr(\osc2on, 0, 1, "Off:On").asArray[0];
	osc2wave = OceanodeParameterDropdown.kr(\osc2wave, 10, 1, "Saw:SawFM:Pulse:Triangle:Sine:Noise:Geiger:Impulse:2 Saws:SuperSaw:White:Dust").asArray[0];   // the second source's wave; it shares PW, the Osc Shaper's curve and FM with the first
	osc2mix = f.(\osc2mix, 0.5, 0, 1);               // linear: the first source x (1 - this) + the second x this (Osc Level after both)
	osc2pitch = f.(\osc2pitch, 0, -24, 24);          // the second source's semitones from the voice's pitch (its FM moves with it)

	pretype = OceanodeParameterDropdown.kr(\pretype, 2, 1, "HP2:BP2:LP2:BP4:BL4:LP4:Off:Box LP:Box HP:Box BP:Box Notch:Box LP12:Box LP24:Box HP12:Box HP24:Box BP2:Box BP4:Box BL4:Box Notch4:Box 1.7 LP:Box 1.7 HP:Box 1.7 BP:Box 1.7 Notch:Box 1.7 LP12:Box 1.7 LP24:Box 1.7 HP12:Box 1.7 HP24:Box 1.7 BP2:Box 1.7 BP4:Box 1.7 BL4:Box 1.7 Notch4").asArray[0];   // the filter's output (HP2 .. LP4); Off: no filter; Box ...: PolycombBox's filters (Classic, then its 1.7 model), PolyCombBoxFilter
	precut = f.(\precut, 107, 0, 135);
	preres = f.(\preres, 0, 0, 0.98);
	posttype = OceanodeParameterDropdown.kr(\posttype, 2, 1, "HP2:BP2:LP2:BP4:BL4:LP4:Off:Box LP:Box HP:Box BP:Box Notch:Box LP12:Box LP24:Box HP12:Box HP24:Box BP2:Box BP4:Box BL4:Box Notch4:Box 1.7 LP:Box 1.7 HP:Box 1.7 BP:Box 1.7 Notch:Box 1.7 LP12:Box 1.7 LP24:Box 1.7 HP12:Box 1.7 HP24:Box 1.7 BP2:Box 1.7 BP4:Box 1.7 BL4:Box 1.7 Notch4").asArray[0];
	postrnd = OceanodeParameterDropdown.kr(\postrnd, 0, 1, "Off:On").asArray[0];   // "rndm": each voice its own place between the six filter types, drawn again on every note
	postres = f.(\postres, 0.42, 0, 1);
	postenv = f.(\postenv, 0, -100, 100);            // semitones x the cutoff envelope (one for all voices, peak = velocity / 127)
	postenva = f.(\postenva, 1, 0.001, 10);          //   its attack, seconds (a straight line)
	postenvd = f.(\postenvd, 0.282, 0.001, 10);      //   decay: time constant of the fall to its sustain
	postenvs = f.(\postenvs, 1, 0, 1);
	postenvr = f.(\postenvr, 0.501, 0.001, 10);      //   release: time constant
	pretrem = f.(\pretrem, 0.76, 0, 1);
	pretremrate = f.(\pretremrate, 5.75, 0, 20);     // each voice at a random rate up to this
	posttrem = f.(\posttrem, 0.7, 0, 1);
	posttremrate = f.(\posttremrate, 2.75, 0, 20);

	// ── PolyComb 1.7 (and 6 / 7): what the older ensembles had and today's has not (see the LEGACY block); all off by default ──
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
	// DELTA, the node's source "Delta" (PolycombBetaDelta, polycombBetaParts.scd; not played here): per voice gain / 4 x
	// low-pass(|x(t) - x(t - time)|), x = LFO A x Delta LFO 1 + LFO B x Delta LFO 2 (two of the node's LFOs); routed by
	// the matrix (Post Cut, Osc Pitch, Comb Pitch)
	f.(\deltalfo1, 0, 0, 1);
	f.(\deltalfo2, 1, 0, 1);
	f.(\deltatime, 1, 0, 1);                         // seconds (also the low-pass: 1 / time Hz)
	f.(\deltagain, 0, 0, 10);
	f.(\deltapow, 1, 0, 10);                         //   (PolyComb 6) DELTA to this power
	f.(\deltalp, 0, 0, 10);                          //   (PolyComb 6) Hz of a low-pass on DELTA (0: none)
	// ── PolyComb 6 / 7 / 8 (see the LEGACY block): what those versions had beyond 1.7; all off by default ──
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
	// ── PolycombBox's amp, gates, resonator and sub (2026-12-26; each off by default: the ensemble's behaviour) ──
	amplaw = OceanodeParameterDropdown.kr(\amplaw, 0, 1, "Ensemble:PolycombBox").asArray[0];   // the amp envelope: the ensemble's (a straight attack, decay / release as time constants) or PolycombBox's Env.adsr (Attack / Decay / Release in seconds, the three curves below)
	ampca = f.(\ampca, -4, -12, 12);               //   PolycombBox: the attack's curve (0 a straight line, below 0 fast then slow)
	ampcd = f.(\ampcd, -4, -12, 12);               //   the decay's curve
	ampcr = f.(\ampcr, -4, -12, 12);               //   the release's curve
	gatelevel = OceanodeParameterDropdown.kr(\gatelevel, 0, 1, "Off:On").asArray[0];   // PolycombBox: the gate's level (a gate rising to 0.2 plays at 0.2, held from its rising edge) scales the amp envelope (the node then sends the level, not 1)
	// PolycombBox: every voice its own gate and its own amp envelope. The polycombBetaBox node's voice synths only
	// (polycombBetaParts.scd: PolycombBetaVoiceEnv, made while it is on, from the node's per-voice gates); this synth has
	// one gate and plays one envelope for all voices
	voicegates = OceanodeParameterDropdown.kr(\voicegates, 0, 1, "Off:On").asArray[0];
	combowndet = f.(\combowndet, 0, 0, 1);         // PolycombBox's Comb Detune: each resonator voice a second random -this .. this semitones of its own, drawn once (on top of the set's detune)
	combdamp = f.(\combdamp, 0, 0, 0.99);          // PolycombBox's Comb Damp (Loop 1.7): a one-pole low-pass in the loop (0: none)
	sublaw = OceanodeParameterDropdown.kr(\sublaw, 0, 1, "1.7:PolycombBox").asArray[0];   // SubOSC: PolyComb 1.7's (a sine following each output's peak) or PolycombBox's Sub (a sine at the played note + Sub Transpose, its own envelope, Sub Level x Level, placed as the voices)
	subtrans = f.(\subtrans, -12, -96, 96);        //   PolycombBox's Sub: semitones from the played note
	subatk = f.(\subatk, 0.01, 0.001, 10);         //   its envelope (Env.adsr, seconds)
	subdec = f.(\subdec, 0.5, 0.001, 10);
	subsus = f.(\subsus, 1, 0, 1);
	subrel = f.(\subrel, 0.5, 0.001, 20);
	subca = f.(\subca, -4, -12, 12);
	subcd = f.(\subcd, -4, -12, 12);
	subcr = f.(\subcr, -4, -12, 12);
	subvelsens = f.(\subvelsens, 0.5, 0, 1);       //   how much the note's level sets its level (PolycombBox's Vel Sens)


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
	// the targets that took over the ensemble's LFO destinations (2026-12-25), each in its own units, added where the
	// LFO's amount was: Post Cut (semitones on POST-CUT, not held like Cut), Osc Pitch (semitones on the oscillators),
	// FM Depth (Hz), Osc Level (added to it), Pre Level / Comb Wet / Saturator (factors 1 + x, at least 0: the level after
	// PRE-CUT and its tremolo, the wet signal, the level into the saturator), Comb Color, PWM (added to PWm), Ring Mod.
	// A "share" of an LFO is a route Down: amount x (LFO - 1), the LFO's top leaving the sound as it is
	mPostCut = mIn.(\mpostcut); mOscPitch = mIn.(\moscpitch); mFmDepth = mIn.(\mfmdepth); mOscLevel = mIn.(\mosclevel);
	mPreLevel = mIn.(\mprelevel); mCombWet = mIn.(\mcombwet); mCombColor = mIn.(\mcombcolor); mSat = mIn.(\msat);
	mPwm = mIn.(\mpwm); mRing = mIn.(\mring);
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



	// ══ PITCH: one law (PolyComb 10's), from the node's pitch map (src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h) ═══
	// The pitch of voice V (1 .. Voices), for the oscillator and for the resonator, each from its own map:
	//   index   the node's place of the voice (\pgeo: Ramp / Triangle / Sinus over the voices, rounded) x Step + a random
	//           0 .. Random x u (u drawn again on every note, and on every tick of the oscillators' clock with "random index
	//           on clock"); Reverse: Step x Voices - index; modulo 128, rounded, rounded to Group. Custom: + the voice's own
	//           step (\pgeo) x Step, as it is (a fraction or a negative step stays). Step (at least 0 for the shapes) gets the
	//           Mono LFO's "Interval" (12 x LFO) on the oscillators' map.
	//   law     Scale steps: index + Shift + key (+ the step's inversion, + the oscillators' random transpose for the
	//             resonators) is a degree of the step's table: 12 x its octave + the table's semitones + 12 x Octave + the
	//             random octave + the step's root (+ the oscillators' random transpose for the oscillators, and for the
	//             resonators with "in semitones", \pset slot 63, instead of on their index; + the played note once more
	//             with Key follow 2), through the Gliss low-pass.
	//           Harmonic series: the index is a harmonic number over 60 + Shift + the set's octave and random octave:
	//             + 12 log2|index| (a negative index sounds below the base, 0 the base), held in -127 .. 127.
	//           Key map: index + 60 + Shift (semitones) lands on what the table gives its key (the nearest of the 12, a half
	//             to the even one; a fraction is kept; with Whole keys the key below, the fraction dropped), + 12 x Octave
	//             + the random octave.
	//           The Mono LFO's "Transpose" (24 x LFO) moves the oscillators' index (scale degrees / key map semitones), and
	//           the resonators' too with \pseq slot 4.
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
	//   degrees. Random transpose: U(-T, T) rounded to a multiple of its Q, semitones (also added to the resonator's index,
	//   or with "in semitones" after their scale); up only |x| or down only -|x| with \pset slot 31 (POLYCOMB 2025's abs).
	//   A value that is never drawn again (step off) is what the ensemble drew when it was loaded: the "Draw" controls
	//   (defaults: what the offline renders of the ensemble always give: one octave up on both sets, resonator key + 2).
	pitchPart = {
		var gpitch, glide, oscpitch, oscoct8, oscfine, oscdet, oscvib, oscvibrate;
		var combpitch, comboct8, combfine, combdet, combvib, combvibrate;
		var monoTrans, monoInterval;
		var ext, tabs, tab, dtab, pgeo, poff, pset, pseq, ptab, os, cs, gatetrns, oscMode, combMode;
		var glissCoef, mapping, octaves, tone, harmonic, keymap, vibs, stepOf, buffer;
		var gp, oscTick, combTick, combLen, combStep, combWrap, t;
		var oscM, combM, oscOct, combOct, oscKey, oscTr, combKey, oscSeq, combSeq, oscTM, combTM;
		var detDraw, oscDetTrig, combDetTrig, oscDetAmt, combDetAmt, oscVib, combVib, oscAdd, combAdd, oscDet;
		var noteRel, gtr, combDet, noteRaw, quant;
		var pmot, glideOn, settled, oscGT, combGT, detOnce, onceTrig, oscQ, combQ, oscS, combS, staticOf, glided;
		var vibSin, modPitch, modComb, oscLen, oscStep, oscWrap, noteDrawO, noteDrawC;
		var oAddr, oSize, oKey, oTr, cAddr, cSize, cKey, cTr, oBuf, cBuf;
		var follow, combRound, combShiftT, trDeg, trSemi;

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
		//          (semitones, added to the set's Detune) | 27 round pitch | 28 the resonators follow the oscillators (resonators' set
		//          only) | 29 1 - the random octave's chance (0: every voice takes it) | 30 random octave direction (0 up, 1 down, 2 either) |
		//          31 the oscillators' set: the random transpose's direction (0 either way, 1 up only, 2 down only); the resonators'
		//          set: 1 the oscillators' random transpose moves them in semitones after their scale, 0 in degrees of their index
		//   \pseq  0 beats per tick of the resonators' clock | 1 of the oscillators' clock | 2 Gate Trans | 3 the Harmony step
		//          held to be heard (step + 1; 0: the steps run) | 4 the Transpose target moves the resonators' index too | 5 spare |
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
		oscdet = f.(\oscdet, 0.16, 0, 1);              // "det": each voice a random -1..1 times this (+ Detune Wide), semitones
		oscvib = f.(\oscvib, 0.14, 0, 2);              // Tr-Poly: each voice's own slow pitch sine, semitones
		oscvibrate = f.(\oscvibrate, 1.375, 0, 20);    //   each voice at a random rate up to this, Hz
		combpitch = f.(\combpitch, 0, -12, 12);
		comboct8 = f.(\comboct8, 0, -8, 8);
		combfine = f.(\combfine, 0, -1, 1);
		combdet = f.(\combdet, 0.14, 0, 1);
		combvib = f.(\combvib, 0.12, 0, 2);
		combvibrate = f.(\combvibrate, 1.5625, 0, 20);

		// the Transpose and Interval targets (the ensemble's Mono LFO "trans" / "interval"), the first modulation voice's:
		// the oscillators' index (scale degrees / key map semitones) and their map's Step (semitones)
		monoTrans = mOne.(\mtranspose);
		monoInterval = mOne.(\minterval);

		// ── the played note and the Global Pitch (the note counted from 60) ──
		noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
		gp = (noteRel * (1 - gatetrns))
			+ transpose + mOne.(\mpitch) + gpitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24)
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
		// 12 x (octave + random octave) per voice; before the first draw the random octave is `frozen`. A draw goes up
		// (|round(U(-R, R))|, as always), down (its negative) or either way (round(U(-R, R))): `dir`, \pset slot 30. With
		// a chance below 1 (\pset slot 29 holds 1 - PolyComb 8's Chance) each voice takes a drawn octave only when its coin says so,
		// a coin per voice tossed on every draw (CoinGate: no draw at all while the chance is 1, so the random sequence of
		// everything else stays as it was). A draw in the synth's first block is the TRand made then (its trigger is
		// already high): that block's coin is tossed one block later, on `started`'s edge.
		octaves = { |oct, rnd, trig, poly, frozen, skip, dir|
			var has = SetResetFF.kr(trig, 0);
			var draw = { var x = TRand.kr(rnd.neg, rnd, trig).round; Select.kr(dir, [x.abs, x.abs.neg, x]) };
			var common = Select.kr(has, [frozen, draw.value]);
			var own = poly * has, base = 12 * oct;
			var chance = 1 - skip, coinOn = skip > 0, coinTrig = trig * coinOn, firstTrig = Trig1.kr(started, ControlDur.ir) * coinOn;
			vnum.collect {
				var r = Select.kr(own, [common, draw.value]);
				var takes = Select.kr(Latch.kr(1, coinTrig), [Latch.kr(CoinGate.kr(chance, firstTrig) > 0, firstTrig),
					Latch.kr(CoinGate.kr(chance, coinTrig) > 0, coinTrig)]);
				r = Select.kr(coinOn * has, [r, r * takes]);
				if(probe) { probeOct.add(r) }; (12 * r) + base }
		};
		// (the oscillator's clock with more than one step draws at the step back to the first, as the resonator's; the
		// resonators' random key "on the clock" on every tick of theirs; "on every note": on every note too)
		// (made in this order so that scsynth runs the random draws in the order the builds before the pitch map did:
		// with the server's generator seeded, the null renders compare them sample for sample)
		t = combTick * (combWrap + cs.(19)).min(1);
		combKey = Select.kr(SetResetFF.kr(t, 0), [cs.(18), TRand.kr(cs.(17).neg, cs.(17), t).round]);
		t = oscTick * (os.(19) + oscWrap).min(1);
		oscKey = TRand.kr(os.(17).neg, os.(17), t).round * SetResetFF.kr(t, 0);
		oscOct = octaves.(os.(8), os.(12), (oscTick * (os.(14) + oscWrap).min(1)) + noteDrawO, os.(15), os.(13), os.(29), os.(30));
		t = (oscTick * (os.(22) + oscWrap).min(1)) + noteDrawO;
		oscTr = TRand.kr(os.(20).neg, os.(20), t).round(os.(21));
		oscTr = Select.kr(os.(31), [oscTr, oscTr.abs, oscTr.abs.neg]) * SetResetFF.kr(t, 0);      // (up only / down only: \pset slot 31)
		combOct = octaves.(cs.(8), cs.(12), (combTick * (cs.(14) + combWrap).min(1)) + noteDrawC, cs.(15), cs.(13), cs.(29), cs.(30));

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
		// (\pseq slot 3: the window holds a Harmony step to be heard, step + 1; 0: the steps run. Only the tables read it: the
		// clocks, and the draws on a step's return, run on underneath, so the random draws keep their order)
		t = [Select.kr(pseq[3] > 0.5, [oscStep, (pseq[3] - 1).clip(0, oscLen - 1)]), Select.kr(pseq[3] > 0.5, [combStep, (pseq[3] - 1).clip(0, combLen - 1)])];
		oAddr = stepOf.(0, t[0], 0); oSize = stepOf.(0, t[0], 1); oKey = stepOf.(0, t[0], 2); oTr = stepOf.(0, t[0], 3);
		cAddr = stepOf.(1, t[1], 0); cSize = stepOf.(1, t[1], 1); cKey = stepOf.(1, t[1], 2); cTr = stepOf.(1, t[1], 3);
		oBuf = buffer.(oAddr); cBuf = buffer.(cAddr);
		// (post: + the played note once more with Key follow 2, \pset slot 10)
		noteRaw = pitch - 60;
		oscSeq = tone.(oscM, oscKey + os.(7) + gtr + monoTrans + oKey, oBuf[0], oBuf[1], oSize, oscOct, oTr + oscTr + (noteRaw * os.(10)), glissCoef.(os.(23)));
		// the resonators: Shift (+ the Transpose target with \pseq slot 4); the oscillators' random transpose on their index
		// (degrees) or, with \pset slot 63, after their scale (semitones). Selects in the places the terms always had, so
		// the sums add in the order they always did (with both switches off: the same numbers, bit for bit)
		combShiftT = Select.kr(pseq[4], [cs.(7), cs.(7) + monoTrans]);
		trDeg = Select.kr(cs.(31), [oscTr, 0]); trSemi = Select.kr(cs.(31), [0, oscTr]);
		combSeq = tone.(combM, combKey + combShiftT + gtr + trDeg + cKey, cBuf[0], cBuf[1], cSize, combOct, cTr + (noteRaw * cs.(10)) + trSemi, glissCoef.(cs.(23)));
		oscTM = [oscSeq, harmonic.(oscM, os.(7), oscOct), keymap.(oscM, 60 + (os.(7) + monoTrans) + gtr, oBuf[0], oBuf[1], oscOct, os.(11))].flop
			.collect { |x, i| Select.kr(oscMode, x) + poff[i] };
		combTM = [combSeq, harmonic.(combM, cs.(7), combOct), keymap.(combM, 60 + combShiftT + gtr, cBuf[0], cBuf[1], combOct, cs.(11))].flop
			.collect { |x, i| Select.kr(combMode, x) + poff[24 + i] };
		// Played notes: the voice's own note in place of the set's law (and of the played note: what follows adds it, so it
		// is taken off here); tuning, detune and vibrato stay
		t = ext[0].round;
		oscTM = oscTM.collect { |x, i| Select.kr(InRange.kr(t, 0.5, 1.5) + (t > 2.5), [x, ext[16 + i] - (noteRel * (1 - gatetrns))]) };
		combTM = combTM.collect { |x, i| Select.kr(t > 1.5, [x, ext[16 + i] - (noteRel * (1 - gatetrns))]) };
		// Follow the oscillators (\pset slot 28 of the resonators): each resonator voice plays its oscillator voice's note,
		// what the oscillators' map makes of it (law, steps, draws, scale glide, offset, played notes), then the
		// oscillators' Round pitch, voice glide and Lowest note; the resonators' own tuning, detune and vibrato after it
		follow = cs.(28) > 0.5;
		combTM = combTM.collect { |x, i| Select.kr(follow, [x, oscTM[i]]) };
		combRound = Select.kr(follow, [cs.(27), os.(27)]);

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
		combQ = vnum.collect { |v, i| quant.(combTM[i] + (combDetAmt[i] * combDet[i]), combRound) };
		// PolycombBox's glide per voice (Lag, 60 dB time, at least 0.02 s): on what stays put between notes, the law + detune +
		// the played note + the pitch knobs, not on vibrato, LFO 2, DELTA or modulation. Added as (lagged - unlagged): with
		// the glide off the lag time is 0 and that is exactly 0. (No glide in the first blocks: a voice starts on its note.)
		settled = Sweep.kr(0, 1) > (2.5 * ControlDur.ir);
		oscGT = Select.kr((pmot[0] > 0) * settled, [0, pmot[0].max(0.02)]);
		t = Select.kr(follow, [pmot[1], pmot[0]]);
		combGT = Select.kr((t > 0) * settled, [0, t.max(0.02)]);
		staticOf = { |p, oct, fn| (noteRel * (1 - gatetrns)) + transpose + gpitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24) + p + (12 * oct) + fn };
		oscS = staticOf.(oscpitch, oscoct8, oscfine);
		combS = staticOf.(combpitch, comboct8, combfine);
		glided = { |q, st, time| var x = q + st; Lag.kr(x, time) - x };
		[
			vnum.collect { |v, i| (oscQ[i] + oscAdd + mOscPitch[i] + oscVib[i] + modPitch[i]) + glided.(oscQ[i], oscS, oscGT) },
			vnum.collect { |v, i| (combQ[i] + combAdd + combVib[i] + modPitch[i] + modComb[i]) + glided.(combQ[i], combS, combGT) },
			combTM,      // Damp2 reads the Resonator Pitch Set's own pitch: its law's output
			gp,          // the Global Pitch (the note counted from 60 + the knobs; the first voice's modulation): the SubOSC's pitch
			oscDet,
			os.(9), Select.kr(follow, [cs.(9), os.(9)])   // the lowest notes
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
	// (the resonators' frequency: per voice in the audio path, with PolycombBox's Comb Detune: fD)

	// ══ AUDIO PATH (decoded and checked against the ensemble: spec osc_filters.md) ══════════════════════════════════
	// (Damp2 reads the Resonator Pitch Set's own pitch, its Tonal Mode output: combPt, from the PITCH block)

	// ── envelopes: the ensemble's ADSR (one for all voices). Attack a straight line; decay and release exponential,
	//    the knob being the time constant (a segment 7 time constants long with curve -7 is that exponential) ──
	vel = velocity / 127;
	adsr = { |a, d, s, r| EnvGen.kr(Env([0, 1, s, 0], [a, d * 7, r * 7], [\lin, -7, -7], 2), gateK) };
	penv = adsr.(postenva, postenvd, postenvs, postenvr) * vel;
	// The amp envelope, both laws in one: the ensemble's (Amp Law 0: a straight attack, decay / release as time constants:
	// 7 of them with curve -7, as `adsr` above) or PolycombBox's Env.adsr (Amp Law 1: Attack / Decay / Release in seconds,
	// its three curves). (EnvGen plays a curve of 0 as its straight line: law 0 is `adsr`'s envelope, sample for sample.)
	// Gate Level: the gate's level, held from its rising edge, scales it (the ensemble's: Velocity alone)
	ampK = Select.kr(amplaw, [7, 1]);
	ampE = { |g| EnvGen.kr(Env([0, 1, sustain, 0], [attack, decay * ampK, release * ampK],
		[Select.kr(amplaw, [0, ampca]), Select.kr(amplaw, [-7, ampcd]), Select.kr(amplaw, [-7, ampcr])], 2), g) };
	velA = vel * Select.kr(gatelevel, [1, Gate.kr(gate, gate > 0)]);

	// ── source: shaper exponent (per voice: the PWM target) and FM ──
	pw = mPwm.collect { |m| (oscpw + m).clip(-1, 1) };
	shapeExp = pw.collect { |p| Select.kr(oscshape, [DC.kr(1), (1 + p.min(0)) + (15 * p.max(0))]) };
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
	osc2ratio = osc2pitch.midiratio;               // (Source 2: its frequency, FM frequency and depth are the first source's x this)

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
	// LFO 1        multiplied the voice after POST-CUT, before the saturator (Pre Sat LFO 1): the Saturator target.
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
	//   LFO 1        the share Comb Mix LFO 1 moved the loops' low-pass in 7 and the wet signal's level in 8 (the Comb
	//                Color and Comb Wet targets).
	//   DELTA        6: to a power, then a low-pass (Delta Power, Delta Low Pass).
	//   SubOSC       6: its follower's release (Sub Release); a MONO LFO could move its level (the Sub Level target).
	//   Volume       6 / 7: a gain after everything (Output Gain).
	ringExp = (1 + ringshape.min(0)) + (7 * ringshape.max(0));
	legacyComb = combtype > 1.5;
	// only the circuit that is heard runs (the others output zeros, their UGens idle: OceanodeAnalog's active inputs).
	// Heard: Comb2 where Select.ar(combtype, ...) takes the first input (below 1), Color up to 1.5, Loop 1.7 above
	comb2On = combtype < 1; colorOn = (combtype >= 1) * (1 - legacyComb);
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
	onV = vnum.collect { |v| v <= nvoices };          // (the voices that sound: the voices' sum and PolycombBox's Sub)

	// ── the voices ──
	sig = vnum.collect { |v, i|
		// the ensemble's eight sources and its shaper sign(x) |x|^y (PolyCombOsc), amplitude 1
		var of = oscFreq[i] * (p2fErr.(oscPitch[i]) * oscErrOn).midiratio;
		var dep = fmamp + mFmDepth[i] + (8 * of * (fmindex + mFm[i]).clip(0, 2)), reg = (oscpw + 1) * 0.5;
		var x = PolyCombOsc.ar(of, oscwave, pw[i], shapeExp[i], of * fmFreqRatio, dep, reg);
		// Source 2: the same oscillator on its own wave, Source 2 Pitch away (its frequency, FM frequency and depth: the first
		// source's x that ratio, so Reaktor's pitch-to-frequency error is the first source's), the same PW, curve and FM; mixed
		// linearly before Osc Level (PolyCombOsc.arMix). Off: the first source as it is, the second idle. (Four control-rate
		// products per voice whether it is on or not: anything more costs every preset.)
		var of2 = of * osc2ratio;
		// the tremolos: a sine per voice at a random rate up to `rate`, through the ensemble's 8.18 Hz one-pole
		// (its rate draw r is kept: PolycombBox's Comb Detune reuses it, a uniform draw per voice made anyway)
		var treR;
		var tre = { |depth, rate|
			var a = 1 - depth, r;
			r = Rand(0, 1); treR = r;
			onepole.(a + (depth * (SinOsc.kr(r * rate, Rand(0, 2pi)) + 1) * 0.5), 8.18)
		};
		// the post tremolo: the ensemble's law or PolycombBox's (its depth and rate also follow the Trem Depth / Trem
		// Rate targets); both from the same two random draws per voice, made in the order the ensemble's always were
		var trePost = { |depth, rate|
			var r = Rand(0, 1), ens = r * rate, ph = Rand(0, 2pi);
			var box = rate * (1 + (((2 * r) - 1) * trR));
			var s = SinOsc.kr(Select.kr(tremlaw, [ens, box]), ph);
			var w = (s * trInv).clip(-1, 1);
			Select.kr(tremlaw, [onepole.((1 - depth) + (depth * (s + 1) * 0.5), 8.18), 1 - (((w + 1) * 0.5) * depth.clip(0, 1))])
		};
		var pr = combPitch[i];
		var col = color + mCombColor[i];                  // (PolyComb 7: LFO 1 opened the loops' low-pass)
		var lpA = ((0.8 * pr) + 36 + (60 * (127 - col) / 127)).clip(0, 140).midicps;   // above Nyquist: the loop filter is out of the way
		var xin, y, wA, wB, wC, m, w, prD, fD;
		x = PolyCombOsc.arMix(x, osc2mix, osc2on, of2, osc2wave, pw[i], shapeExp[i], of2 * fmFreqRatio, dep * osc2ratio, reg);
		x = x * (osclevel + mOscLevel[i]).clip(0, 4) * (1 - (osckey * oscPitch[i] / 127));
		// (1.7) RingMod, before PRE-CUT
		x = PolyCombRing.ar(x, oscFreq[i], ringratio, ringdet * oscDetDraw[i], ringExp, (ringamt + mRing[i]).clip(0, 1));
		// PRE-CUT: no key tracking; the type is the filter's output (HP2 BP2 LP2 BP4 BL4 LP4)
		preF = (precut + mPre[i]).clip(0, 136).midicps;
		x = Select.ar(preOff, [ReaktorSVF4.ar(x, preF, preres, preSvfT), PolyCombBoxFilter.ar(x, preF.clip(20, 20000), preres, preBoxT)]);
		x = x * tre.(pretrem, pretremrate) * (1 + mPreLevel[i]).max(0);
		// PolycombBox's Comb Detune: the resonator's own -1 .. 1 draw (the pre tremolo's rate draw, made at the synth's start)
		// x Comb Own Detune, on every circuit's pitch (0: the same numbers)
		prD = pr + (combowndet * ((2 * treR) - 1));
		fD = prD.clip(combLow, 135).midicps;
		// Comb2 (its input low-pass is Reaktor's HP/LP 1-Pole at 3464 Hz: y += w (x - y) with w = 2 pi f / SR, which is 4775 Hz in effect)
		xin = OnePoleGate.ar(x, 1 - (2pi * 3464 * SampleDur.ir), comb2On);
		xin = xin - OnePoleGate.ar(xin, exp(-2pi * 8.18 * SampleDur.ir), comb2On);
		y = ReaktorComb2.arExact(xin, fD * p2fErr.(prD).midiratio, combgain, lpA, 131.7, combshelf, comb2On);
		wA = y - OnePoleGate.ar(y, exp(-2pi * 8.18 * SampleDur.ir), comb2On);
		// Color (its output is the delayed signal, the ensemble's wet tap)
		// (Comb Extra Samples: PolyComb 6 .. 8 set the line to the whole period, so the loop is that much longer)
		wB = ReaktorColorComb.arSat(x, fD / (1 + (combextra * fD * SampleDur.ir)), combfb, (127 - col).clip(0, 140).midicps, 0, satL, colorOn);
		w = Select.ar(combtype, [wA, wB]);
		w = w * (1 + mCombWet[i]).max(0);                 // (PolyComb 8: LFO 1 on the wet signal)
		// dry / wet; then Damp2 on the whole voice
		m = mixV[i];
		// (1.7) the comb loop with its own dry / wet mix and the Saturator after it
		wC = ReaktorComb.arLegacy(x, fD, combfb, satL, m, combOutL, mixlaw, combextra, combdc, legacyComb, combdamp);   // (Comb Damp: PolycombBox's)
		// (the ensemble's Crossfade module, measured: dry cos, wet sin of the position's quarter turn)
		x = Select.ar(mixlaw, [(x * (1 - m)) + (w * m), (x * (m * 0.5pi).cos) + (w * (m * 0.5pi).sin)]);
		x = Select.ar(legacyComb, [x, wC]);
		x = x * (1 - (combkey * (combPt[i].clip(36, 96) - 36) / 60));
		// POST-CUT: cutoff + envelope + the Post Cut target; "rndm": the voice's own place between the six outputs
		xs = x;
		postF = (20 + (100 * cutV[i]) + (postenv * penv) + mPostCut[i]).clip(0, 136).midicps;
		x = ReaktorSVF4.arMix(x, postF, resV[i], Select.kr(postOff, [Select.kr(postrnd, [posttype, TRand.kr(0, 5, redraw)]), -1]));
		x = Select.ar(postOff, [x, PolyCombBoxFilter.ar(xs, postF.clip(20, 20000), resV[i], postBoxT)]);
		x = x * (1 + mSat[i]).max(0);                   // the Saturator target: the level into it (1.7: LFO 1)
		// the ensemble's Saturator (+-2 out at +-4 in: c = x.clip(-4, 4), c (1 - |c| / 8)), PolycombBox's sine shaper (dry /
		// sin(x drive), equal power) or nothing: PolyCombEnd computes only the one chosen (2026-12-26; before, the
		// saturator's five operations and a Select ran whatever Shaper was: the same samples)
		x = PolyCombEnd.ar(x, drive.clip(0, 30), (shapermix.clip(0, 1) * 2) - 1, shaper);
		x * trePost.(posttrem + mTD[i], posttremrate + mTR[i]) * (onV[i] * modLvl[i]) / nvoices   // (modLvl: the voice's Level / Amp modulation)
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
	// (Sub Law "PolycombBox": the same sine at the played note + Sub Transpose, and no follower: see below)
	subOn = sublaw > 0.5;
	subSine = SinOsc.ar(Select.kr(subOn, [gpAll + 12 + (12 * suboct) + subsemi, Lag.kr(pitch + subtrans, 0.02)]).clip(0, 135).midicps);
	outs = outs.asArray.collect { |o|
		o + (subSine * Select.kr(subOn, [sublevel + mOne.(\msublevel), 0]) * OnePole.ar(PeakFollower.ar(o, exp(-1 / (subrelease * SampleRate.ir))), exp(-2pi * 8.18 * SampleDur.ir)))
	};
	// (Amp Law and Gate Level: see the envelopes above; with both off the ensemble's envelope as it was)
	env = (ampE.(gateK) * velA * level.max(0)).pow(ampcurve)
		* modGain[0][0] * modGain[1][0];
	outs = outs * (env * outgain.dbamp);
	// the outputs' 8.18 Hz high-pass; Box spread: PolycombBox's LeakDC (0.995), which is x - OnePole(x, 0.995) over 0.995
	hpCoef = Select.kr(boxPan, [exp(-2pi * 8.18 * SampleDur.ir), 0.995]);
	outs = (outs - OnePole.ar(outs, hpCoef)) * Select.kr(boxPan, [1, 1 / 0.995]);
	// PolycombBox's Sub (Sub Law "PolycombBox", PCSub): a sine at the played note + Sub Transpose (0.02 s lag), its own
	// Env.adsr on the gate, x Sub Level x Level x ((1 - Sub Vel Sens) + the note's level x Sub Vel Sens), placed on the
	// outputs as Box spread places the voices (the sum of the sounding voices' gains); after Amp and the high-pass, as
	// PolycombBox adds it after its voices' LeakDC. Off: the outputs as they are
	subE = EnvGen.kr(Env.adsr(subatk, subdec, subsus, subrel, 1, [subca, subcd, subcr]), gateK);
	subA = sublevel * level.max(0) * subE * ((1 - subvelsens) + (velA.clip(0, 1) * subvelsens)) / nvoices;
	subG = n.collect { |c| boxGains.collect { |g, i| g[c] * onV[i] }.sum };
	outs = outs.asArray.collect { |o, c| Select.ar(subOn, [o, o + (subSine * (subA * subG[c]))]) };
	Out.ar(OceanodeOutput.kr(\out), outs.asArray);
}, description: "The Reaktor PolyComb 10 ensemble's voice chain: 24 voices (eight sources) and resonators on a scale, two comb circuits", category: "Source/Special");
)
