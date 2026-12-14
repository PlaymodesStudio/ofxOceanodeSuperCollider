// AbyssBox: the sound of ABYSS (https://github.com/Tentacletunes/abyss, GPL-3.0-only),
// the experimental noise synth for the M-VAVE FM-1, as a Box synth.
// Evaluate this file; requires the OceanodeAbyss extension (ugens/OceanodeAbyss).
// No running server needed.
//
//   AbyssBoxVoice      one voice: AbyssVoice (three oscillators bending each
//                      other, sub, ring, noise, the saturating filter), then
//                      the VCA (an envelope routed to Amp), Level and DRIVE.
//                      ABYSS drives the sum of its voices in mono; here each
//                      voice has its own drive, before it is placed on the
//                      speakers: one note sounds as ABYSS's whatever its
//                      position, chords lack the drive's intermodulation.
//   AbyssBoxSpread<C>  the voices placed on C speakers.
//   AbyssBoxDelays<C>  the two feedback delays (fed by the speakers' sum,
//                      each tap panned across them).
//   AbyssBoxReverb<C>  ABYSS's reverb (size up to freeze, tone, mod, shimmer).
// The gates are the shared ModGate<N>; LFOs, envelopes and routes the shared
// Mod* synths (Defaults/Modulation); the EQ is MixerPro's.
(
var here=thisProcess.nowExecutingPath.dirname;
var root=here +/+ "CompiledSynthdefs", dir, pause, softClip;
dir=root +/+ "AbyssBox";File.mkdir(root);File.mkdir(dir);
// A voice silent (after its VCA) with its gate down for 0.1 s pauses itself;
// re-armed 4 x / s. The node resumes it with the gate of its next note and
// wakes it (\wake) when its controls change. \pauser 0: never.
pause = { |sig|
    var closed = A2K.kr(In.ar(\gatebus.kr(0), 1)) <= 0;
    var awake = Sweep.kr(\wake.tr(0), 1) < 0.2;
    PauseSelf.kr(closed * A2K.kr(DetectSilence.ar(sig, 1e-5, 0.1)) * (1 - awake) * LFPulse.kr(4) * \pauser.kr(0));
};
// ABYSS's output clipper: about linear to 0.5, 1.0 at 1.5 and above
softClip = { |x| var q = x.clip(-1.5, 1.5); q - (q.cubed * 0.148163) };

SynthDef(\AbyssBoxVoice, {
    var m={|name| In.kr(NamedControl.kr(name,0),1)};
    var p={|name,def| NamedControl.kr(name,def)};
    var gate=In.ar(\gatebus.kr(0),1);
    var gb = \gtrbus.kr(-1), gg = In.kr(gb.max(0), 31) * (gb >= 0);   // Global Pitch: transpose, scale, detune (scGlobalPitch.h)
    var gt = gg[14] * 0.01 * Rand(-1, 1);   // each voice's detune (the transpose is in gq)
    var gq = { |p| var r = p.round, q = p + (((((r < gg[17]) * gg[30]) + ((r >= gg[17]) * gg[1])) > 0.5) * Select.ar(r.mod(12) + ((r < gg[17]) * 12), K2A.ar(gg[2..13] ++ gg[18..29]))), w = gg[16] + (((q - gg[16]) / 12).floor * 12); q + gg[0] - (gg[15] * 12 * ((q + gg[0] - w) / 12).floor) };
    var voice=\voice.kr(0);
    var note=gq.(Select.ar(\pitch_sel.kr(0),[K2A.ar(\pitch.kr(60)),\pitch_ar.ar(60)]));
    // GLIDE slides each voice from its last note; VOICE SPREAD detunes the voices against each other
    var spread=Select.kr(voice.mod(8),[0,1,-1,1/3,-1/3,2/3,-2/3,0.5])*p.(\voice_spread,0)*0.01;
    var pitch=Lag.ar(note,p.(\glide,0).clip(0,10))+K2A.ar(p.(\tune1,0)+m.(\mpitch)+gt+spread);
    var detune=p.(\detune,6)*0.01;
    var mix=p.(\mix,0.5).clip(0,1), mixa=((1-mix)*2).min(1), mixb=(mix*2).min(1);
    var cutoff=(p.(\cutoff,107.35)+m.(\mcut)+(p.(\key_track,0)*(A2K.kr(pitch)-60))).clip(3.487,121.27).midicps;
    var sig, dry, amp;
    sig=AbyssVoice.ar(pitch,
        p.(\tune2,12)+detune+m.(\mosc2), p.(\tune3,-12)-detune,
        p.(\wave1,2), p.(\wave2,3), p.(\wave3,2), p.(\pw,0.5).clip(0.05,0.95),
        p.(\lvl1,0.8).clip(0,1)*mixa, p.(\lvl2,0.7).clip(0,1)*mixb, p.(\lvl3,0.7).clip(0,1)*mixb,
        p.(\sub,0).clip(0,1)*mixa, (p.(\noise,0)+m.(\mnoise)).clip(0,1), p.(\ntype,0),
        (p.(\fm,0)+m.(\mfm)).clip(0,1), (p.(\xmod,0)+m.(\mxmod)).clip(0,1), p.(\ring,0).clip(0,1),
        p.(\sync,0), (p.(\chaos,0)+m.(\mchaos)).clip(0,1),
        cutoff, (p.(\res,0.15)+m.(\mres)).clip(0,1), p.(\ftype,0), voice);
    // \vca fractional: a snapshot morph crossfades the two amp paths (an
    // envelope routed to Amp is the VCA; without one the voice drones)
    amp= { |vca| ((1+m.(\mamp)).clip(0,2)*(1-vca))+(m.(\mamp).clip(0,1)*vca) }.(\vca.kr(0,1/30,fixedLag:true).clip(0,1));
    // Level: ABYSS's LEVEL target, a gain after the envelope (tremolo, gating)
    amp=amp*(1+m.(\mlevel)).clip(0,2);
    dry=Sanitize.ar(sig);
    sig=dry*amp*\polygain.kr(1,0.02);
    pause.(sig);   // (after the VCA: the oscillators never stop)
    // DRIVE: soft, hard, fold, fuzz, crush, decimate; TONE; MIX. \clip: ABYSS's
    // output clipper, here unless the delays or the reverb run (then it is the last one's)
    sig={ |x| var on=\drive_on.kr(1,0.02).clip(0,1), clip=\clip.kr(1,0.02).clip(0,1);
        var y=AbyssDrive.ar(x,\dtype.kr(0),\drive.kr(0,0.03).clip(0,1),\dtone.kr(10200,0.03),\dmix.kr(1,0.03).clip(0,1));
        y=x+((y-x)*on);
        y+((softClip.(y)-y)*clip) }.(sig);
    Out.ar(\out.kr(0),sig*\master.kr(1,0.02));
    Out.kr(\vis.kr(0)+(voice*6),[A2K.kr(pitch).midicps,0,amp,Amplitude.kr(dry),0,0]);
}).oceanodeShare(true).writeDefFile(dir);

(1..16).do { |n|
    SynthDef(("AbyssBoxSpread"++n).asSymbol, {
        var input=In.ar(\in.kr(0),16), voices=\voices.kr(4).clip(1,16);
        // ring weight: 1 Ring, 0 Line; fractional while a snapshot morph crossfades the layouts
        var ring=if(n>2,{1-\line.kr(1,1/30,fixedLag:true).clip(0,1)},{0});
        var pan=NamedControl.kr(\pan,0.5!16)+In.kr(\mpan.kr(0),16);
        var pans=(pan.clip(0,1)*(1-ring))+(pan.wrap(0,1)*ring);   // shown in the window
        var output=0!n;
        16.do { |v|
            var sig=input[v]*(v<voices);
            var posLine=pan[v].clip(0,1)*(n-1), posRing=pan[v].wrap(0,1)*n;
            n.do { |ch|
                var lineGain=(1-(posLine-ch).abs).max(0);
                var d=(posRing-ch).abs, ringGain=(1-d.min(n-d)).max(0);
                output[ch]=output[ch]+(sig*((lineGain*(1-ring))+(ringGain*ring)));
            };
        };
        Out.ar(\out.kr(0),output);
        Out.kr(\vis.kr(0),Array.fill(n,{|i| Amplitude.kr(output[i])}));
        Out.kr(\vispan.kr(0),pans);
    }).oceanodeShare(true).writeDefFile(dir);

    // DELAY 1, DELAY 2: series (1 into 2) or parallel, cross feedback, tone;
    // each tap panned (-1..1) across the speakers; \mix: dry .. both .. wet
    SynthDef(("AbyssBoxDelays"++n).asSymbol, {
        var x=In.ar(\in.kr(0),n).asArray;
        var on=\on.kr(1,0.05).clip(0,1), clip=\clip.kr(0,0.02).clip(0,1);
        var mix=\mix.kr(0.3,0.03).clip(0,1)*on, dryG=((1-mix)*2).min(1), wetG=(mix*2).min(1);
        // (the speakers' sum is the voices' sum: the spreader's gains of a voice add up to 1)
        var taps=AbyssDelays.ar(Mix(x),
            \time1.kr(0.21).clip(0.005,1.4), \fb1.kr(0.35).clip(0,1.1), \wobble1.kr(0.1).clip(0,1),
            \time2.kr(0.38).clip(0.005,1.4), \fb2.kr(0.35).clip(0,1.1), \wobble2.kr(0.1).clip(0,1),
            \xfb.kr(0).clip(0,1), \tone.kr(3900).clip(400,18000), \mode.kr(0));
        var pans=[\pan1.kr(-0.5,0.03),\pan2.kr(0.5,0.03)].clip(-1,1);
        var y=n.collect { |ch|
            var wet=2.collect { |q|
                var g=if(n==1,{1},{ (1-(((pans[q]+1)*0.5*(n-1))-ch).abs).max(0) });
                taps[q]*g
            }.sum;
            (x[ch]*dryG)+(wet*wetG*0.5)   // (a centred voice is at half level on each of two speakers)
        };
        y=y+((softClip.(y)-y)*clip);
        Out.ar(\out.kr(0),y);
    }).oceanodeShare(true).writeDefFile(dir);

    // REVERB: ABYSS's own (AbyssReverb), fed by the speakers' sum; its left on
    // the odd speakers, its right on the even ones. \mix: dry .. both .. wet
    SynthDef(("AbyssBoxReverb"++n).asSymbol, {
        var x=In.ar(\in.kr(0),n).asArray;
        var on=\on.kr(1,0.05).clip(0,1), clip=\clip.kr(1,0.02).clip(0,1);
        var mix=\mix.kr(0.3,0.03).clip(0,1)*on, dryG=((1-mix)*2).min(1), wetG=(mix*2).min(1);
        var wet=AbyssReverb.ar(Mix(x),\size.kr(0.6,0.05).clip(0,1),\tone.kr(0.55,0.05).clip(0,1),\mod.kr(0.3,0.05).clip(0,1),\shimmer.kr(0,0.05).clip(0,1));
        var y=n.collect { |ch|
            var w=if(n==1,{wet[0]+wet[1]},{wet[ch%2]});   // (one speaker: their mean, after the half below)
            (x[ch]*dryG)+(w*wetG*0.5)   // (as the delays: a centred voice is at half level on each of two speakers)
        };
        y=y+((softClip.(y)-y)*clip);
        Out.ar(\out.kr(0),y);
    }).oceanodeShare(true).writeDefFile(dir);
};
"AbyssBox compiled (OceanodeAbyss)".postln;
)
