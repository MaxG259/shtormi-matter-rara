#include "Mp3Export.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>

#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>

#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " << #x << "\n"; return 1; } } while (false)

int main(int argc, char** argv) {
  CHECK(argc == 2);
  const auto root = std::filesystem::path(argv[1]);
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  CHECK(!ec);
  CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
  CHECK(SUCCEEDED(MFStartup(MF_VERSION)));

  constexpr std::uint32_t rate = 48000, frames = 4800;
  auto owned = std::make_shared<rara::SampleAsset>();
  owned->rate = rate; owned->channels = 2; owned->frames = frames;
  owned->samples.resize(std::size_t(frames) * 2);
  for (std::uint32_t i = 0; i < frames; ++i) {
    const auto sample = float(.25 * std::sin(2. * std::numbers::pi * 440. * i / rate));
    owned->samples[std::size_t(i) * 2] = sample;
    owned->samples[std::size_t(i) * 2 + 1] = sample;
  }
  rara::buildWaveform(*owned);
  rara::PlaybackView view{owned, 0, frames, 69., 1, 440.};
  auto params = rara::defaults();
  params[rara::pAttack] = 0.;
  params[rara::pRelease] = 50.;
  params[rara::pGain] = 100.;

  const auto output = root / "RARA-QA-export.mp3";
  const std::atomic<bool> notCancelled{false};
  CHECK(rara::exportMp3(output, view, params, 120., notCancelled));
  auto decoded = rara::decodeFile(output);
  CHECK(decoded.asset);
  CHECK(decoded.asset->channels == 2);
  CHECK(decoded.asset->rate == 48000);
  CHECK(decoded.asset->frames > rate / 5 && decoded.asset->frames < rate / 2);
  double peak = 0.;
  for (auto sample : decoded.asset->samples) peak = std::max(peak, std::abs(double(sample)));
  CHECK(peak > .01);

  params[rara::pTimeMult] = 3.;
  params[rara::pMix] = 100.;
  params[rara::pGrSpacing] = 25.;
  params[rara::pDensity] = 40.;
  CHECK(rara::exportMp3(output, view, params, 120., notCancelled));
  auto grains = rara::decodeFile(output);
  CHECK(grains.asset);
  std::cout << "Decoded frames at 1x and 3x: " << decoded.asset->frames << " " << grains.asset->frames << "\n";
  // Identical tail, two extra source lengths. Allow one MP3 frame for rounding.
  CHECK(std::abs(double(grains.asset->frames) - decoded.asset->frames - 2. * frames) <= 1152.);
  CHECK(grains.asset->frames >= 3 * frames);
  peak = 0.;
  for (auto sample : grains.asset->samples) peak = std::max(peak, std::abs(double(sample)));
  CHECK(peak > .01 && peak <= 1.);

  // Cancellation must leave an existing destination byte-for-byte intact.
  const std::array<char, 9> sentinel{'p','r','e','s','e','r','v','e','d'};
  { std::ofstream out(output, std::ios::binary | std::ios::trunc); out.write(sentinel.data(), sentinel.size()); }
  const std::atomic<bool> cancelled{true};
  CHECK(!rara::exportMp3(output, view, params, 120., cancelled));
  std::array<char, 9> check{};
  { std::ifstream in(output, std::ios::binary); in.read(check.data(), check.size()); }
  CHECK(check == sentinel);

  MFShutdown();
  CoUninitialize();
  std::cout << "PASS MP3 export decodes to non-silent stereo with bounded duration; cancellation preserves prior destination\n";
  return 0;
}
