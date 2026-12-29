#include "SamplerCore.h"
#include "SampleState.h"
#include <iostream>
#include <atomic>
#include <new>
#include <cstdlib>
std::atomic<unsigned long long> allocs{},frees{};
void* operator new(std::size_t n){if(auto p=std::malloc(n?n:1)){++allocs;return p;}throw std::bad_alloc();}
void operator delete(void* p)noexcept{if(p){++frees;std::free(p);}}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
using namespace rara;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
int main(){
  auto p=defaults();ModEnvelope e;p[pModAttack]=10;p[pModDecay]=10;p[pModSustain]=25;p[pModRelease]=20;
  e.start(p);for(int i=0;i<480;++i)e.next(p,48000);CHECK(e.value>.999);
  for(int i=0;i<481;++i)e.next(p,48000);CHECK(std::abs(e.value-.25)<.001);
  e.release(p,48000);for(int i=0;i<960;++i)e.next(p,48000);CHECK(e.value==0.);
  ModMatrix m;m.reset();p[pMacro1]=50;p[routeSource(0)]=int(ModSource::macro1);p[routeTarget(0)]=int(ModTarget::tune);p[routeDepth(0)]=100;
  p[routeSource(1)]=int(ModSource::wheel);p[routeTarget(1)]=int(ModTarget::tune);p[routeDepth(1)]=-50;
  m.begin(p,48000);m.next();CHECK(m.evaluate(0.,0.,1.).get(ModTarget::tune)==0.);
  CHECK(m.evaluate(0.,0.,0.).get(ModTarget::tune)==.5);
  p[routeSource(1)]=int(ModSource::lfo1);p[routeTarget(1)]=int(ModTarget::density);p[routeDepth(1)]=100;
  p[pLfo1Rate]=1;m.reset();m.begin(p,48000);for(int i=0;i<=12000;++i)m.next();CHECK(m.evaluate(0.,0.,0.).get(ModTarget::density)>.999);
  // Interleave shared and voice-specific edges, including the same destination.
  p=defaults();p[pMacro1]=50;
  for(int n=0;n<8;++n){
    p[routeSource(n)]=int(std::array{ModSource::velocity,ModSource::macro1,ModSource::wheel,ModSource::env2}[n%4]);
    p[routeTarget(n)]=int(ModTarget::mix);p[routeDepth(n)]=10;
  }
  m.begin(p,48000);m.next();
  CHECK(m.perVoice(ModTarget::mix)&&!m.perVoice(ModTarget::tune));
  CHECK(std::abs(m.evaluate(.25,.75,1.).get(ModTarget::mix)-.5)<1e-12);
  CHECK(std::abs(m.evaluate(.5,.25,0.).get(ModTarget::mix)-.25)<1e-12);
  auto asset=std::make_shared<SampleAsset>();asset->rate=48000;asset->channels=1;asset->frames=48000;asset->samples.resize(48000);
  for(unsigned i=0;i<48000;++i)asset->samples[i]=float(.5*std::sin(2*std::numbers::pi*440*i/48000.));
  PlaybackView view{asset,0,48000,69.,1};std::array<double,1024> l{},r{};double* out[]{l.data(),r.data()};
  SamplerCore core;auto render=[&](int n=128){core.render(out,2,n,&view,p);};
  p=defaults();p[pVoiceMode]=2;p[pGlide]=100;p[pLoop]=1;p[pAttack]=0;p[pRelease]=0;core.reset(48000,p);
  core.queue({0,0,69,127,MidiKind::noteOn});render();CHECK(core.active()==1&&core.voiceNote(0)==69&&std::abs(core.voiceStep(0)-1.)<1e-6);
  core.queue({0,0,81,127,MidiKind::noteOn});render();CHECK(core.active()==1&&core.voiceNote(0)==81&&core.voiceStep(0)>1.&&core.voiceStep(0)<1.2);
  for(int i=0;i<60;++i)render();CHECK(core.voiceStep(0)>1.98);
  core.queue({0,0,81,0,MidiKind::noteOff});render();CHECK(core.voiceNote(0)==69&&core.active()==1);
  core.queue({0,0,69,0,MidiKind::noteOff});render();CHECK(core.active()==0);
  p[pVoiceMode]=1;p[pGlide]=0;core.reset(48000,p);core.queue({0,0,60,127,MidiKind::noteOn});core.queue({32,1,72,100,MidiKind::noteOn});render();CHECK(core.active()==1&&core.voiceNote(0)==72);
  core.queue({0,1,0,0,MidiKind::allOff});render();CHECK(core.active()==1&&core.voiceNote(0)==60);
  core.queue({0,0,0,0,MidiKind::allOff});render();CHECK(core.active()==0);
  p[pVoiceMode]=0;p[routeSource(0)]=int(ModSource::wheel);p[routeTarget(0)]=int(ModTarget::tune);p[routeDepth(0)]=100;core.reset(48000,p);
  core.queue({0,0,69,127,MidiKind::noteOn});core.queue({0,1,69,127,MidiKind::noteOn});core.queue({0,0,0,127,MidiKind::modWheel});
  for(int i=0;i<30;++i)render();CHECK(core.active()==2&&core.voiceStep(0)>1.99&&std::abs(core.voiceStep(1)-1.)<.001);
  p[pMix]=70;p[pFilterOn]=1;
  for(int n=1;n<modRouteCount;++n){p[routeSource(n)]=int(ModSource::lfo1);p[routeTarget(n)]=n;p[routeDepth(n)]=100;}
  auto a=allocs.load(),d=frees.load();for(int i=0;i<32;++i){render(1024);for(auto x:l)CHECK(std::isfinite(x)&&std::abs(x)<=1.);}
  CHECK(allocs.load()==a&&frees.load()==d);
  auto state=encodeSampleState(34.,false,{},p);auto recovered=decodeSampleState(state);CHECK(recovered&&recovered->params[routeSource(0)]==double(int(ModSource::wheel))&&recovered->params[routeDepth(7)]==100);
  auto corrupt=state;putLE(corrupt,sampleHeaderV2+(routeSource(0)-1)*8,std::bit_cast<std::uint64_t>(1.5),8);putLE(corrupt,corrupt.size()-4,checksum(std::span<const std::uint8_t>(corrupt).first(corrupt.size()-4)),4);CHECK(!decodeSampleState(corrupt));
  std::cout<<"PASS ADSR2, LFO, summed routes, mono/legato fallback/panic, glide, CC1 channel isolation, bounded render/no allocations, state v5\n";
}
