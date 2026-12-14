#pragma once
#include <string>
#include <vector>

#include "rekit/sdl/update.h"
#include "rekit/status.h"

namespace sdlfe::launcher {

constexpr const char* kId = "mcg";
constexpr const char* kRepo = "mechcommander-re";
constexpr const char* kTagPrefix = "mcg-v";
constexpr const char* kFolderName = "MechCommander Gold Rebuild";

bool serves(const std::vector<std::string>& args);

std::string program_version(const std::string& version);

std::string gameFolder(const std::vector<std::string>& args);

std::string releaseFile(rekit::InstallKind kind);

rekit::InstallKind installKind(const std::string& version, const std::string& self, std::string* file);

rekit::sdl::UpdateSource updateSource(const std::string& version, rekit::InstallKind kind, const std::string& file,
                                      const std::string& user_folder);

rekit::Status status(const std::string& version, const std::string& folder, const rekit::sdl::UpdateSource& src);

int answer(const std::vector<std::string>& args);

}
