// ModLfoX<N>: shared LFO engine for all box synths. Classic, Noise and
// Random modes share one clock; modeweights blends them without rebuilding.
//
//   \rtype 1  Stepped: a new random value each cycle (sample & hold), at the
//             voice's own phase; glided by a one-pole of time \rsmooth (s)
//   \rtype 2  Smooth: the cycle's values joined by a cubic (Catmull-Rom) curve
//   \rtype 3  Jumps: Stepped + Smooth wrapped into 0..1
//   \steps    the output quantized to that many levels (0: off)
// The random values are a hash of the cycle number (and \seed) and, unless
// \rshare 1 (one series for every voice, each at its own phase), of the
// voice's index: each voice its own random.
//
//   \wander, \wanderrate  Rate Wander: Hz added to each voice's free-running
//             rate, wander x an LFNoise2 of its own per voice (at wanderrate
//             Hz). The sum may go below 0 (the phase then runs backwards).
//             Transport-locked sweeps ignore it. 0: no effect.
//   \smooth   a one-pole low-pass on the output (time T s, cutoff 1/T Hz:
//             coef exp(-2pi / (T x ControlRate))), per voice. 0: bypass.
//   \vgain    per voice gain (Damp: a static taper across the voices), after
//             \smooth. 1: no effect.
//
// ModLfoXE<N>: ModLfoX and these stages (the node uses it only for an LFO that
// sets one of them; ModLfoX itself is unchanged), each a no-op at its default:
//   \trigmode 3  Restart: a note (a gate rise, or \retrig changing: a new
//             pitch while the gate is open) restarts the cycle; the output keeps
//             running through the release (modes 1 / 2 hold it at 0 then)
//   \detunecurve  the per voice random rate (Detune) is detune x r ^ curve,
//             r 0..1 drawn per voice (2: PolyComb's Random Rate). 1: as ModLfoX
//   \exp     the wave (0..1) to this power, right after the wave (before
//             Gain, S&H, Pow, BiPow, Steps). 1: off
//   \rseq    the random models read a fixed sequence instead of the hash: 1 / 2 the Reaktor PolyComb's MONO LFO 1 / 2
//             Random levels, 3 its Brown levels (256 each, -1..1; the ensemble's generator from its fixed seeds).
//             The sequence advances once per cycle (Random: and on every restart; Brown: on a restart in the cycle's
//             second half), from the synth's start, through restarts; one series for all voices (voice 1's cycles).
//             0: the hash (as ModLfoX)
// Every choice in ModLfoXE reaches its graph as a Select index or a 0 / 1 weight (no buffers), so a lazy graph UGen
// can compute only what is chosen.
//   \stepround 1: Steps rounds to the nearest of its levels (PolyComb's Q) instead of flooring. 0: as ModLfoX
//   \oscale, \ooffset  out x scale + offset, held in 0..1 (after Steps, before
//             Smooth). 1, 0: off
//   \amamt .. \aminv  AM across the voices (after Smooth): out x ((1 - amt) +
//             amt x a), a = w ^ \ampow (\aminv 1: 1 - a), w of ph = voice /
//             \amvoices x \amlen + \amphase (+ the control bus \amphasebus, a
//             matrix target, when >= 0): 0 (1 + sin 2 pi ph) / 2, 1 frac(ph),
//             2 1 - frac(ph), 3 frac(ph) > \ampow / 10. \amamt 0: off
//   \gated, \gthresh, \gdecay, \grelease  Gated (last): the output becomes a
//             pluck, 1 ms up to 1 then down to 0 in \gdecay s (curve -7) while it
//             stays above \gthresh, from where it is to 0 in \grelease s once
//             below; started each time it rises through \gthresh. 0: off
(
var root, dir, valueNoise2, brownData, rnd1Data, rnd2Data;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = root +/+ "Modulation";
File.mkdir(root); File.mkdir(dir);

// (ModLfoXE \rseq) the Reaktor PolyComb's MONO LFO sequences (polycombbetabox.scd's tables until 2026-12-25)
brownData = [0.3064, 0.2583, -0.9580, 0.1713, -0.6111, -0.1398, -0.1860, -0.5259, -0.5713, 0.6259, -0.6323, 0.0138, -0.3786, 0.5404, 0.7007, -0.7015,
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
	0.5948, 0.9115, -0.4307, -0.9947, 0.4287, 0.5530, 0.3965, 0.2927, 0.3617, 0.6764, -0.2536, 0.2212, -0.1379, 0.9792, -0.4179, -0.1174];
rnd1Data = [0.5693, -0.7419, 0.3240, 0.9728, -0.6889, -0.2076, 0.5525, -0.2777, -0.0060, -0.4031, 0.9228, 0.6459, 0.6952, -0.3509, 0.3431, 0.5184,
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
	-0.3173, -0.8216, 0.4780, 0.7792, 0.5619, -0.5104, -0.2852, -0.8654, -0.9762, -0.8418, -0.8558, 0.0599, 0.2723, 0.0630, -0.9639, -0.3204];
rnd2Data = [0.0000, -0.3448, -0.6952, -0.3250, 0.1068, -0.4834, 0.4897, -0.3975, -0.6300, 0.2567, -0.6258, 0.8256, -0.8273, 0.2978, 0.6435, 0.7897,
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
	-0.3941, -0.5969, 0.6573, -0.0448, 0.2921, 0.5697, -0.1495, 0.7580, 0.5265, 0.1831, -0.2656, 0.5105, -0.0349, 0.3783, -0.0405, 0.2419];

valueNoise2 = { |x, y, salt = 0|
    // Stagger knots between voices; random values have no forced 0.5 crossing.
    var nx = x + 0.371 - (y * 0.754877666), ny = y + 0.619;
    var ix = nx.floor, iy = ny.floor, fx = nx - ix, fy = ny - iy;
    var value = { |cx, cy|
        ((((cx % 4096) * 12.9898) + ((cy % 4096) * 78.233) + salt).sin * 43758.5453).frac
    };
    var u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    var n00 = value.(ix, iy), n10 = value.(ix + 1, iy);
    var n01 = value.(ix, iy + 1), n11 = value.(ix + 1, iy + 1);
    var a = n00 + ((n10 - n00) * u), b = n01 + ((n11 - n01) * u);
    (a + ((b - a) * v)).clip(0, 1)
};

(1..32).do { |n|
  [false, true].do { |ext|
    var kv = { |name, def| NamedControl.kr(name, def ! n) };
    SynthDef(("ModLfoX" ++ if(ext, "E", "") ++ n).asSymbol, {
        var customPow = { |value, powAmt|
            var k1 = 2 * powAmt * 0.99999;
            var k2 = k1 / ((powAmt.neg * 0.999999) + 1);
            var k3 = (k2 * value.abs) + 1;
            value * (k2 + 1) / k3.max(1.0e-6)
        };
        var reflect = { |v| v + ((v < 0) * v.neg) + ((v > 1) * (1 - v)) };
        var mode = \trigmode.kr(0), gate = A2K.kr(InFeedback.ar(\gate.kr(0), n)) > 0;
        // (ModLfoXE: a new pitch while the gate is open restarts a Restart LFO too)
        var gateRise = if(ext, { ((HPZ1.kr(gate) > 0) + (Changed.kr(\retrig.kr(0)) * (mode > 2.5))) * (mode > 0) }, { (HPZ1.kr(gate) > 0) * (mode > 0) });
        // one-shot: mode 2 (ModLfoXE: not 3)
        var oneShot = { if(ext, { InRange.kr(mode, 1.5, 2.5) }, { mode > 1.5 }) };
        var manualReset = Changed.kr(\reset.kr(0));
        var sourceSeed=Select.kr(\seed.kr(0)>0,[TRand.kr(1,8192,manualReset+Impulse.kr(0)),\seed.kr(0)]);
        var elapsed = Sweep.kr(gateRise + manualReset,Select.kr(\transport.kr(0)>0,[1,In.kr(\transportbus.kr(0)+1)]));
        var restartSec = \restartsec.kr(0);
        var periodic = (HPZ1.kr((elapsed / restartSec.max(0.001)).floor) > 0) * (restartSec > 0) * (mode > 0) * gate;
        var reset = manualReset + gateRise + periodic;
        var freq = kv.(\freq, 1), detune = kv.(\freqdetune, 0);
        var spread = n.collect { |i| TRand.kr(0, 1, reset.asArray.wrapAt(i) + Impulse.kr(0)) };
        // Rate Wander: each voice its own slow noise (n LFNoise2s, not one copied)
        var wander = \wander.kr(0) * n.collect { LFNoise2.kr(\wanderrate.kr(0.5)) };
        var freeSweep = Sweep.kr(reset, freq + (if(ext, { Select.kr((\detunecurve.kr(1) - 1).abs > 1.0e-4, [spread, spread.pow(\detunecurve.kr(1))]) }, { spread }) * detune) + wander);
        var clock=In.kr(\transportbus.kr(0),4), linked=\transport.kr(0);
        var absolute=clock[0]*kv.(\cpb,1);
        var origin=Latch.kr(absolute.ceil,reset+(Changed.kr(clock[2])*clock[1])+Impulse.kr(0));
        var locked=Select.kr(mode>0,[absolute,(absolute-origin).max(0)]);
        var sweep=Select.kr(linked>0,[freeSweep,locked]);
        var randomSweep=Select.kr((linked>0)*(mode<0.5)*(\repeatloop.kr(1)<0.5),[sweep,clock[3]*kv.(\cpb,1)]);
        var phoff = kv.(\phoff, 0);
        // the random types: per voice, a new value each cycle at the voice's own phase
        var rpos = (Select.kr(oneShot.value,[randomSweep,randomSweep.clip(0,0.999999)]) * (1 - \hold.kr(0))) + \initphase.kr(0) + phoff;
        var rcycle = Select.kr(linked>0,[rpos.floor,RunningMax.kr(rpos.floor,reset+Changed.kr(clock[2])+Impulse.kr(0))]),rfrac=(rpos-rcycle).clip(0,1);
        // \rshare 0: each voice its own values; 1: one series for every voice
        var rsalt = sourceSeed * 7.13;
        var sharing = \rshare.kr(0).clip(0, 1);
        // Blend stable random fields. Moving the hash seed would redraw every
        // value, and thresholding sharing would jump at the morph midpoint.
        var rhash = { |c|
            var salt = ((c % 8192) * 12.9898) + rsalt;
            var common = (salt.sin * 43758.5453).frac;
            var independent = ((salt + (((0 .. (n - 1)) + \voffset.kr(0)) * 3.7193)).sin * 43758.5453).frac;
            (independent * (1 - sharing)) + (common * sharing)
        };
        var v3 = rhash.(rcycle), v2 = rhash.(rcycle - 1), v1 = rhash.(rcycle - 2), v0 = rhash.(rcycle - 3);
        // (ModLfoXE \rseq: a fixed sequence, counted through restarts; values before its start 0.5)
        // (the tables are constants chosen by Select, not buffers: the graph stays one of Selects and weights. One series
        // for all voices, counted on voice 1's cycles: the PolyComb MONO LFOs are one value for all voices)
        var seqv = if(ext, {
            var sel = \rseq.kr(0).round.clip(0, 3);
            var tab = rnd1Data ++ rnd2Data ++ brownData;
            var rpos0 = rpos.asArray[0], rcycle0 = rcycle.asArray[0], reset0 = reset.asArray[0];
            var frac0 = Delay1.kr(rpos0 - rpos0.floor);
            var count = PulseCount.kr((HPZ1.kr(rcycle0) > 0) + (reset0 * Select.kr(sel > 2.5, [1, frac0 >= 0.5])));
            // (nested Selects of at most 63 inputs, the index included (62 choices): a lazy graph UGen keeps a Select's input count in 6 bits)
            var groups = tab.clump(62);
            var pick = { |i| Select.kr((i / 62).floor, groups.collect { |g| Select.kr(i % 62, g) }) };
            var at = { |k| Select.kr(k < 0, [(pick.(((sel - 1).max(0) * 256) + (k.max(0) % 256)) + 1) * 0.5, 0.5]) };
            [at.(count), at.(count - 1), at.(count - 2), at.(count - 3)]
        }, { nil });
        var vs = if(ext, { [v3, v2, v1, v0].collect { |v, i| Select.kr(\rseq.kr(0) > 0.5, [v, seqv[i]]) } }, { [v3, v2, v1, v0] });
        var rstepped = OnePole.kr(vs[0], exp(-1 / (\rsmooth.kr(0).max(1.0e-4) * ControlRate.ir)) * (\rsmooth.kr(0) > 0));
        var rsmooth = { |v3, v2, v1, v0| (v1 + (0.5 * rfrac * ((v2 - v0) + (rfrac * (((2 * v0) - (5 * v1) + (4 * v2) - v3)
            + (rfrac * ((3 * (v1 - v2)) + v3 - v0))))))).clip(0, 1) }.valueArray(vs);
        var rjumps = ((rstepped + rsmooth) - 1).wrap(0, 1);
        var steps = \steps.kr(0);
        // Hold: stopped at the start, each voice at its offset (an indexer)
        var rawPhase = (sweep * (1 - \hold.kr(0))) + \initphase.kr(0) + phoff;
        var ph = Select.kr(oneShot.value,[rawPhase.wrap(0,1),rawPhase.clip(0,0.999999)]).pow(\phasepower.kr(1).max(0.001));
        var pw = kv.(\pw, 0.5).clip(0.001, 1), skew = kv.(\skew, 0), round = kv.(\round, 0.5);
        var midpoint, leftMax, rightMin, centered, left, narrowed, wLo, wHi, widened;
        var threshold, lo, hi, w, tri, cosRaw, cosMapped, upper, shape, noise, sh, held, out;
        var modeWeights = NamedControl.kr(\modeweights, 0 ! 6).max(0);
        var modeTotal = modeWeights.sum, activeWeight = modeWeights.copyRange(0, 4).sum;
        var manualWeight = Select.kr(modeTotal > 0, [0, modeWeights[5] / modeTotal.max(1e-8)]);
        var classic, legacy;
        // width (PolyComb's applyPulseWidth)
        midpoint = LinLin.kr(skew, -1, 1, 1, 0).clip(0, 1);
        leftMax = LinLin.kr(1 - pw, 0, 0.5, 0, midpoint).clip(0, 1);
        rightMin = LinLin.kr(pw, 0.5, 1, midpoint, 1).clip(0, 1);
        centered = LinLin.kr(ph, (0.5 - pw).clip(0, 1), (0.5 + pw).clip(0, 1), 0, 1).clip(0, 1);
        left = LinLin.kr(ph, 0, (pw * 2).max(1.0e-7).min(1), 0, 1).clip(0, 1);
        narrowed = (left * (1 - \centered.kr(1).clip(0, 1))) + (centered * \centered.kr(1).clip(0, 1));
        narrowed = narrowed * (1 - ((skew < 0) * (narrowed >= 0.99999)));
        wLo = LinLin.kr(ph, 0, leftMax.max(1.0e-7), 0, midpoint).clip(0, midpoint);   // widening: held at the peak between
        wHi = LinLin.kr(ph, rightMin.min(1 - 1.0e-7), 1, midpoint, 1).clip(midpoint, 1);
        widened = Select.kr(ph < midpoint, [wHi, wLo]);
        ph = Select.kr(pw < 0.5, [Select.kr(pw >= 0.99999, [widened, midpoint]), narrowed]);
        // skew
        threshold = (0.5 - (skew * 0.5)).clip(0, 1);
        lo = LinLin.kr(ph, 0, threshold.max(1.0e-7), 0, 0.5).clip(0, 0.5);
        hi = LinLin.kr(ph, threshold.min(1 - 1.0e-7), 1, 0.5, 1).clip(0.5, 1);
        ph = Select.kr(ph >= threshold, [lo, hi]);
        // the shape: triangle .. cosine .. square
        w = ph * 2 * pi;
        tri = (1 - (2 * ph - 1).abs).max(0);
        cosRaw = cos(w + pi);
        cosMapped = LinLin.kr(cosRaw, -1, 1, 0, 1).clip(0, 1);
        upper = customPow.(cosRaw, (round - 0.5) * 2);
        shape = Select.kr(((round >= 0.5) + (round >= 1)).clip(0, 2), [
            LinLin.kr(round, 0, 0.5, tri, cosMapped).clip(0, 1),
            LinLin.kr(upper, -1, 1, 0, 1).clip(0, 1),
            (ph >= 0.25) * (ph < 0.75)]);
        // Noise: smooth 2D value noise: x = the ever-rising
        // counter (the LFO's rate: Hz or Beats), y = each voice's seed = its
        // index x \nscale (how different the voices are); \seed: this LFO's
        // own noise field (no two LFOs share values)
        noise = valueNoise2.(Select.kr(oneShot.value,[randomSweep,randomSweep.clip(0,0.999999)]) + \initphase.kr(0), ((0 .. (n - 1)) + \voffset.kr(0)) * \nscale.kr(1), sourceSeed);
        classic = shape;
        legacy = Select.kr(\noise.kr(0) > 0.5, [classic, noise]);
        legacy = Select.kr(\rtype.kr(0).clip(0, 3), [legacy, rstepped, rsmooth, rjumps]);
        shape = Select.kr(modeTotal > 0, [legacy,
            ((classic * modeWeights[0]) + (noise * modeWeights[1]) + (rstepped * modeWeights[2])
             + (rsmooth * modeWeights[3]) + (rjumps * modeWeights[4])) / activeWeight.max(1e-8)]);
        // Exp (ModLfoXE): the wave to a power
        if(ext) { shape = Select.kr((\exp.kr(1) - 1).abs > 1.0e-6, [shape, shape.max(0).pow(\exp.kr(1))]) };
        // Gain: stretched around the middle, clipped at 0 / 1 (before S&H, Pow, BiPow)
        shape = (((shape - 0.5) * kv.(\gain, 1)) + 0.5).clip(0, 1);
        // sample & hold, pow, bipow
        sh = kv.(\sh, 0);
        // S&H Glide (s): each held value slides to the next instead of jumping
        held = Lag.kr(Latch.kr(shape, Select.kr(linked>0,[Impulse.kr(sh.max(0.001)),((HPZ1.kr((clock[0]*kv.(\shcpb,1)).floor).abs>0)+Changed.kr(clock[2])+Impulse.kr(0)).min(1)])), \shglide.kr(0).max(0));
        shape = (shape * (sh <= 0)) + (held * (sh > 0));
        out = Select.kr(kv.(\pow, 0).abs > 0.0001, [shape, reflect.(customPow.(shape, kv.(\pow, 0)))]);
        out = Select.kr(kv.(\bipow, 0).abs > 0.0001, [out,
            reflect.((customPow.((out * 2) - 1, kv.(\bipow, 0)) + 1) * 0.5)]);
        // Steps: that many levels (0 / 1: smooth), as GrainBox's
        // Fractional Steps blends adjacent quantizers. 0 and 1 mean bypass;
        // fade into the first quantizer continuously instead of enabling at 2.
        out = {
            var quantize = { |q| Select.kr(q >= 2, [out, if(ext, {
                // (ModLfoXE: \stepround 1 rounds to the nearest of the q levels instead of flooring: PolyComb's Q)
                Select.kr(\stepround.kr(0) > 0.5, [(out * q).floor.min(q - 1) / (q - 1).max(1), (out * (q - 1)).round / (q - 1).max(1)])
            }, { (out * q).floor.min(q - 1) / (q - 1).max(1) })]) };
            var q = steps.clip(1, 32), low = q.floor;
            (quantize.(low) * (1 - q.frac)) + (quantize.((low + 1).min(32)) * q.frac)
        }.value;
        out = (out * (1 - manualWeight)) + (\manualvalue.kr(0).clip(0, 1) * manualWeight);
        // Out Scale / Offset (ModLfoXE), held in 0..1
        if(ext) { out = Select.kr(((\oscale.kr(1) - 1).abs + \ooffset.kr(0).abs) > 1.0e-6, [out, ((out * \oscale.kr(1)) + \ooffset.kr(0)).clip(0, 1)]) };
        // Smooth (s): a one-pole low-pass, cutoff 1 / T Hz; 0 passes out untouched.
        // The filter runs (on the sanitized value) even at 0, so turning it on is seamless.
        out = {
            var t = \smooth.kr(0);
            Select.kr(t > 0, [out, OnePole.kr(Sanitize.kr(out), exp(-2pi / (t.max(1.0e-4) * ControlRate.ir)))])
        }.value;
        // AM across the voices (ModLfoXE)
        if(ext) {
            out = {
                var amt = \amamt.kr(0).clip(0, 1), bus = \amphasebus.kr(-1);
                var idx = (0 .. (n - 1)) + \voffset.kr(0);
                var moved = In.kr(bus.max(0), n) * (bus >= 0);
                var ph = (idx / \amvoices.kr(1).max(1) * \amlen.kr(1)) + \amphase.kr(0) + moved;
                var fr = ph.frac, power = \ampow.kr(1).max(0);
                var w = Select.kr(\amwave.kr(0).round.clip(0, 3), [((2pi * ph).sin + 1) * 0.5, fr, 1 - fr, fr > (power * 0.1)]);
                var a = w.clip(0, 1).pow(power);
                a = Select.kr(\aminv.kr(0) > 0.5, [a, 1 - a]);
                Select.kr(amt > 0, [out, out * ((1 - amt) + (amt * a))])
            }.value;
        };
        // Damp: a per voice gain (computed by the node), 1 = none
        out = out * kv.(\vgain, 1);
        // Gated (ModLfoXE): a pluck each time the output rises through the threshold
        if(ext) {
            out = Select.kr(\gated.kr(0) > 0.5, [out, n.collect { |i|
                EnvGen.kr(Env([0, 1, 0, 0], [0.001, \gdecay.kr(2).max(0.001), \grelease.kr(0.8).max(0.001)], [\lin, -7, -7], 2),
                    out.asArray[i] > \gthresh.kr(0.01)) }]);
        };
        Out.kr(\out.kr(0), Sanitize.kr(out) * if(ext, { Select.kr((mode > 0) * (mode < 2.5), [1, gate]) }, { Select.kr(mode > 0,[1,gate]) }));
    }).writeDefFile(dir);
  };
};
"Modulation LFOs (random / steps) written to ".post; dir.postln;
)
