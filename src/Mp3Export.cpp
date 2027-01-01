#include "Mp3Export.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>

using Microsoft::WRL::ComPtr;

namespace rara {
namespace {
constexpr unsigned sampleRate = 48000;
constexpr int blockFrames = 512;
constexpr std::uint32_t codecLatencyFrames = corrosionLatency;
constexpr double maxTailSeconds = 12.0;

std::filesystem::path stagingPath(const std::filesystem::path& destination) {
  static std::atomic<std::uint64_t> serial{0};
  auto name = destination.filename().wstring();
  const auto id = serial.fetch_add(1, std::memory_order_relaxed);
  name += L".rara-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(id) + L".mp3";
  return destination.parent_path() / name;
}

bool setAudioType(IMFMediaType* type, REFGUID subtype, UINT32 bits, UINT32 align) {
  return SUCCEEDED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) &&
         SUCCEEDED(type->SetGUID(MF_MT_SUBTYPE, subtype)) &&
         SUCCEEDED(type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate)) &&
         SUCCEEDED(type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2)) &&
         SUCCEEDED(type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, bits)) &&
         SUCCEEDED(type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, align)) &&
         SUCCEEDED(type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sampleRate * align));
}

bool writeMp3(const std::filesystem::path& path, SamplerCore& core,
              const PlaybackView& view, const Params& params, double bpm,
              std::uint64_t contentFrames, std::uint64_t totalFrames,
              const std::atomic<bool>& cancel) {
  ComPtr<IMFSinkWriter> writer;
  if (FAILED(MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &writer))) return false;
  ComPtr<IMFMediaType> encoded, pcm;
  if (FAILED(MFCreateMediaType(&encoded)) ||
      FAILED(encoded->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
      FAILED(encoded->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_MP3)) ||
      FAILED(encoded->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate)) ||
      FAILED(encoded->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2)) ||
      FAILED(encoded->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 16000))) return false;
  DWORD stream = 0;
  if (FAILED(writer->AddStream(encoded.Get(), &stream))) return false;
  if (FAILED(MFCreateMediaType(&pcm)) || !setAudioType(pcm.Get(), MFAudioFormat_PCM, 16, 4) ||
      FAILED(writer->SetInputMediaType(stream, pcm.Get(), nullptr)) ||
      FAILED(writer->BeginWriting())) return false;

  std::array<double, blockFrames> left{}, right{};
  std::array<std::int16_t, blockFrames * 2> interleaved{};
  double* outputs[]{left.data(), right.data()};
  const auto sourceFrames = totalFrames + codecLatencyFrames;
  std::uint64_t rendered = 0;
  while (rendered < sourceFrames) {
    if (cancel.load(std::memory_order_relaxed)) return false;
    const auto count = static_cast<int>(std::min<std::uint64_t>(blockFrames, sourceFrames - rendered));
    if (rendered <= contentFrames && contentFrames < rendered + static_cast<unsigned>(count))
      core.queue({static_cast<int>(contentFrames - rendered), 0,
                  std::clamp(static_cast<int>(std::lround(view.root)), 0, 127), 0, MidiKind::noteOff});
    core.render(outputs, 2, count, &view, params, true, bpm);
    const auto skip = rendered < codecLatencyFrames
        ? static_cast<int>(std::min<std::uint64_t>(codecLatencyFrames - rendered, count)) : 0;
    const auto bufferFrames = count - skip;
    for (int i = 0; i < bufferFrames; ++i) {
      const auto l = std::clamp(left[static_cast<std::size_t>(i + skip)], -1.0, 1.0);
      const auto r = std::clamp(right[static_cast<std::size_t>(i + skip)], -1.0, 1.0);
      interleaved[static_cast<std::size_t>(i) * 2] = static_cast<std::int16_t>(std::lrint(l * 32767.0));
      interleaved[static_cast<std::size_t>(i) * 2 + 1] = static_cast<std::int16_t>(std::lrint(r * 32767.0));
    }
    if (bufferFrames > 0) {
      const auto byteCount = static_cast<DWORD>(bufferFrames * 4);
      ComPtr<IMFMediaBuffer> buffer;
      if (FAILED(MFCreateMemoryBuffer(byteCount, &buffer))) return false;
      BYTE* data = nullptr;
      if (FAILED(buffer->Lock(&data, nullptr, nullptr))) return false;
      std::memcpy(data, interleaved.data(), byteCount);
      const auto unlock = buffer->Unlock();
      if (FAILED(unlock) || FAILED(buffer->SetCurrentLength(byteCount))) return false;
      ComPtr<IMFSample> sample;
      if (FAILED(MFCreateSample(&sample)) || FAILED(sample->AddBuffer(buffer.Get()))) return false;
      const auto sampleTimeFrames = rendered + static_cast<unsigned>(skip) - codecLatencyFrames;
      if (FAILED(sample->SetSampleTime(static_cast<LONGLONG>(sampleTimeFrames * 10000000ull / sampleRate))) ||
          FAILED(sample->SetSampleDuration(static_cast<LONGLONG>(std::uint64_t(bufferFrames) * 10000000ull / sampleRate))) ||
          FAILED(writer->WriteSample(stream, sample.Get()))) return false;
    }
    rendered += static_cast<unsigned>(count);
  }
  if (cancel.load(std::memory_order_relaxed)) return false;
  return SUCCEEDED(writer->Finalize());
}
} // namespace

