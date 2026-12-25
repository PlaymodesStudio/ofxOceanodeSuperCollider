// polycombBetaParts.scd — the polycombBetaBox node's sound as one synth per voice (2026-12-25, tools/polycombbeta/cpu/REPORT.md
// Option A). The same voice chain as synthdefs/Source/Special/polycombbetabox.scd (which stays: the generic node "SC
// PolycombBetaBox*" and older node builds play it); read that file for what every stage is. Here it is cut in three:
//
//   PolycombBetaShared      once: the MONO LFOs, the two envelopes, the sequencers' clocks and the draws made once for all
//                           voices (random octave / key / transpose), the Global Pitch and its vibrato sine, the detune table
//                           row of PolyComb 1.7, the largest Level / Amp factor. It writes them to \sbus (control, 32 channels:
//                           the layout below), first in the node's group.
//   PolycombBetaVoice<n>    one per sounding voice, \vi = which voice (1 .. 24): source, filters, resonator, saturator,
//                           tremolos, the voice's place on the n outputs; the voice's own draws (detune, random index, LFO
//                           rates and phases, pan place). Out to \vbus (audio, n channels): the voices add up there.
//   PolycombBetaOut<n>      once, last: \vbus + SubOSC (it follows the sum's peak), x the amp envelope, the outputs' 8 Hz high-
//                           pass, out.
//
// Only the voices that sound are made, and only the resonator circuit that is heard runs (OceanodeAnalog's active inputs),
// so a sound costs what its voices cost. With every random draw switched off the three play what PolycombBetaBox<n> plays
// to float rounding of the voice sum (tools/polycombbeta/cpu/step2_derand.py); the draws come in another order, so with
// them the sounds are equal by statistics (step2_stats.py).
// Every voice and the shared synth take the same controls (the node sends them to its group): the names are the
// PolycombBetaBox SynthDef's, so a sound's controls are the same. \vi, \sbus, \vbus and \out are the node's.
//
// The shared bus (\sbus, control): the shared synth's values for the others (`shareKeys`, ShareOut / ShareIn of
// OceanodeAnalog: 2 x shareKeys.size channels from \sbus, this block's values then the block before's), and from
// \sbus + 512 the 396 values of \ptab (the user tables), then \pgeo (48) and the voices' played notes (24): a voice reads
// its own. The node allocates 1024 channels (scPolycombBetaBox.h,
// SharedBusChannels). Everything that is the same for every voice is made there once: the voices read it whole, as
// the 24-voice synth's voices read it (sclang folds a sum used once into the sum that uses it: a voice making it again
// would round its pitch otherwise), and a voice does only its own work.
(
var root, dir, chans, shareKeys, ptabOffset = 512, lfoWaves, rndLevelsData, brownData, rnd1Data, rnd2Data, tabRows, draws17Data;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = ~pcbDir ?? { root +/+ "PolycombBetaBox" };
chans = ~pcbChans ?? { (1 .. 16) };
File.mkdir(root); File.mkdir(dir);

// (polycombbetabox.scd's MODULATORS block) the seven waves of a phase p (0..1)
lfoWaves = { |p, width, wave, random, draw|
	var saw = (2 * p) - 1;
	var half = p >= 0.5, was = Delay1.kr(half);
	var start = was > half;
	var r3 = draw.(start);
	var r2 = Latch.kr(Delay1.kr(r3), start);
	var r1 = Latch.kr(Delay1.kr(r2), start);
	var r0 = Latch.kr(Delay1.kr(r1), start);
	var brown = (r1 + (0.5 * p * ((r2 - r0) + (p * (((2 * r0) - (5 * r1) + (4 * r2) - r3) + (p * ((3 * (r1 - r2)) + r3 - r0))))))).clip(-1, 1);
	Select.kr(wave, [saw, saw.neg, ((p <= (0.5 + (0.5 * width))) * 2) - 1, 1 - (2 * saw.abs), (saw * pi).cos, random.(start, half > was), brown])
};
rndLevelsData = [0.861362, -0.624773, -0.110909, 0.402955, 0.916820, -0.569316, -0.055452,
	0.458413, 0.972277, -0.513859, 0.000006, 0.513870, -0.972266, -0.458401,
	0.055463, 0.569327, -0.916808, -0.402944, 0.110920, 0.624785, -0.861351];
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
draws17Data = [
	-0.65956, 0.33935, 0.41112, 0.67450, 0.41303, -0.59725, 0.21810, 0.49332, -0.93085, -0.23837, 0.90214, -0.88673, -0.06986, -0.29731, -0.49866, -0.01135, 0.41369, 0.19019, -0.28986, -0.59738, 0.36746, -0.00181, -0.89811, -0.71403,
	-0.88582, 0.94318, -0.45833, 0.68639, -0.74194, 0.56867, 0.46907, -0.70878, -0.13998, -0.21465, -0.61852, -0.97889, -0.65884, 0.27468, -0.98922, -0.26784, -0.95936, 0.46167, 0.79299, 0.98708, 0.63304, -0.18061, -0.37159, -0.77797,
	0.07787, 0.21004, 0.86468, -0.94227, 0.30602, 0.51427, -0.87780, -0.08927, 0.33528, -0.45273, -0.34216, 0.46442, 0.49394, -0.05889, -0.12499, -0.44848, -0.87936, -0.50685, 0.02755, 0.38920, 0.82599, -0.75741, -0.12520, 0.05315,
	-0.82211, 0.10051, -0.80824, -0.66918, 0.16875, -0.78597, 0.32435, -0.58663, 0.21648, 0.15273, 0.56712, -0.59976, 0.61648, 0.30437, 0.13061, 0.17996, -0.87341, 0.16809, -0.56766, -0.55843, 0.73500, -0.62718, -0.83152, 0.29760,
	0.27194, -0.81175, 0.40497, -0.59370, 0.83276, -0.48524, 0.05282, 0.27846, 0.03973, 0.35616, -0.81421, -0.89936, 0.53008, -0.54929, 0.83163, -0.91914, 0.68056, 0.58959, -0.09809, -0.89300, -0.13576, 0.66127, -0.16561, 0.33698,
	0.06098, -0.95390, -0.86143, 0.78440, 0.80930, 0.66560, 0.47258, 0.81265, 0.22340, 0.51334, -0.68683, -0.33951, -0.51522, -0.20120, -0.80105, 0.79278, -0.05272, 0.50318, 0.50879, 0.02931, -0.47098, 0.91640, 0.55587, -0.88409,
	0.29709, -0.90601, 0.21562, -0.26609, -0.87550, 0.32957, 0.53838, -0.90673, 0.91078, 0.03341, -0.17175, 0.91611, -0.95725, -0.15429, 0.92676, -0.17649, -0.37845, 0.36824, -0.86883, -0.63372, 0.76921, 0.13737, -0.43355, 0.62990,
	-0.92833, -0.71040, -0.32670, -0.27985, 0.48795, 0.34525, -0.35453, 0.04064, -0.72066, -0.50891, 0.92349, 0.34496, -0.65076, -0.18800, 0.11587, 0.60765, 0.89488, 0.94164, 0.27481, -0.28408, -0.36571, 0.11013, 0.16119, -0.83118,
	-0.26324, -0.09389, 0.99309, 0.38545, 0.78626, -0.08741, -0.15539, 0.06149, 0.60758, -0.65868, 0.76414, 0.81729, -0.52619, 0.02408, -0.44388, -0.04128, -0.45803, -0.85130, 0.25921, 0.73460, -0.54842, -0.44079, -0.32253, -0.20794,
	0.01502, 0.44072, -0.67463, 0.07736, -0.74720, -0.43690, -0.48814, -0.31206, -0.80518, 0.96825, 0.32869, 0.09651, 0.14763, -0.04982, -0.65577, 0.99864, 0.33458, -0.96164, -0.42219, -0.17445, -0.39379, 0.23588, -0.97847, -0.06169,
	0.09943, 0.91804, 0.21076, 0.69746, -0.37024, -0.61221, 0.71978, -0.38985, 0.44153, 0.49976, 0.76179, 0.95844, 0.18111, 0.37920, 0.91415, 0.66675, -0.33875, -0.55365, 0.36023, 0.53106, -0.31873, -0.62039, 0.19690, 0.79836,
	0.89721, 0.94320, -0.32617, 0.44099, -0.04907, -0.03105, -0.90042, -0.43347, -0.57433, 0.06197, -0.35147, -0.05720, 0.93867, -0.14720, 0.87733, 0.41145, 0.83202, 0.31553, 0.98197, -0.63171, -0.04763, -0.93640, -0.90002, 0.50738,
	-0.34079, -0.89731, 0.00052, -0.77893, 0.65524, -0.77834, 0.58116, 0.99691, 0.58824, -0.64732, -0.49870, -0.17620, 0.64144, -0.61859, 0.83020, 0.87737, 0.19636, -0.62590, 0.06361, 0.29503, -0.00812, -0.02256, 0.51234, 0.09046,
	0.87101, 0.43887, -0.39487, -0.49678, 0.61633, -0.58930, 0.59065, -0.70600, 0.74606, -0.16067, 0.51585, -0.45470, 0.43724, -0.82652, 0.19211, 0.74089, -0.38776, -0.28461, -0.68917, 0.68212, -0.18883, 0.52887, 0.98675, -0.97614,
	-0.59204, -0.09903, -0.83199, -0.58487, 0.37484, 0.13715, -0.26691, 0.01690, -0.32421, 0.30501, -0.68129, 0.68137, 0.74401, -0.95546, -0.21614, -0.81154, 0.09784, -0.49508, 0.75745, -0.37837, -0.35652, 0.89174, -0.39986, -0.73426,
	0.67639, 0.53604, 0.02633, -0.23029, 0.56121, 0.17311, -0.78584, -0.63963, 0.79433, 0.13097, 0.03878, -0.90171, 0.92790, 0.99484, -0.34524, 0.33078, 0.61330, -0.68548, 0.10444, -0.65114, -0.47267, 0.86685, -0.99907, -0.35504];

shareKeys = [
	// pitch: the Global Pitch and its vibrato, the clocks, the draws for all voices, the Tonal Modes' sums and switches
	\gp, \vibSin, \oscTick, \combTick, \octO, \octC, \commonO, \commonC, \t17, \gatetrns,
	\toneAddO, \toneAddC, \tonePostO, \tonePostC, \lawAddO, \lawAddC,
	\oDyn, \oBase, \oSize, \cDyn, \cBase, \cSize, \o17Dyn, \o17Base, \c17Dyn, \c17Base,
	\oscLegSeq, \combLegSeq, \osc5, \comb5, \oscHarm, \combHarm, \oscWhich, \combWhich, \oscTab17, \combTab17, \osc17, \comb17,
	\oscPlayed, \combPlayed, \oscGlissE, \combGlissE, \oscQOn, \oscQd, \oscQq, \combQOn, \combQd, \combQq,
	\vibLaw, \oscVibRnd, \combVibRnd, \detOnce, \oscDetSel, \combDetSel, \oscDetWide, \combDetWide, \oscDetTick, \combDetTick,
	\oscAdd, \combAdd, \oscS, \combS, \oscGlideOn, \oscGlideT, \combGlideOn, \combGlideT,
	\oscChainSel, \combChainSel, \oscStep17, \combStep17, \oscMapSt, \oscMapPd, \combMapSt, \combMapPd,
	\oscMapRnd, \oscMapInv, \oscMapQ, \combMapRnd, \combMapInv, \combMapQ, \oscMapTick, \combMapTick,
	\octBaseO, \octBaseC, \ownO, \ownC, \octRndO, \octRndC, \sub12O, \sub12C, \harmBaseO, \harmBaseC, \lawBaseO, \lawBaseC,
	// MONO LFOs by destination, the envelopes, the modulation's reading
	\monoCut, \monoFm, \monoMix, \monoIntervalSt, \monoPw, \monoPre, \monoRing, \monoAm1, \monoAm2, \monoSub,
	\penv, \env, \topL, \topA, \modOn, \modEach, \modCount, \modOwn, \mboxOn, \mboxB, \nvoices, \cutLo, \cutHi,
	// POLY LFO 1 / 2: what does not depend on the voice
	\l1inc, \l1incRnd, \l1perVoice, \l1stepsOn, \l1st, \l1coef, \l1rndCoef, \l1amPh, \l1ph,
	\l2inc, \l2incRnd, \l2perVoice, \l2stepsOn, \l2st, \l2coef, \l2rndCoef, \l2amPh, \l2ph,
	// the audio path's switches and amounts
	\pw, \shapeExp, \fmFreqRatio, \satL, \oscErrOn, \ringExp, \ringAmt, \legacyComb, \comb2On, \colorOn, \lfo1Mix, \lfo1Wet,
	\lfo1Col, \combOutL, \preOff, \postOff, \preSvfT, \preBoxT, \postBoxT, \shaperOn, \trR, \trInv, \boxPan, \regular,
	\driveC, \shaperPan, \postSel, \boxHalf, \boxDen
];
if(2 * shareKeys.size > ptabOffset) { Error("polycombBetaParts: the shared values reach \\ptab's place").throw };

// ══ PolycombBetaShared ══════════════════════════════════════════════════════════════════════════════════════════════
SynthDef(\PolycombBetaShared, {
	var nv = 24;
	var f = { |name, def, lo, hi| OceanodeParameter.kr(name, def, 1, lo, hi, "f").asArray[0] };
	var vnum = (1 .. nv);
	var v = ();                    // what the voices and the out synth read (shareKeys)
	var pitch, gate, transpose, viba, vibf, fine, bend, level, velocity, attack, decay, sustain, release, ampcurve, voices, bps;
	var postenva, postenvd, postenvs, postenvr, mono1, mono2, mono1dest, mono2dest, gpitch, glide;
	var modon, modOn, modCh, mIn, mOne, mLevel, mAmp, vibaV0, modGain;
	var gateK, first, gateRise, redraw, started, nvoices, onepole, brownSeq, rndSeq1, rndSeq2, monoLfo, um1, um2, monoTo;
	var monoTransDeg, monoPitchSt, monoAmp;
	var pset, pseq, ptab, pmot, ext, os, cs, oscmode, combmode, gatetrns, noteRel, vibSin;
	var oscTick, combTick, combLen, combStep, combWrap, oscLen, oscStep, oscWrap, osc5, comb5, noteDrawO, noteDrawC, t;
	var combKey, oscKey, octO, octC, hasO, hasC, oscTr, events17;
	var gtr, noteRaw, oscLegSeq, combLegSeq, stepOf, oAddr, oKey, oTr, cAddr, cKey, cTr, trans17, buffer, staticOf, lfoConsts;
	var vel, adsr;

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
	mono1 = [
		OceanodeParameterDropdown.kr(\mono1wave, 4, 1, "Saw:Saw Down:Pulse:Triangle:Sine:Random:Brown").asArray[0],
		f.(\mono1beats, 16, 0.0625, 128), f.(\mono1width, 0.68, -1, 1), f.(\mono1steps, 0, 0, 24), f.(\mono1ease, 0.82, 0, 2),
		OceanodeParameterDropdown.kr(\mono1gate, 1, 1, "Off:On").asArray[0], f.(\mono1amt, 0, 0, 1)
	];
	mono1dest = OceanodeParameterDropdown.kr(\mono1dest, 9, 1, "Off:Post Cut:FM:Reso Mix:Transpose:Interval:Pitch:PWM:Pre Cut:Amp:Ring Mod:LFO 1 AM Phase:LFO 2 AM Phase:Sub Level").asArray[0];
	mono2 = [
		OceanodeParameterDropdown.kr(\mono2wave, 6, 1, "Saw:Saw Down:Pulse:Triangle:Sine:Random:Brown").asArray[0],
		f.(\mono2beats, 4, 0.0625, 128), f.(\mono2width, 0, -1, 1), f.(\mono2steps, 0, 0, 24), f.(\mono2ease, 0, 0, 2),
		OceanodeParameterDropdown.kr(\mono2gate, 1, 1, "Off:On").asArray[0], f.(\mono2amt, 0.7, 0, 1)
	];
	mono2dest = OceanodeParameterDropdown.kr(\mono2dest, 1, 1, "Off:Post Cut:FM:Reso Mix:Transpose:Interval:Pitch:PWM:Pre Cut:Ring Mod:LFO 1 AM Phase:LFO 2 AM Phase:Sub Level").asArray[0];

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
	onepole = { |x, hz| OnePole.kr(x, exp(-2pi * hz / ControlRate.ir)) };

	// ── MONO LFO 1 / 2 ──
	brownSeq = LocalBuf.newFrom(brownData);
	rndSeq1 = LocalBuf.newFrom(rnd1Data);
	rndSeq2 = LocalBuf.newFrom(rnd2Data);
	monoLfo = { |c, rndSeq|
		var wave = c[0], beats = c[1], width = c[2], steps = c[3], ease = c[4], gateOn = c[5], amt = c[6];
		var rst = redraw * gateOn;
		var p = Phasor.kr(rst, bps / beats.max(0.01) * ControlDur.ir, 0, 1, 0);
		var y = (1 + width.min(0)) + (7 * width.max(0));
		var st = steps.max(1);
		var u = ((lfoWaves.(p, width, wave, { |start| WrapIndex.kr(rndSeq, PulseCount.kr(start + rst)) },
			{ |start| WrapIndex.kr(brownSeq, PulseCount.kr(start)) }) + 1) * 0.5).max(0).pow(y);
		u = (Select.kr(steps > 0.5, [u, (u * st).round / st]) * amt).clip(0, 1);
		Select.kr(ease > 0, [u, onepole.(u, Select.kr(ease > 1, [3 - (2 * ease), 1 - (0.99 * (ease - 1))]))])
	};
	um1 = monoLfo.(mono1, rndSeq1);
	um2 = monoLfo.(mono2, rndSeq2);
	monoTo = { |index| (um1 * InRange.kr(mono1dest, index - 0.5, index + 0.5)) + (um2 * InRange.kr(mono2dest, index - 0.5, index + 0.5)) };
	v[\monoCut] = 60 * monoTo.(1);
	v[\monoFm] = 5000 * monoTo.(2);
	v[\monoMix] = monoTo.(3);
	monoTransDeg = 24 * monoTo.(4);
	v[\monoIntervalSt] = 12 * monoTo.(5);
	monoPitchSt = 12 * monoTo.(6);
	v[\monoPw] = 2 * monoTo.(7);
	v[\monoPre] = 100 * monoTo.(8);
	monoAmp = um1 * InRange.kr(mono1dest, 8.5, 9.5);
	v[\monoRing] = (um1 * InRange.kr(mono1dest, 9.5, 10.5)) + (um2 * InRange.kr(mono2dest, 8.5, 9.5));
	v[\monoAm1] = (um1 * InRange.kr(mono1dest, 10.5, 11.5)) + (um2 * InRange.kr(mono2dest, 9.5, 10.5));
	v[\monoAm2] = (um1 * InRange.kr(mono1dest, 11.5, 12.5)) + (um2 * InRange.kr(mono2dest, 10.5, 11.5));
	v[\monoSub] = (um1 * InRange.kr(mono1dest, 12.5, 13.5)) + (um2 * InRange.kr(mono2dest, 11.5, 12.5));

	// ── POLY LFO 1 / 2: what does not depend on the voice ──
	lfoConsts = { |key, sync, beats, rnd, spread, steps, smooth, rndlp, amphase, amPhase|
		var inc = bps / beats.max(0.01) * ControlDur.ir, incRnd = rnd * ControlDur.ir;
		v[(key ++ \inc).asSymbol] = inc; v[(key ++ \incRnd).asSymbol] = incRnd;
		// the cycle's running phase (a voice's own, without its rate random): a voice made later starts its cycle there
		v[(key ++ \ph).asSymbol] = Phasor.kr(redraw * sync, inc, 0, 1, 0);
		v[(key ++ \perVoice).asSymbol] = spread / nvoices;
		v[(key ++ \stepsOn).asSymbol] = steps > 0.5; v[(key ++ \st).asSymbol] = steps.max(1);
		v[(key ++ \coef).asSymbol] = exp(-2pi * ControlDur.ir / smooth.max(0.001));
		v[(key ++ \rndCoef).asSymbol] = (rndlp > 0) * exp(-2000pi * ControlDur.ir / rndlp.max(0.1));
		v[(key ++ \amPh).asSymbol] = amphase + 0.25 - amPhase;
	};
	lfoConsts.(\l1, OceanodeParameterDropdown.kr(\lfo1sync, 0, 1, "").asArray[0], f.(\lfo1beats, 8, 0.0625, 128), f.(\lfo1rnd, 0, 0, 1), f.(\lfo1spread, 0, 0, 16), f.(\lfo1steps, 0, 0, 64),
		f.(\lfo1smooth, 0.005, 0.001, 10), f.(\lfo1rndlp, 0, 0, 9999), f.(\lfo1amphase, 0, 0, 1), v[\monoAm1]);
	lfoConsts.(\l2, OceanodeParameterDropdown.kr(\lfo2sync, 0, 1, "").asArray[0], f.(\lfo2beats, 12, 0.0625, 128), f.(\lfo2rnd, 0, 0, 1), f.(\lfo2spread, 0.976, 0, 16), f.(\lfo2steps, 0, 0, 64),
		f.(\lfo2smooth, 0.005, 0.001, 10), f.(\lfo2rndlp, 0, 0, 9999), f.(\lfo2amphase, 0, 0, 1), v[\monoAm2]);

	// ── the PITCH block's shared part ──
	pset = \pset.kr([0, 0, 0, 23, 0, 0, 0, -5, 3, 60, 0, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 3, 1, 0.126, 1, 1, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 23, 0, 0, 0, -5, 3, 60, 0, 0, 2, 1, 0, 0, 0, 3, 2, 0, 0, 3, 0, 0.0631, 1, 1, 0, 0, 0, 0, 0, 0]);
	pseq = \pseq.kr([16, 16, 0, 0, 0, 0] ++ [0, 5, 0, 0, 0, 5, 0, 0, 144, 4, 0, 0, 144, 4, 0, -1] ++ ([144, 4, 0, 0] ! 4).flat
		++ ([0, 5, 0, 0] ! 8).flat ++ (0 ! 10));
	ptab = \ptab.kr(0 ! 396);
	pmot = \pmot.kr(0 ! 8);
	ext = \ext.kr([0, 0, 0] ++ (0 ! 12) ++ [0] ++ (60 ! nv) ++ [0, 0]);
	os = { |k| pset[k] }; cs = { |k| pset[32 + k] };
	oscmode = os.(0); combmode = cs.(0);
	gatetrns = pseq[2];
	v[\gatetrns] = gatetrns;
	gpitch = f.(\gpitch, -15, -24, 24);
	glide = f.(\glide, 0.0017, 0.0005, 0.2);
	noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
	v[\gp] = (noteRel * (1 - gatetrns))
		+ transpose + mOne.(\mpitch) + gpitch + monoPitchSt + ((fine - 0.5) * 2) + ((bend - 0.5) * 24)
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
	oscLegSeq = oscmode > 4.5; combLegSeq = combmode > 4.5;
	osc5 = InRange.kr(oscmode, 4.5, 5.5); comb5 = InRange.kr(combmode, 4.5, 5.5);
	noteDrawO = redraw * os.(16); noteDrawC = redraw * cs.(16);
	t = combTick * (combWrap + comb5).min(1);
	combKey = Select.kr(SetResetFF.kr(t, 0), [cs.(18), TRand.kr(cs.(17).neg, cs.(17), t).round]);
	t = oscTick * (os.(19) + oscWrap).min(1);
	oscKey = TRand.kr(os.(17).neg, os.(17), t).round * SetResetFF.kr(t, 0);
	// the random octave: one draw for all voices (with "each voice" every voice draws its own: PolycombBetaVoice)
	octO = (oscTick * (os.(14) + oscWrap).min(1)) + noteDrawO;
	hasO = SetResetFF.kr(octO, 0);
	v[\commonO] = Select.kr(hasO, [os.(13), TRand.kr(os.(12).neg, os.(12), octO).round.abs]);
	t = (oscTick * (os.(22) + oscWrap).min(1)) + noteDrawO;
	oscTr = TRand.kr(os.(20).neg, os.(20), t).round(os.(21)) * SetResetFF.kr(t, 0);
	octC = (combTick * (cs.(14) + combWrap).min(1)) + noteDrawC;
	hasC = SetResetFF.kr(octC, 0);
	v[\commonC] = Select.kr(hasC, [cs.(13), TRand.kr(cs.(12).neg, cs.(12), octC).round.abs]);
	v[\octO] = octO; v[\octC] = octC;
	events17 = PulseCount.kr(gateK * started) + PulseCount.kr(Changed.kr(pitch) * gateK * Delay1.kr(gateK))
		+ PulseCount.kr((Delay1.kr(gateK) - gateK).max(0));
	v[\t17] = (events17 % 16) * 24;
	gtr = noteRel * gatetrns;
	noteRaw = pitch - 60;
	stepOf = { |s, step, field| Select.kr(step, (0 .. 7).collect { |k| pseq[6 + (8 * k) + (4 * s) + field] }) };
	oAddr = stepOf.(0, oscStep, 0); v[\oSize] = stepOf.(0, oscStep, 1); oKey = stepOf.(0, oscStep, 2); oTr = stepOf.(0, oscStep, 3);
	cAddr = stepOf.(1, combStep, 0); v[\cSize] = stepOf.(1, combStep, 1); cKey = stepOf.(1, combStep, 2); cTr = stepOf.(1, combStep, 3);
	// a table address: a row of the voices' table (below 744) or \ptab's user tables (address - 744)
	buffer = { |address, key| var dyn = address > 743.5; v[(key ++ \Dyn).asSymbol] = dyn; v[(key ++ \Base).asSymbol] = address - (744 * dyn) };
	buffer.(oAddr, \o); buffer.(cAddr, \c); buffer.(pseq[6], \o17); buffer.(pseq[10], \c17);
	// the sums the Tonal Modes add to every voice's index (whole: a voice adds them to its terms as the 24-voice synth did)
	v[\toneAddO] = oscKey + os.(7) + gtr + (monoTransDeg * (2 - oscLegSeq)) + oKey + (0.0001 * oscLegSeq);
	v[\toneAddC] = combKey + cs.(7) + gtr + (monoTransDeg * (1 - combLegSeq)) + oscTr + cKey + (0.0001 * combLegSeq);
	v[\tonePostO] = oTr + oscTr + (noteRaw * osc5);
	v[\tonePostC] = cTr + (noteRaw * comb5);
	trans17 = os.(7) + monoTransDeg;
	v[\lawAddO] = 60 + trans17 + gtr;
	v[\lawAddC] = 60 + cs.(7) + gtr;
	// each set's switches and amounts, as the voices read them
	v[\oscLegSeq] = oscLegSeq; v[\combLegSeq] = combLegSeq; v[\osc5] = osc5; v[\comb5] = comb5;
	v[\oscHarm] = InRange.kr(oscmode, 0.5, 1.5); v[\combHarm] = InRange.kr(combmode, 0.5, 1.5);
	v[\oscWhich] = (oscmode - 2).clip(0, 2); v[\combWhich] = (combmode - 2).clip(0, 2);
	v[\oscTab17] = InRange.kr(oscmode, 1.5, 4.5); v[\combTab17] = InRange.kr(combmode, 1.5, 4.5);
	v[\osc17] = oscmode > 1.5; v[\comb17] = combmode > 1.5;
	t = ext[0].round;
	v[\oscPlayed] = InRange.kr(t, 0.5, 1.5) + (t > 2.5); v[\combPlayed] = t > 1.5;
	v[\oscGlissE] = exp(-2pi / (os.(23).max(0.0001) * ControlRate.ir)); v[\combGlissE] = exp(-2pi / (cs.(23).max(0.0001) * ControlRate.ir));
	v[\oscQOn] = os.(10) > 0; v[\oscQd] = os.(10).max(0.01); v[\oscQq] = os.(10);
	v[\combQOn] = cs.(10) > 0; v[\combQd] = cs.(10).max(0.01); v[\combQq] = cs.(10);
	v[\vibLaw] = pmot[2]; v[\oscVibRnd] = pmot[3].clip(0, 1); v[\combVibRnd] = pmot[4].clip(0, 1);
	v[\detOnce] = pmot[5] > 0.5;
	v[\oscDetSel] = v[\osc17] * (1 - v[\detOnce]); v[\combDetSel] = v[\comb17] * (1 - v[\detOnce]);
	v[\oscDetWide] = os.(26); v[\combDetWide] = cs.(26);
	v[\oscDetTick] = oscTick * os.(24); v[\combDetTick] = oscTick * cs.(24);
	v[\oscAdd] = v[\gp] + f.(\oscpitch, 0, -12, 12) + (12 * f.(\oscoct8, 0, -8, 8)) + f.(\oscfine, 0, -1, 1)
		+ (f.(\oscsinevib, 0, 0, 1) * SinOsc.kr(f.(\oscsinevibrate, 6, 0.0625, 16)));
	v[\combAdd] = v[\gp] + f.(\combpitch, 0, -12, 12) + (12 * f.(\comboct8, 0, -8, 8)) + f.(\combfine, 0, -1, 1) + mOne.(\mcombpitch);
	staticOf = { |p, oct, fn| (noteRel * (1 - gatetrns)) + transpose + gpitch + ((fine - 0.5) * 2) + ((bend - 0.5) * 24) + p + (12 * oct) + fn };
	v[\oscS] = staticOf.(f.(\oscpitch, 0, -12, 12), f.(\oscoct8, 0, -8, 8), f.(\oscfine, 0, -1, 1));
	v[\combS] = staticOf.(f.(\combpitch, 0, -12, 12), f.(\comboct8, 0, -8, 8), f.(\combfine, 0, -1, 1));
	v[\oscGlideOn] = pmot[0] > 0; v[\oscGlideT] = pmot[0].max(0.02); v[\combGlideOn] = pmot[1] > 0; v[\combGlideT] = pmot[1].max(0.02);
	v[\oscChainSel] = os.(1) - 1; v[\combChainSel] = cs.(1) - 1;
	v[\oscStep17] = os.(2) + v[\monoIntervalSt]; v[\combStep17] = cs.(2);
	v[\oscMapSt] = (os.(2) + v[\monoIntervalSt]).max(0); v[\oscMapPd] = v[\oscMapSt] * nvoices;
	v[\combMapSt] = (cs.(2) + v[\monoIntervalSt]).max(0); v[\combMapPd] = v[\combMapSt] * nvoices;
	v[\oscMapRnd] = os.(3); v[\oscMapInv] = os.(4); v[\oscMapQ] = os.(5); v[\combMapRnd] = cs.(3); v[\combMapInv] = cs.(4); v[\combMapQ] = cs.(5);
	v[\oscMapTick] = oscTick * os.(6); v[\combMapTick] = oscTick * cs.(6);
	v[\octBaseO] = 12 * os.(8); v[\octBaseC] = 12 * cs.(8);
	v[\ownO] = os.(15) * hasO; v[\ownC] = cs.(15) * hasC;
	v[\octRndO] = os.(12); v[\octRndC] = cs.(12);
	v[\sub12O] = 12 * os.(11); v[\sub12C] = 12 * cs.(11);
	v[\harmBaseO] = 60 + os.(7); v[\harmBaseC] = 60 + cs.(7);
	v[\lawBaseO] = os.(9); v[\lawBaseC] = cs.(9);

	// ── the AUDIO PATH's switches and amounts ──
	{
		var oscpw = f.(\oscpw, 0, -1, 1), oscshape = OceanodeParameterDropdown.kr(\oscshape, 1, 1, "").asArray[0];
		var oscwave = OceanodeParameterDropdown.kr(\oscwave, 0, 1, "").asArray[0];
		var ringshape = f.(\ringshape, 0, -1, 1), combtype = OceanodeParameterDropdown.kr(\combtype, 0, 1, "").asArray[0];
		var combmixlfo1 = f.(\combmixlfo1, 0, 0, 1), comblfo1to = OceanodeParameterDropdown.kr(\comblfo1to, 0, 1, "").asArray[0];
		var combpostsat = OceanodeParameterDropdown.kr(\combpostsat, 1, 1, "").asArray[0];
		var pretype = OceanodeParameterDropdown.kr(\pretype, 2, 1, "").asArray[0], posttype = OceanodeParameterDropdown.kr(\posttype, 2, 1, "").asArray[0];
		var shaper = OceanodeParameterDropdown.kr(\shaper, 0, 1, "").asArray[0], panlaw = OceanodeParameterDropdown.kr(\panlaw, 0, 1, "").asArray[0];
		var pw = (oscpw + v[\monoPw]).clip(-1, 1), legacyComb = combtype > 1.5, preOff = pretype > 5.5, postOff = posttype > 5.5;
		var comp, den;
		v[\pw] = pw;
		v[\shapeExp] = Select.kr(oscshape, [DC.kr(1), (1 + pw.min(0)) + (15 * pw.max(0))]);
		v[\fmFreqRatio] = f.(\fmratio, -12, -72, 72).midiratio;
		v[\satL] = f.(\combsat, 48, 0, 48).dbamp;
		v[\oscErrOn] = (oscwave >= 1) * (oscwave <= 4);
		v[\ringExp] = (1 + ringshape.min(0)) + (7 * ringshape.max(0));
		v[\ringAmt] = (f.(\ringamt, 0, 0, 1) + v[\monoRing]).clip(0, 1);
		v[\legacyComb] = legacyComb;
		v[\comb2On] = combtype < 1; v[\colorOn] = (combtype >= 1) * (1 - legacyComb);
		v[\lfo1Mix] = combmixlfo1 * (comblfo1to < 0.5); v[\lfo1Wet] = combmixlfo1 * InRange.kr(comblfo1to, 0.5, 1.5);
		v[\lfo1Col] = combmixlfo1 * (comblfo1to > 1.5);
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
	modGain = [mLevel.collect { |m| (1 + m).max(0) }, mAmp.collect { |m| (1 + m).clip(0, 2) }].collect { |g|
		g.collect { |x, i| if(i == 0) { x } { x * (vnum[i] <= nvoices) } }.reduce(\max)
	};
	v[\topL] = modGain[0]; v[\topA] = modGain[1];
	v[\env] = (adsr.(attack, decay, sustain, release) * vel * (level + monoAmp).max(0)).pow(ampcurve)
		* modGain[0] * modGain[1];

	if(shareKeys.any { |k| v[k].isNil }) { Error("PolycombBetaShared: no value for " ++ shareKeys.select { |k| v[k].isNil }).throw };
	ShareOut.kr(\sbus.kr(0), shareKeys.collect { |k| v[k] });
	// the user tables, then each voice's places (\pgeo: the oscillators', the resonators') and played note (\ext 16 .. 39)
	ReplaceOut.kr(\sbus.kr(0) + ptabOffset, ptab ++ \pgeo.kr(((0 .. 23) ! 2).flat) ++ ext[16 .. 39]);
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
	var combtype, combgain, combfb, combshelf, color, combmixmod, combkey, mixlaw, combextra, combdc;
	var osckey, osclevel, pitchPart, first, nvoices;
	var precut, premod1, premod2, preres, postres, postmod1, postmod2, postenv, postrnd;
	var pretrem, pretremrate, pretremlfo1, posttrem, posttremrate, posttremlfo1, presatlfo1;
	var lfo1, lfo2, lfo1gated, lfo1gthresh, lfo1gdec, lfo1grel;
	var rndLevels, lfoFlip, polyLfo;
	var gateK, redraw, redrawL, started, gateRise, onepole;
	var oscPitch, combPitch, oscFreq, combFreq, combPt, oscDetDraw;
	var u1, u2, sig, outs;
	var oscwave, fmamp, fmlfo2, osclfo1, fmindex, ringratio, ringdet, shaper, tremlaw, panlaw;
	var modon, mIn, mPitch, mCut, mPre, mRes, mMix, mComb, mDet, mVib, mLevel, mAmp, modOn, modCh, mOne;
	var cutV, detV, vibaV, resV, mixV, modLvl, mBox, mFm, mPan, mTD, mTR, boxGains, panTrig, p2fErr;
	var lfo1am, lfo2am, deltalfo1, deltalfo2, deltatime, deltagain, postdelta, oscdelta, combdelta, delta, deltapow, deltalp;
	var preF, postF, xs, combmix;

	// every control in one Control (one unit for all of them, not one per control: a voice is cheap only if this is)
	c = {
		var spec = [
			\vi, 1, \sbus, 0, \vbus, 0, \pitch, 57, \gate, 1, \cut, 0.17, \viba, 0, \detune, 0,
			\stereo, 1, \combgain, 0.994, \combfb, 0.99, \combshelf, -0.5, \color, 8, \combmix, 0.68, \combmixmod, 0.3, \combkey, 0.6,
			\combextra, 0, \combdc, 0, \fmamp, 0, \fmlfo2, 371, \osclfo1, 1, \osckey, 0.46, \osclevel, 1, \precut, 107,
			\preres, 0, \premod1, 41.5, \premod2, 0, \postres, 0.42, \postmod1, 0, \postmod2, 54, \postenv, 0, \pretrem, 0.76,
			\pretremrate, 5.75, \pretremlfo1, 0, \posttrem, 0.7, \posttremrate, 2.75, \posttremlfo1, 1, \presatlfo1, 0, \ringratio, 1, \ringdet, 0,
			\lfo1am, 0, \lfo1amlen, 1, \lfo1ampow, 1, \lfo2am, 0, \lfo2amlen, 1, \lfo2ampow, 1, \deltalfo1, 0, \deltalfo2, 1,
			\deltatime, 1, \deltagain, 0, \postdelta, 0, \oscdelta, 0, \combdelta, 0, \deltapow, 1, \deltalp, 0, \fmindex, 0,
			\lfo1phase, 0, \lfo1phrand, 40, \lfo1symm, 80, \lfo1width, 0, \lfo1exp, 0.8327, \lfo1scale, 1, \lfo1offset, 0, \lfo1gthresh, 0.01,
			\lfo1gdec, 0.282, \lfo1grel, 0.112, \lfo2phase, 0.02, \lfo2phrand, 32, \lfo2symm, 80, \lfo2wrap, 80, \lfo2width, 0, \lfo2exp, 1,
			\lfo2scale, 1, \lfo2offset, 0, \glide, 0.0017, \osclfo2, 0, \oscdet, 0.16, \oscvib, 0.14, \oscvibrate, 1.375, \comblfo2, 0,
			\combdet, 0.14, \combvib, 0.12, \combvibrate, 1.5625, \combtype, 0, \mixlaw, 1, \oscwave, 0, \postrnd, 0, \panlaw, 0,
			\lfo1amwave, 0, \lfo1aminv, 0, \lfo2amwave, 0, \lfo2aminv, 0, \shaper, 0, \tremlaw, 0, \lfo1wave, 6, \lfo1sync, 0,
			\lfo1inv, 0, \lfo1gated, 0, \lfo2wave, 6, \lfo2sync, 0, \lfo2inv, 0, \lfo1index, 0, \mpitch, 0, \mcut, 0,
			\mprecut, 0, \mres, 0, \mmix, 0, \mcombpitch, 0, \mdetune, 0, \mviba, 0, \mlevel, 0, \mamp, 0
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
	combmixmod = c[\combmixmod];
	combkey = c[\combkey];
	mixlaw = c[\mixlaw];
	combextra = c[\combextra];
	combdc = c[\combdc];
	oscwave = c[\oscwave];
	fmamp = c[\fmamp];
	fmlfo2 = c[\fmlfo2];
	osclfo1 = c[\osclfo1];
	osckey = c[\osckey];
	osclevel = c[\osclevel];
	precut = c[\precut];
	preres = c[\preres];
	premod1 = c[\premod1];
	premod2 = c[\premod2];
	postrnd = c[\postrnd];
	postres = c[\postres];
	postmod1 = c[\postmod1];
	postmod2 = c[\postmod2];
	postenv = c[\postenv];
	pretrem = c[\pretrem];
	pretremrate = c[\pretremrate];
	pretremlfo1 = c[\pretremlfo1];
	posttrem = c[\posttrem];
	posttremrate = c[\posttremrate];
	posttremlfo1 = c[\posttremlfo1];
	presatlfo1 = c[\presatlfo1];
	ringratio = c[\ringratio];
	ringdet = c[\ringdet];
	panlaw = c[\panlaw];
	lfo1am = [c[\lfo1am], c[\lfo1amwave], c[\lfo1amlen], nil,
		c[\lfo1ampow], c[\lfo1aminv]];
	lfo2am = [c[\lfo2am], c[\lfo2amwave], c[\lfo2amlen], nil,
		c[\lfo2ampow], c[\lfo2aminv]];
	deltalfo1 = c[\deltalfo1];
	deltalfo2 = c[\deltalfo2];
	deltatime = c[\deltatime];
	deltagain = c[\deltagain];
	postdelta = c[\postdelta];
	oscdelta = c[\oscdelta];
	combdelta = c[\combdelta];
	deltapow = c[\deltapow];
	deltalp = c[\deltalp];
	shaper = c[\shaper];
	tremlaw = c[\tremlaw];
	fmindex = c[\fmindex];
	// [wave, -, -, phase, sync, -, phase random, symmetry, wrap, invert, width, exponent, -, scale, offset]
	lfo1 = [c[\lfo1wave], nil, nil, c[\lfo1phase],
		c[\lfo1sync], nil, c[\lfo1phrand], c[\lfo1symm], nil,
		c[\lfo1inv], c[\lfo1width], c[\lfo1exp], nil,
		c[\lfo1scale], c[\lfo1offset]];
	lfo1gated = c[\lfo1gated];
	lfo1gthresh = c[\lfo1gthresh];
	lfo1gdec = c[\lfo1gdec];
	lfo1grel = c[\lfo1grel];
	lfo2 = [c[\lfo2wave], nil, nil, c[\lfo2phase],
		c[\lfo2sync], nil, c[\lfo2phrand], c[\lfo2symm], c[\lfo2wrap],
		c[\lfo2inv], c[\lfo2width], c[\lfo2exp], nil,
		c[\lfo2scale], c[\lfo2offset]];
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

	// ── a note (this voice's own: a voice made later draws its own on its first block) ──
	gateK = gate > 0;
	first = Impulse.kr(0);
	gateRise = (gateK - Delay1.kr(gateK)).max(0);
	redraw = Trig1.kr(Changed.kr(pitch) + gateRise + first, ControlDur.ir);
	started = Sweep.kr(0, 1) > (0.5 * ControlDur.ir);
	redrawL = (Changed.kr(pitch) + gateRise + Trig1.kr(started, ControlDur.ir)) > 0;
	onepole = { |x, hz| OnePole.kr(x, exp(-2pi * hz / ControlRate.ir)) };

	// ── POLY LFO 1 / 2, DELTA: this voice's ──
	rndLevels = LocalBuf.newFrom(rndLevelsData);
	lfoFlip = vnum.collect { |v| nvoices + (1 - (2 * v)) };
	polyLfo = { |c, key, firstIndex, am, amFirst|
		var g = { |k| s.((key ++ k).asSymbol) };
		var wave = c[0], phase = c[3], sync = c[4], phrand = c[6], symm = c[7];
		var wrap = c[8], inv = c[9], width = c[10], expo = c[11], scale = c[13], offset = c[14];
		var rst = redraw * sync;
		vnum.collect { |v, i|
			var fold = ((v - 1 + firstIndex) + (inv * lfoFlip[i])).fold(0, symm.max(1));
			var k = if(wrap.notNil) { fold % wrap.max(1) } { fold };
			var own = Phasor.kr(rst, g.(\inc) + (g.(\incRnd) * Rand(0, 1).squared), 0, 1, 0);
			// a voice made later joins the cycle where it stands (made with the shared synth: exactly 0; a restart clears it)
			var join = Latch.kr(g.(\ph) - own, started) * (1 - SetResetFF.kr(rst, 0));
			var p = (own + join + ((k + (phrand * Rand(-1, 1))) * g.(\perVoice)) + phase).frac;
			var u = ((lfoWaves.(p, width, wave, { |start, middle| OnePole.kr(Index.kr(rndLevels, TIRand.kr(0, 20, start + middle)), g.(\rndCoef)) },
				{ |start| TRand.kr(-1, 1, start) }) + 1) * 0.5).max(0).pow(expo);
			u = Select.kr(g.(\stepsOn), [u, (u * g.(\st)).round / g.(\st)]);
			PolyCombAM.kr(OnePole.kr(((u * scale) + offset).clip(0, 1), g.(\coef)), v + amFirst, nvoices, am[0], am[1], am[2], g.(\amPh), am[4], am[5])
		}
	};
	u1 = polyLfo.(lfo1, \l1, 1 - c[\lfo1index], lfo1am, 0).collect { |u|
		Select.kr(lfo1gated, [u, EnvGen.kr(Env([0, 1, 0, 0], [0.001, lfo1gdec * 7, lfo1grel * 7], [\lin, -7, -7], 2), u > lfo1gthresh)])
	};
	u2 = polyLfo.(lfo2, \l2, 0, lfo2am, 1);
	delta = vnum.collect { |v, i| PolyCombDelta.krPow(u1[i], u2[i], deltalfo1, deltalfo2, deltatime, deltagain, deltapow, deltalp) };

	// ══ PITCH: this voice's (polycombbetabox.scd's PITCH block; what is the same for every voice: the shared synth's) ══
	pitchPart = {
		var osclfo2, oscdet, oscvib, oscvibrate, comblfo2, combdet, combvib, combvibrate, glide;
		var ext, tab, pgeo, look, mapping, octaves, tone, harmonic, vibs, legIdx, law17, quant, glided;
		var noteRel, modPitch, modComb, oscIdx, combIdx, oscM, combM, oscOct, combOct, oscSeq, combSeq, oscTM, combTM, t;
		var det17, draws17, detDraw, oscDetTrig, combDetTrig, oscDetAmt, combDetAmt, oscVib, combVib, oscDet, combDet;
		var onceTrig, settled, oscGT, combGT, oscQ, combQ, oscAdd, combAdd, oscS, combS, extNote, vibSin;

		tab = LocalBuf.newFrom(tabRows.collect { |t| t ++ (0 ! (12 - t.size)) }.flat);
		// this voice's places (\pgeo) and played note (\ext): the shared synth writes them where its \ptab ends
		pgeo = [In.kr(ptabBus + 396 + (vi - 1), 1).asArray[0], In.kr(ptabBus + 420 + (vi - 1), 1).asArray[0]];
		ext = In.kr(ptabBus + 444 + (vi - 1), 1).asArray[0];
		// a table: a row of `tab`, or \ptab's (the shared synth writes it to its bus): a whole index, clipped to the table,
		// as the 24-voice synth's buffer for \ptab read it (0 while the synth is made, when that buffer was still empty)
		look = { |dyn, index| Select.kr(dyn, [Index.kr(tab, index), In.kr(ptabBus + index.clip(0, 395).floor, 1).asArray[0] * started]) };

		glide = c[\glide];
		osclfo2 = c[\osclfo2];
		oscdet = c[\oscdet];
		oscvib = c[\oscvib];
		oscvibrate = c[\oscvibrate];
		comblfo2 = c[\comblfo2];
		combdet = c[\combdet];
		combvib = c[\combvib];
		combvibrate = c[\combvibrate];

		// the played note (this voice's glide of it, as the shared synth's)
		noteRel = OnePole.kr(pitch, exp(-1 / (glide.max(0.0002) * ControlRate.ir)) * (1 - first)) - 60;
		vibSin = s.(\vibSin);
		modPitch = vnum.collect { |v, i| (mPitch[i] - mOne.(\mpitch)) + ((vibaV[i] - (viba + mOne.(\mviba)).clip(0, 2)) * vibSin) };
		modComb = vnum.collect { |v, i| mComb[i] - mOne.(\mcombpitch) };

		legIdx = { |chain, step, geo|
			vnum.collect { |v, i|
				var g = geo[i];
				Select.kr(chain, [step * nvoices * g, step * g, (step * g).round])
			}
		};
		oscIdx = legIdx.(s.(\oscChainSel), s.(\oscStep17), [pgeo[0]]);
		combIdx = legIdx.(s.(\combChainSel), s.(\combStep17), [pgeo[1]]);

		mapping = { |st, pd, rnd, inv, q, trig, geo|
			vnum.collect { |v, i|
				var w = geo[i];
				var r = TRand.kr(0, 1, trig);
				var x = (r * rnd) + (w * st);
				(Select.kr(inv, [x, pd - x]) % 128).round.round(q)
			}
		};
		oscM = mapping.(s.(\oscMapSt), s.(\oscMapPd), s.(\oscMapRnd), s.(\oscMapInv), s.(\oscMapQ), redraw + s.(\oscMapTick), [pgeo[0]]);
		combM = mapping.(s.(\combMapSt), s.(\combMapPd), s.(\combMapRnd), s.(\combMapInv), s.(\combMapQ), redraw + s.(\combMapTick), [pgeo[1]]);

		// the random octave: the shared synth's draw for all voices, or with "each voice" this voice's own
		octaves = { |base, rnd, trig, own, common|
			vnum.collect { var r = Select.kr(own, [common, TRand.kr(rnd.neg, rnd, trig).round.abs]); (12 * r) + base }
		};
		oscOct = octaves.(s.(\octBaseO), s.(\octRndO), s.(\octO), s.(\ownO), s.(\commonO));
		combOct = octaves.(s.(\octBaseC), s.(\octRndC), s.(\octC), s.(\ownC), s.(\commonC));

		tone = { |m, add, dyn, base, n, octs, post, glissE, late, sub12|
			m.collect { |mi, i|
				var x = mi + add;
				var o = (x / n).floor;
				var oc = octs[i] - (sub12 * (vi < 1.5));      // (the first voice that many octaves lower)
				OnePole.kr((12 * o) + look.(dyn, base + (x - (n * o))) + (oc * (1 - late)) + post, glissE * (1 - first)) + (oc * late)
			}
		};
		harmonic = { |m, base|
			m.collect { |mi, i|
				var p0 = combOct[i] + base;
				Select.kr(mi > 0, [p0, (p0 + (12 * mi.max(1).log2)).clip(-127, 127)])
			}
		};
		oscSeq = tone.(oscM.collect { |m, i| Select.kr(s.(\oscLegSeq), [m, oscIdx[i]]) }, s.(\toneAddO), s.(\oDyn), s.(\oBase), s.(\oSize),
			oscOct, s.(\tonePostO), s.(\oscGlissE), s.(\osc5), s.(\sub12O));
		combSeq = tone.(combM.collect { |m, i| Select.kr(s.(\combLegSeq), [m, combIdx[i]]) }, s.(\toneAddC), s.(\cDyn), s.(\cBase), s.(\cSize),
			combOct, s.(\tonePostC), s.(\combGlissE), s.(\comb5), s.(\sub12C));
		oscTM = harmonic.(oscM, s.(\harmBaseO)).collect { |h, i| Select.kr(s.(\oscHarm), [oscSeq[i], h]) };
		combTM = harmonic.(combM, s.(\harmBaseC)).collect { |h, i| Select.kr(s.(\combHarm), [combSeq[i], h]) };

		law17 = { |which, idxs, add, base, dyn, tb|
			idxs.collect { |idx|
				var x = idx + add;
				var xe = x + 0.0001, o = (xe / 12).floor;
				var man = (12 * o) + look.(dyn, tb + (xe - (12 * o)).floor.clip(0, 11));
				var lo = x.floor;
				var xr = Select.kr(((x - lo) - 0.5).abs < 0.0002, [(x + 0.5).floor, 2 * ((lo + 1) * 0.5).floor]);
				var c = (xr - (12 * (xr / 12).floor)).clip(0, 11);
				var fit = x + look.(dyn, tb + c) - c;
				var harm = (base + (12 * idx.abs.max(1e-9).log2 * idx.sign)).clip(-127, 127);
				Select.kr(which, [man, fit, harm])
			}
		};
		t = law17.(s.(\oscWhich), oscIdx, s.(\lawAddO), s.(\lawBaseO), s.(\o17Dyn), s.(\o17Base));
		oscTM = oscTM.collect { |x, i| Select.kr(s.(\oscTab17), [x, t[i]]) };
		t = law17.(s.(\combWhich), combIdx, s.(\lawAddC), s.(\lawBaseC), s.(\c17Dyn), s.(\c17Base));
		combTM = combTM.collect { |x, i| Select.kr(s.(\combTab17), [x, t[i]]) };
		extNote = ext;
		oscTM = oscTM.collect { |x, i| Select.kr(s.(\oscPlayed), [x, extNote - (noteRel * (1 - s.(\gatetrns)))]) };
		combTM = combTM.collect { |x, i| Select.kr(s.(\combPlayed), [x, extNote - (noteRel * (1 - s.(\gatetrns)))]) };
		draws17 = LocalBuf.newFrom(draws17Data);
		det17 = vnum.collect { |v, i| Index.kr(draws17, s.(\t17) + (v - 1)) };
		quant = { |x, on, qd, q| Select.kr(on, [x, (x / qd).round * q]) };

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
		oscDet = vnum.collect { |v, i| Select.kr(s.(\oscDetSel), [Latch.kr(detDraw[i], oscDetTrig), det17[i]]) };
		combDet = vnum.collect { |v, i| Select.kr(s.(\combDetSel), [Latch.kr(detDraw[i], combDetTrig), det17[i]]) };
		oscQ = vnum.collect { |v, i| quant.(oscTM[i] + (oscDetAmt[i] * oscDet[i]), s.(\oscQOn), s.(\oscQd), s.(\oscQq)) };
		combQ = vnum.collect { |v, i| quant.(combTM[i] + (combDetAmt[i] * combDet[i]), s.(\combQOn), s.(\combQd), s.(\combQq)) };
		settled = Sweep.kr(0, 1) > (2.5 * ControlDur.ir);
		oscGT = Select.kr(s.(\oscGlideOn) * settled, [0, s.(\oscGlideT)]);
		combGT = Select.kr(s.(\combGlideOn) * settled, [0, s.(\combGlideT)]);
		glided = { |q, st, time| var x = q + st; Lag.kr(x, time) - x };
		// (the first voice's sums have no modulation terms in the 24-voice synth: the same sums here, so they round the same)
		[
			vnum.collect { |v, i| Select.kr(v > 1.5, [
				(oscQ[i] + oscAdd + (osclfo2 * u2[i]) + oscVib[i] + (oscdelta * delta[i])) + glided.(oscQ[i], oscS, oscGT),
				(oscQ[i] + oscAdd + (osclfo2 * u2[i]) + oscVib[i] + (oscdelta * delta[i]) + modPitch[i]) + glided.(oscQ[i], oscS, oscGT)]) },
			vnum.collect { |v, i| Select.kr(v > 1.5, [
				(combQ[i] + combAdd + (comblfo2 * u2[i]) + combVib[i] + (combdelta * delta[i])) + glided.(combQ[i], combS, combGT),
				(combQ[i] + combAdd + (comblfo2 * u2[i]) + combVib[i] + (combdelta * delta[i]) + modPitch[i] + modComb[i]) + glided.(combQ[i], combS, combGT)]) },
			combTM,
			oscDet
		]
	}.value;
	oscPitch = pitchPart[0]; combPitch = pitchPart[1]; combPt = pitchPart[2]; oscDetDraw = pitchPart[3];
	oscFreq = oscPitch.clip(s.(\osc17) * -140, 135).midicps;
	combFreq = combPitch.clip(s.(\comb17) * -37, 135).midicps;

	// ══ AUDIO PATH (polycombbetabox.scd's) ══
	p2fErr = { |p|
		var th = p * (2pi / 12);
		(0.092 + (5.039 * th.sin) - (0.588 * th.cos) - (0.716 * (2 * th).sin) + (0.463 * (2 * th).cos)) * 0.01
	};
	panTrig = first + Changed.kr(stereo) + (redraw * (panlaw > 1.5));

	// this voice's Level / Amp factor over the largest among the sounding voices (that one is in the amp envelope)
	modLvl = vnum.collect { |v, i|
		[[(1 + mLevel[i]).max(0), s.(\topL)], [(1 + mAmp[i]).clip(0, 2), s.(\topA)]].collect { |xt|
			var x = xt[0], top = xt[1]; Select.kr(top > 0, [1, x / top.max(1e-9)])
		}.reduce('*')
	};

	sig = vnum.collect { |v, i|
		var of = oscFreq[i] * (p2fErr.(oscPitch[i]) * s.(\oscErrOn)).midiratio;
		var x = PolyCombOsc.ar(of, oscwave, s.(\pw), s.(\shapeExp), of * s.(\fmFreqRatio),
			fmamp + s.(\monoFm) + (fmlfo2 * u2[i]) + (8 * of * (fmindex + mFm[i]).clip(0, 2)), s.(\regular));
		var tre = { |depth, rate, share|
			onepole.((1 - depth) + (depth * (SinOsc.kr(Rand(0, 1) * rate, Rand(0, 2pi)) + 1) * 0.5), 8.18)
				* ((1 - share) + (share * u1[i]))
		};
		var trePost = { |depth, rate, share|
			var r = Rand(0, 1), ens = r * rate, ph = Rand(0, 2pi);
			var box = rate * (1 + (((2 * r) - 1) * s.(\trR)));
			var sn = SinOsc.kr(Select.kr(tremlaw, [ens, box]), ph);
			var w = (sn * s.(\trInv)).clip(-1, 1);
			Select.kr(tremlaw, [onepole.((1 - depth) + (depth * (sn + 1) * 0.5), 8.18), 1 - (((w + 1) * 0.5) * depth.clip(0, 1))])
				* ((1 - share) + (share * u1[i]))
		};
		var pr = combPitch[i];
		var col = color - (127 * s.(\lfo1Col) * u1[i]);
		var lpA = ((0.8 * pr) + 36 + (60 * (127 - col) / 127)).clip(0, 140).midicps;
		var xin, y, wA, wB, wC, m, w;
		x = x * osclevel * ((1 - osclfo1) + (osclfo1 * u1[i])) * (1 - (osckey * oscPitch[i] / 127));
		x = PolyCombRing.ar(x, oscFreq[i], ringratio, ringdet * oscDetDraw[i], s.(\ringExp), s.(\ringAmt));
		preF = (precut + mPre[i] + s.(\monoPre) + (premod1 * u1[i]) + (premod2 * u2[i])).clip(0, 136).midicps;
		x = Select.ar(s.(\preOff), [ReaktorSVF4.ar(x, preF, preres, s.(\preSvfT)), PolyCombBoxFilter.ar(x, preF.clip(20, 20000), preres, s.(\preBoxT))]);
		x = x * tre.(pretrem, pretremrate, pretremlfo1);
		xin = OnePoleGate.ar(x, 1 - (2pi * 3464 * SampleDur.ir), s.(\comb2On));
		xin = xin - OnePoleGate.ar(xin, exp(-2pi * 8.18 * SampleDur.ir), s.(\comb2On));
		y = ReaktorComb2.arExact(xin, combFreq[i] * p2fErr.(pr).midiratio, combgain, lpA, 131.7, combshelf, s.(\comb2On));
		wA = y - OnePoleGate.ar(y, exp(-2pi * 8.18 * SampleDur.ir), s.(\comb2On));
		wB = ReaktorColorComb.arSat(x, combFreq[i] / (1 + (combextra * combFreq[i] * SampleDur.ir)), combfb, (127 - col).clip(0, 140).midicps, 0, s.(\satL), s.(\colorOn));
		w = Select.ar(combtype, [wA, wB]);
		w = w * ((1 - s.(\lfo1Wet)) + (s.(\lfo1Wet) * u1[i]));
		m = ((mixV[i] + s.(\monoMix)) * ((1 - s.(\lfo1Mix)) + (s.(\lfo1Mix) * u1[i])) * ((1 - combmixmod) + (combmixmod * u2[i]))).clip(0, 1);
		wC = ReaktorComb.arLegacy(x, combFreq[i], combfb, s.(\satL), m, s.(\combOutL), mixlaw, combextra, combdc, s.(\legacyComb));
		x = Select.ar(mixlaw, [(x * (1 - m)) + (w * m), (x * (m * 0.5pi).cos) + (w * (m * 0.5pi).sin)]);
		x = Select.ar(s.(\legacyComb), [x, wC]);
		x = x * (1 - (combkey * (combPt[i].clip(36, 96) - 36) / 60));
		xs = x;
		postF = (20 + (100 * cutV[i]) + (postmod2 * u2[i]) + (postmod1 * u1[i]) + (postenv * s.(\penv)) + s.(\monoCut) + (postdelta * delta[i])).clip(0, 136).midicps;
		x = ReaktorSVF4.arMix(x, postF, resV[i], Select.kr(s.(\postOff), [Select.kr(postrnd, [s.(\postSel), TRand.kr(0, 5, redraw)]), -1]));
		x = Select.ar(s.(\postOff), [x, PolyCombBoxFilter.ar(xs, postF.clip(20, 20000), resV[i], s.(\postBoxT))]);
		x = x * ((1 - presatlfo1) + (presatlfo1 * u1[i]));
		xs = x.clip(-4, 4);
		xs = xs * (1 - (xs.abs / 8));
		x = Select.ar(shaper, [xs, PolyCombShaper.ar(x, s.(\driveC), s.(\shaperPan), s.(\shaperOn)), x]);
		x * trePost.(posttrem + mTD[i], posttremrate + mTR[i], posttremlfo1) * ((v <= nvoices) * modLvl[i]) / nvoices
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
}).writeDefFile(dir);

// ══ PolycombBetaOut<n> ═══════════════════════════════════════════════════════════════════════════════════════════════
SynthDef(("PolycombBetaOut" ++ n).asSymbol, {
	var f = { |name, def, lo, hi| OceanodeParameter.kr(name, def, 1, lo, hi, "f").asArray[0] };
	var sh = ShareIn.kr(\sbus.kr(0), shareKeys.size);
	var s = { |key| sh[shareKeys.indexOf(key)] };
	var outs = In.ar(\vbus.kr(0), n).asArray;
	var sublevel = f.(\sublevel, 0, 0, 4), suboct = f.(\suboct, 1, 0, 4), subsemi = f.(\subsemi, 0, 0, 12);
	var subrelease = f.(\subrelease, 1, 0.001, 10), outgain = f.(\outgain, 0, -60, 48);
	var subSine, hpCoef;
	// SubOSC: on each output a sine as loud as Sub Level x that output's peak, before Amp
	subSine = SinOsc.ar((s.(\gp) + 12 + (12 * suboct) + subsemi).clip(0, 135).midicps);
	outs = outs.collect { |o|
		o + (subSine * (sublevel + s.(\monoSub)) * OnePole.ar(PeakFollower.ar(o, exp(-1 / (subrelease * SampleRate.ir))), exp(-2pi * 8.18 * SampleDur.ir)))
	};
	outs = outs * (s.(\env) * outgain.dbamp);
	hpCoef = Select.kr(s.(\boxPan), [exp(-2pi * 8.18 * SampleDur.ir), 0.995]);
	outs = (outs - OnePole.ar(outs, hpCoef)) * Select.kr(s.(\boxPan), [1, 1 / 0.995]);
	Out.ar(OceanodeOutput.kr(\out), outs);
}).writeDefFile(dir);
};
"polycombBetaParts: wrote PolycombBetaShared, PolycombBetaVoice / PolycombBetaOut %".format(chans).postln;
)
