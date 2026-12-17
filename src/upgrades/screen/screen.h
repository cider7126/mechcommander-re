#pragma once
// UPGRADE (screen): docs/screen.md
#include <cstdint>
#include <string>
#include <vector>

namespace upgrades::screen {

// The display the game was last on: its name and its top left corner in the desktop.
struct Saved {
  bool set = false;
  std::string name;
  int32_t x = 0, y = 0;
};

struct Display {
  std::string name;
  int32_t x = 0, y = 0;
};

Saved& saved();
std::string& configPath();  // mcg.cfg in the write folder; empty when there is none
bool readLine(const std::string& name, const std::string& value);
bool save(const std::string& path, const Saved& s);

// The index in `all` the game starts on: the display with the saved name at the saved place, else one with the saved
// name, else `primary`. -1 when there are no displays.
int32_t pick(const std::vector<Display>& all, const Saved& s, int32_t primary);

}  // namespace upgrades::screen
