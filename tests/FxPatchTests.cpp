#include "FxRack.h"
#include "PatchFile.h"
#include "SamplerCore.h"
#include <iostream>
#include <atomic>
#include <new>
#include <cstdlib>
std::atomic<std::uint64_t> allocs{0},frees{0};
void* operator new(std::size_t n){if(auto* p=std::malloc(n?n:1)){++allocs;return p;}throw std::bad_alloc();}
void operator delete(void* p)noexcept{if(p){++frees;std::free(p);}}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
using namespace rara;
double filterRms(int mode,double hz,double rate){
  auto p=defaults();p[pFilterOn]=1;p[pFilterMode]=mode;p[pCutoff]=1000;p[pResonance]=.707;p[pFilterMix]=100;
  TptFilter state;FilterControls controls;controls.reset(rate,p);double sum=0;unsigned n=unsigned(rate/2);
  for(unsigned i=0;i<n;++i){auto x=std::sin(2*std::numbers::pi*hz*i/rate);auto out=state.process({x,x},controls.next());if(i>=n/2)sum+=out.l*out.l;}
  return std::sqrt(sum/(n/2));
}
int main(int argc,char** argv){
  // LP, HP, BP frequency shape at all approved host rates; exact bypass.
  for(double rate:{44100.,48000.,96000.}){
    CHECK(filterRms(0,100,rate)>.65&&filterRms(0,8000,rate)<.03);
    CHECK(filterRms(1,100,rate)<.03&&filterRms(1,8000,rate)>.65);
    CHECK(filterRms(2,1000,rate)>filterRms(2,100,rate)*5&&filterRms(2,1000,rate)>filterRms(2,8000,rate)*5);
  }
  auto p=defaults();FilterControls fc;fc.reset(48000.,p);TptFilter filt;auto f=filt.process({.25,-.6},fc.next());CHECK(f.l==.25&&f.r==-.6);
  FxRack rack;rack.reset(48000.,p);auto alloc=allocs.load(),free=frees.load();
  for(int n=0;n<2000;++n){Stereo x{std::sin(n*.1),std::cos(n*.1)};auto y=rack.process(x);Stereo expected=n<corrosionLatency?Stereo{}:Stereo{std::sin((n-corrosionLatency)*.1),std::cos((n-corrosionLatency)*.1)};CHECK(expected.l==y.l&&expected.r==y.r);}
  CHECK(allocs.load()==alloc&&frees.load()==free);
  CHECK(syncedSeconds(120.,2)==.5&&syncedSeconds(60.,2)==1.&&syncedSeconds(0.,2)==.5);
  // Tremolo sync at 120 BPM quarter = 2 Hz, modulation continues.
  p[pTremOn]=1;p[pTremMix]=100;p[pTremDepth]=100;p[pTremSync]=1;p[pTremDivision]=2;rack.reset(48000.,p,120.);
  double min=1.,max=0.;
  for(int i=0;i<24000;++i){auto y=rack.process({1.,1.});min=std::min(min,y.l);max=std::max(max,y.l);CHECK(y.l==y.r);}
  CHECK(min<.001&&max>.999);
  p[pTremOn]=0;rack.begin(p,120.);for(int i=0;i<8000;++i)rack.process({1.,1.});CHECK(rack.process({1.,1.}).l>.9999);
  // Delay impulse aligned to an in-samples time, dry bypass, feedback and BPM fallback.
  p=defaults();p[pDelayOn]=1;p[pDelayTime]=100;p[pDelayMix]=100;p[pDelayFeedback]=50;rack.reset(48000.,p);
  double at=0.,repeat=0.,pre=0.;
  for(int i=0;i<12000;++i){auto y=rack.process({i==0?1.:0.,0.});if(i<4800+corrosionLatency)pre=std::max(pre,std::abs(y.l));if(i==4800+corrosionLatency)at=y.l;if(i==9600+corrosionLatency)repeat=y.l;}
  CHECK(pre==0.&&at>.99&&repeat>.4&&repeat<.5);
  p[pDelaySync]=1;p[pDelayDivision]=2;rack.begin(p,0.);CHECK(rack.delaySamples()==24000.);rack.begin(p,60.);CHECK(rack.delaySamples()==48000.);
  p[pDelayOn]=0;rack.begin(p,120.);for(int i=0;i<10000;++i)rack.process({0.,0.});rack.process({.23,-.33});for(int i=1;i<corrosionLatency;++i)CHECK(rack.process({}).l==0.);CHECK(rack.process({}).l==.23);
  // Chorus modulation / stereo, reverb tail and finite bounded feedback.
  p=defaults();p[pChorusOn]=1;p[pChorusDepth]=12;p[pChorusMix]=100;rack.reset(48000.,p);double cl=0.,cr=0.,difference=0.;
  for(int i=0;i<3000;++i){auto y=rack.process({i==0?1.:0.,i==0?1.:0.});cl+=std::abs(y.l);cr+=std::abs(y.r);difference+=std::abs(y.l-y.r);}
  CHECK(cl>.1&&cr>.1&&difference>.1);
  p=defaults();p[pReverbOn]=1;p[pReverbDecay]=2.;p[pReverbDamp]=25;p[pReverbMix]=100;rack.reset(48000.,p);
  double tail=0.;for(int i=0;i<48000;++i){auto y=rack.process({i==0?1.:0.,0.});if(i>4800)tail+=std::abs(y.l)+std::abs(y.r);CHECK(std::isfinite(y.l)&&std::isfinite(y.r));}CHECK(tail>.01);
  // 30-second bounded idle cutoff, including saturated delay feedback and maximum decay.
  p[pDelayOn]=1;p[pDelayMix]=100;p[pDelayFeedback]=90;p[pDelayTime]=200;p[pReverbDecay]=8;rack.reset(48000.,p);
  for(int i=0;i<48000*31;++i){auto y=rack.process({i==0?1.:0.,0.});CHECK(std::isfinite(y.l)&&std::abs(y.l)<=8.);if(i>48000*30+1+corrosionLatency)CHECK(y.l==0.&&y.r==0.);}
  // Full rack through loaded sampler, extreme parameter automation and tempo on all rates.
  auto asset=std::make_shared<SampleAsset>();asset->rate=44100;asset->channels=2;asset->frames=44100;asset->samples.resize(asset->frames*2);
  for(std::size_t i=0;i<asset->frames;++i){asset->samples[i*2]=float(.5*std::sin(2*std::numbers::pi*440*i/44100));asset->samples[i*2+1]=asset->samples[i*2]*.7f;}
  buildWaveform(*asset);PlaybackView view{asset,0,asset->frames,69.,1};SamplerCore core;
  std::array<double,1024> l{},r{};double* outputs[]{l.data(),r.data()};
  p=defaults();p[pFilterOn]=1;p[pResonance]=10;p[pTremOn]=p[pChorusOn]=p[pDelayOn]=p[pReverbOn]=1;p[pDelayFeedback]=90;p[pReverbDecay]=8;p[pMix]=70;p[pLoop]=1;
  for(double rate:{44100.,48000.,96000.}){
    core.reset(rate,p);for(int n=0;n<16;++n)core.queue({0,0,48+n,127,MidiKind::noteOn});alloc=allocs.load();free=frees.load();
    for(int block=0;block<32;++block){p[pCutoff]=block%2?20:20000;p[pFilterMode]=block%3;p[pDelaySync]=1;int n=block%2?128:1024;core.render(outputs,2,n,&view,p,true,block%2?0.:137.);CHECK(std::all_of(l.begin(),l.begin()+n,[](double v){return std::isfinite(v)&&std::abs(v)<=1.;}));CHECK(core.grainsActive()<=maxGrains);}
    CHECK(allocs.load()==alloc&&frees.load()==free);
  }
  // Patch file v4 persists embedded content, trim, manual root and effects. Earlier
  // v3 files do not acquire enabled FX. Corrupt patch opening cannot yield state.
  AssetSnapshot s{asset,ImportStatus::ready,DecodeError::none,1,100,20000};s.manual=ManualRoot{69,12};
  auto bytes=encodeSampleState(34.,false,s,p);auto result=decodeSampleState(bytes);CHECK(result&&result->params[pFilterOn]==1.&&result->params[pReverbDecay]==8.&&result->manual->cents==12);
  auto v7=bytes;
  v7.erase(v7.begin()+sampleHeaderV7,v7.begin()+sampleStateHeader);
  putLE(v7,4,7,4);putLE(v7,8,v7.size(),4);
  putLE(v7,v7.size()-4,checksum(std::span<const std::uint8_t>(v7).first(v7.size()-4)),4);
  auto migrated=decodeSampleState(v7);
  CHECK(migrated && migrated->params[pTimeMult]==1 && migrated->params[pGrSpacing]==100);
  auto cues=std::make_shared<SampleAsset>(*asset);
  cues->regions={0,500,1100};
  auto withCues=s;
  withCues.asset=cues;
  auto stretched=p;
  stretched[pTimeMult]=2.;
  auto restoredCues=decodeSampleState(encodeSampleState(34.,false,withCues,stretched));
  CHECK(restoredCues && restoredCues->asset->regions==cues->regions && restoredCues->params[pTimeMult]==2.);
  auto v3=bytes;v3.erase(v3.begin()+sampleHeaderV3,v3.begin()+sampleStateHeader);putLE(v3,4,3,4);putLE(v3,8,v3.size(),4);putLE(v3,v3.size()-4,checksum(std::span<const std::uint8_t>(v3).first(v3.size()-4)),4);
  auto earlier=decodeSampleState(v3);CHECK(earlier&&earlier->asset->samples==asset->samples&&earlier->params[pMix]==70.&&earlier->params[pFilterOn]==0.&&earlier->params[pDelayOn]==0.);
  auto v4=bytes;v4.erase(v4.begin()+sampleHeaderV4,v4.begin()+sampleStateHeader);putLE(v4,4,4,4);putLE(v4,8,v4.size(),4);putLE(v4,v4.size()-4,checksum(std::span<const std::uint8_t>(v4).first(v4.size()-4)),4);
  auto v4state=decodeSampleState(v4);CHECK(v4state&&v4state->params[pReverbDecay]==8.&&v4state->params[pVoiceMode]==0.&&v4state->params[pRoute1Source]==0.);
  auto v5=bytes;v5.erase(v5.begin()+sampleHeaderV5,v5.begin()+sampleStateHeader);putLE(v5,4,5,4);putLE(v5,8,v5.size(),4);putLE(v5,v5.size()-4,checksum(std::span<const std::uint8_t>(v5).first(v5.size()-4)),4);
  auto v5state=decodeSampleState(v5);CHECK(v5state&&v5state->params[pCorrOn]==0.&&v5state->params[pFxOrder]==0.);
  auto v6=bytes;v6.erase(v6.begin()+sampleHeaderV6,v6.begin()+sampleStateHeader);putLE(v6,4,6,4);putLE(v6,8,v6.size(),4);putLE(v6,v6.size()-4,checksum(std::span<const std::uint8_t>(v6).first(v6.size()-4)),4);
  CHECK(decodeSampleState(v6)&&decodeSampleState(v6)->params[pPitchMode]==0.);
  if(argc>1){
    auto path=std::filesystem::path(argv[1])/"RARA-QA-owned.matter";
    CHECK(writeMatter(path,bytes));auto disk=readMatter(path);CHECK(disk&&disk->asset->samples==asset->samples&&disk->trimStart==100&&disk->trimEnd==20000&&disk->params[pDelayOn]==1.);
    CHECK(!writeMatter(path,{}));CHECK(readMatter(path)->gain==34.);
    auto changed=encodeSampleState(55.,false,s,p);CHECK(writeMatter(path,changed));CHECK(readMatter(path)->gain==55.);
    changed[50]^=1;CHECK(writeMatter(path,changed));CHECK(!readMatter(path));
    CHECK(writeMatter(path,bytes)); // leave one authored demo patch as positive fixture
    // Prove actual file I/O at the largest agreed decoded sample size, not only memory codec.
    auto large=std::make_shared<SampleAsset>();large->rate=96000;large->channels=2;large->frames=96000*60;
    large->samples.resize(std::size_t(large->frames)*2);large->samples.front()=.25f;large->samples.back()=-.5f;
    AssetSnapshot ls{large,ImportStatus::ready,DecodeError::none,0,10,large->frames};ls.manual=ManualRoot{62,-19};
    auto maxState=encodeSampleState(34.,false,ls,p);auto maxFile=std::filesystem::path(argv[1])/"RARA-QA-owned-60s.matter";
    CHECK(maxState.size()<sampleStateCap&&writeMatter(maxFile,maxState));auto maxPatch=readMatter(maxFile);
    CHECK(maxPatch&&maxPatch->asset->frames==large->frames&&maxPatch->asset->samples==large->samples&&maxPatch->manual->cents==-19&&maxPatch->trimStart==10);
    std::filesystem::remove(maxFile); // only this test-owned temporary file
  }
  std::cout<<"PASS LP/HP/BP @3 rates, dry null, tremolo tempo, delay timing/feedback, chorus stereo, reverb tail, 30s cutoff, full FX finite/no alloc, .matter 60s actual file I/O, atomic replace/corruption/v3-v4 migration\n";
}
