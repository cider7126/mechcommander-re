// MC1-303: the setup from the player's copy (src/frontend/sdl/setup.cpp; docs/game-files.md, "Setup"). The discs and
// copies here are synthetic; the program tests read the real ones in game/ and the reference zip where they are.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "frontend/sdl/setup.h"
#include "rekit/files.h"
#include "rekit/search.h"
#include "rekit/sources.h"
#if !defined(_WIN32)
#include <sys/wait.h>
#endif
#if REKIT_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>

#include <map>
#endif

namespace fs = std::filesystem;
namespace S = sdlfe::setup;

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

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
// A disc laid out as the real one's top and data folders are (names in the disc's case), each file holding its name.
std::vector<std::string> discFiles() {
  std::vector<std::string> v = {
      "MCX.EXE", "ART.FST", "MISSION.FST", "MISC.FST", "TERRAIN.FST", "SHAPES.FST", "SMACKW32.DLL", "WINDOWS.FIT",
      "FASA.URL", "MPLAYER.URL", "THEZONE.URL", "MCXTRACT.EXE", "MPLAYNOW.EXE", "MPLAYNOW.INI", "Readme.txt",
      "HSBRMP.EXE", "REZ.BIN", "AUTORUN.INF", "AUTORUN.EXE", "HIDDEN.TXT", "SYSTEM.CFG", "PREFS.CFG",
      "THEZONE/ZONEA502.EXE", "DATA/ART/ART.PAK", "DATA/SAVEGAME/GAME1.PKK", "DATA/SAVEGAME/NET.MPK",
      "DATA/SAVEGAME/OP1.SOL", "DATA/MOVIES/OPVID1.SMK", "DATA/MOVIES/MCXVID01.SMK", "DATA/MOVIES/PILOT1.SMK",
      "DATA/MOVIES/OPENING.SMK", "DATA/MOVIES/CLOSING.SMK", "DATA/MOVIES/LOGOS1.SMK", "DATA/MOVIES/OTHER.SMK",
      "DATA/OBJECTS/OBJECT2.PAK", "DATA/SOUND/MUSIC01.WAV", "DATA/SOUND/SOUNDS.PAK", "DATA/SOUND/RADIO.CSV",
      "DATA/TILES/TILES.PAK", "DATA/TILES/GTILES.PAK", "DATA/TILES/TILES90.PAK", "DATA/TILES/GTILES90.PAK",
      "MPLAYNOW/MPLAYER/MPLAYER.DLL", "SETUP/SETUP.INS", "DIRECTX/DXSETUP.EXE", "MCEDSETP/DATA1.CAB"};
  for (const char* s : {"LARMS", "RARMS", "TORSOS", "LEGS", "LARMS90", "RARMS90", "TORSOS90", "LEGS90", "SHAPES90",
                        "SHAPES", "SPRITES", "FEET", "CRATER", "SHADOW", "BLIP", "CURSORS"})
    v.push_back(std::string("DATA/SPRITES/") + s + ".PAK");
  return v;
}
std::string content(const std::string& path) { return path == "MCX.EXE" ? "MZ" + std::string(0x40, 'x') : path; }
void writeDisc(const fs::path& d) {
  for (const std::string& f : discFiles()) put(d / f, content(f));
}

