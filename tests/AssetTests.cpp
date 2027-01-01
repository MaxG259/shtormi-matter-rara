#include "SampleState.h"
#include <iostream>
#include <chrono>
#include <thread>
#include <condition_variable>
#include <limits>
#include <fstream>
#include <filesystem>
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(false)
using namespace rara;
using Bytes=std::vector<std::uint8_t>;
void tag(Bytes& b,const char* s){b.insert(b.end(),s,s+4);}
void num(Bytes& b,std::uint64_t v,int n,bool be=false){for(int i=0;i<n;++i)b.push_back(std::uint8_t(v>>(8*(be?n-1-i:i))));}
Bytes wave(std::uint32_t frames=4,std::uint32_t rate=44100,unsigned ch=1,unsigned bits=16,unsigned format=1) {
  Bytes b;tag(b,"RIFF");num(b,0,4);tag(b,"WAVE");tag(b,"fmt ");num(b,16,4);num(b,format,2);
  num(b,ch,2);num(b,rate,4);num(b,std::uint64_t(rate)*ch*(bits/8),4);num(b,ch*(bits/8),2);num(b,bits,2);
  tag(b,"data");auto n=std::size_t(frames)*ch*(bits/8);num(b,n,4);b.resize(b.size()+n+(n&1));putLE(b,4,b.size()-8,4);return b;
}
Bytes ai(){
  Bytes b;tag(b,"FORM");num(b,0,4,true);tag(b,"AIFF");tag(b,"COMM");num(b,18,4,true);
  num(b,1,2,true);num(b,4,4,true);num(b,16,2,true);num(b,0x400e,2,true);num(b,0xac44000000000000ull,8,true);
  tag(b,"SSND");num(b,16,4,true);num(b,0,4,true);num(b,0,4,true);
  num(b,0x8000,2,true);num(b,0x4000,2,true);num(b,0,2,true);num(b,0x7fff,2,true);
  for(unsigned i=0;i<4;++i)b[4+i]=std::uint8_t((b.size()-8)>>(8*(3-i)));return b;
}
Bytes aifc(bool withName=true){
  Bytes b;tag(b,"FORM");num(b,0,4,true);tag(b,"AIFC");tag(b,"COMM");num(b,withName?28:22,4,true);
  num(b,1,2,true);num(b,4,4,true);num(b,16,2,true);num(b,0x400e,2,true);num(b,0xac44000000000000ull,8,true);tag(b,"NONE");
  if(withName){num(b,4,1);tag(b,"test");num(b,0,1);}
  tag(b,"SSND");num(b,16,4,true);num(b,0,4,true);num(b,0,4,true);
  num(b,0x8000,2,true);num(b,0x4000,2,true);num(b,0,2,true);num(b,0x7fff,2,true);
  for(unsigned i=0;i<4;++i)b[4+i]=std::uint8_t((b.size()-8)>>(8*(3-i)));return b;
}
template<class Pred> bool until(Pred p){for(int i=0;i<500;++i){if(p())return true;std::this_thread::sleep_for(std::chrono::milliseconds(2));}return false;}
int main(int argc,char** argv){
  auto w=wave();putLE(w,44,0x8000,2);putLE(w,46,0x4000,2);putLE(w,50,0x7fff,2);
  auto a=decodeAudio(w);CHECK(a.asset&&a.asset->rate==44100&&a.asset->frames==4&&a.asset->samples[0]==-1.f&&a.asset->samples[1]==.5f&&a.asset->samples[3]<1.f);
  auto b=decodeAudio(ai());CHECK(b.asset&&b.asset->samples==a.asset->samples);
  auto compressedAiff=decodeAudio(aifc());CHECK(compressedAiff.asset&&compressedAiff.asset->samples==a.asset->samples);
  CHECK(decodeAudio(aifc(false)).error==DecodeError::malformed);
  auto odd=wave(3,22050,1,8);odd[44]=0;odd[45]=128;odd[46]=255;CHECK(decodeAudio(odd).asset->samples[1]==0);
  auto stereo=wave(4,96000,2,24);putLE(stereo,44,0x800000,3);CHECK(decodeAudio(stereo).asset->samples[0]==-1);
  auto floatW=wave(2,48000,1,32,3);putLE(floatW,44,0x7fc00000,4);CHECK(decodeAudio(floatW).error==DecodeError::nonfinite);
  CHECK(!decodeAudio(std::span(w).first(w.size()-1)).asset);
  auto bad=w;putLE(bad,40,0xffffffff,4);CHECK(!decodeAudio(bad).asset);
  CHECK(!decodeAudio(wave(4,99999)).asset);CHECK(!decodeAudio(wave(0)).asset);CHECK(!decodeAudio(wave(44100*600+1)).asset);
  CHECK(validShape(96000,2,96000*600));CHECK(!validShape(96000,2,96000*600+1));
  static_assert(sourceCap>=44u+std::size_t(96000)*2*600*8);
  auto testRoot=std::filesystem::path(argc>1?argv[1]:".");auto maxFile=testRoot/"RARA-QA-max-600s.wav";
  auto big=wave(96000*600,96000,2,16);
  {std::ofstream out(maxFile,std::ios::binary|std::ios::trunc);out.write(reinterpret_cast<const char*>(big.data()),std::streamsize(big.size()));CHECK(out.good());}
  auto max=decodeFile(maxFile);CHECK(max.asset&&max.asset->samples.size()==std::size_t(96000)*2*600);
  big.clear();big.shrink_to_fit();
  std::filesystem::remove(maxFile);CHECK(!std::filesystem::exists(maxFile));
  AssetSnapshot s{max.asset,ImportStatus::ready,DecodeError::none,0,0,max.asset->frames};
  auto state=encodeSampleState(37.5,true,s);CHECK(!state.empty()&&state.size()<sampleStateCap);
  state[50]^=1;CHECK(!decodeSampleState(state));state[50]^=1;
  CHECK(!decodeSampleState(std::span(state).first(state.size()-1)));
  auto legacy=decodeSampleState(encodeHost(24.,true));CHECK(legacy&&legacy->gain==24.&&legacy->bypass&&!legacy->asset);
  auto small=encodeSampleState(11.,false,AssetSnapshot{a.asset,ImportStatus::ready,DecodeError::none,1,1,4});
  auto read=[&](std::span<const std::uint8_t> in){return readSampleHost([in,pos=std::size_t{0}](std::uint8_t* out,int n)mutable{auto k=std::min({in.size()-pos,std::size_t(n),std::size_t(7)});std::copy_n(in.data()+pos,k,out);pos+=k;return int(k);});};
  CHECK(read(small)->trimStart==1);CHECK(!read(std::span(small).first(small.size()-1)));small.push_back(1);CHECK(!read(small));small.pop_back();
  auto oversize=small;putLE(oversize,8,sampleStateCap+1,4);CHECK(!read(oversize));
  // Exercise the maximum embedded sample through short host stream writes and reads.
  auto maxState=std::move(state);
  auto hostFile=testRoot/"RARA-QA-max-state.rasa";
  std::ofstream hostOut(hostFile,std::ios::binary|std::ios::trunc);CHECK(hostOut.good());
  CHECK(writeSampleHost(std::move(maxState),[&](const std::uint8_t* data,int n){auto chunk=std::min(n,64*1024);hostOut.write(reinterpret_cast<const char*>(data),chunk);return hostOut.good()?chunk:0;}));
  hostOut.close();CHECK(hostOut.good());max.asset.reset();s.asset.reset();
  std::ifstream hostIn(hostFile,std::ios::binary);CHECK(hostIn.good());
  auto maxRound=readSampleHost([&](std::uint8_t* data,int n){auto chunk=std::min(n,64*1024);hostIn.read(reinterpret_cast<char*>(data),chunk);return int(hostIn.gcount());});
  CHECK(maxRound&&maxRound->asset&&maxRound->asset->frames==96000*600&&maxRound->trimStart==0&&maxRound->trimEnd==maxRound->asset->frames&&maxRound->bypass);
  CHECK(maxRound->asset->samples.front()==0.f&&maxRound->asset->samples.back()==0.f);hostIn.close();std::filesystem::remove(hostFile);
  // Deliberately stall first decode, queue the next request, keep old until valid publication.
  std::mutex mutex;std::condition_variable cv;bool entered=false,release=false;
  AssetService service([&](const std::filesystem::path& path) {
    if(path=="slow"){std::unique_lock lock(mutex);entered=true;cv.notify_one();cv.wait(lock,[&]{return release;});return a;}
    if(path=="fast")return b;return DecodeResult{nullptr,DecodeError::malformed};
  });
  service.restore(a.asset,0,4);
  const auto* held=service.acquireAudio();CHECK(held&&held->asset.get()==a.asset.get());
  service.submit("slow");bool enteredOk=false;{std::unique_lock lock(mutex);enteredOk=cv.wait_for(lock,std::chrono::seconds(2),[&]{return entered;});}
  service.submit("fast");{std::lock_guard lock(mutex);release=true;}cv.notify_one();CHECK(enteredOk);
  CHECK(until([&]{return service.snapshot().status==ImportStatus::ready;}));CHECK(service.snapshot().asset==b.asset);
  CHECK(held->asset->samples[0]==-1);service.releaseAudio();
  service.submit("bad");CHECK(until([&]{return service.snapshot().status==ImportStatus::error;}));CHECK(service.snapshot().asset==b.asset);
  auto v=service.snapshot().revision;CHECK(service.trim(1,3,v));CHECK(!service.trim(0,4,v));CHECK(!service.trim(3,3,service.snapshot().revision));
  AssetService other;CHECK(!other.snapshot().asset);other.restore(a.asset,0,4);CHECK(other.snapshot().asset!=service.snapshot().asset);
  // No external strong reference masks retirement in this independent instance.
  auto live=decodeAudio(w).asset;std::weak_ptr<const SampleAsset> weak=live;
  other.restore(live,0,4);live.reset();auto* audio=other.acquireAudio();
  CHECK(audio&&!weak.expired());other.restore(b.asset,0,4);CHECK(!weak.expired());
  CHECK(audio->asset->frames==4);other.releaseAudio();other.restore(a.asset,0,4);CHECK(weak.expired());
  // Restore while background import is blocked; late completion cannot replace it.
  bool started=false,finish=false;
  AssetService late([&](const std::filesystem::path&){std::unique_lock lock(mutex);started=true;cv.notify_one();cv.wait(lock,[&]{return finish;});return a;});
  late.submit("slow");bool began=false;{std::unique_lock lock(mutex);began=cv.wait_for(lock,std::chrono::seconds(2),[&]{return started;});}
  late.restore(b.asset,1,3);{std::lock_guard lock(mutex);finish=true;}cv.notify_one();CHECK(began);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));CHECK(late.snapshot().asset==b.asset&&late.snapshot().trimStart==1);
  // Real file-backed import, then restore from embedded state after source deletion.
  if(argc>1) {
    auto file=testRoot/"mat003-test-owned.wav";
    {std::ofstream out(file,std::ios::binary|std::ios::trunc);out.write(reinterpret_cast<const char*>(w.data()),w.size());CHECK(out.good());}
    auto loaded=decodeFile(file);CHECK(loaded.asset&&loaded.asset->frames==4);auto saved=encodeSampleState(33.,false,AssetSnapshot{loaded.asset,ImportStatus::ready,DecodeError::none,0,0,loaded.asset->frames});
    std::filesystem::remove(file);CHECK(!std::filesystem::exists(file));auto restored=decodeSampleState(saved);CHECK(restored&&restored->asset->samples==loaded.asset->samples);
  }
  std::cout<<"PASS bounded WAV/AIFF PCM/float, malformed/oversize, 600s embedded host stream roundtrip, legacy, stream bounds, race, trim, instance isolation and source deletion\n";
}
