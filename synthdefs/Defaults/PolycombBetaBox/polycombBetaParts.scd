// polycombBetaParts.scd — the polycombBetaBox node's sound as one synth per voice (2026-12-25, tools/polycombbeta/cpu/REPORT.md
// Option A). The same voice chain as synthdefs/Source/Special/polycombbetabox.scd (which stays: the generic node "SC
// PolycombBetaBox*" and older node builds play it); read that file for what every stage is. Here it is cut in three:
//
//   PolycombBetaShared      once: the two envelopes, the sequencers' clocks and the draws made once for all
//                           voices (random octave / key / transpose), the Global Pitch and its vibrato sine, the largest
//                           Level / Amp factor. It writes them to \sbus (control, 32 channels:
//                           the layout below), first in the node's group.
//   PolycombBetaVoice<n>    one per sounding voice, \vi = which voice (1 .. 24): source, filters, resonator, saturator,
//                           tremolos, the voice's place on the n outputs; the voice's own draws (detune, random index,
//                           pan place). Out to \vbus (audio, n channels): the voices add up there.
//   PolycombBetaOut<n>      once, last: \vbus + SubOSC (it follows the sum's peak), x the amp envelope, the outputs' 8 Hz high-
//                           pass, out.
//
//   PolycombBetaVoiceEnv    Voice Gates (PolycombBox): every voice's own amp envelope on its own gate (\vgate), only while
//                           it is on, right after the shared synth (to \sbus + 964; else 1 there: the voices' factor).
//
//   PolycombBetaDelta       the node's source "Delta" (only while routed, first in its route group): per modulation voice
//                           (24 channels) how much two of the node's LFOs moved (the ensemble's DELTA), to the source bus.
//
// No LFO of its own (2026-12-25): the ensemble's POLY / MONO LFOs are the node's shared modulation (ModLfoXE), whose
// matrix reaches the targets read here (\mpostcut, \moscpitch, \mfmdepth ...; polycombbetabox.scd says what each is).
// Only the voices that sound are made, and only the resonator circuit that is heard runs (OceanodeAnalog's active inputs),
// so a sound costs what its voices cost. With every random draw switched off the three play what PolycombBetaBox<n> plays
// to float rounding of the voice sum (tools/polycombbeta/cpu/step2_derand.py); the draws come in another order, so with
// them the sounds are equal by statistics (step2_stats.py).
// Every voice and the shared synth take the same controls (the node sends them to its group): the names are the
// PolycombBetaBox SynthDef's, so a sound's controls are the same. \vi, \sbus, \vbus and \out are the node's.
//
// The shared bus (\sbus, control): the shared synth's values for the others (`shareKeys`, ShareOut / ShareIn of
// OceanodeAnalog: 2 x shareKeys.size channels from \sbus, this block's values then the block before's), and from
// \sbus + 448 the 396 values of \ptab (the user tables), then \pgeo (48), the voices' played notes (24), \poff (48) and
// the voices' own amp envelopes (24: 1, or PolycombBetaVoiceEnv's while Voice Gates is on): a voice reads its own. \sbus + 1000 (n channels): the voices add their
// places on the outputs there (PolycombBox's Sub, placed as the voices; PolycombBetaOut reads the sum). The node allocates 1024 channels (scPolycombBetaBox.h,
// SharedBusChannels). Everything that is the same for every voice is made there once: the voices read it whole, as
// the 24-voice synth's voices read it (sclang folds a sum used once into the sum that uses it: a voice making it again
// would round its pitch otherwise), and a voice does only its own work.
(
var root, dir, chans, shareKeys, ptabOffset = 448, tabRows;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = ~pcbDir ?? { root +/+ "PolycombBetaBox" };
chans = ~pcbChans ?? { (1 .. 16) };
File.mkdir(root); File.mkdir(dir);

// (polycombbetabox.scd's PITCH block) the scale tables: rows of 12, a row r at address 12 r
tabRows = [
	[0, 2, 3, 7, 8], [0, 2, 3, 7, 9], [0, 3, 5, 7, 10], [0, 2, 4, 7, 9], [0, 2, 4, 6, 8, 10], [0, 2, 4, 5, 7, 9, 11], [0, 2, 3, 5, 7, 8, 10],
	[0, 1, 4, 5, 7, 8, 10], (0 .. 11), [0, 4, 7], [0, 1, 10], [0, 3, 7, 10], [0, 4, 7, 11], [0, 3, 6, 10], [0, 2, 3, 7, 8, 0, 0, 0],
	[0,2,2,4,4,5,7,7,9,9,11,11], [0,2,2,3,5,5,7,7,8,10,10,12], [0,2,2,3,5,5,7,7,7,9,10,12], [0,2,2,4,4,6,6,7,9,9,11,11],
	[0,0,2,2,4,4,7,7,7,9,9,12], [0,0,3,3,3,5,5,7,7,10,10,10], [0,1,1,1,5,5,5,7,8,8,12,12], [0,2,2,4,4,6,6,8,8,10,10,12],
	[0,0,3,3,3,6,6,6,9,9,9,11], [0,0,0,0,0,0,0,12,12,12,12,12],
	[0,0,4,4,7,7,11,11,9,9,2,2], [0,0,0,2,2,2,3,3,3,7,7,7], [0,0,0,0,3,3,3,3,7,7,7,7], [0,0,0,0,0,0,0,0,0,0,0,0],
	[0,0,2,2,3,3,5,5,7,7,11,11], [0,3,3,7,7,12,12,3,3,7,7,0], [0,0,3,3,5,5,8,8,10,10,12,12], [0,0,8,1,5,5,7,7,10,10,4,8],
	[0,0,2,2,3,3,7,7,9,9,12,12], [0,0,4,4,7,7,10,10,12,12,0,0], [0,0,2,2,3,3,6,6,7,7,11,11], [0,0,0,4,4,4,7,7,7,11,11,11],
	[0,0,0,0,4,4,4,4,7,7,7,7], [0,0,4,4,7,7,10,10,8,8,5,5], [0,0,2,3,3,6,6,7,7,9,10,10], [0,2,3,3,6,6,7,7,9,10,10,12],
	[0,3,7,10,2,5,7,10,3,7,10,2], [0,12,0,12,0,12,0,12,0,12,0,12], [0,2,3,7,10,12,2,5,7,7,10,10], [0,0,3,3,7,7,10,10,8,8,5,5],
	[0,0,3,3,7,7,8,8,10,10,12,12], [0,0,4,4,7,7,12,12,7,7,4,4], [0,0,1,1,5,5,7,7,10,10,4,4],
	[0, 3, 7], [0, 2, 7], [0, 4, 7, 10], [0, 1, 3, 5, 7, 10, 12, 12],
	[2, 4, 7, 11], [3, 4, 8, 11], [1, 4, 7, 11], [3, 4, 6, 8, 11], [0, 2, 4, 6, 8, 10, 12], [4, 6, 11], [4, 6, 7, 11],
	[0, 1.5, 3, 4.5, 6, 7.5, 9, 10.5],
	[0, 2, 4, 5, 7, 9, 11], [0, 3, 7]
];
shareKeys = [
	// pitch: the Global Pitch and its vibrato, the clocks, the draws for all voices, the law's sums and switches
	\gp, \vibSin, \oscTick, \combTick, \octO, \octC, \commonO, \commonC, \gatetrns,
	\toneAddO, \toneAddC, \tonePostO, \tonePostC, \lawAddO, \lawAddC,
	\oDyn, \oBase, \oSize, \cDyn, \cBase, \cSize, \oscMode, \combMode, \oscLow, \combLow, \oscWhole, \combWhole,
	\oscPlayed, \combPlayed, \oscGlissE, \combGlissE, \oscQOn, \oscQd, \oscQq, \combQOn, \combQd, \combQq,
	\vibLaw, \oscVibRnd, \combVibRnd, \detOnce, \oscDetWide, \combDetWide, \oscDetTick, \combDetTick,
	\oscAdd, \combAdd, \oscS, \combS, \oscGlideOn, \oscGlideT, \combGlideOn, \combGlideT,
	\oscMapSt, \oscMapStu, \oscMapPd, \combMapSt, \combMapStu, \combMapPd, \oscShaped, \oscCustom, \combShaped, \combCustom,
	\oscMapRnd, \oscMapInv, \oscMapQ, \combMapRnd, \combMapInv, \combMapQ, \oscMapTick, \combMapTick,
	\octBaseO, \octBaseC, \ownO, \ownC, \octRndO, \octRndC, \harmBaseO, \harmBaseC,
	\octDirO, \octDirC, \octChanceO, \octChanceC, \coinOnO, \coinOnC, \hasO, \hasC, \combFollow,
	// the Interval and Sub Level targets (the first modulation voice's), the envelopes, the modulation's reading
	\monoIntervalSt, \monoSub,
	\penv, \env, \topL, \topA, \modOn, \modEach, \modCount, \modOwn, \mboxOn, \mboxB, \nvoices, \cutLo, \cutHi,
	// the audio path's switches and amounts
	\oscpwB, \shapeOn, \fmFreqRatio, \satL, \oscErrOn, \ringExp, \ringAmtB, \legacyComb, \comb2On, \colorOn, \combOutL, \preOff, \postOff, \preSvfT, \preBoxT, \postBoxT, \shaperOn, \trR, \trInv, \boxPan, \regular,
	\driveC, \shaperPan, \postSel, \boxHalf, \boxDen,
	// PolycombBox's amp envelope per voice (Voice Gates), Gate Level, its Sub (2026-12-26)
	\aA, \aD, \aS, \aR, \aCA, \aCD, \aCR, \vel, \glOn, \ampc, \subOn, \subP, \subA
];
if(2 * shareKeys.size > ptabOffset) { Error("polycombBetaParts: the shared values reach \\ptab's place").throw };

// ══ PolycombBetaShared ══════════════════════════════════════════════════════════════════════════════════════════════
SynthDef(\PolycombBetaShared, {
	var nv = 24;
	var f = { |name, def, lo, hi| OceanodeParameter.kr(name, def, 1, lo, hi, "f").asArray[0] };
	var vnum = (1 .. nv);
	var v = ();                    // what the voices and the out synth read (shareKeys)
	var pitch, gate, transpose, viba, vibf, fine, bend, level, velocity, attack, decay, sustain, release, ampcurve, voices, bps;
	var postenva, postenvd, postenvs, postenvr, gpitch, glide;
	var modon, modOn, modCh, mIn, mOne, mLevel, mAmp, vibaV0, modGain;
	var gateK, first, gateRise, redraw, started, nvoices;
	var monoTransDeg;
	var pset, pseq, ptab, pmot, ext, os, cs, gatetrns, noteRel, vibSin;
	var oscTick, combTick, combLen, combStep, combWrap, oscLen, oscStep, oscWrap, noteDrawO, noteDrawC, t;
	var combKey, oscKey, octO, octC, hasO, hasC, oscTr;
	var gtr, noteRaw, stepOf, oAddr, oKey, oTr, cAddr, cKey, cTr, trans17, buffer, staticOf;
	var dirOf, follow, combRound, combGlide, combShiftT, trDeg, trSemi;
	var vel, adsr;
	var amplaw, ampK, ampE, gatelevel, voicegates, velA, sublaw, subOn, subE, sublevel, subvelsens, nc;

	pitch = OceanodeParameter.kr(\pitch, 57, 1, 0, 127, "vf").asArray[0];
	gate = OceanodeParameter.kr(\gate, 1, 1, 0, 1, "vf").asArray[0];
	transpose = f.(\transpose, 0, -48, 48);
	viba = f.(\viba, 0, 0, 1);
	vibf = f.(\vibf, 0, 0, 1);
	fine = f.(\fine, 0.5, 0, 1);
	bend = f.(\bend, 0.5, 0, 1);
	level = f.(\level, 0.99, 0, 4);
	velocity = f.(\velocity, 96, 0, 127);
	attack = f.(\attack, 0.001, 0.001, 10);
	decay = f.(\decay, 0.001, 0.001, 10);
	sustain = f.(\sustain, 1, 0, 1);
	release = f.(\release, 0.355, 0.001, 20);
	ampcurve = f.(\ampcurve, 1, 0.1, 10);
	voices = f.(\voices, 24, 1, 24);
	bps = f.(\bpm, 80, 20, 300) / 60;
	postenva = f.(\postenva, 1, 0.001, 10);
	postenvd = f.(\postenvd, 0.282, 0.001, 10);
	postenvs = f.(\postenvs, 1, 0, 1);
	postenvr = f.(\postenvr, 0.501, 0.001, 10);

	// the modulation: how the voices read it, the Global Pitch's (the first channel), every voice's Level / Amp (the largest)
	modon = \modon.kr(0);
	modOn = modon.clip(0, 1);
	modCh = {
		var each = modon > 1.5, count = voices.round.clip(1, nv), own = modon > 2.5;
		v[\modEach] = each; v[\modCount] = count; v[\modOwn] = own;
		vnum.collect { |vv, i| Select.kr(own, [(i * nv / count).floor.min(nv - 1) * each, i]) }
	}.value;
	v[\modOn] = modOn;
	mIn = { |name| modCh.collect { |ch| In.kr(NamedControl.kr(name, 0) + ch, 1).asArray[0] * modOn } };
	mOne = { |name| In.kr(NamedControl.kr(name, 0), 1).asArray[0] * modOn };
	mLevel = mIn.(\mlevel); mAmp = mIn.(\mamp);
	vibaV0 = (viba + (In.kr(NamedControl.kr(\mviba, 0) + modCh[0], 1).asArray[0] * modOn)).clip(0, 2);
	v[\mboxOn] = modOn * (\mbox.kr(-1) >= 0); v[\mboxB] = \mbox.kr(-1).max(0);
	v[\cutLo] = { var box = OceanodeParameterDropdown.kr(\posttype, 2, 1, "").asArray[0] > 6.5; v[\cutHi] = Select.kr(box, [1, 1.15]); Select.kr(box, [0, -0.2]) }.value;

	gateK = gate > 0;
	first = Impulse.kr(0);
	gateRise = (gateK - Delay1.kr(gateK)).max(0);
	redraw = Trig1.kr(Changed.kr(pitch) + gateRise + first, ControlDur.ir);
	started = Sweep.kr(0, 1) > (0.5 * ControlDur.ir);
	nvoices = voices.round.clip(1, nv);
	v[\nvoices] = nvoices;
	// ── the targets the shared synth reads (the first modulation voice's): Transpose (degrees on the oscillators' index),
	//    Interval (semitones on the oscillators' Step), Sub Level ──
	monoTransDeg = mOne.(\mtranspose);
	v[\monoIntervalSt] = mOne.(\minterval);
	v[\monoSub] = mOne.(\msublevel);
	// ── the PITCH block's shared part ──
	pset = \pset.kr([0, 0, 0, 23, 0, 0, 0, -5, 3, 0, 0, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 3, 1, 0.126, 1, 1, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 23, 0, 0, 0, -5, 3, 0, 0, 0, 2, 1, 0, 0, 0, 3, 2, 0, 0, 3, 0, 0.0631, 1, 1, 0, 0, 0, 0, 0, 0]);
	pseq = \pseq.kr([16, 16, 0, 0, 0, 0] ++ [0, 5, 0, 0, 0, 5, 0, 0, 144, 4, 0, 0, 144, 4, 0, -1] ++ ([144, 4, 0, 0] ! 4).flat
		++ ([0, 5, 0, 0] ! 8).flat ++ (0 ! 10));
	ptab = \ptab.kr(0 ! 396);
	pmot = \pmot.kr(0 ! 8);
	ext = \ext.kr([0, 0, 0] ++ (0 ! 12) ++ [0] ++ (60 ! nv) ++ [0, 0]);
	os = { |k| pset[k] }; cs = { |k| pset[32 + k] };
	gatetrns = pseq[2];
	v[\gatetrns] = gatetrns;
	gpitch = f.(\gpitch, -15, -24, 24);
	glide = f.(\glide, 0.0017, 0.0005, 0.2);
	noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
	v[\gp] = (noteRel * (1 - gatetrns))
		+ transpose + mOne.(\mpitch) + gpitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24)
		+ (vibaV0 * (vibSin = SinOsc.kr(0.0625 + (15.9375 * vibf))));
	v[\vibSin] = vibSin;
	v[\oscTick] = oscTick = Impulse.kr(bps / pseq[1].max(0.04));
	v[\combTick] = combTick = Impulse.kr(bps / pseq[0].max(0.04));
	combLen = cs.(25).round.clip(1, 8);
	combStep = (PulseCount.kr(combTick) - 1).max(0) % combLen;
	combWrap = (combStep < 0.5) * (combLen > 1.5);
	oscLen = os.(25).round.clip(1, 8);
	oscStep = (PulseCount.kr(oscTick) - 1).max(0) % oscLen;
	oscWrap = (oscStep < 0.5) * (oscLen > 1.5);
	noteDrawO = redraw * os.(16); noteDrawC = redraw * cs.(16);
	t = combTick * (combWrap + cs.(19)).min(1);
	combKey = Select.kr(SetResetFF.kr(t, 0), [cs.(18), TRand.kr(cs.(17).neg, cs.(17), t).round]);
	t = oscTick * (os.(19) + oscWrap).min(1);
	oscKey = TRand.kr(os.(17).neg, os.(17), t).round * SetResetFF.kr(t, 0);
	// the random octave: one draw for all voices (with "each voice" every voice draws its own: PolycombBetaVoice), up, down
	// or either way (\pset slot 30); whether a voice takes it (\pset slot 29: 1 - Chance): the voice's coin
	dirOf = { |x, dir| Select.kr(dir, [x.abs, x.abs.neg, x]) };
	octO = (oscTick * (os.(14) + oscWrap).min(1)) + noteDrawO;
	hasO = SetResetFF.kr(octO, 0);
	v[\commonO] = Select.kr(hasO, [os.(13), dirOf.(TRand.kr(os.(12).neg, os.(12), octO).round, os.(30))]);
	t = (oscTick * (os.(22) + oscWrap).min(1)) + noteDrawO;
	oscTr = TRand.kr(os.(20).neg, os.(20), t).round(os.(21));
	oscTr = Select.kr(os.(31), [oscTr, oscTr.abs, oscTr.abs.neg]) * SetResetFF.kr(t, 0);      // (up only / down only: \pset slot 31)
	octC = (combTick * (cs.(14) + combWrap).min(1)) + noteDrawC;
	hasC = SetResetFF.kr(octC, 0);
	v[\commonC] = Select.kr(hasC, [cs.(13), dirOf.(TRand.kr(cs.(12).neg, cs.(12), octC).round, cs.(30))]);
	v[\octO] = octO; v[\octC] = octC;
	v[\octDirO] = os.(30); v[\octDirC] = cs.(30); v[\octChanceO] = 1 - os.(29); v[\octChanceC] = 1 - cs.(29);
	v[\coinOnO] = os.(29) > 0; v[\coinOnC] = cs.(29) > 0; v[\hasO] = hasO; v[\hasC] = hasC;      // (\pset slot 29: 1 - the chance)
	gtr = noteRel * gatetrns;
	noteRaw = pitch - 60;
	stepOf = { |s, step, field| Select.kr(step, (0 .. 7).collect { |k| pseq[6 + (8 * k) + (4 * s) + field] }) };
	// (\pseq slot 3: the window holds a Harmony step to be heard, step + 1; 0: the steps run. Only the tables read it: the
	// clocks, and the draws on a step's return, run on underneath, so the random draws keep their order)
	t = [Select.kr(pseq[3] > 0.5, [oscStep, (pseq[3] - 1).clip(0, oscLen - 1)]), Select.kr(pseq[3] > 0.5, [combStep, (pseq[3] - 1).clip(0, combLen - 1)])];
	oAddr = stepOf.(0, t[0], 0); v[\oSize] = stepOf.(0, t[0], 1); oKey = stepOf.(0, t[0], 2); oTr = stepOf.(0, t[0], 3);
	cAddr = stepOf.(1, t[1], 0); v[\cSize] = stepOf.(1, t[1], 1); cKey = stepOf.(1, t[1], 2); cTr = stepOf.(1, t[1], 3);
	// a table address: a row of the voices' table (below 744) or \ptab's user tables (address - 744)
	buffer = { |address, key| var dyn = address > 743.5; v[(key ++ \Dyn).asSymbol] = dyn; v[(key ++ \Base).asSymbol] = address - (744 * dyn) };
	buffer.(oAddr, \o); buffer.(cAddr, \c);
	// the sums the law adds to every voice's index (whole: a voice adds them to its terms as the 24-voice synth did): scale
	// steps (degrees), key map (semitones); the Mono LFO's Transpose moves the oscillators' index (and the resonators' with
	// \pseq slot 4); the oscillators' random transpose moves the resonators' index (degrees) or, with \pset slot 63, their
	// note after the scale (semitones). Selects in the places the terms always had: the sums add in the order they always did
	combShiftT = Select.kr(pseq[4], [cs.(7), cs.(7) + monoTransDeg]);
	trDeg = Select.kr(cs.(31), [oscTr, 0]); trSemi = Select.kr(cs.(31), [0, oscTr]);
	v[\toneAddO] = oscKey + os.(7) + gtr + monoTransDeg + oKey;
	v[\toneAddC] = combKey + combShiftT + gtr + trDeg + cKey;
	v[\tonePostO] = oTr + oscTr + (noteRaw * os.(10));      // (Key follow 2: the played note once more)
	v[\tonePostC] = cTr + (noteRaw * cs.(10)) + trSemi;
	trans17 = os.(7) + monoTransDeg;
	v[\lawAddO] = 60 + trans17 + gtr;
	v[\lawAddC] = 60 + combShiftT + gtr;
	// each set's switches and amounts, as the voices read them
	v[\oscMode] = os.(0).round.clip(0, 2); v[\combMode] = cs.(0).round.clip(0, 2);
	// Follow the oscillators (\pset slot 28 of the resonators): the resonators take the oscillators' notes, Round pitch, voice
	// glide and Lowest note (polycombbetabox.scd)
	follow = cs.(28) > 0.5;
	v[\combFollow] = follow;
	combRound = Select.kr(follow, [cs.(27), os.(27)]);
	v[\oscLow] = os.(9); v[\combLow] = Select.kr(follow, [cs.(9), os.(9)]); v[\oscWhole] = os.(11); v[\combWhole] = cs.(11);
	v[\oscQOn] = os.(27) > 0; v[\oscQd] = os.(27).max(0.01); v[\oscQq] = os.(27);      // (round pitch)
	v[\combQOn] = combRound > 0; v[\combQd] = combRound.max(0.01); v[\combQq] = combRound;
	t = ext[0].round;
	v[\oscPlayed] = InRange.kr(t, 0.5, 1.5) + (t > 2.5); v[\combPlayed] = t > 1.5;
	v[\oscGlissE] = exp(-2pi / (os.(23).max(0.0001) * ControlRate.ir)); v[\combGlissE] = exp(-2pi / (cs.(23).max(0.0001) * ControlRate.ir));
	v[\vibLaw] = pmot[2]; v[\oscVibRnd] = pmot[3].clip(0, 1); v[\combVibRnd] = pmot[4].clip(0, 1);
	v[\detOnce] = pmot[5] > 0.5;
	v[\oscDetWide] = os.(26); v[\combDetWide] = cs.(26);
	v[\oscDetTick] = oscTick * os.(24); v[\combDetTick] = oscTick * cs.(24);
	v[\oscAdd] = v[\gp] + f.(\oscpitch, 0, -12, 12) + (12 * f.(\oscoct8, 0, -8, 8)) + f.(\oscfine, 0, -1, 1)
		+ (f.(\oscsinevib, 0, 0, 1) * SinOsc.kr(f.(\oscsinevibrate, 6, 0.0625, 16)));
	v[\combAdd] = v[\gp] + f.(\combpitch, 0, -12, 12) + (12 * f.(\comboct8, 0, -8, 8)) + f.(\combfine, 0, -1, 1) + mOne.(\mcombpitch);
	staticOf = { |p, oct, fn| (noteRel * (1 - gatetrns)) + transpose + gpitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24) + p + (12 * oct) + fn };
	v[\oscS] = staticOf.(f.(\oscpitch, 0, -12, 12), f.(\oscoct8, 0, -8, 8), f.(\oscfine, 0, -1, 1));
	v[\combS] = staticOf.(f.(\combpitch, 0, -12, 12), f.(\comboct8, 0, -8, 8), f.(\combfine, 0, -1, 1));
	combGlide = Select.kr(follow, [pmot[1], pmot[0]]);
	v[\oscGlideOn] = pmot[0] > 0; v[\oscGlideT] = pmot[0].max(0.02); v[\combGlideOn] = combGlide > 0; v[\combGlideT] = combGlide.max(0.02);
	// Step: at least 0 for the shapes, as it is for Custom; the Mono LFO's Interval on the oscillators' map
	v[\oscMapStu] = os.(2) + v[\monoIntervalSt]; v[\oscMapSt] = v[\oscMapStu].max(0); v[\oscMapPd] = v[\oscMapSt] * nvoices;
	v[\combMapStu] = cs.(2); v[\combMapSt] = cs.(2).max(0); v[\combMapPd] = v[\combMapSt] * nvoices;
	v[\oscCustom] = os.(1); v[\oscShaped] = 1 - os.(1); v[\combCustom] = cs.(1); v[\combShaped] = 1 - cs.(1);
	v[\oscMapRnd] = os.(3); v[\oscMapInv] = os.(4); v[\oscMapQ] = os.(5); v[\combMapRnd] = cs.(3); v[\combMapInv] = cs.(4); v[\combMapQ] = cs.(5);
	v[\oscMapTick] = oscTick * os.(6); v[\combMapTick] = oscTick * cs.(6);
	v[\octBaseO] = 12 * os.(8); v[\octBaseC] = 12 * cs.(8);
	v[\ownO] = os.(15) * hasO; v[\ownC] = cs.(15) * hasC;
	v[\octRndO] = os.(12); v[\octRndC] = cs.(12);
	v[\harmBaseO] = 60 + os.(7); v[\harmBaseC] = 60 + cs.(7);

	// ── the AUDIO PATH's switches and amounts ──
	{
		var oscpw = f.(\oscpw, 0, -1, 1), oscshape = OceanodeParameterDropdown.kr(\oscshape, 1, 1, "").asArray[0];
		var oscwave = OceanodeParameterDropdown.kr(\oscwave, 0, 1, "").asArray[0];
		var ringshape = f.(\ringshape, 0, -1, 1), combtype = OceanodeParameterDropdown.kr(\combtype, 0, 1, "").asArray[0];
		var combpostsat = OceanodeParameterDropdown.kr(\combpostsat, 1, 1, "").asArray[0];
		var pretype = OceanodeParameterDropdown.kr(\pretype, 2, 1, "").asArray[0], posttype = OceanodeParameterDropdown.kr(\posttype, 2, 1, "").asArray[0];
		var shaper = OceanodeParameterDropdown.kr(\shaper, 0, 1, "").asArray[0], panlaw = OceanodeParameterDropdown.kr(\panlaw, 0, 1, "").asArray[0];
		var legacyComb = combtype > 1.5, preOff = pretype > 5.5, postOff = posttype > 5.5;
		var comp, den;
		// PWm and the shaper's exponent per voice (the PWM target): the voice makes them
		v[\oscpwB] = oscpw; v[\shapeOn] = oscshape;
		v[\fmFreqRatio] = f.(\fmratio, -12, -72, 72).midiratio;
		v[\satL] = f.(\combsat, 48, 0, 48).dbamp;
		v[\oscErrOn] = (oscwave >= 1) * (oscwave <= 4);
		v[\ringExp] = (1 + ringshape.min(0)) + (7 * ringshape.max(0));
		v[\ringAmtB] = f.(\ringamt, 0, 0, 1);
		v[\legacyComb] = legacyComb;
		v[\comb2On] = combtype < 1; v[\colorOn] = (combtype >= 1) * (1 - legacyComb);
		v[\combOutL] = Select.kr(combpostsat, [DC.kr(1e9), DC.kr(2), DC.kr(1)]);
		v[\preOff] = preOff; v[\postOff] = postOff;
		v[\preSvfT] = Select.kr(preOff, [pretype, -1]); v[\preBoxT] = Select.kr(preOff, [-1, pretype - 7]);
		v[\postBoxT] = Select.kr(postOff, [-1, posttype - 7]);
		v[\shaperOn] = InRange.kr(shaper, 0.5, 1.5);
		v[\trR] = f.(\tremrand, 0, 0, 1).clip(0, 1); v[\trInv] = 1 / f.(\tremround, 1, 0, 1).clip(0.01, 1);
		v[\boxPan] = panlaw > 2.5;
		v[\regular] = (oscpw + 1) * 0.5;
		v[\driveC] = f.(\drive, 1, 0, 30).clip(0, 30); v[\shaperPan] = (f.(\shapermix, 1, 0, 1).clip(0, 1) * 2) - 1;
		v[\postSel] = posttype;
		v[\boxHalf] = 0.5 * (nvoices < 1.5);
		v[\boxDen] = (nvoices - 1).max(1);
	}.value;

	// ── the envelopes, the largest Level / Amp factor ──
	vel = velocity / 127;
	adsr = { |a, d, s, r| EnvGen.kr(Env([0, 1, s, 0], [a, d * 7, r * 7], [\lin, -7, -7], 2), gateK) };
	v[\penv] = adsr.(postenva, postenvd, postenvs, postenvr) * vel;
	// PolycombBox's amp envelope, Gate Level, Voice Gates (polycombbetabox.scd's envelopes): what the voices need for their
	// own envelopes, and the one in Amp
	// (these new controls in one Control unit, as the voices read theirs: a unit per control would cost every sound a little)
	nc = {
		var spec = [\amplaw, 0, \gatelevel, 0, \voicegates, 0, \ampca, -4, \ampcd, -4, \ampcr, -4, \sublaw, 0, \subtrans, -12,
			\subatk, 0.01, \subdec, 0.5, \subsus, 1, \subrel, 0.5, \subca, -4, \subcd, -4, \subcr, -4, \subvelsens, 0.5, \sublevel, 0];
		var names = spec[0, 2 ..], outs = Control.names(names).kr(spec[1, 3 ..]), e = ();
		names.do { |name, i| e[name] = outs[i] };
		e
	}.value;
	amplaw = nc[\amplaw]; gatelevel = nc[\gatelevel]; voicegates = nc[\voicegates];
	ampK = Select.kr(amplaw, [7, 1]);
	v[\aA] = attack; v[\aD] = decay * ampK; v[\aS] = sustain; v[\aR] = release * ampK;
	v[\aCA] = Select.kr(amplaw, [0, nc[\ampca]]); v[\aCD] = Select.kr(amplaw, [-7, nc[\ampcd]]);
	v[\aCR] = Select.kr(amplaw, [-7, nc[\ampcr]]);
	// (both laws in one envelope: EnvGen plays a curve of 0 as its straight line, so law 0 is `adsr`'s, sample for sample)
	ampE = { |g| EnvGen.kr(Env([0, 1, sustain, 0], [attack, v[\aD], v[\aR]], [v[\aCA], v[\aCD], v[\aCR]], 2), g) };
	velA = vel * Select.kr(gatelevel, [1, Gate.kr(gate, gate > 0)]);
	v[\vel] = vel; v[\glOn] = gatelevel; v[\ampc] = ampcurve;
	modGain = [mLevel.collect { |m| (1 + m).max(0) }, mAmp.collect { |m| (1 + m).clip(0, 2) }].collect { |g|
		g.collect { |x, i| if(i == 0) { x } { x * (vnum[i] <= nvoices) } }.reduce(\max)
	};
	v[\topL] = modGain[0]; v[\topA] = modGain[1];
	// (Voice Gates: each voice's own envelope is PolycombBetaVoiceEnv's; the one here keeps Level)
	v[\env] = Select.kr(voicegates, [(ampE.(gateK) * velA * level.max(0)).pow(ampcurve), level.max(0).pow(ampcurve)])
		* modGain[0] * modGain[1];
	// PolycombBox's Sub (polycombbetabox.scd's): its pitch, and its level before the voices' places
	sublaw = nc[\sublaw];
	subOn = sublaw > 0.5;
	v[\subOn] = subOn;
	v[\subP] = Lag.kr(pitch + nc[\subtrans], 0.02);
	subE = EnvGen.kr(Env.adsr(nc[\subatk], nc[\subdec], nc[\subsus], nc[\subrel], 1, [nc[\subca], nc[\subcd], nc[\subcr]]), gateK);
	sublevel = nc[\sublevel]; subvelsens = nc[\subvelsens];
	v[\subA] = sublevel * level.max(0) * subE * ((1 - subvelsens) + (velA.clip(0, 1) * subvelsens)) / nvoices;

	if(shareKeys.any { |k| v[k].isNil }) { Error("PolycombBetaShared: no value for " ++ shareKeys.select { |k| v[k].isNil }).throw };
	ShareOut.kr(\sbus.kr(0), shareKeys.collect { |k| v[k] });
	// the user tables, then each voice's places (\pgeo: the oscillators', the resonators'), played note (\ext 16 .. 39) and
	// offsets (\poff: the oscillators', the resonators')
	ReplaceOut.kr(\sbus.kr(0) + ptabOffset, ptab ++ \pgeo.kr(((0 .. 23) ! 2).flat) ++ ext[16 .. 39] ++ \poff.kr(0 ! 48) ++ (1 ! 24));
	// (the voices' own envelopes: 1 here; PolycombBetaVoiceEnv, after this synth while Voice Gates is on, writes them over)
}).writeDefFile(dir);

