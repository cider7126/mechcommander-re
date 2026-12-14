#pragma once
// MC1-303: docs/game-files.md (Setup)
#include <functional>
#include <string>
#include <vector>

#include "rekit/sdl/setup_screen.h"
#include "rekit/sources.h"
#include "rekit/status.h"

namespace sdlfe::setup {

rekit::SourceRules rules();
rekit::SearchHints hints();

std::string installPath(const std::string& discPath);

struct Check {
  rekit::Status::State state = rekit::Status::kMissing;
  std::vector<std::string> missing;
  std::string version;
};
Check check(const std::string& dir);

std::string inPlace(const rekit::Found& found);

struct Installed {
  bool ok = false, cancelled = false;
  std::string dir, error;
  int files = 0;
};
Installed install(const rekit::Found& found, const std::string& out,
                  const std::function<bool(double, const std::string&)>& progress = nullptr);

std::string userFolder(const std::vector<std::string>& args);
std::string defaultInstall(const std::string& user);
std::string remembered(const std::string& user);
bool remember(const std::string& user, const std::string& dir);

rekit::sdl::Game kitGame();
rekit::sdl::Theme theme();

bool serves(const std::vector<std::string>& args);
int answer(const std::vector<std::string>& args);
int resolve(const std::vector<std::string>& args, std::string* gameDir);

}  // namespace sdlfe::setup
