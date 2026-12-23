#include "PitchAnalyzer.h"
#include <iostream>
#include <random>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
rara::SampleAsset tone(double hz,unsigned rate,double cents=0.,bool harmonic=false) {
  rara::SampleAsset a;a.rate=rate;a.channels=1;a.frames=rate;a.samples.resize(a.frames);
  hz*=std::pow(2.,cents/1200.);
  for(std::size_t n=0;n<a.samples.size();++n){const double p=2.*std::numbers::pi*hz*n/rate;a.samples[n]=float(.5*std::sin(p)+(harmonic?.22*std::sin(2*p)+.14*std::sin(3*p):0));}
  return a;
}
int main(){
  double worst=0.;int stable=0;for(auto rate:{22050u,44100u,48000u,96000u,88200u})for(auto hz:{55.,110.,261.625565,440.,880.})for(bool harmonic:{false,true}){
    auto a=tone(hz,rate,17.,harmonic);auto est=rara::analyzePitch(a,0,a.frames);
    CHECK(est.certain);const auto error=std::abs(1200.*std::log2(est.hz/(hz*std::pow(2.,17./1200.))));worst=std::max(worst,error);++stable;CHECK(error<5.);
    CHECK(est.confidence>=.8);
  }
  auto a=tone(440.,48000);auto p=rara::analyzePitch(a,0,a.frames);CHECK(p.certain&&p.midi==69&&std::abs(p.cents)<5.);
  std::fill(a.samples.begin(),a.samples.end(),0.f);CHECK(!rara::analyzePitch(a,0,a.frames).certain);
  std::mt19937 rng(7);std::uniform_real_distribution<float> d(-.6,.6);for(auto& v:a.samples)v=d(rng);
  CHECK(!rara::analyzePitch(a,0,a.frames).certain);
  auto change=tone(440.,48000);auto e=tone(293.6648,48000);
  std::copy(e.samples.begin()+e.frames/2,e.samples.end(),change.samples.begin()+change.frames/2);
  CHECK(!rara::analyzePitch(change,0,change.frames).certain);
  auto stereo=tone(440.,44100);auto mono=stereo.samples;stereo.channels=2;stereo.samples.resize(mono.size()*2);
  for(std::size_t i=0;i<mono.size();++i){stereo.samples[2*i]=mono[i];stereo.samples[2*i+1]=-mono[i];}
  CHECK(!rara::analyzePitch(stereo,0,stereo.frames).certain); // anti-phase must not report a misleading pitch
  CHECK(!rara::analyzePitch(change,0,4).certain);
  int uncertain=0;
  for(int i=0;i<10;++i){auto n=tone(440.,44100);for(auto& x:n.samples)x=d(rng);if(!rara::analyzePitch(n,0,n.frames).certain)++uncertain;}
  for(int i=0;i<10;++i){auto c=tone(330.+i*11,48000);auto b=tone((330.+i*11)*1.5,48000);for(unsigned j=0;j<c.frames;++j)c.samples[j]+=b.samples[j];if(!rara::analyzePitch(c,0,c.frames).certain)++uncertain;}
  CHECK(uncertain>=18);std::cout<<"PASS "<<stable<<" labeled synthetic tones, worst "<<worst<<" cents; ambiguous "<<uncertain<<"/20 uncertain plus silence, changing pitch, antiphase, too short\n";
}
