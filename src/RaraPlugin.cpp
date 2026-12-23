#include "RaraPlugin.h"
#include "SampleState.h"
#include "PatchFile.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <cstdio>
using namespace iplug;
using namespace igraphics;
namespace {
struct RestoreWrite {
  std::atomic<std::uint64_t>& epoch;
  explicit RestoreWrite(std::atomic<std::uint64_t>& e):epoch(e){epoch.fetch_add(1);}
  ~RestoreWrite(){epoch.fetch_add(1);}
};
}
#if IPLUG_EDITOR
namespace {
constexpr int waveformTag=100,rootTag=101,patchTag=102;
class SamplePanel final : public IControl {
public:
  SamplePanel(const IRECT& r,rara::AssetService& assets,const IText& text):IControl(r),assets_(assets),text_(text){SetAccessibleRole(EAccessibleRole::Image);SetAccessibleLabel("Sample waveform. Use trim buttons for keyboard editing.");}
  void Draw(IGraphics& g) override {
    auto snap=assets_.snapshot();
    g.FillRect(IColor(255,17,19,21),mRECT);
    IRECT plot(mRECT.L+8,mRECT.T+6,mRECT.R-8,mRECT.B-25);
    if(snap.asset){
      auto left=plot.L+plot.W()*float(snap.trimStart)/snap.asset->frames;
      auto right=plot.L+plot.W()*float(snap.trimEnd)/snap.asset->frames;
      g.FillRect(IColor(255,43,52,55),IRECT(left,plot.T,right,plot.B));
      float cy=(plot.T+plot.B)*.5f;
      for(std::size_t i=0;i<rara::waveformBins;++i){
        float x=plot.L+plot.W()*(float(i)+.5f)/rara::waveformBins;
        float y=snap.asset->peaks[i]*plot.H()*.46f;
        g.DrawLine(IColor(255,176,204,208),x,cy-y,x,cy+y);
      }
    }
    const char* status="Drop WAV / AIFF / MP3 here";char buf[160]{};
    if(snap.status==rara::ImportStatus::loading)status="Loading sample...";
    else if(snap.status==rara::ImportStatus::error){
      switch(snap.error){
        case rara::DecodeError::limit:status="Unsupported size / rate / duration";break;
        case rara::DecodeError::unsupported:status="Unsupported audio format";break;
        case rara::DecodeError::nonfinite:status="Invalid sample values";break;
        default:status="Import failed; previous sample kept";break;
      }
    }else if(snap.asset){std::snprintf(buf,sizeof(buf),"%.2fs  |  %.2f-%.2fs trim  |  %u Hz  |  %s  |  drag to trim",
      double(snap.asset->frames)/snap.asset->rate,double(snap.trimStart)/snap.asset->rate,double(snap.trimEnd)/snap.asset->rate,snap.asset->rate,snap.asset->channels==1?"mono":"stereo");status=buf;}
    g.DrawText(text_,status,IRECT(mRECT.L+4,mRECT.B-24,mRECT.R-4,mRECT.B-2));
  }
  void OnDrop(const char* path) override {if(path&&*path){try{assets_.submit(std::filesystem::u8path(path));}catch(...){}}SetDirty(false);}
  void OnMouseDown(float x,float y,const IMouseMod&) override {
    if(y>=mRECT.B-25)return;auto s=assets_.snapshot();if(!s.asset||s.status==rara::ImportStatus::loading)return;
    first_=frameAt(x,*s.asset);revision_=s.revision;dragging_=true;
  }
  void OnMouseUp(float x,float,const IMouseMod&) override {
    if(!dragging_)return;dragging_=false;auto s=assets_.snapshot();if(!s.asset||s.revision!=revision_)return;
    auto last=frameAt(x,*s.asset);if(first_!=last)assets_.trim(std::min(first_,last),std::max(first_,last),revision_);SetDirty(false);
  }
private:
  std::uint32_t frameAt(float x,const rara::SampleAsset& a)const noexcept {auto frac=std::clamp((x-mRECT.L-8)/(mRECT.W()-16),0.f,1.f);return std::uint32_t(std::round(frac*a.frames));}
  rara::AssetService& assets_;IText text_;std::uint32_t first_=0;std::uint64_t revision_=0;bool dragging_=false;
};
class RootPanel final : public IControl {
public:
  RootPanel(const IRECT& r,rara::AssetService& a,const IText& t):IControl(r),assets_(a),text_(t){SetAccessibleRole(EAccessibleRole::Label);SetAccessibleLabel("Root pitch status");}
  void Draw(IGraphics& g)override{
    auto s=assets_.snapshot();char text[120]{};const char* label="ROOT | load a sample";
    if(s.asset&&s.manual){std::snprintf(text,sizeof(text),"ROOT | MANUAL MIDI %d  %+d cents",s.manual->midi,s.manual->cents);label=text;}
    else if(s.asset&&s.pitch.certain){std::snprintf(text,sizeof(text),"ROOT | AUTO MIDI %d  %+.1f cents  %.1f Hz  confidence %.0f%%",s.pitch.midi,s.pitch.cents,s.pitch.hz,s.pitch.confidence*100.);label=text;}
    else if(s.asset)label="ROOT | UNCERTAIN - using MIDI 60 until manual choice";
    g.DrawText(text_,label,mRECT);
  }
private:rara::AssetService& assets_;IText text_;
};
}
#endif
RaraPlugin::RaraPlugin(const InstanceInfo& info):Plugin(info,MakeConfig(rara::paramCount,1)){
  for(int id=0;id<rara::paramCount;++id){auto d=rara::paramDefs[id];if(rara::boolParam(id))GetParam(id)->InitBool(d.name,d.initial!=0.);
    else if(id==rara::pShape)GetParam(id)->InitEnum(d.name,0,{"Hann","Triangle","Sine"});
    else if(id==rara::pFilterMode)GetParam(id)->InitEnum(d.name,0,{"LP","HP","BP"});
    else if(id==rara::pTremDivision||id==rara::pDelayDivision)GetParam(id)->InitEnum(d.name,2,{"1/16","1/8","1/4","1/2","1 bar"});
    else GetParam(id)->InitDouble(d.name,d.initial,d.lo,d.hi,d.step,d.unit);}
#if IPLUG_EDITOR
  mMakeGraphicsFunc=[this](){auto* g=MakeGraphics(*this,PLUG_WIDTH,PLUG_HEIGHT,PLUG_FPS,GetScaleForScreen(PLUG_WIDTH,PLUG_HEIGHT));g->SetScaleConstraints(.75f,2.f);return g;};
  mLayoutFunc=[this](IGraphics* g){
    g->AttachPanelBackground(IColor(255,24,26,29));g->EnableMouseOver(true);g->EnableKeyboardNavigation(true);
    if(g->LoadFont("RaraUI","Arial",ETextStyle::Normal)){
      auto title=IText(21.f,IColor(255,230,232,235),"RaraUI");auto text=IText(13.f,IColor(255,193,201,207),"RaraUI");
      auto style=DEFAULT_STYLE.WithLabelText(text).WithValueText(text).WithDrawShadows(false);
      g->AttachControl(new ITextControl(IRECT(16,6,280,38),"SHTORMI / RARA",title));
      auto togglePage=[](IControl* c,bool fx){auto* ui=c->GetUI();ui->ForControlInGroup("sampler",[fx](IControl* x){x->Hide(fx);});ui->ForControlInGroup("fx",[fx](IControl* x){x->Hide(!fx);});ui->SetKeyboardFocus(c);ui->SetAllControlsDirty();};
      g->AttachControl(new IVButtonControl(IRECT(300,8,410,38),[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Open,"matter");if(file.GetLength())openPatch(std::filesystem::u8path(file.Get()));},"Open patch",style));
      g->AttachControl(new IVButtonControl(IRECT(418,8,528,38),[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Save,"matter");if(file.GetLength())savePatch(std::filesystem::u8path(file.Get()));},"Save patch",style));
      g->AttachControl(new IVButtonControl(IRECT(536,8,636,38),[togglePage](IControl* c){togglePage(c,false);},"Sampler",style));
      g->AttachControl(new IVButtonControl(IRECT(644,8,740,38),[togglePage](IControl* c){togglePage(c,true);},"FX",style));
      g->AttachControl(new ITextControl(IRECT(20,572,715,596),patchMessage_.c_str(),text),patchTag);
      auto sampleControl=[&](IControl* c,int tag=kNoTag){g->AttachControl(c,tag,"sampler");};
      sampleControl(new IVButtonControl(IRECT(20,46,220,78),[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Open,"wav aif aiff aifc mp3");if(file.GetLength()){try{assets_.submit(std::filesystem::u8path(file.Get()));}catch(...){patchStatus("Could not start import");}}},"Load WAV / AIFF / MP3",style));
      sampleControl(new IVButtonControl(IRECT(540,46,636,78),[this](IControl*){auto s=assets_.snapshot();if(s.asset)assets_.trim(0,s.asset->frames,s.revision);},"Reset trim",style));
      sampleControl(new IVButtonControl(IRECT(644,46,740,78),[this](IControl*){assets_.clearSample();},"Clear sample",style));
      auto trimNudge=[this](bool start,int direction){auto s=assets_.snapshot();if(!s.asset)return;
        auto step=std::max<std::int64_t>(1,s.asset->frames/100);auto begin=std::int64_t(s.trimStart),end=std::int64_t(s.trimEnd);
        if(start)begin=std::clamp(begin+direction*step,std::int64_t(0),end-1);
        else end=std::clamp(end+direction*step,begin+1,std::int64_t(s.asset->frames));
        assets_.trim(std::uint32_t(begin),std::uint32_t(end),s.revision);
      };
      auto trimBtn=[&](float x,const char* label,const char* accessible,bool start,int direction){auto* c=new IVButtonControl(IRECT(x,46,x+70,78),[trimNudge,start,direction](IControl*){trimNudge(start,direction);},label,style);c->SetAccessibleLabel(accessible);sampleControl(c);};
      trimBtn(228,"Start -","Trim start earlier",true,-1);trimBtn(306,"Start +","Trim start later",true,1);trimBtn(384,"End -","Trim end earlier",false,-1);trimBtn(462,"End +","Trim end later",false,1);
      sampleControl(new SamplePanel(IRECT(20,86,740,182),assets_,text),waveformTag);
      sampleControl(new RootPanel(IRECT(20,186,740,208),assets_,text),rootTag);
      auto rootEdit=[this](int notes,int cents,bool automatic){
        auto s=assets_.snapshot();if(!s.asset)return;
        if(automatic){assets_.setManual({},s.revision);return;}
        rara::ManualRoot r=s.manual.value_or(rara::ManualRoot{s.pitch.certain?s.pitch.midi:60,s.pitch.certain?int(std::round(s.pitch.cents)):0});
        r.midi=std::clamp(r.midi+notes,0,127);r.cents=std::clamp(r.cents+cents,-100,100);assets_.setManual(r,s.revision);
      };
      auto rootBtn=[&](float x,const char* label,int n,int c,bool autoMode){sampleControl(new IVButtonControl(IRECT(x,212,x+136,242),[rootEdit,n,c,autoMode](IControl*){rootEdit(n,c,autoMode);},label,style));};
      rootBtn(20,"Root -",-1,0,false);rootBtn(166,"Root +",1,0,false);rootBtn(312,"Fine -",0,-1,false);rootBtn(458,"Fine +",0,1,false);rootBtn(604,"Auto",0,0,true);
      auto knob=[&](int id,int col,int row,const char* label){float x=20.f+col*102.f,y=270.f+row*98.f;sampleControl(new IVKnobControl(IRECT(x,y,x+94,y+88),id,label,style));};
      sampleControl(new ITextControl(IRECT(20,246,740,268),"A  |  CLASSIC / ENVELOPE",text));
      knob(rara::pAttack,0,0,"Attack");knob(rara::pDecay,1,0,"Decay");knob(rara::pSustain,2,0,"Sustain");knob(rara::pRelease,3,0,"Release");knob(rara::pTune,4,0,"Tune");knob(rara::pCrossfade,5,0,"Loop fade");
      sampleControl(new IVToggleControl(IRECT(632,293,728,337),rara::pLoop,"Loop",style));
      sampleControl(new ITextControl(IRECT(20,357,740,376),"B  |  GRANULAR",text));
      knob(rara::pPosition,0,1,"Position");knob(rara::pSize,1,1,"Size");knob(rara::pDensity,2,1,"Density");knob(rara::pSpray,3,1,"Spray");knob(rara::pGrainPitch,4,1,"Pitch");knob(rara::pSpeed,5,1,"Speed");knob(rara::pShape,6,1,"Shape");
      knob(rara::pSpread,0,2,"Spread");knob(rara::pRandom,1,2,"Random");knob(rara::pMix,4,2,"A/B Mix");knob(rara::pGain,5,2,"Master");
      sampleControl(new IVToggleControl(IRECT(224,491,318,535),rara::pReverse,"Reverse",style));
      sampleControl(new IVToggleControl(IRECT(326,491,420,535),rara::pFreeze,"Freeze",style));
      auto fxControl=[&](IControl* c){g->AttachControl(c,kNoTag,"fx");c->Hide(true);};
      auto label=[&](int row,const char* name){float y=49.f+row*103.f;fxControl(new ITextControl(IRECT(20,y,130,y+95),name,text));};
      auto fxKnob=[&](int row,int col,int id,const char* name){float x=140.f+col*98.f,y=49.f+row*103.f;fxControl(new IVKnobControl(IRECT(x,y,x+90,y+92),id,name,style));};
      auto fxToggle=[&](int row,int col,int id,const char* name){float x=140.f+col*98.f,y=72.f+row*103.f;fxControl(new IVToggleControl(IRECT(x,y,x+90,y+46),id,name,style));};
      label(0,"FILTER");fxToggle(0,0,rara::pFilterOn,"Filter");fxKnob(0,1,rara::pFilterMode,"LP/HP/BP");fxKnob(0,2,rara::pCutoff,"Cutoff");fxKnob(0,3,rara::pResonance,"Q");fxKnob(0,4,rara::pFilterMix,"Mix");
      label(1,"TREMOLO");fxToggle(1,0,rara::pTremOn,"Tremolo");fxKnob(1,1,rara::pTremRate,"Rate");fxKnob(1,2,rara::pTremDepth,"Depth");fxToggle(1,3,rara::pTremSync,"Sync");fxKnob(1,4,rara::pTremDivision,"Division");fxKnob(1,5,rara::pTremMix,"Mix");
      label(2,"CHORUS");fxToggle(2,0,rara::pChorusOn,"Chorus");fxKnob(2,1,rara::pChorusRate,"Rate");fxKnob(2,2,rara::pChorusDepth,"Depth");fxKnob(2,3,rara::pChorusMix,"Mix");
      label(3,"DELAY");fxToggle(3,0,rara::pDelayOn,"Delay");fxKnob(3,1,rara::pDelayTime,"Time");fxKnob(3,2,rara::pDelayFeedback,"Feedback");fxToggle(3,3,rara::pDelaySync,"Sync");fxKnob(3,4,rara::pDelayDivision,"Division");fxKnob(3,5,rara::pDelayMix,"Mix");
      label(4,"REVERB");fxToggle(4,0,rara::pReverbOn,"Reverb");fxKnob(4,1,rara::pReverbDecay,"Decay");fxKnob(4,2,rara::pReverbDamp,"Damp");fxKnob(4,3,rara::pReverbMix,"Mix");fxKnob(4,5,rara::pGain,"Master");
      g->AttachCornerResizer(EUIResizerMode::Scale,false);
    }else{auto style=DEFAULT_STYLE.WithShowLabel(false).WithShowValue(false).WithDrawShadows(false);g->AttachControl(new IVSliderControl(IRECT(32,64,388,180),rara::pGain,"",style,false,EDirection::Horizontal));}
  };
