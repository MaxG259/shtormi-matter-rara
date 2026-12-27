#include "SampleAsset.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <bcrypt.h>
#endif

namespace rara {
namespace {
struct CompressedShape {std::uint32_t rate=0,channels=0;std::uint64_t frames=0;unsigned bits=16;};
using MP3Shape=CompressedShape;
struct FlacInfo {CompressedShape shape;std::array<std::uint8_t,16> md5{};};
// STREAMINFO must be first and unique. Reject over-limit sources before calling the
// OS decoder. Unknown sample count is bounded by the decoder's hard PCM limit.
std::optional<FlacInfo> flacInfo(std::span<const std::uint8_t> b) {
  using namespace audio_detail;
  if(b.size()<42||!four(b,0,"fLaC")||(b[4]&127)!=0||number(b,5,3,true)!=34)return {};
  auto packed=number(b,18,8,true);
  FlacInfo info;
  info.shape={std::uint32_t(packed>>44),std::uint32_t(((packed>>41)&7)+1),packed&0xfffffffffull,unsigned(((packed>>36)&31)+1)};
  std::copy_n(b.begin()+26,16,info.md5.begin());
  std::size_t p=4;bool first=true,last=false;
  while(!last) {
    if(b.size()-p<4)return {};
    auto type=b[p]&127;last=(b[p]&128)!=0;
    auto count=std::size_t(number(b,p+1,3,true));
    if((!first&&type==0)||type>6||count>b.size()-p-4)return {};
    p+=4+count;first=false;
  }
  if(b.size()-p<6||b[p]!=0xff||(b[p+1]&0xfe)!=0xf8)return {};
  return info;
}
// Strict, bounded frame walking; no resynchronization over corruption or free-bitrate guessing.
// ID3 metadata and conventional ID3v1 tail are permitted, other containers are not.
std::optional<MP3Shape> mp3Shape(std::span<const std::uint8_t> b) {
  std::size_t p=0,end=b.size();
  if(end>=10&&b[0]=='I'&&b[1]=='D'&&b[2]=='3'){
    if(b[3]<2||b[3]>4||b[4]==0xff)return {};
    std::size_t n=0;for(int i=6;i<10;++i){if(b[i]&0x80)return {};n=(n<<7)|b[i];}
    p=10+n+((b[3]==4&&(b[5]&0x10))?10:0);
    if(p>end)return {};
  }
  if(end>=128&&b[end-128]=='T'&&b[end-127]=='A'&&b[end-126]=='G')end-=128;
  if(p>=end)return {};
  MP3Shape shape;
  constexpr unsigned mpeg1[]{0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
  constexpr unsigned mpeg2[]{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
  constexpr unsigned rates[]{44100,48000,32000};
  while(p<end){
    if(end-p<4)return {};
    auto h=std::uint32_t(audio_detail::number(b,p,4,true));
    const auto version=(h>>19)&3,layer=(h>>17)&3,br=(h>>12)&15,sr=(h>>10)&3,pad=(h>>9)&1;
    if((h&0xffe00000u)!=0xffe00000u||version==1||layer!=1||!br||br==15||sr==3||(h&3)==2)return {};
    const auto rate=rates[sr]/(version==3?1u:(version==2?2u:4u));
    const auto ch=((h>>6)&3)==3?1u:2u;
    if(rate<22050||rate>96000)return {};
    const auto length=(version==3?144000u*mpeg1[br]:72000u*mpeg2[br])/rate+pad;
    if(length<4||length>end-p)return {};
    if(!shape.rate){shape.rate=rate;shape.channels=ch;}
    if(shape.rate!=rate||shape.channels!=ch)return {};
    shape.frames+=version==3?1152:576;
    // Allow standard encoder padding at preflight only; the decoded result must meet the hard cap.
    if(shape.frames>std::uint64_t(rate)*secondsCap+2304)return {};
    p+=length;
  }
  if(!shape.frames)return {};
  return shape;
}
#ifdef _WIN32
using Microsoft::WRL::ComPtr;
struct COMScope {
  HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  ~COMScope(){if(SUCCEEDED(hr))CoUninitialize();}
  bool valid()const{return SUCCEEDED(hr)||hr==RPC_E_CHANGED_MODE;}
};
struct MFScope {
  HRESULT hr=MFStartup(MF_VERSION,MFSTARTUP_LITE);
  ~MFScope(){if(SUCCEEDED(hr))MFShutdown();}
};
// STREAMINFO digest is an integrity check, not an authentication mechanism.
struct FlacDigest {
  BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
  std::vector<std::uint8_t> object;
  bool begin() {
    DWORD size=0,done=0;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_MD5_ALGORITHM,nullptr,0)<0||
       BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&size),sizeof(size),&done,0)<0)return false;
    object.resize(size);
    return BCryptCreateHash(alg,&hash,object.data(),size,nullptr,0,0)>=0;
  }
  bool update(BYTE* p,DWORD n){return BCryptHashData(hash,p,n,0)>=0;}
  bool match(const std::array<std::uint8_t,16>& expected){
    std::array<std::uint8_t,16> actual{};
    return BCryptFinishHash(hash,actual.data(),DWORD(actual.size()),0)>=0&&actual==expected;
  }
  ~FlacDigest(){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
};
struct LockedBuffer {
  IMFMediaBuffer* buffer=nullptr;BYTE* data=nullptr;DWORD len=0;bool locked=false;
  explicit LockedBuffer(IMFMediaBuffer* b):buffer(b){locked=SUCCEEDED(buffer->Lock(&data,nullptr,&len));}
  ~LockedBuffer(){if(locked)buffer->Unlock();}
};
#endif
}
static DecodeResult decodeCompressed(std::span<const std::uint8_t> bytes,const CompressedShape* shape,const FlacInfo* flac) {
  auto fail=[](DecodeError e){return DecodeResult{nullptr,e};};
#ifndef _WIN32
  return fail(DecodeError::unsupported);
#else
  // Use only the OS-shipped MF codec. Input is an immutable bounded in-memory stream,
  // so resolver never receives a URL, and decoder cannot chase a replaced source file.
  COMScope com;if(!com.valid())return fail(DecodeError::unsupported);
  MFScope mf;if(FAILED(mf.hr))return fail(DecodeError::unsupported);
  ComPtr<IStream> memory;memory.Attach(SHCreateMemStream(bytes.data(),static_cast<UINT>(bytes.size())));
  if(!memory)return fail(DecodeError::io);
  ComPtr<IMFByteStream> stream;
  if(FAILED(MFCreateMFByteStreamOnStream(memory.Get(),&stream)))return fail(DecodeError::io);
  ComPtr<IMFAttributes> ba;if(FAILED(stream.As(&ba))||
      FAILED(ba->SetString(MF_BYTESTREAM_CONTENT_TYPE,flac?L"audio/flac":L"audio/mpeg"))||
      FAILED(ba->SetString(MF_BYTESTREAM_ORIGIN_NAME,flac?L"rara.flac":L"rara.mp3")))return fail(DecodeError::io);
  ComPtr<IMFAttributes> options;
  if(FAILED(MFCreateAttributes(&options,2))||FAILED(options->SetUINT32(MF_READWRITE_DISABLE_CONVERTERS,TRUE)))return fail(DecodeError::io);
  ComPtr<IMFSourceReader> reader;
  if(FAILED(MFCreateSourceReaderFromByteStream(stream.Get(),options.Get(),&reader)))return fail(DecodeError::malformed);
  if(FAILED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE))||
      FAILED(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM,TRUE)))return fail(DecodeError::malformed);
  ComPtr<IMFMediaType> native;
  GUID kind{},subtype{};
  if(FAILED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,0,&native))||
      FAILED(native->GetGUID(MF_MT_MAJOR_TYPE,&kind))||kind!=MFMediaType_Audio||
      FAILED(native->GetGUID(MF_MT_SUBTYPE,&subtype))||
      (flac?(subtype!=MFAudioFormat_FLAC&&subtype!=MFAudioFormat_PCM):(subtype!=MFAudioFormat_MP3)))return fail(DecodeError::unsupported);
  ComPtr<IMFMediaType> target;
  if(FAILED(MFCreateMediaType(&target))||FAILED(target->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio))||
      FAILED(target->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM))||
      FAILED(target->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,shape->bits))||
      FAILED(target->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,shape->rate))||
      FAILED(target->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,shape->channels))||
      FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,nullptr,target.Get())))return fail(DecodeError::unsupported);
  auto matches=[&]{
    ComPtr<IMFMediaType> actual;GUID sub{};UINT32 r=0,ch=0,bits=0;
    return SUCCEEDED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,&actual))&&
      SUCCEEDED(actual->GetGUID(MF_MT_SUBTYPE,&sub))&&sub==MFAudioFormat_PCM&&
      SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&r))&&r==shape->rate&&
      SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&ch))&&ch==shape->channels&&
      SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits))&&bits==shape->bits;
  };
  if(!matches())return fail(DecodeError::unsupported);
  auto a=std::make_shared<SampleAsset>();a->rate=shape->rate;a->channels=shape->channels;
  const auto max=std::min<std::uint64_t>(std::uint64_t(a->rate)*secondsCap*a->channels,decodedCap/4);
  a->samples.reserve(static_cast<std::size_t>(shape->frames?std::min(max,shape->frames*a->channels):max));
  const unsigned sampleBytes=shape->bits/8;
  FlacDigest digest;
  const bool checkDigest=flac&&std::any_of(flac->md5.begin(),flac->md5.end(),[](auto n){return n!=0;});
  if(checkDigest&&!digest.begin())return fail(DecodeError::unsupported);
  bool ended=false;unsigned empty=0;
  // Every iteration either progresses by samples or spends a limited no-progress budget.
  for(std::size_t n=0;n<20000&&!ended;++n){
    DWORD flags=0;ComPtr<IMFSample> sample;
    if(FAILED(reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM,0,nullptr,&flags,nullptr,&sample))||
       (flags&MF_SOURCE_READERF_ERROR))return fail(DecodeError::malformed);
    if((flags&(MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED|MF_SOURCE_READERF_NATIVEMEDIATYPECHANGED))&&!matches())return fail(DecodeError::unsupported);
    if(sample){
      ComPtr<IMFMediaBuffer> buffer;
      if(FAILED(sample->ConvertToContiguousBuffer(&buffer)))return fail(DecodeError::malformed);
      LockedBuffer lock(buffer.Get());if(!lock.locked||lock.len%(sampleBytes*a->channels))return fail(DecodeError::malformed);
      std::size_t count=lock.len/sampleBytes;
      if(count>max-a->samples.size())return fail(DecodeError::limit);
      if(checkDigest&&!digest.update(lock.data,lock.len))return fail(DecodeError::malformed);
      const auto sign=std::uint64_t(1)<<(shape->bits-1);
      const auto pcm=std::span<const std::uint8_t>(lock.data,lock.len);
      for(std::size_t i=0;i<count;++i){
        auto v=audio_detail::number(pcm,i*sampleBytes,sampleBytes,false);
        a->samples.push_back(float((v&sign?double(v)-double(sign*2):double(v))/double(sign)));
      }
      empty=count?0:empty+1;
    }else ++empty;
    if(empty>128)return fail(DecodeError::malformed);
    ended=(flags&MF_SOURCE_READERF_ENDOFSTREAM)!=0;
  }
  if(!ended)return fail(DecodeError::limit);
  a->frames=std::uint32_t(a->samples.size()/a->channels);
  if(flac&&((shape->frames&&a->frames!=shape->frames)||(checkDigest&&!digest.match(flac->md5))))return fail(DecodeError::malformed);
  if(!validAsset(*a))return fail(DecodeError::malformed);
  buildWaveform(*a);return {a,DecodeError::none};
