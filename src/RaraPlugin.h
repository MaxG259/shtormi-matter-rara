#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "SamplerCore.h"
#include "AssetService.h"
class RaraPlugin final : public iplug::Plugin {
public:
  explicit RaraPlugin(const iplug::InstanceInfo& info);
  bool SerializeState(iplug::IByteChunk& chunk) const override;
  int UnserializeState(const iplug::IByteChunk& chunk,int startPos) override;
#if defined(VST3_API)
  Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* stream) override;
  Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* stream) override;
#endif
  void OnIdle() override;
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
  std::atomic<std::uint64_t> restoreEpoch_{0};
  std::uint64_t observedRestore_=0;
#if IPLUG_DSP
  rara::SamplerCore core_;
#endif
};
