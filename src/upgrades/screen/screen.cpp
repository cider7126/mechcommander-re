// UPGRADE (screen): docs/screen.md
#include "upgrades/screen/screen.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace upgrades::screen {

Saved& saved() {
  static Saved s;
  return s;
}

std::string& configPath() {
  static std::string p;
  return p;
}

bool readLine(const std::string& lineName, const std::string& value) {
  if (lineName != "display") return false;
  const size_t at = value.rfind(" @ ");
  Saved s;
  int x = 0, y = 0;
  char tail = 0;
  if (at != std::string::npos && at > 0 && std::sscanf(value.c_str() + at + 3, "%d,%d%c", &x, &y, &tail) == 2) {
    s.set = true, s.name = value.substr(0, at), s.x = x, s.y = y;
  } else {
    std::fprintf(stderr, "mcg: display %s not understood (NAME @ X,Y)\n", value.c_str());
  }
  saved() = s;
  return true;
}

bool save(const std::string& path, const Saved& s) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
      std::string bare = line.substr(0, line.find('#'));
      bare.erase(0, bare.find_first_not_of(" \t"));
      const bool ours = bare.compare(0, 7, "display") == 0 && (bare.size() == 7 || bare[7] == ' ' || bare[7] == '\t' || bare[7] == '=');
      if (!ours) lines.push_back(line);
    }
  }
  if (s.set) lines.push_back("display = " + s.name + " @ " + std::to_string(s.x) + "," + std::to_string(s.y));
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& line : lines) out << line << '\n';
  return bool(out);
}

int32_t pick(const std::vector<Display>& all, const Saved& s, int32_t primary) {
  if (all.empty()) return -1;
  if (s.set) {
    int32_t named = -1;
    for (size_t i = 0; i < all.size(); ++i) {
      if (all[i].name != s.name) continue;
      if (all[i].x == s.x && all[i].y == s.y) return int32_t(i);
      if (named < 0) named = int32_t(i);
    }
    if (named >= 0) return named;
  }
  return primary >= 0 && size_t(primary) < all.size() ? primary : 0;
}

}  // namespace upgrades::screen