#endif
}
void RaraPlugin::patchStatus(const char* message){
  patchMessage_=message;
#if IPLUG_EDITOR
  if(auto* g=GetUI())if(auto* c=g->GetControlWithTag(patchTag))static_cast<ITextControl*>(c)->SetStr(patchMessage_.c_str());
#endif
}
void RaraPlugin::savePatch(std::filesystem::path path){
  try{
    auto ext=path.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?wchar_t(c+32):c;});
    if(ext!=L".matter"){patchStatus("Choose a .matter filename");return;}
    std::lock_guard lock(restoreMutex_);auto snap=assets_.snapshot();if(snap.status==rara::ImportStatus::loading){patchStatus("Wait for sample import before saving");return;}auto p=parameterValues();auto bytes=rara::encodeSampleState(p[rara::pGain],false,snap,p);
    if(rara::writeMatter(path,bytes))patchStatus("Patch saved | embedded audio");else patchStatus("Patch save failed | previous file kept");
  }catch(...){patchStatus("Patch save failed");}
}
void RaraPlugin::openPatch(const std::filesystem::path& path){
  try{
    auto d=rara::readMatter(path);if(!d){patchStatus("Invalid patch | current sound kept");return;}
    {std::lock_guard lock(restoreMutex_);RestoreWrite transaction(restoreEpoch_);assets_.restore(d->asset,d->trimStart,d->trimEnd,d->manual);
    for(int id=0;id<rara::paramCount;++id)GetParam(id)->Set(d->params[id]);
#if defined(VST3_API)
    UpdateParams(this,GetBypassed()?1:0);
#endif
    }
    OnRestoreState();
#if defined(VST3_API)
    Steinberg::FUnknownPtr<Steinberg::Vst::IComponentHandler2> h(GetComponentHandler());if(h)h->setDirty(true);
#endif
    patchStatus("Patch loaded | embedded audio restored");
  }catch(...){patchStatus("Patch load failed | current sound kept");}
}

