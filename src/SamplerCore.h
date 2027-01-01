#pragma once
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif
#include "AssetService.h"
#include "Params.h"
#include "FxRack.h"
#include "Modulation.h"
#include "IndependentPitch.h"
namespace rara {
inline constexpr std::size_t maxGrains=256;
enum class MidiKind { noteOn,noteOff,allOff,bend,modWheel };
struct MidiEvent {int offset=0,channel=0,note=0,value=0;MidiKind kind=MidiKind::noteOn;};
inline double ratioFor(double src,double host,int note,double root,double tuneCents,double bendSemis=0.) noexcept {
 return src/host*std::exp2((note-root+tuneCents/100.+bendSemis)/12.);
}
inline double wrapCursor(double x,double start,double end)noexcept{
  if(x>=start&&x<end)return x;
  const double len=end-start;if(!(len>0.)||!std::isfinite(x))return start;
  const double rem=std::fmod(x-start,len);
  const double wrapped=start+(rem<0.?rem+len:rem);
  // A tiny negative remainder can round up to the exclusive end.
  return wrapped<end?wrapped:start;
}
class SamplerCore {
  enum class Stage {attack,decay,sustain,release};
  // Velocity and CC often hold for thousands of samples. Cache exact ratios,
  // invalidating on the modulation value itself, including automated depth.
  struct Ratio {
    double exponent=0.,value=1.;
    double get(double x)noexcept{
      if(x!=exponent){exponent=x;value=std::exp2(x);}
      return value;
    }
  };
  struct Voice {
    Ratio tuning,cutoff;
    bool active=false,classicDone=false,independentDone=false;int channel=0,note=0;std::uint64_t age=0;
    Stage stage=Stage::attack;double amp=0.,velocity=0.,releaseDelta=0.;
    double cursor=0.,independentCursor=0.,pitchModeMix=0.,scan=0.,spawnClock=0.,phase=0.,step=0.,targetStep=0.,panPhase=0.;IndependentPitch pitch;
    std::uint32_t random=1;TptFilter filter;ModEnvelope modulation;double mixMod=0.;
  };
  struct Grain {bool active=false;std::uint8_t voice=0;unsigned age=0,length=0,shape=0;double cursor=0.,step=0.,left=1.,right=1.,windowStep=0.;};
  static_assert(maxVoices<=256 && sizeof(Grain)<=64);
  std::array<Voice,maxVoices> voices_{};std::array<Grain,maxGrains> grains_{};
  std::array<MidiEvent,maxEvents> events_{};std::array<double,16> bend_{},wheel_{};
  struct Held {std::uint64_t age=0;int velocity=0;};
  std::array<std::array<Held,128>,16> held_{};
  std::uint64_t heldAge_=0;int mode_=0;ModMatrix matrix_;
  // Linear interpolation on a quarter wave, max absolute error < 2e-8.
  std::array<double,4097> mixSine_{};
  double mixGain(double x)const noexcept{
    const double pos=x*4096.;
    const auto i=std::min(4095u,unsigned(pos));
    return mixSine_[i]+(mixSine_[i+1]-mixSine_[i])*(pos-i);
  }
  std::array<std::array<float,1025>,3> windows_{};
  std::size_t count_=0,grainCursor_=0;bool overflow_=false;
  std::uint64_t age_=0,assetEpoch_=0,dropped_=0;
  double rate_=48000.,gain_=.5,mix_=0.,pos_=0.,globalMixMod_=0.;FilterControls filter_;FxRack fx_;
  static Stereo pcm(const PlaybackView& v,double x,bool loop)noexcept{
    const auto& a=*v.asset;
    // The 60 s / 96 kHz asset cap fits in a signed conversion.
    const auto frame=std::uint32_t(int(x));
    const auto next=frame+1<v.trimEnd?frame+1:(loop?v.trimStart:frame);
    const auto i=std::size_t(frame)*a.channels,j=std::size_t(next)*a.channels;
    const double frac=x-frame;
#if defined(_M_X64) || defined(__SSE2__)
    if(a.channels==2){
      // Exactly one interleaved stereo frame per load, including the final frame.
      auto pair=[&](std::size_t n){return _mm_cvtps_pd(_mm_castsi128_ps(_mm_loadu_si64(a.samples.data()+n)));};
      const auto from=pair(i),to=pair(j);
      const auto result=_mm_add_pd(from,_mm_mul_pd(_mm_sub_pd(to,from),_mm_set1_pd(frac)));
      return {_mm_cvtsd_f64(result),_mm_cvtsd_f64(_mm_unpackhi_pd(result,result))};
    }
#endif
    const double l=a.samples[i]+(double(a.samples[j])-a.samples[i])*frac;
    const double r=a.channels==1?l:a.samples[i+1]+(double(a.samples[j+1])-a.samples[i+1])*frac;
    return {l,r};
  }
  static Stereo classic(const PlaybackView& v,double cursor,double fade,bool loop)noexcept{
    if(loop&&fade>0.&&cursor>=v.trimEnd-fade){
      const double offset=cursor-(v.trimEnd-fade);
      return blend(pcm(v,cursor,false),pcm(v,v.trimStart+offset,false),offset/fade);
    }
    return pcm(v,cursor,loop&&fade==0.);
  }
  static double random01(std::uint32_t& s)noexcept{s^=s<<13;s^=s>>17;s^=s<<5;return double(s)/4294967295.;}
  void clearGrains(std::size_t voice) noexcept {for(auto& g:grains_)if(g.active&&g.voice==voice)g.active=false;}
  void clear() noexcept {for(auto& v:voices_)v.active=false;for(auto& g:grains_)g.active=false;for(auto& row:held_)row.fill({});heldAge_=0;}
  void deactive(std::size_t i)noexcept{voices_[i].active=false;clearGrains(i);}
  void updateStep(Voice& voice,const PlaybackView* asset,const Params& p)noexcept{
    const double bend=bend_[voice.channel]*2.; // provisional fixed +/-2 semitones, no custom RPN yet
    if(asset)voice.targetStep=ratioFor(asset->asset->rate,rate_,voice.note,asset->root,p[pTune],bend);
    else voice.targetStep=std::min(440.*std::exp2((voice.note-69+bend+p[pTune]/100.)/12.)/rate_,.49);
  }
  void releaseVoice(std::size_t i,const PlaybackView* asset,const Params& p)noexcept{
    auto& v=voices_[i];if(!v.active||v.stage==Stage::release)return;
    if(!asset||p[pRelease]<=0.){deactive(i);return;}
    v.modulation.release(p,rate_);v.releaseDelta=v.amp/std::max(1.,p[pRelease]*rate_/1000.);v.stage=Stage::release;
  }
  void startVoice(std::size_t slot,MidiEvent e,const PlaybackView* asset,const Params& p,bool legato=false,bool glide=false)noexcept{
    auto& v=voices_[slot];const auto previous=v.step;
    if(!legato){deactive(slot);v=Voice{};v.active=true;v.modulation.start(p);
      if(asset){
        v.cursor=v.independentCursor=asset->trimStart;v.pitchModeMix=(std::abs(p[pTimeMult]-1.)>1e-9)?1.:p[pPitchMode];
        v.scan=wrapCursor(asset->trimStart+p[pPosition]*(asset->trimEnd-asset->trimStart-1)/100.,asset->trimStart,asset->trimEnd);
        if(p[pGrKey]==1.)v.scan=wrapCursor(asset->trimStart+std::clamp((e.note-60.)/24.,0.,1.)*(asset->trimEnd-asset->trimStart-1),asset->trimStart,asset->trimEnd);
        if(p[pGrKey]==2.&&!asset->asset->regions.empty()){
          const auto region=std::min<std::size_t>(std::size_t(std::max(0,e.note-60)),asset->asset->regions.size()-1);
          v.scan=std::clamp(double(asset->asset->regions[region]),double(asset->trimStart),double(asset->trimEnd-1));
        }else if(p[pGrKey]==2.)v.scan=wrapCursor(asset->trimStart+std::clamp((e.note-60.)/24.,0.,1.)*(asset->trimEnd-asset->trimStart-1),asset->trimStart,asset->trimEnd);
        if(p[pGrKey]==2.)v.scan=snapGrainStart(*asset->asset,v.scan,asset->trimStart,asset->trimEnd,1,p[pTransientHold]);
      }
      else v.amp=1.;
      if(asset&&p[pAttack]<=0.){v.amp=1.;v.stage=Stage::decay;}
    }
    v.channel=e.channel;v.note=e.note;v.velocity=e.value/127.;v.age=++age_;
    if(!legato){v.random=0x9e3779b9u^(std::uint32_t(v.age)*0x85ebca6bu)^std::uint32_t(v.note);if(!v.random)v.random=1;}
    updateStep(v,asset,p);v.step=glide?previous:v.targetStep;
  }
  void monoFallback(const PlaybackView* asset,const Params& p,bool panic)noexcept{
    Held best{};int channel=0,note=0;
    for(int c=0;c<16;++c)for(int n=0;n<128;++n)if(held_[c][n].age>best.age){best=held_[c][n];channel=c;note=n;}
    if(!best.age){if(panic)deactive(0);else releaseVoice(0,asset,p);return;}
    auto& v=voices_[0];if(v.active&&v.note==note&&v.channel==channel&&v.stage!=Stage::release)return;
    const bool running=v.active&&v.stage!=Stage::release;
    startVoice(0,{0,channel,note,best.velocity,MidiKind::noteOn},asset,p,running&&mode_==2,running&&p[pGlide]>0.);
  }
  void handle(MidiEvent e,const PlaybackView* asset,const Params& p)noexcept{
    if(e.kind==MidiKind::bend){bend_[e.channel]=std::clamp((e.value-8192)/8192.,-1.,1.);for(auto& v:voices_)if(v.active&&v.channel==e.channel)updateStep(v,asset,p);return;}
    if(e.kind==MidiKind::modWheel){wheel_[e.channel]=e.value/127.;return;}
    if(mode_!=0){
      if(e.kind==MidiKind::allOff){held_[e.channel].fill({});if(voices_[0].active&&voices_[0].channel==e.channel)monoFallback(asset,p,true);return;}
      if(e.kind==MidiKind::noteOff||e.value==0){held_[e.channel][e.note]={};auto& v=voices_[0];if(v.active&&v.channel==e.channel&&v.note==e.note)monoFallback(asset,p,false);return;}
      const bool running=voices_[0].active&&voices_[0].stage!=Stage::release;
      held_[e.channel][e.note]={++heldAge_,e.value};
      startVoice(0,e,asset,p,running&&mode_==2,running&&p[pGlide]>0.);return;
    }
    if(e.kind==MidiKind::allOff){for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active&&voices_[i].channel==e.channel)deactive(i);return;}
    if(e.kind==MidiKind::noteOff||e.value==0){for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active&&voices_[i].channel==e.channel&&voices_[i].note==e.note)releaseVoice(i,asset,p);return;}
    std::size_t slot=voices_.size();
    for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active&&voices_[i].channel==e.channel&&voices_[i].note==e.note){slot=i;break;}
    if(slot==voices_.size())for(std::size_t i=0;i<voices_.size();++i)if(!voices_[i].active){slot=i;break;}
    if(slot==voices_.size()){
      slot=0;for(std::size_t i=1;i<voices_.size();++i){auto& a=voices_[i];auto& b=voices_[slot];if((a.stage==Stage::release&&b.stage!=Stage::release)||(a.stage==b.stage&&a.age<b.age)||(a.stage!=Stage::release&&b.stage!=Stage::release&&a.age<b.age))slot=i;}
    }
    startVoice(slot,e,asset,p);
  }
  static FilterFrame modFilter(FilterFrame c,double amount,Ratio* cache=nullptr)noexcept{
    if(amount==0.||c.wet==0.)return c;
    const double g=std::clamp(c.a2/c.a1*(cache?cache->get(amount*4.):std::exp2(amount*4.)),.0001,6.31375);
    c.a1=1./(1.+g*(g+c.k));c.a2=g*c.a1;c.a3=g*c.a2;return c;
  }
  void envelope(std::size_t i,const Params& p)noexcept{
    auto& v=voices_[i];
    switch(v.stage){
      case Stage::attack:v.amp+=1./std::max(1.,p[pAttack]*rate_/1000.);if(v.amp>=1.){v.amp=1.;v.stage=Stage::decay;}break;
      case Stage::decay:{auto s=p[pSustain]/100.;v.amp-=std::max(0.,1.-s)/std::max(1.,p[pDecay]*rate_/1000.);if(v.amp<=s+1e-12){v.amp=s;v.stage=Stage::sustain;}}break;
      case Stage::sustain:v.amp+=(p[pSustain]/100.-v.amp)*.02;break;
      case Stage::release:v.amp-=v.releaseDelta;if(v.amp<=1e-6)deactive(i);break;
    }
  }
  void spawn(std::size_t i,const PlaybackView& asset,const Params& p,const ModAmounts& m)noexcept{
    std::size_t slot=maxGrains;
    for(std::size_t n=0;n<maxGrains;++n){auto j=(grainCursor_+n)%maxGrains;if(!grains_[j].active){slot=j;break;}}
    if(slot==maxGrains){++dropped_;return;}
    grainCursor_=(slot+1)%maxGrains;
    auto& v=voices_[i];auto& g=grains_[slot];
    double r1=random01(v.random)*2.-1.,r2=random01(v.random)*2.-1.,r3=random01(v.random)*2.-1.;
    auto length=asset.trimEnd-asset.trimStart;
    auto offset=(r1*m.apply(ModTarget::spray,p[pSpray],100.,0.,100.)/100.+m.get(ModTarget::position))*length*.5;
    auto pitch=m.apply(ModTarget::grainPitch,p[pGrainPitch],1200.,-2400.,2400.)+r2*p[pRandom]; // random up to +/-100 cents
    auto pan=r3*m.apply(ModTarget::spread,p[pSpread],100.,0.,100.)/100.+p[pGrPan]/100.;
    const double direction=p[pReverse]>=.5?-1.:1.;
    const auto frames=std::max(2u,unsigned(std::round(m.apply(ModTarget::size,p[pSize],120.,10.,250.)*rate_/1000.)));
    double position=wrapCursor(v.scan+offset,asset.trimStart,asset.trimEnd);
    position=snapGrainStart(*asset.asset,position,asset.trimStart,asset.trimEnd,int(p[pTransientMode]),p[pTransientHold]);
    const double rhythm=std::sin(v.panPhase*2.*std::numbers::pi)*p[pGrDepth]/100.;
    pan=std::clamp(pan+rhythm,-1.,1.);
    g={true,std::uint8_t(i),0,frames,unsigned(std::clamp(p[pShape],0.,2.)),
      position,direction*(p[pGrKey]==0.?v.step:asset.asset->rate/rate_)*std::exp2(pitch/1200.),std::sqrt(1.-pan),std::sqrt(1.+pan),1024./(frames-1)};
  }
