#include "SamplerCore.h"
#include "SampleState.h"
#include "ParameterHistory.h"
#include <iostream>
#include <atomic>
#include <cstdlib>
#include <new>
std::atomic<unsigned long long> allocs{},frees{};
void* operator new(std::size_t n){if(auto p=std::malloc(n?n:1)){++allocs;return p;}throw std::bad_alloc();}
void operator delete(void* p)noexcept{if(p){++frees;std::free(p);}}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
using namespace rara;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
int main(){
  for(unsigned n=0;n<orderCount;++n){auto order=decodeOrder(n);CHECK(encodeOrder(order)==n);for(auto x:order)CHECK(x!=FxModule::ceiling);}
  auto invalid=decodeOrder(0);invalid[1]=invalid[0];CHECK(!encodeOrder(invalid));
  auto p=defaults();auto swapped=decodeOrder(0);std::swap(swapped[4],swapped[5]);p[pFxOrder]=*encodeOrder(swapped);
  p[pCorrOn]=1;p[pCorrMidDrive]=20;p[pCrushOn]=1;p[pCrushBits]=5;p[pCrushRate]=4;p[pCeilingOn]=1;p[pCeilingThreshold]=-6;
  FxRack rack;rack.reset(48000,p);auto alloc=allocs.load(),free=frees.load();
  for(int i=0;i<20000;++i){
    if(i%500==0){p[pFxOrder]=(i%1000==0?0:orderCount-1);p[pCorrOS]=(i/500)%3;rack.begin(p,120);}
    auto y=rack.process({.8*std::sin(i*.1),.7*std::cos(i*.1)});
    CHECK(std::isfinite(y.l)&&std::isfinite(y.r)&&std::max(std::abs(y.l),std::abs(y.r))<=dbGain(-6)+1e-8);
  }
  CHECK(allocs.load()==alloc&&frees.load()==free&&rack.activeOrder()==orderCount-1);
  auto asset=std::make_shared<SampleAsset>();asset->rate=48000;asset->channels=2;asset->frames=96000;asset->samples.resize(std::size_t(asset->frames)*2);
  for(unsigned n=0;n<asset->frames;++n){asset->samples[n*2]=float(.5*std::sin(2*std::numbers::pi*440*n/48000.));asset->samples[n*2+1]=asset->samples[n*2]*.7f;}
  PlaybackView view{asset,0,asset->frames,69.,1,440.};
  p=defaults();p[pAttack]=p[pDecay]=p[pRelease]=0;p[pGain]=100;p[pPitchMode]=1;
  SamplerCore core;std::array<double,128> l{},r{};double* outputs[]{l.data(),r.data()};
  for(int note : {81,57}){
    const double expected=note==81?880.:220.;
    core.reset(48000,p);core.queue({0,0,note,127,MidiKind::noteOn});
    int crossings=0,first=-1,last=-1;double prev=0.;
    alloc=allocs.load();free=frees.load();
    for(int block=0;block<800;++block){core.render(outputs,2,128,&view,p);
      for(int i=0;i<128;++i){int n=block*128+i;if(std::abs(l[i])>.0001){if(first<0)first=n;last=n;}
        if(n>corrosionLatency+24000&&n<=corrosionLatency+72000&&prev<=0.&&l[i]>0.)++crossings;prev=l[i];CHECK(std::abs(r[i]-.7*l[i])<1e-7);}
    }
    std::cout<<"integrated note="<<note<<" crossings="<<crossings<<" duration="<<last-first+1<<"\n";
    CHECK(std::abs(1200.*std::log2(double(crossings)/expected))<=5.);CHECK(std::abs(double(last-first+1)/asset->frames-1.)<=.02);
    CHECK(allocs.load()==alloc&&frees.load()==free);
  }
  // A/B traversal while independent remains selected; safe mode change and 16 voices.
  p[pLoop]=1;p[pMix]=70;core.reset(48000,p);for(int n=0;n<16;++n)core.queue({0,0,48+n,100,MidiKind::noteOn});
  for(int block=0;block<100;++block){if(block==30)p[pPitchMode]=0;if(block==60)p[pPitchMode]=1;core.render(outputs,2,128,&view,p);for(double x:l)CHECK(std::isfinite(x)&&std::abs(x)<=1.);}
  CHECK(core.active()==16&&core.grainsActive()<=maxGrains);
  p[pFxOrder]=orderCount-1;auto state=encodeSampleState(34.,false,{},p);auto recovered=decodeSampleState(state);CHECK(recovered&&recovered->params[pPitchMode]==1.&&recovered->params[pFxOrder]==orderCount-1);
  ParameterHistory history;auto original=defaults(),edited=original;edited[pFxOrder]=orderCount-1;history.record(original,edited);
  edited[pGain]=7.; // unrelated host automation must survive
  auto undone=history.undo(edited);CHECK(undone&&undone->params[pFxOrder]==0.&&undone->params[pGain]==7.);
  auto redone=history.redo(undone->params);CHECK(redone&&redone->params[pFxOrder]==orderCount-1&&redone->params[pGain]==7.);
  redone->params[pFxOrder]=2;CHECK(!history.undo(redone->params)&&!history.canUndo());
  AssetService service([](const std::filesystem::path&){return DecodeResult{nullptr,DecodeError::unsupported};});service.restore(asset,0,asset->frames);auto beforeSample=service.snapshot();
  CHECK(service.trim(100,asset->frames-100,beforeSample.revision));auto trim=service.snapshot();
  CHECK(service.setManual(ManualRoot{69,12},trim.revision));auto editedSample=service.snapshot();history.recordSample(beforeSample,editedSample);
  auto undoAsset=history.undo(original,&editedSample);CHECK(undoAsset&&undoAsset->sample&&undoAsset->sample->start==0&&!undoAsset->sample->manual);
  CHECK(service.editSample(undoAsset->sample->start,undoAsset->sample->end,undoAsset->sample->manual,editedSample.revision));auto restoredSample=service.snapshot();
  auto redoAsset=history.redo(original,&restoredSample);CHECK(redoAsset&&redoAsset->sample&&redoAsset->sample->manual->cents==12);
  CHECK(!service.editSample(0,asset->frames,{},editedSample.revision)); // stale transaction cannot overwrite
  std::uint32_t seed=1,otherSeed=1;auto random=randomizeTexture(edited,seed);CHECK(random==randomizeTexture(edited,otherSeed)&&random[pGain]==edited[pGain]&&random[pFxOrder]==edited[pFxOrder]&&validParams(random));
  std::cout<<"PASS 9! order permutations, automated reorder/oversampling and fixed-last ceiling, independent pitch duration/accuracy/16 voices/state\n";
}