chans.do { |n|
// ══ PolycombBetaVoice<n> ═════════════════════════════════════════════════════════════════════════════════════════════
SynthDef(("PolycombBetaVoice" ++ n).asSymbol, {
	var nv = 24;      // (the 24-voice synth's counts: the modulation's channels, the \mbox blocks, the voice tables)
	var c, vi;
	var vnum;
	var sh;
	var s = { |key| var i = shareKeys.indexOf(key); if(i.isNil) { Error("PolycombBetaVoice: no shared value " ++ key).throw }; sh[i] };
	var ptabBus;
	var pitch, gate, cut, viba, detune, stereo;
	var combtype, combgain, combfb, combshelf, color, combkey, mixlaw, combextra, combdc;
	var osckey, osclevel, pitchPart, first, nvoices;
	var precut, preres, postres, postenv, postrnd;
	var pretrem, pretremrate, posttrem, posttremrate;
	var gateK, redraw, redrawL, started, gateRise, onepole;
	var oscPitch, combPitch, oscFreq, combFreq, combPt, oscDetDraw;
	var sig, outs;
	var oscwave, fmamp, fmindex, ringratio, ringdet, shaper, tremlaw, panlaw;
	var modon, mIn, mPitch, mCut, mPre, mRes, mMix, mComb, mDet, mVib, mLevel, mAmp, modOn, modCh, mOne;
	var cutV, detV, vibaV, resV, mixV, modLvl, mBox, mFm, mPan, mTD, mTR, boxGains, panTrig, p2fErr;
	var mPostCut, mOscPitch, mFmDepth, mOscLevel, mPreLevel, mCombWet, mCombColor, mSat, mPwm, mRing;
	var preF, postF, xs, combmix;
	var vEnv;

	// every control in one Control (one unit for all of them, not one per control: a voice is cheap only if this is)
	c = {
		var spec = [
			\vi, 1, \sbus, 0, \vbus, 0, \pitch, 57, \gate, 1, \cut, 0.17, \viba, 0, \detune, 0,
			\stereo, 1, \combgain, 0.994, \combfb, 0.99, \combshelf, -0.5, \color, 8, \combmix, 0.68, \combkey, 0.6,
			\combextra, 0, \combdc, 0, \fmamp, 0, \osckey, 0.46, \osclevel, 1, \precut, 107,
			\preres, 0, \postres, 0.42, \postenv, 0, \pretrem, 0.76,
			\pretremrate, 5.75, \posttrem, 0.7, \posttremrate, 2.75, \ringratio, 1, \ringdet, 0, \fmindex, 0,
			\glide, 0.0017, \oscdet, 0.16, \oscvib, 0.14, \oscvibrate, 1.375,
			\combdet, 0.14, \combvib, 0.12, \combvibrate, 1.5625, \combtype, 0, \mixlaw, 1, \oscwave, 0, \postrnd, 0, \panlaw, 0,
			\shaper, 0, \tremlaw, 0, \mpitch, 0, \mcut, 0,
			\mprecut, 0, \mres, 0, \mmix, 0, \mcombpitch, 0, \mdetune, 0, \mviba, 0, \mlevel, 0, \mamp, 0,
			\mpostcut, 0, \moscpitch, 0, \mfmdepth, 0, \mosclevel, 0, \mprelevel, 0, \mcombwet, 0, \mcombcolor, 0, \msat, 0,
			\mpwm, 0, \mring, 0, \osc2on, 0, \osc2wave, 10, \osc2mix, 0.5, \osc2pitch, 0, \combowndet, 0, \combdamp, 0
		];
		var names = spec[0, 2 ..], outs = Control.names(names).kr(spec[1, 3 ..]), e = ();
		names.do { |name, i| e[name] = outs[i] };
		e
	}.value;
	vi = c[\vi]; vnum = [vi];
	sh = ShareIn.kr(c[\sbus], shareKeys.size);
	ptabBus = c[\sbus] + ptabOffset;

	pitch = c[\pitch];
	gate = c[\gate];
	cut = c[\cut];
	viba = c[\viba];
	detune = c[\detune];
	stereo = c[\stereo];
	combtype = c[\combtype];
	combgain = c[\combgain];
	combfb = c[\combfb];
	combshelf = c[\combshelf];
	color = c[\color];
	combmix = c[\combmix];
	combkey = c[\combkey];
	mixlaw = c[\mixlaw];
	combextra = c[\combextra];
	combdc = c[\combdc];
	oscwave = c[\oscwave];
	fmamp = c[\fmamp];
	osckey = c[\osckey];
	osclevel = c[\osclevel];
	precut = c[\precut];
	preres = c[\preres];
	postrnd = c[\postrnd];
	postres = c[\postres];
	postenv = c[\postenv];
	pretrem = c[\pretrem];
	pretremrate = c[\pretremrate];
	posttrem = c[\posttrem];
	posttremrate = c[\posttremrate];
	ringratio = c[\ringratio];
	ringdet = c[\ringdet];
	panlaw = c[\panlaw];
	shaper = c[\shaper];
	tremlaw = c[\tremlaw];
	fmindex = c[\fmindex];
	nvoices = s.(\nvoices);

	// ── modulation: this voice's channel ──
	modOn = s.(\modOn);
	modCh = vnum.collect { |v, i| Select.kr(s.(\modOwn), [((v - 1) * nv / s.(\modCount)).floor.min(nv - 1) * s.(\modEach), v - 1]) };
	mIn = { |name| modCh.collect { |ch| In.kr(c[name] + ch, 1).asArray[0] * modOn } };
	mOne = { |name| In.kr(c[name], 1).asArray[0] * modOn };
	mPitch = mIn.(\mpitch); mCut = mIn.(\mcut);
	mPre = mIn.(\mprecut).collect { |m| Select.kr(modOn, [0, m]) };
	mRes = mIn.(\mres); mMix = mIn.(\mmix);
	mComb = mIn.(\mcombpitch); mDet = mIn.(\mdetune); mVib = mIn.(\mviba); mLevel = mIn.(\mlevel); mAmp = mIn.(\mamp);
	mBox = { var on = s.(\mboxOn), b = s.(\mboxB);
		{ |k| var base = b + (k * nv); modCh.collect { |ch| In.kr(base + ch, 1).asArray[0] * on } } }.value;
	mFm = mBox.(0); mPan = mBox.(1); mTD = mBox.(2); mTR = mBox.(3);
	cutV = mCut.collect { |m| (cut + m).clip(s.(\cutLo), s.(\cutHi)) }; detV = mDet.collect { |m| (detune + m).clip(0, 1) };
	vibaV = mVib.collect { |m| (viba + m).clip(0, 2) };
	resV = mRes.collect { |m| (postres + m).clip(0, 1) }; mixV = mMix.collect { |m| (combmix + m).clip(0, 1) };
	// the targets that took over the ensemble's LFO destinations (polycombbetabox.scd says what each is)
	mPostCut = mIn.(\mpostcut); mOscPitch = mIn.(\moscpitch); mFmDepth = mIn.(\mfmdepth); mOscLevel = mIn.(\mosclevel);
	mPreLevel = mIn.(\mprelevel); mCombWet = mIn.(\mcombwet); mCombColor = mIn.(\mcombcolor); mSat = mIn.(\msat);
	mPwm = mIn.(\mpwm); mRing = mIn.(\mring);

	// ── a note (this voice's own: a voice made later draws its own on its first block) ──
	gateK = gate > 0;
	first = Impulse.kr(0);
	gateRise = (gateK - Delay1.kr(gateK)).max(0);
	redraw = Trig1.kr(Changed.kr(pitch) + gateRise + first, ControlDur.ir);
	started = Sweep.kr(0, 1) > (0.5 * ControlDur.ir);
	redrawL = (Changed.kr(pitch) + gateRise + Trig1.kr(started, ControlDur.ir)) > 0;
	onepole = { |x, hz| OnePole.kr(x, exp(-2pi * hz / ControlRate.ir)) };


	// ══ PITCH: this voice's (polycombbetabox.scd's PITCH block; what is the same for every voice: the shared synth's) ══
	pitchPart = {
		var oscdet, oscvib, oscvibrate, combdet, combvib, combvibrate, glide;
		var ext, tab, pgeo, poff, look, mapping, octaves, tone, harmonic, keymap, vibs, glided, quant;
		var noteRel, modPitch, modComb, oscM, combM, oscOct, combOct, oscSeq, combSeq, oscTM, combTM, t;
		var detDraw, oscDetTrig, combDetTrig, oscDetAmt, combDetAmt, oscVib, combVib, oscDet, combDet;
		var onceTrig, settled, oscGT, combGT, oscQ, combQ, oscAdd, combAdd, oscS, combS, extNote, vibSin;

		tab = LocalBuf.newFrom(tabRows.collect { |t| t ++ (0 ! (12 - t.size)) }.flat);
		// this voice's places (\pgeo), played note (\ext) and offsets (\poff): the shared synth writes them where its \ptab ends
		pgeo = [In.kr(ptabBus + 396 + (vi - 1), 1).asArray[0], In.kr(ptabBus + 420 + (vi - 1), 1).asArray[0]];
		ext = In.kr(ptabBus + 444 + (vi - 1), 1).asArray[0];
		poff = [In.kr(ptabBus + 468 + (vi - 1), 1).asArray[0], In.kr(ptabBus + 492 + (vi - 1), 1).asArray[0]];
		// a table: a row of `tab`, or \ptab's (the shared synth writes it to its bus): a whole index, clipped to the table,
		// as the 24-voice synth's buffer for \ptab read it (0 while the synth is made, when that buffer was still empty)
		look = { |dyn, index| Select.kr(dyn, [Index.kr(tab, index), In.kr(ptabBus + index.clip(0, 395).floor, 1).asArray[0] * started]) };

		glide = c[\glide];
		oscdet = c[\oscdet];
		oscvib = c[\oscvib];
		oscvibrate = c[\oscvibrate];
		combdet = c[\combdet];
		combvib = c[\combvib];
		combvibrate = c[\combvibrate];

		// the played note (this voice's glide of it, as the shared synth's)
		noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
		vibSin = s.(\vibSin);
		modPitch = vnum.collect { |v, i| (mPitch[i] - mOne.(\mpitch)) + ((vibaV[i] - (viba + mOne.(\mviba)).clip(0, 2)) * vibSin) };
		modComb = vnum.collect { |v, i| mComb[i] - mOne.(\mcombpitch) };

		// the index: the place x Step through the index's chain, + Custom's own step x Step
		mapping = { |st, stu, pd, rnd, inv, q, trig, geo, shaped, custom|
			vnum.collect { |v, i|
				var w = geo[i];
				var r = TRand.kr(0, 1, trig);
				var x = (r * rnd) + ((w * st) * shaped);
				(Select.kr(inv, [x, pd - x]) % 128).round.round(q) + ((w * stu) * custom)
			}
		};
		oscM = mapping.(s.(\oscMapSt), s.(\oscMapStu), s.(\oscMapPd), s.(\oscMapRnd), s.(\oscMapInv), s.(\oscMapQ), redraw + s.(\oscMapTick), [pgeo[0]], s.(\oscShaped), s.(\oscCustom));
		combM = mapping.(s.(\combMapSt), s.(\combMapStu), s.(\combMapPd), s.(\combMapRnd), s.(\combMapInv), s.(\combMapQ), redraw + s.(\combMapTick), [pgeo[1]], s.(\combShaped), s.(\combCustom));

		// the random octave: the shared synth's draw for all voices, or with "each voice" this voice's own (up, down or either
		// way); with Chance below 1 the voice takes it only when its coin says so (polycombbetabox.scd: no draw at Chance 1)
		octaves = { |base, rnd, trig, own, common, dir, chance, coinOn, has|
			var coinTrig = trig * coinOn, firstTrig = Trig1.kr(started, ControlDur.ir) * coinOn;
			vnum.collect {
				var x = TRand.kr(rnd.neg, rnd, trig).round;
				var r = Select.kr(own, [common, Select.kr(dir, [x.abs, x.abs.neg, x])]);
				var takes = Select.kr(Latch.kr(1, coinTrig), [Latch.kr(CoinGate.kr(chance, firstTrig) > 0, firstTrig),
					Latch.kr(CoinGate.kr(chance, coinTrig) > 0, coinTrig)]);
				r = Select.kr(coinOn * has, [r, r * takes]);
				(12 * r) + base }
		};
		oscOct = octaves.(s.(\octBaseO), s.(\octRndO), s.(\octO), s.(\ownO), s.(\commonO), s.(\octDirO), s.(\octChanceO), s.(\coinOnO), s.(\hasO));
		combOct = octaves.(s.(\octBaseC), s.(\octRndC), s.(\octC), s.(\ownC), s.(\commonC), s.(\octDirC), s.(\octChanceC), s.(\coinOnC), s.(\hasC));

		// the law (polycombbetabox.scd's): scale steps, harmonic series, key map; then the voice's offset
		tone = { |m, add, dyn, base, n, octs, post, glissE|
			m.collect { |mi, i|
				var x = mi + add;
				var o = (x / n).floor;
				OnePole.kr((12 * o) + look.(dyn, base + (x - (n * o))) + octs[i] + post, glissE * (1 - first))
			}
		};
		harmonic = { |m, base, octs|
			m.collect { |mi, i|
				var p0 = octs[i] + base;
				(p0 + (12 * mi.abs.max(1e-9).log2 * mi.sign)).clip(-127, 127)
			}
		};
		keymap = { |m, add, dyn, base, octs, whole|
			m.collect { |mi, i|
				var x0 = mi + add, x = Select.kr(whole, [x0, (x0 + 0.0001).floor]);      // (Whole keys: the key below)
				var lo = x.floor;
				var xr = Select.kr(((x - lo) - 0.5).abs < 0.0002, [(x + 0.5).floor, 2 * ((lo + 1) * 0.5).floor]);
				var c = (xr - (12 * (xr / 12).floor)).clip(0, 11);
				x + look.(dyn, base + c) - c + octs[i]
			}
		};
		oscSeq = tone.(oscM, s.(\toneAddO), s.(\oDyn), s.(\oBase), s.(\oSize), oscOct, s.(\tonePostO), s.(\oscGlissE));
		combSeq = tone.(combM, s.(\toneAddC), s.(\cDyn), s.(\cBase), s.(\cSize), combOct, s.(\tonePostC), s.(\combGlissE));
		oscTM = [oscSeq, harmonic.(oscM, s.(\harmBaseO), oscOct), keymap.(oscM, s.(\lawAddO), s.(\oDyn), s.(\oBase), oscOct, s.(\oscWhole))].flop
			.collect { |x, i| Select.kr(s.(\oscMode), x) + poff[0] };
		combTM = [combSeq, harmonic.(combM, s.(\harmBaseC), combOct), keymap.(combM, s.(\lawAddC), s.(\cDyn), s.(\cBase), combOct, s.(\combWhole))].flop
			.collect { |x, i| Select.kr(s.(\combMode), x) + poff[1] };
		extNote = ext;
		oscTM = oscTM.collect { |x, i| Select.kr(s.(\oscPlayed), [x, extNote - (noteRel * (1 - s.(\gatetrns)))]) };
		combTM = combTM.collect { |x, i| Select.kr(s.(\combPlayed), [x, extNote - (noteRel * (1 - s.(\gatetrns)))]) };
		combTM = combTM.collect { |x, i| Select.kr(s.(\combFollow), [x, oscTM[i]]) };      // (Follow the oscillators)

		detDraw = vnum.collect { TRand.kr(-1, 1, redraw + s.(\oscTick)) };
		oscDetAmt = detV.collect { |d| oscdet + s.(\oscDetWide) + d };
		combDetAmt = detV.collect { |d| combdet + s.(\combDetWide) + d };
		vibs = { |amt, rate, rnd| vnum.collect {
			var r = Rand(0, 1), ens = r * rate, ph = Rand(0, 2pi);
			var sn = amt * SinOsc.kr(Select.kr(s.(\vibLaw), [ens, rate * (1 + (((2 * r) - 1) * rnd))]), ph);
			Select.kr(s.(\vibLaw), [onepole.(sn, 8.18), sn])
		} };
		oscVib = vibs.(oscvib, oscvibrate, s.(\oscVibRnd));
		combVib = vibs.(combvib, combvibrate, s.(\combVibRnd));
		onceTrig = Trig1.kr(started, ControlDur.ir);
		oscDetTrig = Select.kr(s.(\detOnce), [redrawL + s.(\oscDetTick), onceTrig]);
		combDetTrig = Select.kr(s.(\detOnce), [redrawL + s.(\combDetTick), onceTrig]);
		oscAdd = s.(\oscAdd); combAdd = s.(\combAdd); oscS = s.(\oscS); combS = s.(\combS);
		oscDet = vnum.collect { |v, i| Latch.kr(detDraw[i], oscDetTrig) };
		combDet = vnum.collect { |v, i| Latch.kr(detDraw[i], combDetTrig) };
		quant = { |x, on, qd, q| Select.kr(on, [x, (x / qd).round * q]) };      // (round pitch)
		oscQ = vnum.collect { |v, i| quant.(oscTM[i] + (oscDetAmt[i] * oscDet[i]), s.(\oscQOn), s.(\oscQd), s.(\oscQq)) };
		combQ = vnum.collect { |v, i| quant.(combTM[i] + (combDetAmt[i] * combDet[i]), s.(\combQOn), s.(\combQd), s.(\combQq)) };
		settled = Sweep.kr(0, 1) > (2.5 * ControlDur.ir);
		oscGT = Select.kr(s.(\oscGlideOn) * settled, [0, s.(\oscGlideT)]);
		combGT = Select.kr(s.(\combGlideOn) * settled, [0, s.(\combGlideT)]);
		glided = { |q, st, time| var x = q + st; Lag.kr(x, time) - x };
		// (the first voice's sums have no modulation terms in the 24-voice synth: the same sums here, so they round the same)
		[
			vnum.collect { |v, i| Select.kr(v > 1.5, [
				(oscQ[i] + oscAdd + mOscPitch[i] + oscVib[i]) + glided.(oscQ[i], oscS, oscGT),
				(oscQ[i] + oscAdd + mOscPitch[i] + oscVib[i] + modPitch[i]) + glided.(oscQ[i], oscS, oscGT)]) },
			vnum.collect { |v, i| Select.kr(v > 1.5, [
				(combQ[i] + combAdd + combVib[i]) + glided.(combQ[i], combS, combGT),
				(combQ[i] + combAdd + combVib[i] + modPitch[i] + modComb[i]) + glided.(combQ[i], combS, combGT)]) },
			combTM,
			oscDet
		]
	}.value;
	oscPitch = pitchPart[0]; combPitch = pitchPart[1]; combPt = pitchPart[2]; oscDetDraw = pitchPart[3];
	oscFreq = oscPitch.clip(s.(\oscLow), 135).midicps;      // (each set's Lowest note)
	// (the resonators' frequency: per voice in the audio path, fD)

	// ══ AUDIO PATH (polycombbetabox.scd's) ══
	p2fErr = { |p|
		var th = p * (2pi / 12);
		(0.092 + (5.039 * th.sin) - (0.588 * th.cos) - (0.716 * (2 * th).sin) + (0.463 * (2 * th).cos)) * 0.01
	};
	panTrig = first + Changed.kr(stereo) + (redraw * (panlaw > 1.5));

	// Voice Gates (PolycombBox): this voice's own amp envelope (PolycombBetaVoiceEnv's, after \poff on the shared bus); else 1
	vEnv = In.kr(ptabBus + 516 + (vi - 1), 1).asArray[0];
	// this voice's Level / Amp factor over the largest among the sounding voices (that one is in the amp envelope)
	modLvl = vnum.collect { |v, i|
		[[(1 + mLevel[i]).max(0), s.(\topL)], [(1 + mAmp[i]).clip(0, 2), s.(\topA)]].collect { |xt|
			var x = xt[0], top = xt[1]; Select.kr(top > 0, [1, x / top.max(1e-9)])
		}.reduce('*') * vEnv
	};

	sig = vnum.collect { |v, i|
		var of = oscFreq[i] * (p2fErr.(oscPitch[i]) * s.(\oscErrOn)).midiratio;
		var pw = (s.(\oscpwB) + mPwm[i]).clip(-1, 1);
		var shp = Select.kr(s.(\shapeOn), [DC.kr(1), (1 + pw.min(0)) + (15 * pw.max(0))]);
		var dep = fmamp + mFmDepth[i] + (8 * of * (fmindex + mFm[i]).clip(0, 2));
		var x = PolyCombOsc.ar(of, oscwave, pw, shp, of * s.(\fmFreqRatio), dep, s.(\regular));
		// Source 2 (polycombbetabox.scd's): off, its oscillator idles and the first source passes as it is
		var osc2on = c[\osc2on], osc2pitch = c[\osc2pitch], osc2wave = c[\osc2wave], osc2mix = c[\osc2mix];
		var r2 = osc2pitch.midiratio, of2 = of * r2;
		var treR;      // (the pre tremolo's rate draw: PolycombBox's Comb Detune reuses it)
		var tre = { |depth, rate|
			var a = 1 - depth, r;
			r = Rand(0, 1); treR = r;
			onepole.(a + (depth * (SinOsc.kr(r * rate, Rand(0, 2pi)) + 1) * 0.5), 8.18)
		};
		var trePost = { |depth, rate|
			var r = Rand(0, 1), ens = r * rate, ph = Rand(0, 2pi);
			var box = rate * (1 + (((2 * r) - 1) * s.(\trR)));
			var sn = SinOsc.kr(Select.kr(tremlaw, [ens, box]), ph);
			var w = (sn * s.(\trInv)).clip(-1, 1);
			Select.kr(tremlaw, [onepole.((1 - depth) + (depth * (sn + 1) * 0.5), 8.18), 1 - (((w + 1) * 0.5) * depth.clip(0, 1))])
		};
		var pr = combPitch[i];
		var col = color + mCombColor[i];
		var lpA = ((0.8 * pr) + 36 + (60 * (127 - col) / 127)).clip(0, 140).midicps;
		var xin, y, wA, wB, wC, m, w, prD, fD;
		x = PolyCombOsc.arMix(x, osc2mix, osc2on, of2, osc2wave, pw, shp, of2 * s.(\fmFreqRatio), dep * r2, s.(\regular));
		x = x * (osclevel + mOscLevel[i]).clip(0, 4) * (1 - (osckey * oscPitch[i] / 127));
		x = PolyCombRing.ar(x, oscFreq[i], ringratio, ringdet * oscDetDraw[i], s.(\ringExp), (s.(\ringAmtB) + mRing[i]).clip(0, 1));
		preF = (precut + mPre[i]).clip(0, 136).midicps;
		x = Select.ar(s.(\preOff), [ReaktorSVF4.ar(x, preF, preres, s.(\preSvfT)), PolyCombBoxFilter.ar(x, preF.clip(20, 20000), preres, s.(\preBoxT))]);
		x = x * tre.(pretrem, pretremrate) * (1 + mPreLevel[i]).max(0);
		// PolycombBox's Comb Detune (polycombbetabox.scd's): the resonator's own draw x Comb Own Detune, on every circuit
		prD = pr + (c[\combowndet] * ((2 * treR) - 1));
		fD = prD.clip(s.(\combLow), 135).midicps;
		xin = OnePoleGate.ar(x, 1 - (2pi * 3464 * SampleDur.ir), s.(\comb2On));
		xin = xin - OnePoleGate.ar(xin, exp(-2pi * 8.18 * SampleDur.ir), s.(\comb2On));
		y = ReaktorComb2.arExact(xin, fD * p2fErr.(prD).midiratio, combgain, lpA, 131.7, combshelf, s.(\comb2On));
		wA = y - OnePoleGate.ar(y, exp(-2pi * 8.18 * SampleDur.ir), s.(\comb2On));
		wB = ReaktorColorComb.arSat(x, fD / (1 + (combextra * fD * SampleDur.ir)), combfb, (127 - col).clip(0, 140).midicps, 0, s.(\satL), s.(\colorOn));
		w = Select.ar(combtype, [wA, wB]);
		w = w * (1 + mCombWet[i]).max(0);
		m = mixV[i];
		wC = ReaktorComb.arLegacy(x, fD, combfb, s.(\satL), m, s.(\combOutL), mixlaw, combextra, combdc, s.(\legacyComb), c[\combdamp]);
		x = Select.ar(mixlaw, [(x * (1 - m)) + (w * m), (x * (m * 0.5pi).cos) + (w * (m * 0.5pi).sin)]);
		x = Select.ar(s.(\legacyComb), [x, wC]);
		x = x * (1 - (combkey * (combPt[i].clip(36, 96) - 36) / 60));
		xs = x;
		postF = (20 + (100 * cutV[i]) + (postenv * s.(\penv)) + mPostCut[i]).clip(0, 136).midicps;
		x = ReaktorSVF4.arMix(x, postF, resV[i], Select.kr(s.(\postOff), [Select.kr(postrnd, [s.(\postSel), TRand.kr(0, 5, redraw)]), -1]));
		x = Select.ar(s.(\postOff), [x, PolyCombBoxFilter.ar(xs, postF.clip(20, 20000), resV[i], s.(\postBoxT))]);
		x = x * (1 + mSat[i]).max(0);
		x = PolyCombEnd.ar(x, s.(\driveC), s.(\shaperPan), shaper);      // (polycombbetabox.scd's end stage: only the one chosen runs)
		x * trePost.(posttrem + mTD[i], posttremrate + mTR[i]) * ((v <= nvoices) * modLvl[i]) / nvoices
	};

	// ── the voice's place on the outputs (polycombbetabox.scd's panners) ──
	boxGains = {
	var comp = nvoices / (nvoices / n).max(1).sqrt;
	var den = s.(\boxDen), half = s.(\boxHalf);
	vnum.collect { |v, i|
		var t = ((v - 1) + half) / den;
		case
		{ n == 1 } { [comp] }
		{ n == 2 } {
			var a = (0.5 + ((t - 0.5) * stereo) + mPan[i]).clip(0, 1) * 0.5pi;
			[a.cos * comp, a.sin * comp]
		}
		{ true } {
			var pos = (((v - 1) / nvoices * stereo) + mPan[i]) * n + 1;
			n.collect { |c|
				var cp = (pos - c) * 0.5;
				cp = cp - ((n / 2) * (cp / (n / 2)).floor);
				(cp < 1) * (cp * pi).sin * comp
			}
		}
	} }.value;
	outs = vnum.collect { |v, i|
		var p = TRand.kr(0, 1, redraw) * (n - 1).max(0) * stereo;
		if(n > 1) { p = Select.kr(panlaw, [p, ((v / nvoices) + (TRand.kr(-1, 1, panTrig) * stereo)).fold(0, 1)]) };
		n.collect { |c| sig[i] * Select.kr(s.(\boxPan), [if(n > 1) { (1 - (p - c).abs).max(0) } { 1 }, boxGains[i][c]]) }
	}[0];
	Out.ar(c[\vbus], outs);
	// (PolycombBox's Sub: this voice's places, added up over the voices at \sbus + 1000 for PolycombBetaOut)
	Out.kr(c[\sbus] + 1000, boxGains[0]);      // (only the voices that sound are made)
}).writeDefFile(dir);

// ══ PolycombBetaOut<n> ═══════════════════════════════════════════════════════════════════════════════════════════════
SynthDef(("PolycombBetaOut" ++ n).asSymbol, {
	var f = { |name, def, lo, hi| OceanodeParameter.kr(name, def, 1, lo, hi, "f").asArray[0] };
	var sh = ShareIn.kr(\sbus.kr(0), shareKeys.size);
	var s = { |key| sh[shareKeys.indexOf(key)] };
	var outs = In.ar(\vbus.kr(0), n).asArray;
	var sublevel = f.(\sublevel, 0, 0, 4), suboct = f.(\suboct, 1, 0, 4), subsemi = f.(\subsemi, 0, 0, 12);
	var subrelease = f.(\subrelease, 1, 0.001, 10), outgain = f.(\outgain, 0, -60, 48);
	var subSine, hpCoef, subG;
	// SubOSC: on each output a sine as loud as Sub Level x that output's peak, before Amp
	// (Sub Law "PolycombBox": the sine at the played note + Sub Transpose, no follower; polycombbetabox.scd)
	subSine = SinOsc.ar(Select.kr(s.(\subOn), [s.(\gp) + 12 + (12 * suboct) + subsemi, s.(\subP)]).clip(0, 135).midicps);
	outs = outs.collect { |o|
		o + (subSine * Select.kr(s.(\subOn), [sublevel + s.(\monoSub), 0]) * OnePole.ar(PeakFollower.ar(o, exp(-1 / (subrelease * SampleRate.ir))), exp(-2pi * 8.18 * SampleDur.ir)))
	};
	outs = outs * (s.(\env) * outgain.dbamp);
	hpCoef = Select.kr(s.(\boxPan), [exp(-2pi * 8.18 * SampleDur.ir), 0.995]);
	outs = (outs - OnePole.ar(outs, hpCoef)) * Select.kr(s.(\boxPan), [1, 1 / 0.995]);
	// PolycombBox's Sub: after Amp and the high-pass, x the sum of the voices' places (\sbus + 1000)
	subG = In.kr(\sbus.kr(0) + 1000, n).asArray;
	outs = outs.collect { |o, c| Select.ar(s.(\subOn), [o, o + (subSine * (s.(\subA) * subG[c]))]) };
	Out.ar(OceanodeOutput.kr(\out), outs);
}).writeDefFile(dir);
};

