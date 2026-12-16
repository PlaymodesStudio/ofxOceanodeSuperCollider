// WaspBox control bridge. N Chan is the number of piano voices, one native
// voice each. Channels is the number of outputs: every voice's two dual
// voices go to the even and the odd outputs (both summed on a single one).
// The shared modulation (scWaspBox, scModulation) adds into twelve controls
// from its target buses: \modbus + target * \modstride, one channel per
// voice, in this order: pitch (st), cutoff, resonance, filterenv, oscmix,
// pulsewidth, fm, osc3amount, osc2fine, drive, tone, gain (x 1 + offset).
// \modon 0 (the
// default, and the node before it creates the modulation) adds exactly
// nothing. The gates go out on \modgate (audio, N, levels held per block)
// for its ModGate and envelopes.
(
~synthCreator.value("WaspBox", {|n, variables|
    var gate, pitch, osc1shape, osc2shape, osc3shape, coarse1, coarse2, fine1, fine2;
    var sub, mix, pw, fm, ring, dual, aa, ad, as, ar, fa, fd, fs, fr;
    var track, filtertype, cutoff, resonance, envamount, dist, drive, tone;
    var shape1, target1, amount1, speed1, sync1, reset1;
    var shape2, target2, amount2, speed2, sync2, reset2, bpm, gain;
    var parameter, noteCut, noteRes, sig, m, first, second;
    var modon, modbus, modstride, modulate;
    m = variables[0];
    parameter = {|name, value, lo=0, hi=128| OceanodeParameter.kr(name, value, n, lo, hi, "vf") };
    gate = OceanodeParameter.kr(\gate, 0, n, 0, 1, "vf");
    pitch = parameter.(\pitch, 60, 0, 127);
    osc1shape = OceanodeParameterDropdown.kr(\osc1shape, 0, n, "Saw:Pulse:Sine:Noise");
    osc2shape = OceanodeParameterDropdown.kr(\osc2shape, 0, n, "Saw:Pulse:Sine:Noise");
    osc3shape = OceanodeParameterDropdown.kr(\osc3shape, 0, n, "Saw:Square");
    coarse1=parameter.(\osc1coarse,64); coarse2=parameter.(\osc2coarse,64);
    fine1=parameter.(\osc1fine,64); fine2=parameter.(\osc2fine,64);
    sub=parameter.(\osc3amount,0); mix=parameter.(\oscmix,64);
    pw=parameter.(\pulsewidth,0); fm=parameter.(\fm,0); ring=parameter.(\ringmod,0,0,1);
    dual=parameter.(\dualvoice,0,0,1);
    aa=parameter.(\ampattack,8);ad=parameter.(\ampdecay,64);as=parameter.(\ampsustain,128);ar=parameter.(\amprelease,16);
    fa=parameter.(\filterattack,8);fd=parameter.(\filterdecay,64);fs=parameter.(\filtersustain,0);fr=parameter.(\filterrelease,16);
    track=parameter.(\keytrack,0,0,1);
    filtertype=OceanodeParameterDropdown.kr(\filtertype,0,n,"LP24:LP Notch:LP Fat:Double Notch:BP24:HP24");
    cutoff=parameter.(\cutoff,128,0,512);resonance=parameter.(\resonance,0);envamount=parameter.(\filterenv,64);
    shape1=OceanodeParameterDropdown.kr(\lfo1shape,2,n,"Saw:Pulse:Sine:Noise");
    target1=OceanodeParameterDropdown.kr(\lfo1target,0,n,"Pitch:Filter:Width");
    amount1=parameter.(\lfo1amount,0);speed1=parameter.(\lfo1speed,0);
    sync1=parameter.(\lfo1sync,0,0,1);reset1=parameter.(\lfo1reset,0,0,1);
    shape2=OceanodeParameterDropdown.kr(\lfo2shape,2,n,"Saw:Pulse:Sine:Noise");
    target2=OceanodeParameterDropdown.kr(\lfo2target,0,n,"Osc1 Pitch:Osc Mix:Amplitude");
    amount2=parameter.(\lfo2amount,0);speed2=parameter.(\lfo2speed,0);
    sync2=parameter.(\lfo2sync,0,0,1);reset2=parameter.(\lfo2reset,0,0,1);
    dist=parameter.(\distortion,0,0,1);drive=parameter.(\drive,32);tone=parameter.(\tone,96);
    bpm=parameter.(\bpm,175,10,400);gain=parameter.(\gain,0.3,0,2);
    noteCut=parameter.(\notecut,0,-512,512);
    noteRes=parameter.(\noteres,0,-128,128);
    modon = \modon.kr(0) > 0.5;
    modbus = \modbus.kr(0);
    modstride = \modstride.kr(16);
    // target t's offsets, one per voice: 0 without modulation, whatever the buses hold
    modulate = {|value, t, lo, hi|
        var offset = In.kr(modbus + (t * modstride), n).asArray;
        value = value.asArray;
        n.collect{|i| Select.kr(modon, [value[i], (value[i] + offset[i]).clip(lo, hi)]) }
    };
    pitch = modulate.(pitch, 0, 0, 127);
    cutoff = modulate.(cutoff, 1, 0, 512);
    resonance = modulate.(resonance, 2, 0, 128);
    envamount = modulate.(envamount, 3, 0, 128);
    mix = modulate.(mix, 4, 0, 128);
    pw = modulate.(pw, 5, 0, 128);
    fm = modulate.(fm, 6, 0, 128);
    sub = modulate.(sub, 7, 0, 128);
    fine2 = modulate.(fine2, 8, 0, 128);
    drive = modulate.(drive, 9, 0, 128);
    tone = modulate.(tone, 10, 0, 128);
    // Level scales the gain: amount 1 doubles it, -1 silences it
    gain = gain.asArray;
    gain = In.kr(modbus + (11 * modstride), n).asArray.collect{|offset, i|
        Select.kr(modon, [gain[i], gain[i] * (1 + offset).clip(0, 4)]) };
    // stepped, not K2A's ramp: ModGate takes a note's level (velocity) from
    // its first sample above 0. K2A starts each block at the last value, so
    // its block starts hold the gates exactly, one block late
    Out.ar(\modgate.kr(0), Latch.ar(K2A.ar(gate.asArray), Impulse.ar(ControlRate.ir)) * modon);
    sig=n.collect{|i|
        WaspVoice.ar(gate[i], pitch[i], osc1shape[i], coarse1[i], fine1[i], osc2shape[i],
            coarse2[i], fine2[i], osc3shape[i], sub[i], mix[i], pw[i],
            fm[i], ring[i], aa[i], ad[i], as[i], ar[i],
            fa[i], fd[i], fs[i], fr[i], track[i], filtertype[i],
            cutoff[i], resonance[i], envamount[i], shape1[i], target1[i], amount1[i],
            speed1[i], sync1[i], reset1[i], shape2[i], target2[i], amount2[i],
            speed2[i], sync2[i], reset2[i], dist[i], drive[i], tone[i],
            dual[i], bpm[i], noteCut[i], noteRes[i]) * gain[i]
    };
    first = Mix(sig.collect(_[0]));
    second = Mix(sig.collect(_[1]));
    sig = if(m == 1) { [first + second] } { m.collect{|c| if(c.even) { first } { second } } };
    Out.ar(OceanodeOutput.kr(\out),sig);
},description:"WaspBox. Dual voice oscillators, sub, FM, two envelopes, two LFOs, six filters and drive. N Chan is the voices and Channels the outputs with the dual voices on even and odd ones. NoteCut and NoteRes are per note offsets followed while the key is down.",category:"boxSynths",variables:["Channels"],variableDimensions:[16]);
)
