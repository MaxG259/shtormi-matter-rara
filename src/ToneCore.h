#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace rara {
inline constexpr int masterGainId = 0;
inline constexpr double defaultGain = 50.;
inline constexpr std::size_t maxVoices = 16, maxEvents = 256;
enum class Action { on, off, channelOff };
struct Event { int offset, channel, note, velocity; Action action; };
class ToneCore {
  struct Voice { int channel=0, note=0; bool active=false; double phase=0, step=0, velocity=0; std::uint64_t age=0; };
  std::array<Voice,maxVoices> voices_{};
  std::array<Event,maxEvents> events_{};
  std::size_t count_=0; bool overflow_=false; std::uint64_t age_=0;
  double rate_=48000., gain_=defaultGain/100.;
  void clearVoices() noexcept { for(auto& v:voices_) v.active=false; }
  void handle(Event e) noexcept {
    if(e.action==Action::channelOff) { for(auto& v:voices_) if(v.channel==e.channel) v.active=false; return; }
    if(e.action==Action::off || e.velocity==0) { for(auto& v:voices_) if(v.active && v.channel==e.channel && v.note==e.note) v.active=false; return; }
    Voice* slot=nullptr;
    for(auto& v:voices_) if(v.active && v.channel==e.channel && v.note==e.note) {slot=&v; break;}
    if(!slot) for(auto& v:voices_) if(!v.active) {slot=&v; break;}
    if(!slot) slot=&*std::min_element(voices_.begin(),voices_.end(),[](const Voice& a,const Voice& b){return a.age<b.age;});
    const auto hz=440.*std::exp2((e.note-69)/12.);
    *slot={e.channel,e.note,true,0.,std::min(hz/rate_,0.49),e.velocity/127.,++age_};
  }
public:
  void reset(double sampleRate,double percent=defaultGain) noexcept { rate_=std::isfinite(sampleRate)&&sampleRate>=8000.&&sampleRate<=384000.?sampleRate:48000.; clearVoices(); count_=0; overflow_=false; age_=0; gain_=std::isfinite(percent)?std::clamp(percent,0.,100.)/100.:0.; }
  void queue(Event e) noexcept {
    if(e.offset<0 || e.channel<0 || e.channel>15 || e.note<0 || e.note>127 || e.velocity<0 || e.velocity>127) {overflow_=true; return;}
    if(overflow_ || count_==events_.size()) {overflow_=true; return;}
    auto i=count_++; while(i && events_[i-1].offset>e.offset) {events_[i]=events_[i-1];--i;} events_[i]=e;
  }
  std::size_t active() const noexcept {std::size_t n=0; for(const auto& v:voices_) n+=v.active; return n;}
  template<class Sample> void render(Sample* const* outputs,int channels,int frames,double percent) noexcept {
    if(frames<=0) return;
    if(overflow_ || (count_ && events_[count_-1].offset>=frames)) {clearVoices();count_=0;overflow_=false;}
    const auto target=std::isfinite(percent)?std::clamp(percent,0.,100.)/100.:0.;
    const auto smooth=1.-std::exp(-1./(rate_*0.005));
    std::size_t next=0;
    for(int i=0;i<frames;++i) {
      while(next<count_ && events_[next].offset==i) handle(events_[next++]);
      gain_+=(target-gain_)*smooth;
      double value=0.;
      for(auto& v:voices_) if(v.active) {value+=std::sin(v.phase*2.*std::numbers::pi)*v.velocity;v.phase+=v.step;if(v.phase>=1.)v.phase-=1.;}
      const auto x=static_cast<Sample>(value*gain_*0.5/static_cast<double>(maxVoices));
      for(int c=0;c<channels;++c) if(outputs && outputs[c]) outputs[c][i]=x;
    }
    count_=0;
  }
};
} // namespace rara
