// Reusable sample-rate DSP primitives. See README.md for contracts.
CongruentialRandomKernel : UGen {
    *ar { arg clock=0, seed=0, reset=0, mode=0;
        ^this.multiNew('audio', clock, seed, reset, mode)
    }
    checkInputs { ^this.checkValidInputs }
}
CompensatedSVF : UGen {
    *ar { arg in=0, freq=1000, res=0, type=0;
        ^this.multiNew('audio', in, freq, res, type)
    }
    checkInputs { ^this.checkValidInputs }
}
ZdfSVF : UGen {
    *ar { arg in=0, freq=1000, q=0.7071, type=0;
        ^this.multiNew('audio', in, freq, q, type)
    }
    checkInputs { ^this.checkValidInputs }
}
FilteredFeedbackDelay : UGen {
    *ar { arg in=0, time=8, feedback=0.874, freq=4000, res=0.14, type=0, mix=1;
        ^this.multiNew('audio', in, time, feedback, freq, res, type, mix)
    }
    checkInputs { ^this.checkValidInputs }
}
EventADSRKernel : UGen {
    *ar { arg trigger=0, gate=1, attack=1, decay=100, sustain=0, release=1, peak=1;
        ^this.multiNew('audio', trigger, gate, attack, decay, sustain, release, peak)
    }
    checkInputs { ^this.checkValidInputs }
}

AsymmetricFollower : UGen {
    *ar { arg in=0, attack=0.001, release=0.1;
        ^this.multiNew('audio', in, attack, release)
    }
    checkInputs { ^this.checkValidInputs }
}

// Reaktor's Noise module: binary noise +-1 from the 32-bit shift register b[n] = b[n-19] ^ b[n-27] ^ b[n-32],
// whose state is a function of a position in samples, p = (position + fine) * scale. It jumps to round(p)
// on a rising edge of resync (and when created), and on a rising edge of check only if it is more than
// tolerance samples away from p; between jumps it steps once per sample.
RegisterNoise : UGen {
    *ar { arg position=0, fine=0, scale=1, resync=0, check=0, tolerance=0, mul=1, add=0;
        ^this.multiNew('audio', position, fine, scale, resync, check, tolerance).madd(mul, add)
    }
    checkInputs { ^this.checkValidInputs }
}