// What the install holds of it: the disc's names under the installer's folders, with its own settings.
std::set<std::string> wantInstall() {
  std::set<std::string> want;
  for (const std::string& f : discFiles()) {
    const std::string to = S::installPath(f);
    if (!to.empty()) want.insert(lower(to));
  }
  want.insert("system.cfg"), want.insert("prefs.cfg"), want.insert("mcg-install.txt");
  return want;
}
// Names without case: a disc image's own names are its ISO 9660 ones (README.TXT), and the game reads any case.
std::set<std::string> filesIn(const fs::path& d) {
  std::set<std::string> got;
  for (const auto& e : fs::recursive_directory_iterator(d))
    if (e.is_regular_file() && e.path().filename() != "rebuild-files.sha256")
      got.insert(lower(fs::relative(e.path(), d).generic_string()));
  return got;
}
bool installed(const fs::path& out) {
  if (filesIn(out) != wantInstall()) return false;
  for (const char* d : {"data/terrain", "data/savegame/temp", "MPLAYNOW/MPLAYER"})
    if (!fs::is_directory(out / d)) return false;
  const std::string sys = read(out / "system.cfg");
  return sys.compare(0, 8, "FITini\r\n") == 0 && sys.find("st CDmoviepath = \"D:\\data\\movies\\\"\r\n") != std::string::npos &&
         read(out / "prefs.cfg").find("b Use90Pixel = t\r\n") != std::string::npos &&
         read(rekit::any_case_path(out.string(), "data/movies/opening.smk")) == "DATA/MOVIES/OPENING.SMK" && S::check(out.string()).state == rekit::Status::kReady;
}

}  // namespace

TEST(setup_maps_the_disc_as_the_installer_does) {
  EXPECT(S::installPath("MCX.EXE") == "MCX.EXE" && S::installPath("ART.FST") == "ART.FST");
  EXPECT(S::installPath("Readme.txt") == "Readme.txt" && S::installPath("MPLAYNOW.INI") == "MPLAYNOW.INI");
  EXPECT(S::installPath("THEZONE/ZONEA502.EXE") == "TheZone/ZONEA502.EXE");
  EXPECT(S::installPath("DATA/SPRITES/LEGS90.PAK") == "data/sprites/LEGS90.PAK");
  EXPECT(S::installPath("data/tiles/gtiles90.pak") == "data/tiles/gtiles90.pak");
  EXPECT(S::installPath("DATA/MOVIES/PILOT12.SMK") == "data/movies/PILOT12.SMK");
  // The movies the installer leaves on the CD come too: the game reads its CD paths in its own folder.
  for (const char* m : {"OPENING", "CLOSING", "LOGOS1"})
    EXPECT(S::installPath(std::string("DATA/MOVIES/") + m + ".SMK") == std::string("data/movies/") + m + ".SMK");
  EXPECT(S::installPath("MPLAYNOW/MPLAYER/A/B.DLL") == "MPLAYNOW/MPLAYER/A/B.DLL");  // the whole folder
  // What stays on the disc: its own settings (the install writes them), the disc's files, the installers.
  for (const char* no : {"SYSTEM.CFG", "PREFS.CFG", "REZ.BIN", "AUTORUN.INF", "HIDDEN.TXT", "SETUP/SETUP.INS",
                         "DIRECTX/DXSETUP.EXE", "MCEDSETP/DATA1.CAB", "DATA/MOVIES/OTHER.SMK", "DATA/SOUND/RADIO.CSV",
                         "DATA/SPRITES/OTHER.PAK", "DATA/ART/", "THEZONE/OTHER.EXE"})
    EXPECT(S::installPath(no).empty());
}

