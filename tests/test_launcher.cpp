// The launcher contract (src/frontend/sdl/launcher.h): --status in each state, the program's own answer, an update from
// a served fake release (the kit's test keys and its file:/// stand-ins, nothing from the network), and the files
// record a package carries. No game files: the folders are made here.
#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "check.h"
#include "file_url.h"
#include "frontend/sdl/launcher.h"
#include "rekit/hash.h"
#include "rekit/manifest.h"
#include "rekit/sdl/update_serve.h"
#include "rekit/status.h"
#include "rekit/update.h"
#include "test_keys.h"

#if !defined(_WIN32)
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace L = sdlfe::launcher;

namespace {

fs::path scratch(const char* name) {
  const fs::path d = fs::path(MCG_TEST_TMP) / name;
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}
void put(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
std::string read(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
std::string sha(const std::string& s) { return rekit::sha256_hex(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }

}  // namespace

TEST(launcher_status_in_each_state) {
  const fs::path d = scratch("launcher_status");
  const rekit::sdl::UpdateSource none;
  // Nothing there: missing. The program's own version is the status's, without the tag prefix.
  rekit::Status s = L::status("mcg-v1.2.3", (d / "empty").string(), none);
  EXPECT(s.game == "mcg" && s.version == "1.2.3" && s.state == rekit::Status::kMissing && s.where.empty());
  fs::create_directories(d / "empty");
  s = L::status("mcg-v1.2.3", (d / "empty").string(), none);
  EXPECT(s.state == rekit::Status::kMissing);
  // The program alone: incomplete, saying what is missing (any case: setup's check, tests/test_setup.cpp).
  put(d / "half" / "mcx.exe", "MZ");
  s = L::status("mcg-v1.2.3", (d / "half").string(), none);
  EXPECT(s.state == rekit::Status::kIncomplete && s.where == (d / "half").string() && !s.missing.empty());
  // Everything the game opens at its start: ready; the files' version is unknown for an exe that is not the disc's.
  for (const char* f : {"MCX.EXE", "ART.FST", "MISSION.FST", "MISC.FST", "TERRAIN.FST", "SHAPES.FST", "SYSTEM.CFG",
                        "DATA/ART/ART.PAK", "DATA/SPRITES/SPRITES.PAK", "DATA/TILES/GTILES90.PAK"})
    put(d / "full" / f, "MZ");
  s = L::status("mcg-v1.2.3", (d / "full").string(), none);
  EXPECT(s.state == rekit::Status::kReady && s.where == (d / "full").string() && s.data.empty());
  // A development build says its commit; with no update source it serves no update.
  s = L::status("aa04801-dirty", (d / "full").string(), none);
  EXPECT(s.version == "aa04801-dirty" && s.update == 0);
  // The folder is --game, else the current folder: the one lookup.
  EXPECT(L::gameFolder({"--status", "--game", (d / "full").string()}) == (d / "full").lexically_normal().string());
  EXPECT(L::gameFolder({"--status"}) == fs::current_path().lexically_normal().string());
  EXPECT(L::serves({"--status"}) && L::serves({"--game", "x", "--update", "--to", "mcg-v1"}) && !L::serves({"--game", "x"}));
}

#if !defined(_WIN32)
TEST(launcher_the_program_answers_status_and_prints_json_only) {
  const fs::path d = scratch("launcher_program");
  for (const char* f : {"MCX.EXE", "ART.FST", "MISSION.FST", "MISC.FST", "TERRAIN.FST", "SHAPES.FST", "SYSTEM.CFG",
                        "DATA/ART/ART.PAK", "DATA/SPRITES/SPRITES.PAK", "DATA/TILES/GTILES90.PAK"})
    put(d / "game" / f, "MZ");
  const std::string cmd = std::string("SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy '") + MCG_PROGRAM + "' --status --game '" +
                          (d / "game").string() + "' --write-dir '" + (d / "user").string() + "' 2>/dev/null";
  std::string out;
  int status = -1;
  if (FILE* pipe = popen(cmd.c_str(), "r")) {
    char buf[512];
    while (size_t n = fread(buf, 1, sizeof buf, pipe)) out.append(buf, n);
    status = pclose(pipe);
  }
  rekit::Status s;
  std::string error;
  EXPECT(status == 0 && std::count(out.begin(), out.end(), '\n') == 1);
  EXPECT(rekit::parse_status(out, &s, &error) && s.game == "mcg" && s.state == rekit::Status::kReady);
  EXPECT(!fs::exists(d / "user"));  // --status writes nothing
  EXPECT(!fs::exists(d / "scrn0001.tga"));
}
#endif

TEST(launcher_names_the_install_and_its_release_file) {
  using K = rekit::InstallKind;
  std::string file;
  // No release tag, or no program path: a development build with no release file.
  EXPECT(L::installKind("aa04801", "/apps/mcg", &file) == K::kDevelopment && file.empty());
  EXPECT(L::installKind("mcg-v1.0.0", "", &file) == K::kDevelopment);
  const fs::path d = scratch("launcher_kind");
  put(d / "build" / "mcg", "x"), put(d / "build" / "CMakeCache.txt", "");
  EXPECT(L::installKind("mcg-v1.0.0", (d / "build" / "mcg").string(), &file) == K::kDevelopment);
  put(d / "pkg" / "mcg", "x");
  const K kind = L::installKind("mcg-v1.0.0", (d / "pkg" / "mcg").string(), &file);
#if defined(__APPLE__)
  EXPECT(kind == K::kUnknown);  // a Mac copy is an app: not a loose program
#else
  EXPECT(kind == K::kFolder && file.find("MCG-Rebuild-{tag}-") == 0);
#endif
  EXPECT(L::releaseFile(K::kMacApp) == "MCG-Rebuild-{tag}-mac.dmg" && L::releaseFile(K::kAppImage) == "MCG-Rebuild-{tag}-x86_64.AppImage");
  EXPECT(L::releaseFile(K::kWindowsSetupUser) == "MCG-Rebuild-{tag}-setup.exe" && L::releaseFile(K::kDevelopment).empty());
  // The update recipe: this game's repo and tag prefix; nothing to update from a development build.
  const rekit::sdl::UpdateSource src = L::updateSource("mcg-v1.0.0", K::kAppImage, L::releaseFile(K::kAppImage), "");
  EXPECT(src.recipe.repo == "mechcommander-re" && src.recipe.tag_prefix == "mcg-v" && src.recipe.key == "mcg" && src.usable());
  EXPECT(!L::updateSource("aa04801", K::kDevelopment, "", "").usable());
  // No count is sent: the game has no switch for it.
  EXPECT(src.counts_on && !src.counts_on());
}

#if !defined(_WIN32)  // on Windows the install hands over to the kit's helper
namespace {
struct Answer {
  int exit = -1;
  rekit::UpdateMessage last;
  std::vector<std::string> steps;
};
// serve_update with stdout in a file, its lines read back.
Answer ask(const rekit::sdl::UpdateSource& src, rekit::InstallKind kind, const fs::path& user, const fs::path& out,
           const std::vector<std::string>& args) {
  Answer a;
  std::fflush(stdout);
  const int keep = dup(fileno(stdout));
  std::FILE* f = std::fopen(out.string().c_str(), "wb");
  dup2(fileno(f), fileno(stdout));
  a.exit = rekit::sdl::serve_update(src, kind, user.string(), args);
  std::fflush(stdout);
  dup2(keep, fileno(stdout));
  close(keep), std::fclose(f);
  std::ifstream in(out);
  for (std::string line; std::getline(in, line);) {
    rekit::UpdateMessage m;
    if (!rekit::parse_update_message(line, &m)) continue;
    if (m.done) a.last = m;
    else a.steps.push_back(m.step);
  }
  return a;
}
}  // namespace

// A release v1.4.0 of "MCG-Rebuild-{tag}-x86_64.AppImage" in a world of file:/// stand-ins signed with the kit's test keys:
// the launcher asks mcg --update --to mcg-v1.4.0 and the copy is replaced, its settings and saves backed up first.
TEST(launcher_updates_from_a_served_release) {
  const fs::path root = scratch("launcher_update");
  const std::string tag = "mcg-v1.4.0", pattern = L::releaseFile(rekit::InstallKind::kAppImage);
  const std::string name = rekit::release_file_name(pattern, tag), payload = "the new program";
  const fs::path rel = root / "github" / tag;
  put(rel / name, payload);
  const std::string sums = sha(payload) + "  " + name + "\n";
  put(rel / "SHA256SUMS", sums), put(rel / "SHA256SUMS.sig", test_keys::sign(sums, 1));
  std::string assets;
  for (const std::string& f : {name, std::string("SHA256SUMS"), std::string("SHA256SUMS.sig")})
    assets += std::string(assets.empty() ? "" : ",") + "{\"name\": \"" + f + "\", \"size\": " + std::to_string(fs::file_size(rel / f)) +
              ", \"browser_download_url\": \"" + file_url(rel / f) + "\"}";
  put(root / "github" / "mechcommander-re.json",
      "[{\"tag_name\": \"" + tag + "\", \"body\": \"New.\", \"html_url\": \"https://h.example/" + tag + "\", \"assets\": [" + assets + "]}]");
  const std::string cat = "{\"catalog\": 1, \"homes\": [{\"key\": \"gh\", \"releases\": \"" + file_url(root / "github" / "{repo}.json") +
                          "\", \"order\": 1}], \"games\": []}";
  put(root / "catalog.json", cat), put(root / "catalog.json.sig", test_keys::sign(cat, 1));

  const fs::path user = root / "user", app = root / "apps" / "MCG.AppImage";
  put(app, "the old program"), put(user / "mcg.cfg", "widescreen"), put(user / "data" / "savegame" / "A.sav", "progress");
  rekit::sdl::UpdateSource src = L::updateSource("mcg-v1.2.0", rekit::InstallKind::kAppImage, pattern, user.string());
  src.catalogs = {file_url(root / "catalog.json")};
  src.keys = {test_keys::public_key(1)};
  src.target = app.string(), src.temp = (root / "temp").string();
  src.allow_file = true, src.no_restart = false;
  // Refused: a tag that is not the newest, and no tag; the copy is unchanged.
  Answer a = ask(src, rekit::InstallKind::kAppImage, user, root / "out.txt", {"--to", "mcg-v1.3.0"});
  EXPECT(a.exit == 2 && !a.last.ok && read(app) == "the old program");
  a = ask(src, rekit::InstallKind::kAppImage, user, root / "out.txt", {"--to"});
  EXPECT(a.exit == 2 && !a.last.ok && read(app) == "the old program");
  // A build with no release tag refuses, whatever it is asked.
  rekit::sdl::UpdateSource dev = L::updateSource("aa04801", rekit::InstallKind::kDevelopment, "", user.string());
  a = ask(dev, rekit::InstallKind::kDevelopment, user, root / "out.txt", {"--to", tag});
  EXPECT(a.exit == 2 && !a.last.ok && read(app) == "the old program");
  // The newest: installed, the version on the last line, the settings and saves in the backup.
  a = ask(src, rekit::InstallKind::kAppImage, user, root / "out.txt", {"--to", tag});
  EXPECT(a.exit == 0 && a.last.ok && a.last.version == "1.4.0" && a.last.pending.empty());
  EXPECT(read(app) == payload);
  bool backed_cfg = false, backed_save = false;
  std::error_code ec;
  for (const fs::directory_entry& e : fs::recursive_directory_iterator(user, ec)) {
    if (e.path().string().find("Backups") == std::string::npos) continue;
    backed_cfg = backed_cfg || e.path().filename() == "mcg.cfg";
    backed_save = backed_save || e.path().filename() == "A.sav";
  }
  EXPECT(backed_cfg && backed_save);
  EXPECT(read(user / rekit::kUpdateNoteName).find("agent=launcher") != std::string::npos);
}
#endif

// The package carries rebuild-files.sha256 (tools/files_manifest.py writes the same record); CHECK MY FILES compares a
// copy with it.
TEST(launcher_the_files_record_finds_a_changed_file) {
  const fs::path d = scratch("launcher_files");
  put(d / "mcg", "program"), put(d / "data" / "a.bin", "alpha"), put(d / "data" / "b.bin", "beta");
  std::string error;
  EXPECT(rekit::write_manifest(d.string(), {}, nullptr, &error));
  rekit::FilesCheck c = rekit::check_files(d.string(), {}, nullptr);
  EXPECT(c.ok() && c.checked == 3);
  put(d / "data" / "a.bin", "changed");
  fs::remove(d / "data" / "b.bin");
  c = rekit::check_files(d.string(), {}, nullptr);
  EXPECT(!c.ok() && c.changed == std::vector<std::string>({"data/a.bin"}) && c.missing == std::vector<std::string>({"data/b.bin"}));
  fs::remove(d / rekit::kFilesManifest);
  EXPECT(!rekit::check_files(d.string(), {}, nullptr).has_manifest);
}
