#include "RaraPlugin.h"
#include "SampleState.h"
#include "PatchFile.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#if IPLUG_EDITOR
#include "RaraEditor.h"
#include "Mp3Export.h"
#include "SampleDropTarget.h"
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
    if (!snap.asset) {
      g.FillRect(ink,plot);
      for (float x=plot.L+10;x<plot.R;x+=18)
        g.DrawLine(IColor(65,107,141,98),x,plot.T,x,plot.B);
      drawReticleCorners(g,plot,phosphor);
      g.DrawText(IText(19.f,phosphor,"RaraUI"),snap.status==rara::ImportStatus::loading ? "READING AUDIO" : "[ + ]  DROP SAMPLE HERE",plot);
    }
    const char* status="WAV   /   AIFF   /   MP3   /   FLAC      +      10 MIN MAX";char buf[160]{};
    if(snap.status==rara::ImportStatus::loading)status="Loading sample...";
    else if(snap.status==rara::ImportStatus::error){
      switch(snap.error){
        case rara::DecodeError::limit:status="Unsupported size / rate / duration";break;
        case rara::DecodeError::unsupported:status="Unsupported audio format";break;
        case rara::DecodeError::nonfinite:status="Invalid sample values";break;
        case rara::DecodeError::io:status="Could not read file; previous sample kept";break;
        default:status="Invalid audio data; previous sample kept";break;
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
    else if(id==rara::pGrKey)GetParam(id)->InitEnum(d.name,0,{"Pitch","Percent","Regions"});
    else if(id==rara::pTransientMode)GetParam(id)->InitEnum(d.name,0,{"Off","Regions","Detect"});
    else if(id==rara::pPitchMode)GetParam(id)->InitEnum(d.name,0,{"Classic","Independent"});
    else if(id==rara::pFxOrder||id==rara::pCrushBits)GetParam(id)->InitInt(d.name,int(d.initial),int(d.lo),int(d.hi),d.unit);
    else GetParam(id)->InitDouble(d.name,d.initial,d.lo,d.hi,d.step,d.unit);}
#if IPLUG_EDITOR
  RECT area{};
  float initialScale = 1.f;
  if (SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0)) {
    const float fit = std::min((area.right-area.left-48)/float(PLUG_WIDTH),
                               (area.bottom-area.top-108)/float(PLUG_HEIGHT));
    initialScale = std::clamp(std::floor(fit*40.f)/40.f,.75f,1.5f);
  }
  SetEditorSize(int(std::round(PLUG_WIDTH*initialScale)),int(std::round(PLUG_HEIGHT*initialScale)));
  mMakeGraphicsFunc=[this,initialScale](){
    auto* g=MakeGraphics(*this,PLUG_WIDTH,PLUG_HEIGHT,PLUG_FPS,initialScale);g->SetScaleConstraints(.75f,2.f);return g;};
  mLayoutFunc=[this](IGraphics* g){
    using namespace rara_ui;
    g->AttachPanelBackground(ink);g->EnableMouseOver(true);g->EnableKeyboardNavigation(true);
    if(!g->LoadFont("RaraUI","Arial",ETextStyle::Normal)){
      g->AttachControl(new IVSliderControl(IRECT(32,64,388,180),rara::pGain,"Master",DEFAULT_STYLE,false,EDirection::Horizontal));return;}
    const char* boldFont=g->LoadFont("RaraBold","Arial",ETextStyle::Bold)?"RaraBold":"RaraUI";
    const auto txt=IText(14.f,ink,"RaraUI"),white=IText(14.f,paper,"RaraUI");
    const auto section=IText(16.f,ink,boldFont).WithAlign(EAlign::Near),sectionWhite=IText(16.f,paper,boldFont).WithAlign(EAlign::Near);
    auto styleFor=[&](bool dark){return DEFAULT_STYLE.WithLabelText(dark?white:txt).WithValueText(dark?white:txt).WithDrawShadows(false).WithRoundness(0.32f)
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
    constexpr std::array<const char*,4> groups{"main","fx","mod","order"};
    auto switchPage=[groups](IControl* c,int selected){auto* ui=c->GetUI();for(int n=0;n<int(groups.size());++n)ui->ForControlInGroup(groups[n],[n,selected](IControl* control){control->Hide(n!=selected);});ui->SetKeyboardFocus(c);ui->SetAllControlsDirty();};
    const char* tabs[]{"MAIN","FX","MOD","CHAIN"};
    for(int n=0;n<int(groups.size());++n){float x=20.f+n*144.f;g->AttachControl(new OpticButton(IRECT(x,176,x+136,210),[switchPage,n](IControl* c){switchPage(c,n);},tabs[n],darkStyle,true));}
    auto btnTop=[&](float x,float w,const char* name,IActionFunction cb){g->AttachControl(new OpticButton(IRECT(x,176,x+w,210),cb,name,darkStyle,true));};
    btnTop(628,88,"Open",[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Open,"matter");if(file.GetLength())openPatch(std::filesystem::u8path(file.Get()));});
    btnTop(724,88,"Save",[this](IControl* c){WDL_String file,path;c->GetUI()->PromptForFile(file,path,EFileAction::Save,"matter");if(file.GetLength())savePatch(std::filesystem::u8path(file.Get()));});
    btnTop(820,82,"Undo",[this](IControl*){undoRedo(false);});btnTop(910,82,"Redo",[this](IControl*){undoRedo(true);});btnTop(1000,180,"Randomize texture",[this](IControl*){randomize();});
    g->AttachControl(new ITextControl(IRECT(185,770,900,796),patchMessage_.c_str(),white),patchTag);
    g->AttachControl(new OpticButton(IRECT(910,768,1040,798),[this](IControl*){startExport();},"Export MP3",darkStyle,true));
    g->AttachControl(new ExportDrag(IRECT(1050,768,1172,798),dragPath_));
    auto attach=[&](IControl* c,int page,int tag=kNoTag){g->AttachControl(c,tag,groups[page]);if(page)c->Hide(true);};
    auto panel=[&](int page,IRECT r,bool dark){attach(new Panel(r,dark?ink:paper),page);};
    // The active underline belongs to its page, so visibility follows keyboard and mouse changes.
    for(int page=0;page<int(groups.size());++page){const float x=20.f+page*144.f;attach(new Panel(IRECT(x,209,x+136,214),phosphor),page);}
    auto label=[&](int page,IRECT r,const char* name,bool dark=false){auto* c=new ITextControl(r,name,dark?sectionWhite:section);c->SetIgnoreMouse(true);attach(c,page);};
    auto knob=[&](int page,IRECT r,int id,const char* name,bool dark=false){
      auto style=(dark?darkStyle:lightStyle).WithValueText(IText(r.W()<80.f?10.f:13.f,paper,"RaraUI"))
        .WithLabelText(IText(r.W()<80.f?11.f:13.f,dark?paper:ink,boldFont));
      attach(new MetalKnob(r,id,name,style),page);
    };
    auto toggle=[&](int page,IRECT r,int id,const char* name,bool dark=false){attach(new OpticToggle(r,id,name,dark?darkStyle:lightStyle,dark),page);};
    auto button=[&](int page,IRECT r,const char* name,IActionFunction cb,bool dark=false){attach(new OpticButton(r,cb,name,dark?darkStyle:lightStyle,dark),page);};
    panel(0,IRECT(0,218,460,765),false);panel(0,IRECT(460,218,900,765),true);panel(0,IRECT(900,218,1200,765),false);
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
    toggle(0,IRECT(280,729,440,758),rara::pFreeze,"HOLD");
    label(0,IRECT(480,228,690,260),"GRAINS",true);
    button(0,IRECT(706,228,880,260),"Granular 100%",[this](IControl*){
      auto before=parameterValues(),after=before;
      after[rara::pMix]=100.;
      applyUiParams(before,after,true);
    },true);
    struct Dial {int id;const char* title;};
    constexpr Dial grains[]{
      {rara::pPosition,"START"},{rara::pSize,"SIZE"},{rara::pDensity,"DENSITY"},{rara::pSpray,"SPRAY"},
      {rara::pGrAttack,"ATTACK"},{rara::pGrHold,"HOLD"},{rara::pGrSpacing,"GRAIN GAP"},{rara::pWaveSpacing,"WAVE STEP"},
      {rara::pGrPan,"PAN"},{rara::pGrDepth,"DEPTH"},{rara::pGrRate,"RATE"},{rara::pSpread,"SPREAD"},
      {rara::pRandom,"RANDOM"},{rara::pShape,"SHAPE"},{rara::pGrainPitch,"PITCH"},{rara::pMix,"BLEND"}};
    for(int n=0;n<16;++n){
      const float x=476.f+103.f*(n%4),y=269.f+123.f*(n/4);
      if(n&&n%4==0)panel(0,IRECT(480,y-7,880,y-6),false);
      knob(0,IRECT(x,y,x+99,y+108),grains[n].id,grains[n].title,true);
    }
    label(0,IRECT(920,228,1180,260),"TIME");
    knob(0,IRECT(920,269,1046,397),rara::pTimeMult,"TIME MULT");
    knob(0,IRECT(1054,269,1180,397),rara::pSpeed,"SCAN SPEED");
    for(int n=0;n<3;++n){
      const float x=920.f+n*89.f;
      const char* names[]{"0.5x","1x","2x"};
      button(0,IRECT(x,408,x+82,444),names[n],[this,n](IControl*){
        auto p=parameterValues(),next=p;next[rara::pTimeMult]=n==0?.5:double(n);applyUiParams(p,next,true);
      });
    }
    panel(0,IRECT(920,469,1180,470),true);
    label(0,IRECT(920,484,1180,516),"TRANSIENTS");
    knob(0,IRECT(920,524,1046,637),rara::pTransientMode,"MODE");
    knob(0,IRECT(1054,524,1180,637),rara::pTransientHold,"HOLD TIME");
    knob(0,IRECT(920,645,1180,755),rara::pGrKey,"KEY TO");
    for(int page=1;page<int(groups.size());++page)panel(page,IRECT(0,218,1200,765),false);
    panel(1,IRECT(599,230,600,753),true);
    auto fxRow=[&](int column,int row,const char* name,int on,std::initializer_list<Dial> dials){
      const float left=column*600.f+14.f,y=224.f+row*90.f;
      if(row)panel(1,IRECT(left,y-3,left+572,y-2),true);
      if(on>=0)toggle(1,IRECT(left,y+19,left+106,y+63),on,name);
      else label(1,IRECT(left,y+19,left+106,y+63),name);
      const float stride=456.f/float(dials.size());
      int index=0;
      for(auto dial:dials){
        const float x=left+116.f+stride*index++;
        knob(1,IRECT(x,y,x+stride-2,y+84),dial.id,dial.title);
      }
    };
    fxRow(0,0,"FILTER",rara::pFilterOn,{{rara::pFilterMode,"Mode"},{rara::pCutoff,"Cutoff"},{rara::pResonance,"Res"},{rara::pFilterMix,"Mix"}});
    fxRow(0,1,"CORROSION",rara::pCorrOn,{{rara::pCorrMidDrive,"M-Drive"},{rara::pCorrSideDrive,"S-Drive"},{rara::pCorrMidTone,"M-Tone"},{rara::pCorrSideTone,"S-Tone"},{rara::pCorrMidMix,"M-Mix"},{rara::pCorrSideMix,"S-Mix"},{rara::pCorrOS,"OS"}});
    fxRow(0,2,"BANDS",-1,{{rara::pCorrCross,"Cross"},{rara::pCorrLow,"Low"},{rara::pCorrHigh,"High"},{rara::pCorrComp,"Comp"}});
    fxRow(0,3,"DECAY",rara::pCrushOn,{{rara::pCrushBits,"Bits"},{rara::pCrushRate,"Rate"},{rara::pCrushJitter,"Jitter"},{rara::pCrushDither,"Dither"},{rara::pCrushFilter,"Filter"},{rara::pCrushMix,"Mix"}});
    fxRow(0,4,"CHORUS",rara::pChorusOn,{{rara::pChorusRate,"Rate"},{rara::pChorusDepth,"Depth"},{rara::pChorusMix,"Mix"}});
    fxRow(0,5,"TREMOLO",rara::pTremOn,{{rara::pTremRate,"Rate"},{rara::pTremDepth,"Depth"},{rara::pTremSync,"Sync"},{rara::pTremDivision,"Division"},{rara::pTremMix,"Mix"}});
    fxRow(1,0,"DELAY",rara::pDelayOn,{{rara::pDelayTime,"Time"},{rara::pDelayFeedback,"FB"},{rara::pDelaySync,"Sync"},{rara::pDelayDivision,"Division"},{rara::pDelayMix,"Mix"}});
    fxRow(1,1,"REVERB",rara::pReverbOn,{{rara::pReverbDecay,"Decay"},{rara::pReverbDamp,"Damp"},{rara::pReverbMix,"Mix"}});
    fxRow(1,2,"RADIANCE",rara::pRadianceOn,{{rara::pRadianceDrive,"Drive"},{rara::pRadianceFreq,"Freq"},{rara::pRadianceMix,"Mix"},{rara::pRadianceGain,"Gain"}});
    fxRow(1,3,"PRESSURE",rara::pPressureOn,{{rara::pPressureLowFreq,"Low-X"},{rara::pPressureHighFreq,"High-X"},{rara::pPressureLowThreshold,"Low"},{rara::pPressureMidThreshold,"Mid"},{rara::pPressureHighThreshold,"High"},{rara::pPressureRatio,"Ratio"}});
    fxRow(1,4,"DYNAMICS",-1,{{rara::pPressureAttack,"Attack"},{rara::pPressureRelease,"Release"},{rara::pPressureMakeup,"Makeup"},{rara::pPressureMix,"Mix"}});
    fxRow(1,5,"EXPANSION",rara::pExpansionOn,{{rara::pExpansionWidth,"Width"},{rara::pExpansionMonoFreq,"Freq"},{rara::pExpansionMonoAmount,"Amount"},{rara::pExpansionMix,"Mix"}});
    auto modRow=[&](int row,const char* name,std::initializer_list<int> ids){
      const float y=222.f+row*90.f;
      label(2,IRECT(20,y,151,y+28),name);
      int n=0;for(int id:ids){float x=157.f+n++*113.f;knob(2,IRECT(x,y,x+109,y+86),id,rara::paramDefs[id].name);}
    };
    // Ceiling controls share chain page with fixed-last position.
    modRow(0,"VOICE",{rara::pVoiceMode,rara::pGlide,rara::pModAttack,rara::pModDecay,rara::pModSustain,rara::pModRelease});
    modRow(1,"MODULATION",{rara::pLfo1Rate,rara::pLfo1Shape,rara::pLfo2Rate,rara::pLfo2Shape,rara::pMacro1,rara::pMacro2,rara::pMacro3,rara::pMacro4});
    label(2,IRECT(20,405,1180,433),"/ MODULATION MATRIX  |  SOURCE -> TARGET / DEPTH");
    for(int n=0;n<rara::modRouteCount;++n){const float x=20.f+(n/4)*580.f,y=438.f+(n%4)*78.f;
      char name[16]{};std::snprintf(name,sizeof(name),"ROUTE %d",n+1);label(2,IRECT(x,y,x+106,y+74),name);
      knob(2,IRECT(x+112,y,x+258,y+74),rara::routeSource(n),"SOURCE");
      knob(2,IRECT(x+264,y,x+410,y+74),rara::routeTarget(n),"TARGET");
      knob(2,IRECT(x+416,y,x+560,y+74),rara::routeDepth(n),"DEPTH");}
    label(3,IRECT(24,225,600,263),"/ FX ORDER  |  MOVE MODULES");
    for(unsigned n=0;n<9;++n){float y=268.f+n*44.f;attach(new OrderLabel(IRECT(30,y,425,y+40),n,section),3);
      if(n>0)button(3,IRECT(430,y,510,y+40),"UP",[this,n](IControl*){moveEffect(n,-1);});
      if(n<8)button(3,IRECT(520,y,600,y+40),"DOWN",[this,n](IControl*){moveEffect(n,1);});}
    label(3,IRECT(30,670,600,708),"10   CEILING  |  FIXED LAST");
    label(3,IRECT(650,225,1180,263),"/ CEILING");
    toggle(3,IRECT(650,273,840,308),rara::pCeilingOn,"LIMITER");
    knob(3,IRECT(650,324,820,454),rara::pCeilingThreshold,"CEILING");
    knob(3,IRECT(830,324,1000,454),rara::pCeilingRelease,"RELEASE");
    label(3,IRECT(650,490,1180,540),"24 SAMPLES FIXED LATENCY");
    label(3,IRECT(650,548,1180,598),"FILTER STAYS PER VOICE");
    for (int direction : {-1,1}) {
      const float x = direction < 0 ? 20.f : 100.f;
      g->AttachControl(new OpticButton(IRECT(x,768,x+76,798),[direction](IControl* c){
        auto* ui = c->GetUI();
        ui->Resize(PLUG_WIDTH,PLUG_HEIGHT,std::clamp(ui->GetDrawScale()+direction*.125f,.75f,2.f));
      },direction < 0 ? "UI  -" : "UI  +",darkStyle,true));
    }
    g->AttachCornerResizer(EUIResizerMode::Scale,false);
  };

