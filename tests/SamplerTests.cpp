#include "SamplerCore.h"
#include "SampleState.h"
#include <iostream>
#include <chrono>
#include <atomic>
#include <new>
#include <cstdlib>
#include <limits>
std::atomic<std::uint64_t> allocs{0},frees{0};
void* operator new(std::size_t n){if(auto* p=std::malloc(n?n:1)){++allocs;return p;}throw std::bad_alloc();}
void operator delete(void* p)noexcept{if(p){++frees;std::free(p);}}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
using namespace rara;
Asset makeTone(unsigned rate=44100,unsigned ch=2){
 auto a=std::make_shared<SampleAsset>();a->rate=rate;a->channels=ch;a->frames=rate*2;a->samples.resize(std::size_t(a->frames)*ch);
 for(std::size_t f=0;f<a->frames;++f){float x=float(.8*std::sin(2*std::numbers::pi*440*f/rate));for(unsigned c=0;c<ch;++c)a->samples[f*ch+c]=c?x*.5f:x;}
 buildWaveform(*a);return a;
}
template<class T>int crossings(const T& x,int n){int count=0;for(int i=1;i<n;++i)if(x[i-1]<0&&x[i]>=0)++count;return count;}
int main(){
  CHECK(wrapCursor(-1e-14,0.,96000.)<96000.);
  CHECK(wrapCursor(-.5,0.,96000.)==95999.5);
  CHECK(wrapCursor(10.,2.,10.)==2.);
  auto a=makeTone();PlaybackView view{a,0,a->frames,69.,1};
  SamplerCore core,second;Params p=defaults();p[pAttack]=p[pDecay]=p[pRelease]=0;p[pSustain]=100;p[pGain]=100;
  CHECK(std::abs(ratioFor(44100.,48000.,81,69.,0.)-1.8375)<1e-12);
  std::array<double,8192> l{},r{},other{},otherR{};double* outputs[]{l.data(),r.data()},*out2[]{other.data(),otherR.data()};
  // Compare batched grains against one-frame rendering across MIDI and trim boundaries.
  for(unsigned channels:{1u,2u})for(unsigned length:{1u,13u,4096u})for(int reverse:{0,1}){
    auto source=makeTone(48000,channels);
    PlaybackView region{source,11,11+length,69.,2};
    auto q=p;q[pMix]=100.;q[pReverse]=reverse;q[pLoop]=1.;q[pDensity]=80.;
    q[pGrSpacing]=25.;q[pSize]=10.;q[pGrAttack]=17.;q[pGrHold]=40.;q[pRelease]=1.;
    core.reset(48000.,q);second.reset(48000.,q);
    const MidiEvent events[]={{0,0,69,120,MidiKind::noteOn},{13,0,76,100,MidiKind::noteOn},
      {517,0,69,0,MidiKind::noteOff},{733,0,76,0,MidiKind::allOff},{734,0,57,127,MidiKind::noteOn}};
    for(auto e:events)core.queue(e);
    core.render(outputs,2,1024,&region,q);
    for(int f=0;f<1024;++f){
      for(auto e:events)if(e.offset==f){e.offset=0;second.queue(e);}
      double* single[]{other.data()+f,otherR.data()+f};
      second.render(single,2,1,&region,q);
      CHECK(std::abs(l[f]-other[f])<1e-10&&std::abs(r[f]-otherR[f])<1e-10);
    }
    CHECK(core.grainsActive()==second.grainsActive());
  }
  core.reset(48000.,p);core.queue({32,0,69,127,MidiKind::noteOn});
  auto an=allocs.load(),fn=frees.load();core.render(outputs,2,8192,&view,p);
  CHECK(allocs.load()==an&&frees.load()==fn);CHECK(core.active()==1);
  CHECK(std::all_of(l.begin(),l.begin()+32+corrosionLatency,[](double v){return v==0.;}));
  CHECK(crossings(l,8192)>=74&&crossings(l,8192)<=75);
  for(unsigned i=100;i<500;++i)CHECK(std::abs(r[i]-.5*l[i])<1e-7);
  core.queue({0,0,69,0,MidiKind::noteOff});core.render(outputs,2,128,&view,p);CHECK(core.active()==0&&std::all_of(l.begin()+corrosionLatency,l.begin()+128,[](double v){return v==0.;}));
  core.reset(48000.,p);core.queue({0,0,81,127,MidiKind::noteOn});core.render(outputs,2,8192,&view,p);CHECK(crossings(l,8192)>=149&&crossings(l,8192)<=151);
  core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.queue({0,0,0,16383,MidiKind::bend});core.render(outputs,2,8192,&view,p);CHECK(crossings(l,8192)>=80&&crossings(l,8192)<=85);
  auto shifted=view;shifted.root=81.;shifted.epoch=2;core.reset(48000.,p);core.queue({0,0,81,127,MidiKind::noteOn});core.render(outputs,2,8192,&shifted,p);CHECK(crossings(l,8192)>=74&&crossings(l,8192)<=75);
  // One-shot extent and trim; switch asset at a block boundary without retaining raw pointers.
  auto shortView=view;shortView.trimStart=0;shortView.trimEnd=400;shortView.epoch=3;
  core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,1024,&shortView,p);
  CHECK(std::all_of(l.begin()+500,l.begin()+1024,[](double v){return std::abs(v)<1e-10;}));
  core.render(outputs,2,128,&view,p);CHECK(core.active()==0);
  // Time multiplier forces the independent transport and scales one-shot duration.
  p[pAttack]=p[pDecay]=p[pRelease]=0.;p[pSustain]=100.;p[pGain]=100.;p[pMix]=0.;
  p[pTimeMult]=2.;core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});
  core.render(outputs,2,8192,&view,p);
  CHECK(crossings(l,8192)>=74&&crossings(l,8192)<=75);
  p[pTimeMult]=2.;core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});
  core.render(outputs,2,600,&shortView,p);CHECK(std::any_of(l.begin()+500,l.begin()+600,[](double v){return std::abs(v)>.001;}));
  p[pTimeMult]=1.;core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,600,&shortView,p);
  CHECK(std::all_of(l.begin()+500,l.begin()+600,[](double v){return std::abs(v)<1e-8;}));
  p[pTimeMult]=1.;
  // Deliberately discontinuous endpoints: crossfade should avoid a large seam.
  auto ramp=std::make_shared<SampleAsset>();ramp->rate=48000;ramp->channels=1;ramp->frames=400;ramp->samples.resize(400);
  for(unsigned i=0;i<400;++i)ramp->samples[i]=float(-.7+1.4*i/399.);
  PlaybackView loop{ramp,0,400,69.,4};p[pLoop]=1;p[pCrossfade]=2.;
  core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,2048,&loop,p);
  CHECK(std::all_of(l.begin(),l.begin()+corrosionLatency,[](double v){return v==0.;})&&std::abs(l[corrosionLatency])>.1);
  double jump=0.;for(int i=corrosionLatency+1;i<2048;++i)jump=std::max(jump,std::abs(l[i]-l[i-1]));CHECK(jump<.02);
  // 16 voice bound, deterministic steal and channel panic.
  core.reset(48000.,p);for(int i=0;i<20;++i)core.queue({0,0,48+i,127,MidiKind::noteOn});core.render(outputs,2,128,&view,p);CHECK(core.active()==16);
  core.queue({4,0,0,0,MidiKind::allOff});core.render(outputs,2,128,&view,p);CHECK(core.active()==0&&std::all_of(l.begin()+4+corrosionLatency,l.begin()+128,[](double v){return v==0.;}));
  p[pLoop]=0;p[pAttack]=20;p[pDecay]=20;p[pSustain]=50;p[pRelease]=20;
  core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,128,&view,p);CHECK(std::abs(l[10])<.01);
  core.queue({0,0,69,0,MidiKind::noteOff});core.render(outputs,2,2048,&view,p);CHECK(core.active()==0);
  // Granular deterministic render with frozen scan, but live grains and evolving audio.
  p=defaults();p[pGain]=100;p[pAttack]=p[pDecay]=p[pRelease]=0;p[pMix]=100;p[pFreeze]=1;p[pPosition]=30;p[pSpray]=12;p[pSpread]=60;p[pRandom]=40;
  core.reset(48000.,p);second.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});second.queue({0,0,69,127,MidiKind::noteOn});
  an=allocs.load();fn=frees.load();core.render(outputs,2,8192,&view,p);second.render(out2,2,8192,&view,p);CHECK(allocs.load()==an&&frees.load()==fn);
  CHECK(l==other&&r==otherR&&core.grainsActive()>0&&std::any_of(l.begin()+200,l.end(),[](double v){return std::abs(v)>.001;}));
  const auto frozen=core.scan(0);core.render(outputs,2,128,&view,p);CHECK(core.scan(0)==frozen);
  p[pFreeze]=0;p[pReverse]=1;core.render(outputs,2,128,&view,p);CHECK(core.scan(0)<frozen);
  // Time multiplier and wave spacing scale granular scan while preserving grain pitch.
  p[pPosition]=0.;p[pReverse]=0;p[pTimeMult]=2.;p[pWaveSpacing]=50.;p[pFreeze]=0;
  core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,128,&view,p);
  const auto slowScan=core.scan(0);CHECK(slowScan>view.trimStart&&slowScan-view.trimStart<32.);
  // Key-to mode 1 selects the requested sample position across MIDI 60..84.
  p[pFreeze]=1.;p[pTimeMult]=1.;p[pGrKey]=1.;p[pPosition]=0.;core.reset(48000.,p);core.queue({0,0,84,127,MidiKind::noteOn});
  core.render(outputs,2,1,&view,p);CHECK(core.scan(0)==view.trimEnd-1);
  auto regionAsset=std::make_shared<SampleAsset>(*view.asset);regionAsset->regions={0,regionAsset->rate/2,regionAsset->rate};
  PlaybackView regionView{regionAsset,0,regionAsset->frames,69.,view.epoch+1};p[pGrKey]=2.;
  core.reset(48000.,p);core.queue({0,0,61,127,MidiKind::noteOn});core.render(outputs,2,1,&regionView,p);
  CHECK(core.scan(0)==regionAsset->rate/2);
  p[pGrKey]=0.;
  // Grain spacing lengthens the spawn interval without changing grain size.
  p[pMix]=100.;p[pDensity]=40.;p[pSize]=250.;p[pFreeze]=1.;p[pGrSpacing]=100.;
  core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,4800,&view,p);
  const auto normalSpacing=core.grainsActive();
  p[pGrSpacing]=200.;core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,4800,&view,p);
  CHECK(core.grainsActive()<normalSpacing);
  p[pGrSpacing]=100.;
  // Both engines run; endpoint switches smooth (no reset) and output finite.
  p[pReverse]=0;p[pMix]=0;core.render(outputs,2,1024,&view,p);CHECK(core.active()==1);CHECK(std::all_of(l.begin(),l.begin()+1024,[](double v){return std::isfinite(v)&&std::abs(v)<=1.;}));
  p[pMix]=50;core.render(outputs,2,1024,&view,p);CHECK(core.active()==1);
  // Max-density stress: 16 voices x 80 grains/s x .25 s exceeds the shared cap.
  p[pMix]=100;p[pDensity]=80;p[pSize]=250;p[pFreeze]=1;p[pPosition]=20;
  core.reset(48000.,p);for(int i=0;i<16;++i)core.queue({0,0,48+i,127,MidiKind::noteOn});
  std::array<double,300> micros{};an=allocs.load();fn=frees.load();
  for(auto& us:micros){auto t=std::chrono::steady_clock::now();core.render(outputs,2,128,&view,p);us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();CHECK(core.grainsActive()<=maxGrains);CHECK(std::all_of(l.begin(),l.begin()+128,[](double v){return std::isfinite(v)&&std::abs(v)<=1.;}));}
  CHECK(allocs.load()==an&&frees.load()==fn);CHECK(core.dropped()>0&&core.active()==16);
  core.queue({0,0,0,0,MidiKind::allOff});core.render(outputs,2,128,&view,p);CHECK(core.active()==0&&core.grainsActive()==0);
  auto sorted=micros;std::sort(sorted.begin(),sorted.end());std::cout<<"300x 128/48k max density: p99="<<sorted[296]<<" us, max="<<sorted.back()<<" us (diagnostic, not 10min gate)\n";
  // State recall between queueing and render may not swallow the first new note.
  core.queue({0,0,69,127,MidiKind::noteOn});core.restored(48000.,p);core.render(outputs,2,128,&view,p);CHECK(core.active()==1);
  p[pPosition]=100;p[pFreeze]=1;core.reset(48000.,p);core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,128,&view,p);CHECK(core.scan(0)==view.trimEnd-1);
  // Corrupt input and event flood fail silent; independent core has no stale voices.
  core.reset(96000.,p);for(std::size_t i=0;i<maxEvents+1;++i)core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,128,&view,p);CHECK(core.active()==0);
  core.queue({0,0,69,127,MidiKind::noteOn});core.render(outputs,2,64,&view,p,false);CHECK(core.active()==0);
  // Version 3 manual root and all automation parameters roundtrip; version 2 and v1 migrate.
  AssetSnapshot s{a,ImportStatus::ready,DecodeError::none,1,100,10000};s.manual=ManualRoot{67,-24};p[pReverse]=1;p[pTune]=55;
  auto state=encodeSampleState(42.,true,s,p);auto restored=decodeSampleState(state);
  CHECK(restored&&restored->manual&&restored->manual->midi==67&&restored->manual->cents==-24&&restored->params[pGain]==42.&&restored->params[pTune]==55.&&restored->params[pReverse]==1.);
  auto old=state;old.erase(old.begin()+sampleHeaderV2,old.begin()+sampleStateHeader);putLE(old,4,2,4);putLE(old,8,old.size(),4);putLE(old,44,0,4);putLE(old,old.size()-4,checksum(std::span<const std::uint8_t>(old).first(old.size()-4)),4);
  auto v2=decodeSampleState(old);CHECK(v2&&v2->asset&&v2->asset->samples==a->samples&&!v2->manual&&v2->params[pMix]==0.&&v2->gain==42.);
  auto v1=decodeSampleState(encodeHost(41.,false));CHECK(v1&&v1->params[pGain]==41.&&v1->params[pDensity]==20.);
  auto invalid=state;putLE(invalid,sampleHeaderV2+(pMix-1)*8,std::bit_cast<std::uint64_t>(101.),8);putLE(invalid,invalid.size()-4,checksum(std::span<const std::uint8_t>(invalid).first(invalid.size()-4)),4);CHECK(!decodeSampleState(invalid));
  AssetService service;service.restore(a,100,10000,ManualRoot{67,-24});auto* v=service.acquireAudio();CHECK(v&&std::abs(v->root-66.76)<.001);service.releaseAudio();auto snap=service.snapshot();CHECK(service.setManual({},snap.revision));CHECK(!service.snapshot().manual);CHECK(service.clearSample()&&!service.snapshot().asset);
  std::cout<<"PASS classic stereo/pitch/root/bend/trim/loop/ADSR/16 voices, deterministic granular/freeze/reverse/spread/mix/cap/panic/no alloc, state v1/v2/v3\n";
}