TEST(setup_installs_from_a_disc_folder) {
  const fs::path d = scratch("setup_disc_folder");
  writeDisc(d / "disc");
  const rekit::Found f = rekit::find_source((d / "disc").string(), S::rules());
  EXPECT(f.game == "mcg" && f.kind != rekit::Found::kNothing);
  EXPECT(S::inPlace(f).empty());  // a disc is installed from, never played in place
  std::vector<double> at;
  const S::Installed r = S::install(f, (d / "out").string(), [&at](double fraction, const std::string&) {
    at.push_back(fraction);
    return true;
  });
  EXPECT(r.ok && r.dir == (d / "out").string() && r.error.empty());
  // The bar moves for a folder too: from above 0, never back, to the end.
  EXPECT(at.size() == size_t(r.files) && !at.empty() && at.front() > 0 && at.back() > 0.999 && at.back() <= 1.0);
  for (size_t i = 1; i < at.size(); ++i) EXPECT(at[i] >= at[i - 1]);
  EXPECT(installed(d / "out"));
  EXPECT(read(d / "disc/SYSTEM.CFG") == "SYSTEM.CFG");  // the disc as it was
  // Again over it: the old install (its marker) replaced, the new one whole.
  put(d / "out/stale.txt", "x");
  EXPECT(S::install(f, (d / "out").string()).ok && installed(d / "out"));
  // A folder of the player's own is never written over.
  put(d / "theirs/letter.txt", "mine");
  const S::Installed no = S::install(f, (d / "theirs").string());
  EXPECT(!no.ok && !no.error.empty() && filesIn(d / "theirs") == std::set<std::string>{"letter.txt"});
  // A disc that lacks what the game needs leaves nothing behind.
  fs::remove(d / "disc/ART.FST");
  const S::Installed half = S::install(rekit::find_source((d / "disc").string(), S::rules()), (d / "half").string());
  EXPECT(!half.ok && half.error.find("art.fst") != std::string::npos && !fs::exists(d / "half") && !fs::exists(d / "half.new"));
}

#if REKIT_HAVE_LIBARCHIVE
namespace {
using Files = std::map<std::string, std::string>;
std::string writeArchive(const char* format, const Files& files) {
  archive* a = archive_write_new();
  archive_write_set_format_by_name(a, format);
  std::vector<char> buf(64 << 20);
  size_t used = 0;
  archive_write_open_memory(a, buf.data(), buf.size(), &used);
  for (const auto& [path, data] : files) {
    archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, path.c_str());
    archive_entry_set_size(e, la_int64_t(data.size()));
    archive_entry_set_filetype(e, AE_IFREG);
    archive_entry_set_perm(e, 0644);
    archive_write_header(a, e);
    archive_write_data(a, data.data(), data.size());
    archive_entry_free(e);
  }
  archive_write_close(a);
  archive_write_free(a);
  return std::string(buf.data(), used);
}
}  // namespace

TEST(setup_installs_from_a_zip_an_image_and_an_image_in_a_zip) {
  const fs::path d = scratch("setup_archives");
  Files disc, inFolder;
  for (const std::string& f : discFiles()) disc[f] = content(f), inFolder["Mech Commander Gold/" + f] = content(f);
  put(d / "loose.zip", writeArchive("zip", inFolder));
  const std::string iso = writeArchive("iso9660", disc);
  put(d / "disc.iso", iso);
  put(d / "image.zip", writeArchive("zip", {{"Mech-Commander-Gold/MCG.ISO", iso}}));
  for (const char* name : {"loose.zip", "disc.iso", "image.zip"}) {
    const rekit::Found f = rekit::find_source((d / name).string(), S::rules());
    EXPECT(f.game == "mcg" && f.kind != rekit::Found::kNothing && S::inPlace(f).empty());
    const fs::path out = d / (std::string(name) + ".out");
    const S::Installed r = S::install(f, out.string());
    if (!r.ok) std::printf("  %s: %s\n", name, r.error.c_str());
    if (r.ok && filesIn(out) != wantInstall())
      for (const std::string& g : filesIn(out))
        if (!wantInstall().count(g)) std::printf("  %s: %s more\n", name, g.c_str());
    if (r.ok)
      for (const std::string& w : wantInstall())
        if (!filesIn(out).count(w)) std::printf("  %s: %s missing\n", name, w.c_str());
    EXPECT(r.ok && installed(out));
  }
  // The image unpacked for its reading is gone afterwards.
  EXPECT(!fs::exists(fs::path(rekit::temp_folder()) / ("rekit-mcg-disc-" + std::to_string(SDL_GetCurrentThreadID()))));
}