#endif
}
DecodeResult decodeMp3(std::span<const std::uint8_t> bytes) {
  if(bytes.size()>sourceCap)return {nullptr,DecodeError::limit};
  auto shape=mp3Shape(bytes);if(!shape)return {nullptr,DecodeError::malformed};
  return decodeCompressed(bytes,&*shape,nullptr);
}
DecodeResult decodeFlac(std::span<const std::uint8_t> bytes) {
  if(bytes.size()>sourceCap)return {nullptr,DecodeError::limit};
  auto info=flacInfo(bytes);if(!info)return {nullptr,DecodeError::malformed};
  const auto& s=info->shape;
  if(s.bits!=16&&s.bits!=24&&s.bits!=32)return {nullptr,DecodeError::unsupported};
  if(!validShape(s.rate,s.channels,1)||(s.frames&&(s.frames>std::uint64_t(s.rate)*secondsCap||s.frames*s.channels>decodedCap/4)))return {nullptr,DecodeError::limit};
  return decodeCompressed(bytes,&s,&*info);
}
DecodeResult decodeFile(const std::filesystem::path& path) {
  std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return {nullptr,DecodeError::io};
  const auto length=in.tellg();if(length<0)return {nullptr,DecodeError::io};
  if(std::uint64_t(length)>sourceCap)return {nullptr,DecodeError::limit};
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));in.seekg(0);
  if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return {nullptr,DecodeError::io};
  if(in.peek()!=std::char_traits<char>::eof())return {nullptr,DecodeError::io};
  auto decoded=decodeAudio(bytes);if(decoded.error!=DecodeError::unsupported)return decoded;
  auto ext=path.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?wchar_t(c+32):c;});
  if(ext==L".mp3")return decodeMp3(bytes);
  if(ext==L".flac")return decodeFlac(bytes);
  return decoded;
}
} // namespace rara
