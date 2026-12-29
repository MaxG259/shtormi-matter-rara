#include "SamplerCore.h"
#include <iostream>
#include <chrono>
#include <atomic>
#include <new>
#include <cstdlib>
#include <malloc.h>
std::atomic<unsigned long long> allocs{},frees{};
void* operator new(std::size_t n){if(auto p=std::malloc(n?n:1)){++allocs;return p;}throw std::bad_alloc();}
void operator delete(void* p)noexcept{if(p){++frees;std::free(p);}}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t align){if(auto p=_aligned_malloc(n?n:1,std::size_t(align))){++allocs;return p;}throw std::bad_alloc();}
void operator delete(void* p,std::align_val_t)noexcept{if(p){++frees;_aligned_free(p);}}
void operator delete(void* p,std::size_t,std::align_val_t align)noexcept{::operator delete(p,align);}
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
static unsigned long long threadCycles() noexcept {
  unsigned long long cycles=0;
#ifdef _WIN32
  QueryThreadCycleTime(GetCurrentThread(),&cycles);
#endif
  return cycles;
}
static unsigned processor() noexcept {
#ifdef _WIN32
  return GetCurrentProcessorNumber();
#else
  return ~0u;
#endif
}
using namespace rara;
int main(int argc,char** argv){
  constexpr int rate=48000,block=128;
  const std::string_view profile=argc>1?argv[1]:"mvp";
  if(profile!="mvp"&&profile!="full"&&profile!="mixed")return 2;
  const bool mixed=profile=="mixed",full=mixed||profile=="full";
  const int count=argc>2?std::clamp(std::atoi(argv[2]),100,225000):225000;
  auto a=std::make_shared<SampleAsset>();a->rate=rate;a->channels=2;a->frames=rate*2;a->samples.resize(std::size_t(a->frames)*2);
  for(unsigned n=0;n<a->frames;++n){a->samples[n*2]=float(.5*std::sin(2*std::numbers::pi*440*n/rate));a->samples[n*2+1]=a->samples[n*2]*.7f;}
  PlaybackView view{a,0,a->frames,69.,1,440.};auto p=defaults();p[pLoop]=1;p[pMix]=70;p[pDensity]=80;p[pSize]=250;p[pFreeze]=1;
  p[pFilterOn]=1;p[pTremOn]=p[pChorusOn]=p[pDelayOn]=p[pReverbOn]=1;p[pDelayFeedback]=50;
  if(full){
    p[pPitchMode]=1;p[pCorrOn]=p[pCrushOn]=p[pRadianceOn]=p[pPressureOn]=p[pExpansionOn]=p[pCeilingOn]=1;p[pCorrOS]=2;p[pCorrMidDrive]=18;p[pCorrSideDrive]=12;
    constexpr std::array sources{ModSource::velocity,ModSource::env2,ModSource::wheel,ModSource::lfo1};
    for(int n=0;n<modRouteCount;++n){
      p[routeSource(n)]=int(mixed?sources[n%sources.size()]:ModSource::lfo1);
      p[routeTarget(n)]=n;p[routeDepth(n)]=10;
    }
  }
  SamplerCore core;core.reset(rate,p);
  for(int n=0;n<16;++n)core.queue({0,mixed?n:0,48+n,mixed?63+4*n:100,MidiKind::noteOn});
  if(mixed)for(int n=0;n<16;++n)core.queue({0,n,0,8*n,MidiKind::modWheel});
  std::array<double,block> l{},r{};double* outputs[]{l.data(),r.data()};
  // Warm up outside the measured interval; all buffers remain allocated.
  for(int n=0;n<150;++n)core.render(outputs,2,block,&view,p);
  std::vector<double> times(count);int misses=0;double sum=0.;
  std::vector<unsigned long long> cycles(count);
  std::vector<unsigned> cpuIn(count),cpuOut(count);
  auto before=allocs.load();auto beforeFree=frees.load();
  auto wall=std::chrono::steady_clock::now();
  for(int n=0;n<count;++n){
    if(n%128==0){p[pMix]=n%256==0?70:55;p[pCutoff]=n%256==0?12000:3000;}
    cpuIn[n]=processor();
    const auto cpuStart=threadCycles();
    auto start=std::chrono::steady_clock::now();core.render(outputs,2,block,&view,p);times[n]=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    cycles[n]=threadCycles()-cpuStart;
    cpuOut[n]=processor();
    misses+=times[n]>=double(block)*1e6/rate;
    for(int i=0;i<block;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i])||std::abs(l[i])>1.||std::abs(r[i])>1.)return 5;sum+=l[i];}
    if(core.active()!=16||core.grainsActive()>maxGrains)return 6;
  }
  auto diff=allocs.load()-before,df=frees.load()-beforeFree;
  auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-wall).count();
  for(int n=0;n<count;++n)if(times[n]>=double(block)*1e6/rate)
    std::cout<<"late_block="<<n<<" us="<<times[n]<<" thread_cycles="<<cycles[n]<<" cpu_in="<<cpuIn[n]<<" cpu_out="<<cpuOut[n]<<"\n";
  std::sort(cycles.begin(),cycles.end());
  std::sort(times.begin(),times.end());const auto p99=times[std::min(count-1,int(count*.99))],p999=times[std::min(count-1,int(count*.999))];
  std::cout<<(mixed?"mixed":full?"full":"mvp")<<" 16 voices 128/48000, "<<count<<" blocks audio_seconds="<<double(count)*block/rate<<" wall_seconds="<<elapsed<<" p99_us="<<p99<<" p99.9_us="<<p999<<" max_us="<<times.back()<<" deadline_misses="<<misses<<" allocated="<<diff<<" freed="<<df<<" median_cycles="<<cycles[count/2]<<" max_cycles="<<cycles.back()<<" checksum="<<sum<<"\n";
  return diff||df?7:misses||p99>667.||p999>1333.?8:0;
}