TEST(setup_search_names_the_reference_zip_and_image_in_downloads) {
  const fs::path home = scratch("setup_downloads");
  Files inFolder;
  for (const std::string& f : discFiles()) inFolder["Mech Commander Gold/" + f] = content(f);
  put(home / "Downloads" / "Mech-Commander-Gold_Win_EN_ISO-Version.zip", writeArchive("zip", inFolder));
  put(home / "Downloads" / "holiday-photos.zip", "not this game");
  put(home / "Desktop" / "Mechcom_gold.nrg", "an image the search only names");
  put(home / "Documents" / "Other" / "unrelated.nrg", "x");
  const std::vector<std::string> c = rekit::download_candidates(S::hints(), home.string());
  EXPECT(c.size() == 2);
  const std::string zip = (home / "Downloads" / "Mech-Commander-Gold_Win_EN_ISO-Version.zip").string();
  EXPECT(std::find(c.begin(), c.end(), zip) != c.end());
  EXPECT(std::find(c.begin(), c.end(), (home / "Desktop" / "Mechcom_gold.nrg").string()) != c.end());
  const rekit::Found f = rekit::find_source(zip, S::rules());
  EXPECT(f.game == "mcg" && f.kind != rekit::Found::kNothing);
}
#endif

TEST(setup_plays_an_installed_copy_where_it_is) {
  const fs::path d = scratch("setup_installed");
  EXPECT(S::check((d / "none").string()).state == rekit::Status::kMissing);
  put(d / "copy/mcx.exe", content("MCX.EXE"));
  S::Check c = S::check((d / "copy").string());
  EXPECT(c.state == rekit::Status::kIncomplete && !c.missing.empty());
  for (const char* f : {"art.fst", "mission.fst", "misc.fst", "terrain.fst", "shapes.fst", "system.cfg",
                        "data/art/art.pak", "data/sprites/sprites.pak", "data/tiles/gtiles90.pak"})
    put(d / "copy" / f, f);
  c = S::check((d / "copy").string());
  EXPECT(c.state == rekit::Status::kReady && c.missing.empty() && c.version.empty());  // not the disc's exe: no version
  fs::remove(d / "copy/misc.fst");
  c = S::check((d / "copy").string());
  EXPECT(c.state == rekit::Status::kIncomplete && c.missing == std::vector<std::string>{"misc.fst"});
  put(d / "copy/MISC.FST", "x");  // any case
  const rekit::Found f = rekit::find_source((d / "copy").string(), S::rules());
  EXPECT(f.kind == rekit::Found::kInstall && f.game == "mcg");
  EXPECT(fs::path(S::inPlace(f)) == d / "copy");
  // The folder in use is kept in the player's folder.
  EXPECT(S::remembered((d / "user").string()).empty());
  EXPECT(S::remember((d / "user").string(), (d / "copy").string()) && S::remembered((d / "user").string()) == (d / "copy").string());
  EXPECT(S::defaultInstall((d / "user").string()) == (d / "user" / "install").string());
}

#if !defined(_WIN32)
namespace {

// The program run in `dir`, headless, with `env` before it; its exit code and output.
std::string runIn(const fs::path& dir, const std::string& env, const std::string& args, int& status) {
  const std::string cmd = "cd '" + dir.string() + "' && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy RE_KIT_TEST=1 " + env +
                          " '" + MCG_PROGRAM + "' " + args + " 2>&1";
  std::string out;
  FILE* p = popen(cmd.c_str(), "r");
  char buf[4096];
  for (size_t n; p != nullptr && (n = std::fread(buf, 1, sizeof buf, p)) > 0;) out.append(buf, n);
  const int raw = p != nullptr ? pclose(p) : -1;
  status = raw >= 0 && WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
  return out;
}

}  // namespace

