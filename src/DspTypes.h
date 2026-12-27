#pragma once
#include "Params.h"
namespace rara {
struct Stereo {double l=0.,r=0.;};
inline double clean(double v)noexcept{return std::isfinite(v)?(std::abs(v)<1e-20?0.:std::clamp(v,-8.,8.)):0.;}
inline Stereo blend(Stereo a,Stereo b,double wet)noexcept{if(wet<=0.)return a;if(wet>=1.)return b;return {a.l+(b.l-a.l)*wet,a.r+(b.r-a.r)*wet};}
inline Stereo scale(Stereo x,double gain)noexcept{return {x.l*gain,x.r*gain};}
inline Stereo add(Stereo a,Stereo b)noexcept{return {a.l+b.l,a.r+b.r};}
} // namespace rara