rara::Params RaraPlugin::parameterValues()const noexcept{rara::Params p{};for(int i=0;i<rara::paramCount;++i)p[i]=GetParam(i)->Value();return p;}
void RaraPlugin::OnIdle(){
  auto s=assets_.snapshot();
#if IPLUG_EDITOR
  if(s.revision!=uiRevision_){uiRevision_=s.revision;if(auto* g=GetUI()){if(auto* c=g->GetControlWithTag(waveformTag))c->SetDirty(false);if(auto* c=g->GetControlWithTag(rootTag))c->SetDirty(false);}}
#endif
#if defined(VST3_API)
  if(s.editRevision!=notifiedEdit_){notifiedEdit_=s.editRevision;Steinberg::FUnknownPtr<Steinberg::Vst::IComponentHandler2> h(GetComponentHandler());if(h)h->setDirty(true);}
#endif
}
bool RaraPlugin::SerializeState(IByteChunk& chunk)const{
  try{std::lock_guard lock(restoreMutex_);auto p=parameterValues();auto bytes=rara::encodeSampleState(p[rara::pGain],false,assets_.snapshot(),p);if(bytes.empty())return false;chunk.PutBytes(bytes.data(),static_cast<int>(bytes.size()));return true;}catch(...){return false;}
}
int RaraPlugin::UnserializeState(const IByteChunk& chunk,int startPos){
  try{if(startPos<0||startPos>chunk.Size())return -1;auto n=chunk.Size()-startPos;if(n<=0||std::size_t(n)>rara::sampleStateCap)return -1;
    rara::SampleState bytes(static_cast<std::size_t>(n));auto pos=chunk.GetBytes(bytes.data(),n,startPos);if(pos<0)return -1;
    auto d=rara::decodeSampleState(bytes,false);if(!d)return -1;std::lock_guard lock(restoreMutex_);RestoreWrite transaction(restoreEpoch_);assets_.restore(d->asset,d->trimStart,d->trimEnd,d->manual);
    for(int i=0;i<rara::paramCount;++i)GetParam(i)->Set(d->params[i]);return pos;
  }catch(...){return -1;}
}
#if defined(VST3_API)
Steinberg::tresult PLUGIN_API RaraPlugin::getState(Steinberg::IBStream* stream){
  if(!stream)return Steinberg::kResultFalse;
  try{std::lock_guard lock(restoreMutex_);auto p=parameterValues();auto bytes=rara::encodeSampleState(p[rara::pGain],GetBypassed(),assets_.snapshot(),p);
    auto ok=rara::writeSampleHost(std::move(bytes),[stream](std::uint8_t* p,int n){Steinberg::int32 done=0;auto hr=stream->write(p,n,&done);return hr==Steinberg::kResultOk?int(done):-1;});
    return ok?Steinberg::kResultOk:Steinberg::kResultFalse;
  }catch(...){return Steinberg::kResultFalse;}
}
Steinberg::tresult PLUGIN_API RaraPlugin::setState(Steinberg::IBStream* stream){
  if(!stream)return Steinberg::kResultFalse;
  try{auto d=rara::readSampleHost([stream](std::uint8_t* p,int n){Steinberg::int32 done=0;auto hr=stream->read(p,n,&done);if(hr==Steinberg::kResultOk)return int(done);return hr==Steinberg::kResultFalse&&done==0?0:-1;});
    if(!d)return Steinberg::kResultFalse;{std::lock_guard lock(restoreMutex_);RestoreWrite transaction(restoreEpoch_);assets_.restore(d->asset,d->trimStart,d->trimEnd,d->manual);
    for(int i=0;i<rara::paramCount;++i)GetParam(i)->Set(d->params[i]);UpdateParams(this,d->bypass?1:0);}OnRestoreState();return Steinberg::kResultOk;
  }catch(...){return Steinberg::kResultFalse;}
}
#endif
#if IPLUG_DSP
void RaraPlugin::OnReset(){const auto r=std::isfinite(GetSampleRate())?std::clamp(GetSampleRate(),8000.,384000.):48000.;core_.reset(r,parameterValues(),GetTempo());SetTailSize(int(r*33.));}
void RaraPlugin::OnActivate(bool){OnReset();}
void RaraPlugin::ProcessBlock(sample**,sample** outputs,int nFrames){
  const auto before=restoreEpoch_.load();bool coherent=false;auto* view=assets_.acquireAudio(&coherent);auto p=parameterValues();const auto after=restoreEpoch_.load();
  coherent=coherent&&before==after&&!(after&1u);if(coherent&&observedRestore_!=after){observedRestore_=after;core_.restored(GetSampleRate(),p,GetTempo());}
  core_.render(outputs,NOutChansConnected(),nFrames,view,p,coherent,GetTempo());assets_.releaseAudio();
}
void RaraPlugin::ProcessMidiMsg(const IMidiMsg& msg){
  auto status=msg.StatusMsg();
  if(status==IMidiMsg::kNoteOn||status==IMidiMsg::kNoteOff)core_.queue({msg.mOffset,msg.Channel(),msg.NoteNumber(),msg.Velocity(),status==IMidiMsg::kNoteOn?rara::MidiKind::noteOn:rara::MidiKind::noteOff});
  else if(status==IMidiMsg::kControlChange&&(msg.mData1==120||msg.mData1==123))core_.queue({msg.mOffset,msg.Channel(),0,0,rara::MidiKind::allOff});
  else if(status==IMidiMsg::kPitchWheel)core_.queue({msg.mOffset,msg.Channel(),0,(msg.mData2<<7)+msg.mData1,rara::MidiKind::bend});
}
#endif
