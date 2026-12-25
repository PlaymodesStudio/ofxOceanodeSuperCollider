#include "SC_PlugIn.h"
#include "CoreDSP.h"
static InterfaceTable* ft;
static inline float get(Unit* unit,int p,int i) {return INRATE(p)==calc_FullRate?IN(p)[i]:IN0(p);}
struct CompensatedSVF:Unit {SVFState filter;};
static void SVF_next(CompensatedSVF* unit,int n) {
 for(int i=0;i<n;++i) OUT(0)[i]=unit->filter.tick(get(unit,0,i),get(unit,1,i),get(unit,2,i),int(get(unit,3,i)),SAMPLERATE);
}
static void CompensatedSVF_Ctor(CompensatedSVF* unit) {new(&unit->filter)SVFState();SETCALC(SVF_next);OUT0(0)=0;}
struct FilteredFeedbackDelay:Unit {float* buffer;int size,pos;float filtered;SVFState filter;};
static void Delay_next(FilteredFeedbackDelay* unit,int n) {
 if(!unit->buffer){ClearUnitOutputs(unit,n);return;}
 for(int i=0;i<n;++i) {
  float x=get(unit,0,i);
  // Feedback is the prior filtered sample: no scsynth block delay.
  unit->buffer[unit->pos]=x+get(unit,2,i)*unit->filtered;
  float delay=std::clamp(get(unit,1,i)*float(SAMPLERATE*.001),1.f,float(unit->size-4));
  int k=int(delay);float f=delay-k;
  auto tap=[&](int d){return unit->buffer[(unit->pos-d+unit->size)%unit->size];};
  float y=coreCubic(f,tap(std::max(0,k-1)),tap(k),tap(k+1),tap(k+2));
  unit->filtered=unit->filter.tick(y,get(unit,3,i),get(unit,4,i),int(get(unit,5,i)),SAMPLERATE);
  OUT(0)[i]=coreFade(x,y,get(unit,6,i));
  unit->pos=(unit->pos+1)%unit->size;
 }
}
static void FilteredFeedbackDelay_Ctor(FilteredFeedbackDelay* unit) {
 unit->size=int(SAMPLERATE*2)+8;unit->pos=0;unit->filtered=0;new(&unit->filter)SVFState();
 unit->buffer=(float*)RTAlloc(unit->mWorld,unit->size*sizeof(float));
 if(unit->buffer)std::fill(unit->buffer,unit->buffer+unit->size,0.f);
 SETCALC(Delay_next);OUT0(0)=0;
}
static void FilteredFeedbackDelay_Dtor(FilteredFeedbackDelay* unit) {if(unit->buffer)RTFree(unit->mWorld,unit->buffer);}
struct EventADSRKernel:Unit {float env,peak,target,residual,prev;int stage;};
static void Env_next(EventADSRKernel* unit,int n) {
 for(int i=0;i<n;++i) {
  float trig=get(unit,0,i),gate=get(unit,1,i),sus=std::clamp(get(unit,4,i),0.f,1.f);
  if(trig>0&&unit->prev<=0) {
   unit->peak=std::max(unit->env,get(unit,6,i));unit->target=unit->peak*sus;
   unit->residual=unit->peak-unit->target;unit->stage=unit->env>get(unit,6,i)?1:3;
  }
  unit->prev=trig;
  if(gate<=0)unit->stage=0;
  if(unit->stage==0)unit->env=(unit->env+1e-12f)*std::max(0.f,1.f-(1000.f/(get(unit,5,i)*float(SAMPLERATE))));
  if(unit->stage==1) {unit->residual=(unit->residual+1e-12f)*std::max(0.f,1.f-(1000.f/(get(unit,3,i)*float(SAMPLERATE))));unit->env=unit->target+unit->residual;}
  if(unit->stage==3) {unit->env+=(1000.f/(get(unit,2,i)*float(SAMPLERATE)))*unit->peak;if(unit->env>unit->peak){unit->env=unit->peak;unit->stage=1;}}
  OUT(0)[i]=unit->env;
 }
}
static void EventADSRKernel_Ctor(EventADSRKernel* unit) {
 unit->env=unit->peak=unit->target=unit->residual=unit->prev=0;unit->stage=0;SETCALC(Env_next);OUT0(0)=0;
}
struct AsymmetricFollower:Unit {float state;};
static void Follow_next(AsymmetricFollower* unit,int n) {
 for(int i=0;i<n;++i) {
  float x=get(unit,0,i),t=get(unit,x>unit->state?1:2,i);
  unit->state+=(x-unit->state)*(.693147182f/std::max(1.f,t*float(SAMPLERATE)));
  OUT(0)[i]=unit->state;
 }
}
static void AsymmetricFollower_Ctor(AsymmetricFollower* unit) {unit->state=0;SETCALC(Follow_next);OUT0(0)=0;}
// Unsigned arithmetic makes the 32-bit recurrence wrap explicitly on both CPUs.
struct CongruentialRandomKernel:Unit {uint32_t state;float previous,resetPrevious,seedPrevious,value;};
static uint32_t randomSeed(float x) {return uint32_t(int32_t(std::clamp(x,-2147483520.f,2147483520.f)));}
static void Random_next(CongruentialRandomKernel* unit,int n) {
 for(int i=0;i<n;++i) {
  float clock=get(unit,0,i),reset=get(unit,2,i),seed=get(unit,1,i);int mode=int(get(unit,3,i));
  if(mode==2 || seed!=unit->seedPrevious || (reset>0 && unit->resetPrevious<=0))unit->state=randomSeed(seed);
  if(mode!=0 || (clock>0 && unit->previous<=0)) {
   unit->state=unit->state*uint32_t(1103515245)+uint32_t(12345);
   int64_t signedValue=unit->state<0x80000000u?int64_t(unit->state):int64_t(unit->state)-0x100000000LL;
   unit->value=float(signedValue)*4.65670003e-10f;
  }
  unit->previous=clock;unit->resetPrevious=reset;unit->seedPrevious=seed;OUT(0)[i]=unit->value;
 }
}
static void CongruentialRandomKernel_Ctor(CongruentialRandomKernel* unit) {
 unit->state=randomSeed(IN0(1));unit->seedPrevious=IN0(1);unit->previous=unit->resetPrevious=unit->value=0;
 SETCALC(Random_next);OUT0(0)=0;
}
// ZdfSVF: linear trapezoidal (zero-delay feedback) state variable filter, Simper's form.
// in, freq Hz, q, type 0 LP / 1 BP (0 dB at freq) / 2 HP / 3 notch. Every input may be audio rate.
// Its state is the two integrators' charge, so it stays bounded when freq and q move at any
// speed (a direct-form biquad does not). tan() is recomputed only when freq changes.
struct ZdfSVF:Unit {double ic1,ic2,lastHz,g;};
static void ZdfSVF_next(ZdfSVF* unit,int n) {
 float* out=OUT(0); const double sr=SAMPLERATE; const int type=std::clamp(int(IN0(3)),0,3);
 double ic1=unit->ic1,ic2=unit->ic2,g=unit->g,lastHz=unit->lastHz;
 for(int i=0;i<n;++i) {
  const double x=get(unit,0,i);
  const double hz=std::clamp(double(get(unit,1,i)),5.0,sr*.49);
  if(hz!=lastHz) {lastHz=hz; g=std::tan(3.141592653589793*hz/sr);}
  const double k=1.0/std::clamp(double(get(unit,2,i)),0.05,500.0);
  const double a1=1.0/(1.0+g*(g+k)),a2=g*a1,a3=g*a2;
  const double v3=x-ic2, v1=a1*ic1+a2*v3, v2=ic2+a2*ic1+a3*v3;
  ic1=2.0*v1-ic1; ic2=2.0*v2-ic2;
  out[i]=float(type==0?v2:type==1?k*v1:type==2?x-k*v1-v2:x-k*v1);
 }
 if(!std::isfinite(ic1)||!std::isfinite(ic2)) ic1=ic2=0;
 unit->ic1=ic1;unit->ic2=ic2;unit->g=g;unit->lastHz=lastHz;
}
static void ZdfSVF_Ctor(ZdfSVF* unit) {unit->ic1=unit->ic2=0;unit->lastHz=-1;unit->g=0;SETCALC(ZdfSVF_next);ZdfSVF_next(unit,1);unit->ic1=unit->ic2=0;}
// RegisterNoise: Reaktor's Noise module, a 32-bit shift register b[n] = b[n-19] ^ b[n-27] ^ b[n-32],
// out +1 for a set bit, -1 for a clear one. Its state is a function of a POSITION in samples:
// state(n) = M^n state(0), M the one-step matrix over GF(2), state(0) = the register Reaktor starts
// from (wnoise_cascade.ens rendered from its start: tools/sandglassdust/extras/README.md). A state
// holds the next 32 bits b[n..n+31], b[n] in the top bit. Jumps use the precomputed M^(2^k) and
// M^-(2^k): at most 62 matrix-vector products, never a loop over n.
// Inputs: position, fine, scale -> p = (position + fine) x scale samples (summed in double, so
// position can carry the coarse part and fine the rest); resync: on a rising edge jump to round(p);
// check: on a rising edge jump only if |p - the current position| > tolerance (samples).
static const uint32_t kRegisterStart=0x4154ABEBu;
static uint32_t gRegFwd[62][32],gRegBwd[62][32];
static inline uint32_t regStep(uint32_t s) {return (s<<1)|(((s>>31)^(s>>26)^(s>>18))&1u);}
static inline uint32_t regUnstep(uint32_t s) {return (s>>1)|((((s)^(s>>27)^(s>>19))&1u)<<31);}
static inline uint32_t regApply(const uint32_t* cols,uint32_t s) {
 uint32_t r=0;for(int i=0;s;++i,s>>=1) if(s&1u) r^=cols[i];
 return r;
}
static void regTables() {
 for(int i=0;i<32;++i) {gRegFwd[0][i]=regStep(1u<<i);gRegBwd[0][i]=regUnstep(1u<<i);}
 for(int k=1;k<62;++k) for(int i=0;i<32;++i) {
  gRegFwd[k][i]=regApply(gRegFwd[k-1],gRegFwd[k-1][i]);
  gRegBwd[k][i]=regApply(gRegBwd[k-1],gRegBwd[k-1][i]);
 }
}
static uint32_t regStateAt(int64_t n) {
 uint32_t s=kRegisterStart;
 uint64_t m=n<0?uint64_t(-n):uint64_t(n);
 for(int k=0;m&&k<62;++k,m>>=1) if(m&1u) s=regApply(n<0?gRegBwd[k]:gRegFwd[k],s);
 return s;
}
struct RegisterNoise:Unit {uint32_t state;int64_t count;float prevResync,prevCheck;};
static inline double regPosition(Unit* unit,int i) {return (double(get(unit,0,i))+double(get(unit,1,i)))*double(get(unit,2,i));}
static inline int64_t regRound(double p) {return int64_t(std::llround(std::clamp(p,-4.0e18,4.0e18)));}
static void RegisterNoise_next(RegisterNoise* unit,int n) {
 float* out=OUT(0);uint32_t s=unit->state;int64_t count=unit->count;
 for(int i=0;i<n;++i) {
  const float resync=get(unit,3,i),check=get(unit,4,i);
  const bool r=resync>0.f&&unit->prevResync<=0.f,c=check>0.f&&unit->prevCheck<=0.f;
  unit->prevResync=resync;unit->prevCheck=check;
  if(r||c) {
   const double p=regPosition(unit,i);
   if(std::isfinite(p)&&(r||std::abs(p-double(count))>double(get(unit,5,i)))) {count=regRound(p);s=regStateAt(count);}
  }
  out[i]=(s&0x80000000u)?1.f:-1.f;
  s=regStep(s);++count;
 }
 unit->state=s;unit->count=count;
}
static void RegisterNoise_Ctor(RegisterNoise* unit) {
 const bool audio=INRATE(0)==calc_FullRate||INRATE(1)==calc_FullRate||INRATE(2)==calc_FullRate;
 const double p=audio?0.0:(double(IN0(0))+double(IN0(1)))*double(IN0(2));
 unit->count=std::isfinite(p)?regRound(p):0;unit->state=regStateAt(unit->count);
 unit->prevResync=unit->prevCheck=0.f;
 SETCALC(RegisterNoise_next);OUT0(0)=(unit->state&0x80000000u)?1.f:-1.f;
}
PluginLoad(OceanodePrimitives) {
 ft=inTable;
 regTables();
 DefineSimpleUnit(RegisterNoise);
 DefineSimpleUnit(CompensatedSVF);
 DefineSimpleUnit(ZdfSVF);
 DefineSimpleUnit(AsymmetricFollower);
 DefineSimpleUnit(CongruentialRandomKernel);
 DefineDtorUnit(FilteredFeedbackDelay);
 DefineSimpleUnit(EventADSRKernel);
}
