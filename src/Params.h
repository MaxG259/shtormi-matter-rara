#pragma once
#include "ToneCore.h"
#include <array>
namespace rara {
enum ParamId : int { pGain=masterGainId,pAttack,pDecay,pSustain,pRelease,pLoop,pCrossfade,pTune,pMix,pPosition,pSize,pDensity,pSpray,pGrainPitch,pSpeed,pReverse,pFreeze,pSpread,pRandom,pShape,
  pFilterOn,pFilterMode,pCutoff,pResonance,pFilterMix,
  pTremOn,pTremRate,pTremDepth,pTremSync,pTremDivision,pTremMix,
  pChorusOn,pChorusRate,pChorusDepth,pChorusMix,
  pDelayOn,pDelayTime,pDelayFeedback,pDelaySync,pDelayDivision,pDelayMix,
  pReverbOn,pReverbDecay,pReverbDamp,pReverbMix,
  pVoiceMode,pGlide,pModAttack,pModDecay,pModSustain,pModRelease,pLfo1Rate,pLfo1Shape,pLfo2Rate,pLfo2Shape,pMacro1,pMacro2,pMacro3,pMacro4,
  pRoute1Source,pRoute1Target,pRoute1Depth,
  pRoute2Source,pRoute2Target,pRoute2Depth,
  pRoute3Source,pRoute3Target,pRoute3Depth,
  pRoute4Source,pRoute4Target,pRoute4Depth,
  pRoute5Source,pRoute5Target,pRoute5Depth,
  pRoute6Source,pRoute6Target,pRoute6Depth,
  pRoute7Source,pRoute7Target,pRoute7Depth,
  pRoute8Source,pRoute8Target,pRoute8Depth,
  pCorrOn,pCorrMidDrive,pCorrSideDrive,pCorrMidTone,pCorrSideTone,pCorrMidMix,pCorrSideMix,pCorrCross,pCorrLow,pCorrHigh,pCorrComp,pCorrOS,
  pCrushOn,pCrushBits,pCrushRate,pCrushJitter,pCrushDither,pCrushFilter,pCrushMix,
  pRadianceOn,pRadianceDrive,pRadianceFreq,pRadianceMix,pRadianceGain,
  pPressureOn,pPressureLowFreq,pPressureHighFreq,pPressureLowThreshold,pPressureMidThreshold,pPressureHighThreshold,pPressureRatio,pPressureAttack,pPressureRelease,pPressureMakeup,pPressureMix,
  pExpansionOn,pExpansionWidth,pExpansionMonoFreq,pExpansionMonoAmount,pExpansionMix,
  pCeilingOn,pCeilingThreshold,pCeilingRelease,pPitchMode,pFxOrder,
  pTimeMult,pGrAttack,pGrHold,pGrSpacing,pWaveSpacing,pGrPan,pGrDepth,pGrRate,
  pGrKey,pTransientMode,pTransientHold,paramCount };
inline constexpr int v7ParamCount=pFxOrder+1;
inline constexpr int v3ParamCount=20,v4ParamCount=45,v5ParamCount=pRoute8Depth+1,v6ParamCount=pCeilingRelease+1;
inline constexpr int modRouteCount=8;
inline constexpr int routeSource(int n)noexcept{return pRoute1Source+n*3;}
inline constexpr int routeTarget(int n)noexcept{return routeSource(n)+1;}
inline constexpr int routeDepth(int n)noexcept{return routeSource(n)+2;}
enum class ModSource:int{off,env2,lfo1,lfo2,velocity,wheel,macro1,macro2,macro3,macro4,count};
enum class ModTarget:int{tune,grainPitch,position,density,spread,mix,cutoff,level,size,spray,count};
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
 {"Reverb On",0,0,1,1,""},{"Reverb Decay",1.5,.1,8,.01,"s"},{"Reverb Damp",50,0,100,.1,"%"},{"Reverb Mix",20,0,100,.1,"%"},
 {"Voice Mode",0,0,2,1,""},{"Glide",0,0,2000,1,"ms"},
 {"Mod Attack",20,0,2000,1,"ms"},{"Mod Decay",150,0,3000,1,"ms"},{"Mod Sustain",0,0,100,.1,"%"},{"Mod Release",150,0,3000,1,"ms"},
 {"LFO 1 Rate",1,.05,30,.01,"Hz"},{"LFO 1 Shape",0,0,2,1,""},{"LFO 2 Rate",.25,.05,30,.01,"Hz"},{"LFO 2 Shape",0,0,2,1,""},
 {"Macro 1",0,0,100,.1,"%"},{"Macro 2",0,0,100,.1,"%"},{"Macro 3",0,0,100,.1,"%"},{"Macro 4",0,0,100,.1,"%"},
 {"Route 1 Source",0,0,9,1,""},{"Route 1 Target",0,0,9,1,""},{"Route 1 Depth",0,-100,100,.1,"%"},
 {"Route 2 Source",0,0,9,1,""},{"Route 2 Target",0,0,9,1,""},{"Route 2 Depth",0,-100,100,.1,"%"},
 {"Route 3 Source",0,0,9,1,""},{"Route 3 Target",0,0,9,1,""},{"Route 3 Depth",0,-100,100,.1,"%"},
 {"Route 4 Source",0,0,9,1,""},{"Route 4 Target",0,0,9,1,""},{"Route 4 Depth",0,-100,100,.1,"%"},
 {"Route 5 Source",0,0,9,1,""},{"Route 5 Target",0,0,9,1,""},{"Route 5 Depth",0,-100,100,.1,"%"},
 {"Route 6 Source",0,0,9,1,""},{"Route 6 Target",0,0,9,1,""},{"Route 6 Depth",0,-100,100,.1,"%"},
 {"Route 7 Source",0,0,9,1,""},{"Route 7 Target",0,0,9,1,""},{"Route 7 Depth",0,-100,100,.1,"%"},
 {"Route 8 Source",0,0,9,1,""},{"Route 8 Target",0,0,9,1,""},{"Route 8 Depth",0,-100,100,.1,"%"},
 {"CORROSION On",0,0,1,1,""},{"Mid Drive",0,0,36,.1,"dB"},{"Side Drive",0,0,36,.1,"dB"},{"Mid Tone",0,-100,100,.1,"%"},{"Side Tone",0,-100,100,.1,"%"},{"Mid Mix",100,0,100,.1,"%"},{"Side Mix",100,0,100,.1,"%"},{"Corrosion Crossover",800,80,6000,1,"Hz"},{"Low Band Drive",0,-12,12,.1,"dB"},{"High Band Drive",0,-12,12,.1,"dB"},{"Gain Compensation",100,0,100,.1,"%"},{"Oversampling",0,0,2,1,""},
 {"DECAY On",0,0,1,1,""},{"Bit Depth",12,2,24,1,"bit"},{"Rate Divide",4,1,64,1,"x"},{"Jitter",0,0,100,.1,"%"},{"Dither",0,0,100,.1,"%"},{"Decay Filter",18000,100,20000,1,"Hz"},{"Decay Mix",100,0,100,.1,"%"},
 {"RADIANCE On",0,0,1,1,""},{"Exciter Drive",6,0,24,.1,"dB"},{"Exciter Frequency",3000,300,12000,1,"Hz"},{"Radiance Mix",20,0,100,.1,"%"},{"Radiance Gain",0,-12,12,.1,"dB"},
 {"PRESSURE On",0,0,1,1,""},{"Low Crossover",200,60,1000,1,"Hz"},{"High Crossover",3000,1000,12000,1,"Hz"},{"Low Threshold",-18,-60,0,.1,"dB"},{"Mid Threshold",-18,-60,0,.1,"dB"},{"High Threshold",-18,-60,0,.1,"dB"},{"Ratio",2,1,20,.1,"x"},{"Pressure Attack",10,.1,100,.1,"ms"},{"Pressure Release",100,10,1000,1,"ms"},{"Makeup",0,-12,18,.1,"dB"},{"Pressure Mix",100,0,100,.1,"%"},
 {"EXPANSION On",0,0,1,1,""},{"Stereo Width",100,0,200,.1,"%"},{"Mono Bass Frequency",120,40,400,1,"Hz"},{"Mono Bass Amount",100,0,100,.1,"%"},{"Expansion Mix",100,0,100,.1,"%"},
 {"CEILING On",0,0,1,1,""},{"Ceiling",-1,-12,0,.1,"dB"},{"Limiter Release",80,5,500,1,"ms"},
 {"Pitch Mode",0,0,1,1,""},{"FX Order",0,0,362879,1,""},
 {"Time multiplier",1,.25,4,.01,"x"},
 {"Grain attack",0,0,100,.1,"%"},{"Grain hold",0,0,100,.1,"%"},
 {"Grain spacing",100,25,400,.1,"%"},{"Wave spacing",100,-400,400,.1,"%"},
 {"Grain pan",0,-100,100,.1,"%"},{"Pan depth",0,0,100,.1,"%"},{"Pan speed",1,.1,20,.1,"Hz"},
 {"Key to",0,0,2,1,""},{"Transients",0,0,2,1,""},{"Transient hold",80,1,500,1,"ms"}
}};
using Params=std::array<double,paramCount>;
inline constexpr bool boolParam(int i)noexcept{return i==pLoop||i==pReverse||i==pFreeze||i==pFilterOn||i==pTremOn||i==pTremSync||i==pChorusOn||i==pDelayOn||i==pDelaySync||i==pReverbOn||i==pCorrOn||i==pCrushOn||i==pRadianceOn||i==pPressureOn||i==pExpansionOn||i==pCeilingOn;}
inline constexpr bool enumParam(int i)noexcept{return i==pGrKey||i==pTransientMode||i==pShape||i==pFilterMode||i==pTremDivision||i==pDelayDivision||i==pPitchMode||i==pFxOrder||i==pCorrOS||i==pCrushBits||i==pVoiceMode||i==pLfo1Shape||i==pLfo2Shape||(i>=pRoute1Source&&i<=pRoute8Depth&&(i-pRoute1Source)%3!=2);}
inline constexpr Params defaults()noexcept{Params p{};for(std::size_t i=0;i<p.size();++i)p[i]=paramDefs[i].initial;return p;}
inline bool validParams(const Params& p)noexcept{
 for(std::size_t i=0;i<p.size();++i){auto d=paramDefs[i];if(!std::isfinite(p[i])||p[i]<d.lo||p[i]>d.hi)return false;if((boolParam(int(i))||enumParam(int(i)))&&std::floor(p[i])!=p[i])return false;}return true;
}
inline Params sanitize(Params p)noexcept{for(std::size_t i=0;i<p.size();++i){auto d=paramDefs[i];p[i]=std::isfinite(p[i])?std::clamp(p[i],d.lo,d.hi):d.initial;if(boolParam(int(i))||enumParam(int(i)))p[i]=std::round(p[i]);}return p;}
} // namespace rara
