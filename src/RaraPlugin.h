#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "ToneCore.h"
class RaraPlugin final : public iplug::Plugin {
public:
  explicit RaraPlugin(const iplug::InstanceInfo& info);
  bool SerializeState(iplug::IByteChunk& chunk) const override;
  int UnserializeState(const iplug::IByteChunk& chunk,int startPos) override;
#if defined(VST3_API)
  Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* stream) override;
  Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* stream) override;
#endif
#if IPLUG_DSP
  void ProcessBlock(iplug::sample** inputs,iplug::sample** outputs,int nFrames) override;
  void ProcessMidiMsg(const iplug::IMidiMsg& msg) override;
  void OnReset() override;
  void OnActivate(bool active) override;
private:
  rara::ToneCore core_;
#endif
};
