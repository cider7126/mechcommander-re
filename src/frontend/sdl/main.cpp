#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "build_info.h"
#include "frontend/sdl/app.h"
#include "frontend/sdl/launcher.h"
#include "frontend/sdl/setup.h"
#include "rekit/disc_images.h"
#include "rekit/family.h"
#include "upgrades/filter/filter.h"
#include "upgrades/sharp/sharp.h"
#include "upgrades/widescreen/widescreen.h"
#include "network/transport.h"

namespace {

void usage() {
  std::printf(
      "%s %s\n"
      "\n"
      "  mcg [options] [game options]\n"
      "\n"
      "  --game DIR             the game's install folder (default: the one the setup set up, else the current\n"
      "                         folder; with none, the setup opens to find your disc, its image or your copy)\n"
      "  --setup                open the setup (exit 0 ready, 1 cancelled, 2 failed); --setup --describe, --search,\n"
      "                         --look PICK, --install PICK [--folder DIR]: the setup without a window, for a launcher\n"
      "  --write-dir DIR        where the game writes its files (default: this program's user folder)\n"
      "  --original             the game's own bugs left as they were (the settings file's bugfixes = 0)\n"
      "  --resolution WxH|off   show the game at W x H, sharply scaled (an upgrade, on by default at the display's\n"
      "                         shape), or off for the original 640x480; saved in the settings file (mcg.cfg in the\n"
      "                         write folder)\n"
      "  --pixel-filter NAME    smooth the game's pixels when enlarging (an upgrade): scale4x (the default), scale3x,\n"
      "                         scale2x, or none (the original look); saved in the settings file (mcg.cfg in the write folder)\n"
      "  --full-color on|off    blend explosions, smoke, glows, shadows and status bars in full color (an upgrade, on\n"
      "                         by default; off is the original look); saved in the settings file (mcg.cfg in the write folder)\n"
      "  --sharp-ground on|off  zoomed out, the battlefield drawn from the full-size art at twice the size (an upgrade,\n"
      "                         a prototype); saved in the settings file\n"
      "  --output-size WxH      draw the picture on a surface that size, not a window, for shots (debug)\n"
      "  --host                 host network games on the default port\n"
      "  --join HOST[:PORT]     the address the multiplayer connect screen joins when it is given none\n"
      "  --net-port N           network games on port N (the search on N + 1) instead of 27940 and 27941 (tests)\n"
      "  --frames N             quit by itself after N steps of 1/30 s (tests)\n"
      "  --script FILE          the real start, driven by FILE: lines 'FRAME click X Y', 'FRAME drag X1 Y1 X2 Y2', 'FRAME rclick X Y',\n"
      "                         'FRAME key VK', 'FRAME state', 'FRAME wait WHAT N' (mission, screen, games or players),\n"
      "                         'FRAME shot', 'FRAME win N' (the mission's result N), 'FRAME quit' (debug)\n"
      "  --frame-rows N         with the upgrade on: a frame N rows high (480 to 2160) at the output's shape (prototype)\n"
      "  --mission NAME         start straight in the mission NAME (mis0101), as logistics' launch does (debug)\n"
      "  --screenshot-every N   with --mission: a screenshot every N steps (debug)\n"
      "  --show-gif NAME        show the game's GIF picture NAME with its colors (debug)\n"
      "  --screenshot-frame N   take a screenshot at step N, into the write folder (debug)\n"
      "  --log-events           write each event the game would get to events.log in the write folder (debug)\n"
      "  --show-window          show a framed window with text in each of the game's fonts (debug)\n"
      "  --sound                start the game's sound (sound.snd) (debug)\n"
      "  --play-sample N        with --sound: play sound effect N at the first frame (debug)\n"
      "  --play-music N         with --sound: play music tune N, looped (debug)\n"
      "  --play-movie NAME      play this movie (data\\movies\\opvid1.smk) at the first frame, as the game\n"
      "                         plays its opening: the screen shows it alone; Escape ends it (debug)\n"
      "  --movie-in-window      with --play-movie: in a window over the screen, its colors the screen's (debug)\n"
      "  --show-map NAME        show the map NAME (m0101) with no units; the cursor at an edge scrolls (debug)\n"
      "  --map-grid             with --show-map: the debug grid over it (debug)\n"
      "  --map-zoomed-out       with --show-map: at half size (debug)\n"
      "  --map-units            with --show-map: units of each kind on it, animated (debug)\n"
      "  --version              print the version and quit\n"
      "  --status               print the launcher contract's JSON (the game files, the version) and quit\n"
      "  --update --to TAG      update this copy to the release TAG, as the launcher asks (no window)\n"
      "  --help                 this text\n"
      "\n"
      "  Anything else goes to the game as its own command line: -mission N, + N, -network ADDRESS, -load FILE.\n",
      mcg::program_name(), mcg::version());
}

int number(int argc, char** argv, int& i, int min) {
  if (i + 1 >= argc) return -1;
  char* end = nullptr;
  const long v = std::strtol(argv[++i], &end, 10);
  if (!end || *end || v < min || v > 1000000) return -1;
  return int(v);
}

}

