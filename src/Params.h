#pragma once
#include "ToneCore.h"
#include <array>
namespace rara {
enum ParamId : int { pGain=masterGainId,pAttack,pDecay,pSustain,pRelease,pLoop,pCrossfade,pTune,pMix,pPosition,pSize,pDensity,pSpray,pGrainPitch,pSpeed,pReverse,pFreeze,pSpread,pRandom,pShape,
  pFilterOn,pFilterMode,pCutoff,pResonance,pFilterMix,
  pTremOn,pTremRate,pTremDepth,pTremSync,pTremDivision,pTremMix,
  pChorusOn,pChorusRate,pChorusDepth,pChorusMix,
  pDelayOn,pDelayTime,pDelayFeedback,pDelaySync,pDelayDivision,pDelayMix,
  pReverbOn,pReverbDecay,pReverbDamp,pReverbMix,paramCount };
inline constexpr int v3ParamCount=20;
struct ParamDef {const char* name;double initial,lo,hi,step;const char* unit;};
inline constexpr std::array<ParamDef,paramCount> paramDefs{{
 {"Master Gain",50,0,100,.1,"%"},
 {"Attack",5,0,2000,1,"ms"},{"Decay",120,0,3000,1,"ms"},{"Sustain",100,0,100,.1,"%"},{"Release",60,0,3000,1,"ms"},
 {"Loop",0,0,1,1,""},{"Crossfade",10,0,100,.1,"ms"},{"Tune",0,-2400,2400,1,"cents"},{"A/B Mix",0,0,100,.1,"%"},
 {"Grain Position",0,0,100,.1,"%"},{"Grain Size",80,10,250,1,"ms"},{"Density",20,1,80,1,"/s"},
 {"Spray",0,0,100,.1,"%"},{"Grain Pitch",0,-2400,2400,1,"cents"},{"Speed",1,0,4,.01,"x"},
 {"Reverse",0,0,1,1,""},{"Freeze",0,0,1,1,""},{"Spread",0,0,100,.1,"%"},{"Random",0,0,100,.1,"%"},
 {"Shape",0,0,2,1,""},
 {"Filter On",0,0,1,1,""},{"Filter Mode",0,0,2,1,""},{"Cutoff",12000,20,20000,1,"Hz"},{"Resonance",.707,.5,10,.001,"Q"},{"Filter Mix",100,0,100,.1,"%"},
 {"Tremolo On",0,0,1,1,""},{"Tremolo Rate",4,.1,20,.01,"Hz"},{"Tremolo Depth",50,0,100,.1,"%"},{"Tremolo Sync",0,0,1,1,""},{"Tremolo Division",2,0,4,1,""},{"Tremolo Mix",100,0,100,.1,"%"},
 {"Chorus On",0,0,1,1,""},{"Chorus Rate",.8,.05,8,.01,"Hz"},{"Chorus Depth",5,0,12,.1,"ms"},{"Chorus Mix",30,0,100,.1,"%"},
 {"Delay On",0,0,1,1,""},{"Delay Time",350,20,2000,1,"ms"},{"Delay Feedback",30,0,90,.1,"%"},{"Delay Sync",0,0,1,1,""},{"Delay Division",2,0,4,1,""},{"Delay Mix",25,0,100,.1,"%"},
 {"Reverb On",0,0,1,1,""},{"Reverb Decay",1.5,.1,8,.01,"s"},{"Reverb Damp",50,0,100,.1,"%"},{"Reverb Mix",20,0,100,.1,"%"}
}};
using Params=std::array<double,paramCount>;
inline constexpr bool boolParam(int i)noexcept{return i==pLoop||i==pReverse||i==pFreeze||i==pFilterOn||i==pTremOn||i==pTremSync||i==pChorusOn||i==pDelayOn||i==pDelaySync||i==pReverbOn;}
inline constexpr bool enumParam(int i)noexcept{return i==pShape||i==pFilterMode||i==pTremDivision||i==pDelayDivision;}
inline constexpr Params defaults()noexcept{Params p{};for(std::size_t i=0;i<p.size();++i)p[i]=paramDefs[i].initial;return p;}
inline bool validParams(const Params& p)noexcept{
 for(std::size_t i=0;i<p.size();++i){auto d=paramDefs[i];if(!std::isfinite(p[i])||p[i]<d.lo||p[i]>d.hi)return false;if((boolParam(int(i))||enumParam(int(i)))&&std::floor(p[i])!=p[i])return false;}return true;
}
inline Params sanitize(Params p)noexcept{for(std::size_t i=0;i<p.size();++i){auto d=paramDefs[i];p[i]=std::isfinite(p[i])?std::clamp(p[i],d.lo,d.hi):d.initial;if(boolParam(int(i))||enumParam(int(i)))p[i]=std::round(p[i]);}return p;}
} // namespace rara
