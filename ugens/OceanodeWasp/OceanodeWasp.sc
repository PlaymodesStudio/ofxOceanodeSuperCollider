// One WaspBox piano voice. Two outputs: its two dual voices (the same signal
// on both when Dual Voice is off or the pair is in unison).
WaspVoice : MultiOutUGen {
    *ar { arg ... inputs;
        ^this.multiNewList(['audio'] ++ inputs)
    }
    init { arg ... theInputs;
        inputs = theInputs;
        ^this.initOutputs(2, rate)
    }
    checkInputs {
        if (inputs.size != 46) { ^"WaspVoice needs 46 inputs" };
        ^nil
    }
}
