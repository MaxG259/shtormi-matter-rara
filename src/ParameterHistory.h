#pragma once
#include "Params.h"
#include "AssetService.h"
#include <bitset>
#include <optional>
namespace rara {
// UI-only journal. No asset ownership, no audio-thread access. A gesture or batch
// is one transaction. Host automation is never recorded; stale conflicts invalidate
// the journal rather than overwrite newer host values.
struct SampleEditState {
  std::uint32_t start=0,end=0;std::optional<ManualRoot> manual;
  bool operator==(const SampleEditState&)const=default;
  static SampleEditState get(const AssetSnapshot& s)noexcept{return {s.trimStart,s.trimEnd,s.manual};}
};
struct HistoryResult {Params params;std::optional<SampleEditState> sample;};
class ParameterHistory {
  struct Entry{
    Params before{},after{};std::bitset<paramCount> changed{};
    bool assetEdit=false;std::weak_ptr<const SampleAsset> asset;SampleEditState beforeSample{},afterSample{};
  };
  static constexpr std::size_t capacity=32;
  std::array<Entry,capacity> entries_{};std::size_t size_=0,cursor_=0;
  static bool equal(double a,double b)noexcept{return std::abs(a-b)<=1e-8*std::max({1.,std::abs(a),std::abs(b)});}
  std::optional<HistoryResult> apply(const Params& now,const AssetSnapshot* sample,const Entry& entry,bool undo)noexcept{
    HistoryResult result{now,{}};
    if(entry.assetEdit){
      auto original=entry.asset.lock();
      if(!sample||!original||sample->asset!=original||sample->status==ImportStatus::loading||SampleEditState::get(*sample)!=(undo?entry.afterSample:entry.beforeSample)){clear();return {};}
      result.sample=undo?entry.beforeSample:entry.afterSample;return result;
    }
    for(int id=0;id<paramCount;++id)if(entry.changed.test(id)){
      if(!equal(now[id],undo?entry.after[id]:entry.before[id])){clear();return {};}
      result.params[id]=undo?entry.before[id]:entry.after[id];
    }
    return result;
  }
  void push(Entry e)noexcept{
    size_=cursor_;
    if(size_==capacity){for(std::size_t i=1;i<capacity;++i)entries_[i-1]=entries_[i];--size_;}
    entries_[size_++]=std::move(e);cursor_=size_;
  }
public:
  void clear()noexcept{for(auto& entry:entries_)entry=Entry{};size_=cursor_=0;}
  bool canUndo()const noexcept{return cursor_>0;}
  bool canRedo()const noexcept{return cursor_<size_;}
  void record(const Params& before,const Params& after)noexcept{
    Entry e{before,after};for(int id=0;id<paramCount;++id)if(!equal(before[id],after[id]))e.changed.set(id);
    if(!e.changed.any())return;
    push(std::move(e));
  }
  void recordSample(const AssetSnapshot& before,const AssetSnapshot& after)noexcept{
    if(!before.asset||before.asset!=after.asset||SampleEditState::get(before)==SampleEditState::get(after))return;
    Entry e;e.assetEdit=true;e.asset=before.asset;e.beforeSample=SampleEditState::get(before);e.afterSample=SampleEditState::get(after);push(std::move(e));
  }
  std::optional<HistoryResult> undo(const Params& now,const AssetSnapshot* sample=nullptr)noexcept{
    if(!canUndo())return {};auto result=apply(now,sample,entries_[cursor_-1],true);if(result)--cursor_;return result;
  }
  std::optional<HistoryResult> redo(const Params& now,const AssetSnapshot* sample=nullptr)noexcept{
    if(!canRedo())return {};auto result=apply(now,sample,entries_[cursor_],false);if(result)++cursor_;return result;
  }
};
inline Params randomizeTexture(Params p,std::uint32_t& seed)noexcept{
  if(!seed)seed=1;
  auto rnd=[&](double lo,double hi){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return lo+(hi-lo)*double(seed)/4294967295.;};
  // Keep the user's asset, root, master level, effect enables, order and routes.
  p[pPosition]=rnd(0.,100.);p[pSize]=rnd(25.,160.);p[pDensity]=rnd(5.,45.);p[pSpray]=rnd(0.,35.);
  p[pGrainPitch]=rnd(-700.,700.);p[pSpeed]=rnd(.5,1.5);p[pSpread]=rnd(0.,70.);p[pRandom]=rnd(0.,25.);
  p[pMix]=rnd(20.,80.);p[pCutoff]=rnd(500.,10000.);p[pResonance]=rnd(.707,2.);
  return sanitize(p);
}
} // namespace rara