// ══ PolycombBetaVoiceEnv ════════════════════════════════════════════════════════════════════════════════════════════
// Voice Gates (PolycombBox: every voice its own gate and amp envelope), made by the node only while it is on, right after
// the shared synth: each voice's envelope (the Amp Law's, as the shared synth's) on its gate in \vgate (24 levels, the
// node's), x Velocity (x the gate's held level with Gate Level), to Amp Curve's power, written over the shared synth's 1s
// at \sbus + 964 for the voices. (So the voices pay one bus read for it when it is off.)
SynthDef(\PolycombBetaVoiceEnv, {
	var sh = ShareIn.kr(\sbus.kr(0), shareKeys.size);
	var s = { |key| sh[shareKeys.indexOf(key)] };
	var g = \vgate.kr(0 ! 24);
	var env = g.collect { |x|
		(EnvGen.kr(Env([0, 1, s.(\aS), 0], [s.(\aA), s.(\aD), s.(\aR)], [s.(\aCA), s.(\aCD), s.(\aCR)], 2), x > 0)
			* s.(\vel) * Select.kr(s.(\glOn), [1, Gate.kr(x, x > 0)])).pow(s.(\ampc))
	};
	ReplaceOut.kr(\sbus.kr(0) + ptabOffset + 516, env);
}).writeDefFile(dir);

