#pragma once
#include "Params.h"
#include "DspTypes.h"
#include "AdvancedFx.h"
#include "FxOrder.h"
#include <vector>
namespace rara {
inline double tempo(double bpm)noexcept{return std::isfinite(bpm)&&bpm>=20.&&bpm<=400.?bpm:120.;}
inline double divisionBeats(double div)noexcept{constexpr std::array<double,5> beats{.25,.5,1.,2.,4.};return beats[std::size_t(std::clamp(div,0.,4.))];}
inline double syncedSeconds(double bpm,double div)noexcept{return 60./tempo(bpm)*divisionBeats(div);}
inline constexpr double maxFxTailSeconds=30.;
inline constexpr std::size_t fxMaxRate=96000,delayCapacity=fxMaxRate*8+8,chorusCapacity=fxMaxRate/16+8,reverbCapacity=fxMaxRate/10+8;

struct FilterFrame {double a1=1.,a2=0.,a3=0.,k=1.414,lp=1.,hp=0.,bp=0.,wet=0.;};
class FilterControls {
  double rate_=48000.,smooth_=0.,g_=1.,k_=1.414,wet_=0.,lp_=1.,hp_=0.,bp_=0.;
  double tg_=1.,tk_=1.414,tw_=0.,tl_=1.,th_=0.,tb_=0.;
public:
  void begin(const Params& p)noexcept {
    tg_=std::tan(std::numbers::pi*std::clamp(p[pCutoff],20.,rate_*.45)/rate_);
    tk_=1./std::clamp(p[pResonance],.5,10.);tw_=p[pFilterOn]>=.5?p[pFilterMix]/100.:0.;
    tl_=p[pFilterMode]<.5?1.:0.;th_=p[pFilterMode]>=.5&&p[pFilterMode]<1.5?1.:0.;tb_=p[pFilterMode]>=1.5?1.:0.;
  }
  void reset(double rate,const Params& p)noexcept{rate_=rate;smooth_=1.-std::exp(-1./(rate_*.01));begin(p);g_=tg_;k_=tk_;wet_=tw_;lp_=tl_;hp_=th_;bp_=tb_;}
  FilterFrame next()noexcept {
    if(wet_==0.&&tw_==0.){g_=tg_;k_=tk_;lp_=tl_;hp_=th_;bp_=tb_;return {};}
    wet_+=(tw_-wet_)*smooth_;if(tw_==0.&&wet_<1e-6)wet_=0.;
    g_+=(tg_-g_)*smooth_;k_+=(tk_-k_)*smooth_;lp_+=(tl_-lp_)*smooth_;hp_+=(th_-hp_)*smooth_;bp_+=(tb_-bp_)*smooth_;
    const double a1=1./(1.+g_*(g_+k_));return {a1,g_*a1,g_*g_*a1,k_,lp_,hp_,bp_,wet_};
  }
};
struct TptFilter {
  std::array<double,2> ic1{},ic2{};bool running=false;
  void reset()noexcept{ic1.fill(0.);ic2.fill(0.);running=false;}
  Stereo process(Stereo x,const FilterFrame& c)noexcept{
    if(c.wet==0.){if(running)reset();return x;}running=true;Stereo y;
    for(unsigned ch=0;ch<2;++ch){
      const double in=ch?x.r:x.l,v3=in-ic2[ch],v1=c.a1*ic1[ch]+c.a2*v3,v2=ic2[ch]+c.a2*ic1[ch]+c.a3*v3;
      ic1[ch]=clean(2*v1-ic1[ch]);ic2[ch]=clean(2*v2-ic2[ch]);
      const double hp=in-c.k*v1-v2;const double filtered=c.lp*v2+c.bp*v1+c.hp*hp;
      const double out=clean(in+(filtered-in)*c.wet);if(ch)y.r=out;else y.l=out;
    }return y;
  }
};
// Allocated once on construction, reset is O(1). No callback allocations or buffer clears.
class Ring {
  std::vector<float> data_;std::size_t pos_=0,filled_=0;
public:
  explicit Ring(std::size_t capacity):data_(capacity,0.f){}
  void reset()noexcept{pos_=filled_=0;}
  void push(double x)noexcept{data_[pos_]=float(clean(x));if(++pos_==data_.size())pos_=0;filled_=std::min(data_.size(),filled_+1);}
  double read(double samples)const noexcept {
    samples=std::clamp(samples,1.,double(data_.size()-2));auto older=std::size_t(samples);const double f=samples-older;
    auto get=[&](std::size_t n){if(n>filled_)return 0.;auto index=pos_>=n?pos_-n:pos_+data_.size()-n;return double(data_[index]);};
    auto a=get(older);return a+(get(older+1)-a)*f;
  }
};
class FxRack {
  Ring chorusL_{chorusCapacity},chorusR_{chorusCapacity},delayL_{delayCapacity},delayR_{delayCapacity};
  std::array<Ring,4> reverb_{Ring(reverbCapacity),Ring(reverbCapacity),Ring(reverbCapacity),Ring(reverbCapacity)};
  std::array<double,4> damp_{},revLengths_{},revFeedback_{},revFeedbackTarget_{};
  double rate_=48000.,smooth_=0.,tremPhase_=0.,chorusPhase_=0.,tremWet_=0.,chorusWet_=0.,delayWet_=0.,reverbWet_=0.;
  double tremTarget_=0.,chorusTarget_=0.,delayTarget_=0.,reverbTarget_=0.;
  double tremStep_=0.,chorusStep_=0.,tremDepth_=0.,chorusDepth_=0.,delayTime_=1.,delayTimeTarget_=1.,feedback_=0.,dampPole_=0.;
  double tremStepTarget_=0.,chorusStepTarget_=0.,tremDepthTarget_=0.,chorusDepthTarget_=0.,feedbackTarget_=0.,dampPoleTarget_=0.;
  double silence_=0.;bool chorusRunning_=false,delayRunning_=false,reverbRunning_=false;
  bool enabled_=true,orderSwitching_=false,advancedCut_=false;
  Corrosion corrosion_;Decimator crush_;Radiance radiance_;Pressure pressure_;Expansion expansion_;Ceiling ceiling_;
  FixedDelay<> orderDry_;Params advancedParams_=defaults();FxOrder order_=decodeOrder(0);
  unsigned currentRank_=0,targetRank_=0;double orderWet_=1.;
  void resetAdvanced(const Params& p)noexcept{
    corrosion_.reset(rate_,p);crush_.reset(rate_,p);radiance_.reset(rate_,p);pressure_.reset(rate_,p);expansion_.reset(rate_,p);ceiling_.reset(rate_,p);
  }
  static double advance(double& phase,double step)noexcept{auto previous=phase;phase+=step;if(phase>=1.)phase-=std::floor(phase);return previous;}
  double slew(double& current,double target)const noexcept{current+=(target-current)*smooth_;if(target==0.&&current<1e-6)current=0.;return current;}
  void clearDelay()noexcept{delayL_.reset();delayR_.reset();delayRunning_=false;}
  void clearChorus()noexcept{chorusL_.reset();chorusR_.reset();chorusRunning_=false;}
  void clearReverb()noexcept{for(auto& r:reverb_)r.reset();damp_.fill(0.);reverbRunning_=false;}
public:
  FxRack()=default;
  void reset(double rate,const Params& p,double bpm=120.)noexcept{
    enabled_=std::isfinite(rate)&&rate>=8000.&&rate<=fxMaxRate;rate_=enabled_?rate:48000.;
    smooth_=1.-std::exp(-1./(rate_*.01));tremPhase_=chorusPhase_=0.;silence_=0.;
    clearChorus();clearDelay();clearReverb();begin(p,bpm);
    resetAdvanced(p);orderDry_.reset();currentRank_=targetRank_=unsigned(p[pFxOrder]);order_=decodeOrder(currentRank_);orderWet_=1.;orderSwitching_=false;advancedCut_=false;
    tremWet_=tremTarget_;chorusWet_=chorusTarget_;delayWet_=delayTarget_;reverbWet_=reverbTarget_;delayTime_=delayTimeTarget_;tremStep_=tremStepTarget_;chorusStep_=chorusStepTarget_;tremDepth_=tremDepthTarget_;chorusDepth_=chorusDepthTarget_;feedback_=feedbackTarget_;dampPole_=dampPoleTarget_;revFeedback_=revFeedbackTarget_;
  }
  void begin(const Params& p,double bpm)noexcept{
    advancedParams_=p;targetRank_=unsigned(p[pFxOrder]);if(targetRank_!=currentRank_)orderSwitching_=true;
    corrosion_.begin(p);crush_.begin(rate_,p);radiance_.begin(rate_,p);pressure_.begin(rate_,p);expansion_.begin(rate_,p);ceiling_.begin(rate_,p);
    tremTarget_=p[pTremOn]>=.5?p[pTremMix]/100.:0.;chorusTarget_=p[pChorusOn]>=.5?p[pChorusMix]/100.:0.;
    delayTarget_=p[pDelayOn]>=.5?p[pDelayMix]/100.:0.;reverbTarget_=p[pReverbOn]>=.5?p[pReverbMix]/100.:0.;
    tremStepTarget_=(p[pTremSync]>=.5?1./syncedSeconds(bpm,p[pTremDivision]):p[pTremRate])/rate_;
    chorusStepTarget_=p[pChorusRate]/rate_;tremDepthTarget_=p[pTremDepth]/100.;chorusDepthTarget_=p[pChorusDepth]*rate_/1000.;
    delayTimeTarget_=std::clamp((p[pDelaySync]>=.5?syncedSeconds(bpm,p[pDelayDivision]):p[pDelayTime]/1000.)*rate_,1.,std::min(double(delayCapacity-2),rate_*8.));
    feedbackTarget_=p[pDelayFeedback]/100.;
    constexpr std::array<double,4> seconds{.0297,.0371,.0411,.0437};
    for(std::size_t i=0;i<4;++i){revLengths_[i]=std::clamp(std::round(seconds[i]*rate_),1.,double(reverbCapacity-2));revFeedbackTarget_[i]=std::min(.999,std::pow(10.,-3.*seconds[i]/p[pReverbDecay]));}
    const double cutoff=std::min(rate_*.45,20000.*std::exp2(-p[pReverbDamp]*.065));dampPoleTarget_=std::exp(-2.*std::numbers::pi*cutoff/rate_);
  }
  double delaySamples()const noexcept{return delayTimeTarget_;}
  unsigned activeOrder()const noexcept{return currentRank_;}
  double limiterGain()const noexcept{return ceiling_.gain();}
  std::array<double,3> pressureGains()const noexcept{return pressure_.gains();}
  Stereo process(Stereo input)noexcept{
    const auto delayedDry=orderDry_.process(input,corrosionLatency);
    if(!enabled_)return delayedDry; // fixed host latency even for unsupported DSP rates
    const auto increment=1./std::max(1.,rate_*.005);
    if(orderSwitching_){orderWet_=std::max(0.,orderWet_-increment);if(orderWet_==0.){currentRank_=targetRank_;order_=decodeOrder(currentRank_);orderSwitching_=false;}}
    else orderWet_=std::min(1.,orderWet_+increment);
    if(std::max(std::abs(input.l),std::abs(input.r))>1e-9)silence_=0.;else silence_=std::min(silence_+1.,rate_*maxFxTailSeconds+1.);
    const double tailGain=std::clamp((rate_*maxFxTailSeconds-silence_)/rate_,0.,1.);
    const bool cutoff=tailGain==0.;
    if(cutoff&&!advancedCut_){resetAdvanced(advancedParams_);advancedCut_=true;}
    else if(!cutoff)advancedCut_=false;
    slew(tremStep_,tremStepTarget_);slew(chorusStep_,chorusStepTarget_);slew(tremDepth_,tremDepthTarget_);slew(chorusDepth_,chorusDepthTarget_);slew(feedback_,feedbackTarget_);slew(dampPole_,dampPoleTarget_);
    const double tp=advance(tremPhase_,tremStep_),cp=advance(chorusPhase_,chorusStep_);
    for(auto module:order_){switch(module){
      case FxModule::tremolo:{
      if(slew(tremWet_,tremTarget_)>0.){
        double m=1.-tremDepth_*(.5+.5*std::sin(tp*2.*std::numbers::pi));input.l*=1.-tremWet_*(1.-m);input.r*=1.-tremWet_*(1.-m);
      }
        break;}
      case FxModule::chorus:{
      slew(chorusWet_,chorusTarget_);
      if(!cutoff&&(chorusWet_>0.||chorusTarget_>0.)){
        chorusRunning_=true;const auto base=rate_*.014;
        Stereo wet{chorusL_.read(base+chorusDepth_*.5*(1.+std::sin(cp*2.*std::numbers::pi))),chorusR_.read(base+chorusDepth_*.5*(1.+std::sin((cp+.25)*2.*std::numbers::pi)))};
        chorusL_.push(input.l);chorusR_.push(input.r);input=blend(input,wet,chorusWet_*tailGain);
      }else if(chorusRunning_)clearChorus();
        break;}
      case FxModule::delay:{
      slew(delayWet_,delayTarget_);delayTime_+=(delayTimeTarget_-delayTime_)*smooth_;
      if(!cutoff&&(delayWet_>0.||delayTarget_>0.)){
        delayRunning_=true;Stereo wet{delayL_.read(delayTime_),delayR_.read(delayTime_)};
        delayL_.push(input.l+feedback_*(.85*wet.l+.15*wet.r));delayR_.push(input.r+feedback_*(.85*wet.r+.15*wet.l));
        input=blend(input,wet,delayWet_*tailGain);
      }else if(delayRunning_)clearDelay();
        break;}
      case FxModule::reverb:{
      slew(reverbWet_,reverbTarget_);
      if(!cutoff&&(reverbWet_>0.||reverbTarget_>0.)){
        reverbRunning_=true;std::array<double,4> d{};
        for(unsigned i=0;i<4;++i){slew(revFeedback_[i],revFeedbackTarget_[i]);d[i]=reverb_[i].read(revLengths_[i]);damp_[i]=clean(damp_[i]*dampPole_+d[i]*(1.-dampPole_));}
        const auto a=damp_[0],b=damp_[1],c=damp_[2],e=damp_[3];
        std::array<double,4> matrix{(a+b+c+e)*.5,(a-b+c-e)*.5,(a+b-c-e)*.5,(a-b-c+e)*.5};
        const std::array<double,4> inject{input.l*.5,input.r*.5,input.l*-.5,input.r*-.5};
        for(unsigned i=0;i<4;++i)reverb_[i].push(inject[i]+matrix[i]*revFeedback_[i]);
        Stereo wet{(d[0]-d[2])*.7,(d[1]-d[3])*.7};input=blend(input,wet,reverbWet_*tailGain);
      }else if(reverbRunning_)clearReverb();
        break;}
      case FxModule::corrosion: input=corrosion_.process(input,advancedParams_);break;
      case FxModule::decay: if(!cutoff)input=crush_.process(input);break;
      case FxModule::radiance: if(!cutoff)input=radiance_.process(input);break;
      case FxModule::pressure: if(!cutoff)input=pressure_.process(input);break;
      case FxModule::expansion: if(!cutoff)input=expansion_.process(input);break;
      case FxModule::ceiling:break; // impossible in encoded order; always fixed last
    }}
    input=ceiling_.process(blend(delayedDry,input,orderWet_));
    return {clean(input.l),clean(input.r)};
  }
};
} // namespace rara
