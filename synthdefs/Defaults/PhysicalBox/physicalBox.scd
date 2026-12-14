// PhysicalBox: a physical-modelling voice (PhysicalVoice, ugens/OceanodePhysical)
// per voice, around it the shared modular parts:
//
//   ModGate<N> -> ModLfo / ModEnv / ModRoute (scModulation) -> PhysicalBoxVoice
//   (one per voice, two pickups) -> PhysicalBoxSpread<C> (speakers)
//   -> [mixerProSat / EQ / Echo / Rvb <C>] -> [PhysicalBoxSpace<C>]
//
//   PhysicalBoxVoice   \gatebus: the voice's gate (ModGate: gate x level; the
//                      level is the velocity). \pitch (MIDI) or \pitch_ar with
//                      \pitch_sel 1. Every PhysicalVoice input by name (\material,
//                      \bow, ...), and the modulation (per-voice control buses,
//                      the node sets bus + voice): \mpitch (st) \mmat \mexc
//                      (excite and listen) \mpos \mhard \mpress \mspeed \mbreath
//                      \mscrape \mbright (A and B) \mdecay (octaves of decay time)
//                      \mshape \mcouple \mcascade \mamp (\vca 1: an envelope is the
//                      VCA). \in: an audio bus into the Ext exciter. -> \out
//                      (audio, 2: the pickups); \vis + voice * 4: level, gate, note.
//   PhysicalBoxSpread<C>  16 voices x 2 pickups on \in (32) onto C speakers: voice
//                      i at \pan[i] + \mpan, its pickups \width apart (0..1);
//                      the PolyCombSpread placement (more than 2: a ring, or
//                      \line 1 a line) and level compensation.
//   PhysicalBoxSpace<C>   MicroSpace reverb on
//                      the C channels (pairs for C > 2): \mix \time \damp \hp
//                      \diff \freeze, \on crossfades it out (the node pauses it).
(
var root, dir, names, defs, d, pause;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = root +/+ "PhysicalBox";
File.mkdir(root); File.mkdir(dir);
names = PhysicalVoice.names;
defs = PhysicalVoice.defaults;
d = { |name| defs[names.indexOf(name)] };
// A voice silent (both pickups, before its VCA) with its gate down for 0.1 s
// pauses itself; re-armed 4 x / s, so a resume while still silent pauses it
// again (an audio input on \in: the node sends \pauser 0). The node
// resumes it with the gate of its next note and wakes it (\wake) when its
// controls change, so their lags settle before it pauses. \pauser 0 (the
// default, and wherever the node cannot see a gate open): never.
pause = { |sig|
    var closed = A2K.kr(In.ar(\gatebus.kr(0), 1)) <= 0;
    var awake = Sweep.kr(\wake.tr(0), 1) < 0.2;   // each \wake: 0.2 s more
    PauseSelf.kr(closed * A2K.kr(DetectSilence.ar(sig.asArray.collect(_.abs).sum, 1e-5, 0.1)) * (1 - awake) * LFPulse.kr(4) * \pauser.kr(0));
};

SynthDef(\PhysicalBoxVoice, {
    var m = { |name| In.kr(NamedControl.kr(name, 0), 1) };
    var p = { |name| NamedControl.kr(name, d.(name)) };
    var modded = { |name, mod, lo, hi| (p.(name) + m.(mod)).clip(lo, hi) };
    var gb = \gtrbus.kr(-1), gg = In.kr(gb.max(0), 31) * (gb >= 0);   // Global Pitch: transpose, scale, detune (scGlobalPitch.h)
    var gt = gg[14] * 0.01 * Rand(-1, 1);   // each voice's detune (the transpose is in gq)
    var gq = { |p| var r = p.round, q = p + (((((r < gg[17]) * gg[30]) + ((r >= gg[17]) * gg[1])) > 0.5) * Select.kr(r.mod(12) + ((r < gg[17]) * 12), gg[2..13] ++ gg[18..29])), w = gg[16] + (((q - gg[16]) / 12).floor * 12); q + gg[0] - (gg[15] * 12 * ((q + gg[0] - w) / 12).floor) };
    var note = gq.(Select.kr(\pitch_sel.kr(0), [\pitch.kr(60), A2K.kr(\pitch_ar.ar(60))])) + gt + m.(\mpitch);
    var gate = In.ar(\gatebus.kr(0), 1);
    var decay = 2 ** m.(\mdecay), bright = m.(\mbright);
    var given = (
        freq: note.clip(0, 140).midicps,
        gate: gate,
        strk: \strk.tr(0),
        material: modded.(\material, \mmat, 0, 1),
        excite: modded.(\excite, \mexc, 0, 1),
        listen: modded.(\listen, \mexc, 0, 1),
        pos: modded.(\pos, \mpos, 0, 1),
        hardness: modded.(\hardness, \mhard, 0, 1),
        bowpress: modded.(\bowpress, \mpress, 0, 1.2),
        bowspeed: modded.(\bowspeed, \mspeed, 0, 1),
        breath: modded.(\breath, \mbreath, 0, 1.2),
        scrapespeed: modded.(\scrapespeed, \mscrape, 0, 1),
        abright: (p.(\abright) + bright).clip(0, 1),
        bbright: (p.(\bbright) + bright).clip(0, 1),
        adecay: (p.(\adecay) * decay).clip(0.01, 60),
        bdecay: (p.(\bdecay) * decay).clip(0.01, 60),
        bshape: modded.(\bshape, \mshape, 0, 1),
        couple: modded.(\couple, \mcouple, 0, 1),
        cascade: modded.(\cascade, \mcascade, 0, 1)
    );
    var pairs = names.collect({ |name| [name, given[name] ?? { p.(name) }] }).flatten;
    var ext = In.ar(\in.kr(0), 1);
    var sig = PhysicalVoice.ar(ext, pairs, NamedControl.kr(\bfweights,0!6).lag(0.03));
    var vca = \vca.kr(0, 1/30, fixedLag: true).clip(0, 1);   // fractional: a snapshot morph crossfades the paths
    var amp = ((1 + m.(\mamp)).clip(0, 2) * (1 - vca)) + (m.(\mamp).clip(0, 1) * vca);
    sig = LeakDC.ar(Sanitize.ar(sig));
    pause.(sig);
    sig = sig * amp * \level.kr(0).dbamp * \master.kr(0.6, 0.02) * \normalization.kr(0.25);
    Out.ar(\out.kr(0), sig);
    Out.kr(\vis.kr(0) + (\voice.kr(0) * 4), [Amplitude.kr(sig.sum * 0.5, 0.01, 0.2), A2K.kr(gate), note, 0]);
}).writeDefFile(dir);

(1..16).do { |c|
    SynthDef(("PhysicalBoxSpread" ++ c).asSymbol, {
        var v = \voices.kr(1).clip(1, 16);
        var sig = In.ar(\in.kr(0), 32).asArray;
        var pos = (NamedControl.kr(\pan, 0.5 ! 16) + Sanitize.kr(In.kr(\mpan.kr(0), 16))).asArray.collect { |x| x.lag(0.02) };
        var width = \width.kr(0.5).clip(0, 1);
        var line = \line.kr(0).clip(0, 1);
        var comp = (v / c).max(1).sqrt.reciprocal;
        var place = { |x, at|
            if(c == 1) { [x] } {
                if(c == 2) { Pan2.ar(x, (at.clip(0, 1) * 2) - 1) } {
                    PanAz.ar(c, x, ((at * 2) * (1 - line)) + ((at.clip(0, 1) * 2 * (c - 1) / c) * line), 1, 2, 0)
                }
            }
        };
        var out = 16.collect { |i|
            var on = i < v;
            var l = sig[i * 2] * on, r = sig[i * 2 + 1] * on;
            if(c == 1) { [(l + r) * 0.7071] } {
                place.(l, pos[i] - (width * 0.25)) + place.(r, pos[i] + (width * 0.25))
            }
        }.sum;
        Out.kr(\vis.kr(0), pos);
        Out.ar(\out.kr(0), out * comp);
    }).writeDefFile(dir);

    SynthDef(("PhysicalBoxSpace" ++ c).asSymbol, {
        var dry = In.ar(\in.kr(0), c).asArray;
        var on = \on.kr(1).lag(0.05);
        var mix = \mix.kr(0.25).clip(0, 1) * on;
        var freeze = \freeze.kr(0, 0.05).clip(0, 1);   // lagged: a switch (or a morph's) does not cut the input in one block
        var feed = dry * on * (1 - freeze);
        var wet = OceanodeMicroSpace.ar(feed,
            (\time.kr(0.8).clip(0, 1.2) * (100/1.2)),
            \diff.kr(0.7).clip(0, 1),
            \hp.kr(0.05).clip(0, 1) * -12,
            \damp.kr(0.5).clip(0, 1) * -12,
            0.8, 1, nil, freeze);
        Out.ar(\out.kr(0), dry * (1 - mix) + (wet * mix));
    }).oceanodeShare.writeDefFile(dir);   // OceanodeMicroSpace marks it
};
"PhysicalBox SynthDefs written to ".post; dir.postln;
)
