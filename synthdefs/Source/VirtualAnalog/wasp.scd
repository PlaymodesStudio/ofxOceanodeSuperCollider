// Reimplementation of the documented Image-Line Wasp architecture.
// Raw controls preserve recovered FLP states; DSP/time curves are approximations,
// including the project-specific growl and FM bass circuits.
(
~synthCreator.value("Wasp", {|n, variables|
    // Select.ar evaluates every branch. Compile the two fixed routings separately.
    var circuit=variables[0], full=circuit==1, growl=circuit==2;
    var gate, pitch, osc1shape, osc2shape, osc3shape, coarse1, coarse2, fine1, fine2;
    var sub, mix, pw, fm, ring, dual, aa, ad, as, ar, fa, fd, fs, fr;
    var track, filtertype, cutoff, resonance, envamount, dist, drive, tone;
    var shape1, target1, amount1, speed1, sync1, reset1;
    var shape2, target2, amount2, speed2, sync2, reset2, bpm, gain;
    var parameter, time, lfo, sig;
    parameter = {|name, value, lo=0, hi=128| OceanodeParameter.kr(name, value, n, lo, hi, "vf") };
    gate = OceanodeParameter.kr(\gate, 0, n, 0, 1, "vf");
    pitch = parameter.(\pitch, 60, 0, 127);
    osc1shape = OceanodeParameterDropdown.kr(\osc1shape, 0, n, "Saw:Pulse:Sine:Noise");
    osc2shape = OceanodeParameterDropdown.kr(\osc2shape, 0, n, "Saw:Pulse:Sine:Noise");
    osc3shape = OceanodeParameterDropdown.kr(\osc3shape, 0, n, "Pulse:Saw");
    coarse1=parameter.(\osc1coarse,64); coarse2=parameter.(\osc2coarse,64);
    fine1=parameter.(\osc1fine,64); fine2=parameter.(\osc2fine,64);
    sub=parameter.(\osc3amount,0); mix=parameter.(\oscmix,64);
    pw=parameter.(\pulsewidth,0); fm=parameter.(\fm,0); ring=parameter.(\ringmod,0,0,1);
    dual=parameter.(\dualvoice,0,0,1);
    aa=parameter.(\ampattack,8);ad=parameter.(\ampdecay,64);as=parameter.(\ampsustain,128);ar=parameter.(\amprelease,16);
    fa=parameter.(\filterattack,8);fd=parameter.(\filterdecay,64);fs=parameter.(\filtersustain,0);fr=parameter.(\filterrelease,16);
    track=parameter.(\keytrack,0,0,1);
    filtertype=OceanodeParameterDropdown.kr(\filtertype,0,n,"LP12:LP24:LP Notch:Double Notch:BP24:HP24");
    cutoff=parameter.(\cutoff,128,0,256);resonance=parameter.(\resonance,0);envamount=parameter.(\filterenv,64);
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
    // These are deliberately explicit estimates, pending a controlled original-Wasp render.
    time={|v| (v/128).clip(0,1).pow(3)*10+0.001 };
    lfo={|shape, speed, sync, reset, g, tempo|
        var hz=(0.03*(1000 ** (speed/128))), beatHz=tempo/60/(2 ** ((128-speed)/16-4));
        var phase=Phasor.kr(HPZ1.kr(g>0).max(0)*reset,Select.kr(sync,[hz,beatHz])*ControlDur.ir,0,1);
        Select.kr(shape,[phase*2-1,(phase<0.5)*2-1,sin(phase*2pi),LFNoise0.kr(hz)])
    };
    sig=n.collect{|i|
        var g=gate[i], held=g, sweep, body, m1, m2, frequency, env, fenv, width, fade, voice, sound, fc, rq, lp, notch, distorted;
        m1=lfo.(shape1[i],speed1[i],sync1[i],reset1[i],held,bpm[i])*amount1[i]/128;
        m2=lfo.(shape2[i],speed2[i],sync2[i],reset2[i],held,bpm[i])*amount2[i]/128;
        frequency=(pitch[i]+((target1[i].absdif(0) < 0.5)*m1*12)).midicps;
        // Keep the 44/88 Hz pair on the upper bass accents. Only the
        // project circuits fold their upper octave down into the bass register.
        if(full.not) { frequency=frequency * (1 - (0.5 * (pitch[i] >= if(growl) { 39 } { 75 }))) };
        width=(0.5-(pw[i]/128*0.49)+((target1[i].absdif(2) < 0.5)*m1*0.49)).clip(0.01,0.99);
        fade=(mix[i]/128+((target2[i].absdif(1) < 0.5)*m2*0.5)).clip(0,1);
        env=EnvGen.ar(Env.adsr(time.(aa[i]),time.(ad[i]),as[i]/128,time.(ar[i]),1,-4),g>0)*Latch.kr(g,g>0);
        fenv=EnvGen.kr(Env.adsr(time.(fa[i]),time.(fd[i]),fs[i]/128,time.(fr[i]),1,-4),held>0);
        voice={|detune|
            var f1=frequency * ((((coarse1[i]-64)*36/64).round + ((fine1[i]-64)/64) + detune + ((target2[i].absdif(0) < 0.5)*m2*12)).midiratio);
            var f2=frequency * ((((coarse2[i]-64)*36/64).round + ((fine2[i]-64)/64) + detune).midiratio);
            var a, b, subOsc, modFreq, fmSaw;
            // Keep the FM read head bounded even when modulation crosses zero.
            fmSaw={ Phasor.ar(0,modFreq*SampleDur.ir,0,1)*2-1 };
            if(full) {
                a=Select.ar(osc1shape[i],[Saw.ar(f1),Pulse.ar(f1,width),SinOsc.ar(f1),WhiteNoise.ar]);
                modFreq=(f2*(1+(a*fm[i]/128*4))).clip(0.01,20000);
                b=Select.ar(osc2shape[i],[fmSaw.value,Pulse.ar(modFreq,width),SinOsc.ar(f2,a*fm[i]/128*2pi),WhiteNoise.ar]);
                subOsc=Select.ar(osc3shape[i],[Pulse.ar(frequency*0.5,width),Saw.ar(frequency*0.5)]);
            } {
                a=Saw.ar(f1);
                b=if(growl) { WhiteNoise.ar } {
                    // Phase modulation keeps the bass fundamental stable.
                    a=(SinOsc.ar(f1)*0.8)+(a*0.2);
                    SinOsc.ar(f2,a*(fm[i]/128)*5)
                };
                subOsc=Saw.ar(frequency*0.5);
            };
            if(growl) {
                // A short, moving band of noise above a pitched, driven core.
                // Keep the noise out of the low end before the distortion.
                a=(a + (Pulse.ar(f1*2,0.43)*0.36)).tanh;
                b=BPF.ar(b,sweep,0.42)*0.88;
                (a*(1-fade))+(b*fade)+(subOsc*sub[i]/256)
            } {
                Select.ar(ring[i],[a*(1-fade)+b*fade,a*b])+(subOsc*sub[i]/128)
            }
        };
        if(growl) {
            body=EnvGen.kr(Env.adsr(0.002+(fa[i]/512),0.065+(fd[i]/256),0.08,0.09,1,1),held>0);
            sweep=(310+(body*envamount[i]*21)+(m1*540)).clip(110,4400);
        };
        sound=voice.(0)+(voice.(0.07)*dual[i]);sound=sound/(1+(dual[i]*0.5));
        fc=(20 * (1000 ** (cutoff[i]/256))) * (2 ** ((fenv*envamount[i]/128*8) + ((target1[i].absdif(1) < 0.5)*m1*4))) * ((frequency/261.6256) ** track[i]);
        if(growl) {
            fc=(cutoff[i]*3.2)+(body*1550)+(m1*750);
            sound=sound*(0.62+(body*0.7));
        };
        fc=fc.clip(20,SampleRate.ir*0.43).lag(0.014);rq=(1-resonance[i]/128*0.97).clip(0.03,1);
        lp=if(full) { RLPF.ar(sound,fc,rq) } { LPF.ar(sound,fc) };
        sound=if(full) {
            notch=BRF.ar(sound,fc,rq);
            Select.ar(filtertype[i],[lp,RLPF.ar(lp,fc,rq),BRF.ar(lp,fc,rq),BRF.ar(notch,fc*0.7,rq),BPF.ar(BPF.ar(sound,fc,rq),fc,rq)*4,RHPF.ar(RHPF.ar(sound,fc,rq),fc,rq)])
        } { lp };
        if(growl) { sound=sound+(SinOsc.ar(frequency)*0.26) };
        distorted=LPF.ar((sound*(1+(drive[i]/128*30))).tanh,500*(40 ** (tone[i]/128)));
        sound=Select.ar(dist[i],[sound,distorted]);
        LeakDC.ar(sound).clip2(1.2)*env*gain[i]*(1+((target2[i].absdif(2) < 0.5)*m2)).max(0)
    };
    Out.ar(OceanodeOutput.kr(\out),sig);
},description:"Circuit 1: editable Wasp approximation. Circuit 2: bass growl with swept noise and driven saw. Circuit 3: phase-modulated bass with a sine fundamental.",category:"Source/VirtualAnalog",variables:["Circuit"],variableDimensions:[3]);
)
