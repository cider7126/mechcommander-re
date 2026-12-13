#include "frontend/sdl/launcher.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

#include "build_info.h"
#include "rekit/hash.h"
#include "rekit/program_record.h"
#include "rekit/sdl/update_serve.h"
#include "rekit/sources.h"

namespace sdlfe::launcher {
namespace fs = std::filesystem;
namespace {

constexpr const char* kMcxSha256 = "5bf1fece0044874c9ec79dedafda889bf7e9f776ce54be66ea9dd386527044bb";
constexpr const char* kMcxVersion = "2.99.7.2601";

constexpr const char* kCatalogs[] = {"https://reverse-engineered.com/launcher/catalog.json",
                                     "https://raw.githubusercontent.com/telltaleatheist/mw3-re/main/catalog/games.json"};
constexpr const char* kCatalogKey = "4e2d26a76ab9f92876ca86aa915b9d61de1ed93b854610be07c70179136bfced";

std::string env(const char* name) {
  const char* v = SDL_getenv(name);
  return v ? v : "";
}

std::string option(const std::vector<std::string>& args, const char* name) {
  for (size_t i = 0; i + 1 < args.size(); ++i)
    if (args[i] == name) return args[i + 1];
  return "";
}

bool released(const std::string& version) { return version.compare(0, std::strlen(kTagPrefix), kTagPrefix) == 0; }

std::string program_version(const std::string& version) {
  return released(version) ? version.substr(std::strlen(kTagPrefix)) : version;
}

}

bool serves(const std::vector<std::string>& args) {
  for (const std::string& a : args)
    if (a == "--status" || a == "--update") return true;
  return false;
}

std::string gameFolder(const std::vector<std::string>& args) {
  std::error_code ec;
  const std::string given = option(args, "--game");
  fs::path folder = given.empty() ? fs::current_path(ec) : fs::absolute(fs::path(given), ec);
  folder = folder.lexically_normal();
  if (folder.has_relative_path() && !folder.has_filename()) folder = folder.parent_path();
  return folder.string();
}

std::string releaseFile(rekit::InstallKind kind) {
  using K = rekit::InstallKind;
  switch (kind) {
    case K::kWindowsSetupUser:
    case K::kWindowsSetupMachine: return "MCG-Rebuild-{tag}-setup.exe";
    case K::kMacApp: return "MCG-Rebuild-{tag}-mac.dmg";
    case K::kAppImage: return "MCG-Rebuild-{tag}-x86_64.AppImage";
#if defined(_WIN32)
    case K::kFolder: return "MCG-Rebuild-{tag}-win64.zip";
#else
    case K::kFolder: return "MCG-Rebuild-{tag}-linux-x86_64.tar.gz";
#endif
    default: return "";
  }
}

rekit::InstallKind installKind(const std::string& version, const std::string& self, std::string* file) {
  using K = rekit::InstallKind;
  std::error_code ec;
  const fs::path program = fs::path(self), dir = program.parent_path();
  if (!released(version) || self.empty() || fs::is_regular_file(dir / "CMakeCache.txt", ec) ||
      fs::is_regular_file(dir.parent_path() / "CMakeCache.txt", ec))
    return K::kDevelopment;
#if defined(__APPLE__)
  if (self.find(".app/Contents/MacOS/") != std::string::npos) return *file = releaseFile(K::kMacApp), K::kMacApp;
  return K::kUnknown;
#elif defined(_WIN32)
  if (fs::is_regular_file(dir / "unins000.exe", ec)) {
    const std::string local = env("LOCALAPPDATA");
    const std::string at = dir.lexically_normal().generic_string();
    const std::string base = local.empty() ? "" : (fs::path(local) / "Programs").lexically_normal().generic_string();
    const bool own = !base.empty() && at.size() > base.size() && _strnicmp(at.c_str(), base.c_str(), base.size()) == 0;
    const K kind = own ? K::kWindowsSetupUser : K::kWindowsSetupMachine;
    return *file = releaseFile(kind), kind;
  }
  return *file = releaseFile(K::kFolder), K::kFolder;
#else
  if (const std::string appimage = env("APPIMAGE"); !appimage.empty() && self == appimage)
    return *file = releaseFile(K::kAppImage), K::kAppImage;
  return *file = releaseFile(K::kFolder), K::kFolder;
#endif
}

rekit::sdl::UpdateSource updateSource(const std::string& version, rekit::InstallKind kind, const std::string& file,
                                      const std::string& user_folder) {
  rekit::sdl::UpdateSource src;
  src.recipe.key = kId;
  src.recipe.repo = kRepo;
  src.recipe.tag_prefix = kTagPrefix;
  src.recipe.tag = version;
  src.recipe.file = file;
  src.recipe.kind = kind;
  src.game_name = kFolderName;
  if (kind == rekit::InstallKind::kDevelopment || kind == rekit::InstallKind::kUnknown) src.recipe.repo.clear();
  src.catalogs.assign(std::begin(kCatalogs), std::end(kCatalogs));
  src.keys = {kCatalogKey};
  src.counts_on = [] { return false; };
  src.keep_now = [user_folder] {
    std::vector<std::string> paths;
    std::error_code ec;
    for (const char* rel : {"mcg.cfg", "data/savegame"})
      if (!user_folder.empty() && fs::exists(fs::path(user_folder) / rel, ec)) paths.push_back((fs::path(user_folder) / rel).string());
    return paths;
  };
  return src;
}

rekit::Status status(const std::string& version, const std::string& folder, const rekit::sdl::UpdateSource& src) {
  rekit::Status st;
  st.game = kId;
  st.version = program_version(version);
  std::vector<std::string> missing;
  const std::string exe = rekit::any_case_path(folder, "MCX.EXE");
  if (exe.empty()) missing.push_back("the program MCX.EXE");
  if (rekit::any_case_path(folder, "data").empty()) missing.push_back("the data folder");
  if (missing.empty()) {
    st.state = rekit::Status::kReady, st.where = folder;
    if (rekit::sha256_path_hex(fs::path(exe)) == kMcxSha256) st.data = kMcxVersion;
  } else if (missing.size() < 2) {
    st.state = rekit::Status::kIncomplete, st.where = folder, st.missing = missing;
  }
  st.update = rekit::sdl::served_update(src);
  st.update_failed = rekit::sdl::update_failed_words(src);
  return st;
}

int answer(const std::vector<std::string>& args) {
  const std::string version = mcg::version();
  std::string file;
  const rekit::InstallKind kind = installKind(version, rekit::self_path(), &file);
  if (std::find(args.begin(), args.end(), "--update") != args.end()) {
    std::string user = option(args, "--write-dir");
    if (user.empty())
      if (char* pref = SDL_GetPrefPath(nullptr, mcg::program_name())) user = pref, SDL_free(pref);
    const rekit::sdl::UpdateSource src = updateSource(version, kind, file, user);
    size_t at = 0;
    while (at < args.size() && args[at] != "--update") ++at;
    return rekit::sdl::serve_update(src, kind, user, std::vector<std::string>(args.begin() + static_cast<long>(at) + 1, args.end()));
  }
  const rekit::sdl::UpdateSource src = updateSource(version, kind, file, "");
  std::printf("%s\n", rekit::status_json(status(version, gameFolder(args), src)).c_str());
  std::fflush(stdout);
  return 0;
}

}
