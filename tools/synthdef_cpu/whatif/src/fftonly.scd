SynthDef(\fftOnly1, { arg in = 0, fftbus = 0; var buf = LocalBuf(4096); var chain = FFT(buf, In.ar(in, 1), hop: 0.5, wintype: 1); Out.kr(fftbus, chain > -1); }).writeDefFile("/private/tmp/claude-501/s/945455454851/scratchpad/variants/out");
"FFT_OK".postln; 0.exit;
