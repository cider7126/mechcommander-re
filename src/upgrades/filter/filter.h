#pragma once
// UPGRADE (pixel filter): docs/pixel-filter.md
#include <cstdint>
#include <string>
#include <vector>

namespace upgrades::filter {

enum class Kind { none, scale2x, scale3x, scale4x };
constexpr Kind kDefault = Kind::scale4x;  // on by default (MC1-420)

Kind& kind();
const char* name(Kind k);
bool parse(const std::string& text, Kind* out);
int32_t factor(Kind k);

bool readLine(const std::string& name, const std::string& value);
bool save(const std::string& path, Kind k);

// The frame's RGB pixels (width x height, 0x00RRGGBB) enlarged by factor(k) into out, which is resized. The edges
// repeat their own pixels as the neighbors outside the frame.
void apply(Kind k, const uint32_t* in, int32_t width, int32_t height, std::vector<uint32_t>& out);

}  // namespace upgrades::filter
