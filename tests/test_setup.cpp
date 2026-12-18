// MC1-303: the setup from the player's copy (src/frontend/sdl/setup.cpp; docs/game-files.md, "Setup"). The discs and
// copies here are synthetic; the program tests read the real ones in game/ and the reference zip where they are.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "frontend/sdl/compact.h"
#include "frontend/sdl/setup.h"
#include "mcgpak.h"
#include "own_home.h"
#include "rekit/disc_images.h"
#include "rekit/hash.h"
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
// The disc module as mcg's main registers it (rekit_core plus rekit_disc): these tests call find_source directly.
const bool kDiscImages = (rekit::register_disc_images(), true);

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

// MC1-431: the compact original (docs/compact.md). A tar whose first entry is the manifest installs as the disc does: a
// music file as FLAC comes back as the WAV (every byte), a packet file as its packets comes back as the packet file, each
// proved against the manifest's sum; a file whose sum is wrong, one the manifest does not list and a missing one each
// refuse the install and leave nothing.
namespace {
// 1,200 samples of 16-bit mono sound at 22,050 Hz, as `flac -8` made it
const uint8_t kTinyFlac[] = {
    0x66, 0x4c, 0x61, 0x43, 0x00, 0x00, 0x00, 0x22, 0x10, 0x00, 0x10, 0x00, 0x00, 0x05, 0xa3, 0x00,
    0x05, 0xa3, 0x05, 0x62, 0x20, 0xf0, 0x00, 0x00, 0x04, 0xb0, 0xe4, 0x1f, 0x84, 0x35, 0x0f, 0x2c,
    0x33, 0x7a, 0x73, 0x60, 0x42, 0x6e, 0xae, 0x8a, 0x7c, 0x5c, 0x03, 0x00, 0x00, 0x12, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xb0,
    0x84, 0x00, 0x00, 0x28, 0x20, 0x00, 0x00, 0x00, 0x72, 0x65, 0x66, 0x65, 0x72, 0x65, 0x6e, 0x63,
    0x65, 0x20, 0x6c, 0x69, 0x62, 0x46, 0x4c, 0x41, 0x43, 0x20, 0x31, 0x2e, 0x35, 0x2e, 0x30, 0x20,
    0x32, 0x30, 0x32, 0x35, 0x30, 0x32, 0x31, 0x31, 0x00, 0x00, 0x00, 0x00, 0xff, 0xf8, 0x76, 0x08,
    0x00, 0x04, 0xaf, 0x41, 0x14, 0x00, 0x00, 0x02, 0x61, 0x01, 0xe0, 0xe2, 0xe3, 0xe4, 0xe6, 0xe7,
    0xe9, 0x69, 0xeb, 0xeb, 0xed, 0xee, 0x6f, 0xef, 0x71, 0x71, 0x71, 0xf2, 0x73, 0x72, 0xf3, 0x73,
    0xf2, 0xf3, 0xf2, 0xf2, 0xf2, 0x71, 0xf1, 0xf0, 0x70, 0x6e, 0xee, 0xec, 0xec, 0xc0, 0x00, 0x00,
    0x01, 0x3e, 0x00, 0x00, 0x00, 0x19, 0x54, 0x73, 0xf2, 0xf2, 0xf1, 0xb1, 0x30, 0xb0, 0x90, 0x91,
    0x52, 0x52, 0xd3, 0x94, 0x14, 0xd5, 0x55, 0xd6, 0x97, 0x17, 0x18, 0x18, 0x58, 0x98, 0xd9, 0x19,
    0xd9, 0x59, 0xd9, 0xd9, 0xd9, 0xd9, 0xd9, 0x99, 0xd9, 0x40, 0x00, 0x00, 0x01, 0x5a, 0x00, 0x00,
    0x00, 0x0b, 0xcc, 0x2c, 0x2b, 0xcb, 0xab, 0x4b, 0x4a, 0xca, 0x8a, 0x49, 0xe9, 0xa9, 0x68, 0xe8,
    0x68, 0x88, 0x18, 0x58, 0xd8, 0xf9, 0x59, 0xd9, 0xfa, 0x7a, 0x7b, 0x1b, 0x1b, 0x5b, 0xdb, 0xdb,
    0xfc, 0x5c, 0x7c, 0x7c, 0x9c, 0xd0, 0x00, 0x00, 0x00, 0x60, 0x80, 0x00, 0x00, 0x05, 0x46, 0x7e,
    0x6e, 0x6e, 0x5e, 0x5e, 0x4e, 0x3e, 0x2e, 0x0d, 0xfd, 0xed, 0xbd, 0xad, 0x7d, 0x5d, 0x4d, 0x0c,
    0xec, 0xbc, 0xac, 0x5c, 0x4c, 0x1c, 0x14, 0x54, 0x54, 0x94, 0xd4, 0xd5, 0x25, 0x25, 0x75, 0x75,
    0xa5, 0xd0, 0x00, 0x00, 0x00, 0x5c, 0x80, 0x00, 0x00, 0x02, 0xcb, 0x13, 0x13, 0x23, 0x23, 0x3b,
    0x2b, 0x3b, 0x43, 0x33, 0x43, 0x33, 0x3b, 0x2b, 0x33, 0x1b, 0x1b, 0x0b, 0x02, 0xf2, 0xea, 0xca,
    0xca, 0xb2, 0xa2, 0x8a, 0x7a, 0x5a, 0x52, 0x3a, 0x2a, 0x02, 0x02, 0x1e, 0x3e, 0x3c, 0x00, 0x00,
    0x00, 0x11, 0xa0, 0x00, 0x00, 0x01, 0xad, 0x3f, 0x53, 0x53, 0x5f, 0x67, 0x73, 0x77, 0x7b, 0x87,
    0x8b, 0x8b, 0x93, 0x97, 0x97, 0x9b, 0x9b, 0x9b, 0x9b, 0x9b, 0x97, 0x97, 0x93, 0x8f, 0x87, 0x83,
    0x7b, 0x7b, 0x6f, 0x63, 0x63, 0x57, 0x47, 0x47, 0x3b, 0x2a, 0x00, 0x00, 0x00, 0x08, 0x50, 0x00,
    0x00, 0x00, 0xe6, 0x87, 0x80, 0x82, 0x88, 0x8e, 0x96, 0x96, 0x9e, 0xa4, 0xa8, 0xac, 0xb0, 0xb6,
    0xb8, 0xbe, 0xbe, 0xc4, 0xc6, 0xc6, 0xcc, 0xca, 0xce, 0xcc, 0xd0, 0xce, 0xce, 0xcc, 0xce, 0xcc,
    0xc8, 0xc8, 0xc4, 0xc2, 0xbe, 0xbc, 0x00, 0x00, 0x00, 0x0b, 0xb0, 0x00, 0x00, 0x00, 0x54, 0x57,
    0x56, 0x53, 0x51, 0x4e, 0x4b, 0x49, 0x47, 0x42, 0x42, 0x41, 0xc4, 0xc6, 0xca, 0xcb, 0xce, 0xd1,
    0xd4, 0xd4, 0xd9, 0xd9, 0xdc, 0xdd, 0xdf, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe5, 0xe7, 0xe5, 0xe7,
    0xe5, 0xe7, 0x80, 0x00, 0x00, 0x02, 0xf4, 0x00, 0x00, 0x00, 0x2a, 0x31, 0xf1, 0xf0, 0xf0, 0x6f,
    0x6e, 0xed, 0x6c, 0xeb, 0x6a, 0x69, 0x68, 0x66, 0x65, 0xe3, 0xe2, 0xe1, 0x60, 0x62, 0x21, 0xa4,
    0xa4, 0xa7, 0x27, 0xa9, 0xaa, 0x2b, 0x2d, 0x2d, 0x2f, 0x2f, 0x30, 0x31, 0x31, 0xb2, 0x80, 0x00,
    0x00, 0x02, 0xac, 0x00, 0x00, 0x00, 0x18, 0x59, 0x99, 0xd9, 0xd9, 0xd9, 0xd9, 0xd9, 0x99, 0x59,
    0x58, 0xd8, 0x98, 0x57, 0xd7, 0x56, 0xd6, 0x95, 0x95, 0x94, 0x94, 0x53, 0x52, 0x92, 0x11, 0xd0,
    0xd0, 0x30, 0x71, 0x32, 0x32, 0x73, 0x34, 0x34, 0x74, 0xf5, 0xe0, 0x00, 0x00, 0x00, 0xa3, 0x00,
    0x00, 0x00, 0x0b, 0xcb, 0x9b, 0xdb, 0xfc, 0x3c, 0x7c, 0x7c, 0x9c, 0xbc, 0xbc, 0xfc, 0xdc, 0xdc,
    0xdc, 0xbc, 0xdc, 0x9c, 0x7c, 0x5c, 0x3b, 0xfb, 0xfb, 0x7b, 0x7a, 0xfa, 0xda, 0xba, 0x19, 0xf9,
    0x99, 0x58, 0xf8, 0x98, 0x58, 0x28, 0x40, 0x00, 0x00, 0x00, 0xe3, 0x00, 0x00, 0x00, 0x04, 0x04,
    0xc4, 0xd5, 0x15, 0x25, 0x55, 0x75, 0xa5, 0xb5, 0xe5, 0xe6, 0x26, 0x16, 0x46, 0x46, 0x66, 0x56,
    0x86, 0x66, 0x86, 0x66, 0x86, 0x66, 0x66, 0x56, 0x46, 0x46, 0x16, 0x05, 0xf5, 0xd5, 0xa5, 0xa5,
    0x65, 0x45, 0x30, 0x00, 0x00, 0x00, 0x6b, 0x80, 0x00, 0x00, 0x02, 0x42, 0x52, 0x42, 0x22, 0x12,
    0x02, 0x16, 0x2e, 0x46, 0x56, 0x6e, 0x86, 0x8e, 0xae, 0xb6, 0xce, 0xde, 0xe6, 0xf7, 0x0f, 0x07,
    0x1f, 0x27, 0x27, 0x37, 0x2f, 0x37, 0x37, 0x37, 0x37, 0x37, 0x2f, 0x1f, 0x27, 0x0f, 0x0c, 0x00,
    0x00, 0x00, 0x16, 0x60, 0x00, 0x00, 0x01, 0x6d, 0x6f, 0x6b, 0x5f, 0x57, 0x53, 0x43, 0x3f, 0x2f,
    0x27, 0x1f, 0x0b, 0x0b, 0x09, 0x09, 0x1d, 0x25, 0x31, 0x39, 0x45, 0x4d, 0x55, 0x65, 0x65, 0x71,
    0x79, 0x7d, 0x85, 0x8d, 0x91, 0x91, 0x95, 0x9d, 0x9d, 0x9d, 0x9c, 0x00, 0x00, 0x00, 0x14, 0xa0,
    0x00, 0x00, 0x00, 0xc2, 0xcc, 0xcc, 0xca, 0xc8, 0xc4, 0xc4, 0xc0, 0xbc, 0xb8, 0xb6, 0xb0, 0xac,
    0xa8, 0xa4, 0x9c, 0x98, 0x94, 0x8c, 0x8c, 0x82, 0x83, 0x85, 0x8d, 0x91, 0x99, 0x99, 0xa3, 0xa7,
    0xa9, 0xaf, 0xb5, 0xb5, 0xbd, 0xbd, 0xc1, 0x00, 0x00, 0x00, 0x05, 0xc8, 0x00, 0x00, 0x00, 0x56,
    0x64, 0xe4, 0xe6, 0xe5, 0xe7, 0xe5, 0xe7, 0xe5, 0xe6, 0xe5, 0xe3, 0xe3, 0xe2, 0xe0, 0xde, 0xde,
    0xda, 0xda, 0xd7, 0xd5, 0xd2, 0xd0, 0xce, 0xca, 0xc9, 0xc6, 0xc3, 0xc0, 0xc2, 0x44, 0x48, 0x48,
    0x4d, 0x4f, 0x51, 0x00, 0x00, 0x00, 0x06, 0x58, 0x00, 0x00, 0x00, 0x28, 0x2c, 0x2d, 0xae, 0x2f,
    0x30, 0xb0, 0x31, 0xb2, 0x33, 0x32, 0x34, 0x33, 0x33, 0xb3, 0xb4, 0x33, 0x33, 0x33, 0x32, 0xb1,
    0xb1, 0xb0, 0xaf, 0xaf, 0x2e, 0x2c, 0xac, 0xaa, 0xa9, 0xa8, 0xa7, 0xa5, 0xa4, 0x23, 0xa2, 0x00,
    0x00, 0x00, 0x03, 0xc4, 0x00, 0x00, 0x00, 0x3c, 0x22, 0x63, 0x64, 0xe5, 0xe7, 0xe8, 0x6a, 0x6a,
    0x6c, 0xec, 0xee, 0x6e, 0xef, 0xf0, 0x71, 0xf1, 0x72, 0xf2, 0x73, 0x73, 0x73, 0x73, 0x73, 0x73,
    0x72, 0xf2, 0x72, 0x71, 0x71, 0x70, 0x6f, 0x6e, 0x6d, 0xec, 0xeb, 0x40, 0x00, 0x00, 0x01, 0x3e,
    0x00, 0x00, 0x00, 0x1a, 0x14, 0x33, 0x72, 0xb2, 0x31, 0x70, 0xb0, 0x10, 0x51, 0x91, 0xd2, 0x93,
    0x54, 0x14, 0x95, 0x15, 0x96, 0x96, 0x97, 0x57, 0xd8, 0x18, 0x98, 0xd8, 0xd9, 0xd9, 0x59, 0x99,
    0xda, 0x19, 0xd9, 0xd9, 0x99, 0x99, 0x99, 0x40, 0x00, 0x00, 0x01, 0x5e, 0x00, 0x00, 0x00, 0x0b,
    0xac, 0x2b, 0xcb, 0xcb, 0x6b, 0x4a, 0xea, 0xaa, 0x4a, 0x29, 0xc9, 0x49, 0x28, 0x88, 0xa8, 0x18,
    0x38, 0x98, 0xf9, 0x59, 0x99, 0xda, 0x5a, 0x9a, 0xbb, 0x3b, 0x5b, 0x7b, 0xfb, 0xfc, 0x3c, 0x5c,
    0x7c, 0xbc, 0x9c, 0xf0, 0x00, 0x00, 0x00, 0x5f, 0x80, 0x00, 0x00, 0x05, 0x36, 0x6e, 0x7e, 0x5e,
    0x5e, 0x4e, 0x4e, 0x2e, 0x1d, 0xfd, 0xed, 0xcd, 0xbd, 0x7d, 0x7d, 0x3d, 0x2c, 0xec, 0xdc, 0xac,
    0x6c, 0x5c, 0x2c, 0x14, 0x24, 0x74, 0x74, 0xb4, 0xe5, 0x05, 0x25, 0x55, 0x85, 0x95, 0xb5, 0xd0,
    0x00, 0x00, 0x00, 0x59, 0x80, 0x00, 0x00, 0x02, 0xd3, 0x13, 0x1b, 0x2b, 0x2b, 0x33, 0x3b, 0x3b,
    0x3b, 0x3b, 0x3b, 0x33, 0x3b, 0x2b, 0x23, 0x1b, 0x0b, 0x12, 0xea, 0xf2, 0xd2, 0xd2, 0xb2, 0xaa,
    0x8a, 0x8a, 0x62, 0x5a, 0x32, 0x32, 0x1a, 0x06, 0x0e, 0x36, 0x46, 0x4c, 0x00, 0x00, 0x00, 0x12,
    0x20, 0x00, 0x00, 0x01, 0xa9, 0x47, 0x57, 0x5f, 0x63, 0x6b, 0x77, 0x7b, 0x83, 0x8b, 0x87, 0x97,
    0x8f, 0x9b, 0x97, 0x9f, 0x9b, 0x9b, 0x97, 0x9b, 0x9b, 0x8f, 0x8f, 0x8b, 0x87, 0x7f, 0x77, 0x73,
    0x6b, 0x5f, 0x5b, 0x4f, 0x43, 0x3f, 0x33, 0x26, 0x00, 0x00, 0x00, 0x08, 0x10, 0x00, 0x00, 0x00,
    0xea, 0x80, 0x81, 0x86, 0x8e, 0x90, 0x9a, 0x9a, 0xa2, 0xa6, 0xac, 0xae, 0xb4, 0xb8, 0xbc, 0xbe,
    0xc2, 0xc4, 0xc8, 0xca, 0xca, 0xce, 0xcc, 0xce, 0xce, 0xd0, 0xcc, 0xce, 0xcc, 0xc8, 0xca, 0xc4,
    0xc4, 0xbe, 0xbe, 0xb8, 0x00, 0x00, 0x00, 0x0b, 0xd0, 0x00, 0x00, 0x00, 0x52, 0x56, 0x55, 0x50,
    0x50, 0x4c, 0x4a, 0x47, 0x43, 0x43, 0x41, 0xc2, 0xc5, 0xc9, 0xcb, 0xcd, 0xd0, 0xd3, 0xd4, 0xd8,
    0xd8, 0xdb, 0xde, 0xde, 0xe0, 0xe1, 0xe4, 0xe3, 0xe5, 0xe5, 0xe6, 0xe6, 0xe6, 0xe6, 0xe6, 0xe5,
    0x80, 0x00, 0x00, 0x02, 0xfc, 0x00, 0x00, 0x00, 0x2a, 0xb1, 0xf0, 0xf0, 0xef, 0x6e, 0xee, 0x6c,
    0xeb, 0xea, 0xe9, 0x68, 0xe6, 0xe5, 0xe4, 0xe2, 0xe2, 0x60, 0x61, 0x22, 0x23, 0xa4, 0xa6, 0xa7,
    0x28, 0xaa, 0x2b, 0x2c, 0xac, 0xae, 0xaf, 0x30, 0x30, 0xb1, 0xb2, 0x32, 0x00, 0x00, 0x00, 0x02,
    0x94, 0x00, 0x00, 0x00, 0x17, 0xda, 0x19, 0xd9, 0x9a, 0x19, 0xd9, 0x99, 0x59, 0x98, 0xd8, 0x98,
    0x97, 0xd7, 0x57, 0x56, 0x96, 0x15, 0x55, 0x14, 0x13, 0xd2, 0xd2, 0x91, 0x51, 0x50, 0x50, 0x70,
    0xf1, 0xf2, 0x33, 0x33, 0xb4, 0x74, 0xf5, 0x75, 0xe0, 0x00, 0x00, 0x00, 0xa9, 0x00, 0x00, 0x00,
    0x0b, 0xcb, 0xdb, 0xfc, 0x1c, 0x5c, 0x7c, 0xbc, 0x7c, 0xfc, 0xbc, 0xdc, 0xfc, 0xbc, 0xfc, 0x9c,
    0xbc, 0x9c, 0x5c, 0x3c, 0x3b, 0xbb, 0xdb, 0x5b, 0x1b, 0x1a, 0x9a, 0x3a, 0x39, 0x99, 0x79, 0x18,
    0x98, 0x78, 0x18, 0x48, 0xa0, 0x00, 0x00, 0x00, 0xe1, 0x00, 0x00, 0x00, 0x04, 0x34, 0xc5, 0x05,
    0x25, 0x45, 0x75, 0x95, 0xa5, 0xd5, 0xf5, 0xf6, 0x36, 0x26, 0x56, 0x46, 0x76, 0x66, 0x66, 0x96,
    0x66, 0x76, 0x76, 0x66, 0x56, 0x56, 0x46, 0x16, 0x16, 0x05, 0xc5, 0xd5, 0x85, 0x85, 0x65, 0x15,
    0x20, 0x00, 0x00, 0x00, 0x6c, 0x80, 0x00, 0x00, 0x02, 0x2a, 0x42, 0x32, 0x1a, 0x02, 0x06, 0x2e,
    0x3e, 0x4e, 0x6e, 0x76, 0x8e, 0xa6, 0xae, 0xce, 0xce, 0xee, 0xef, 0x07, 0x0f, 0x0f, 0x27, 0x27,
    0x2f, 0x37, 0x37, 0x2f, 0x3f, 0x37, 0x37, 0x27, 0x2f, 0x1f, 0x1f, 0x07, 0x04, 0x00, 0x00, 0x00,
    0x16, 0x20, 0x00, 0x00, 0x01, 0x75, 0x6f, 0x63, 0x57, 0x57, 0x47, 0x3f, 0x33, 0x2b, 0x23, 0x0f,
    0x0f, 0x01, 0x15, 0x0d, 0x25, 0x2d, 0x35, 0x41, 0x4d, 0x51, 0x61, 0x61, 0x71, 0x79, 0x79, 0x81,
    0x8d, 0x8d, 0x91, 0x99, 0x99, 0x99, 0x9d, 0xa1, 0x98, 0x00, 0x00, 0x00, 0x14, 0x60, 0x00, 0x00,
    0x00, 0xc0, 0xcc, 0xca, 0xca, 0xc6, 0xc2, 0xc2, 0xbc, 0xbc, 0xb6, 0xb0, 0xae, 0xaa, 0xa4, 0xa0,
    0x9a, 0x94, 0x90, 0x8a, 0x84, 0x82, 0x87, 0x8b, 0x8f, 0x95, 0x9b, 0x9f, 0xa5, 0xa9, 0xad, 0xb3,
    0xb7, 0xb9, 0xbb, 0xc3, 0xc3, 0x00, 0x00, 0x00, 0x05, 0xc8, 0x00, 0x00, 0x00, 0x55, 0x64, 0xe6,
    0xe4, 0xe7, 0xe7, 0xe5, 0xe6, 0xe6, 0xe4, 0xe5, 0xe3, 0xe2, 0xe0, 0xe0, 0x80, 0x00, 0x46,
};
std::string tinyWav() {
  std::string pcm;
  for (int i = 0; i < 1200; ++i) {
    const int s = int(8000 * std::sin(i * 0.07) + (i % 37) * 50);
    pcm += char(s & 255), pcm += char((s >> 8) & 255);
  }
  const auto le = [](uint32_t x, int n) {
    std::string o;
    for (int i = 0; i < n; ++i) o += char((x >> (8 * i)) & 255);
    return o;
  };
  return "RIFF" + le(uint32_t(36 + pcm.size()), 4) + "WAVEfmt " + le(16, 4) + le(1, 2) + le(1, 2) + le(22050, 4) + le(44100, 4) +
         le(2, 2) + le(16, 2) + "data" + le(uint32_t(pcm.size()), 4) + pcm;
}
std::string sha(const std::string& s) { return rekit::sha256_hex(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }
}  // namespace

TEST(setup_installs_the_compact_original_and_proves_every_file) {
  const fs::path d = scratch("setup_compact");
  // a packet file with packed packets, made by mcgpak from its packets (the folder the compact keeps)
  const fs::path packets = d / "packets";
  fs::create_directories(packets);
  std::string index = "mcgpak packetfile\nchecksum no\n";
  Files files;
  for (int i = 0; i < 6; ++i) {
    char name[16];
    std::snprintf(name, sizeof name, "%05d.bin", i);
    std::string bytes;
    for (int k = 0; k < 4000; ++k) bytes += char('a' + (k / (3 + i)) % 7);
    put(packets / name, bytes);
    files[std::string("data/tiles/GTILES90.PAK.packets/") + name] = bytes;
    index += std::string("packed ") + name + "\n";
  }
  put(packets / "mcgpak-index.txt", index);
  files["data/tiles/GTILES90.PAK.packets/mcgpak-index.txt"] = index;
  mcgpak::pack(packets, d / "gtiles90.pak");
  const std::string pak = read(d / "gtiles90.pak");
  EXPECT(pak.size() > 100 && pak.size() < 6 * 4000);  // the packets are packed
  const std::string wav = tinyWav();
  std::vector<std::pair<std::string, std::string>> plain;
  const auto need = [&](const std::string& path) { return discFiles().end() != std::find(discFiles().begin(), discFiles().end(), path); };
  (void)need;
  const std::string mcx = content("MCX.EXE");
  std::string manifest = std::string(sdlfe::compact::kFormat) + "\ngame\tmcg\t2.99.7.2601\nmade-by\ttest\n";
  const auto line = [&](const std::string& form, const std::string& body, const std::string& path, const std::string& stored) {
    manifest += "file\t" + form + "\t" + std::to_string(body.size()) + "\t" + sha(body) + "\t" + path + "\t" + stored + "\n";
  };
  std::vector<std::pair<std::string, std::string>> order;
  for (const char* f : {"MCX.EXE", "ART.FST", "MISSION.FST", "MISC.FST", "TERRAIN.FST", "SHAPES.FST", "system.cfg",
                        "data/art/ART.PAK", "data/sprites/SPRITES.PAK"}) {
    const std::string body = content(f);
    line("file", body, f, f);
    order.push_back({f, body});
  }
  line("flac", wav, "data/sound/MUSIC01.WAV", "data/sound/MUSIC01.flac");
  order.push_back({"data/sound/MUSIC01.flac", std::string(reinterpret_cast<const char*>(kTinyFlac), sizeof kTinyFlac)});
  line("packets", pak, "data/tiles/GTILES90.PAK", "data/tiles/GTILES90.PAK.packets");
  for (const auto& [name, bytes] : files) order.push_back({name, bytes});
  const auto build = [&](const std::string& text, const std::vector<std::pair<std::string, std::string>>& entries) {
    archive* a = archive_write_new();
    archive_write_set_format_by_name(a, "gnutar");
    std::vector<char> buf(8 << 20);
    size_t used = 0;
    archive_write_open_memory(a, buf.data(), buf.size(), &used);
    const auto add = [&](const std::string& path, const std::string& data) {
      archive_entry* e = archive_entry_new();
      archive_entry_set_pathname(e, path.c_str());
      archive_entry_set_size(e, la_int64_t(data.size()));
      archive_entry_set_filetype(e, AE_IFREG);
      archive_entry_set_perm(e, 0644);
      archive_write_header(a, e);
      archive_write_data(a, data.data(), data.size());
      archive_entry_free(e);
    };
    add(sdlfe::compact::kManifestName, text);
    for (const auto& [path, data] : entries) add(path, data);
    archive_write_close(a);
    archive_write_free(a);
    return std::string(buf.data(), used);
  };
  const auto run = [&](const char* name, const std::string& text, const std::vector<std::pair<std::string, std::string>>& entries) {
    put(d / name, build(text, entries));
    const rekit::Found f = rekit::find_source((d / name).string(), S::rules());
    EXPECT(f.game == "mcg" && f.kind != rekit::Found::kNothing && S::inPlace(f).empty());
    const fs::path out = d / (std::string(name) + ".out");
    S::Installed r = S::install(f, out.string());
    return std::pair{r, out};
  };
  const auto [good, goodOut] = run("good.tar", manifest, order);
  if (!good.ok) std::printf("  good.tar: %s\n", good.error.c_str());
  EXPECT(good.ok);
  EXPECT(read(goodOut / "data/sound/MUSIC01.WAV") == wav);
  EXPECT(read(goodOut / "data/tiles/GTILES90.PAK") == pak);
  EXPECT(read(goodOut / "MCX.EXE") == mcx && S::check(goodOut.string()).state == rekit::Status::kReady);
  EXPECT(!fs::exists(goodOut / "compact-packets"));
  for (const char* dir : {"data/terrain", "data/savegame/temp", "MPLAYNOW/MPLAYER"}) EXPECT(fs::is_directory(goodOut / dir));
  // a changed packet: the packed file's sum is not the manifest's
  auto changed = order;
  for (auto& [name, bytes] : changed)
    if (name == "data/tiles/GTILES90.PAK.packets/00002.bin") bytes[7] ^= 1;
  const auto [bad1, bad1Out] = run("packet.tar", manifest, changed);
  EXPECT(!bad1.ok && bad1.error.find("GTILES90.PAK") != std::string::npos && !fs::exists(bad1Out));
  // a changed music file (the FLAC decodes to other samples)
  changed = order;
  for (auto& [name, bytes] : changed)
    if (name == "data/sound/MUSIC01.flac") bytes[bytes.size() - 20] ^= 0x55;
  const auto [bad2, bad2Out] = run("music.tar", manifest, changed);
  EXPECT(!bad2.ok && !fs::exists(bad2Out));
  // a changed plain file
  changed = order;
  changed[1].second += "x";
  const auto [bad3, bad3Out] = run("plain.tar", manifest, changed);
  EXPECT(!bad3.ok && bad3.error.find("ART.FST") != std::string::npos && !fs::exists(bad3Out));
  // a file the manifest does not list, and a listed one that is missing
  changed = order;
  changed.push_back({"data/extra.bin", "x"});
  const auto [bad4, bad4Out] = run("extra.tar", manifest, changed);
  EXPECT(!bad4.ok && bad4.error.find("extra.bin") != std::string::npos && !fs::exists(bad4Out));
  changed = order;
  changed.erase(changed.begin() + 3);
  const auto [bad5, bad5Out] = run("missing.tar", manifest, changed);
  EXPECT(!bad5.ok && bad5.error.find("MISC.FST") != std::string::npos && !fs::exists(bad5Out));
}

// MC1-431: archive.org's disc image holds the program with 6 bytes of a no-CD patch (0x158f45: 75 xx E8 04 FE FF FF there
// is EB xx EB 0E 90 90 90): the setup takes it as the same 2.99.7.2601, and any other change to the program as no version.
TEST(setup_counts_the_image_of_archive_org_as_the_discs_version) {
  const fs::path exe = fs::path(MCG_GAME_DIR) / "install" / "MCX.EXE";
  if (!fs::exists(exe)) return;
  std::string bytes = read(exe);
  EXPECT(bytes.size() == 3607856);
  const fs::path d = scratch("setup_image_exe");
  const auto version = [&](const std::string& b) {
    put(d / "MCX.EXE", b);
    return S::check(d.string()).version;
  };
  const auto judged = [&](const std::string& b) {
    return S::rules().clues[0].judge(std::vector<uint8_t>(b.begin(), b.end())).version;
  };
  EXPECT(version(bytes) == "2.99.7.2601" && judged(bytes) == "2.99.7.2601");
  const uint8_t patch[6] = {0xEB, 0xEB, 0x0E, 0x90, 0x90, 0x90};
  const size_t at[6] = {1412933, 1412935, 1412936, 1412937, 1412938, 1412939};
  std::string image = bytes;
  for (int i = 0; i < 6; ++i) image[at[i]] = char(patch[i]);
  EXPECT(version(image) == "2.99.7.2601" && judged(image) == "2.99.7.2601");
  std::string other = image;
  other[at[0] + 20] ^= 1;
  EXPECT(version(other).empty() && judged(other).empty());
  EXPECT(judged("MZ" + std::string(0x40, 'x')).empty());
}

TEST(compact_manifest_is_read_strictly) {
  namespace C = sdlfe::compact;
  const std::string sum(64, 'a');
  const std::string head = std::string(C::kFormat) + "\ngame\tmcg\t2.99.7.2601\n";
  C::Manifest m;
  std::string why;
  EXPECT(C::parse(head + "file\tfile\t3\t" + sum + "\ta.bin\ta.bin\n", &m, &why) && m.files.size() == 1 && m.gameVersion == "2.99.7.2601");
  EXPECT(!C::parse("other 1\n" + head, &m, &why));
  EXPECT(!C::parse(head + "file\tfile\t3\t" + sum + "\t../a.bin\t../a.bin\n", &m, &why));
  EXPECT(!C::parse(head + "file\tfile\t3\t" + sum + "\t/a.bin\t/a.bin\n", &m, &why));
  EXPECT(!C::parse(head + "file\tzip\t3\t" + sum + "\ta.bin\ta.bin\n", &m, &why));
  EXPECT(!C::parse(head + "file\tfile\tx\t" + sum + "\ta.bin\ta.bin\n", &m, &why));
  EXPECT(!C::parse(head + "file\tfile\t3\tabc\ta.bin\ta.bin\n", &m, &why));
  EXPECT(!C::parse(head + "file\tfile\t3\t" + sum + "\ta.bin\ta.bin\nfile\tfile\t3\t" + sum + "\ta.bin\tb.bin\n", &m, &why));
  EXPECT(!C::parse(head + "unknown\tx\n", &m, &why));
  EXPECT(!C::parse(head, &m, &why));
  std::vector<uint8_t> out;
  EXPECT(!C::flacToWav(reinterpret_cast<const uint8_t*>("fLaC nonsense"), 13, &out, &why));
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
  const rekit_test::UserFolders folders(d / "home");
  EXPECT(folders.ok());
  if (!folders.ok()) {
    std::printf("%s\n", folders.why().c_str());
    return;
  }
  std::string env;
  for (const auto& [name, value] : folders.env()) env += name + "='" + value + "' ";
  int status = -1;
  const std::string out = runIn(d, env, "--status", status);
  EXPECT(status == 0 && out.find("\"state\": \"missing\"") != std::string::npos);
  EXPECT(out.find("MechCommander Gold Rebuild") != std::string::npos && out.find((d / "home").string()) != std::string::npos);
  // The helper made the folders themselves; the program made nothing in them: no file, no folder of its own.
  size_t made = 0;
  for (const auto& e : fs::recursive_directory_iterator(d / "home"))
    if (!e.is_directory() || e.path().filename() == "MechCommander Gold Rebuild") ++made;
  EXPECT(made == 0);
  if (made != 0) std::printf("%s\n", out.c_str());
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
