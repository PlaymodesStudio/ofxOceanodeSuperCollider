// AbyssReverb: the big reverb of ABYSS, the experimental noise synth firmware for
// the M-VAVE FM-1 (https://github.com/Tentacletunes/abyss, GPL-3.0-only; this is
// a port of it and carries the same licence). Requires the OceanodeAbyss
// extension (ugens/OceanodeAbyss).
//
// Four allpass diffusers into an eight-line feedback delay network with
// Hadamard mixing, run at half the sample rate: dark and very long. Size sets
// the decay from 0.8 s to 60 s and, all the way up, freezes what is in it.
// Shimmer feeds the tail back an octave up. The network is one, fed by the sum
// of the channels (their mean with Sum off); its left output goes to the odd
// channels and its right to the even ones.
(
~synthCreator.value("AbyssReverb", {|n|
    var source, wet, sig, size, tone, mod, shimmer, mx, level, sum;

    size    = OceanodeParameterLag.kr(\size,    0.6,  1, 0.0, 1.0, "vf", 1/30, true);
    tone    = OceanodeParameterLag.kr(\tone,    0.55, 1, 0.0, 1.0, "vf", 1/30, true);
    mod     = OceanodeParameterLag.kr(\mod,     0.3,  1, 0.0, 1.0, "vf", 1/30, true);
    shimmer = OceanodeParameterLag.kr(\shimmer, 0.0,  1, 0.0, 1.0, "vf", 1/30, true);
    level   = OceanodeParameterLag.kr(\inputlevel, 1.0, 1, 0.0, 4.0, "vf", 1/30, true);
    sum     = OceanodeParameterDropdown.kr(\input, 0, 1, "Mean:Sum");
    mx      = OceanodeParameterLag.ar(\mix,     0.5,  n, 0.0, 1.0, "vf", 1/30, true);

    source = In.ar(OceanodeInput.kr(\in), n).asArray;

    wet = AbyssReverb.ar(Mix(source) * Select.kr(sum, [1 / n, 1]) * level, size, tone, mod, shimmer);
    wet = n.collect { |i| if(n == 1, { (wet[0] + wet[1]) * 0.5 }, { wet[i % 2] }) };

    sig = XFade2.ar(source, wet, mx.asArray * 2 - 1);
    Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "ABYSS's big reverb: dark half-rate FDN, 0.8 s to 60 s, freeze at full size, shimmer", category: "Effect/Time/Reverb");
)
