#include "SampleAsset.h"
#include "SampleState.h"
#include <iostream>
#include <numbers>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#endif
using Bytes=std::vector<std::uint8_t>;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
void appendBE(Bytes& b,std::uint64_t v,unsigned n){for(unsigned i=n;i;--i)b.push_back(std::uint8_t(v>>(8*(i-1))));}
std::uint32_t crc(std::span<const std::uint8_t> b,unsigned width,unsigned poly){
  unsigned r=0,mask=(1u<<width)-1,high=1u<<(width-1);
  for(auto v:b){r^=unsigned(v)<<(width-8);for(unsigned n=0;n<8;++n)r=((r<<1)^((r&high)?poly:0))&mask;}
  return r;
}
void frameNumber(Bytes& b,unsigned n){
  if(n<128)b.push_back(std::uint8_t(n));
  else if(n<2048){b.push_back(std::uint8_t(0xc0|(n>>6)));b.push_back(std::uint8_t(0x80|(n&63)));}
  else{b.push_back(std::uint8_t(0xe0|(n>>12)));b.push_back(std::uint8_t(0x80|((n>>6)&63)));b.push_back(std::uint8_t(0x80|(n&63)));}
}
// Original deterministic QA signal, verbatim subframes; this independent fixture
// doesn't depend on the Windows FLAC encoder. Full frame CRC8/16 and PCM MD5.
struct Fixture {Bytes encoded;std::vector<float> expected;};
Fixture makeFlac(unsigned rate,unsigned channels,unsigned bits,unsigned frames,bool constant=false){
  constexpr unsigned block=1024;
  Bytes b{'f','L','a','C',0x80,0,0,34};
  appendBE(b,block,2);appendBE(b,block,2);appendBE(b,0,3);appendBE(b,0,3);
  appendBE(b,(std::uint64_t(rate)<<44)|(std::uint64_t(channels-1)<<41)|(std::uint64_t(bits-1)<<36)|frames,8);
  b.resize(42);
  Bytes pcm;std::vector<float> expected;
  if(!constant){pcm.reserve(std::size_t(frames)*channels*(bits/8));expected.reserve(std::size_t(frames)*channels);}
  for(unsigned pos=0,num=0;pos<frames;pos+=block,++num){
    unsigned count=std::min(block,frames-pos);
    std::size_t start=b.size();
    b.push_back(0xff);b.push_back(0xf8);b.push_back(0x70);
    b.push_back(std::uint8_t(((channels-1)<<4)|((bits==16?4:bits==24?6:0)<<1)));
    frameNumber(b,num);appendBE(b,count-1,2);
    b.push_back(std::uint8_t(crc(std::span<const std::uint8_t>(b).subspan(start),8,7)));
    auto value=[&](unsigned i,unsigned c)->std::int32_t{
      if(constant)return 0;
      return std::int32_t((double(std::uint64_t(1)<<(bits-1))*.25)*std::sin(2*std::numbers::pi*(c?330.:440.)*(pos+i)/rate));
    };
    for(unsigned c=0;c<channels;++c){
      b.push_back(constant?0:2);
      for(unsigned i=0;i<(constant?1:count);++i)appendBE(b,std::uint32_t(value(i,c)),bits/8);
    }
    appendBE(b,crc(std::span<const std::uint8_t>(b).subspan(start),16,0x8005),2);
    for(unsigned i=0;!constant&&i<count;++i)for(unsigned c=0;c<channels;++c){
      auto v=value(i,c);expected.push_back(float(double(v)/double(std::uint64_t(1)<<(bits-1))));
      for(unsigned n=0;n<bits/8;++n)pcm.push_back(std::uint8_t(std::uint32_t(v)>>(8*n)));
    }
  }
  if(!constant){
    BCRYPT_ALG_HANDLE alg=nullptr;
    auto opened=BCryptOpenAlgorithmProvider(&alg,BCRYPT_MD5_ALGORITHM,nullptr,0);
    if(opened<0)throw std::runtime_error("Cannot initialize MD5 fixture");
    auto hashed=BCryptHash(alg,nullptr,0,pcm.data(),ULONG(pcm.size()),b.data()+26,16);
    BCryptCloseAlgorithmProvider(alg,0);
    if(hashed<0)throw std::runtime_error("Cannot hash fixture");
  }
  return {std::move(b),std::move(expected)};
}
int main(int argc,char** argv){
  CHECK(argc==2);auto root=std::filesystem::path(argv[1]);
  for(auto [rate,channels,bits]:{std::array<unsigned,3>{44100,1,16},std::array<unsigned,3>{48000,2,24}}){
    auto f=makeFlac(rate,channels,bits,rate);
    auto path=root/(channels==1?"RARA-QA-mono16.flac":"RARA-QA-stereo24.flac");
    {std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(f.encoded.data()),f.encoded.size());CHECK(out.good());}
    auto d=rara::decodeFile(path);if(!d.asset)std::cerr<<"decode error "<<int(d.error)<<" bits="<<bits<<"\n";
    CHECK(d.asset);CHECK(d.asset->rate==rate&&d.asset->channels==channels&&d.asset->frames==rate);CHECK(d.asset->samples==f.expected);
    auto snap=rara::AssetSnapshot{d.asset,rara::ImportStatus::ready,rara::DecodeError::none,0,0,d.asset->frames};
    auto recovered=rara::decodeSampleState(rara::encodeSampleState(20.,false,snap));CHECK(recovered&&recovered->asset->samples==d.asset->samples);
    auto corrupt=f.encoded;corrupt[26]^=1;CHECK(!rara::decodeFlac(corrupt).asset);
    corrupt=f.encoded;corrupt.pop_back();CHECK(!rara::decodeFlac(corrupt).asset);
    corrupt=f.encoded;corrupt[5]=0xff;CHECK(!rara::decodeFlac(corrupt).asset);
  }
  auto overSixty=makeFlac(96000,2,16,96000*61,true);
  auto decodedPastMinute=rara::decodeFlac(overSixty.encoded);CHECK(decodedPastMinute.asset&&decodedPastMinute.asset->frames==96000*61);
  auto max=makeFlac(96000,2,16,96000*600,true);
  auto decoded=rara::decodeFlac(max.encoded);CHECK(decoded.asset&&decoded.asset->frames==96000*600);
  auto tooLong=makeFlac(96000,2,16,96000*601,true);CHECK(rara::decodeFlac(tooLong.encoded).error==rara::DecodeError::limit);
  std::cout<<"PASS FLAC PCM exact 16/24-bit, digest/corrupt/truncated, 61s/600s accepted, 601s rejected, embedded state\n";
}
