#include "RaraPlugin.h"
#include "SampleState.h"
#include "PatchFile.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#if IPLUG_EDITOR
#include "RaraEditor.h"
#endif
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
constexpr int waveformTag=100,rootTag=101,patchTag=102,heroTag=103,meterTag=104;
class SamplePanel final : public IControl {
public:
  using EditTrim=std::function<void(std::uint32_t,std::uint32_t,std::uint64_t)>;
  SamplePanel(const IRECT& r,rara::AssetService& assets,const IText& text,EditTrim edit):IControl(r),assets_(assets),text_(text),edit_(std::move(edit)){SetAccessibleRole(EAccessibleRole::Image);SetAccessibleLabel("Sample waveform. Use trim buttons for keyboard editing.");}
  void Draw(IGraphics& g) override {
    using namespace rara_ui;
    auto snap=assets_.snapshot();
    g.FillRect(IColor(255,231,231,229),mRECT);
    IRECT plot(mRECT.L+8,mRECT.T+6,mRECT.R-8,mRECT.B-25);
    if(snap.asset){
      auto left=plot.L+plot.W()*float(snap.trimStart)/snap.asset->frames;
      auto right=plot.L+plot.W()*float(snap.trimEnd)/snap.asset->frames;
      g.FillRect(paper,IRECT(left,plot.T,right,plot.B));
      float cy=(plot.T+plot.B)*.5f;
      for(std::size_t i=0;i<rara::waveformBins;++i){
        float x=plot.L+plot.W()*(float(i)+.5f)/rara::waveformBins;
        float y=snap.asset->peaks[i]*plot.H()*.46f;
        const auto halfBin=plot.W()/(2.f*rara::waveformBins);
        g.FillRect(x>=left&&x<right?ink:line,IRECT(x-halfBin,cy-y,x+halfBin,cy+y));
      }
      g.DrawLine(ink,left,plot.T,left,plot.B);
      g.DrawLine(ink,right,plot.T,right,plot.B);
      g.FillTriangle(ink,left-4,plot.T,left+4,plot.T,left,plot.T+7);
      g.FillTriangle(ink,right-4,plot.B,right+4,plot.B,right,plot.B-7);
    }
    const char* status="Drop WAV / AIFF / MP3 / FLAC here";char buf[160]{};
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
    auto last=frameAt(x,*s.asset);if(first_!=last)edit_(std::min(first_,last),std::max(first_,last),revision_);SetDirty(false);
  }
private:
  std::uint32_t frameAt(float x,const rara::SampleAsset& a)const noexcept {auto frac=std::clamp((x-mRECT.L-8)/(mRECT.W()-16),0.f,1.f);return std::uint32_t(std::round(frac*a.frames));}
  rara::AssetService& assets_;IText text_;EditTrim edit_;std::uint32_t first_=0;std::uint64_t revision_=0;bool dragging_=false;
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
  static_assert(PLUG_LATENCY==rara::corrosionLatency);
  SetLatency(rara::corrosionLatency);
  for(int id=0;id<rara::paramCount;++id){auto d=rara::paramDefs[id];if(rara::boolParam(id))GetParam(id)->InitBool(d.name,d.initial!=0.);
    else if(id==rara::pShape)GetParam(id)->InitEnum(d.name,0,{"Hann","Triangle","Sine"});
    else if(id==rara::pFilterMode)GetParam(id)->InitEnum(d.name,0,{"LP","HP","BP"});
    else if(id==rara::pTremDivision||id==rara::pDelayDivision)GetParam(id)->InitEnum(d.name,2,{"1/16","1/8","1/4","1/2","1 bar"});
    else if(id==rara::pVoiceMode)GetParam(id)->InitEnum(d.name,0,{"Poly","Mono","Legato"});
    else if(id==rara::pLfo1Shape||id==rara::pLfo2Shape)GetParam(id)->InitEnum(d.name,0,{"Sine","Triangle","Square"});
    else if(id>=rara::pRoute1Source&&id<=rara::pRoute8Depth&&(id-rara::pRoute1Source)%3==0)GetParam(id)->InitEnum(d.name,0,{"Off","Env 2","LFO 1","LFO 2","Velocity","Mod wheel","Macro 1","Macro 2","Macro 3","Macro 4"});
    else if(id>=rara::pRoute1Source&&id<=rara::pRoute8Depth&&(id-rara::pRoute1Source)%3==1)GetParam(id)->InitEnum(d.name,0,{"Tune","Grain pitch","Position","Density","Spread","A/B mix","Cutoff","Level","Size","Spray"});
    else if(id==rara::pCorrOS)GetParam(id)->InitEnum(d.name,0,{"Off","2x","4x"});
    else if(id==rara::pPitchMode)GetParam(id)->InitEnum(d.name,0,{"Classic","Independent"});
    else if(id==rara::pFxOrder||id==rara::pCrushBits)GetParam(id)->InitInt(d.name,int(d.initial),int(d.lo),int(d.hi),d.unit);
    else GetParam(id)->InitDouble(d.name,d.initial,d.lo,d.hi,d.step,d.unit);}
#if IPLUG_EDITOR
  mMakeGraphicsFunc=[this](){auto* g=MakeGraphics(*this,PLUG_WIDTH,PLUG_HEIGHT,PLUG_FPS,GetScaleForScreen(PLUG_WIDTH,PLUG_HEIGHT));g->SetScaleConstraints(.75f,2.f);return g;};
  mLayoutFunc=[this](IGraphics* g){
    using namespace rara_ui;
    g->AttachPanelBackground(ink);g->EnableMouseOver(true);g->EnableKeyboardNavigation(true);
    if(!g->LoadFont("RaraUI","Arial",ETextStyle::Normal)){
      g->AttachControl(new IVSliderControl(IRECT(32,64,388,180),rara::pGain,"Master",DEFAULT_STYLE,false,EDirection::Horizontal));return;}
    const char* boldFont=g->LoadFont("RaraBold","Arial",ETextStyle::Bold)?"RaraBold":"RaraUI";
    const auto txt=IText(12.f,ink,"RaraUI"),white=IText(12.f,paper,"RaraUI");
    const auto section=IText(16.f,ink,boldFont).WithAlign(EAlign::Near),sectionWhite=IText(16.f,paper,boldFont).WithAlign(EAlign::Near);
    auto styleFor=[&](bool dark){return DEFAULT_STYLE.WithLabelText(dark?white:txt).WithValueText(dark?white:txt).WithDrawShadows(false).WithRoundness(0.14f)
      .WithColor(kBG,IColor(0,0,0,0)).WithColor(kFG,dark?IColor(255,32,36,31):IColor(255,224,227,220))
      .WithColor(kPR,dark?IColor(255,55,79,41):IColor(255,211,231,191)).WithColor(kFR,dark?phosphorDim:IColor(255,60,101,44))
      .WithColor(kHL,phosphorWash).WithColor(kX1,dark?phosphor:IColor(255,66,112,47));};
    const auto lightStyle=styleFor(false),darkStyle=styleFor(true);
    IBitmap heroBitmap;
#ifdef RARA_PRIVATE_HERO
    heroBitmap=g->LoadBitmap("rara-hero.png");
#endif
    const bool hasHero=heroBitmap.IsValid();
    g->AttachControl(new Hero(IRECT(0,0,1200,168),peakL_,peakR_,heroBitmap),heroTag);
    if(!hasHero){
      auto heroTitle=IText(58.f,paper,boldFont).WithAlign(EAlign::Near);
      g->AttachControl(new ITextControl(IRECT(290,54,1148,142),"MATTER RARA",heroTitle));
    }
    g->AttachControl(new ITextControl(IRECT(20,17,43,38),"BY",IText(10.f,paper,boldFont)));
    auto mark=g->LoadBitmap("shtormi-logo.png");
    if(mark.IsValid())g->AttachControl(new Logo(IRECT(50,10,151,27),mark));
    else g->AttachControl(new ITextControl(IRECT(50,17,151,36),"SHTORMI",IText(13.f,paper,boldFont).WithAlign(EAlign::Near)));
    if(!hasHero)g->AttachControl(new ITextControl(IRECT(1070,123,1188,152),"VOL 1",IText(22.f,paper,boldFont)));
    g->AttachControl(new Meter(IRECT(940,8,1180,54),peakL_,peakR_,limiterReduction_,pressureReduction_,white),meterTag);
    constexpr std::array<const char*,5> groups{"main","fx-a","fx-b","mod","order"};
    auto switchPage=[groups](IControl* c,int selected){auto* ui=c->GetUI();for(int n=0;n<int(groups.size());++n)ui->ForControlInGroup(groups[n],[n,selected](IControl* control){control->Hide(n!=selected);});ui->SetKeyboardFocus(c);ui->SetAllControlsDirty();};
    const char* tabs[]{"MAIN","FX A","FX B","MOD","CHAIN"};
    for(int n=0;n<5;++n){float x=20.f+n*118.f;g->AttachControl(new OpticButton(IRECT(x,176,x+110,210),[switchPage,n](IControl* c){switchPage(c,n);},tabs[n],darkStyle,true));}
    auto btnTop=[&](float x,float w,const char* name,IActionFunction cb){g->AttachControl(new OpticButton(IRECT(x,176,x+w,210),cb,name,darkStyle,true));};
    btnTop(628,88,"Open",[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Open,"matter");if(file.GetLength())openPatch(std::filesystem::u8path(file.Get()));});
    btnTop(724,88,"Save",[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Save,"matter");if(file.GetLength())savePatch(std::filesystem::u8path(file.Get()));});
    btnTop(820,82,"Undo",[this](IControl*){undoRedo(false);});btnTop(910,82,"Redo",[this](IControl*){undoRedo(true);});btnTop(1000,180,"Randomize texture",[this](IControl*){randomize();});
    g->AttachControl(new ITextControl(IRECT(12,770,1188,796),patchMessage_.c_str(),white),patchTag);
    auto attach=[&](IControl* c,int page,int tag=kNoTag){g->AttachControl(c,tag,groups[page]);if(page)c->Hide(true);};
    auto panel=[&](int page,IRECT r,bool dark){attach(new Panel(r,dark?ink:paper),page);};
    // The active underline belongs to its page, so visibility follows keyboard and mouse changes.
    for(int page=0;page<5;++page){const float x=20.f+page*118.f;panel(page,IRECT(x,211,x+110,214),false);}
    auto label=[&](int page,IRECT r,const char* name,bool dark=false){auto* c=new ITextControl(r,name,dark?sectionWhite:section);c->SetIgnoreMouse(true);attach(c,page);};
    auto knob=[&](int page,IRECT r,int id,const char* name,bool dark=false){
      auto style=(dark?darkStyle:lightStyle).WithValueText(IText(r.W()<80.f?10.f:11.f,paper,"RaraUI"))
        .WithLabelText(IText(11.f,dark?paper:ink,boldFont));
      attach(new MetalKnob(r,id,name,style),page);
    };
    auto toggle=[&](int page,IRECT r,int id,const char* name,bool dark=false){attach(new OpticToggle(r,id,name,dark?darkStyle:lightStyle,dark),page);};
    auto button=[&](int page,IRECT r,const char* name,IActionFunction cb,bool dark=false){attach(new OpticButton(r,cb,name,dark?darkStyle:lightStyle,dark),page);};
    panel(0,IRECT(0,218,460,765),false);panel(0,IRECT(460,218,830,765),true);panel(0,IRECT(830,218,1200,765),false);
    label(0,IRECT(20,224,175,252),"/ SAMPLE");
    button(0,IRECT(182,224,315,252),"Load sample",[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Open,"wav aif aiff aifc mp3 flac");if(file.GetLength())try{assets_.submit(std::filesystem::u8path(file.Get()));}catch(...){patchStatus("Could not start import");}});
    button(0,IRECT(321,224,440,252),"Clear",[this](IControl*){assets_.clearSample();});
    attach(new SamplePanel(IRECT(20,260,440,379),assets_,txt,[this](auto b,auto e,auto r){editTrim(b,e,r);}),0,waveformTag);attach(new RootPanel(IRECT(20,380,440,404),assets_,txt),0,rootTag);
    auto trim=[this](bool start,int direction){auto s=assets_.snapshot();if(!s.asset)return;auto step=std::max<std::int64_t>(1,s.asset->frames/100);
      auto begin=std::int64_t(s.trimStart),end=std::int64_t(s.trimEnd);if(start)begin=std::clamp(begin+direction*step,std::int64_t(0),end-1);else end=std::clamp(end+direction*step,begin+1,std::int64_t(s.asset->frames));editTrim(std::uint32_t(begin),std::uint32_t(end),s.revision);};
    for(int n=0;n<4;++n){const char* names[]{"Start -","Start +","End -","End +"};float x=20.f+n*84.f;button(0,IRECT(x,408,x+79,438),names[n],[trim,n](IControl*){trim(n<2,n%2?1:-1);});}
    button(0,IRECT(356,408,440,438),"Reset trim",[this](IControl*){auto s=assets_.snapshot();if(s.asset)editTrim(0,s.asset->frames,s.revision);});
    auto rootEdit=[this](int notes,int cents,bool automatic){auto s=assets_.snapshot();if(!s.asset)return;if(automatic){editRoot({},s.revision);return;}rara::ManualRoot root=s.manual.value_or(rara::ManualRoot{s.pitch.certain?s.pitch.midi:60,s.pitch.certain?int(std::round(s.pitch.cents)):0});root.midi=std::clamp(root.midi+notes,0,127);root.cents=std::clamp(root.cents+cents,-100,100);editRoot(root,s.revision);};
    const char* rootNames[]{"Root -","Root +","Fine -","Fine +","Auto"};
    for(int n=0;n<5;++n){float x=20.f+n*84.f;button(0,IRECT(x,444,x+79,474),rootNames[n],[rootEdit,n](IControl*){rootEdit(n<2?(n?1:-1):0,n==2?-1:n==3?1:0,n==4);});}
    label(0,IRECT(20,480,440,504),"/ ENVELOPE");
    constexpr int envIds[]{rara::pAttack,rara::pDecay,rara::pSustain,rara::pRelease};const char* envNames[]{"ATTACK","DECAY","SUSTAIN","RELEASE"};
    for(int n=0;n<4;++n){float x=20.f+n*105.f;knob(0,IRECT(x,509,x+98,604),envIds[n],envNames[n]);}
    label(0,IRECT(20,605,440,631),"/ SAMPLER");
    knob(0,IRECT(20,635,119,725),rara::pTune,"TUNE");knob(0,IRECT(125,635,224,725),rara::pCrossfade,"LOOP FADE");knob(0,IRECT(230,635,329,725),rara::pPitchMode,"PITCH MODE");knob(0,IRECT(335,635,434,725),rara::pGain,"MASTER");
    toggle(0,IRECT(20,729,144,758),rara::pLoop,"LOOP");toggle(0,IRECT(150,729,274,758),rara::pReverse,"REVERSE");
    label(0,IRECT(480,224,810,252),"/ GRANULAR",true);
    knob(0,IRECT(488,265,641,381),rara::pPosition,"POSITION",true);knob(0,IRECT(649,265,802,381),rara::pSize,"SIZE",true);
    knob(0,IRECT(488,385,641,501),rara::pDensity,"DENSITY",true);knob(0,IRECT(649,385,802,501),rara::pSpray,"SPRAY",true);
    const int miniIds[]{rara::pGrainPitch,rara::pSpeed,rara::pShape,rara::pSpread,rara::pRandom};const char* miniNames[]{"PITCH","SPEED","SHAPE","SPREAD","RANDOM"};
    for(int n=0;n<5;++n){float x=472.f+n*70.f;knob(0,IRECT(x,505,x+68,579),miniIds[n],miniNames[n],true);}
    toggle(0,IRECT(569,584,721,617),rara::pFreeze,"FREEZE",true);
    panel(0,IRECT(499,622,791,623),false);
    label(0,IRECT(480,627,566,653),"/ BLEND",true);
    knob(0,IRECT(526,634,764,762),rara::pMix,"SAMPLER / GRANULAR",true);
    struct Quick{const char* name;int enable;std::array<int,3> ids;std::array<const char*,3> names;};
    const Quick quick[]{
      {"CORROSION",rara::pCorrOn,{rara::pCorrMidDrive,rara::pCorrMidTone,rara::pCorrMidMix},{"DRIVE","TONE","MIX"}},
      {"DECAY",rara::pCrushOn,{rara::pCrushRate,rara::pCrushBits,rara::pCrushMix},{"RATE","BITS","MIX"}},
      {"CHORUS",rara::pChorusOn,{rara::pChorusDepth,rara::pChorusRate,rara::pChorusMix},{"DEPTH","RATE","MIX"}},
      {"TREMOLO",rara::pTremOn,{rara::pTremRate,rara::pTremDepth,rara::pTremMix},{"RATE","DEPTH","MIX"}},
      {"DELAY",rara::pDelayOn,{rara::pDelayTime,rara::pDelayFeedback,rara::pDelayMix},{"TIME","FB","MIX"}},
      {"REVERB",rara::pReverbOn,{rara::pReverbDecay,rara::pReverbDamp,rara::pReverbMix},{"DECAY","DAMP","MIX"}}
    };
    for(int n=0;n<6;++n){float y=225.f+n*89.f;
      if(n)panel(0,IRECT(846,y-4,1185,y-3),true);
      toggle(0,IRECT(844,y+20,953,y+62),quick[n].enable,quick[n].name);
      for(int k=0;k<3;++k){float x=956.f+k*78.f;knob(0,IRECT(x,y,x+76,y+83),quick[n].ids[k],quick[n].names[k]);}}
    for(int page=1;page<=4;++page)panel(page,IRECT(0,218,1200,765),false);
    auto fxRow=[&](int page,int row,const char* name,int on,std::initializer_list<int> ids){float y=222.f+row*90.f;
      label(page,IRECT(20,y,151,y+28),name);if(on>=0)toggle(page,IRECT(20,y+33,151,y+68),on,"ENABLE");
      unsigned n=0;for(int id:ids){float x=157.f+n++*113.f;knob(page,IRECT(x,y,x+109,y+86),id,rara::paramDefs[id].name);}};
    fxRow(1,0,"FILTER",rara::pFilterOn,{rara::pFilterMode,rara::pCutoff,rara::pResonance,rara::pFilterMix});
    fxRow(1,1,"CORROSION",rara::pCorrOn,{rara::pCorrMidDrive,rara::pCorrSideDrive,rara::pCorrMidTone,rara::pCorrSideTone,rara::pCorrMidMix,rara::pCorrSideMix,rara::pCorrOS});
    fxRow(1,2,"BANDS",-1,{rara::pCorrCross,rara::pCorrLow,rara::pCorrHigh,rara::pCorrComp});
    fxRow(1,3,"DECAY",rara::pCrushOn,{rara::pCrushBits,rara::pCrushRate,rara::pCrushJitter,rara::pCrushDither,rara::pCrushFilter,rara::pCrushMix});
    fxRow(1,4,"CHORUS",rara::pChorusOn,{rara::pChorusRate,rara::pChorusDepth,rara::pChorusMix});
    fxRow(1,5,"TREMOLO",rara::pTremOn,{rara::pTremRate,rara::pTremDepth,rara::pTremSync,rara::pTremDivision,rara::pTremMix});
    fxRow(2,0,"DELAY",rara::pDelayOn,{rara::pDelayTime,rara::pDelayFeedback,rara::pDelaySync,rara::pDelayDivision,rara::pDelayMix});
    fxRow(2,1,"REVERB",rara::pReverbOn,{rara::pReverbDecay,rara::pReverbDamp,rara::pReverbMix});
    fxRow(2,2,"RADIANCE",rara::pRadianceOn,{rara::pRadianceDrive,rara::pRadianceFreq,rara::pRadianceMix,rara::pRadianceGain});
    fxRow(2,3,"PRESSURE",rara::pPressureOn,{rara::pPressureLowFreq,rara::pPressureHighFreq,rara::pPressureLowThreshold,rara::pPressureMidThreshold,rara::pPressureHighThreshold,rara::pPressureRatio});
    fxRow(2,4,"DYNAMICS",-1,{rara::pPressureAttack,rara::pPressureRelease,rara::pPressureMakeup,rara::pPressureMix});
    fxRow(2,5,"EXPANSION",rara::pExpansionOn,{rara::pExpansionWidth,rara::pExpansionMonoFreq,rara::pExpansionMonoAmount,rara::pExpansionMix});
    // Ceiling controls share chain page with fixed-last position.
    fxRow(3,0,"VOICE",-1,{rara::pVoiceMode,rara::pGlide,rara::pModAttack,rara::pModDecay,rara::pModSustain,rara::pModRelease});
    fxRow(3,1,"MODULATION",-1,{rara::pLfo1Rate,rara::pLfo1Shape,rara::pLfo2Rate,rara::pLfo2Shape,rara::pMacro1,rara::pMacro2,rara::pMacro3,rara::pMacro4});
    label(3,IRECT(20,405,1180,433),"/ MODULATION MATRIX  |  SOURCE -> TARGET / DEPTH");
    for(int n=0;n<rara::modRouteCount;++n){const float x=20.f+(n/4)*580.f,y=438.f+(n%4)*78.f;
      char name[16]{};std::snprintf(name,sizeof(name),"ROUTE %d",n+1);label(3,IRECT(x,y,x+106,y+74),name);
      knob(3,IRECT(x+112,y,x+258,y+74),rara::routeSource(n),"SOURCE");
      knob(3,IRECT(x+264,y,x+410,y+74),rara::routeTarget(n),"TARGET");
      knob(3,IRECT(x+416,y,x+560,y+74),rara::routeDepth(n),"DEPTH");}
    label(4,IRECT(24,225,600,263),"/ FX ORDER  |  MOVE MODULES");
    for(unsigned n=0;n<9;++n){float y=268.f+n*44.f;attach(new OrderLabel(IRECT(30,y,425,y+40),n,section),4);
      if(n>0)button(4,IRECT(430,y,510,y+40),"UP",[this,n](IControl*){moveEffect(n,-1);});
      if(n<8)button(4,IRECT(520,y,600,y+40),"DOWN",[this,n](IControl*){moveEffect(n,1);});}
    label(4,IRECT(30,670,600,708),"10   CEILING  |  FIXED LAST");
    label(4,IRECT(650,225,1180,263),"/ CEILING");
    toggle(4,IRECT(650,273,840,308),rara::pCeilingOn,"LIMITER");
    knob(4,IRECT(650,324,820,454),rara::pCeilingThreshold,"CEILING");
    knob(4,IRECT(830,324,1000,454),rara::pCeilingRelease,"RELEASE");
    label(4,IRECT(650,490,1180,540),"24 SAMPLES FIXED LATENCY");
    label(4,IRECT(650,548,1180,598),"FILTER STAYS PER VOICE");
    g->AttachCornerResizer(EUIResizerMode::Scale,false);
  };

