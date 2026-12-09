// AbyssDelays: the two feedback delays of ABYSS, the experimental noise synth
// firmware for the M-VAVE FM-1 (https://github.com/Tentacletunes/abyss,
// GPL-3.0-only; this is a port of it and carries the same licence). Requires
// the OceanodeAbyss extension (ugens/OceanodeAbyss).
//
// Two PT2399-style lines, one network for all the channels:
//   - stored at half the sample rate: dark and lo-fi;
//   - Time 20 ms .. 1.4 s; the read position glides (about 50 ms), so moving a
//     Time bends the pitch;
//   - Feedback up to 1.1. Its path is low-passed (Tone), DC-blocked and soft
//     clipped: over 1 the line runs away into a bounded roar, and decays once
//     the feedback comes down;
//   - Wobble: a slow sine and a flutter on the time (up to about +-29 %);
//   - Routing Series (line 1 into line 2) or Parallel (both take the input);
//     Cross Feedback sends each line into the other;
//   - Pan places each line's output across the channels (-1 the first, 1 the last).
// The lines are fed by the mean of the channels, or by their sum with Input
// Sum (for a mono source spread over the channels: it arrives at its own
// level, as in AbyssBox). Mix:
// 0 dry, 0.5 both in full, 1 only the delays. Output Clip adds ABYSS's own
// output stage, a cubic soft clip.
(
~synthCreator.value("AbyssDelays", {|n|
    var source, taps, sig, mx, dryG, wetG, pans, clip, sum, level;
    var time1, time2, fb1, fb2, wob1, wob2, xfb, tone, routing;

    time1   = OceanodeParameter.kr(\time1, 0.21, 1, 0.02, 1.4, "vf");
    fb1     = OceanodeParameterLag.kr(\feedback1, 0.35, 1, 0.0, 1.1, "vf", 1/30, true);
    wob1    = OceanodeParameterLag.kr(\wobble1, 0.1, 1, 0.0, 1.0, "vf", 1/30, true);
    time2   = OceanodeParameter.kr(\time2, 0.38, 1, 0.02, 1.4, "vf");
    fb2     = OceanodeParameterLag.kr(\feedback2, 0.35, 1, 0.0, 1.1, "vf", 1/30, true);
    wob2    = OceanodeParameterLag.kr(\wobble2, 0.1, 1, 0.0, 1.0, "vf", 1/30, true);
    pans    = [OceanodeParameterLag.kr(\pan1, -0.5, 1, -1.0, 1.0, "vf", 1/30, true),
               OceanodeParameterLag.kr(\pan2, 0.5, 1, -1.0, 1.0, "vf", 1/30, true)].collect { |p| p.asArray[0] };
    routing = OceanodeParameterDropdown.kr(\routing, 0, 1, "Series:Parallel");
    xfb     = OceanodeParameterLag.kr(\crossfeedback, 0.0, 1, 0.0, 1.0, "vf", 1/30, true);
    tone    = OceanodeParameterLag.kr(\tone, 3900, 1, 400, 18000, "vf", 1/30, true);
    sum     = OceanodeParameterDropdown.kr(\input, 0, 1, "Mean:Sum");
    level   = OceanodeParameterLag.kr(\inputlevel, 1.0, 1, 0.0, 4.0, "vf", 1/30, true);
    clip    = OceanodeParameterDropdown.kr(\outputclip, 0, 1, "Off:On");
    mx      = OceanodeParameterLag.kr(\mix, 0.3, n, 0.0, 1.0, "vf", 1/30, true).asArray;

    source = In.ar(OceanodeInput.kr(\in), n).asArray;

    taps = AbyssDelays.ar(Mix(source) * Select.kr(sum.asArray[0], [1 / n, 1]) * level.asArray[0],
        time1.asArray[0], fb1.asArray[0], wob1.asArray[0], time2.asArray[0], fb2.asArray[0], wob2.asArray[0],
        xfb.asArray[0], tone.asArray[0], routing.asArray[0]);

    sig = n.collect { |ch|
        var wet = 2.collect { |q|
            var g = if(n == 1, { 0.5 }, { (1 - (((pans[q] + 1) * 0.5 * (n - 1)) - ch).abs).max(0) });
            taps[q] * g
        }.sum;
        var y = (source[ch] * ((1 - mx[ch]) * 2).min(1)) + (wet * (mx[ch] * 2).min(1));
        var q = y.clip(-1.5, 1.5);
        Select.ar(clip.asArray[0], [y, q - (q.cubed * 0.148163)])
    };

    Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "ABYSS's two lo-fi feedback delays: series or parallel, cross feedback, wobble, self-oscillation over 1", category: "Effect/Time/Delay");
)
