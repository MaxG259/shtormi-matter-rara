#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>
namespace rara {
// Source is a random-access immutable sample. A source-rate cursor determines
// duration, while two phase-aligned read heads move at pitch rate. There is no
// streaming input latency or owned allocation. Alignment is a pitched-material
// approximation: a wrong/ambiguous fundamental can yield crossfade artifacts.
class IndependentPitch {
  double current_=0.,incoming_=0.;int age_=0,hop_=1;bool initialized_=false;
public:
  void reset()noexcept{initialized_=false;age_=0;}
  template<class Read>
  auto process(double timeline,double baseStep,double pitchStep,double period,double hostRate,Read read,double maxHop=1e9)noexcept{
    if(std::abs(pitchStep-baseStep)<1e-10){reset();return read(timeline);}
    period=std::clamp(period,2.,4800.);
    if(!initialized_){current_=incoming_=timeline;hop_=std::max(16,int(std::min(hostRate*.015,maxHop)));age_=0;initialized_=true;}
    if(age_==hop_){
      current_=incoming_;
      const auto target=timeline-(pitchStep-baseStep)*hop_*.5;
      incoming_=current_+std::round((target-current_)/period)*period;
      age_=0;
    }
    const auto fade=double(age_)/hop_;
    auto a=read(current_),b=read(incoming_);
    current_+=pitchStep;incoming_+=pitchStep;++age_;
    return decltype(a){a.l+(b.l-a.l)*fade,a.r+(b.r-a.r)*fade};
  }
};
}
