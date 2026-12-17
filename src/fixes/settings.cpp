#include <cctype>
#include <cstdio>
#include <fstream>
#include <string>

#include "fixes/fixes.h"
#include "upgrades/cursor/cursor.h"
#include "upgrades/filter/filter.h"
#include "upgrades/fullcolor/fullcolor.h"
#include "upgrades/sharp/sharp.h"
#include "upgrades/screen/screen.h"
#include "upgrades/widescreen/widescreen.h"

namespace mcfix {
namespace {
std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}
}

bool readSettings(const std::string& path) {
  std::ifstream in(path);
  if (!in) return true;
  std::string line;
  int number = 0;
  while (std::getline(in, line)) {
    ++number;
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    line = trim(line);
    if (line.empty()) continue;
    const size_t eq = line.find('=');
    const std::string name = eq == std::string::npos ? line : trim(line.substr(0, eq));
    const std::string value = eq == std::string::npos ? "" : trim(line.substr(eq + 1));
    if (name == "bugfixes" && (value == "0" || value == "1")) {
      options().bugFixes = value == "1";
    } else if (upgrades::widescreen::readLine(name, value)) {  // UPGRADE (widescreen): docs/widescreen.md
    } else if (upgrades::cursor::readLine(name, value)) {  // UPGRADE (hardware cursor): docs/hardware-cursor.md
    } else if (upgrades::filter::readLine(name, value)) {  // UPGRADE (pixel filter): docs/pixel-filter.md
    } else if (upgrades::fullcolor::readLine(name, value)) {  // UPGRADE (full color): docs/full-color.md
    } else if (upgrades::sharp::readLine(name, value)) {  // UPGRADE (sharp ground): docs/sharp-terrain.md
    } else if (upgrades::screen::readLine(name, value)) {  // UPGRADE (screen): docs/screen.md
    } else {
      std::fprintf(stderr, "mcg: %s line %d not understood: %s\n", path.c_str(), number, line.c_str());
    }
  }
  return !in.bad();
}

}
