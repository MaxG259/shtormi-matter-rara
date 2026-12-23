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
#endif

namespace rara {
namespace {
struct MP3Shape {std::uint32_t rate=0,channels=0;std::uint64_t frames=0;};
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
struct LockedBuffer {
  IMFMediaBuffer* buffer=nullptr;BYTE* data=nullptr;DWORD len=0;bool locked=false;
  explicit LockedBuffer(IMFMediaBuffer* b):buffer(b){locked=SUCCEEDED(buffer->Lock(&data,nullptr,&len));}
  ~LockedBuffer(){if(locked)buffer->Unlock();}
};
#endif
}
DecodeResult decodeMp3(std::span<const std::uint8_t> bytes) {
  auto fail=[](DecodeError e){return DecodeResult{nullptr,e};};
  if(bytes.size()>sourceCap)return fail(DecodeError::limit);
  const auto shape=mp3Shape(bytes);if(!shape)return fail(DecodeError::malformed);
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
      FAILED(ba->SetString(MF_BYTESTREAM_CONTENT_TYPE,L"audio/mpeg"))||
      FAILED(ba->SetString(MF_BYTESTREAM_ORIGIN_NAME,L"rara.mp3")))return fail(DecodeError::io);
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
      FAILED(native->GetGUID(MF_MT_SUBTYPE,&subtype))||subtype!=MFAudioFormat_MP3)return fail(DecodeError::unsupported);
  ComPtr<IMFMediaType> target;
  if(FAILED(MFCreateMediaType(&target))||FAILED(target->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio))||
      FAILED(target->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM))||
      FAILED(target->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16))||
      FAILED(target->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,shape->rate))||
      FAILED(target->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,shape->channels))||
      FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,nullptr,target.Get())))return fail(DecodeError::unsupported);
  auto matches=[&]{
    ComPtr<IMFMediaType> actual;GUID sub{};UINT32 r=0,ch=0,bits=0;
    return SUCCEEDED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,&actual))&&
      SUCCEEDED(actual->GetGUID(MF_MT_SUBTYPE,&sub))&&sub==MFAudioFormat_PCM&&
      SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&r))&&r==shape->rate&&
      SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&ch))&&ch==shape->channels&&
      SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits))&&bits==16;
  };
  if(!matches())return fail(DecodeError::unsupported);
  auto a=std::make_shared<SampleAsset>();a->rate=shape->rate;a->channels=shape->channels;
  const auto max=std::min<std::uint64_t>(std::uint64_t(a->rate)*secondsCap*a->channels,decodedCap/4);
  a->samples.reserve(static_cast<std::size_t>(std::min(max,shape->frames*a->channels)));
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
      LockedBuffer lock(buffer.Get());if(!lock.locked||lock.len%(2*a->channels))return fail(DecodeError::malformed);
      std::size_t count=lock.len/2;
      if(count>max-a->samples.size())return fail(DecodeError::limit);
      for(std::size_t i=0;i<count;++i){
        auto v=std::uint16_t(lock.data[2*i]|(std::uint16_t(lock.data[2*i+1])<<8));
        a->samples.push_back((v>=32768?float(v)-65536.f:float(v))/32768.f);
      }
      empty=count?0:empty+1;
    }else ++empty;
    if(empty>128)return fail(DecodeError::malformed);
    ended=(flags&MF_SOURCE_READERF_ENDOFSTREAM)!=0;
  }
  if(!ended)return fail(DecodeError::limit);
  a->frames=std::uint32_t(a->samples.size()/a->channels);
  if(!validAsset(*a))return fail(DecodeError::malformed);
  buildWaveform(*a);return {a,DecodeError::none};
#endif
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
  return decoded;
}
} // namespace rara
