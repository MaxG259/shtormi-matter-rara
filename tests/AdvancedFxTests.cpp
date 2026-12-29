#include "AdvancedFx.h"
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
double amplitude(double re,double im,int n){return 2.*std::hypot(re,im)/n;}
double alias(int mode,double drive){
  auto p=defaults();p[pCorrOn]=1;p[pCorrMidDrive]=drive;p[pCorrComp]=0;p[pCorrOS]=mode;Corrosion c;c.reset(48000,p);
  double energy=0.,fundRe=0.,fundIm=0.;constexpr int n=4800;
  for(int i=0;i<2*n;++i){
    double t=i/48000.;auto x=.6*std::sin(2*std::numbers::pi*9000*t);auto y=c.process({x,x},p);
    if(i>=n){energy+=y.l*y.l;fundRe+=y.l*std::cos(2*std::numbers::pi*9000*t);fundIm+=y.l*std::sin(2*std::numbers::pi*9000*t);}
  }const double fundamental=amplitude(fundRe,fundIm,n);return std::sqrt(std::max(0.,2.*energy/n-fundamental*fundamental))/fundamental;
}
int main(){
  // Compare both phases against direct convolution, including ring wrap and reset.
  Halfband33 up,down;
  std::array<double,33> taps{};
  double sum=0.;
  for(int k=0;k<33;++k){
    const int n=k-16;
    const double sinc=n==0?.5:std::sin(std::numbers::pi*n*.5)/(std::numbers::pi*n);
    taps[k]=sinc*(.54-.46*std::cos(2.*std::numbers::pi*k/32.));sum+=taps[k];
  }
  std::array<Stereo,33> h{};
  auto reference=[&](Stereo x){
    for(int k=32;k>0;--k)h[k]=h[k-1];
    h[0]=x;Stereo y{};
    for(int k=0;k<33;++k)y=add(y,scale(h[k],taps[k]/sum));
    return y;
  };
  auto near=[](Stereo a,Stereo b){return std::abs(a.l-b.l)<1e-12&&std::abs(a.r-b.r)<1e-12;};
  for(int phase=0;phase<2;++phase){
    h={};
    for(int i=0;i<512;++i){
      if(i==203){up.reset();down.reset();h={};}
      Stereo x{std::sin(i*.79),std::cos(i*.31)},z{-.5*x.r,x.l};
      if(phase==0){
        const auto pair=up.interpolate(x);
        CHECK(near(pair[0],reference(scale(x,2.))));
        CHECK(near(pair[1],reference({})));
      }else{
        CHECK(near(down.decimate(x,z),reference(x)));
        reference(z);
      }
    }
  }
  auto p=defaults();Corrosion c;c.reset(48000,p);auto a=allocs.load(),d=frees.load();
  for(int n=0;n<100;++n){Stereo x{n==0?.25:0.,n==0?-.5:0.};auto y=c.process(x,p);CHECK(y.l==(n==corrosionLatency?.25:0.)&&y.r==(n==corrosionLatency?-.5:0.));}
  CHECK(allocs.load()==a&&frees.load()==d);
  // Enabled oversampling paths must retain the rack's fixed 24-sample peak latency.
  for(int mode=0;mode<=2;++mode){
    p=defaults();p[pCorrOn]=1;p[pCorrOS]=mode;Corrosion active;active.reset(48000,p);
    for(int n=0;n<24000;++n)active.process({},p); // settle the wet ramp before measuring
    std::array<double,96> response{};
    for(int n=0;n<int(response.size());++n)response[n]=active.process({n==0?1.:0.,0.},p).l;
    const auto peak=std::size_t(std::max_element(response.begin(),response.end(),[](double x,double y){return std::abs(x)<std::abs(y);})-response.begin());
    CHECK(peak==corrosionLatency&&std::abs(response[peak])>.1);
  }
  // Switching oversampling fades through delayed dry, then the new path settles at the same latency.
  p=defaults();p[pCorrOn]=1;p[pCorrMidDrive]=24;p[pCorrComp]=0;p[pCorrOS]=0;Corrosion transitioning;transitioning.reset(48000,p);
  double previous=0.;for(int n=0;n<24000;++n)previous=transitioning.process({.2,0.},p).l;
  p[pCorrOS]=2;transitioning.begin(p);double largestStep=0.;
  for(int n=0;n<1200;++n){auto y=transitioning.process({.2,0.},p);CHECK(std::isfinite(y.l));largestStep=std::max(largestStep,std::abs(y.l-previous));previous=y.l;}
  CHECK(largestStep<.02);
  for(int n=0;n<24000;++n)transitioning.process({},p);
  std::array<double,96> switchedResponse{};
  for(int n=0;n<int(switchedResponse.size());++n)switchedResponse[n]=transitioning.process({n==0?1.:0.,0.},p).l;
  const auto switchedPeak=std::size_t(std::max_element(switchedResponse.begin(),switchedResponse.end(),[](double x,double y){return std::abs(x)<std::abs(y);})-switchedResponse.begin());
  CHECK(switchedPeak==corrosionLatency&&std::abs(switchedResponse[switchedPeak])>.1);
  p=defaults();p[pCorrOn]=1;p[pCorrMidDrive]=24;p[pCorrSideDrive]=0;p[pCorrComp]=0;
  c.reset(48000,p);double monoPeak=0.,sidePeak=0.;
  for(int i=0;i<4800;++i){auto s=.2*std::sin(2*std::numbers::pi*440*i/48000.);auto y=c.process({s,s},p);monoPeak=std::max(monoPeak,std::abs(y.l));CHECK(y.l==y.r);}
  c.reset(48000,p);for(int i=0;i<4800;++i){auto s=.2*std::sin(2*std::numbers::pi*440*i/48000.);auto y=c.process({s,-s},p);sidePeak=std::max(sidePeak,std::abs(y.l));CHECK(std::abs(y.l+y.r)<1e-10);}
  CHECK(monoPeak>.65&&std::abs(sidePeak-.2)<1e-6);
  for(double drive:{24.,36.}){auto off=alias(0,drive),x2=alias(1,drive),x4=alias(2,drive);std::cout<<"9k nonfundamental RMS ratio drive="<<drive<<" off="<<off<<" 2x="<<x2<<" 4x="<<x4<<"\n";CHECK(x2<off&&x4<off);}
  Decimator crush; p=defaults();p[pCrushOn]=1;p[pCrushBits]=5;p[pCrushRate]=7;p[pCrushDither]=100;p[pCrushJitter]=100;
  crush.reset(48000,p);Decimator duplicate;duplicate.reset(48000,p);bool changed=false;
  for(int n=0;n<5000;++n){Stereo x{.4*std::sin(.1*n),.1*std::cos(.1*n)};auto y=crush.process(x),z=duplicate.process(x);CHECK(y.l==z.l&&y.r==z.r&&std::isfinite(y.l));changed|=std::abs(y.l-x.l)>.01;}CHECK(changed);
  crush.reset(48000,p);for(int n=0;n<1000;++n){auto y=crush.process({});CHECK(y.l==0.&&y.r==0.);}
  Radiance rad;p=defaults();p[pRadianceOn]=1;p[pRadianceDrive]=0;p[pRadianceMix]=100;rad.reset(48000,p);
  for(int n=0;n<1000;++n){Stereo x{.3*std::sin(.1*n),.2*std::cos(.1*n)};auto y=rad.process(x);CHECK(y.l==x.l&&y.r==x.r);}
  p[pRadianceDrive]=24;rad.reset(48000,p);rad.process({});auto excited=rad.process({.2,.2});CHECK(excited.l>.2);
  Pressure press;p=defaults();p[pPressureOn]=1;p[pPressureRatio]=1;press.reset(48000,p);
  for(int n=0;n<10000;++n){Stereo x{.35*std::sin(.1*n),.2*std::cos(.1*n)};auto y=press.process(x);CHECK(std::abs(y.l-x.l)<1e-12&&std::abs(y.r-x.r)<1e-12);}
  p[pPressureRatio]=20;p[pPressureLowThreshold]=-30;p[pPressureMidThreshold]=-30;p[pPressureHighThreshold]=-30;press.reset(48000,p);
  double gain=0.;for(int i=0;i<48000;++i){auto y=press.process({.8,.8});if(i>45000)gain=std::max(gain,y.l);}CHECK(gain<.2);
  Expansion exp;p=defaults();p[pExpansionOn]=1;p[pExpansionWidth]=0;exp.reset(48000,p);
  for(int i=0;i<1000;++i){auto y=exp.process({.3*std::sin(i*.1),.2*std::cos(i*.1)});CHECK(y.l==y.r);}
  p[pExpansionWidth]=150;p[pExpansionMonoAmount]=100;exp.reset(48000,p);
  double low=0.,high=0.;for(int i=0;i<48000;++i){auto x=std::sin(2*std::numbers::pi*20*i/48000.);auto y=exp.process({x,-x});if(i>24000)low+=y.l*y.l;}
  exp.reset(48000,p);for(int i=0;i<48000;++i){auto x=std::sin(2*std::numbers::pi*5000*i/48000.);auto y=exp.process({x,-x});if(i>24000)high+=y.l*y.l;}CHECK(high>low*20);
  Ceiling ceiling;p=defaults();p[pCeilingOn]=1;p[pCeilingThreshold]=-6;ceiling.reset(48000,p);
  for(int n=0;n<48000;++n){auto y=ceiling.process({2.*std::sin(n*.03),.2});CHECK(std::max(std::abs(y.l),std::abs(y.r))<=dbGain(-6)+1e-10);}
  p[pCeilingOn]=0;ceiling.begin(48000,p);for(int n=0;n<10000;++n)ceiling.process({});CHECK(ceiling.process({.8,.2}).l==.8);
  std::cout<<"PASS Corrosion latency/M-S/alias, Decay deterministic dither and silence, Radiance, Pressure reconstruction/compression, Expansion mono bass, Ceiling peaks\n";
}