#endif
}
#if IPLUG_EDITOR
RaraPlugin::~RaraPlugin(){
  cancelExport_.store(true);
  if(exportWorker_.joinable())exportWorker_.join();
}
void RaraPlugin::startExport(){
  if(exportStatus_.load()!=ExportStatus::idle || !GetUI())return;
  auto sample=assets_.snapshot();
  if(!sample.asset || sample.status==rara::ImportStatus::loading){
    patchStatus("Load a sample before export");
    return;
  }
  WDL_String file,dir;
  GetUI()->PromptForFile(file,dir,EFileAction::Save,"mp3");
  if(!file.GetLength())return;
  try {
    exportPath_=std::filesystem::u8path(file.Get());
    if(_wcsicmp(exportPath_.extension().c_str(),L".mp3")!=0){
      patchStatus("Choose an .mp3 filename");
      return;
    }
    rara::PlaybackView view{sample.asset,sample.trimStart,sample.trimEnd,sample.root(),1,
                            sample.pitch.certain?sample.pitch.hz:0.};
    dragPath_.clear();
    if(auto* ui=GetUI())ui->SetAllControlsDirty();
    exportStatus_=ExportStatus::running;
    patchStatus("Rendering MP3 at root note...");
    exportWorker_=std::thread([this,view,params=parameterValues(),tempo=GetTempo()]{
      bool ok=false;
      try {ok=rara::exportMp3(exportPath_,view,params,tempo,cancelExport_);}
      catch (...) {}
      exportStatus_=ok?ExportStatus::saved:ExportStatus::failed;
    });
  } catch (...) {
    exportStatus_=ExportStatus::idle;
    patchStatus("Could not start MP3 export");
  }
}
void RaraPlugin::OnUIOpen() {
  Plugin::OnUIOpen();
  if (auto* ui = GetUI(); ui && !dropTarget_)
    dropTarget_ = rara_ui::SampleDropTarget::attach(static_cast<HWND>(ui->GetWindow()), assets_);
}
void RaraPlugin::OnUIClose() {
  if (auto* target = std::exchange(dropTarget_, nullptr)) target->detach();
  Plugin::OnUIClose();
}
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
#if IPLUG_EDITOR
  const auto status=exportStatus_.load();
  if(status==ExportStatus::saved || status==ExportStatus::failed){
    exportWorker_.join();
    exportStatus_=ExportStatus::idle;
    if(status==ExportStatus::saved){
      auto utf8=exportPath_.u8string();
      dragPath_.assign(reinterpret_cast<const char*>(utf8.data()),utf8.size());
      patchStatus("MP3 saved  /  Drag MP3 to the Playlist");
    }else patchStatus("MP3 export failed");
    if(auto* ui=GetUI())ui->SetAllControlsDirty();
  }
#endif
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