bool exportMp3(const std::filesystem::path& destination, PlaybackView view,
               Params params, double bpm, const std::atomic<bool>& cancel) {
  if (destination.empty() || !view.asset || !validAsset(*view.asset) ||
      view.trimStart >= view.trimEnd || view.trimEnd > view.asset->frames ||
      cancel.load(std::memory_order_relaxed)) return false;
  params = sanitize(params);
  const auto multiplier = params[pTimeMult];
  if (!std::isfinite(multiplier) || multiplier <= 0.) return false;
  const auto sourceSeconds = double(view.trimEnd - view.trimStart) / view.asset->rate;
  const auto contentSeconds = sourceSeconds * multiplier;
  if (!std::isfinite(contentSeconds) || contentSeconds <= 0. || contentSeconds > 2400.) return false;

  const auto releaseSeconds = params[pRelease] / 1000.;
  const auto reverbSeconds = params[pReverbOn] >= .5 ? params[pReverbDecay] * 1.5 : 0.;
  const auto delayTime = params[pDelaySync] >= .5 ? std::min(8., syncedSeconds(bpm, params[pDelayDivision])) : params[pDelayTime] / 1000.;
  const auto delaySeconds = params[pDelayOn] >= .5
      ? delayTime * std::min(16., 1. / std::max(.1, 1. - params[pDelayFeedback] / 100.)) : 0.;
  const auto tailSeconds = std::clamp(std::max({releaseSeconds, reverbSeconds, delaySeconds}), .25, maxTailSeconds);
  const auto contentFrames = static_cast<std::uint64_t>(std::ceil(contentSeconds * sampleRate));
  const auto tailFrames = static_cast<std::uint64_t>(std::ceil(tailSeconds * sampleRate));
  if (contentFrames > std::numeric_limits<std::uint64_t>::max() - tailFrames - codecLatencyFrames) return false;
  const auto totalFrames = contentFrames + tailFrames;

  // One note is held for the content duration, then released to render the FX tail.
  const auto renderBpm = std::isfinite(bpm) && bpm > 0. ? bpm : 120.;
  auto core = std::make_unique<SamplerCore>();
  auto staging = stagingPath(destination);
  for (unsigned attempt = 0; std::filesystem::exists(staging) && attempt < 8; ++attempt)
    staging = stagingPath(destination);
  if (std::filesystem::exists(staging)) return false;

  const auto apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE) return false;
  const bool ownsApartment = SUCCEEDED(apartment);
  bool ok = false;
  if (SUCCEEDED(MFStartup(MF_VERSION))) {
    core->reset(sampleRate, params, renderBpm);
    core->queue({0, 0, std::clamp(static_cast<int>(std::lround(view.root)), 0, 127), 127, MidiKind::noteOn});
    ok = writeMp3(staging, *core, view, params, renderBpm, contentFrames, totalFrames, cancel);
    MFShutdown();
  }
  if (ownsApartment) CoUninitialize();
  if (ok && !cancel.load(std::memory_order_relaxed)) {
    // MoveFileExW with replace semantics keeps the old destination intact on failure.
    ok = MoveFileExW(staging.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
  } else ok = false;
  if (!ok) DeleteFileW(staging.c_str());
  return ok;
}
} // namespace rara
