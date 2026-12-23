#pragma once
#include "AssetService.h"
#include "Params.h"
#include "FxRack.h"
namespace rara {
inline constexpr std::size_t maxGrains=256;
enum class MidiKind { noteOn,noteOff,allOff,bend };
struct MidiEvent {int offset=0,channel=0,note=0,value=0;MidiKind kind=MidiKind::noteOn;};
inline double ratioFor(double src,double host,int note,double root,double tuneCents,double bendSemis=0.) noexcept {
 return src/host*std::exp2((note-root+tuneCents/100.+bendSemis)/12.);
}
class SamplerCore {
  enum class Stage {attack,decay,sustain,release};
  struct Voice {
    bool active=false,classicDone=false;int channel=0,note=0;std::uint64_t age=0;
    Stage stage=Stage::attack;double amp=0.,velocity=0.,releaseDelta=0.;
    double cursor=0.,scan=0.,spawnClock=0.,phase=0.,step=0.,targetStep=0.;
    std::uint32_t random=1;TptFilter filter;
  };
  struct Grain {bool active=false;std::size_t voice=0;unsigned age=0,length=0,shape=0;double cursor=0.,step=0.,left=1.,right=1.,windowStep=0.;};
  std::array<Voice,maxVoices> voices_{};std::array<Grain,maxGrains> grains_{};
  std::array<MidiEvent,maxEvents> events_{};std::array<double,16> bend_{};
  std::array<std::array<float,1025>,3> windows_{};
  std::size_t count_=0,grainCursor_=0;bool overflow_=false;
  std::uint64_t age_=0,assetEpoch_=0,dropped_=0;
  double rate_=48000.,gain_=.5,mix_=0.,pos_=0.;FilterControls filter_;FxRack fx_;
  static double wrap(double x,double start,double end)noexcept{
    const double len=end-start;if(!(len>0.)||!std::isfinite(x))return start;
    if(x>=start&&x<end)return x;
    x=std::fmod(x-start,len);return start+(x<0.?x+len:x);
  }
  static double pcm(const PlaybackView& v,double x,unsigned channel,bool loop)noexcept{
    const auto& a=*v.asset;const auto start=v.trimStart,end=v.trimEnd;
    if(loop)x=wrap(x,start,end);
    else x=std::clamp(x,double(start),double(end-1));
    auto p=std::uint32_t(x),q=p+1;if(q>=end)q=loop?start:end-1;
    auto ch=std::min(channel,a.channels-1);double frac=x-p;
    const auto y=a.samples[std::size_t(p)*a.channels+ch],z=a.samples[std::size_t(q)*a.channels+ch];
    return double(y)+(double(z)-y)*frac;
  }
  static double classic(const PlaybackView& v,double cursor,unsigned channel,double fade,bool loop)noexcept{
    if(loop&&fade>0.&&cursor>=v.trimEnd-fade){
      double t=(cursor-(v.trimEnd-fade))/fade;
      return (1.-t)*pcm(v,cursor,channel,false)+t*pcm(v,v.trimStart+cursor-(v.trimEnd-fade),channel,false);
    }
    return pcm(v,cursor,channel,loop&&fade==0.);
  }
  static double random01(std::uint32_t& s)noexcept{s^=s<<13;s^=s>>17;s^=s<<5;return double(s)/4294967295.;}
  void clearGrains(std::size_t voice) noexcept {for(auto& g:grains_)if(g.active&&g.voice==voice)g.active=false;}
  void clear() noexcept {for(auto& v:voices_)v.active=false;for(auto& g:grains_)g.active=false;}
  void deactive(std::size_t i)noexcept{voices_[i].active=false;clearGrains(i);}
  void updateStep(Voice& voice,const PlaybackView* asset,const Params& p)noexcept{
    const double bend=bend_[voice.channel]*2.; // provisional fixed +/-2 semitones, no custom RPN yet
    if(asset)voice.targetStep=ratioFor(asset->asset->rate,rate_,voice.note,asset->root,p[pTune],bend);
    else voice.targetStep=std::min(440.*std::exp2((voice.note-69+bend+p[pTune]/100.)/12.)/rate_,.49);
  }
  void handle(MidiEvent e,const PlaybackView* asset,const Params& p)noexcept{
    if(e.kind==MidiKind::bend){bend_[e.channel]=std::clamp((e.value-8192)/8192.,-1.,1.);for(auto& v:voices_)if(v.active&&v.channel==e.channel)updateStep(v,asset,p);return;}
    if(e.kind==MidiKind::allOff){for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active&&voices_[i].channel==e.channel)deactive(i);return;}
    if(e.kind==MidiKind::noteOff||e.value==0){
      for(std::size_t i=0;i<voices_.size();++i){auto& v=voices_[i];if(v.active&&v.channel==e.channel&&v.note==e.note&&v.stage!=Stage::release){
        if(!asset||p[pRelease]<=0.)deactive(i);else{v.releaseDelta=v.amp/std::max(1.,p[pRelease]*rate_/1000.);v.stage=Stage::release;}
      }}return;
    }
    std::size_t slot=voices_.size();
    for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active&&voices_[i].channel==e.channel&&voices_[i].note==e.note){slot=i;break;}
    if(slot==voices_.size())for(std::size_t i=0;i<voices_.size();++i)if(!voices_[i].active){slot=i;break;}
    if(slot==voices_.size()){
      slot=0;for(std::size_t i=1;i<voices_.size();++i){auto& a=voices_[i];auto& b=voices_[slot];if((a.stage==Stage::release&&b.stage!=Stage::release)||(a.stage==b.stage&&a.age<b.age)||(a.stage!=Stage::release&&b.stage!=Stage::release&&a.age<b.age))slot=i;}
    }
    deactive(slot);auto& v=voices_[slot];v=Voice{};v.active=true;v.channel=e.channel;v.note=e.note;v.velocity=e.value/127.;v.age=++age_;
    v.random=0x9e3779b9u^(std::uint32_t(v.age)*0x85ebca6bu)^std::uint32_t(v.note);if(!v.random)v.random=1;
    if(asset){v.cursor=asset->trimStart;v.scan=wrap(asset->trimStart+p[pPosition]*(asset->trimEnd-asset->trimStart-1)/100.,asset->trimStart,asset->trimEnd);}
    else v.amp=1.;
    if(asset&&p[pAttack]<=0.){v.amp=1.;v.stage=Stage::decay;}
    updateStep(v,asset,p);v.step=v.targetStep;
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
  void spawn(std::size_t i,const PlaybackView& asset,const Params& p)noexcept{
    std::size_t slot=maxGrains;
    for(std::size_t n=0;n<maxGrains;++n){auto j=(grainCursor_+n)%maxGrains;if(!grains_[j].active){slot=j;break;}}
    if(slot==maxGrains){++dropped_;return;}
    grainCursor_=(slot+1)%maxGrains;
    auto& v=voices_[i];auto& g=grains_[slot];
    double r1=random01(v.random)*2.-1.,r2=random01(v.random)*2.-1.,r3=random01(v.random)*2.-1.;
    auto length=asset.trimEnd-asset.trimStart;
    auto offset=r1*(p[pSpray]/100.)*length*.5;
    auto pitch=p[pGrainPitch]+r2*p[pRandom]; // random up to +/-100 cents
    auto pan=r3*p[pSpread]/100.;
    const double direction=p[pReverse]>=.5?-1.:1.;
    const auto frames=std::max(2u,unsigned(std::round(p[pSize]*rate_/1000.)));
    g={true,i,0,frames,unsigned(std::clamp(p[pShape],0.,2.)),
      wrap(v.scan+offset,asset.trimStart,asset.trimEnd),direction*v.step*std::exp2(pitch/1200.),std::sqrt(1.-pan),std::sqrt(1.+pan),1024./(frames-1)};
  }
public:
  SamplerCore() {
    for(std::size_t i=0;i<windows_[0].size();++i){double x=double(i)/1024.;windows_[0][i]=float(.5-.5*std::cos(2*std::numbers::pi*x));windows_[1][i]=float(1.-std::abs(2*x-1));windows_[2][i]=float(std::sin(std::numbers::pi*x));}
  }
  void reset(double rate,const Params& input=defaults(),double bpm=120.)noexcept{
    rate_=std::isfinite(rate)&&rate>=8000.&&rate<=384000.?rate:48000.;auto p=sanitize(input);clear();bend_.fill(0.);count_=0;overflow_=false;age_=0;assetEpoch_=0;dropped_=0;grainCursor_=0;gain_=p[pGain]/100.;mix_=p[pMix]/100.;pos_=p[pPosition];filter_.reset(rate_,p);fx_.reset(rate_,p,bpm);
  }
  // Host state recall may precede the first MIDI event in the same process block.
  // Reset old voices and smoothing but preserve the already queued new events.
  void restored(double rate,const Params& p,double bpm=120.)noexcept{auto n=count_;auto overflow=overflow_;reset(rate,p,bpm);count_=n;overflow_=overflow;}
  std::size_t active()const noexcept{std::size_t n=0;for(auto& v:voices_)n+=v.active;return n;}
  std::size_t grainsActive()const noexcept{std::size_t n=0;for(auto& g:grains_)n+=g.active;return n;}
  std::uint64_t dropped()const noexcept{return dropped_;}
  // Diagnostic snapshots for headless tests only (do not read concurrently from UI).
  double scan(std::size_t voice)const noexcept{return voice<maxVoices?voices_[voice].scan:0.;}
  void queue(MidiEvent e)noexcept{
    if(e.offset<0||e.channel<0||e.channel>15||e.note<0||e.note>127||e.value<0||e.value>(e.kind==MidiKind::bend?16383:127)||count_==events_.size()){overflow_=true;return;}
    if(overflow_)return;auto n=count_++;while(n&&events_[n-1].offset>e.offset){events_[n]=events_[n-1];--n;}events_[n]=e;
  }
  template<class Sample>void render(Sample* const* outputs,int channels,int frames,const PlaybackView* asset,const Params& input,bool coherent=true,double bpm=120.)noexcept{
    if(frames<=0)return;auto p=sanitize(input);
    if(!coherent){clear();count_=0;overflow_=false;for(int ch=0;ch<channels;++ch)if(outputs&&outputs[ch])std::fill_n(outputs[ch],frames,Sample(0));return;}
    const auto epoch=asset?asset->epoch:0;if(epoch!=assetEpoch_){clear();assetEpoch_=epoch;}
    if(overflow_||(count_&&events_[count_-1].offset>=frames)){clear();count_=0;overflow_=false;}
    const auto smooth=1.-std::exp(-1./(rate_*.005));filter_.begin(p);fx_.begin(p,bpm);
    const auto start=asset?asset->trimStart:0u,end=asset?asset->trimEnd:0u,len=end-start;
    const bool loop=p[pLoop]>=.5;const auto fade=asset&&loop?std::min(double(len)*.5,p[pCrossfade]*asset->asset->rate/1000.):0.;
    const double positionDelta=(p[pPosition]-pos_)*(len?len-1:0)/100.;pos_=p[pPosition];
    const double densityInterval=rate_/p[pDensity],scanStep=asset?p[pSpeed]*asset->asset->rate/rate_*(p[pReverse]>=.5?-1.:1.):0.;
    const auto norm=1./std::sqrt(std::max(1.,p[pDensity]*p[pSize]/1000.));
    for(auto& v:voices_)if(v.active){updateStep(v,asset,p);if(asset&&positionDelta!=0.)v.scan=wrap(v.scan+positionDelta,start,end);}
    std::size_t next=0;
    for(int f=0;f<frames;++f){
      while(next<count_&&events_[next].offset==f)handle(events_[next++],asset,p);
      gain_+=(p[pGain]/100.-gain_)*smooth;mix_+=(p[pMix]/100.-mix_)*smooth;
      double l=0.,r=0.;const auto filter=filter_.next();
      if(!asset){
        for(auto& v:voices_)if(v.active){v.step+=(v.targetStep-v.step)*smooth;auto val=std::sin(v.phase*2.*std::numbers::pi)*v.velocity;v.phase+=v.step;if(v.phase>=1.)v.phase-=1.;auto filtered=v.filter.process({val,val},filter);l+=filtered.l;r+=filtered.r;}
        l*=.5/maxVoices;r*=.5/maxVoices;
      }else{
        std::array<double,maxVoices> cl{},cr{},gl{},gr{};
        for(std::size_t i=0;i<voices_.size();++i){auto& v=voices_[i];if(!v.active)continue;envelope(i,p);if(!v.active)continue;
          v.step+=(v.targetStep-v.step)*smooth;
          if(!v.classicDone){
            cl[i]=classic(*asset,v.cursor,0,fade,loop);cr[i]=classic(*asset,v.cursor,1,fade,loop);
            v.cursor+=v.step;
            if(v.cursor>=end){if(loop){auto offset=fade;v.cursor=wrap(v.cursor,end,end+len-offset)-end+start+offset;}else v.classicDone=true;}
          }
          // Both engines advance at the endpoints. Suppress *new* inaudible grains
          // only at a settled A-only mix; clock/scan still advance, so no accumulated burst.
          if(v.stage!=Stage::release&&v.spawnClock<=0.){if(mix_>1e-5||p[pMix]>0.)spawn(i,*asset,p);v.spawnClock+=densityInterval;}
          v.spawnClock-=1.;
          if(p[pFreeze]<.5)v.scan=wrap(v.scan+scanStep,start,end);
        }
        for(auto& g:grains_)if(g.active){
          if(!voices_[g.voice].active||g.age>=g.length){g.active=false;continue;}
          const double index=std::min(1024.,double(g.age)*g.windowStep);const auto a=std::min(1023u,unsigned(index));const double fraction=index-a;
          auto w=windows_[g.shape][a]+fraction*(windows_[g.shape][a+1]-windows_[g.shape][a]);
                    // Cursor already wrapped at spawn/advance. Compute fractional stereo read once.
          const auto& src=*asset->asset;const auto first=std::uint32_t(g.cursor),second=first+1<end?first+1:start;
          const auto base=std::size_t(first)*src.channels,following=std::size_t(second)*src.channels;const double frac=g.cursor-first;
          const double left=src.samples[base]+(double(src.samples[following])-src.samples[base])*frac;
          const double right=src.channels==1?left:src.samples[base+1]+(double(src.samples[following+1])-src.samples[base+1])*frac;
          gl[g.voice]+=left*w*g.left;gr[g.voice]+=right*w*g.right;
          g.cursor=wrap(g.cursor+g.step,start,end);if(++g.age>=g.length)g.active=false;
        }
        double wa=std::cos(mix_*std::numbers::pi*.5),wb=std::sin(mix_*std::numbers::pi*.5)*norm;
        for(std::size_t i=0;i<voices_.size();++i)if(voices_[i].active){double a=voices_[i].amp*voices_[i].velocity;auto filtered=voices_[i].filter.process({cl[i]*wa+gl[i]*wb,cr[i]*wa+gr[i]*wb},filter);l+=filtered.l*a;r+=filtered.r*a;}
        l*=.25;r*=.25;
      }
      auto processed=fx_.process({l,r});l=std::clamp(processed.l*gain_,-1.,1.);r=std::clamp(processed.r*gain_,-1.,1.);
      for(int ch=0;ch<channels;++ch)if(outputs&&outputs[ch])outputs[ch][f]=Sample(ch==0?l:r);
    }
    count_=0;
  }
};
} // namespace rara
