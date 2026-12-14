#pragma once
// UPGRADE (hardware cursor): docs/hardware-cursor.md
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace upgrades::cursor {

constexpr bool kDefaultHardware = true;

// docs/hardware-cursor.md "The default": SDL's dummy and offscreen video have no system pointer, so there the cursor
// stays drawn.
inline bool defaultFor(const char* videoDriver) {
  const bool none = videoDriver != nullptr && (std::strcmp(videoDriver, "dummy") == 0 || std::strcmp(videoDriver, "offscreen") == 0);
  return kDefaultHardware && !none;
}

bool& hardware();
bool readLine(const std::string& name, const std::string& value);

struct Image {
  int32_t w = 0, h = 0, hotX = 0, hotY = 0;
  std::vector<uint32_t> argb;
};
bool image(const uint8_t* shapes, int32_t frame, const uint8_t* colors, Image* out);
Image scaled(const Image& in, float scale);

}  // namespace upgrades::cursor
