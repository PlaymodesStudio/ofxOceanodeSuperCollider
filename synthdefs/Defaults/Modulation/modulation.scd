// modulation.scd — small modulation SynthDefs, N voices wide (N = 1..32;
// more voices: several copies, each \voffset voices in),
// shared by the nodes that build their modulation out of synths (PolyComb
// first). Every one reads and writes buses, so a node creates only what it
// uses and routes it with ModRoute.
//
//   ModGate<N>    the gates: Oceanode values (\gate, N) + audio-rate gates
//                 (\gate_ar mapped, \gate_sel 1), or always on (\drone 1)
//                 -> \out (audio, N): each gate's level (held from its rising
//                 edge). Per note: the velocity (x that level) -> \vel
//                 (control, N), a random -1..1 -> \rnd.
//   ModLfo<N>     a morph LFO per voice (PolyComb's: round / skew / width /
//                 pow / bipow / sample & hold), or smooth value noise (\noise 1) -> \out (control, N), 0..1.
//                 Per-voice phase offsets (\phoff) come from the node.
//   ModEnv<N>     an ADSR per voice (a tension curve per segment), gated by
//                 \gate (an audio bus, N: ModGate's or the node's voices; read
//                 with InFeedback, so in any order) -> \out (control, N).
//   ModEnvAr<N>   the same, also at audio rate on \aout (for a VCA).
//   ModFan<N>     \src (one control channel) copied to the N channels at \out (an LFO run as one voice)
//   ModRoute<N>   one route of a modulation matrix: \src (control bus, N)
//                 (\decor 1: hashed with \salt, each route its own random)
//                 (* 2 - 1 with \bipolar 1, - 1 with \bipolar 2: Down) * \amount * \scale, added into
//                 \out (control bus, N). A target bus with no route left is
//                 zeroed by the node.
(
var root, dir, valueNoise2;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = root +/+ "Modulation";
File.mkdir(root); File.mkdir(dir);

// Smooth 2D value noise 0..1: x an
// ever-rising counter (the LFO's rate), y a fixed seed per voice (index x
// Noise Scale: how different neighbouring voices are). The hash wraps every
// 4096 cells. The node's C++ preview runs the same algorithm.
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

// One shared transport clock per modulation module; sources and AdditiveBox
// partial lanes read the same anchored beat, run state and discontinuity ID.
// Keep the original three-channel contract for apps built before loop epochs.
SynthDef(\ModTransportClock, {
    var beat=\anchorPos.kr(0)+Sweep.kr(Changed.kr(\anchorId.kr(0)),\bpm.kr(120)/60*\run.kr(0));
    ReplaceOut.kr(\out.kr(0),[beat,\run.kr(0),\anchorHard.kr(0)]);
}).oceanodeShare(true).writeDefFile(dir);
SynthDef(\ModTransportClockV2, {
    var elapsed=Sweep.kr(Changed.kr(\anchorId.kr(0)),\bpm.kr(120)/60*\run.kr(0));
    var beat=\anchorPos.kr(0)+elapsed,randomBeat=\anchorRandomPos.kr(0)+elapsed;
    ReplaceOut.kr(\out.kr(0),[beat,\run.kr(0),\anchorHard.kr(0),randomBeat]);
}).oceanodeShare(true).writeDefFile(dir);

(1..32).do { |n|
    var kv = { |name, def| NamedControl.kr(name, def ! n) };

    // the gates are levels: a gate rising to 0.2 plays a note at 0.2. \out
    // carries each gate's level (held from its rising edge until it closes;
    // 1 while droning), \vel the note's velocity = that level x Velocity
    // (Oceanode values, or audio: \vel_ar with \vel_sel 1)
    SynthDef(("ModGate" ++ n).asSymbol, {
        // a cable replaces the Oceanode values (a value left at 1 would hold the gate open)
        var gateK = kv.(\gate, 0) * (1 - \gate_sel.kr(0)), gateA = \gate_ar.ar(0 ! n) * \gate_sel.kr(0);
        var drone = K2A.ar(\drone.kr(0) > 0.5);
        var gate = (((K2A.ar(gateK) + gateA) > 0) + drone) > 0;
        var trig = (HPZ1.ar(gate) > 0) + Impulse.ar(0);
        // the level: a cable's exactly at its edge; Oceanode values held at control
        // rate (their audio ramp would be caught at its start)
        var level = Select.ar(drone, [Latch.ar(gateA, trig).max(K2A.ar(Gate.kr(gateK, gateK > 0))).max(0), DC.ar(1)]);
        // the velocity: a cable's at the edge, Oceanode values a block after it (settled)
        var velocity = Select.ar(\vel_sel.kr(0) > 0.5, [
            Latch.ar(K2A.ar(kv.(\velocity, 1)), DelayN.ar(trig, 0.1, ControlDur.ir * 1.5)),
            Latch.ar(\vel_ar.ar(1 ! n), trig)]);
        Out.ar(\out.kr(0), gate * level);
        Out.kr(\vel.kr(0), A2K.kr(velocity * level));
        Out.kr(\rnd.kr(0), A2K.kr(TRand.ar(-1, 1, trig)));
    }).oceanodeShare(true).writeDefFile(dir);

    SynthDef(("ModLfo" ++ n).asSymbol, {
        var customPow = { |value, powAmt|
            var k1 = 2 * powAmt * 0.99999;
            var k2 = k1 / ((powAmt.neg * 0.999999) + 1);
            var k3 = (k2 * value.abs) + 1;
            value * (k2 + 1) / k3.max(1.0e-6)
        };
        var reflect = { |v| v + ((v < 0) * v.neg) + ((v > 1) * (1 - v)) };
        var mode = \trigmode.kr(0), gate = A2K.kr(InFeedback.ar(\gate.kr(0), n)) > 0;
        var gateRise = (HPZ1.kr(gate) > 0) * (mode > 0);
        var manualReset = Changed.kr(\reset.kr(0));
        var sourceSeed=Select.kr(\seed.kr(0)>0,[TRand.kr(1,8192,manualReset+Impulse.kr(0)),\seed.kr(0)]);
        var elapsed = Sweep.kr(gateRise + manualReset,Select.kr(\transport.kr(0)>0,[1,In.kr(\transportbus.kr(0)+1)]));
        var restartSec = \restartsec.kr(0);
        var periodic = (HPZ1.kr((elapsed / restartSec.max(0.001)).floor) > 0) * (restartSec > 0) * (mode > 0) * gate;
        var reset = manualReset + gateRise + periodic;
        var freq = kv.(\freq, 1), detune = kv.(\freqdetune, 0);
        var spread = n.collect { |i| TRand.kr(0, 1, reset.asArray.wrapAt(i) + Impulse.kr(0)) };
        var freeSweep = Sweep.kr(reset, freq + (spread * detune));
        var clock=In.kr(\transportbus.kr(0),4), linked=\transport.kr(0);
        var absolute=clock[0]*kv.(\cpb,1);
        var origin=Latch.kr(absolute.ceil,reset+(Changed.kr(clock[2])*clock[1])+Impulse.kr(0));
        var locked=Select.kr(mode>0,[absolute,(absolute-origin).max(0)]);
        var sweep=Select.kr(linked>0,[freeSweep,locked]);
        var randomSweep=Select.kr((linked>0)*(mode<0.5)*(\repeatloop.kr(1)<0.5),[sweep,clock[3]*kv.(\cpb,1)]);
        var phoff = kv.(\phoff, 0);
        // Hold: stopped at the start, each voice at its offset (an indexer)
        var rawPhase = (sweep * (1 - \hold.kr(0))) + \initphase.kr(0) + phoff;
        var ph = Select.kr(mode > 1.5,[rawPhase.wrap(0,1),rawPhase.clip(0,0.999999)]).pow(\phasepower.kr(1).max(0.001));
        var pw = kv.(\pw, 0.5).clip(0.001, 1), skew = kv.(\skew, 0), round = kv.(\round, 0.5);
        var midpoint, leftMax, rightMin, centered, left, narrowed, wLo, wHi, widened;
        var threshold, lo, hi, w, tri, cosRaw, cosMapped, upper, shape, noise, sh, held, out;
        // width (PolyComb's applyPulseWidth)
        midpoint = LinLin.kr(skew, -1, 1, 1, 0).clip(0, 1);
        leftMax = LinLin.kr(1 - pw, 0, 0.5, 0, midpoint).clip(0, 1);
        rightMin = LinLin.kr(pw, 0.5, 1, midpoint, 1).clip(0, 1);
        centered = LinLin.kr(ph, (0.5 - pw).clip(0, 1), (0.5 + pw).clip(0, 1), 0, 1).clip(0, 1);
        left = LinLin.kr(ph, 0, (pw * 2).max(1.0e-7).min(1), 0, 1).clip(0, 1);
        narrowed = Select.kr(\centered.kr(1) > 0.5, [left, centered]);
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
        noise = valueNoise2.(Select.kr(mode>1.5,[randomSweep,randomSweep.clip(0,0.999999)]) + \initphase.kr(0), ((0 .. (n - 1)) + \voffset.kr(0)) * \nscale.kr(1), sourceSeed);
        shape = Select.kr(\noise.kr(0) > 0.5, [shape, noise]);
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
        Out.kr(\out.kr(0), Sanitize.kr(out) * Select.kr(mode > 0,[1,gate]));
    }).oceanodeShare(true).writeDefFile(dir);

    [false, true].do { |audio|
        SynthDef(("ModEnv" ++ if(audio, "Ar", "") ++ n).asSymbol, {
            // InFeedback: right in any order (the gates written before this
            // synth, this block, or after it, the last block)
            var gate = InFeedback.ar(\gate.kr(0), n) > 0;
            // velocity tracking: \veltrack 0 (the same every note) .. 1 (scaled by
            // the note's velocity, \velbus: control, n)
            var vt = \veltrack.kr(0).clip(0, 1);
            var vel = In.kr(\velbus.kr(0), n);   // held per note by the gates
            var atk = kv.(\atk,0.01).asArray, dec = kv.(\dec,0.3).asArray;
            var sus = kv.(\sus,0.8).asArray, rel = kv.(\rel,1).asArray;
            var delay = kv.(\delay,0).asArray, hold = kv.(\hold,0).asArray;
            var curves = [kv.(\cA,-4),kv.(\cD,-4),kv.(\cR,-4)].collect(_.asArray);
            var rate = if(audio, \ar, \kr), env, gk;
            if(audio.not) {
                // Control rate: one gate value per block that loses no edge,
                // read at the block's last sample (Amplitude 0 0: that sample;
                // ModGate's gates rise one sample into a block). A note that
                // rose and closed within the block still opens the gate for
                // that block; a note that closed and rose again while the
                // gate was open closes it for one block (a restart).
                var level = Amplitude.kr(gate, 0, 0).asArray;
                var rise = Changed.kr(Amplitude.kr(PulseCount.ar(gate), 0, 0)).asArray;
                var fb = LocalIn.kr(2 * n), prev = fb[0 .. (n - 1)], pending = fb[n ..];
                var restart = rise * prev;
                gk = ((pending + (((level + rise) > 0) * (1 - restart))) > 0);
                LocalOut.kr(gk ++ restart);
            } {
                gk = gate.asArray;
                vel = K2A.ar(vel);
            };
            env = n.collect { |i|
                // EnvGen latches a segment's target. Two shared-clock ADSRs
                // span the sustain range; their live blend follows snapshot
                // Sustain changes even on held notes, without retriggering.
                var low = EnvGen.perform(rate, Env.adsr(atk[i].max(0.001),dec[i].max(0.001),0,rel[i].max(0.001),1,
                    curves.collect { |c| c[i].clip(-12,12) }),gk[i]);
                var high = EnvGen.perform(rate, Env.adsr(atk[i].max(0.001),dec[i].max(0.001),1,rel[i].max(0.001),1,
                    curves.collect { |c| c[i].clip(-12,12) }),gk[i]);
                var legacy = low + ((high - low) * sus[i].clip(0,1));
                var heldEnv = { |level| EnvGen.perform(rate,
                    Env([0,0,1,1,level,0],
                        [delay[i].max(0),atk[i].max(0.001),hold[i].max(0),dec[i].max(0.001),rel[i].max(0.001)],
                        [0,curves[0][i].clip(-12,12),0,curves[1][i].clip(-12,12),curves[2][i].clip(-12,12)],4),gk[i]) };
                var heldLow = heldEnv.(0), heldHigh = heldEnv.(1);
                var held = heldLow + ((heldHigh-heldLow)*sus[i].clip(0,1));
                // Preserve the established ADSR signal exactly for older sounds.
                Select.perform(rate,(delay[i]+hold[i])>0,[legacy,held])
            } * (1-vt+(vt*vel));
            if(audio) { Out.kr(\out.kr(0), A2K.kr(env)); Out.ar(\aout.kr(0), env) } { Out.kr(\out.kr(0), env) };
        }).oceanodeShare(true).writeDefFile(dir);
    };

    // ModFan<N>: one LFO voice (an LFO run at N 1: "One value") on all N channels of its bus, right after it
    SynthDef(("ModFan" ++ n).asSymbol, {
        ReplaceOut.kr(\out.kr(0), In.kr(\src.kr(0), 1) ! n);
    }).oceanodeShare(true).writeDefFile(dir);

    SynthDef(("ModRoute" ++ n).asSymbol, {
        var src = In.kr(\src.kr(0), n);
        // \decor 1 (the Random source): this route's own value per note, a hash
        // of the note's draw salted by \salt (the node's C++ does the same)
        src = Select.kr(\decor.kr(0) > 0.5, [src, (((src * 91.3458) + \salt.kr(0)).sin * 437.5853).frac * 2 - 1]);
        // \bipolar 0: up from the value (src), 1: around it (2 src - 1), 2: Down (src - 1: the source's top is the value)
        src = Select.kr(\bipolar.kr(0).round.clip(0, 2), [src, (src * 2) - 1, src - 1]);
        Out.kr(\out.kr(0), src * (\amount.kr(0, 0.05) * \scale.kr(1)));
    }).oceanodeShare(true).writeDefFile(dir);
};
"Modulation SynthDefs written to ".post; dir.postln;
)
