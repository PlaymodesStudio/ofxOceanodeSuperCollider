// AnalogBox's Comb effect, at the speaker count (ABFxComb<C>): a comb filter
// tuned to a pitch, ringing at its harmonics.
//   \follow 0: one comb at \pitch (MIDI note).
//   \follow 1: one comb per voice at that voice's note (\note: AnalogBox's
//     note bus, control, the voices' pitches, modulation included), excited
//     only while the voice sounds (\gates: the voices' gates, audio), so a
//     chord rings as a chord and each comb rings out after its note.
//   \coarse (semitones) and \fine (cents) move every comb's pitch.
//   \decay: seconds to -60 dB; \tone: a lowpass on the ringing; \mix: dry/wet.
// The wet is power-normalized (a comb's white-noise gain at that feedback),
// so a longer decay rings longer, not louder.
(
var root, dir;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = root +/+ "AnalogBox";
File.mkdir(root); File.mkdir(dir);

(1..16).do { |c|
    SynthDef(("ABFxComb" ++ c).asSymbol, {
        var maxVoices = 16;
        var sig = In.ar(\in.kr(0), c).asArray;
        var follow = \follow.kr(0) > 0.5;
        var voices = \voices.kr(1).clip(1, maxVoices);
        var shift = \coarse.kr(0, 0.05) + (\fine.kr(0, 0.05) * 0.01);
        var notes = In.kr(\note.kr(0), maxVoices);
        var gates = In.ar(\gates.kr(0), maxVoices);
        var decay = \decay.kr(1.5, 0.05).clip(0.01, 30);
        var weights = maxVoices.collect { |i|
            var sounding = Lag.ar((gates[i] > 0) * (i < voices), 0.005);
            Select.ar(follow, [DC.ar(if(i == 0) { 1 } { 0 }), sounding])
        };
        var delays = maxVoices.collect { |i|
            var p = Select.kr(follow, [\pitch.kr(48, 0.05), notes[i]]) + shift;
            p.clip(12, 127).midicps.reciprocal
        };
        // power gain of a comb at its feedback: g = 0.001 ** (delay / decay)
        var norms = delays.collect { |d| (1 - (0.001 ** (2 * d / decay))).max(0).sqrt };
        var count = Lag.kr(A2K.kr(weights.sum).max(1), 0.3);
        var wet = sig.collect { |x|
            var rings = maxVoices.collect { |i|
                CombC.ar(x * weights[i], 1 / 12.midicps, delays[i], decay) * norms[i]
            };
            LPF.ar(LeakDC.ar(rings.sum / count.sqrt), \tone.kr(12000, 0.05).clip(200, 20000))
        };
        var mixed = XFade2.ar(sig, wet, \mix.kr(0.5, 0.05).clip(0, 1) * 2 - 1);
        Out.ar(\out.kr(0), LinXFade2.ar(sig, mixed, \on.kr(1, 0.03) * 2 - 1));
    }).writeDefFile(dir);
};
)
