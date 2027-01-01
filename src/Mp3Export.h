#pragma once

#include "SamplerCore.h"
#include <atomic>
#include <filesystem>

namespace rara {

// Render one root-note performance and atomically replace destination on success.
// The caller owns the asset for the duration of this synchronous operation.
bool exportMp3(const std::filesystem::path& destination, PlaybackView view,
               Params params, double bpm, const std::atomic<bool>& cancel);

} // namespace rara
