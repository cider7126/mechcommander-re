#include "frontend/sdl/setup.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <system_error>

#include "build_info.h"
#include "frontend/sdl/compact.h"
#include "frontend/sdl/launcher.h"
#include "rekit/archive.h"
#include "rekit/disc.h"
#include "rekit/files.h"
#include "rekit/hash.h"
#include "rekit/sdl/pickers.h"
#include "rekit/sdl/setup_serve.h"
#include "mcgpak.h"
#include "rekit/search.h"

namespace sdlfe::setup {
namespace fs = std::filesystem;
namespace {

constexpr const char* kTitle = "MechCommander Gold";
constexpr const char* kFolderKey = "mcg";
constexpr const char* kProgram = "MCX.EXE";
constexpr const char* kMcxSha256 = "5bf1fece0044874c9ec79dedafda889bf7e9f776ce54be66ea9dd386527044bb";
constexpr const char* kMcxSha256Image = "aa0695039dad430544b5653262ab5516a0f87117d7fbd65c43b477c7a3c4bafe";  // archive.org's MCGold.iso: 6 bytes differ at 0x158f45 (docs/game-files.md)
constexpr const char* kMcxVersion = "2.99.7.2601";
constexpr const char* kMarker = "mcg-install.txt";
constexpr const char* kRemembered = "setup.txt";

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool glob(const char* p, const char* s) {
  for (; *p; ++p, ++s) {
    if (*p == '*') {
      for (const char* t = s;; ++t) {
        if (glob(p + 1, t)) return true;
        if (!*t) return false;
      }
    }
    if (!*s || (*p != '?' && std::tolower(static_cast<unsigned char>(*p)) != std::tolower(static_cast<unsigned char>(*s))))
      return false;
  }
  return !*s;
}

// docs/game-files.md (Setup)
struct CopyRule {
  const char* from;
  std::vector<const char*> names;
  const char* to;
};
const std::vector<CopyRule>& copyRules() {
  static const std::vector<CopyRule> r = {
      {"", {"*.fst", "*.dll", "windows.fit", "FASA.url", "mplayer.url", "thezone.url", "mcx.exe", "mcxtract.exe",
            "mplaynow.*", "readme.txt", "hsbrmp.exe"}, ""},
      {"thezone", {"zonea502.exe"}, "TheZone"},
      {"data/art", {"art.pak"}, "data/art"},
      {"data/savegame", {"*.pkk", "*.mpk", "*.sol"}, "data/savegame"},
      {"data/movies", {"opvid*.smk", "mcxvid*.smk", "pilot*.smk", "opening.smk", "closing.smk", "logos1.smk"},
       "data/movies"},
      {"data/objects", {"object2.pak"}, "data/objects"},
      {"data/sound", {"*.wav", "*.pak"}, "data/sound"},
      {"data/sprites", {"larms.pak", "rarms.pak", "torsos.pak", "legs.pak", "larms90.pak", "rarms90.pak", "torsos90.pak",
                        "legs90.pak", "shapes90.pak", "shapes.pak", "sprites.pak", "feet.pak", "crater.pak",
                        "shadow.pak", "blip.pak", "cursors.pak"}, "data/sprites"},
      {"data/tiles", {"tiles.pak", "gtiles.pak", "tiles90.pak", "gtiles90.pak"}, "data/tiles"},
  };
  return r;
}

const char* const kMadeDirs[] = {"data/terrain", "data/savegame/temp", "MPLAYNOW/MPLAYER"};

// docs/game-files.md (Setup): tools/game/make_game_dir.py's SYSTEM_CFG and PREFS_CFG
const char* const kSystemCfg =
    "FITini\n\n[UseSound]\n\n[UseMusic]\n\n[ABL]\nul SymbolTableHeapSize = 1023999\nul StackHeapSize = 511999\n"
    "ul CodeHeapSize = 307199\nul RunTimeStackSize = 20479\nul MaxCodeBlockSize = 51199\nul MaxRegisteredModules = 200\n"
    "ul MaxStaticVariables = 1000\nl MaxWatchesPerModule = 20\nl MaxBreakPointsPermOdule = 20\nul DebuggerEnabled = 0\n"
    "ul IncludeDebugInfo = 0\n\n[systemHeap]\nul systemHeapSize=4095999\nul guiHeapSize=4095999\n"
    "ul soundHeapSize=1023999\nul logisticsHeapSize=16777215\n\n[systemPaths]\n\nst terrainPath = \"data\\terrain\\\"\n"
    "st palettePath = \"data\\palette\\\"\nst paletteName = \"palette\"\nst artPath = \"data\\art\\\"\n"
    "st fontPath = \"data\\fonts\\\"\nst savePath = \"data\\savegame\\\"\nst spritePath = \"data\\sprites\\\"\n"
    "st CDspritePath = \"D:\\data\\sprites\\\"\nst shapesPath = \"data\\sprites\\\"\nst soundPath = \"data\\sound\\\"\n"
    "st CDsoundPath = \"data\\sound\\\"\nst objectPath = \"data\\objects\\\"\nst cameraPath = \"data\\cameras\\\"\n"
    "st tilePath = \"data\\tiles\\\"\nst tile90Path = \"data\\tiles\\\"\nst missionPath = \"data\\missions\\\"\n"
    "st missionName = \"MechCmdr1\"\nst warriorPath = \"data\\missions\\warriors\\\"\n"
    "st profilePath = \"data\\missions\\profiles\\\"\nst interfacepath = \"data\\iface\\\"\n"
    "st CDmoviepath = \"D:\\data\\movies\\\"\nst moviepath = \"data\\movies\\\"\n\n[FastFiles]\nl NumFastFiles = 5\n\n"
    "st File0=\"art.fst\"\nst File1=\"mission.fst\"\nst File2=\"misc.fst\"\nst FIle3=\"terrain.fst\"\n"
    "st FIle4=\"shapes.fst\"\n\nFITend\n";
const char* const kPrefsCfg =
    "FITini\n\n[MechCommander]\nb PaletteCycle = T\nb DirectDraw = T\nb Use90Pixel = t\nb Force45Pixel = f\n\nFITend\n";

bool writeCrlf(const fs::path& path, const char* text) {
  std::string out;
  for (const char* c = text; *c; ++c) {
    if (*c == '\n') out += '\r';
    out += *c;
  }
  std::ofstream f(path, std::ios::binary);
  f << out;
  return bool(f);
}

// docs/game-files.md (Setup)
const char* const kNeeded[] = {"MCX.EXE",           "art.fst",          "mission.fst",          "misc.fst",
                               "terrain.fst",       "shapes.fst",       "data/art/art.pak",     "data/sprites/sprites.pak",
                               "data/tiles/gtiles90.pak", "system.cfg"};

rekit::Identity judgeProgram(const std::vector<uint8_t>& bytes) {
  rekit::Identity id;
  if (bytes.size() < 0x40 || bytes[0] != 'M' || bytes[1] != 'Z') return id.why = "not a Windows program", id;
  id.game = launcher::kId;
  const std::string sum = rekit::sha256_hex(bytes.data(), bytes.size());
  if (sum == kMcxSha256 || sum == kMcxSha256Image) id.version = kMcxVersion;
  return id;
}

bool discOnly(const std::string& folder) {
  for (const char* name : {"REZ.BIN", "AUTORUN.INF", "HIDDEN.TXT"})
    if (!rekit::any_case_path(folder, name).empty()) return true;
  return false;
}

std::string foundFolder(const rekit::Found& f) {
  return f.root.empty() ? f.path : (fs::path(f.path) / f.root).lexically_normal().string();
}

bool unattendedRun() {
  const char* driver = SDL_getenv("SDL_VIDEO_DRIVER");
  return driver && (!std::strcmp(driver, "offscreen") || !std::strcmp(driver, "dummy"));
}

std::string option(const std::vector<std::string>& args, const char* name) {
  for (size_t i = 0; i + 1 < args.size(); ++i)
    if (args[i] == name) return args[i + 1];
  return "";
}

std::string programDir() {
  const char* base = SDL_GetBasePath();
  return base ? base : "";
}

using Reader = std::function<int64_t(uint8_t*, size_t)>;
using Visit = std::function<std::string(const std::string& rel, int64_t size, const Reader& read)>;

std::string under(const std::string& path, const std::string& root) {
  if (root.empty()) return path;
  if (lower(path).compare(0, root.size(), lower(root)) != 0) return "";
  return path.substr(root.size());
}

std::string visitDisc(const std::string& path, const std::string& root, const Visit& visit) {
  rekit::Disc disc;
  std::string error;
  if (!disc.open(path, &error)) return "Could not read " + path + " (" + error + ").";
  for (const rekit::Disc::File& f : disc.files()) {
    const std::string rel = under(f.path, root);
    if (rel.empty()) continue;
    uint64_t at = 0;
    const Reader read = [&](uint8_t* buf, size_t n) -> int64_t {
      const size_t want = size_t(std::min<uint64_t>(n, f.size - at));
      if (want == 0) return 0;
      if (!disc.read(f, at, want, buf)) return -1;
      at += want;
      return int64_t(want);
    };
    if (std::string why = visit(rel, int64_t(f.size), read); !why.empty()) return why;
  }
  return "";
}

std::string visitFound(const rekit::Found& found, const Visit& visit) {
  std::error_code ec;
  if (found.steps.empty() && found.on_disk) {
    if (fs::is_directory(found.path, ec)) return visitDisc(foundFolder(found), "", visit);
    return visitDisc(found.path, found.root, visit);
  }
  if (!rekit::archives_supported()) return "This build cannot open archives: unpack it and pick the folder.";
  std::vector<std::unique_ptr<rekit::ArchiveReader>> chain;
  chain.push_back(std::make_unique<rekit::ArchiveReader>());
  if (!chain.back()->open_file(found.path)) return "Could not open " + found.path + " (" + chain.back()->error() + ").";
  rekit::ArchiveReader::Entry e;
  for (size_t i = 0; i < found.steps.size(); ++i) {
    const rekit::Step& s = found.steps[i];
    bool at = false;
    while (chain.back()->next(&e))
      if (e.path == s.entry) {
        at = true;
        break;
      }
    if (!at) return "Could not find " + s.entry + " again in " + found.path + ".";
    if (s.kind != rekit::Step::kArchive) {
      // docs/game-files.md (Setup)
      if (i + 1 != found.steps.size()) return "A disc image inside a disc image is not how the game came.";
      std::string why;
      const std::string temp = rekit::temp_folder(&why);
      if (temp.empty()) return "There is no temporary folder (" + why + ").";
      const fs::path dir = fs::path(temp) / ("rekit-mcg-disc-" + std::to_string(SDL_GetCurrentThreadID()));
      fs::remove_all(dir, ec);
      fs::create_directories(dir, ec);
      const fs::path image = dir / fs::path(s.entry).filename();
      uint64_t needed = 0, free = 0;
      if (e.size > 0 && !rekit::has_room(dir.string(), e.size, &needed, &free)) {
        fs::remove_all(dir, ec);
        return "There isn't room to unpack the disc image (" + std::to_string(needed >> 20) + " MB needed, " +
               std::to_string(free >> 20) + " MB free).";
      }
      {
        std::ofstream out(image, std::ios::binary);
        std::vector<uint8_t> buf(1 << 20);
        for (int64_t n; (n = chain.back()->read(buf.data(), buf.size())) != 0;) {
          if (n < 0 || !out.write(reinterpret_cast<const char*>(buf.data()), n)) {
            out.close();
            fs::remove_all(dir, ec);
            return n < 0 ? "That archive is damaged (" + chain.back()->error() + ")." : "Could not unpack the disc image.";
          }
        }
      }
      const std::string result = visitDisc(image.string(), found.root, visit);
      fs::remove_all(dir, ec);
      return result;
    }
    auto inner = std::make_unique<rekit::ArchiveReader>();
    if (!inner->open_stream(chain.back()->entry_stream())) return "Could not open " + s.entry + " (" + inner->error() + ").";
    chain.push_back(std::move(inner));
  }
  rekit::ArchiveReader& a = *chain.back();
  while (a.next(&e)) {
    if (e.dir || e.other) continue;
    const std::string rel = under(e.path, found.root);
    if (rel.empty()) continue;
    if (std::string why = visit(rel, e.size, [&a](uint8_t* buf, size_t n) { return a.read(buf, n); }); !why.empty())
      return why;
  }
  return a.error().empty() ? "" : "That archive is damaged (" + a.error() + ").";
}

// MC1-431: docs/compact.md. The archive's first entry is the compact's manifest.
bool peekCompact(const rekit::Found& found, compact::Manifest* manifest) {
  if (found.steps.empty() && found.on_disk) return false;
  bool isCompact = false;
  std::string text, why;
  int entries = 0;
  const std::string stop = "stop";
  visitFound(found, [&](const std::string& rel, int64_t size, const Reader& read) -> std::string {
    if (++entries > 1 || lower(rel) != compact::kManifestName || size < 0 || size > (4 << 20)) return stop;
    text.resize(size_t(size));
    size_t got = 0;
    while (got < text.size()) {
      const int64_t n = read(reinterpret_cast<uint8_t*>(&text[got]), text.size() - got);
      if (n <= 0) return stop;
      got += size_t(n);
    }
    isCompact = true;
    return stop;
  });
  return isCompact && compact::parse(text, manifest, &why);
}

// The compact's files made into the install (each proved against the sum the manifest holds for the finished file),
// the packet files packed again from their packets.
std::string installCompact(const rekit::Found& found, const compact::Manifest& m, const fs::path& tmp, Installed& r,
                           const std::function<bool(double, const std::string&)>& progress) {
  std::map<std::string, const compact::File*> stored, folders;
  int64_t whole = 0, total = 0;
  for (const compact::File& f : m.files) {
    (f.form == "packets" ? folders[f.stored + "/"] : stored[f.stored]) = &f;
    whole += f.size;
  }
  const fs::path work = tmp / "compact-packets";
  std::set<std::string> made, groups;
  std::error_code ec;
  std::vector<uint8_t> buf(1 << 16), whole_file, wav;
  const auto done = [&](const compact::File& f, const std::string& sum) -> std::string {
    if (sum != f.sha256) return "A file of the compact copy is not what it should be (" + f.path + "): nothing was changed.";
    made.insert(f.path);
    ++r.files;
    total += f.size;
    if (progress && !progress(whole > 0 ? std::min(1.0, double(total) / double(whole)) : 0.0, f.path)) {
      r.cancelled = true;
      return "Stopped. Nothing was copied.";
    }
    return "";
  };
  std::string why = visitFound(found, [&](const std::string& rel, int64_t size, const Reader& read) -> std::string {
    if (lower(rel) == compact::kManifestName) return "";
    const auto plain = stored.find(rel);
    if (plain != stored.end()) {
      const compact::File& f = *plain->second;
      const fs::path file = tmp / fs::path(f.path);
      fs::create_directories(file.parent_path(), ec);
      if (f.form == "flac") {
        whole_file.assign(size_t(std::max<int64_t>(size, 0)), 0);
        for (size_t got = 0; got < whole_file.size();) {
          const int64_t n = read(whole_file.data() + got, whole_file.size() - got);
          if (n <= 0) return "Could not read " + rel + " from " + found.path + ".";
          got += size_t(n);
        }
        std::string reason;
        if (!compact::flacToWav(whole_file.data(), whole_file.size(), &wav, &reason)) return reason + " (" + rel + ").";
        std::ofstream out(file, std::ios::binary);
        if (!out.write(reinterpret_cast<const char*>(wav.data()), std::streamsize(wav.size()))) return "Could not write " + file.string() + ".";
        out.close();
        return done(f, rekit::sha256_hex(wav.data(), wav.size()));
      }
      std::ofstream out(file, std::ios::binary);
      if (!out) return "Could not write " + file.string() + ".";
      rekit::Sha256 sum;
      for (int64_t n; (n = read(buf.data(), buf.size())) != 0;) {
        if (n < 0) return "Could not read " + rel + " from " + found.path + ".";
        out.write(reinterpret_cast<const char*>(buf.data()), n);
        sum.add(buf.data(), size_t(n));
      }
      if (!out) return "Could not write " + file.string() + ".";
      out.close();
      return done(f, sum.hex());
    }
    for (const auto& [prefix, f] : folders) {
      if (rel.compare(0, prefix.size(), prefix) != 0) continue;
      const std::string name = rel.substr(prefix.size());
      if (name.empty() || !rekit::is_safe_relative(name)) return "";
      const fs::path file = work / fs::path(f->path + ".d") / fs::path(name);
      fs::create_directories(file.parent_path(), ec);
      std::ofstream out(file, std::ios::binary);
      if (!out) return "Could not write " + file.string() + ".";
      for (int64_t n; (n = read(buf.data(), buf.size())) != 0;) {
        if (n < 0) return "Could not read " + rel + " from " + found.path + ".";
        out.write(reinterpret_cast<const char*>(buf.data()), n);
      }
      if (!out) return "Could not write " + file.string() + ".";
      groups.insert(f->path);
      return "";
    }
    return "The compact copy holds a file it does not list (" + rel + "): nothing was changed.";
  });
  if (why.empty()) {
    for (const compact::File& f : m.files) {
      if (f.form != "packets") continue;
      if (!groups.count(f.path)) return "The compact copy lacks the packets of " + f.path + ": nothing was changed.";
      const fs::path file = tmp / fs::path(f.path);
      fs::create_directories(file.parent_path(), ec);
      try {
        mcgpak::pack(work / fs::path(f.path + ".d"), file);
      } catch (const std::exception& e) {
        return std::string("The packets of ") + f.path + " could not be packed again (" + e.what() + ").";
      }
      if (why = done(f, rekit::sha256_path_hex(file)); !why.empty()) break;
    }
  }
  fs::remove_all(work, ec);
  if (!why.empty()) return why;
  for (const compact::File& f : m.files)
    if (!made.count(f.path)) return "The compact copy lacks " + f.path + ": nothing was changed.";
  return "";
}

}  // namespace

rekit::SourceRules rules() {
  rekit::SourceRules r;
  rekit::Clue install;
  install.kind = rekit::Clue::kInstall, install.path = "mcx.exe";
  install.judge = [](const std::vector<uint8_t>& b) {
    rekit::Identity id = judgeProgram(b);
    if (!id.game.empty()) id.rank = 2;
    return id;
  };
  rekit::Clue disc = install;
  disc.kind = rekit::Clue::kDisc;
  disc.judge = [](const std::vector<uint8_t>& b) {
    rekit::Identity id = judgeProgram(b);
    if (!id.game.empty()) id.rank = 1;
    return id;
  };
  r.clues = {install, disc};
  r.programs = {"mcx.exe"};
  return r;
}

rekit::SearchHints hints() {
  rekit::SearchHints h;
  h.registry = {{"FASA Interactive\\MechCommander Expansion", "Path"}};
  h.app_paths = {"mcx.exe"};
  h.installer_folders = {"MicroProse/MCX"};
  h.other_folders = {"Games/MechCommander Gold", "Games/MechCommander", "MCX", "MechCommander Gold"};
  // The reference zip and the disc image in it (docs/game-files.md): the search of Downloads, the Desktop and
  // Documents takes a file by this name or size alone.
  h.known_files = {{"Mech-Commander-Gold_Win_EN_ISO-Version.zip", 620806761}, {"Mechcom_gold.nrg", 664758428}};
  return h;
}

std::string installPath(const std::string& discPath) {
  const size_t start = discPath.find_first_not_of('/');
  const std::string path = start == std::string::npos ? "" : discPath.substr(start);
  const size_t slash = path.rfind('/');
  const std::string dir = slash == std::string::npos ? "" : lower(path.substr(0, slash));
  const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  if (name.empty()) return "";
  if (lower(path).compare(0, 9, "mplaynow/") == 0) return "MPLAYNOW/" + path.substr(9);
  for (const CopyRule& rule : copyRules()) {
    if (dir != rule.from) continue;
    for (const char* pattern : rule.names)
      if (glob(pattern, name.c_str())) return *rule.to ? std::string(rule.to) + "/" + name : name;
  }
  return "";
}

Check check(const std::string& dir) {
  Check c;
  if (dir.empty()) return c;
  int present = 0;
  for (const char* rel : kNeeded) {
    if (rekit::any_case_path(dir, rel).empty())
      c.missing.push_back(rel);
    else
      ++present;
  }
  if (present == 0 || rekit::any_case_path(dir, kProgram).empty()) {
    c.missing.clear();
    if (present == 0) return c;
    c.state = rekit::Status::kIncomplete, c.missing = {"the program MCX.EXE"};
    return c;
  }
  c.state = c.missing.empty() ? rekit::Status::kReady : rekit::Status::kIncomplete;
  const std::string sum = rekit::sha256_path_hex(fs::path(rekit::any_case_path(dir, kProgram)));
  if (sum == kMcxSha256 || sum == kMcxSha256Image) c.version = kMcxVersion;
  return c;
}

std::string inPlace(const rekit::Found& found) {
  if (found.kind != rekit::Found::kInstall || !found.on_disk || !found.steps.empty()) return "";
  const std::string folder = foundFolder(found);
  std::error_code ec;
  if (!fs::is_directory(folder, ec) || discOnly(folder)) return "";
  return folder;
}

Installed install(const rekit::Found& found, const std::string& out,
                  const std::function<bool(double, const std::string&)>& progress) {
  Installed r;
  const auto fail = [&r](const std::string& why) {
    r.error = why;
    return r;
  };
  if (found.kind == rekit::Found::kNothing || found.game != launcher::kId)
    return fail(std::string("That is not ") + kTitle + ": nothing was copied.");
  if (out.empty()) return fail("There is no folder to copy the game into.");
  std::error_code ec;
  const fs::path dest(out);
  if (fs::exists(dest, ec) && !inPlace(found).empty() && fs::equivalent(inPlace(found), dest, ec))
    return r.ok = true, r.dir = dest.string(), r;
  if (!fs::exists(dest, ec)) fs::create_directories(dest.parent_path(), ec);
  const fs::path tmp(rekit::stage_folder(out));
  const bool inside = tmp != fs::path(out + ".new");
  if (fs::exists(tmp / kMarker, ec)) fs::remove_all(tmp, ec);
  if (!inside && fs::exists(tmp, ec) && !(fs::is_directory(tmp, ec) && fs::is_empty(tmp, ec)))
    return fail("The folder " + tmp.string() + " is in the way, and nothing in it was touched. Move it somewhere else, "
                "or delete it if you don't need it, then set the game up again.");
  fs::create_directories(tmp, ec);
  if (ec) return fail("Could not make " + tmp.string() + ": " + ec.message() + ".");
  {
    std::ofstream mark(tmp / kMarker);
    mark << "Set up from " << found.path << " by the setup (it was left as it was).\n";
    if (!mark) return fail("Could not write in " + tmp.string() + ".");
  }
  const bool copyAll = found.kind == rekit::Found::kInstall && found.on_disk && found.steps.empty() &&
                       fs::is_directory(foundFolder(found), ec) && !discOnly(foundFolder(found));
  uint64_t total = 0;
  int64_t whole = 0;
  if (!found.steps.empty()) {
    whole = int64_t(fs::file_size(found.path, ec));
  } else if (found.on_disk) {
    rekit::Disc listing;
    std::string error;
    const bool folder = fs::is_directory(found.path, ec);
    if (listing.open(folder ? foundFolder(found) : found.path, &error))
      for (const rekit::Disc::File& f : listing.files()) {
        const std::string rel = folder ? f.path : under(f.path, found.root);
        if (!rel.empty() && !(copyAll ? rel : installPath(rel)).empty()) whole += int64_t(f.size);
      }
  }
  std::vector<uint8_t> buf(1 << 16);
  compact::Manifest manifest;
  const bool isCompact = peekCompact(found, &manifest);  // MC1-431: docs/compact.md
  const std::string why = isCompact ? installCompact(found, manifest, tmp, r, progress)
                                    : visitFound(found, [&](const std::string& rel, int64_t, const Reader& read) -> std::string {
    const std::string to = copyAll ? rel : installPath(rel);
    if (to.empty() || lower(fs::path(to).filename().string()) == kMarker) return "";
    if (!rekit::is_safe_relative(to)) return "";
    const fs::path file = tmp / fs::path(to);
    fs::create_directories(file.parent_path(), ec);
    std::ofstream f(file, std::ios::binary);
    if (!f) return "Could not write " + file.string() + ".";
    for (int64_t n; (n = read(buf.data(), buf.size())) != 0;) {
      if (n < 0) return "Could not read " + rel + " from " + found.path + ".";
      f.write(reinterpret_cast<const char*>(buf.data()), n);
      total += uint64_t(n);
    }
    if (!f) return "Could not write " + file.string() + ".";
    ++r.files;
    if (progress && !progress(whole > 0 ? std::min(1.0, double(total) / double(whole)) : 0.0, to)) {
      r.cancelled = true;
      return "Stopped. Nothing was copied.";
    }
    return "";
  });
  if (!why.empty()) {
    fs::remove_all(tmp, ec);
    return fail(why);
  }
  if (isCompact) {
    for (const char* d : kMadeDirs) fs::create_directories(tmp / d, ec);
  } else if (!copyAll) {
    for (const char* d : kMadeDirs) fs::create_directories(tmp / d, ec);
    if (!writeCrlf(tmp / "system.cfg", kSystemCfg) || !writeCrlf(tmp / "prefs.cfg", kPrefsCfg)) {
      fs::remove_all(tmp, ec);
      return fail("Could not write the game's settings in " + tmp.string() + ".");
    }
  }
  const Check c = check(tmp.string());
  if (c.state != rekit::Status::kReady) {
    fs::remove_all(tmp, ec);
    std::string what;
    for (const std::string& m : c.missing) what += (what.empty() ? "" : ", ") + m;
    return fail(std::string("That copy of ") + kTitle + " lacks " + what + ": nothing was changed.");
  }
  if (!(inside ? rekit::put_in_folder(tmp.string(), dest.string(), kMarker, ec)
               : rekit::swap_in_folder(tmp.string(), dest.string(), kMarker, ec))) {
    const std::string because = ec.message();
    fs::remove_all(tmp, ec);
    return fail("Could not put the game in " + dest.string() + " (" + because + "): nothing was changed.");
  }
  fs::remove_all(tmp, ec);
  r.ok = true, r.dir = dest.string();
  return r;
}

std::string userFolder(const std::vector<std::string>& args) {
  const std::string given = option(args, "--write-dir");
  if (!given.empty()) return given;
  const auto env = [](const char* name) -> std::string {
    const char* v = SDL_getenv(name);
    return v != nullptr ? v : "";
  };
  std::string base;
#if defined(_WIN32)
  base = env("APPDATA");
#elif defined(__APPLE__)
  if (!env("HOME").empty()) base = env("HOME") + "/Library/Application Support";
#else
  base = env("XDG_DATA_HOME");
  if (base.empty() && !env("HOME").empty()) base = env("HOME") + "/.local/share";
#endif
  if (base.empty()) return "";
  return (fs::path(base) / mcg::program_name()).string() + char(fs::path::preferred_separator);
}

std::string defaultInstall(const std::string& user) {
  return user.empty() ? "" : (fs::path(user) / "install").string();
}

std::string remembered(const std::string& user) {
  if (user.empty()) return "";
  std::ifstream in(fs::path(user) / kRemembered);
  std::string line;
  std::getline(in, line);
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
  return line;
}

bool remember(const std::string& user, const std::string& dir) {
  if (user.empty()) return false;
  std::error_code ec;
  fs::create_directories(user, ec);
  std::ofstream out(fs::path(user) / kRemembered, std::ios::trunc);
  out << dir << '\n';
  return bool(out);
}

rekit::sdl::Game kitGame() {
  rekit::sdl::Game g;
  g.id = launcher::kId, g.title = kTitle, g.folder_key = kFolderKey, g.folder_name = launcher::kFolderName;
  g.program = kProgram;
  g.rules = rules(), g.hints = hints();
  g.version = mcg::version();
  g.find_show = "the disc, its image (.nrg, .iso, or a .zip holding one) or the folder where it is installed";
  g.describe = [](const rekit::Found& f) {
    const std::string which = f.version.empty() ? "" : " (version " + f.version + ")";
    if (!inPlace(f).empty()) return std::string("An installed copy of ") + kTitle + which + ".";
    return std::string("The ") + kTitle + " disc" + which + ".";
  };
  g.asks_first = [](const rekit::Found& f) { return f.version.empty(); };
  g.in_place = [](const rekit::Found& f) { return inPlace(f); };
  g.install = [](const rekit::Found& f, const std::string& out, const std::string&, const rekit::sdl::ProgressFn& progress) {
    const Installed r = install(f, out, [&](double at, const std::string& file) {
      rekit::sdl::Progress p;
      p.stage = "Copying the game files", p.fraction = at, p.message = file;
      return !progress || progress(p);
    });
    rekit::sdl::InstallResult o;
    o.ok = r.ok, o.cancelled = r.cancelled, o.install_dir = r.dir;
    o.summary = r.ok          ? std::string(kTitle) + " is set up: " + std::to_string(r.files) + " files copied into " + r.dir + "."
                : r.cancelled ? "Stopped. Nothing was changed."
                              : r.error;
    return o;
  };
  return g;
}

rekit::sdl::Theme theme() {
  rekit::sdl::Theme t;
  t.header = "MECHCOMMANDER GOLD";
  std::error_code ec;
  const std::filesystem::path badge = std::filesystem::path(programDir()) / "data" / "setup" / "badge.png";
  if (std::filesystem::is_regular_file(badge, ec)) t.badge = badge.string();
  return t;
}

namespace {

rekit::sdl::SetupOptions options(const std::string& user, bool hidden) {
  rekit::sdl::SetupOptions o;
  o.hidden = hidden, o.user_folder = user, o.default_out = defaultInstall(user), o.program_dir = programDir();
  return o;
}

}  // namespace

bool serves(const std::vector<std::string>& args) {
  return std::find(args.begin(), args.end(), "--setup") != args.end();
}

int answer(const std::vector<std::string>& args) {
  rekit::sdl::unattended() = [] { return unattendedRun(); };
  const auto at = std::find(args.begin(), args.end(), "--setup");
  const std::vector<std::string> rest(at + 1, args.end());
  const std::string user = userFolder(args);
  if (user.empty()) {
    std::fprintf(stderr, "setup: there is no folder for the player's files\n");
    return rekit::kSetupFailed;
  }
  rekit::sdl::SetupResult r;
  if (rekit::sdl::serves_setup(rest))
    r = rekit::sdl::serve_setup(kitGame(), options(user, true), rest);
  else
    r = rekit::sdl::run_setup(kitGame(), theme(), options(user, unattendedRun()));
  if (r.exit == rekit::kSetupReady && !r.install_dir.empty() && !remember(user, r.install_dir))
    std::fprintf(stderr, "setup: couldn't save the game's folder in %s\n", user.c_str());
  if (r.exit == rekit::kSetupFailed && !r.error.empty()) std::fprintf(stderr, "setup: %s\n", r.error.c_str());
  return r.exit;
}

int resolve(const std::vector<std::string>& args, std::string* gameDir) {
  rekit::sdl::unattended() = [] { return unattendedRun(); };
  const std::string user = userFolder(args);
  std::error_code ec;
  const std::string here = fs::current_path(ec).string();
  for (const std::string& dir : {remembered(user), here, programDir()}) {
    if (!dir.empty() && check(dir).state == rekit::Status::kReady) {
      *gameDir = dir;
      return -1;
    }
  }
  if (user.empty()) {
    std::fprintf(stderr, "mcg: no game files, and no folder for the player's files to set them up in\n");
    return rekit::kSetupFailed;
  }
  const bool checked = SDL_getenv("REKIT_SETUP_FRAMES") != nullptr;
  if (unattendedRun() && !checked) {
    std::fprintf(stderr, "mcg: no copy of %s is set up, and no player is at this run (mcg --game DIR, or mcg --setup)\n",
                 kTitle);
    return rekit::kSetupCancelled;
  }
  const rekit::sdl::SetupResult r = rekit::sdl::run_setup(kitGame(), theme(), options(user, unattendedRun()));
  if (r.exit != rekit::kSetupReady || r.install_dir.empty()) {
    if (r.exit == rekit::kSetupFailed && !r.error.empty()) std::fprintf(stderr, "setup: %s\n", r.error.c_str());
    return r.exit;
  }
  if (!remember(user, r.install_dir)) std::fprintf(stderr, "setup: couldn't save the game's folder in %s\n", user.c_str());
  *gameDir = r.install_dir;
  return -1;
}

}  // namespace sdlfe::setup
