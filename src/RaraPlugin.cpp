#include "RaraPlugin.h"
#include "StateCodec.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
using namespace iplug;
using namespace igraphics;
RaraPlugin::RaraPlugin(const InstanceInfo& info) : Plugin(info,MakeConfig(1,1)) {
  GetParam(rara::masterGainId)->InitDouble("Master Gain",rara::defaultGain,0.,100.,0.1,"%");
#if IPLUG_EDITOR
  mMakeGraphicsFunc=[this](){return MakeGraphics(*this,PLUG_WIDTH,PLUG_HEIGHT,PLUG_FPS,GetScaleForScreen(PLUG_WIDTH,PLUG_HEIGHT));};
  mLayoutFunc=[](IGraphics* g){
    g->AttachPanelBackground(IColor(255,24,26,29));
    g->EnableMouseOver(true);
    // Use a system font; no font files or third-party visual assets ship.
    if(g->LoadFont("RaraUI","Arial",ETextStyle::Normal)) {
      auto title=IText(24.f,IColor(255,230,232,235),"RaraUI");
      auto labelText=IText(14.f,IColor(255,193,201,207),"RaraUI");
      g->AttachControl(new ITextControl(IRECT(16,12,404,58),"SHTORMI / RARA",title));
      g->AttachControl(new ITextControl(IRECT(16,64,404,96),"MAT-002  |  Stereo MIDI tone",labelText));
      auto style=DEFAULT_STYLE.WithLabelText(labelText).WithValueText(labelText).WithDrawShadows(false);
      g->AttachControl(new IVSliderControl(IRECT(32,112,388,218),rara::masterGainId,"Master gain",style,true,EDirection::Horizontal));
    } else {
      auto style=DEFAULT_STYLE.WithShowLabel(false).WithShowValue(false).WithDrawShadows(false);
      g->AttachControl(new IVSliderControl(IRECT(32,64,388,180),rara::masterGainId,"",style,false,EDirection::Horizontal));
    }
  };
#endif
}
bool RaraPlugin::SerializeState(IByteChunk& chunk) const {
  auto bytes=rara::encode(GetParam(rara::masterGainId)->Value());
  chunk.PutBytes(bytes.data(),static_cast<int>(bytes.size())); return true;
}
int RaraPlugin::UnserializeState(const IByteChunk& chunk,int startPos) {
  rara::State bytes{};
  if(startPos<0 || startPos>chunk.Size())return -1;
  const auto pos=chunk.GetBytes(bytes.data(),static_cast<int>(bytes.size()),startPos);
  if(pos<0)return -1;
  const auto gain=rara::decode(bytes); if(!gain)return -1;
  GetParam(rara::masterGainId)->Set(*gain); return pos;
}
#if defined(VST3_API)
Steinberg::tresult PLUGIN_API RaraPlugin::getState(Steinberg::IBStream* stream) {
  if(!stream)return Steinberg::kResultFalse;
  const auto bytes=rara::encodeHost(GetParam(rara::masterGainId)->Value(),GetBypassed());
  const auto ok=rara::writeHost(bytes,[stream](std::uint8_t* p,int n){Steinberg::int32 done=0;const auto status=stream->write(p,n,&done);return status==Steinberg::kResultOk?static_cast<int>(done):-1;});
  return ok?Steinberg::kResultOk:Steinberg::kResultFalse;
}
Steinberg::tresult PLUGIN_API RaraPlugin::setState(Steinberg::IBStream* stream) {
  if(!stream)return Steinberg::kResultFalse;
  const auto decoded=rara::readHost([stream](std::uint8_t* p,int n){Steinberg::int32 done=0;const auto status=stream->read(p,n,&done);if(status==Steinberg::kResultOk)return static_cast<int>(done);return status==Steinberg::kResultFalse&&done==0?0:-1;});
  if(!decoded)return Steinberg::kResultFalse;
  GetParam(rara::masterGainId)->Set(decoded->gain);
  UpdateParams(this,decoded->bypass?1:0);
  OnRestoreState();return Steinberg::kResultOk;
}
#endif
#if IPLUG_DSP
void RaraPlugin::OnReset(){core_.reset(GetSampleRate(),GetParam(rara::masterGainId)->Value());}
void RaraPlugin::OnActivate(bool){OnReset();}
void RaraPlugin::ProcessBlock(sample**,sample** outputs,int nFrames){core_.render(outputs,NOutChansConnected(),nFrames,GetParam(rara::masterGainId)->Value());}
void RaraPlugin::ProcessMidiMsg(const IMidiMsg& msg){
  const auto status=msg.StatusMsg();
  if(status==IMidiMsg::kNoteOn || status==IMidiMsg::kNoteOff)core_.queue({msg.mOffset,msg.Channel(),msg.NoteNumber(),msg.Velocity(),status==IMidiMsg::kNoteOn?rara::Action::on:rara::Action::off});
  else if(status==IMidiMsg::kControlChange && (msg.mData1==120 || msg.mData1==123))core_.queue({msg.mOffset,msg.Channel(),0,0,rara::Action::channelOff});
}
#endif