TEST(mcg_plain_start_with_no_files_opens_the_setup) {
  const fs::path d = scratch("setup_plain_start");
  fs::create_directories(d / "here");
  int status = -1;
  const std::string user = (d / "user").string();
  // No player at the run: it says so and ends, cancelled.
  std::string out = runIn(d / "here", "", "--write-dir '" + user + "'", status);
  EXPECT(status == 1 && out.find("no copy of MechCommander Gold is set up") != std::string::npos);
  // A plain start opens the kit's setup window (hidden here, for a few frames, its picture saved).
  out = runIn(d / "here", "REKIT_SETUP_FRAMES=8 REKIT_SETUP_SHOT='" + (d / "setup.bmp").string() + "'",
              "--write-dir '" + user + "'", status);
  EXPECT(status == 1 && fs::exists(d / "setup.bmp") && fs::file_size(d / "setup.bmp") > 100000);
  if (status != 1) std::printf("%s\n", out.c_str());
  out = runIn(d / "here", "", "--status --write-dir '" + user + "'", status);
  EXPECT(status == 0 && out.find("\"state\": \"missing\"") != std::string::npos && out.find("\"setup\": 1") != std::string::npos);
}

// --status is the launcher's ask: it names the player's folder and the copy set up there, but makes nothing.
TEST(mcg_status_without_a_write_dir_writes_nothing) {
  const fs::path d = scratch("setup_status_writes_nothing");
  fs::create_directories(d / "home");
  const std::string env = "HOME='" + (d / "home").string() + "' XDG_DATA_HOME='" + (d / "home/share").string() +
                          "' APPDATA='" + (d / "home/appdata").string() + "'";
  int status = -1;
  const std::string out = runIn(d, env, "--status", status);
  EXPECT(status == 0 && out.find("\"state\": \"missing\"") != std::string::npos);
  EXPECT(out.find("MechCommander Gold Rebuild") != std::string::npos && out.find((d / "home").string()) != std::string::npos);
  EXPECT(fs::is_empty(d / "home"));
  if (!fs::is_empty(d / "home")) std::printf("%s\n", out.c_str());
}

TEST(mcg_setup_from_the_players_copy_reaches_the_main_menu) {
  const fs::path game = fs::path(MCG_GAME_DIR);
  const char* home = std::getenv("HOME");
  std::vector<fs::path> sources = {game / "disc", game / "reference-disc/Mechcom_gold.nrg", game / "install"};
  if (home != nullptr) sources.push_back(fs::path(home) / "Downloads/Mech-Commander-Gold_Win_EN_ISO-Version.zip");
  const fs::path d = scratch("setup_players_copy");
  put(d / "menu.txt", "0 skipmovies\n0 wait mission 3\n30 shot\n31 quit\n");
  int n = 0;
  for (const fs::path& src : sources) {
    if (!fs::exists(src)) {
      std::printf("  (no %s: skipped)\n", src.string().c_str());
      continue;
    }
    const fs::path user = d / ("user" + std::to_string(++n)), here = d / ("here" + std::to_string(n));
    fs::create_directories(here);
    int status = -1;
    std::string out = runIn(here, "", "--setup --install '" + src.string() + "' --write-dir '" + user.string() + "'", status);
    const bool own = src == game / "install";  // an installed copy: played where it is, nothing copied
    const fs::path where = own ? src : user / "install";
    EXPECT(status == 0 && out.find("\"ok\": true") != std::string::npos);
    EXPECT(fs::path(S::remembered(user.string())) == where);
    EXPECT(own ? !fs::exists(user / "install") : fs::exists(user / "install/data/movies/OPENING.SMK"));
    out = runIn(here, "", "--status --write-dir '" + user.string() + "'", status);
    EXPECT(status == 0 && out.find("\"state\": \"ready\"") != std::string::npos &&
           out.find("\"data\": \"2.99.7.2601\"") != std::string::npos);
    // A plain start (no --game) from another folder plays the copy set up, to the main menu.
    out = runIn(here, "", "--write-dir '" + user.string() + "' --script '" + (d / "menu.txt").string() + "'", status);
    EXPECT(status == 0 && out.find(": mission 3, screen") != std::string::npos && fs::exists(user / "scrn0001.tga"));
    if (status != 0) std::printf("%s: %s\n", src.string().c_str(), out.substr(out.size() > 2000 ? out.size() - 2000 : 0).c_str());
  }
  EXPECT(n >= 3);
}
#endif