#endif
}
#if IPLUG_EDITOR
void RaraPlugin::syncHistory(){
  const auto epoch=restoreEpoch_.load();std::weak_ptr<const rara::SampleAsset> now=assets_.snapshot().asset;
  if(epoch!=historyEpoch_||historyAsset_.owner_before(now)||now.owner_before(historyAsset_)){historyEpoch_=epoch;historyAsset_=now;history_.clear();gesturing_.fill(false);}
}
void RaraPlugin::BeginInformHostOfParamChangeFromUI(int id){
  syncHistory();if(id>=0&&id<rara::paramCount&&!gesturing_[id]){gesturing_[id]=true;gestureBefore_[id]=GetParam(id)->Value();}
  Plugin::BeginInformHostOfParamChangeFromUI(id);
}
void RaraPlugin::EndInformHostOfParamChangeFromUI(int id){
  Plugin::EndInformHostOfParamChangeFromUI(id);syncHistory();
  if(id>=0&&id<rara::paramCount&&gesturing_[id]){gesturing_[id]=false;auto after=parameterValues(),before=after;before[id]=gestureBefore_[id];history_.record(before,after);}
}
void RaraPlugin::SendParameterValueFromUI(int id,double normalized){
  syncHistory();const bool valid=id>=0&&id<rara::paramCount;const auto previous=valid?GetParam(id)->Value():0.;Plugin::SendParameterValueFromUI(id,normalized);
  if(valid&&!gesturing_[id]){auto after=parameterValues(),before=after;before[id]=previous;history_.record(before,after);}
  if(id>=0&&id<rara::paramCount)SendParameterValueFromDelegate(id,normalized,true);
}
bool RaraPlugin::applyUiParams(const rara::Params& reference,const rara::Params& values,bool record){
  if(!rara::validParams(values))return false;syncHistory();const auto before=parameterValues();
  for(int id=0;id<rara::paramCount;++id)if(reference[id]!=values[id]&&std::abs(before[id]-reference[id])>1e-8*std::max(1.,std::abs(reference[id]))){history_.clear();return false;}
  // Individual host edits are grouped only in the local journal. No history is
  // written by host automation or state recall. Publish one coherent DSP snapshot.
  {RestoreWrite batch(parameterEpoch_);
    for(int id=0;id<rara::paramCount;++id)if(reference[id]!=values[id]){
      Plugin::BeginInformHostOfParamChangeFromUI(id);
      const auto normalized=GetParam(id)->ToNormalized(values[id]);Plugin::SendParameterValueFromUI(id,normalized);
      Plugin::EndInformHostOfParamChangeFromUI(id);SendParameterValueFromDelegate(id,normalized,true);
    }
  }
  if(record){auto after=parameterValues(),old=after;for(int id=0;id<rara::paramCount;++id)if(reference[id]!=values[id])old[id]=reference[id];history_.record(old,after);}return true;
}
void RaraPlugin::undoRedo(bool redo){
  syncHistory();const auto current=parameterValues();const auto sample=assets_.snapshot();auto next=redo?history_.redo(current,&sample):history_.undo(current,&sample);
  if(!next){patchStatus("No edit available | host or sample may have changed");return;}
  const bool ok=next->sample?assets_.editSample(next->sample->start,next->sample->end,next->sample->manual,sample.revision):applyUiParams(current,next->params,false);
  if(ok)patchStatus(redo?"Edit restored":"Edit undone");else{history_.clear();patchStatus("Edit cancelled | newer host or sample value");}
}
void RaraPlugin::editTrim(std::uint32_t start,std::uint32_t end,std::uint64_t revision){
  syncHistory();auto before=assets_.snapshot();if(assets_.trim(start,end,revision))history_.recordSample(before,assets_.snapshot());
}
void RaraPlugin::editRoot(std::optional<rara::ManualRoot> root,std::uint64_t revision){
  syncHistory();auto before=assets_.snapshot();if(assets_.setManual(root,revision))history_.recordSample(before,assets_.snapshot());
}
void RaraPlugin::randomize(){
  const auto current=parameterValues();if(applyUiParams(current,rara::randomizeTexture(current,randomSeed_),true))patchStatus("Texture randomized | sample and master unchanged");else patchStatus("Randomize cancelled | newer host value");
}
void RaraPlugin::moveEffect(unsigned slot,int direction){
  auto p=parameterValues();auto order=rara::decodeOrder(unsigned(p[rara::pFxOrder]));const auto to=int(slot)+direction;
  if(slot>=order.size()||to<0||to>=int(order.size()))return;
  std::swap(order[slot],order[std::size_t(to)]);auto rank=rara::encodeOrder(order);if(!rank)return;
  const auto current=p;p[rara::pFxOrder]=*rank;if(applyUiParams(current,p,true))patchStatus("FX chain reordered | CEILING stays last");else patchStatus("Reorder cancelled | newer host value");
}
#endif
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
  if(auto* g=GetUI()){if(auto* c=g->GetControlWithTag(heroTag))c->SetDirty(false);if(auto* c=g->GetControlWithTag(meterTag))c->SetDirty(false);}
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
void RaraPlugin::OnReset(){const auto r=std::isfinite(GetSampleRate())?std::clamp(GetSampleRate(),8000.,384000.):48000.;lastParams_=parameterValues();core_.reset(r,lastParams_,GetTempo());SetTailSize(int(r*33.));}
void RaraPlugin::OnActivate(bool){OnReset();}
void RaraPlugin::ProcessBlock(sample**,sample** outputs,int nFrames){
  const auto before=restoreEpoch_.load();bool coherent=false;auto* view=assets_.acquireAudio(&coherent);const auto paramBefore=parameterEpoch_.load();auto p=parameterValues();const auto paramAfter=parameterEpoch_.load();if(paramBefore!=paramAfter||(paramAfter&1u))p=lastParams_;else lastParams_=p;const auto after=restoreEpoch_.load();
  coherent=coherent&&before==after&&!(after&1u);if(coherent&&observedRestore_!=after){observedRestore_=after;core_.restored(GetSampleRate(),p,GetTempo());}
  core_.render(outputs,NOutChansConnected(),nFrames,view,p,coherent,GetTempo());assets_.releaseAudio();
  float l=0.f,r=0.f;
  if(outputs&&NOutChansConnected()>0&&outputs[0])for(int i=0;i<nFrames;++i)l=std::max(l,float(std::abs(outputs[0][i])));
  if(outputs&&NOutChansConnected()>1&&outputs[1])for(int i=0;i<nFrames;++i)r=std::max(r,float(std::abs(outputs[1][i])));
  peakL_.store(l,std::memory_order_relaxed);peakR_.store(r,std::memory_order_relaxed);
  limiterReduction_.store(float(1.-core_.limiterGain()),std::memory_order_relaxed);
  const auto gains=core_.pressureGains();pressureReduction_.store(float(1.-*std::min_element(gains.begin(),gains.end())),std::memory_order_relaxed);
}
void RaraPlugin::ProcessMidiMsg(const IMidiMsg& msg){
  auto status=msg.StatusMsg();
  if(status==IMidiMsg::kNoteOn||status==IMidiMsg::kNoteOff)core_.queue({msg.mOffset,msg.Channel(),msg.NoteNumber(),msg.Velocity(),status==IMidiMsg::kNoteOn?rara::MidiKind::noteOn:rara::MidiKind::noteOff});
  else if(status==IMidiMsg::kControlChange&&(msg.mData1==120||msg.mData1==123))core_.queue({msg.mOffset,msg.Channel(),0,0,rara::MidiKind::allOff});
  else if(status==IMidiMsg::kControlChange&&msg.mData1==1)core_.queue({msg.mOffset,msg.Channel(),0,msg.mData2,rara::MidiKind::modWheel});
  else if(status==IMidiMsg::kPitchWheel)core_.queue({msg.mOffset,msg.Channel(),0,(msg.mData2<<7)+msg.mData1,rara::MidiKind::bend});
}
#endif