int main(int argc, char** argv) {
  rekit::use_family(rekit::kBattleTechFamily);  // BT-86: before the launcher's and setup's answers (rekit/family.h)
  rekit::register_disc_images();                // rekit_core plus rekit_disc (rekit/disc_images.h)
  {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (sdlfe::launcher::serves(args)) return sdlfe::launcher::answer(args);
    if (sdlfe::setup::serves(args)) return sdlfe::setup::answer(args);
  }
  sdlfe::AppOptions options;
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    if (std::strcmp(a, "--version") == 0) {
      std::printf("%s %s (build %d)\n", mcg::program_name(), mcg::version(), mcg::build_number());
      return 0;
    }
    if (std::strcmp(a, "--help") == 0 || std::strcmp(a, "-h") == 0) {
      usage();
      return 0;
    }
    if (std::strcmp(a, "--original") == 0) {
      options.original = true;
      continue;
    }
    if (std::strcmp(a, "--log-events") == 0) {
      options.logEvents = true;
      continue;
    }
    if (std::strcmp(a, "--show-window") == 0) {
      options.showWindow = true;
      continue;
    }
    if (std::strcmp(a, "--sound") == 0) {
      options.sound = true;
      continue;
    }
    if (std::strcmp(a, "--play-sample") == 0 || std::strcmp(a, "--play-music") == 0) {
      const int v = number(argc, argv, i, 0);
      if (v < 0) {
        std::fprintf(stderr, "mcg: %s takes a number (mcg --help)\n", a);
        return 2;
      }
      (a[7] == 's' ? options.sample : options.music) = v;
      continue;
    }
    if (std::strcmp(a, "--map-units") == 0) {
      options.mapUnits = true;
      continue;
    }
    if (std::strcmp(a, "--map-grid") == 0 || std::strcmp(a, "--map-zoomed-out") == 0) {
      (a[6] == 'g' ? options.mapGrid : options.mapZoomedOut) = true;
      continue;
    }
    if (std::strcmp(a, "--show-map") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "mcg: %s takes a name (mcg --help)\n", a);
        return 2;
      }
      options.showMap = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--movie-in-window") == 0) {
      options.movieInWindow = true;
      continue;
    }
    const bool named = std::strcmp(a, "--game") == 0 || std::strcmp(a, "--write-dir") == 0 ||
                       std::strcmp(a, "--show-gif") == 0 || std::strcmp(a, "--play-movie") == 0;
    if (named) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "mcg: %s takes a name (mcg --help)\n", a);
        return 2;
      }
      (a[2] == 'g'   ? options.gameDir
       : a[2] == 'w' ? options.writeDir
       : a[2] == 's' ? options.showGif
                     : options.playMovie) = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--script") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "mcg: --script takes a file name (mcg --help)\n");
        return 2;
      }
      options.script = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--resolution") == 0) {
      upgrades::widescreen::Settings s;
      if (i + 1 >= argc || !upgrades::widescreen::parse(argv[i + 1], s)) {
        std::fprintf(stderr, "mcg: --resolution takes WxH, from 640x480 to 5120x2160, or off (mcg --help)\n");
        return 2;
      }
      options.resolution = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--output-size") == 0) {  // UPGRADE (pixel filter): docs/pixel-filter.md
      int w = 0, h = 0;
      if (i + 1 >= argc || std::sscanf(argv[i + 1], "%dx%d", &w, &h) != 2 || w < 64 || h < 64 || w > 8192 || h > 8192) {
        std::fprintf(stderr, "mcg: --output-size takes WxH (mcg --help)\n");
        return 2;
      }
      options.outputSize = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--pixel-filter") == 0) {  // UPGRADE (pixel filter): docs/pixel-filter.md
      upgrades::filter::Kind k;
      if (i + 1 >= argc || !upgrades::filter::parse(argv[i + 1], &k)) {
        std::fprintf(stderr, "mcg: --pixel-filter takes none, scale2x, scale3x or scale4x (mcg --help)\n");
        return 2;
      }
      options.pixelFilter = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--full-color") == 0) {  // UPGRADE (full color): docs/full-color.md
      if (i + 1 >= argc || (std::strcmp(argv[i + 1], "on") != 0 && std::strcmp(argv[i + 1], "off") != 0)) {
        std::fprintf(stderr, "mcg: --full-color takes on or off (mcg --help)\n");
        return 2;
      }
      options.fullColor = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--sharp-ground") == 0) {  // UPGRADE (sharp ground): docs/sharp-terrain.md
      bool on;
      if (i + 1 >= argc || !upgrades::sharp::parse(argv[i + 1], &on)) {
        std::fprintf(stderr, "mcg: --sharp-ground takes on or off (mcg --help)\n");
        return 2;
      }
      options.sharpGround = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--frame-rows") == 0) {
      const int v = number(argc, argv, i, 480);
      if (v < 480 || v > 2160) {
        std::fprintf(stderr, "mcg: --frame-rows takes 480 to 2160 (mcg --help)\n");
        return 2;
      }
      options.frameRows = v;
      continue;
    }
    if (std::strcmp(a, "--mission") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "mcg: --mission takes a mission name (mis0101) (mcg --help)\n");
        return 2;
      }
      options.mission = argv[++i];
      continue;
    }
    if (std::strcmp(a, "--screenshot-every") == 0) {
      const int v = number(argc, argv, i, 1);
      if (v < 0) {
        std::fprintf(stderr, "mcg: %s takes a number above 0 (mcg --help)\n", a);
        return 2;
      }
      options.screenshotEvery = v;
      continue;
    }
    if (std::strcmp(a, "--net-port") == 0) {
      const int v = number(argc, argv, i, 1);
      if (v < 1 || v > 65534) {
        std::fprintf(stderr, "mcg: --net-port takes a port from 1 to 65534 (mcg --help)\n");
        return 2;
      }
      options.netPort = v;
      continue;
    }
    if (std::strcmp(a, "--frames") == 0 || std::strcmp(a, "--screenshot-frame") == 0) {
      const int v = number(argc, argv, i, 1);
      if (v < 0) {
        std::fprintf(stderr, "mcg: %s takes a number above 0 (mcg --help)\n", a);
        return 2;
      }
      (a[2] == 'f' ? options.frames : options.screenshotFrame) = v;
      continue;
    }
    int next = i;
    std::string netError;
    if (net::parseNetStart(argc, argv, &next, &net::netStartOption, &netError)) {
      if (!netError.empty()) {
        std::fprintf(stderr, "mcg: %s (mcg --help)\n", netError.c_str());
        return 2;
      }
      i = next - 1;
      continue;
    }
    if (std::strncmp(a, "--", 2) == 0) {
      std::fprintf(stderr, "mcg: unknown option %s (mcg --help)\n", a);
      return 2;
    }
    if (!options.commandLine.empty()) options.commandLine += ' ';
    options.commandLine += a;
  }
  if (options.gameDir.empty()) {
    const int exit = sdlfe::setup::resolve(std::vector<std::string>(argv + 1, argv + argc), &options.gameDir);
    if (exit >= 0) return exit;
  }
  return sdlfe::run_app(options);
}
