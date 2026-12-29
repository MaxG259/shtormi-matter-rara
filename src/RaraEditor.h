#pragma once
#include "IControls.h"
#include "FxOrder.h"
#include <atomic>
#include <cstdio>
#include <numbers>
namespace rara_ui {
using namespace iplug;
using namespace igraphics;
inline const IColor paper(255,244,244,242),ink(255,15,16,17),line(255,160,161,160),silver(255,214,214,212);
class Panel final:public IControl {
  IColor color_;
public:
  Panel(IRECT r,IColor color):IControl(r),color_(color){SetIgnoreMouse(true);}
  void Draw(IGraphics& g)override{g.FillRect(color_,mRECT);}
};
class Logo final:public IControl {
  IBitmap bitmap_;
public:
  Logo(IRECT r,IBitmap bitmap):IControl(r),bitmap_(bitmap){SetIgnoreMouse(true);SetAccessibleRole(EAccessibleRole::Image);SetAccessibleLabel("SHTORMI original logo");}
  void Draw(IGraphics& g)override{g.DrawFittedBitmap(bitmap_,mRECT);}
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
    for(int n=1;n<9;++n)g.DrawCircle(IColor(39,180,180,180),x,y,radius*(.5f+.05f*n),nullptr,.5f);
    g.FillCircle(IColor(218,20,20,20),x,y,radius*.61f);
    g.DrawArc(IColor(255,184,184,181),x,y,radius-.8f,-140.f,5.f,nullptr,1.35f);
    g.DrawArc(IColor(255,9,9,9),x,y,radius-.7f,25.f,170.f,nullptr,1.5f);
  }
  void DrawPointer(IGraphics& g,float angle,float cx,float cy,float radius)override{g.DrawRadialLine(IColor(255,239,239,237),cx,cy,angle,radius*.67f,radius*.94f,nullptr,2.1f);}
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
    g.FillRect(ink,IRECT(x,y,x+242.f,y+48.f));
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
    ++tick_;g.DrawLine(silver,x+10.f,y+h-1.f,x+w-10.f,y+h-1.f,nullptr,1.f);
  }
};
class Meter final:public IControl {
  const std::atomic<float>& l_,&r_,&limiter_,&pressure_;IText text_;
public:
  Meter(IRECT r,const std::atomic<float>& l,const std::atomic<float>& right,const std::atomic<float>& limiter,const std::atomic<float>& pressure,IText t):IControl(r),l_(l),r_(right),limiter_(limiter),pressure_(pressure),text_(t){SetIgnoreMouse(true);SetAccessibleRole(EAccessibleRole::Label);SetAccessibleLabel("Output and dynamics meter");}
  void Draw(IGraphics& g)override{
    g.FillRect(ink,mRECT);float w=mRECT.W()-8.f;
    float l=std::clamp(l_.load(),0.f,1.f),r=std::clamp(r_.load(),0.f,1.f);
    for(int k=0;k<2;++k){const auto level=k?r:l;float y=mRECT.T+4.f+k*7.f;g.FillRect(IColor(255,55,55,55),IRECT(mRECT.L+4,y,mRECT.R-4,y+4));g.FillRect(silver,IRECT(mRECT.L+4,y,mRECT.L+4+w*level,y+4));}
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
