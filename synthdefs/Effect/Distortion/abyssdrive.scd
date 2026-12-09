// AbyssDrive: the DRIVE of ABYSS, the experimental noise synth firmware for the
// M-VAVE FM-1 (https://github.com/Tentacletunes/abyss, GPL-3.0-only; this is a
// port of it and carries the same licence). Requires the OceanodeAbyss
// extension (ugens/OceanodeAbyss).
//
// Six types, each channel with its own settings:
//   Soft      a cubic soft clip (about linear to half scale, flat from 1.5)
//   Hard      a hard clip at full scale
//   Fold      a triangle wavefolder: over the top and back down
//   Fuzz      asymmetric: round on top, flat at the bottom (LM386-ish)
//   Crush     bits taken off as Drive rises (16 down to 2)
//   Decimate  sample and hold: one sample kept of up to 51 (at 44.1 kHz)
// Drive is the gain into the clippers (x 1 .. x 47, level trimmed as it rises).
// Tone is a one-pole low-pass on the driven signal, Mix blends it with the dry.
// Output Clip adds ABYSS's own output stage, the same cubic soft clip.
// It is tuned for signals around full scale, as ABYSS's voice is: Input Level
// brings a quieter source up to it (and Output Level back down).
(
~synthCreator.value("AbyssDrive", {|n|
    var source, sig, type, drive, tone, mx, clip, inLevel, outLevel;

    type     = OceanodeParameterDropdown.kr(\type, 0, n, "Soft:Hard:Fold:Fuzz:Crush:Decimate");
    drive    = OceanodeParameterLag.kr(\drive, 0.3, n, 0.0, 1.0, "vf", 1/30, true);
    tone     = OceanodeParameterLag.kr(\tone, 18000, n, 400, 18000, "vf", 1/30, true);
    mx       = OceanodeParameterLag.kr(\mix, 1.0, n, 0.0, 1.0, "vf", 1/30, true);
    inLevel  = OceanodeParameterLag.ar(\inputlevel, 1.0, n, 0.0, 8.0, "vf", 1/30, true);
    outLevel = OceanodeParameterLag.ar(\outputlevel, 1.0, n, 0.0, 2.0, "vf", 1/30, true);
    clip     = OceanodeParameterDropdown.kr(\outputclip, 0, n, "Off:On");

    source = In.ar(OceanodeInput.kr(\in), n).asArray;

    sig = n.collect { |i|
        var y = AbyssDrive.ar(source[i] * inLevel.asArray[i], type.asArray[i], drive.asArray[i], tone.asArray[i], mx.asArray[i]);
        var q = y.clip(-1.5, 1.5);
        Select.ar(clip.asArray[i], [y, q - (q.cubed * 0.148163)]) * outLevel.asArray[i]
    };

    Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "ABYSS's drive: soft, hard, fold, fuzz, bit crush and decimate, with tone and mix", category: "Effect/Distortion");
)
