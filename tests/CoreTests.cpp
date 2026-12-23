#include "ToneCore.h"
#include "StateCodec.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <atomic>
std::atomic<unsigned> allocations{0}, frees{0};
void* operator new(std::size_t n){if(auto* p=std::malloc(n?n:1)){++allocations;return p;}throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(p){++frees;std::free(p);}}
void operator delete(void* p,std::size_t) noexcept {::operator delete(p);}
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(false)
int main(){
  rara::ToneCore c, other;
  std::array<double,1024> l{},r{},z{}; double* stereo[]{l.data(),r.data()};double* second[]{z.data()};
  for(double rate:{44100.,48000.,96000.}) {
    c.reset(rate); other.reset(rate); c.render(stereo,2,128,50.); CHECK(std::all_of(l.begin(),l.begin()+128,[](double v){return v==0.;}));
    const auto a=allocations.load(), f=frees.load(); c.queue({64,0,69,127,rara::Action::on});c.render(stereo,2,128,50.); CHECK(allocations.load()==a && frees.load()==f);
    CHECK(c.active()==1); CHECK(std::all_of(l.begin(),l.begin()+64,[](double v){return v==0.;})); CHECK(std::any_of(l.begin()+65,l.begin()+128,[](double v){return std::abs(v)>0.001;}));CHECK(std::equal(l.begin(),l.begin()+128,r.begin()));
    other.render(second,1,128,50.);CHECK(std::all_of(z.begin(),z.begin()+128,[](double v){return v==0.;}));
    c.queue({16,0,69,0,rara::Action::on});c.render(stereo,2,64,50.);CHECK(c.active()==0); CHECK(std::all_of(l.begin()+16,l.begin()+64,[](double v){return v==0.;}));
    for(int n=0;n<17;++n)c.queue({0,0,48+n,127,rara::Action::on}); c.render(stereo,2,256,100.);CHECK(c.active()==16);CHECK(std::all_of(l.begin(),l.begin()+256,[](double v){return std::isfinite(v)&&std::abs(v)<=0.5;}));
    c.queue({0,0,0,0,rara::Action::channelOff});c.render(stereo,2,512,50.);CHECK(c.active()==0);
    c.queue({5,1,60,127,rara::Action::on});c.queue({1,1,62,127,rara::Action::on});c.render(stereo,2,17,50.);CHECK(c.active()==2);
    for(std::size_t i=0;i<rara::maxEvents+1;++i)c.queue({0,0,70,127,rara::Action::on});c.render(stereo,2,1024,50.);CHECK(c.active()==0);
    c.queue({128,0,60,127,rara::Action::on});c.render(stereo,2,128,50.);CHECK(c.active()==0);
    c.queue({0,0,60,127,rara::Action::on});c.render(stereo,2,0,50.); c.render(stereo,2,64,std::numeric_limits<double>::quiet_NaN());CHECK(c.active()==1);CHECK(std::all_of(l.begin(),l.begin()+64,[](double v){return std::isfinite(v);}));
    for(int n=0;n<64;++n)c.render(stereo,2,1024,0.);CHECK(std::abs(l[1000])<1e-10);c.reset(rate);CHECK(c.active()==0);
  }
  auto state=rara::encode(37.5);CHECK(rara::decode(state).value_or(-1)==37.5);auto broken=state;broken[9]^=1;CHECK(!rara::decode(broken));CHECK(!rara::decode(std::span(state).first(19)));CHECK(!rara::decode(rara::encode(-1)));CHECK(!rara::decode(rara::encode(std::numeric_limits<double>::infinity())));CHECK(rara::decode(rara::encode(0)).value_or(-1)==0);
  // Muted state must stay silent on first note after reset (not ramp from default).
  c.reset(48000.,0.);c.queue({0,0,69,127,rara::Action::on});c.render(stereo,2,128,0.);
  CHECK(std::all_of(l.begin(),l.begin()+128,[](double v){return v==0.;}));
  const auto hs=rara::encodeHost(37.5,true);
  auto good=rara::decodeHost(hs);CHECK(good && good->gain==37.5 && good->bypass);
  CHECK(!rara::decodeHost(std::span(hs).first(rara::stateSize)));
  auto invalid=hs;invalid[23]=1;CHECK(!rara::decodeHost(invalid));
  auto readFrom=[](std::span<const std::uint8_t> in){return rara::readHost([in,pos=std::size_t{0}](std::uint8_t* out,int n) mutable {const auto count=std::min({in.size()-pos,static_cast<std::size_t>(n),std::size_t{3}});std::copy_n(in.data()+pos,count,out);pos+=count;return static_cast<int>(count);});};
  CHECK(readFrom(hs).has_value());CHECK(!readFrom(std::span(hs).first(23)));CHECK(!readFrom(invalid));
  std::array<std::uint8_t,rara::hostStateSize+1> oversize{};std::copy(hs.begin(),hs.end(),oversize.begin());CHECK(!readFrom(oversize));
  int total=0;CHECK(!rara::readHost([&total](std::uint8_t* p,int n){std::fill_n(p,n,0);total+=n;return n;}));CHECK(total==rara::hostStateSize+1);
  rara::HostState written{};std::size_t offset=0;
  CHECK(rara::writeHost(hs,[&](std::uint8_t* p,int n){const int count=std::min(n,2);std::copy_n(p,count,written.data()+offset);offset+=count;return count;}));CHECK(written==hs);
  CHECK(!rara::writeHost(hs,[](std::uint8_t*,int){return 0;}));
  std::cout<<"PASS: 3 rates, stereo, event order/offset, 16 voices, overflow, panic, isolation, finite output, gain, reset, owned new/delete, reset mute, state corruption and bounded host stream\n";
}
