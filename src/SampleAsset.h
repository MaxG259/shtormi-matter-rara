#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace rara {
inline constexpr std::size_t sourceCap=1024u*1024u*1024u, decodedCap=480u*1024u*1024u;
inline constexpr std::uint32_t secondsCap=600;
inline constexpr std::size_t waveformBins=192;
inline constexpr std::size_t maxSampleMarkers=1024;
struct SampleAsset {
  std::uint32_t rate=0, channels=0, frames=0;
  std::vector<float> samples; // interleaved, immutable after publication
  std::array<float,waveformBins> peaks{};
  std::vector<std::uint32_t> transients, regions;
};
using Asset=std::shared_ptr<const SampleAsset>;
inline bool validShape(std::uint32_t rate,std::uint32_t ch,std::uint32_t frames) noexcept {
  return rate>=22050 && rate<=96000 && (ch==1||ch==2) && frames>0 &&
    std::uint64_t(frames)<=std::uint64_t(rate)*secondsCap &&
    std::uint64_t(frames)*ch<=decodedCap/sizeof(float);
}
inline bool validAsset(const SampleAsset& a) noexcept {
  return validShape(a.rate,a.channels,a.frames) && a.samples.size()==std::size_t(a.frames)*a.channels &&
    std::all_of(a.samples.begin(),a.samples.end(),[](float v){return std::isfinite(v);});
}
inline void buildWaveform(SampleAsset& a) {
  a.peaks.fill(0);
  a.transients.clear();
  const auto window=std::max<std::uint32_t>(1,a.rate/200); // 5 ms attack envelope
  for(std::size_t f=0;f<a.frames;++f) {
    auto bin=f*waveformBins/a.frames;
    float level=0.f;
    for(std::uint32_t c=0;c<a.channels;++c)
      level=std::max(level,std::abs(a.samples[f*a.channels+c]));
    a.peaks[bin]=std::max(a.peaks[bin],std::min(1.f,level));
  }
  float previous=0.f;
  for(std::uint32_t first=0;first<a.frames && a.transients.size()<maxSampleMarkers;first+=window) {
    const auto last=std::min<std::uint32_t>(a.frames,first+window);
    float peak=0.f;
    for(auto f=first;f<last;++f)
      for(std::uint32_t c=0;c<a.channels;++c)peak=std::max(peak,std::abs(a.samples[std::size_t(f)*a.channels+c]));
    if(peak>=.015f && (previous<.008f || peak>previous*2.5f))a.transients.push_back(first);
    previous=peak;
  }
}
inline double snapGrainStart(const SampleAsset& a,double position,std::uint32_t start,std::uint32_t end,
                             int mode,double holdMs) noexcept {
  if((mode!=1&&mode!=2)||!std::isfinite(position)||!std::isfinite(holdMs)||holdMs<0.||!a.rate)return position;
  start=std::min(start,a.frames);end=std::min(end,a.frames);
  if(start>=end)return position;
  const auto& markers=mode==1?a.regions:a.transients;
  auto it=std::upper_bound(markers.begin(),markers.end(),position,
    [](double value,std::uint32_t marker){return value<double(marker);});
  if(it==markers.begin())return position;
  const auto marker=*--it;
  if(marker<start||marker>=end)return position;
  return position-double(marker)<=double(a.rate)*holdMs*.001 ? double(marker):position;
}
enum class DecodeError { none, io, malformed, unsupported, limit, nonfinite };
struct DecodeResult { Asset asset; DecodeError error=DecodeError::malformed; };
namespace audio_detail {
using Bytes=std::span<const std::uint8_t>;
inline bool four(Bytes b,std::size_t p,const char* s) noexcept {
  return p<=b.size() && b.size()-p>=4 && std::equal(s,s+4,b.begin()+p);
}
inline std::uint64_t number(Bytes b,std::size_t p,unsigned n,bool be) noexcept {
  std::uint64_t v=0;for(unsigned i=0;i<n;++i)v|=std::uint64_t(b[p+i])<<(8*(be?n-1-i:i));return v;
}
inline std::optional<std::uint32_t> extendedRate(Bytes b,std::size_t p) noexcept {
  auto exp=number(b,p,2,true);auto mant=number(b,p+2,8,true);
  if((exp&0x8000)||!exp||exp>=0x7fff||!(mant>>63))return {};
  auto d=std::ldexp(double(mant),int(exp)-16383-63);
  if(!std::isfinite(d)||d<22050||d>96000||std::abs(d-std::round(d))>1e-6)return {};
  return std::uint32_t(std::round(d));
}
}
inline DecodeResult decodeAudio(std::span<const std::uint8_t> b) {
  using namespace audio_detail;
  auto fail=[](DecodeError e){return DecodeResult{nullptr,e};};
  if(b.size()>sourceCap)return fail(DecodeError::limit);
  if(b.size()<12)return fail(DecodeError::malformed);
  const bool wav=four(b,0,"RIFF")&&four(b,8,"WAVE");
  const bool aiff=four(b,0,"FORM")&&(four(b,8,"AIFF")||four(b,8,"AIFC"));
  const bool aifc=aiff&&four(b,8,"AIFC");
  if(!wav&&!aiff)return fail(DecodeError::unsupported);
  const auto container=number(b,4,4,aiff);
  if(container+8!=b.size())return fail(DecodeError::malformed);
  Bytes fmt{},data{},cue{};
  bool seenFormat=false,seenData=false,seenCue=false;
  for(std::size_t p=12;p<b.size();) {
    if(b.size()-p<8)return fail(DecodeError::malformed);
    auto n=number(b,p+4,4,aiff);
    if(n>b.size()-p-8 || n+(n&1)>b.size()-p-8)return fail(DecodeError::malformed);
    auto chunk=b.subspan(p+8,std::size_t(n));
    if(four(b,p,wav?"fmt ":"COMM")) { if(seenFormat)return fail(DecodeError::malformed);fmt=chunk;seenFormat=true; }
    if(four(b,p,wav?"data":"SSND")) { if(seenData)return fail(DecodeError::malformed);data=chunk;seenData=true; }
    if(wav&&four(b,p,"cue ")) { if(seenCue)return fail(DecodeError::malformed);cue=chunk;seenCue=true; }
    p+=8+std::size_t(n+(n&1));
  }
  if(!seenFormat||!seenData)return fail(DecodeError::malformed);
  unsigned channels=0,bits=0;std::uint32_t rate=0,frames=0;
  bool floating=false,be=aiff, unsigned8=false;
  if(wav) {
    if(fmt.size()<16)return fail(DecodeError::malformed);
    auto format=number(fmt,0,2,false);channels=unsigned(number(fmt,2,2,false));rate=std::uint32_t(number(fmt,4,4,false));
    bits=unsigned(number(fmt,14,2,false));
    // Canonical PCM/IEEE float plus WAVE_FORMAT_EXTENSIBLE with matching valid bits.
    if(format==0xfffe) {
      constexpr std::array<std::uint8_t,12> guidTail{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
      if(fmt.size()<40||number(fmt,16,2,false)<22||number(fmt,18,2,false)!=bits||
          !std::equal(guidTail.begin(),guidTail.end(),fmt.begin()+28))return fail(DecodeError::unsupported);
      format=number(fmt,24,4,false);
    }
    if(format!=1&&format!=3)return fail(DecodeError::unsupported);
    floating=format==3;unsigned8=!floating&&bits==8;
    if((floating?(bits!=32&&bits!=64):(bits!=8&&bits!=16&&bits!=24&&bits!=32))||channels<1||channels>2)return fail(DecodeError::unsupported);
    auto frameBytes=channels*(bits/8);
    if(number(fmt,12,2,false)!=frameBytes||number(fmt,8,4,false)!=std::uint64_t(rate)*frameBytes||data.size()%frameBytes)return fail(DecodeError::malformed);
    frames=std::uint32_t(data.size()/frameBytes);
  } else {
    if(fmt.size()<(aifc?22u:18u)||data.size()<8)return fail(DecodeError::malformed);
    channels=unsigned(number(fmt,0,2,true));frames=std::uint32_t(number(fmt,2,4,true));bits=unsigned(number(fmt,6,2,true));
    auto sr=extendedRate(fmt,8);if(!sr)return fail(DecodeError::unsupported);rate=*sr;
    if(aifc) {
      if(fmt.size()<23)return fail(DecodeError::malformed);
      const auto nameBytes=std::size_t(1)+fmt[22];
      if(22+nameBytes+(nameBytes&1u)!=fmt.size())return fail(DecodeError::malformed);
      if(four(fmt,18,"sowt"))be=false;
      else if(four(fmt,18,"fl32")||four(fmt,18,"FL32")){floating=true;if(bits!=32)return fail(DecodeError::malformed);}
      else if(four(fmt,18,"fl64")||four(fmt,18,"FL64")){floating=true;if(bits!=64)return fail(DecodeError::malformed);}
      else if(!four(fmt,18,"NONE"))return fail(DecodeError::unsupported);
    }
    if((floating?(bits!=32&&bits!=64):(bits!=8&&bits!=16&&bits!=24&&bits!=32))||channels<1||channels>2)return fail(DecodeError::unsupported);
    auto offset=number(data,0,4,true);
    if(offset>data.size()-8)return fail(DecodeError::malformed);
    data=data.subspan(8+std::size_t(offset));
    if(std::uint64_t(frames)*channels*(bits/8)!=data.size())return fail(DecodeError::malformed);
  }
  if(!validShape(rate,channels,frames))return fail(DecodeError::limit);
  auto a=std::make_shared<SampleAsset>();
  a->rate=rate;a->channels=channels;a->frames=frames;a->samples.resize(std::size_t(frames)*channels);
  if(seenCue) {
    if(cue.size()<4)return fail(DecodeError::malformed);
    const auto count=number(cue,0,4,false);
    if(count>maxSampleMarkers||count>(cue.size()-4)/24||4+count*24!=cue.size())return fail(DecodeError::malformed);
    a->regions.reserve(std::size_t(count));
    for(std::size_t i=0;i<count;++i) {
      const auto p=4+i*24;
      if(!four(cue,p+8,"data"))continue;
      const auto frame=number(cue,p+20,4,false);
      if(frame<frames)a->regions.push_back(std::uint32_t(frame));
    }
    std::sort(a->regions.begin(),a->regions.end());
    a->regions.erase(std::unique(a->regions.begin(),a->regions.end()),a->regions.end());
  }
  const unsigned bytes=bits/8;
  for(std::size_t i=0;i<a->samples.size();++i) {
    auto raw=number(data,i*bytes,bytes,be); double v=0;
    if(floating)v=bits==32?double(std::bit_cast<float>(std::uint32_t(raw))):std::bit_cast<double>(raw);
    else if(unsigned8)v=(double(raw)-128.)/128.;
    else {auto sign=std::uint64_t(1)<<(bits-1);v=(raw&sign?double(raw)-double(sign*2):double(raw))/double(sign);}
    if(!std::isfinite(v)||std::abs(v)>std::numeric_limits<float>::max())return fail(DecodeError::nonfinite);
    a->samples[i]=float(v);
  }
  buildWaveform(*a);
  return {a,DecodeError::none};
}
DecodeResult decodeMp3(std::span<const std::uint8_t> bytes);
DecodeResult decodeFlac(std::span<const std::uint8_t> bytes);
DecodeResult decodeFile(const std::filesystem::path& path);
} // namespace rara
