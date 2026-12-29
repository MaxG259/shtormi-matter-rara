#pragma once
#include "DspTypes.h"
namespace rara {
inline constexpr int corrosionLatency=24;
inline double dbGain(double db)noexcept{return std::pow(10.,db/20.);}
inline double poleAt(double hz,double rate)noexcept{return std::exp(-2.*std::numbers::pi*std::clamp(hz,10.,rate*.45)/rate);}
inline double strength(double ms,double rate)noexcept{return 1.-std::exp(-1./std::max(1.,ms*rate/1000.));}
struct Ramp {
  double v=0.,t=0.;
  void reset()noexcept{v=t;}
  double step(double alpha)noexcept{v+=(t-v)*alpha;return v;}
};
struct Pole {
  Stereo z{};
  Stereo process(Stereo x,double p)noexcept{z={clean(p*z.l+(1.-p)*x.l),clean(p*z.r+(1.-p)*x.r)};return z;}
  void reset()noexcept{z={};}
};
template<unsigned Max=corrosionLatency> class FixedDelay {
  std::array<Stereo,Max+1> data_{};unsigned pos_=0;
public:
  void reset()noexcept{data_.fill({});pos_=0;}
  Stereo process(Stereo x,unsigned n)noexcept{
    data_[pos_]=x;auto y=data_[(pos_+data_.size()-std::min(n,Max))%data_.size()];
    pos_=(pos_+1)%data_.size();return y;
  }
};
// 33-tap symmetric halfband FIR, zero-inserted interpolation and filtered decimation.
// The cascade delay is 16 base-rate samples at 2x and 24 at 4x.
class Halfband33 {
  std::array<double,33> taps_{};std::array<Stereo,66> history_{};unsigned pos_=0;
public:
  Halfband33()noexcept{
    double sum=0.;
    for(int k=0;k<33;++k){const int n=k-16;double h=n==0?.5:(n%2?std::sin(std::numbers::pi*n*.5)/(std::numbers::pi*n):0.);
      taps_[k]=h*(.54-.46*std::cos(2.*std::numbers::pi*k/32.));sum+=taps_[k];}
    for(auto& c:taps_)c/=sum;
  }
  void reset()noexcept{history_.fill({});pos_=0;}
  // Interpolation inserts a zero after every input. Only the centre tap
  // contributes to the even phase. The odd phase uses the full odd taps.
  std::array<Stereo,2> interpolate(Stereo x)noexcept{
    push(scale(x,2.));
    const auto even=scale(history_[pos_+16],taps_[16]);
    push({});
    return {even,output()};
  }
  // The second output is discarded by decimation, but its input must remain.
  Stereo decimate(Stereo a,Stereo b)noexcept{
    push(a);
    const auto y=output();
    push(b);
    return y;
  }
private:
  void push(Stereo x)noexcept{
    // Mirror the small delay line so all tap pairs use contiguous indexing.
    pos_=pos_?pos_-1:32;
    history_[pos_]=history_[pos_+33]=x;
  }
  Stereo output()const noexcept{
    const auto* h=history_.data()+pos_;
    Stereo out=scale(h[16],taps_[16]);
    for(unsigned k=1;k<16;k+=2)out=add(out,scale(add(h[k],h[32-k]),taps_[k]));
    return out;
  }
};
class Corrosion {
  Halfband33 u1_,d1_,u2_,d2_;FixedDelay<> dry_,align_;Pole bands_;
  Ramp midDrive_,sideDrive_,midTone_,sideTone_,midMix_,sideMix_,low_,high_,comp_,pole_,wet_;
  double rate_=48000.,alpha_=0.,transition_=1.;int mode_=0,targetMode_=0;
  bool switching_=false;unsigned hold_=0;
  void clearWet()noexcept{u1_.reset();u2_.reset();d1_.reset();d2_.reset();align_.reset();bands_.reset();}
  static double saturate(double x,double drive,double comp)noexcept{
    const double g=std::max(1.,drive);
    const double mix=1.-1./g;const double y=x+(std::tanh(x*g)-x)*mix;
    const auto makeup=1.-comp*(1.-1./(1.+(g-1.)*mix));return clean(y*makeup);
  }
  Stereo nonlinear(Stereo x)noexcept{
    Stereo ms{.5*(x.l+x.r),.5*(x.l-x.r)};
    auto lo=bands_.process(ms,pole_.v);Stereo hi{ms.l-lo.l,ms.r-lo.r};
    auto channel=[&](double l,double h,double base,double tone,double mix){
      auto w=saturate(l,base*low_.v,comp_.v)*(1.-std::max(0.,tone))+
             saturate(h,base*high_.v,comp_.v)*(1.+std::min(0.,tone));
      return l+h+(w-l-h)*mix;
    };
    double m=channel(lo.l,hi.l,midDrive_.v,midTone_.v,midMix_.v),s=channel(lo.r,hi.r,sideDrive_.v,sideTone_.v,sideMix_.v);
    return {clean(m+s),clean(m-s)};
  }
  Stereo oversample2(Stereo x)noexcept{
    auto [a,b]=u2_.interpolate(x);
    const auto first=nonlinear(a);
    return d2_.decimate(first,nonlinear(b));
  }
  Stereo processWet(Stereo x)noexcept{
    if(mode_==0)return align_.process(nonlinear(x),24);
    auto [a,b]=u1_.interpolate(x);
    // Keep stateful processing in strict time order.
    if(mode_==1){
      const auto first=nonlinear(a);
      return align_.process(d1_.decimate(first,nonlinear(b)),8);
    }
    const auto first=oversample2(a);
    return d1_.decimate(first,oversample2(b));
  }
  void targets(const Params& p)noexcept{
    midDrive_.t=dbGain(p[pCorrMidDrive]);sideDrive_.t=dbGain(p[pCorrSideDrive]);
    midTone_.t=p[pCorrMidTone]/100.;sideTone_.t=p[pCorrSideTone]/100.;midMix_.t=p[pCorrMidMix]/100.;sideMix_.t=p[pCorrSideMix]/100.;
    low_.t=dbGain(p[pCorrLow]);high_.t=dbGain(p[pCorrHigh]);comp_.t=p[pCorrComp]/100.;
    pole_.t=poleAt(p[pCorrCross],rate_*(1<<mode_));wet_.t=p[pCorrOn]>=.5?1.:0.;
  }
public:
  void reset(double rate,const Params& p)noexcept{
    rate_=rate;alpha_=strength(10.,rate);mode_=targetMode_=int(p[pCorrOS]);switching_=false;hold_=0;transition_=1.;dry_.reset();clearWet();targets(p);
    for(auto* r:{&midDrive_,&sideDrive_,&midTone_,&sideTone_,&midMix_,&sideMix_,&low_,&high_,&comp_,&pole_,&wet_})r->reset();
  }
  void begin(const Params& p)noexcept{targetMode_=int(p[pCorrOS]);if(targetMode_!=mode_)switching_=true;targets(p);}
  Stereo process(Stereo x,const Params& p)noexcept{
    const auto dry=dry_.process(x,corrosionLatency);
    if(wet_.v==0.&&wet_.t==0.){
      if(mode_!=targetMode_){mode_=targetMode_;clearWet();targets(p);pole_.reset();}
      switching_=false;hold_=0;transition_=1.;return dry;
    }
    const double increment=1./std::max(1.,rate_*.005);
    if(switching_){
      transition_=std::max(0.,transition_-increment);
      if(transition_==0.){mode_=targetMode_;clearWet();targets(p);pole_.reset();hold_=corrosionLatency;switching_=false;}
    }else if(hold_)--hold_;else transition_=std::min(1.,transition_+increment);
    for(auto* r:{&midDrive_,&sideDrive_,&midTone_,&sideTone_,&midMix_,&sideMix_,&low_,&high_,&comp_,&pole_,&wet_})r->step(alpha_);
    if(wet_.t==0.&&wet_.v<1e-6){wet_.v=0.;clearWet();return dry;}
    auto y=processWet(x);return blend(dry,y,wet_.v*transition_);
  }
};
class Decimator {
  Ramp wet_,div_,jitter_,dither_,bits_,pole_;Pole filter_;
  Stereo held_{};double remain_=0.,alpha_=0.;std::uint32_t random_=0x7654321u;
  double random()noexcept{random_^=random_<<13;random_^=random_>>17;random_^=random_<<5;return double(random_)/4294967295.;}
public:
  void begin(double rate,const Params& p)noexcept{wet_.t=p[pCrushOn]>=.5?p[pCrushMix]/100.:0.;div_.t=p[pCrushRate];jitter_.t=p[pCrushJitter]/100.;dither_.t=p[pCrushDither]/100.;bits_.t=p[pCrushBits];pole_.t=poleAt(p[pCrushFilter],rate);}
  void reset(double rate,const Params& p)noexcept{alpha_=strength(10.,rate);filter_.reset();held_={};remain_=0.;random_=0x7654321u;begin(rate,p);for(auto* r:{&wet_,&div_,&jitter_,&dither_,&bits_,&pole_})r->reset();}
  Stereo process(Stereo x)noexcept{
    if(!wet_.v&&!wet_.t)return x;
    for(auto* r:{&wet_,&div_,&jitter_,&dither_,&bits_,&pole_})r->step(alpha_);
    if(--remain_<=0.){
      remain_=std::max(1.,div_.v*(1.+jitter_.v*(random()*2.-1.)*.5));
      double q=std::exp2(std::round(bits_.v)-1.);
      auto quant=[&](double v){if(std::abs(v)<1e-12)return 0.;const auto u=random(),vv=random();return std::clamp(std::round(v*q+(u-vv)*dither_.v),-q,q-1.)/q;};
      held_={quant(x.l),quant(x.r)};
    }
    if(wet_.t==0.&&wet_.v<1e-6){wet_.v=0.;filter_.reset();held_={};remain_=0.;return x;}
    return blend(x,filter_.process(held_,pole_.v),wet_.v);
  }
};
class Radiance {
  Ramp wet_,drive_,pole_,gain_;Pole low_;double alpha_=0.;
public:
  void begin(double rate,const Params& p)noexcept{wet_.t=p[pRadianceOn]>=.5?p[pRadianceMix]/100.:0.;drive_.t=dbGain(p[pRadianceDrive]);pole_.t=poleAt(p[pRadianceFreq],rate);gain_.t=dbGain(p[pRadianceGain]);}
  void reset(double rate,const Params& p)noexcept{alpha_=strength(10.,rate);low_.reset();begin(rate,p);for(auto* r:{&wet_,&drive_,&pole_,&gain_})r->reset();}
  Stereo process(Stereo x)noexcept{
    if(!wet_.v&&!wet_.t)return x;
    for(auto* r:{&wet_,&drive_,&pole_,&gain_})r->step(alpha_);
    auto lo=low_.process(x,pole_.v);auto harmonic=[&](double h){return std::tanh(h*drive_.v)-std::tanh(h);};
    Stereo y{gain_.v*(x.l+harmonic(x.l-lo.l)),gain_.v*(x.r+harmonic(x.r-lo.r))};
    if(wet_.t==0.&&wet_.v<1e-6){wet_.v=0.;low_.reset();return x;}return blend(x,y,wet_.v);
  }
};
class Pressure {
  Pole low_,upper_;std::array<Ramp,3> thresholds_{};std::array<double,3> levels_{},gains_{1.,1.,1.};
  Ramp wet_,lowPole_,highPole_,ratio_,attack_,release_,makeup_;double alpha_=0.;
public:
  void begin(double rate,const Params& p)noexcept{
    wet_.t=p[pPressureOn]>=.5?p[pPressureMix]/100.:0.;lowPole_.t=poleAt(p[pPressureLowFreq],rate);highPole_.t=poleAt(p[pPressureHighFreq],rate);
    for(int n=0;n<3;++n)thresholds_[n].t=dbGain(p[pPressureLowThreshold+n]);
    ratio_.t=1./p[pPressureRatio];attack_.t=strength(p[pPressureAttack],rate);release_.t=strength(p[pPressureRelease],rate);makeup_.t=dbGain(p[pPressureMakeup]);
  }
  void reset(double rate,const Params& p)noexcept{alpha_=strength(10.,rate);low_.reset();upper_.reset();levels_.fill(0.);gains_.fill(1.);begin(rate,p);
    for(auto* r:{&wet_,&lowPole_,&highPole_,&ratio_,&attack_,&release_,&makeup_})r->reset();for(auto& r:thresholds_)r.reset();}
  const auto& gains()const noexcept{return gains_;}
  Stereo process(Stereo x)noexcept{
    if(!wet_.v&&!wet_.t)return x;
    for(auto* r:{&wet_,&lowPole_,&highPole_,&ratio_,&attack_,&release_,&makeup_})r->step(alpha_);
    auto lo=low_.process(x,lowPole_.v),up=upper_.process(x,highPole_.v);std::array<Stereo,3> bands{lo,{up.l-lo.l,up.r-lo.r},{x.l-up.l,x.r-up.r}};
    Stereo y{};for(int n=0;n<3;++n){const double peak=std::max(std::abs(bands[n].l),std::abs(bands[n].r));
      auto& level=levels_[n];level+=(peak-level)*(peak>level?attack_.v:release_.v);
      double t=thresholds_[n].step(alpha_);double target=level<=t?1.:std::pow(t/std::max(level,1e-12),1.-ratio_.v);
      auto& gain=gains_[n];gain+=(target-gain)*(target<gain?attack_.v:release_.v);y=add(y,scale(bands[n],gain*makeup_.v));}
    if(wet_.t==0.&&wet_.v<1e-6){wet_.v=0.;low_.reset();upper_.reset();levels_.fill(0.);gains_.fill(1.);return x;}
    return blend(x,y,wet_.v);
  }
};
class Expansion {
  Pole bass_;Ramp wet_,width_,pole_,mono_;double alpha_=0.;
public:
  void begin(double rate,const Params& p)noexcept{wet_.t=p[pExpansionOn]>=.5?p[pExpansionMix]/100.:0.;width_.t=p[pExpansionWidth]/100.;pole_.t=poleAt(p[pExpansionMonoFreq],rate);mono_.t=p[pExpansionMonoAmount]/100.;}
  void reset(double rate,const Params& p)noexcept{alpha_=strength(10.,rate);bass_.reset();begin(rate,p);for(auto* r:{&wet_,&width_,&pole_,&mono_})r->reset();}
  Stereo process(Stereo x)noexcept{
    if(!wet_.v&&!wet_.t)return x;
    for(auto* r:{&wet_,&width_,&pole_,&mono_})r->step(alpha_);
    const double mid=.5*(x.l+x.r),side=.5*(x.l-x.r);
    double low=bass_.process({side,side},pole_.v).l,s=(side-mono_.v*low)*width_.v;
    if(wet_.t==0.&&wet_.v<1e-6){wet_.v=0.;bass_.reset();return x;}return blend(x,{mid+s,mid-s},wet_.v);
  }
};
class Ceiling {
  Ramp wet_,ceiling_,release_;double gain_=1.,alpha_=0.;
public:
  void begin(double rate,const Params& p)noexcept{wet_.t=p[pCeilingOn]>=.5?1.:0.;ceiling_.t=dbGain(p[pCeilingThreshold]);release_.t=strength(p[pCeilingRelease],rate);}
  void reset(double rate,const Params& p)noexcept{alpha_=strength(10.,rate);gain_=1.;begin(rate,p);wet_.reset();ceiling_.reset();release_.reset();}
  double gain()const noexcept{return gain_;}
  Stereo process(Stereo x)noexcept{
    if(!wet_.v&&!wet_.t){gain_=1.;return x;}
    wet_.step(alpha_);ceiling_.step(alpha_);release_.step(alpha_);
    const double peak=std::max(std::abs(x.l),std::abs(x.r));
    double target=peak>ceiling_.v?ceiling_.v/peak:1.;
    if(target<gain_)gain_=target;else gain_+=(target-gain_)*release_.v;
    if(wet_.t==0.&&wet_.v<1e-6){wet_.v=0.;gain_=1.;return x;}
    return blend(x,scale(x,gain_),wet_.v);
  }
};
} // namespace rara
