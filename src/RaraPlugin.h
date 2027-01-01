#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "SamplerCore.h"
#include "AssetService.h"
#include "ParameterHistory.h"
namespace rara_ui { class SampleDropTarget; }
class RaraPlugin final : public iplug::Plugin {
public:
  explicit RaraPlugin(const iplug::InstanceInfo& info);
  bool SerializeState(iplug::IByteChunk& chunk) const override;
  int UnserializeState(const iplug::IByteChunk& chunk,int startPos) override;
#if defined(VST3_API)
  Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* stream) override;
  Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* stream) override;
  Steinberg::uint32 PLUGIN_API getLatencySamples() override {return rara::corrosionLatency;}
#endif
  void OnIdle() override;
#if IPLUG_EDITOR
  ~RaraPlugin() override;
  void OnUIOpen() override;
  void OnUIClose() override;
  void BeginInformHostOfParamChangeFromUI(int id) override;
  void EndInformHostOfParamChangeFromUI(int id) override;
  void SendParameterValueFromUI(int id,double normalized) override;
#endif
#if IPLUG_DSP
  void ProcessBlock(iplug::sample** inputs,iplug::sample** outputs,int nFrames) override;
  void ProcessMidiMsg(const iplug::IMidiMsg& msg) override;
  void OnReset() override;
  void OnActivate(bool active) override;
#endif
private:
  rara::AssetService assets_;
  std::uint64_t uiRevision_=~std::uint64_t(0),notifiedEdit_=0;
  rara::Params parameterValues() const noexcept;
  std::string patchMessage_="Ready | .matter saves embedded audio";
  void patchStatus(const char* message);
  void savePatch(std::filesystem::path path);
  void openPatch(const std::filesystem::path& path);
  mutable std::mutex restoreMutex_;
  std::atomic<std::uint64_t> restoreEpoch_{0},parameterEpoch_{0};
  std::uint64_t observedRestore_=0;
  static_assert(std::atomic<float>::is_always_lock_free);
  std::atomic<float> peakL_{0.f},peakR_{0.f},limiterReduction_{0.f},pressureReduction_{0.f};
#if IPLUG_EDITOR
  enum class ExportStatus { idle, running, saved, failed };
  std::atomic<ExportStatus> exportStatus_{ExportStatus::idle};
  std::atomic<bool> cancelExport_{false};
  std::thread exportWorker_;
  std::filesystem::path exportPath_;
  std::string dragPath_;
  void startExport();
  rara_ui::SampleDropTarget* dropTarget_ = nullptr;
  rara::ParameterHistory history_;
  std::array<bool,rara::paramCount> gesturing_{};
  rara::Params gestureBefore_=rara::defaults();
  std::uint64_t historyEpoch_=0;std::weak_ptr<const rara::SampleAsset> historyAsset_;
  std::uint32_t randomSeed_=0x1234fedcu;
  void syncHistory();
  bool applyUiParams(const rara::Params& reference,const rara::Params& target,bool record);
  void undoRedo(bool redo);
  void editTrim(std::uint32_t start,std::uint32_t end,std::uint64_t revision);
  void editRoot(std::optional<rara::ManualRoot> root,std::uint64_t revision);
  void randomize();
  void moveEffect(unsigned slot,int direction);
#endif
#if IPLUG_DSP
  rara::SamplerCore core_;rara::Params lastParams_=rara::defaults();
#endif
};
