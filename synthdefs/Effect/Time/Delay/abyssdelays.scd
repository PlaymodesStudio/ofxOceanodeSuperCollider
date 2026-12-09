// AbyssDelays: the two feedback delays of ABYSS, the experimental noise synth
// firmware for the M-VAVE FM-1 (https://github.com/Tentacletunes/abyss,
// GPL-3.0-only; this is a port of it and carries the same licence). Requires
// the OceanodeAbyss extension (ugens/OceanodeAbyss).
//
// Multichannel: every channel has its own pair of PT2399-style lines, with its
// own settings (each parameter is a vector), and keeps its place:
//   - Lo-Fi On (ABYSS): stored at half the sample rate, dark, nothing above a
//     quarter of it; Off: at the full rate, the same times and behaviour;
//   - Time 20 ms .. 1.4 s; the read position glides (about 50 ms), so moving a
//     Time bends the pitch;
//   - Feedback up to 1.1. Its path is low-passed (Tone), DC-blocked and soft
//     clipped: over 1 the line runs away into a bounded roar, and decays once
//     the feedback comes down;
//   - Wobble: a slow sine and a flutter on the time (up to about +-29 %), each
//     channel's its own, which widens the image;
//   - Routing Series (line 1 into line 2) or Parallel (both take the input);
//     Cross Feedback sends each line into the other.
// Spread moves line 2's output towards the next channel (the last one's to the
// first): 0 both lines on their own channel, 1 line 2 on its neighbour, a
// ping-pong between a channel's two lines. Mix: 0 dry, 0.5 both in full, 1
// only the delays. Output Clip adds ABYSS's own output stage, a cubic soft clip.
// (ABYSS itself feeds one pair of lines in mono and pans their outputs: that is
// AbyssBox's delay stage.)
(
~synthCreator.value("AbyssDelays", {|n|
    var source, taps, sig, mx, clip, level, spread;
    var time1, time2, fb1, fb2, wob1, wob2, xfb, tone, routing, lofi;
    var each = { |p| p.asArray };

    time1   = each.(OceanodeParameter.kr(\time1, 0.21, n, 0.02, 1.4, "vf"));
    fb1     = each.(OceanodeParameterLag.kr(\feedback1, 0.35, n, 0.0, 1.1, "vf", 1/30, true));
    wob1    = each.(OceanodeParameterLag.kr(\wobble1, 0.1, n, 0.0, 1.0, "vf", 1/30, true));
    time2   = each.(OceanodeParameter.kr(\time2, 0.38, n, 0.02, 1.4, "vf"));
    fb2     = each.(OceanodeParameterLag.kr(\feedback2, 0.35, n, 0.0, 1.1, "vf", 1/30, true));
    wob2    = each.(OceanodeParameterLag.kr(\wobble2, 0.1, n, 0.0, 1.0, "vf", 1/30, true));
    routing = each.(OceanodeParameterDropdown.kr(\routing, 0, n, "Series:Parallel"));
    xfb     = each.(OceanodeParameterLag.kr(\crossfeedback, 0.0, n, 0.0, 1.0, "vf", 1/30, true));
    tone    = each.(OceanodeParameterLag.kr(\tone, 3900, n, 400, 18000, "vf", 1/30, true));
    lofi    = each.(OceanodeParameterDropdown.kr(\lofi, 1, n, "Off:On"));
    spread  = each.(OceanodeParameterLag.kr(\spread, 0.0, n, 0.0, 1.0, "vf", 1/30, true));
    level   = each.(OceanodeParameterLag.kr(\inputlevel, 1.0, n, 0.0, 4.0, "vf", 1/30, true));
    clip    = each.(OceanodeParameterDropdown.kr(\outputclip, 0, n, "Off:On"));
    mx      = each.(OceanodeParameterLag.kr(\mix, 0.3, n, 0.0, 1.0, "vf", 1/30, true));

    source = In.ar(OceanodeInput.kr(\in), n).asArray;

    // per channel: [line 1, line 2]
    taps = n.collect { |ch|
        AbyssDelays.ar(source[ch] * level[ch], time1[ch], fb1[ch], wob1[ch], time2[ch], fb2[ch], wob2[ch],
            xfb[ch], tone[ch], routing[ch], lofi[ch])
    };

    sig = n.collect { |ch|
        var before = (ch - 1).wrap(0, n - 1);   // the channel whose line 2 spreads onto this one
        var wet = taps[ch][0] + (taps[ch][1] * (1 - spread[ch])) + (taps[before][1] * spread[before]);
        var y = (source[ch] * ((1 - mx[ch]) * 2).min(1)) + (wet * 0.5 * (mx[ch] * 2).min(1));
        var q = y.clip(-1.5, 1.5);
        Select.ar(clip[ch], [y, q - (q.cubed * 0.148163)])
    };

    Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "ABYSS's two feedback delays per channel, lo-fi or full rate: series or parallel, cross feedback, wobble, self-oscillation over 1", category: "Effect/Time/Delay");
)
