// AbyssReverb: the big reverb of ABYSS, the experimental noise synth firmware for
// the M-VAVE FM-1 (https://github.com/Tentacletunes/abyss, GPL-3.0-only; this is
// a port of it and carries the same licence). Requires the OceanodeAbyss
// extension (ugens/OceanodeAbyss).
//
// Four allpass diffusers into an eight-line feedback delay network with
// Hadamard mixing, run at half the sample rate: dark and very long. Size sets
// the decay from 0.8 s to 60 s and, all the way up, freezes what is in it.
// Shimmer feeds the tail back an octave up.
//
// Multichannel: every channel has its own network, with its own settings (each
// parameter is a vector), and keeps its place. A network has two outputs (ABYSS's
// left and right): the odd channels take the first and the even ones the second,
// so the same signal on two channels still comes out wide. Spread sends the
// other output to the next channel (the last one's to the first): 0 each channel
// on its own, 1 its tail across it and its neighbour.
// (ABYSS itself feeds one network in mono: that is AbyssBox's reverb stage.)
(
~synthCreator.value("AbyssReverb", {|n|
    var source, wet, sig, size, tone, mod, shimmer, mx, level, spread;
    var each = { |p| p.asArray };

    size    = each.(OceanodeParameterLag.kr(\size,    0.6,  n, 0.0, 1.0, "vf", 1/30, true));
    tone    = each.(OceanodeParameterLag.kr(\tone,    0.55, n, 0.0, 1.0, "vf", 1/30, true));
    mod     = each.(OceanodeParameterLag.kr(\mod,     0.3,  n, 0.0, 1.0, "vf", 1/30, true));
    shimmer = each.(OceanodeParameterLag.kr(\shimmer, 0.0,  n, 0.0, 1.0, "vf", 1/30, true));
    spread  = each.(OceanodeParameterLag.kr(\spread,  0.0,  n, 0.0, 1.0, "vf", 1/30, true));
    level   = each.(OceanodeParameterLag.kr(\inputlevel, 1.0, n, 0.0, 4.0, "vf", 1/30, true));
    mx      = each.(OceanodeParameterLag.ar(\mix,     0.5,  n, 0.0, 1.0, "vf", 1/30, true));

    source = In.ar(OceanodeInput.kr(\in), n).asArray;

    // per channel: [its own output, the other one]
    wet = n.collect { |ch|
        var both = AbyssReverb.ar(source[ch] * level[ch], size[ch], tone[ch], mod[ch], shimmer[ch]);
        [both[ch % 2], both[1 - (ch % 2)]]
    };

    sig = n.collect { |ch|
        var before = (ch - 1).wrap(0, n - 1);   // the channel whose other output spreads onto this one
        var w = wet[ch][0] + (wet[before][1] * spread[before]);
        XFade2.ar(source[ch], w, mx[ch] * 2 - 1)
    };

    Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "ABYSS's big reverb per channel: dark half-rate FDN, 0.8 s to 60 s, freeze at full size, shimmer", category: "Effect/Time/Reverb");
)
