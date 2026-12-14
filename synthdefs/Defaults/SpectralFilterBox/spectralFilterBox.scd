// spectralFilterBox.scd — SynthDefs for the SC Spectral Filter Box node
// (src/nodes/boxSynths/spectralFilterBox/scSpectralFilterBox.*).
//
// A spectral filter drawn by a vector: per channel FFT -> PV_MaskFilter ->
// IFFT (sine windows, 50% overlap: unity gain), the dry signal delayed to line
// up with the wet. PV_MaskFilter is a custom UGen (ugens/OceanodeSpectral):
// its .scx and PV_MaskFilter.sc must be installed in the extensions to
// compile these and in the server's plugins to run them.
//
//   SpectralFilterBox_<fft>_<n>   fft = 2048 or 4096, n = channels (1..16)
//   SpectralFilterBoxBP_<k>_<n>   the Bandpass mode: no latency. k = 64 or
//                                 128 bands, n = channels (1..16)
//
// Controls:
//   in out                 buses
//   mask[256]              the gains (0..1, above 1 boosts) over log
//                          frequency lowfreq..highfreq: the node resamples and
//                          shapes the incoming vector (any size) to 256 values
//   transpose[n]           semitones: the mask moved up / down, per channel
//   lowfreq highfreq       the mask's frequency span (Hz)
//   wrap                   1: the mask repeats outside the span (scrolls round),
//                          0: its edge values hold
//   attack release hold    per-bin smoothing of the levels (s); hold freezes them
//   gain mix               makeup (linear), dry .. wet
//   lpfcut                 Hz: a 4th-order lowpass on the output (after the
//                          mix), against the high-frequency aliasing a moving
//                          mask leaves. 20000 or above: no filter at all, the
//                          output exactly as before the control existed.
//   Bandpass mode only:
//   gains[n * k]           each channel's band gains (the node reads the shaped
//                          mask at the bands' frequencies and smooths it)
//   reso                   0..1: the bands' Q scaled by 2^(4 reso), 1x (the
//                          flat-summing bank) .. 16x (resonant peaks, dips
//                          between the bands). 0 is the bank exactly as before
//                          the control existed.
//
// Latency: fft - blockSize samples (2048: 45 ms, 4096: 91 ms at 44.1 kHz).
//
// Output: <this folder>/CompiledSynthdefs/SpectralFilterBox/*.scsyndef, to be
// copied to the app's data/Supercollider/Synthdefs/Defaults/SpectralFilterBox/.

