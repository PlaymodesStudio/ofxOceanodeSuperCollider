(
// RegisterNoise: Reaktor's Noise module (binary noise from a 32-bit shift register,
// b[n] = b[n-19] ^ b[n-27] ^ b[n-32], +1 / -1), whose state follows the SONG POSITION.
//
// Sync To Transport on (inspector): on every transport jump (play, stop, seek, loop restart) the
// register jumps to the state of step n = the transport position in samples,
//     n = beat x 60 / bpm x sample rate        (beat 0 = the timeline's beat 0)
// and then steps once per sample. So the noise at a given song time is the same on every playback,
// and at 44.1 kHz it is the noise a Reaktor ensemble rendered from beat 0 puts out there (the
// register's start state is Reaktor's: tools/sandglassdust/extras/README.md). Drift corrections of
// the transport move it only when it is more than 1024 samples off. A jump lands on the server's
// block boundary like every timed message: up to 63 samples early.
// Sync off: it starts at Position (samples) and jumps back there on Resync.
//
// Every channel plays the same register (as Reaktor's Noise modules do); Levels scales each one.
~synthCreator.value("RegisterNoise", {|n|
	var levels, position, resync, sync, spb, hard, soft, sig;
	levels = OceanodeParameterLag.ar(\levels, 0, n, 0, 1, "vf", 1/30, true);
	position = OceanodeParameter.kr(\position, 0, 1, 0, 100000000, "f");
	resync = OceanodeParameterVoid.kr(\resync);
	// the transport's anchor (scSynthdef, scTransportSync.h), read only on the block it arrives in
	sync = OceanodeTransport.sync;
	spb = SampleRate.ir * 60 / OceanodeTransport.bpm;
	hard = Changed.kr(\thard.kr(0));
	soft = Changed.kr(\tanchor.kr(0)) * (\trate.kr(0) > 0);
	sig = RegisterNoise.ar(
		Select.kr(sync, [position, \tposhi.kr(0)]),    // whole 1024-beat blocks, exact in float32
		\tposlo.kr(0) * sync,                          // the rest; summed with it in double
		Select.kr(sync, [1, spb]),
		Select.kr(sync, [resync, hard]),
		soft * sync,
		1024);
	Out.ar(OceanodeOutput.kr(\out), sig * levels);
}, description: "Reaktor's shift-register noise (+-1) following the song position: the same noise at the same song time on every playback (Sync To Transport)", category: "Source/Noise");
)
