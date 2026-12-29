#pragma once
#include "Params.h"
namespace rara {
// Sources can never be destinations: each route is one feed-forward edge.
// Fixed registry and finite depth keep host automation and malformed state bounded.
inline constexpr std::size_t modTargets=std::size_t(ModTarget::count);
struct ModAmounts {
  std::array<double,modTargets> values{};
  double get(ModTarget t)const noexcept{return std::clamp(values[std::size_t(t)],-1.,1.);}
  double apply(ModTarget t,double base,double scale,double lo,double hi)const noexcept{
    return std::clamp(base+get(t)*scale,lo,hi);
  }
};
struct ModEnvelope {
  enum class Stage{attack,decay,sustain,release,done};
  Stage stage=Stage::done;double value=0.,releaseDelta=0.;
  void start(const Params& p)noexcept{value=p[pModAttack]<=0.?1.:0.;stage=value==1.?Stage::decay:Stage::attack;}
  void release(const Params& p,double rate)noexcept{
    if(stage==Stage::done||stage==Stage::release)return;
    if(p[pModRelease]<=0.){value=0.;stage=Stage::done;return;}
    releaseDelta=value/std::max(1.,p[pModRelease]*rate/1000.);stage=Stage::release;
  }
  double next(const Params& p,double rate)noexcept{
    switch(stage){
      case Stage::attack:value+=1./std::max(1.,p[pModAttack]*rate/1000.);if(value>=1.){value=1.;stage=Stage::decay;}break;
      case Stage::decay:{auto s=p[pModSustain]/100.;value-=std::max(0.,1.-s)/std::max(1.,p[pModDecay]*rate/1000.);if(value<=s+1e-12){value=s;stage=Stage::sustain;}}break;
      case Stage::sustain:value+=(p[pModSustain]/100.-value)*.02;break;
      case Stage::release:value-=releaseDelta;if(value<=1e-6){value=0.;stage=Stage::done;}break;
      case Stage::done:break;
    }return value;
  }
};
class ModMatrix {
  struct Route{ModSource source=ModSource::off;ModTarget target=ModTarget::tune;double depth=0.;};
  std::array<Route,modRouteCount> routes_{};std::size_t count_=0;std::array<bool,modTargets> local_{};
  std::size_t globalCount_=0;ModAmounts shared_{};
  std::array<double,4> macros_{};double phase1_=0.,phase2_=0.,step1_=0.,step2_=0.,lfo1_=0.,lfo2_=0.;
  int shape1_=0,shape2_=0;
  static double wave(double phase,int shape)noexcept{
    if(shape==1)return 1.-4.*std::abs(phase-.5);
    if(shape==2)return phase<.5?1.:-1.;
    return std::sin(phase*2.*std::numbers::pi);
  }
  static void advance(double& phase,double step)noexcept{phase+=step;if(phase>=1.)phase-=std::floor(phase);}
public:
  void reset()noexcept{phase1_=phase2_=lfo1_=lfo2_=0.;}
  void begin(const Params& p,double rate)noexcept{
    count_=globalCount_=0;local_.fill(false);shared_={};
    for(int n=0;n<modRouteCount;++n){
      const auto s=int(p[routeSource(n)]),t=int(p[routeTarget(n)]);const auto d=p[routeDepth(n)]/100.;
      if(s>0&&s<int(ModSource::count)&&t>=0&&t<int(ModTarget::count)&&d!=0.)
      {
        const auto source=ModSource(s);
        const bool local=source==ModSource::env2||source==ModSource::velocity||source==ModSource::wheel;
        // Partition once per block. Only the suffix depends on voice state.
        if(local)local_[t]=true;
        else {
          for(auto i=count_;i>globalCount_;--i)routes_[i]=routes_[i-1];
        }
        routes_[local?count_:globalCount_++]={source,ModTarget(t),d};
        ++count_;
      }
    }
    for(unsigned n=0;n<4;++n)macros_[n]=p[pMacro1+n]/100.;
    step1_=p[pLfo1Rate]/rate;step2_=p[pLfo2Rate]/rate;shape1_=int(p[pLfo1Shape]);shape2_=int(p[pLfo2Shape]);
  }
  bool active()const noexcept{return count_!=0;}
  bool perVoice()const noexcept{return globalCount_<count_;}
  bool perVoice(ModTarget target)const noexcept{return local_[std::size_t(target)];}
  const ModAmounts& shared()const noexcept{return shared_;}
  void next()noexcept{
    // Keep phase moving even with matrix disabled; don't calculate waveforms unless routed.
    if(globalCount_){lfo1_=wave(phase1_,shape1_);lfo2_=wave(phase2_,shape2_);
      shared_={};apply(shared_,0,globalCount_,0.,0.,0.);
    }
    advance(phase1_,step1_);advance(phase2_,step2_);
  }
  ModAmounts evaluate(double env,double velocity,double wheel)const noexcept{
    ModAmounts out;
    evaluateInto(out,env,velocity,wheel);
    return out;
  }
  void evaluateInto(ModAmounts& out,double env,double velocity,double wheel)const noexcept{
    out=shared_;
    apply(out,globalCount_,count_,env,velocity,wheel);
  }
private:
  void apply(ModAmounts& out,std::size_t first,std::size_t end,double env,double velocity,double wheel)const noexcept{
    const std::array<double,int(ModSource::count)> sources{0.,env,lfo1_,lfo2_,velocity,wheel,macros_[0],macros_[1],macros_[2],macros_[3]};
    for(std::size_t n=first;n<end;++n)out.values[std::size_t(routes_[n].target)]+=sources[std::size_t(routes_[n].source)]*routes_[n].depth;
  }
};
} // namespace rara