(
var d, maxChannels = 16, maskSize = 256, fftSizes = [2048, 4096];
// The output lowpass (lpfcut): two 2-pole Butterworths in series, -6 dB at the
// cutoff, 24 dB per octave. At 20 kHz or above the unfiltered signal is taken.
var outputLpf = { |sig|
    var cut = NamedControl.kr(\lpfcut, 12000, 1/30, fixedLag: true);
    var f = cut.clip(20, SampleRate.ir * 0.45);
    Select.ar(cut >= 20000, [LPF.ar(LPF.ar(sig, f), f), sig])
};
if(thisProcess.nowExecutingPath.notNil) {
    d = thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs";
} {
    d = Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs";
};
File.mkdir(d);
File.mkdir(d +/+ "SpectralFilterBox");

fftSizes.do { |fft|
    (1..maxChannels).do { |n|
        SynthDef(("SpectralFilterBox_" ++ fft ++ "_" ++ n).asSymbol, {
            var lag = { |name, default| NamedControl.kr(name, default, 1/30, fixedLag: true) };
            var mask = lag.(\mask, 1 ! maskSize);
            var transpose = lag.(\transpose, 0 ! n).asArray;   // n = 1: a one-value control is one OutputProxy
            var low = \lowfreq.kr(20), high = \highfreq.kr(20000), wrap = \wrap.kr(1);
            var attack = \attack.kr(0), release = \release.kr(0), hold = \hold.kr(0);
            var gain = lag.(\gain, 1), mix = lag.(\mix, 1);
            var sig = In.ar(\in.kr(0), n).asArray;   // n = 1 too: In.ar(.., 1) is one OutputProxy, not an array
            var dry = DelayN.ar(sig, fft / 44100, (fft - BlockSize.ir) * SampleDur.ir);
            var wet = n.collect { |c|
                var chain = FFT(LocalBuf(fft), sig[c], 0.5, 0);
                chain = PV_MaskFilter(chain, mask, transpose[c], low, high, wrap, attack, release, hold);
                IFFT(chain, 0)
            };
            Out.ar(\out.kr(0), Sanitize.ar(outputLpf.(dry + (((wet * gain) - dry) * mix))));
        }).oceanodeShare(true).writeDefFile(d +/+ "SpectralFilterBox");
    };
};

// ── Bandpass mode: k fixed bands, 10 Hz .. 20 kHz on a log axis, each two
// 2-pole bandpasses in series (4th order: -18 dB two bands away), alternate
// bands inverted so neighbours sum flat. The Q comes from the bands' spacing
// on the bilinear (warped) axis, so the top octave stays as flat as the rest:
// all 1s give unity within about 1.5 dB from 25 Hz to 19 kHz, at 44.1, 48
// or 96 kHz. Resonance (reso, 0..1) narrows every band from that Q by up to
// 16x (2^(4 reso)): the peaks keep their unity gain and the bank stops
// summing flat, each band ringing on its own. At 0 the coefficients are the
// flat bank's, untouched. The node reads its mask at each band's frequency
// (as the FFT mode at each bin) and sends the gains, channel after channel:
//   gains[n * k]   (smoothed over 1/30 s; attack / release / hold by the node)
// The dry signal is not delayed (nothing to line up with).
[64, 128].do { |k|
    (1..maxChannels).do { |n|
        SynthDef(("SpectralFilterBoxBP_" ++ k ++ "_" ++ n).asSymbol, {
            var lag = { |name, default| NamedControl.kr(name, default, 1/30, fixedLag: true) };
            var gains = lag.(\gains, 1 ! (n * k));
            var gain = lag.(\gain, 1), mix = lag.(\mix, 1);
            var reso = lag.(\reso, 0);
            var qScale = 2 ** (4 * reso);   // 1 at reso 0: the bank as it was
            var sig = In.ar(\in.kr(0), n).asArray;   // n = 1 too: In.ar(.., 1) is one OutputProxy, not an array
            var sr = SampleRate.ir, ratio = 2000 ** (1 / k);
            var coefs = k.collect { |b|
                var f = (10 * (2000 ** ((b + 0.5) / k))).min(sr * 0.49);
                var lr = tan(pi * (f * ratio.sqrt).min(sr * 0.499) / sr) / tan(pi * f / ratio.sqrt / sr);
                var w0 = 2pi * f / sr;
                var al = sin(w0) * 1.5 * (lr.sqrt - lr.sqrt.reciprocal) / 2 / qScale;   // alpha = sin(w0) / (2 Q)
                var a0 = al / (1 + al);
                [a0, 0, a0.neg, 2 * cos(w0) / (1 + al), (1 - al).neg / (1 + al)]
            };
            var wet = n.collect { |c|
                k.collect { |b|
                    var cf = coefs[b];
                    var x = SOS.ar(SOS.ar(sig[c], *cf), *cf);
                    x * gains[(c * k) + b] * (if(b.odd, -1, 1))
                }.sum * (1 / 1.056)
            };
            Out.ar(\out.kr(0), Sanitize.ar(outputLpf.(sig + (((wet * gain) - sig) * mix))));
        }).oceanodeShare(true).writeDefFile(d +/+ "SpectralFilterBox");
    };
};
"SpectralFilterBox: % SynthDefs written to %".format(fftSizes.size * maxChannels + (2 * maxChannels), d +/+ "SpectralFilterBox").postln;
)
