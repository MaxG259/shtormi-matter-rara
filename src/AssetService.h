#pragma once
#include "SampleAsset.h"
#include "PitchAnalyzer.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <functional>
#include <utility>
#include <stdexcept>
namespace rara {
enum class ImportStatus { empty,loading,ready,error };
struct ManualRoot {int midi=60,cents=0;bool operator==(const ManualRoot&)const=default;};
inline bool validManual(ManualRoot r) noexcept {return r.midi>=0&&r.midi<=127&&r.cents>=-100&&r.cents<=100;}
struct AssetSnapshot {
  Asset asset;ImportStatus status=ImportStatus::empty;DecodeError error=DecodeError::none;
  std::uint64_t revision=0;std::uint32_t trimStart=0,trimEnd=0;
  PitchEstimate pitch{};std::optional<ManualRoot> manual;std::uint64_t editRevision=0;
  double root() const noexcept {if(manual)return manual->midi+manual->cents/100.;return pitch.certain?pitch.midi+pitch.cents/100.:60.;}
};
struct PlaybackView {
  Asset asset;
  std::uint32_t trimStart=0,trimEnd=0;
  double root=60.;
  std::uint64_t epoch=0;double detectedHz=0.;
};
// All calls except acquireAudio/releaseAudio are non-real-time. A single worker and a
// single pending request bound memory; superseded jobs cannot publish. Audio never
// acquires a shared_ptr, locks, waits, allocates or destroys an asset. Descriptor
// and samples are immutable, so the trim/root and sample always belong to one epoch.
class AssetService {
public:
  using Decoder=std::function<DecodeResult(const std::filesystem::path&)>;
  explicit AssetService(Decoder decoder=decodeFile):decoder_(std::move(decoder)),worker_([this]{run();}){}
  ~AssetService() {{std::lock_guard lock(mutex_);stop_=true;pending_.reset();}cv_.notify_one();worker_.join();}
  AssetService(const AssetService&)=delete;AssetService& operator=(const AssetService&)=delete;
  void submit(std::filesystem::path path) {
    {std::lock_guard lock(mutex_);pending_=Job{++generation_,std::move(path)};snapshot_.status=ImportStatus::loading;snapshot_.error=DecodeError::none;++snapshot_.revision;}
    cv_.notify_one();
  }
  AssetSnapshot snapshot()const {std::lock_guard lock(mutex_);return snapshot_;}
  void restore(Asset asset,std::uint32_t start,std::uint32_t end,std::optional<ManualRoot> manual={}) {
    AssetSnapshot next{std::move(asset),ImportStatus::ready,DecodeError::none,0,start,end};
    if(next.asset){if(!validAsset(*next.asset)||start>=end||end>next.asset->frames||(manual&&!validManual(*manual)))throw std::invalid_argument("Invalid asset state");next.pitch=analyzePitch(*next.asset,start,end);next.manual=manual;}
    else {next.status=ImportStatus::empty;next.trimStart=0;next.trimEnd=0;}
    std::lock_guard lock(mutex_);next.revision=snapshot_.revision+1;next.editRevision=snapshot_.editRevision;publish(std::move(next));++generation_;pending_.reset();
  }
  bool clearSample() {
    std::lock_guard lock(mutex_);try {AssetSnapshot next;next.revision=snapshot_.revision+1;next.editRevision=snapshot_.editRevision+1;publish(std::move(next));++generation_;pending_.reset();return true;}catch(...){return false;}
  }
  bool trim(std::uint32_t start,std::uint32_t end,std::uint64_t revision) {
    auto next=snapshot();if(next.revision!=revision||next.status==ImportStatus::loading||!next.asset||start>=end||end>next.asset->frames)return false;
    try{next.trimStart=start;next.trimEnd=end;next.pitch=analyzePitch(*next.asset,start,end);std::lock_guard lock(mutex_);if(snapshot_.revision!=revision)return false;++next.revision;++next.editRevision;publish(std::move(next));return true;}catch(...){return false;}
  }
  // Non-RT edit transaction for undo/redo of trim and manual root on the same
  // immutable asset. Compare revision both before analysis and before publication.
  bool editSample(std::uint32_t start,std::uint32_t end,std::optional<ManualRoot> root,std::uint64_t revision) {
    auto next=snapshot();if(next.revision!=revision||next.status==ImportStatus::loading||!next.asset||start>=end||end>next.asset->frames||(root&&!validManual(*root)))return false;
    try{
      if(start!=next.trimStart||end!=next.trimEnd)next.pitch=analyzePitch(*next.asset,start,end);
      next.trimStart=start;next.trimEnd=end;next.manual=root;
      std::lock_guard lock(mutex_);if(snapshot_.revision!=revision)return false;++next.revision;++next.editRevision;publish(std::move(next));return true;
    }catch(...){return false;}
  }
  bool setManual(std::optional<ManualRoot> root,std::uint64_t revision) {
    std::lock_guard lock(mutex_);if(snapshot_.revision!=revision||snapshot_.status==ImportStatus::loading||!snapshot_.asset||(root&&!validManual(*root)))return false;
    try{auto next=snapshot_;next.manual=root;++next.revision;++next.editRevision;publish(std::move(next));return true;}catch(...){return false;}
  }
  const PlaybackView* acquireAudio(bool* coherent=nullptr) noexcept {
    const auto* p=published_.load();hazard_.store(p);
    if(published_.load()!=p){hazard_.store(nullptr);if(coherent)*coherent=false;return nullptr;} if(coherent)*coherent=true;
    return p;
  }
  void releaseAudio() noexcept {hazard_.store(nullptr);}
private:
  struct Job {std::uint64_t generation;std::filesystem::path path;};
  void publish(AssetSnapshot next) {
    auto view=next.asset?std::make_shared<const PlaybackView>(PlaybackView{next.asset,next.trimStart,next.trimEnd,next.root(),++epoch_,next.pitch.certain?next.pitch.hz:0.}):nullptr;
    auto previous=std::move(view_);view_=std::move(view);snapshot_=std::move(next);
    published_.store(view_.get());
    if(retired_.get()!=hazard_.load())retired_.reset();
    if(previous&&previous.get()==hazard_.load())retired_=std::move(previous);
  }
  void run() {
    for(;;) {
      Job job;
      {std::unique_lock lock(mutex_);cv_.wait(lock,[this]{return stop_||pending_.has_value();});if(stop_)return;job=std::move(*pending_);pending_.reset();}
      DecodeResult result;PitchEstimate pitch;
      try{result=decoder_(job.path);if(result.asset&&validAsset(*result.asset))pitch=analyzePitch(*result.asset,0,result.asset->frames);else if(result.asset)result={nullptr,DecodeError::malformed};}catch(...){result={nullptr,DecodeError::io};}
      {std::lock_guard lock(mutex_);if(stop_||job.generation!=generation_)continue;
        if(result.asset){try{auto frames=result.asset->frames;AssetSnapshot next{std::move(result.asset),ImportStatus::ready,DecodeError::none,snapshot_.revision+1,0,frames,pitch};next.editRevision=snapshot_.editRevision+1;publish(std::move(next));continue;}catch(...){result={nullptr,DecodeError::io};}}
        snapshot_.status=ImportStatus::error;snapshot_.error=result.error==DecodeError::none?DecodeError::malformed:result.error;++snapshot_.revision;
      }
    }
  }
  static_assert(std::atomic<const PlaybackView*>::is_always_lock_free);
  Decoder decoder_;mutable std::mutex mutex_;std::condition_variable cv_;
  AssetSnapshot snapshot_;std::shared_ptr<const PlaybackView> view_,retired_;std::optional<Job> pending_;std::uint64_t generation_=0,epoch_=0;bool stop_=false;
  std::atomic<const PlaybackView*> published_{nullptr},hazard_{nullptr};std::thread worker_;
};
} // namespace rara
