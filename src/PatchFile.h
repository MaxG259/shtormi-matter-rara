#pragma once
#include "SampleState.h"
namespace rara {
// Explicit UI-only portable patch I/O. Never call from the audio thread.
std::optional<SampleStateValues> readMatter(const std::filesystem::path& path);
bool writeMatter(const std::filesystem::path& path,std::span<const std::uint8_t> bytes);
}