// ══ PolycombBetaDelta ════════════════════════════════════════════════════════════════════════════════════════════════
// The node's source "Delta" (the ensemble's DELTA), per modulation voice: x = LFO A x \deltalfo1 + LFO B x \deltalfo2 (two
// of the node's LFOs, their source buses \abus / \bbus, -1: none), out = (gain / 4 x low-pass(|x(t) - x(t - time)|)) ^
// power, then a low-pass at \deltalp Hz (PolyCombDelta.krPow, the voices' DELTA before 2026-12-25). Made by the node only
// while Delta is routed, first in the route group (after the LFOs, before the routes).
SynthDef(\PolycombBetaDelta, {
	var nv = 24;
	var read = { |bus| In.kr(bus.max(0), nv) * (bus >= 0) };
	var a = read.(\abus.kr(-1)), b = read.(\bbus.kr(-1));
	var d = nv.collect { |i| PolyCombDelta.krPow(a[i], b[i], \deltalfo1.kr(0), \deltalfo2.kr(1), \deltatime.kr(1), \deltagain.kr(0),
		\deltapow.kr(1), \deltalp.kr(0)) };
	Out.kr(\out.kr(0), d);
}).writeDefFile(dir);
"polycombBetaParts: wrote PolycombBetaShared, PolycombBetaVoiceEnv, PolycombBetaDelta, PolycombBetaVoice / PolycombBetaOut %".format(chans).postln;
)
