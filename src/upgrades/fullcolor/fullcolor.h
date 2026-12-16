#pragma once
// UPGRADE (full color): docs/full-color.md
#include <cstdint>
#include <string>

namespace upgrades::fullcolor {

// The setting: full_color = on in mcg.cfg. Off is the default and leaves every blend as the original's table lookup.
extern bool on;
bool& enabled();
bool readLine(const std::string& name, const std::string& value);
bool save(const std::string& path, bool value);

// AlphaPal.ini's rows as InitAlphaLookup read them (color 0..255, the two alphas), so a blend can be done exactly.
void clearRows();
void setRow(int32_t row, float r, float g, float b, float source, float destination);

// A side record follows each 8-bit buffer bound here (the screen's frame, or another window's: the record is keyed by the
// buffer, and Canvas::blend finds it from the window being drawn into). The palette is the one in use at the last frame
// (256 entries of 4 bytes: blue, green, red, unused); the display sets it with setPalette after the frame is shown.
void bind(const uint8_t* pixels, int64_t count);
void unbind(const uint8_t* pixels);
void setPalette(const uint8_t* colors);

// A blend wrote index `out` over a pixel that held `dest`, through AlphaTable's row `row`: keep the exact color.
void record(const uint8_t* buffer, int64_t at, uint32_t row, uint8_t dest, uint8_t out);

// After the buffer's RGB is made through `colors` (argb holds one 0x00RRGGBB per pixel of `pixels`): pixels still holding the index a blend wrote take the exact color,
// scaled by how far the palette has moved since the blend (a fade). Clears the side record for the next frame.
void apply(const uint8_t* pixels, int64_t count, const uint8_t* colors, uint32_t* argb);

}  // namespace upgrades::fullcolor
