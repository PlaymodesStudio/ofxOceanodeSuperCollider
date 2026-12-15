// Perfect Tuning: the pipe delay that puts the sounding pitch exactly on the
// played note (or whole octaves from it).
// Hand-written; steamPipeBox.eel2 calls perfectTune() once per sample.
//
// The pipe sounds where the phase around its loop is a whole number of turns.
// The original sets the delay to one period of the note, but the loop also holds
// the interpolated delay read, the diffusion allpass and the HP / LP formant
// filters, each with its own phase at that frequency, so the note lands
// elsewhere (and elsewhere again on every key and sample rate).
//   1. Register. Tune / Fine and the allpass decide, as ratios that are the same
//      on every key, where the resonances of delay + allpass + polarity fall.
//      Without the allpass the fundamental is taken; with it (inharmonic), the
//      lowest resonance near an octave of the note. Within three semitones
//      of an octave it goes to that octave, else to the nearest semitone.
//   2. Solve. Every phase in the loop is evaluated at the first partials of the
//      note, and the delay each one needs is averaged, weighted by how long
//      the loop sustains that partial. (The filters shift each partial by a
//      different amount: a high-pass near the note leads its fundamental by a
//      quarter turn and the partials above it hardly at all.)
//   3. Trim. A blown or saturating pipe also locks its partials to a period
//      none of them has alone: cents to tens of cents. The first partials of
//      the sound are compared with references at the note, weighted by their
//      power, and the delay is trimmed slowly until the loudest of them agree.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>

// tools/steampipebox/tuning_test.py builds with 0 to measure the solve alone.
#ifndef PERFECT_TUNING_TRIM_GAIN
#define PERFECT_TUNING_TRIM_GAIN 0.3
#endif
#ifndef WEIGHT
#define WEIGHT std::pow(gain,8)/(keep*keep)
#endif
#ifndef TRIM_BAND
#define TRIM_BAND 16
#endif
#ifndef TRIM_LIMIT
#define TRIM_LIMIT 0.04
#endif

struct PerfectTuner {
    static constexpr double twoPi=6.283185307179586;
    static constexpr int partials=4, solved=5;
    // register cache (recomputed when a knob moves)
    double keyTune=1e9,keyAllpass=1e9,keyGain=-2,keyPolarity=0,keyOn=-1;
    double octave=0,turns=1;
    // solve cache (recomputed every `hold` samples, and when the note jumps)
    double solvedAt=0,factor=1,phase=twoPi;int countdown=0;
    // trim state
    double ref=0,power=0,trim=0;
    double i1[partials]={},q1[partials]={},i2[partials]={},q2[partials]={};

    // Response of the interpolated delay read beyond its whole samples.
    static std::complex<double> interpolator(double frac,double c1,double s1,bool hermite) {
        if(!hermite) return {(1-frac)+frac*c1,-frac*s1};
        const double f=frac,f2=f*f,f3=f2*f;
        const double hm=-.5*f+f2-.5*f3, h0=1-2.5*f2+1.5*f3, h1=.5*f+2*f2-1.5*f3, h2=-.5*f2+.5*f3;
        const double c2=2*c1*c1-1, s2=2*s1*c1;
        return {hm*c1+h0+h1*c1+h2*c2, hm*s1-h1*s1-h2*s2};
    }
    static double onePoleLag(double a,double c1,double s1) {   // of 1 / (1 - (1-a) z^-1)
        return std::atan2((1-a)*s1,1-(1-a)*c1);
    }
    // Unwrapped lag of an ideal allpass (A + g) / (1 + g A), A = a delay of `angle` radians.
    static double allpassLag(double angle,double g) {
        return angle-2*std::atan2(g*std::sin(angle),1+g*std::cos(angle));
    }
    // Which resonance of delay + allpass + polarity goes on the note, and how
    // far from it (in octaves; whole ones, or whole semitones). delayRatio / allpassRatio: lengths in periods of the note.
    void findRegister(double delayRatio,double allpassRatio,double g,bool inverted,bool allpass) {
        double best=1e9;
        for(int mode=1;mode<=(allpass ? 4 : 1);++mode) {
            const double t=inverted ? mode-0.5 : mode;
            double lo=0, hi=t/delayRatio;   // the allpass only adds lag: the root is below hi
            for(int i=0;i<40;++i) {
                const double x=0.5*(lo+hi);
                const double at=x*delayRatio+(allpass ? allpassLag(twoPi*x*allpassRatio,g)/twoPi : 0);
                (at<t ? lo : hi)=x;
            }
            // distance to an octave of the note; a higher resonance has to be clearly closer
            const double oct=std::log2(std::max(1e-9,0.5*(lo+hi))), miss=std::abs(oct-std::round(oct))+0.2*(mode-1);
            if(miss<best) {best=miss;octave=oct;turns=t;}
        }
        // Up to three semitones from an octave is the original's mistuning (its
        // factory sounds carry up to 2.65): that octave. Further away is meant:
        // the sound stays where it is, on the nearest semitone.
        const double semitones=12*octave, nearest=12*std::round(octave);
        octave=std::clamp(std::abs(semitones-nearest)<=3 ? nearest : std::round(semitones),-72.0,72.0)/12;
    }