public:
  SamplerCore() {
    for(unsigned i=0;i<mixSine_.size();++i)mixSine_[i]=std::sin(i*std::numbers::pi/8192.);
    for(std::size_t i=0;i<windows_[0].size();++i){double x=double(i)/1024.;windows_[0][i]=float(.5-.5*std::cos(2*std::numbers::pi*x));windows_[1][i]=float(1.-std::abs(2*x-1));windows_[2][i]=float(std::sin(std::numbers::pi*x));}
  }
  void reset(double rate,const Params& input=defaults(),double bpm=120.)noexcept{
    rate_=std::isfinite(rate)&&rate>=8000.&&rate<=384000.?rate:48000.;auto p=sanitize(input);clear();bend_.fill(0.);wheel_.fill(0.);matrix_.reset();mode_=int(p[pVoiceMode]);count_=0;overflow_=false;age_=0;assetEpoch_=0;dropped_=0;grainCursor_=0;gain_=p[pGain]/100.;mix_=p[pMix]/100.;pos_=p[pPosition];globalMixMod_=0.;filter_.reset(rate_,p);fx_.reset(rate_,p,bpm);
  }
  // Host state recall may precede the first MIDI event in the same process block.
  // Reset old voices and smoothing but preserve the already queued new events.
  void restored(double rate,const Params& p,double bpm=120.)noexcept{auto n=count_;auto overflow=overflow_;reset(rate,p,bpm);count_=n;overflow_=overflow;}
  std::size_t active()const noexcept{std::size_t n=0;for(auto& v:voices_)n+=v.active;return n;}
  std::size_t grainsActive()const noexcept{std::size_t n=0;for(auto& g:grains_)n+=g.active;return n;}
  std::uint64_t dropped()const noexcept{return dropped_;}
  double limiterGain()const noexcept{return fx_.limiterGain();}
  std::array<double,3> pressureGains()const noexcept{return fx_.pressureGains();}
  // Diagnostic snapshots for headless tests only (do not read concurrently from UI).
  double scan(std::size_t voice)const noexcept{return voice<maxVoices?voices_[voice].scan:0.;}
  int voiceNote(std::size_t i)const noexcept{return i<maxVoices&&voices_[i].active?voices_[i].note:-1;}
  double voiceStep(std::size_t i)const noexcept{return i<maxVoices&&voices_[i].active?voices_[i].step:0.;}
  void queue(MidiEvent e)noexcept{
    if(e.offset<0||e.channel<0||e.channel>15||e.note<0||e.note>127||e.value<0||e.value>(e.kind==MidiKind::bend?16383:127)||count_==events_.size()){overflow_=true;return;}
    if(overflow_)return;auto n=count_++;while(n&&events_[n-1].offset>e.offset){events_[n]=events_[n-1];--n;}events_[n]=e;
  }
  template<class Sample>void render(Sample* const* outputs,int channels,int frames,const PlaybackView* asset,const Params& input,bool coherent=true,double bpm=120.)noexcept{
    if(frames<=0)return;auto p=sanitize(input);
    if(!coherent){clear();fx_.reset(rate_,p,bpm);count_=0;overflow_=false;for(int ch=0;ch<channels;++ch)if(outputs&&outputs[ch])std::fill_n(outputs[ch],frames,Sample(0));return;}
    const auto epoch=asset?asset->epoch:0;if(epoch!=assetEpoch_){clear();fx_.reset(rate_,p,bpm);assetEpoch_=epoch;}
    if(overflow_||(count_&&events_[count_-1].offset>=frames)){clear();count_=0;overflow_=false;}
    if(mode_!=int(p[pVoiceMode])){clear();mode_=int(p[pVoiceMode]);}
    const auto smooth=1.-std::exp(-1./(rate_*.005));
    const auto pitchSlew=mode_&&p[pGlide]>0.?1.-std::exp(-3./(rate_*p[pGlide]/1000.)):smooth;
    filter_.begin(p);fx_.begin(p,bpm);matrix_.begin(p,rate_);const bool hasMod=matrix_.active(),voiceMod=matrix_.perVoice();
    const bool localPitch=matrix_.perVoice(ModTarget::tune),localFilter=matrix_.perVoice(ModTarget::cutoff);
    const bool localMix=matrix_.perVoice(ModTarget::mix),localDensity=matrix_.perVoice(ModTarget::density);
    const bool localNorm=localDensity||matrix_.perVoice(ModTarget::size);
    const double baseStep=asset?asset->asset->rate/rate_:0.;
    const double hz=asset?(asset->detectedHz>0.?asset->detectedHz:440.*std::exp2((asset->root-69.)/12.)):0.;
    const double period=asset?asset->asset->rate/std::max(20.,hz):0.;
    const auto start=asset?asset->trimStart:0u,end=asset?asset->trimEnd:0u,len=end-start;
    const bool loop=p[pLoop]>=.5;const auto fade=asset&&loop?std::min(double(len)*.5,p[pCrossfade]*asset->asset->rate/1000.):0.;
    const double positionDelta=(p[pPosition]-pos_)*(len?len-1:0)/100.;pos_=p[pPosition];
    const double densityInterval=rate_/p[pDensity]*(p[pGrSpacing]/100.),scanStep=asset?p[pSpeed]*asset->asset->rate/rate_*(p[pReverse]>=.5?-1.:1.)*(p[pWaveSpacing]/100.)/p[pTimeMult]:0.;
    const double overlapScale=.1/p[pGrSpacing]; // ms to seconds, divided by spacing ratio
    const auto norm=1./std::sqrt(std::max(1.,p[pDensity]*p[pSize]*overlapScale));
    for(auto& v:voices_)if(v.active){updateStep(v,asset,p);if(asset&&positionDelta!=0.)v.scan=wrapCursor(v.scan+positionDelta,start,end);}
    std::size_t next=0;
    std::array<ModAmounts,maxVoices> mods{};
    constexpr int tile=16;
    using Pair=std::array<double,2>;
    std::array<std::array<Pair,tile>,maxVoices> grainBus;
    int busStart=0,busEnd=0;
    for(int f=0;f<frames;++f){
      while(next<count_&&events_[next].offset==f)handle(events_[next++],asset,p);
      gain_+=(p[pGain]/100.-gain_)*smooth;mix_+=(p[pMix]/100.-mix_)*smooth;
      double l=0.,r=0.;const auto filter=filter_.next();matrix_.next();
      const auto& shared=matrix_.shared();
      const auto commonPitch=hasMod?std::exp2(shared.get(ModTarget::tune)):1.;
      const auto commonFilter=modFilter(filter,shared.get(ModTarget::cutoff));
      globalMixMod_+=(shared.get(ModTarget::mix)-globalMixMod_)*smooth;
      const auto commonDensity=hasMod?shared.apply(ModTarget::density,p[pDensity],40.,1.,80.):p[pDensity];
      const auto commonSize=hasMod?shared.apply(ModTarget::size,p[pSize],120.,10.,250.):p[pSize];
      const auto commonNorm=hasMod?1./std::sqrt(std::max(1.,commonDensity*commonSize*overlapScale)):norm;
      const auto commonMix=std::clamp(mix_+globalMixMod_,0.,1.);
      const double commonA=std::cos(commonMix*std::numbers::pi*.5),commonB=std::sin(commonMix*std::numbers::pi*.5)*commonNorm;
      if(!asset){
        for(auto& v:voices_)if(v.active){
          const double env=v.modulation.next(p,rate_);const auto m=hasMod&&voiceMod?matrix_.evaluate(env,v.velocity,wheel_[v.channel]):shared;
          double target=std::min(.49,v.targetStep*(localPitch?v.tuning.get(m.get(ModTarget::tune)):commonPitch));
          v.step+=(target-v.step)*pitchSlew;auto val=std::sin(v.phase*2.*std::numbers::pi)*v.velocity*(1.+m.get(ModTarget::level));
          v.phase+=v.step;if(v.phase>=1.)v.phase-=1.;auto filtered=v.filter.process({val,val},modFilter(filter,m.get(ModTarget::cutoff),&v.cutoff));l+=filtered.l;r+=filtered.r;
        }
        l*=.5/maxVoices;r*=.5/maxVoices;
      }else{
        std::array<double,maxVoices> cl{},cr{};
        for(std::size_t i=0;i<voices_.size();++i){auto& v=voices_[i];if(!v.active)continue;envelope(i,p);if(!v.active)continue;
          const auto env=v.modulation.next(p,rate_);
          if(voiceMod)matrix_.evaluateInto(mods[i],env,v.velocity,wheel_[v.channel]);
          const auto& m=voiceMod?mods[i]:shared;
          const auto target=v.targetStep*(localPitch?v.tuning.get(m.get(ModTarget::tune)):commonPitch);
          v.step+=(target-v.step)*pitchSlew;if(localMix)v.mixMod+=(m.get(ModTarget::mix)-v.mixMod)*smooth;else v.mixMod=globalMixMod_;
          const double pitchMode=(std::abs(p[pTimeMult]-1.)>1e-9)?1.:p[pPitchMode];
          v.pitchModeMix+=(pitchMode-v.pitchModeMix)*smooth;
          if(pitchMode==0.&&v.pitchModeMix<1e-6)v.pitchModeMix=0.;
          if(pitchMode==1.&&v.pitchModeMix>1.-1e-6)v.pitchModeMix=1.;
          if(!v.classicDone){
            if(v.pitchModeMix<1.){const auto y=classic(*asset,v.cursor,fade,loop);cl[i]=y.l;cr[i]=y.r;}
            v.cursor+=v.step;
            if(v.cursor>=end){if(loop){v.cursor=wrapCursor(v.cursor,start+fade,end);}else v.classicDone=true;}
          }
          if(!v.independentDone){
            if(v.pitchModeMix>0.){
              auto read=[&](double cursor)->Stereo{
                if(loop)cursor=wrapCursor(cursor,start,end);else if(cursor<start||cursor>=end)return {};
                return classic(*asset,cursor,fade,loop);
              };
              auto y=v.pitch.process(v.independentCursor,baseStep/p[pTimeMult],v.step,period,rate_,read,
                                     len/(4.*std::max(v.step,baseStep/p[pTimeMult])));
              cl[i]+=(y.l-cl[i])*v.pitchModeMix;cr[i]+=(y.r-cr[i])*v.pitchModeMix;
            }else v.pitch.reset();
            v.independentCursor+=baseStep/p[pTimeMult];
            if(v.independentCursor>=end){if(loop){v.independentCursor=wrapCursor(v.independentCursor,start+fade,end);}else v.independentDone=true;}
          }else if(v.pitchModeMix>0.){cl[i]*=1.-v.pitchModeMix;cr[i]*=1.-v.pitchModeMix;}
          // Both engines advance at the endpoints. Suppress *new* inaudible grains
          // only at a settled A-only mix; clock/scan still advance, so no accumulated burst.
          if(v.stage!=Stage::release&&v.spawnClock<=0.){
            if(mix_>1e-5||p[pMix]>0.||m.get(ModTarget::mix)>0.)spawn(i,*asset,p,m);
            v.spawnClock+=hasMod?(localDensity?rate_/m.apply(ModTarget::density,p[pDensity],40.,1.,80.)*p[pGrSpacing]/100.:rate_/commonDensity*p[pGrSpacing]/100.):densityInterval;
          }
          v.spawnClock-=1.;
            if(p[pFreeze]<.5)v.scan=wrapCursor(v.scan+scanStep,start,end);
            v.panPhase+=p[pGrRate]/rate_;if(v.panPhase>=1.)v.panPhase-=std::floor(v.panPhase);
        }
        // Render up to the next MIDI event or spawn, never past this block.
        // Release can only invalidate a voice, whose remaining bus is then ignored.
        if(f==busEnd){
          busStart=f;
          int span=std::min(tile,frames-f);
          if(next<count_)span=std::min(span,events_[next].offset-f);
          for(const auto& v:voices_)if(v.active&&v.stage!=Stage::release&&v.spawnClock<span)
            span=std::min(span,1+std::max(0,int(std::ceil(v.spawnClock))));
          busEnd=f+span;
          for(auto& row:grainBus)std::fill_n(row.begin(),span,Pair{});
          unsigned age=0,length=0,shape=0;
          std::array<double,tile> weights;
          for(auto& g:grains_)if(g.active){
            const int n=std::min(span,int(g.length-g.age));
            if(age!=g.age||length!=g.length||shape!=g.shape){
              age=g.age;length=g.length;shape=g.shape;
              for(int k=0;k<n;++k){
                const double index=double(int(g.age)+k)*g.windowStep;
                const int a=std::min(1023,int(index));
                const double fraction=std::min(1.,index-a);
                double w=windows_[g.shape][a]+fraction*(windows_[g.shape][a+1]-windows_[g.shape][a]);
                if(p[pGrAttack]>0.||p[pGrHold]>0.){
                  const double phase=std::clamp(index/1024.,0.,1.);
                  const double attack=std::clamp(p[pGrAttack]/100.,0.,1.);
                  const double hold=std::clamp(p[pGrHold]/100.,0.,1.-attack);
                  const double release=std::max(1e-9,1.-attack-hold);
                  const double contour=attack>0.&&phase<attack?phase/attack:(phase<attack+hold?1.:(1.-phase)/release);
                  w*=std::clamp(contour,0.,1.);
                }
                weights[k]=w;
              }
            }
            auto& out=grainBus[g.voice];
            auto cursor=g.cursor;
#if defined(_M_X64) || defined(__SSE2__)
            // Near trim boundaries use the wrapping reader. The extra frame
            // covers accumulated rounding across the tile.
            const double last=cursor+g.step*n;
            if(asset->asset->channels==2&&std::min(cursor,last)>start+1.&&std::max(cursor,last)<end-2.){
              const auto* data=asset->asset->samples.data();
              const auto pan=_mm_set_pd(g.right,g.left);
              for(int k=0;k<n;++k){
                const auto frame=int(cursor);
                const auto frames4=_mm_loadu_ps(data+2*frame);
                const auto from=_mm_cvtps_pd(frames4);
                const auto to=_mm_cvtps_pd(_mm_movehl_ps(frames4,frames4));
                const auto xy=_mm_add_pd(from,_mm_mul_pd(_mm_sub_pd(to,from),_mm_set1_pd(cursor-frame)));
                const auto scaled=_mm_mul_pd(_mm_mul_pd(xy,_mm_set1_pd(weights[k])),pan);
                _mm_storeu_pd(out[k].data(),_mm_add_pd(_mm_loadu_pd(out[k].data()),scaled));
                cursor+=g.step;
              }
            }else
#endif
            for(int k=0;k<n;++k){
              const auto sample=pcm(*asset,cursor,true);
              out[k][0]+=sample.l*weights[k]*g.left;out[k][1]+=sample.r*weights[k]*g.right;
              cursor=wrapCursor(cursor+g.step,start,end);
            }
            g.cursor=cursor;g.age+=n;
            if(g.age==g.length)g.active=false;
          }
        }
        for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active){
          auto& v=voices_[i];const auto& m=voiceMod?mods[i]:shared;
          double a=v.amp*v.velocity*(1.+m.get(ModTarget::level)),aMix=commonA,bMix=commonB;
          if(localMix||localNorm){
            const auto vm=std::clamp(mix_+v.mixMod,0.,1.);
            const auto vn=localNorm?1./std::sqrt(std::max(1.,m.apply(ModTarget::density,p[pDensity],40.,1.,80.)*m.apply(ModTarget::size,p[pSize],120.,10.,250.)*overlapScale)):commonNorm;
            aMix=mixGain(1.-vm);bMix=mixGain(vm)*vn;
          }
          auto filtered=v.filter.process({cl[i]*aMix+grainBus[i][f-busStart][0]*bMix,cr[i]*aMix+grainBus[i][f-busStart][1]*bMix},localFilter?modFilter(filter,m.get(ModTarget::cutoff),&v.cutoff):commonFilter);l+=filtered.l*a;r+=filtered.r*a;
        }
        l*=.25;r*=.25;
      }
      auto processed=fx_.process({l,r});l=std::clamp(processed.l*gain_,-1.,1.);r=std::clamp(processed.r*gain_,-1.,1.);
      for(int ch=0;ch<channels;++ch)if(outputs&&outputs[ch])outputs[ch][f]=Sample(ch==0?l:r);
    }
    count_=0;
  }
};
} // namespace rara
