#pragma once
#include "SampleAsset.h"
#include <numbers>
namespace rara {
struct PitchEstimate {
  bool certain=false;
  int midi=60;
  double cents=0.,hz=0.,confidence=0.;
};
struct PitchCandidates {double yinHz=0.,mpmHz=0.,yinConfidence=0.,mpmConfidence=0.;};
inline double interpolateLag(const std::vector<double>& v,std::size_t p) noexcept {
  if(!p||p+1>=v.size())return double(p);
  const double a=v[p-1],b=v[p],c=v[p+1],den=a-2*b+c;
  if(std::abs(den)<1e-14)return double(p);
  return double(p)+std::clamp(.5*(a-c)/den,-.5,.5);
}
inline PitchCandidates comparePitchWindow(std::span<const double> x,double rate) {
  PitchCandidates result;
  const auto maxLag=std::size_t(std::ceil(rate/40.)),minLag=std::max<std::size_t>(2,std::size_t(std::floor(rate/2000.)));
  if(x.size()<2*maxLag+32)return result;
  const auto count=x.size()-maxLag;
  double rms=0;for(auto v:x)rms+=v*v;
  if(rms/x.size()<1e-9)return result;
  std::vector<double> yin(maxLag+1,1.),nsdf(maxLag+1,0.);
  double cumulative=0.;
  for(std::size_t lag=1;lag<=maxLag;++lag) {
    double d=0.,sum=0.,cross=0.;
    for(std::size_t i=0;i<count;++i){auto a=x[i],b=x[i+lag];auto delta=a-b;d+=delta*delta;sum+=a*a+b*b;cross+=a*b;}
    cumulative+=d;yin[lag]=cumulative>1e-20?d*lag/cumulative:1.;
    nsdf[lag]=sum>1e-20?2*cross/sum:0.;
  }
  std::size_t yi=0;
  for(std::size_t i=minLag;i<maxLag;++i) {
    if(yin[i]<.15){while(i+1<maxLag&&yin[i+1]<yin[i])++i;yi=i;break;}
  }
  if(yi){result.yinHz=rate/interpolateLag(yin,yi);result.yinConfidence=std::clamp(1.-yin[yi],0.,1.);}
  // MPM: ignore the initial positive lobe, then pick earliest peak near the strongest.
  std::size_t start=1;while(start<maxLag&&nsdf[start]>0.)++start;
  double strongest=0.;
  for(std::size_t i=std::max(start,minLag);i<maxLag;++i)
    if(nsdf[i]>=nsdf[i-1]&&nsdf[i]>nsdf[i+1])strongest=std::max(strongest,nsdf[i]);
  if(strongest>=.8)for(std::size_t i=std::max(start,minLag);i<maxLag;++i)
    if(nsdf[i]>=nsdf[i-1]&&nsdf[i]>nsdf[i+1]&&nsdf[i]>=strongest*.92){
      result.mpmHz=rate/interpolateLag(nsdf,i);result.mpmConfidence=std::clamp(nsdf[i],0.,1.);break;
    }
  return result;
}
inline PitchEstimate analyzePitch(const SampleAsset& asset,std::uint32_t start,std::uint32_t end) {
  PitchEstimate output;
  if(!validShape(asset.rate,asset.channels,asset.frames)||asset.samples.size()!=std::size_t(asset.frames)*asset.channels||start>=end||end>asset.frames)return output;
  // Bound analysis independently of the 10-minute asset. Box-average decimation is off RT.
  const unsigned step=std::max(1u,asset.rate/12000u);const double rate=double(asset.rate)/step;
  const std::size_t limit=4096,available=(end-start)/step;
  const auto size=std::min(limit,available);if(size<2*std::size_t(std::ceil(rate/40.))+32)return output;
  std::array<double,3> frequencies{};double confidence=1.;
  for(unsigned w=0;w<3;++w) {
    auto offset=std::size_t(start)+(available-size)*step*w/2;
    std::vector<double> x(size);double mean=0.;
    for(std::size_t i=0;i<size;++i){
      double sum=0.;
      for(unsigned d=0;d<step;++d)for(unsigned ch=0;ch<asset.channels;++ch)sum+=asset.samples[(offset+i*step+d)*asset.channels+ch];
      x[i]=sum/(step*asset.channels);mean+=x[i];
    }
    mean/=size;for(auto& v:x)v-=mean;
    auto c=comparePitchWindow(x,rate);
    if(c.yinConfidence<.85||c.mpmConfidence<.8||c.yinHz<=0||c.mpmHz<=0||
        std::abs(1200.*std::log2(c.yinHz/c.mpmHz))>20.)return output;
    frequencies[w]=std::sqrt(c.yinHz*c.mpmHz);
    // Do not confidently infer a missing fundamental from intervals/chords sharing
    // a subharmonic. A stable mono estimate must contain observable energy near f0.
    const double phase=2.*std::numbers::pi*frequencies[w]/rate;
    const double cd=std::cos(phase),sd=std::sin(phase);double co=1.,si=0.,re=0.,im=0.,energy=0.,weights=0.;
    for(std::size_t n=0;n<x.size();++n){const double weight=.5-.5*std::cos(2.*std::numbers::pi*n/(x.size()-1));
      re+=x[n]*co*weight;im+=x[n]*si*weight;energy+=x[n]*x[n]*weight;weights+=weight;
      const double next=co*cd-si*sd;si=si*cd+co*sd;co=next;}
    if(weights<=0.||energy<=1e-12||2.*std::hypot(re,im)/weights<.18*std::sqrt(energy/weights))return output;
    confidence=std::min({confidence,c.yinConfidence,c.mpmConfidence});
  }
  std::sort(frequencies.begin(),frequencies.end());
  if(1200.*std::log2(frequencies.back()/frequencies.front())>25.)return output;
  const double midi=69.+12.*std::log2(frequencies[1]/440.);
  const int nearest=int(std::round(midi));if(nearest<0||nearest>127)return output;
  return {true,nearest,(midi-nearest)*100.,frequencies[1],confidence};
}
} // namespace rara
