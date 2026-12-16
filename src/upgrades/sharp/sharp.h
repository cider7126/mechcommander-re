#pragma once
// UPGRADE (sharp ground): docs/sharp-terrain.md
#include <cstdint>
#include <string>
#include <vector>

class Camera;

namespace upgrades::sharp {

bool& enabled();
bool parse(const std::string& text, bool* out);
bool readLine(const std::string& name, const std::string& value);
bool save(const std::string& path, bool on);

// Camera::render 0x006af420, after ElementList->draw
void afterList(Camera* camera);

bool compose(const uint8_t* frame, int32_t width, int32_t height, const uint32_t* frameRgb, const uint32_t* lut,
             const uint8_t* colors, std::vector<uint32_t>& out);

void reset();

struct Counts {
  int32_t replays = 0, squares = 0, overlays = 0, sprites = 0, enlarged = 0, others = 0, tilesRead = 0;
  double lastMs = 0, replayMs = 0, showMs = 0;
  int32_t shows = 0;
};
const Counts& counts();
void noteShown(double ms);

}  // namespace upgrades::sharp