    // x: the pipe's output (previous sample). w: the note, radians per sample.
    // tuneKnobs / allpassKnobs: semitones of Tune + Fine, no modulation.
    // ap_*: allpass amount 0..1, gain, read delay in samples.
    // hp_a / lp_a: forward-Euler coefficients of the loop's HP and LP.
    double tune(double x,double w,double tuneKnobs,double allpassKnobs,double polarity,double ap_amount,
                double ap_g,double ap_delay,double hp_a,double lp_a,double hermite) {
        const bool cubic=hermite>=0.5, inverted=polarity<0;
        const double g=std::clamp(ap_g,-0.999,0.999);
        if(tuneKnobs!=keyTune || allpassKnobs!=keyAllpass || g!=keyGain || polarity!=keyPolarity || ap_amount!=keyOn) {
            keyTune=tuneKnobs;keyAllpass=allpassKnobs;keyGain=g;keyPolarity=polarity;keyOn=ap_amount;
            findRegister(std::exp2(-tuneKnobs/12),std::exp2(-allpassKnobs/12),g,inverted,ap_amount>=0.5);
            countdown=0;
        }
        if(--countdown<0 || std::abs(w-solvedAt)>0.002*solvedAt) {
            countdown=31;solvedAt=w;
            const bool allpass=ap_amount>0;
            for(double oct=octave;;oct-=1) {
                factor=std::exp2(oct);
                const double low=w*factor;
                if(low>2.5 && oct>-12) continue;
                // delay + allpass alone, the chosen resonance on the note: says how many
                // turns each partial of the note should have
                const double structural=(turns*twoPi-(allpass ? allpassLag(low*ap_delay,g) : 0))/low;
                const double whole=std::floor(ap_delay), half=inverted ? 0.5 : 0;
                double sum=0, weight=0;
                for(int p=0;p<solved;++p) {
                    const double harmonic=(inverted && !allpass) ? 2*p+1 : p+1, wp=harmonic*low;
                    if(wp>2.5) break;
                    const std::complex<double> z=std::polar(1.0,-wp);
                    double lag=0, expected=harmonic*turns, near=1;
                    if(allpass) {
                        const std::complex<double> A=interpolator(ap_delay-whole,z.real(),-z.imag(),cubic)*std::polar(1.0,-wp*whole);
                        const double wrapped=-std::arg((1-ap_amount)+ap_amount*(A+ap_g)/(1.0+ap_g*A));
                        const double ideal=ap_amount*allpassLag(wp*ap_delay,g);
                        lag=wrapped+twoPi*std::round((ideal-wrapped)/twoPi);
                        // an inharmonic pipe: the resonance next to this partial, less weight the further it is
                        const double at=(wp*structural+ideal)/twoPi;
                        expected=std::round(at-half)+half;
                        near=p==0 ? 1 : std::max(0.0,1-std::abs(at-expected)/0.1);
                        if(p==0) expected=turns;
                    }
                    // HP is (1 - z^-1) / (1 - (1-a) z^-1): a lead. LP is a / (1 - (1-a) z^-1).
                    const std::complex<double> filters=(1.0-z)/(1.0-(1-hp_a)*z)*lp_a/(1.0-(1-lp_a)*z);
                    // a partial the loop sustains longer is louder: it counts for more
                    const double gain=std::min(1.0,std::abs(filters)), keep=1-0.98*gain, wgt=near*WEIGHT;
                    sum+=wgt*(expected*twoPi-lag+std::arg(filters))/harmonic;
                    weight+=wgt;
                }
                phase=sum/weight;   // radians of delay at `low`
                if(phase>=3*low || oct<=-12) break;   // the read needs its samples: else an octave lower
            }
        }
        const double low=w*factor;
        // Trim: the first partials against references at the note. I / Q through
        // two one-pole lowpasses; each partial's rotation is how far it runs
        // ahead of its reference.
        ref+=low; if(ref>=twoPi) ref-=twoPi;
        const double k=std::min(0.05,low/TRIM_BAND), c1=std::cos(ref), s1=std::sin(ref);
        power+=k*(x*x-power);
        double cm=c1, sm=s1, weight=0, ahead=0;
        const double c2=inverted ? 2*c1*c1-1 : c1, s2=inverted ? 2*s1*c1 : s1;   // step to the next partial
        for(int p=0;p<partials;++p) {
            const double harmonic=inverted ? 2*p+1 : p+1;
            if(harmonic*low>2.5) break;
            const double pi=i2[p], pq=q2[p], kp=std::min(2*k,k*harmonic);
            i1[p]+=kp*(x*cm-i1[p]); q1[p]+=kp*(x*sm-q1[p]);
            i2[p]+=kp*(i1[p]-i2[p]); q2[p]+=kp*(q1[p]-q2[p]);
            const double m2=i2[p]*i2[p]+q2[p]*q2[p];
            if(m2>1e-14) {
                // radians per sample this partial runs ahead of its reference, as a fraction of its own frequency
                weight+=m2;
                ahead+=std::clamp(q2[p]*(i2[p]-pi)-i2[p]*(q2[p]-pq),-m2*low/8,m2*low/8)/(harmonic*low);
            }
            const double next=cm*c2-sm*s2; sm=sm*c2+cm*s2; cm=next;
        }
        if(2*weight>0.02*power && weight>1e-12) trim=std::clamp(trim+PERFECT_TUNING_TRIM_GAIN*k*turns*ahead/weight,-TRIM_LIMIT*turns,TRIM_LIMIT*turns);
        if(!std::isfinite(trim) || !std::isfinite(power)) {
            trim=power=0;
            for(int p=0;p<partials;++p) i1[p]=q1[p]=i2[p]=q2[p]=0;
        }
        // The read: whole samples plus the fraction whose interpolated phase delay
        // is the rest (both interpolators: delay = f - w^2 f (1-f) (1-2f) / 6 + O(w^4)).
        const double delay=std::max(2.0,(phase+trim*twoPi)/low);
        const double whole=std::floor(delay), r=delay-whole;
        return whole+std::clamp(r+low*low*r*(1-r)*(1-2*r)/6,0.0,1.0);
    }
};
