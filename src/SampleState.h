#pragma once
#include "SampleAsset.h"
#include "StateCodec.h"
#include "AssetService.h"
#include "Params.h"
namespace rara {
inline constexpr std::size_t sampleHeaderV2=48,sampleHeaderV3=sampleHeaderV2+8*(v3ParamCount-1),sampleHeaderV4=sampleHeaderV2+8*(v4ParamCount-1),sampleHeaderV5=sampleHeaderV2+8*(v5ParamCount-1),sampleHeaderV6=sampleHeaderV2+8*(v6ParamCount-1),sampleHeaderV7=sampleHeaderV2+8*(v7ParamCount-1),sampleStateHeader=sampleHeaderV2+8*(paramCount-1),sampleStateCap=512u*1024u*1024u;
inline constexpr std::size_t minSampleState=sampleHeaderV2+4;
using SampleState=std::vector<std::uint8_t>;
struct SampleStateValues {double gain=50.;bool bypass=false;Asset asset;std::uint32_t trimStart=0,trimEnd=0;std::optional<ManualRoot> manual;Params params=defaults();};
inline void putLE(std::span<std::uint8_t> b,std::size_t pos,std::uint64_t v,unsigned n) noexcept {for(unsigned i=0;i<n;++i)b[pos+i]=std::uint8_t(v>>(8*i));}
inline std::uint64_t getLE(std::span<const std::uint8_t> b,std::size_t pos,unsigned n) noexcept {return audio_detail::number(b,pos,n,false);}
inline bool validGain(double g)noexcept{return std::isfinite(g)&&g>=0.&&g<=100.;}
inline SampleState encodeSampleState(double gain,bool bypass,const AssetSnapshot& snap,Params params=defaults()){
  params[pGain]=gain;if(!validParams(params))return {};
  if(snap.asset&&(!validAsset(*snap.asset)||snap.trimStart>=snap.trimEnd||snap.trimEnd>snap.asset->frames||(snap.manual&&!validManual(*snap.manual))))return {};
  if(!snap.asset&&snap.manual)return {};
  std::size_t payload=snap.asset?snap.asset->samples.size()*sizeof(float):0;
  const auto regions = snap.asset ? snap.asset->regions.size() : 0;
  if (regions > maxSampleMarkers) return {};
  SampleState b(sampleStateHeader+4+payload+regions*4);
  for (std::size_t i=0;i<regions;++i)
    putLE(b,sampleStateHeader+payload+i*4,snap.asset->regions[i],4);
  b[0]='R';b[1]='A';b[2]='S';b[3]='A';
  putLE(b,4,8,4);putLE(b,8,b.size(),4);putLE(b,12,bypass?1:0,4);putLE(b,16,std::bit_cast<std::uint64_t>(gain),8);
  if(snap.asset){
    putLE(b,24,snap.asset->rate,4);putLE(b,28,snap.asset->channels,4);putLE(b,32,snap.asset->frames,4);
    putLE(b,36,snap.trimStart,4);putLE(b,40,snap.trimEnd,4);
    if(snap.manual)putLE(b,44,1+snap.manual->midi*201+(snap.manual->cents+100),4);
    for(std::size_t i=0;i<snap.asset->samples.size();++i)putLE(b,sampleStateHeader+i*4,std::bit_cast<std::uint32_t>(snap.asset->samples[i]),4);
  }
  for(int i=1;i<paramCount;++i)putLE(b,sampleHeaderV2+(i-1)*8,std::bit_cast<std::uint64_t>(params[i]),8);
  putLE(b,b.size()-4,checksum(std::span<const std::uint8_t>(b).first(b.size()-4)),4);return b;
}
inline std::optional<SampleStateValues> decodeSampleState(std::span<const std::uint8_t> b,bool legacyHost=true){
  if(b.size()==hostStateSize&&legacyHost){auto h=decodeHost(b);if(h){SampleStateValues v;v.gain=h->gain;v.bypass=h->bypass;v.params[pGain]=v.gain;return v;}return {};}
  if(b.size()==stateSize&&!legacyHost){auto g=decode(b);if(g){SampleStateValues v;v.gain=*g;v.params[pGain]=*g;return v;}return {};}
  if(b.size()<minSampleState||b.size()>sampleStateCap||!audio_detail::four(b,0,"RASA")||getLE(b,8,4)!=b.size()||
      getLE(b,12,4)>1||getLE(b,b.size()-4,4)!=checksum(b.first(b.size()-4)))return {};
  const auto version=getLE(b,4,4);
  constexpr std::size_t headers[]{0,0,sampleHeaderV2,sampleHeaderV3,sampleHeaderV4,
                                  sampleHeaderV5,sampleHeaderV6,sampleHeaderV7,sampleStateHeader};
  if(version>=std::size(headers))return {};
  const auto header=headers[version];
  if(!header||b.size()<header+4)return {};
  SampleStateValues result;result.gain=std::bit_cast<double>(getLE(b,16,8));result.params[pGain]=result.gain;
  result.bypass=getLE(b,12,4)!=0;
  const auto manual=getLE(b,44,4);
  if(version==2){if(manual)return {};}
  else {
    if(manual){auto raw=manual-1;if(raw>=128u*201)return {};result.manual=ManualRoot{int(raw/201),int(raw%201)-100};}
    for(std::size_t i=1;i<=((header-sampleHeaderV2)/8);++i)result.params[i]=std::bit_cast<double>(getLE(b,sampleHeaderV2+(i-1)*8,8));
  }
  if(!validParams(result.params))return {};
  auto rate=std::uint32_t(getLE(b,24,4)),ch=std::uint32_t(getLE(b,28,4)),frames=std::uint32_t(getLE(b,32,4));
  auto start=std::uint32_t(getLE(b,36,4)),end=std::uint32_t(getLE(b,40,4));
  if(!rate&&!ch&&!frames&&!start&&!end&&b.size()==header+4){if(result.manual)return {};return result;}
  if(!validShape(rate,ch,frames)||start>=end||end>frames)return {};
  const auto cueStart=header+std::size_t(frames)*ch*4;
  if(b.size()<cueStart+4)return {};
  const auto cueBytes=b.size()-cueStart-4;
  if((version<8 && cueBytes)||cueBytes%4||cueBytes/4>maxSampleMarkers)return {};
  auto a=std::make_shared<SampleAsset>();a->rate=rate;a->channels=ch;a->frames=frames;a->samples.resize(std::size_t(frames)*ch);
  for(std::size_t i=0;i<a->samples.size();++i){float v=std::bit_cast<float>(std::uint32_t(getLE(b,header+4*i,4)));if(!std::isfinite(v))return {};a->samples[i]=v;}
  for(std::size_t offset=0;offset<cueBytes;offset+=4){
    const auto frame=std::uint32_t(getLE(b,cueStart+offset,4));
    if(frame>=frames||(!a->regions.empty()&&frame<=a->regions.back()))return {};
    a->regions.push_back(frame);
  }
  buildWaveform(*a);result.asset=a;result.trimStart=start;result.trimEnd=end;return result;
}
template<class Reader> std::optional<SampleStateValues> readSampleHost(Reader read){
  std::array<std::uint8_t,12> prefix{};
  auto exact=[&](std::uint8_t* p,std::size_t n){while(n){const int k=read(p,int(n));if(k<=0||std::size_t(k)>n)return false;p+=k;n-=k;}return true;};
  if(!exact(prefix.data(),prefix.size()))return {};
  std::size_t size=0;
  if(audio_detail::four(prefix,0,"RARA"))size=hostStateSize;
  else if(audio_detail::four(prefix,0,"RASA")&&getLE(prefix,4,4)>=2&&getLE(prefix,4,4)<=8){size=std::size_t(getLE(prefix,8,4));if(size<minSampleState||size>sampleStateCap)return {};}
  else return {};
  SampleState b(size);std::copy(prefix.begin(),prefix.end(),b.begin());
  if(!exact(b.data()+prefix.size(),size-prefix.size()))return {};
  std::uint8_t extra=0;if(read(&extra,1)!=0)return {};return decodeSampleState(b);
}
template<class Writer> bool writeSampleHost(SampleState b,Writer write){
  if(b.empty()||b.size()>sampleStateCap)return false;
  std::size_t pos=0;while(pos<b.size()){const auto rem=b.size()-pos;const int n=write(b.data()+pos,int(rem));if(n<=0||std::size_t(n)>rem)return false;pos+=std::size_t(n);}return true;
}
} // namespace rara
