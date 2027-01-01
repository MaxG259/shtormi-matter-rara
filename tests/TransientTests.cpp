#include "SampleAsset.h"
#include <iostream>
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(false)
using namespace rara;
using Bytes=std::vector<std::uint8_t>;
void tag(Bytes& b,const char* s){b.insert(b.end(),s,s+4);}
void put(Bytes& b,std::uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(std::uint8_t(v>>(8*i)));}
Bytes wavWithCues() {
  Bytes b;tag(b,"RIFF");put(b,0,4);tag(b,"WAVE");
  tag(b,"fmt ");put(b,16,4);put(b,1,2);put(b,1,2);put(b,48000,4);put(b,96000,4);put(b,2,2);put(b,16,2);
  tag(b,"cue ");put(b,52,4);put(b,2,4);
  for(auto frame:{120u,360u}) {put(b,frame,4);put(b,frame,4);tag(b,"data");put(b,0,4);put(b,0,4);put(b,frame,4);}
  tag(b,"data");put(b,800,4);b.resize(b.size()+800);

  const auto size=std::uint32_t(b.size()-8);for(unsigned i=0;i<4;++i)b[4+i]=std::uint8_t(size>>(i*8));
  return b;
}
int main() {
  auto decoded=decodeAudio(wavWithCues());
  CHECK(decoded.asset&&decoded.asset->regions==std::vector<std::uint32_t>({120,360}));
  CHECK(decoded.asset->transients.empty());
  CHECK(snapGrainStart(*decoded.asset,380,100,400,1,1.)==360.);
  CHECK(snapGrainStart(*decoded.asset,380,370,400,1,1.)==380.);
  CHECK(snapGrainStart(*decoded.asset,380,100,400,1,.4)==380.);
  CHECK(snapGrainStart(*decoded.asset,380,100,400,0,10.)==380.);
  CHECK(snapGrainStart(*decoded.asset,380,100,400,2,10.)==380.);

  SampleAsset a;a.rate=48000;a.channels=1;a.frames=9600;a.samples.resize(a.frames);
  for(std::uint32_t f=2400;f<3600;++f)a.samples[f]=.2f;
  for(std::uint32_t f=7200;f<8400;++f)a.samples[f]=.7f;
  buildWaveform(a);
  CHECK(a.transients==std::vector<std::uint32_t>({2400,7200}));
  CHECK(snapGrainStart(a,7300,7000,9000,2,3.)==7200.);
  CHECK(snapGrainStart(a,7300,7300,9000,2,3.)==7300.);
  CHECK(snapGrainStart(a,7300,0,7100,2,3.)==7300.);
  CHECK(snapGrainStart(a,std::numeric_limits<double>::quiet_NaN(),0,9000,2,3.)!=
        snapGrainStart(a,std::numeric_limits<double>::quiet_NaN(),0,9000,2,3.));

  auto malformed=wavWithCues();malformed[40]=0xff;malformed[41]=0xff;
  CHECK(decodeAudio(malformed).error==DecodeError::malformed);
  std::cout<<"PASS bounded WAV cue points, offline transient detection, trim/hold snapping and disabled modes\n";
}
