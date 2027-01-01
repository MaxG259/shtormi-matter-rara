#include "SampleAsset.h"
#include "SampleState.h"
#include "PitchAnalyzer.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <iostream>
#include <numbers>
using Microsoft::WRL::ComPtr;
#define HR(x) do{auto hr=(x);if(FAILED(hr)){std::cerr<<"MF fail line "<<__LINE__<<" 0x"<<std::hex<<static_cast<unsigned>(hr)<<"\n";return false;}}while(false)
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(false)
bool createMp3(const std::filesystem::path& out,unsigned rate,unsigned channels,unsigned seconds){
  ComPtr<IMFSinkWriter> writer;HR(MFCreateSinkWriterFromURL(out.c_str(),nullptr,nullptr,&writer));
  ComPtr<IMFMediaType> mp3,pcm;
  HR(MFCreateMediaType(&mp3));HR(mp3->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));HR(mp3->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_MP3));
  HR(mp3->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,rate));HR(mp3->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,channels));
  HR(mp3->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,channels==1?8000:16000));
  DWORD stream=0;HR(writer->AddStream(mp3.Get(),&stream));
  HR(MFCreateMediaType(&pcm));HR(pcm->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));HR(pcm->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM));
  HR(pcm->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,rate));HR(pcm->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,channels));
  HR(pcm->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16));HR(pcm->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,2*channels));HR(pcm->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,2*channels*rate));
  HR(writer->SetInputMediaType(stream,pcm.Get(),nullptr));HR(writer->BeginWriting());
  // 100 ms blocks, 440 Hz, deterministic authored QA fixture (no copyrighted music).
  unsigned frames=rate/10;auto bytes=frames*channels*2;
  for(unsigned n=0;n<seconds*10;++n){
    ComPtr<IMFMediaBuffer> buffer;HR(MFCreateMemoryBuffer(bytes,&buffer));BYTE* data=nullptr;HR(buffer->Lock(&data,nullptr,nullptr));
    for(unsigned i=0;i<frames;++i){auto v=std::int16_t(10000*std::sin(2*std::numbers::pi*440*i/rate));for(unsigned c=0;c<channels;++c){auto at=(i*channels+c)*2;data[at]=BYTE(v);data[at+1]=BYTE(std::uint16_t(v)>>8);}}
    HR(buffer->Unlock());HR(buffer->SetCurrentLength(bytes));ComPtr<IMFSample> sample;HR(MFCreateSample(&sample));HR(sample->AddBuffer(buffer.Get()));
    HR(sample->SetSampleTime(LONGLONG(n)*1000000));HR(sample->SetSampleDuration(1000000));HR(writer->WriteSample(stream,sample.Get()));
  }
  HR(writer->Finalize());return true;
}
int main(int argc,char** argv){
  CHECK(argc==2);auto root=std::filesystem::path(argv[1]);CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
  auto mono=root/"RARA-QA-A4-mono.mp3",stereo=root/"RARA-QA-A4-stereo.mp3",overMinute=root/"RARA-QA-61s.mp3",overCap=root/"RARA-QA-601s.mp3";
  CHECK(createMp3(mono,44100,1,1));CHECK(createMp3(stereo,48000,2,2));CHECK(createMp3(overMinute,44100,1,61));CHECK(createMp3(overCap,44100,1,601));MFShutdown();CoUninitialize();
  for(auto p:{mono,stereo}){
    auto d=rara::decodeFile(p);if(!d.asset)std::cerr<<"decode error "<<int(d.error)<<" "<<p.string()<<"\n";
    CHECK(d.asset);CHECK(d.asset->frames>40000);CHECK(d.asset->samples.size()==std::size_t(d.asset->frames)*d.asset->channels);
    auto pitch=rara::analyzePitch(*d.asset,0,d.asset->frames);CHECK(pitch.certain&&pitch.midi==69&&std::abs(pitch.cents)<10);
    auto snapshot=rara::AssetSnapshot{d.asset,rara::ImportStatus::ready,rara::DecodeError::none,0,0,d.asset->frames};
    auto state=rara::encodeSampleState(20.,false,snapshot);auto recovered=rara::decodeSampleState(state);CHECK(recovered&&recovered->asset->samples==d.asset->samples);
  }
  auto pastMinute=rara::decodeFile(overMinute);CHECK(pastMinute.asset&&pastMinute.asset->frames>44100*60);
  CHECK(!rara::decodeFile(overCap).asset);
  std::ifstream in(stereo,std::ios::binary|std::ios::ate);auto length=in.tellg();CHECK(length>100);
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));in.seekg(0);in.read(reinterpret_cast<char*>(bytes.data()),length);in.close();
  CHECK(rara::decodeMp3(bytes).asset);bytes.pop_back();CHECK(!rara::decodeMp3(bytes).asset);
  std::vector<std::uint8_t> junk(1024,0xff);CHECK(!rara::decodeMp3(junk).asset);
  std::cout<<"PASS native Windows MP3 encode/decode authored mono 44.1k stereo 48k; A4 pitch, embedded state, 61s accepted, 601s rejected, truncated/random rejected\n";
}
