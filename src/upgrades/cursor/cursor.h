#pragma once
// UPGRADE (hardware cursor): docs/hardware-cursor.md
#include <cstdint>
#include <string>
#include <vector>

namespace upgrades::cursor {

constexpr bool kDefaultHardware = false;

bool& hardware();
bool readLine(const std::string& name, const std::string& value);

struct Image {
  int32_t w = 0, h = 0, hotX = 0, hotY = 0;
  std::vector<uint32_t> argb;
};
bool image(const uint8_t* shapes, int32_t frame, const uint8_t* colors, Image* out);
Image scaled(const Image& in, float scale);

}  // namespace upgrades::cursor
