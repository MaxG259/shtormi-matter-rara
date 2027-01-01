#pragma once
#include "IControls.h"
#include "FxOrder.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <numbers>
namespace rara_ui {
using namespace iplug;
using namespace igraphics;
inline const IColor paper(255,240,241,238),ink(255,21,23,23),line(255,160,161,160),silver(255,214,214,212);
inline const IColor phosphor(255,182,255,101),phosphorDim(190,83,133,61),phosphorWash(72,159,236,86);
class Panel final:public IControl {
  IColor color_;
public:
  Panel(IRECT r,IColor color):IControl(r),color_(color){SetIgnoreMouse(true);}
  void Draw(IGraphics& g)override{g.FillRect(color_,mRECT);
    if(mRECT.H()>100){
      g.FillRect(phosphor,IRECT(mRECT.L,mRECT.T,mRECT.L+4,mRECT.B));
      for(float x=mRECT.R-64;x<mRECT.R-10;x+=8)
        g.DrawLine(IColor(110,121,138,114),x,mRECT.T+4,x+5,mRECT.T,nullptr,3.f);
    }}
};
class Logo final:public IControl {
  IBitmap bitmap_;
public:
  Logo(IRECT r,IBitmap bitmap):IControl(r),bitmap_(bitmap){SetIgnoreMouse(true);SetAccessibleRole(EAccessibleRole::Image);SetAccessibleLabel("SHTORMI original logo");}
  void Draw(IGraphics& g)override{const IBlend blend(EBlend::Default,.62f);g.DrawFittedBitmap(bitmap_,mRECT,&blend);}
};
inline void drawReticleCorners(IGraphics& g,const IRECT& bounds,const IColor& color){
  const auto r=bounds.GetPadded(-2.f);const float len=std::min(8.f,std::min(r.W(),r.H())*.22f);
  constexpr float stroke=1.f;
  g.DrawLine(color,r.L,r.T+len,r.L,r.T,nullptr,stroke);g.DrawLine(color,r.L,r.T,r.L+len,r.T,nullptr,stroke);
  g.DrawLine(color,r.R-len,r.T,r.R,r.T,nullptr,stroke);g.DrawLine(color,r.R,r.T,r.R,r.T+len,nullptr,stroke);
  g.DrawLine(color,r.L,r.B-len,r.L,r.B,nullptr,stroke);g.DrawLine(color,r.L,r.B,r.L+len,r.B,nullptr,stroke);
  g.DrawLine(color,r.R-len,r.B,r.R,r.B,nullptr,stroke);g.DrawLine(color,r.R,r.B-len,r.R,r.B,nullptr,stroke);
}
class ExportDrag final : public IControl {
  const std::string& path_;
public:
  ExportDrag(IRECT bounds,const std::string& path):IControl(bounds),path_(path){
    SetAccessibleLabel("Drag exported MP3 to Playlist");
  }
  void Draw(IGraphics& g) override {
    g.FillRoundRect(path_.empty()?IColor(255,43,47,45):phosphor,mRECT,6.f);
    g.DrawText(IText(14.f,path_.empty()?silver:ink,"RaraUI"),"Drag MP3",mRECT);
  }
  void OnMouseDown(float,float,const IMouseMod&) override {
    if(!path_.empty()){
      auto path=path_;
      GetUI()->InitiateExternalFileDragDrop(path.c_str(),mRECT);
    }
  }
};
class OpticButton final:public IVButtonControl {
  bool dark_;
public:
  OpticButton(const IRECT& r,IActionFunction action,const char* label,const IVStyle& style,bool dark)
    :IVButtonControl(r,[action](IControl* c){c->SetValue(0.);if(action)action(c);},label,style),dark_(dark){}
  void DrawWidget(IGraphics& g)override{
    IVButtonControl::DrawWidget(g);
    g.DrawRoundRect(dark_?IColor(110,155,167,155):IColor(70,50,59,48),mWidgetBounds,5.f);
  }
};
class OpticToggle final:public IVToggleControl {
  bool dark_;
public:
  OpticToggle(const IRECT& r,int id,const char* label,const IVStyle& style,bool dark)
    :IVToggleControl(r,id,label,style),dark_(dark){}
  void DrawWidget(IGraphics& g)override{
    IVToggleControl::DrawWidget(g);
    if (GetValue() > .5)
      g.FillRect(dark_ ? phosphor : IColor(255,57,104,34),
                 IRECT(mWidgetBounds.L+5,mWidgetBounds.T+5,mWidgetBounds.L+9,mWidgetBounds.B-5));
    g.DrawRoundRect(dark_?IColor(110,155,167,155):IColor(70,50,59,48),mWidgetBounds,5.f);
  }
};
class MetalKnob final:public IVKnobControl {
public:
  MetalKnob(IRECT r,int id,const char* name,const IVStyle& style):IVKnobControl(r,id,name,style,true,false,-135.f,135.f,-135.f,EDirection::Vertical,DEFAULT_GEARING,1.5f){
    SetInnerPointerFrac(.57f);SetOuterPointerFrac(.93f);SetPointerThickness(2.f);
  }
  void DrawHandle(IGraphics& g,const IRECT& r)override{
    const float x=r.MW(),y=r.MH(),radius=r.W()*.5f;
    g.FillCircle(IColor(75,0,0,0),x+1.5f,y+2.5f,radius+1.f);
    g.FillCircle(IColor(255,28,29,30),x,y,radius);
    // Original machined-metal finish, drawn natively without a raster skin.
    g.DrawCircle(IColor(255,93,94,94),x,y,radius-.5f,nullptr,1.f);
    // Two opposed highlights around the brushed rim. Leave a dark centre for the value.
    constexpr float step=2.f*std::numbers::pi_v<float>/64.f;
    for(int n=0;n<64;++n){
      const float a=n*step,b=a+step*1.14f,rim=radius-1.f;
      const float light=std::cos(a+.98f);
      const int v=23+int(82.f*light*light*light*light)+3*(n%2);
      g.FillTriangle(IColor(255,v,v,v),x,y,x+rim*std::cos(a),y+rim*std::sin(a),x+rim*std::cos(b),y+rim*std::sin(b));
    }
    // Compact compass scale and sonar rings read clearly without obscuring the value.
    for(int n=0;n<48;++n){const float a=float(n)*7.5f;const bool major=n%6==0;
      g.DrawRadialLine(major?phosphor:IColor(170,160,213,137),x,y,a,radius*(major?.81f:.85f),radius*(major?.95f:.91f),nullptr,major?1.05f:.7f);
    }
    g.DrawCircle(IColor(91,119,197,88),x,y,radius*.73f,nullptr,.7f);
    g.DrawCircle(IColor(52,180,180,180),x,y,radius*.68f,nullptr,.5f);
    // Reticle stops at the readout, so its ticks cannot bisect a digit.
    g.FillCircle(IColor(255,10,26,18),x,y,radius*.68f);
    const IColor grid(85,104,197,122);
    for(int n=-2;n<=2;++n){
      const float d=radius*n*.21f;
      const float span=radius*(std::abs(n)==2?.49f:.61f);
      g.DrawLine(grid,x-span,y+d,x+span,y+d,nullptr,.65f);
      g.DrawLine(grid,x+d,y-span,x+d,y+span,nullptr,.65f);
    }
    g.DrawCircle(IColor(155,131,218,122),x,y,radius*.47f,nullptr,.8f);
    for(int n=0;n<4;++n){
      const float angle=90.f*n;
      g.DrawRadialLine(phosphor,x,y,angle,radius*.32f,radius*.7f,nullptr,1.15f);
      g.DrawArc(IColor(220,154,243,120),x,y,radius*.66f,angle+10.f,angle+30.f,nullptr,1.f);
    }
    const float h=std::min(7.f,radius*.32f);
    g.FillRect(IColor(245,10,21,15),IRECT(x-radius*.66f,y-h,x+radius*.66f,y+h));
    g.DrawArc(IColor(255,184,184,181),x,y,radius-.8f,-140.f,5.f,nullptr,1.35f);
    g.DrawArc(IColor(255,9,9,9),x,y,radius-.7f,25.f,170.f,nullptr,1.5f);
  }
  void DrawPointer(IGraphics& g,float angle,float cx,float cy,float radius)override{
    if(angle>-135.f)g.DrawArc(phosphorDim,cx,cy,radius*1.015f,-135.f,angle,nullptr,2.f);
    g.DrawRadialLine(phosphorDim,cx,cy,angle,radius*.62f,radius*.98f,nullptr,3.8f);
    g.DrawRadialLine(phosphor,cx,cy,angle,radius*.65f,radius*.95f,nullptr,1.7f);
  }
};
class Hero final:public IControl {
  const std::atomic<float>& l_;const std::atomic<float>& r_;
  IBitmap bitmap_;
  unsigned tick_=0;
public:
  Hero(IRECT bounds,const std::atomic<float>& l,const std::atomic<float>& r,IBitmap bitmap):IControl(bounds),l_(l),r_(r),bitmap_(bitmap){SetIgnoreMouse(true);}
  void Draw(IGraphics& g)override{
    g.FillRect(ink,mRECT);const auto w=mRECT.W(),h=mRECT.H(),x=mRECT.L,y=mRECT.T;
    if(bitmap_.IsValid()&&bitmap_.W()>0&&bitmap_.H()>0){
      // The supplied artwork is a full 1536x1024 image. Show only its 316px header crop.
      const float sourceH=std::min(316.f,float(bitmap_.H()));
      g.PathTransformSave();g.PathTransformTranslate(x,y);
      g.PathTransformScale(w/float(bitmap_.W()),h/sourceH);
      g.DrawBitmap(bitmap_,IRECT(0.f,0.f,float(bitmap_.W()),sourceH),0,0);
      g.PathTransformRestore();
    }else{
      // Original geometric fallback keeps public builds useful without private artwork.
      for(int j=0;j<12;++j){float px=x+w*.53f+j*w*.039f,py=y+4.f+(j%3)*15.f;
        g.FillRect(IColor(255,25+j%3*8,25+j%3*8,25+j%3*8),IRECT(px,py,px+w*.04f,y+h-5.f));
        for(int k=0;k<6;++k)g.DrawLine(IColor(255,54,54,54),px,py+12.f+k*19.f,px+w*.038f,py+8.f+k*19.f,nullptr,.8f);
      }
      for(int j=0;j<8;++j){float px=x+32.f+j*20.f;g.DrawLine(IColor(255,56,56,56),px,y+8.f,px+95.f,y+h-5.f,nullptr,.7f);}
      g.FillTriangle(IColor(255,215,215,213),x+w*.06f,y+h,x+w*.30f,y+1.f,x+w*.20f,y+h);
      g.FillTriangle(IColor(255,65,66,66),x+w*.12f,y+h,x+w*.36f,y+3.f,x+w*.29f,y+h);
      g.FillTriangle(IColor(255,231,231,229),x+w*.24f,y+h,x+w*.48f,y+4.f,x+w*.42f,y+h);
    }
    // Opaque mark plate conceals the source artwork's byline before the original logo is drawn.
    g.FillRect(ink,IRECT(x,y,x+184.f,y+35.f));
    g.DrawLine(phosphorDim,x+12.f,y+44.f,x+229.f,y+44.f,nullptr,.8f);
    const float level=std::clamp(std::max(l_.load(std::memory_order_relaxed),r_.load(std::memory_order_relaxed)),0.f,1.f);
    // Fixed sparse CPU-side particles respond to the audio meter without touching audio state.
    for(unsigned n=0;n<56;++n){
      const auto spanX=std::max(1u,unsigned(w*.48f));
      const auto spanY=std::max(1u,unsigned(std::max(0.f,h-20.f)));
      const float px=x+w*.50f+float((n*73u+tick_/2)%spanX);
      const float py=y+10.f+float((n*29u+n*n*7u)%spanY);
      const int v=34+int(96*level)+int(n%4)*5;
      g.FillCircle(IColor(155,std::min(v,255),std::min(v,255),std::min(v,255)),px,py,.45f+level*1.05f);
    }
    ++tick_;
    const float mark=12.f;
    for(const auto& corner:std::array<std::array<float,2>,4>{{{{x+10.f,y+10.f}},{{x+w-10.f,y+10.f}},{{x+10.f,y+h-10.f}},{{x+w-10.f,y+h-10.f}}}}){
      const float sx=corner[0]<x+w*.5f?1.f:-1.f,sy=corner[1]<y+h*.5f?1.f:-1.f;
      g.DrawLine(phosphorDim,corner[0],corner[1],corner[0]+sx*mark,corner[1],nullptr,1.f);
      g.DrawLine(phosphorDim,corner[0],corner[1],corner[0],corner[1]+sy*mark,nullptr,1.f);
    }
    g.DrawLine(phosphorDim,x+10.f,y+h-1.f,x+w-10.f,y+h-1.f,nullptr,1.f);
  }
};
class Meter final:public IControl {
  const std::atomic<float>& l_,&r_,&limiter_,&pressure_;IText text_;
public:
  Meter(IRECT r,const std::atomic<float>& l,const std::atomic<float>& right,const std::atomic<float>& limiter,const std::atomic<float>& pressure,IText t):IControl(r),l_(l),r_(right),limiter_(limiter),pressure_(pressure),text_(t){SetIgnoreMouse(true);SetAccessibleRole(EAccessibleRole::Label);SetAccessibleLabel("Output and dynamics meter");}
  void Draw(IGraphics& g)override{
    g.FillRect(ink,mRECT);float w=mRECT.W()-8.f;
    float l=std::clamp(l_.load(),0.f,1.f),r=std::clamp(r_.load(),0.f,1.f);
    for(int k=0;k<2;++k){const auto level=k?r:l;float y=mRECT.T+4.f+k*7.f;g.FillRect(IColor(255,37,48,31),IRECT(mRECT.L+4,y,mRECT.R-4,y+4));g.FillRect(phosphor,IRECT(mRECT.L+4,y,mRECT.L+4+w*level,y+4));}
    char status[96]{};std::snprintf(status,sizeof(status),"PRESSURE %.0f%% | CEILING %.0f%%",100.*pressure_.load(),100.*limiter_.load());
    g.DrawText(text_,status,IRECT(mRECT.L,mRECT.T+21,mRECT.R,mRECT.B));
  }
};
class OrderLabel final:public IControl {
  unsigned slot_;IText text_;
public:
  OrderLabel(IRECT r,unsigned slot,IText text):IControl(r,rara::pFxOrder),slot_(slot),text_(text){SetIgnoreMouse(true);SetAccessibleRole(EAccessibleRole::Label);SetAccessibleLabel("FX chain position");}
  void Draw(IGraphics& g)override{
    const auto rank=unsigned(std::clamp(std::llround(GetValue()*(rara::orderCount-1)),0ll,static_cast<long long>(rara::orderCount-1)));
    const auto order=rara::decodeOrder(rank);char label[64]{};std::snprintf(label,sizeof(label),"%02u   %s",slot_+1,rara::fxNames[unsigned(order[slot_])]);g.DrawText(text_,label,mRECT);
  }
};
} // namespace rara_ui
