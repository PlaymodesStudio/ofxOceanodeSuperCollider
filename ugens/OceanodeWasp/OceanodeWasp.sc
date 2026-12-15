WaspVoice : UGen {
    *ar { arg ... inputs;
        ^this.multiNewList(['audio'] ++ inputs)
    }
    checkInputs {
        if (inputs.size != 46) { ^"WaspVoice needs 46 inputs" };
        ^nil
    }
}
