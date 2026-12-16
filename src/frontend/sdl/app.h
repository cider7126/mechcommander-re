#pragma once
#include <functional>
#include <string>

namespace sdlfe {

struct AppOptions {
  std::string gameDir;
  std::string writeDir;
  bool original = false;    // FIX (bug): docs/fixes.md (AppOptions::original).
  std::string commandLine;
  int frames = 0;
  int netPort = 0;          // FIX (A): docs/fixes.md (AppOptions::netPort): the network game port for tests, 0 the default
  std::string showGif;
  int screenshotFrame = 0;
  int screenshotEvery = 0;
  std::string mission;      // FIX (A): docs/fixes.md (AppOptions::mission).
  std::string script;       // FIX (A): docs/fixes.md (AppOptions::script).
  std::string resolution;   // UPGRADE (widescreen): docs/widescreen.md
  std::string desktop;      // UPGRADE (widescreen): docs/widescreen.md (the desktop's size, for the tests)
  std::string outputSize;   // UPGRADE (pixel filter): docs/pixel-filter.md (debug: WxH, the picture drawn on a surface that size)
  std::string pixelFilter;  // UPGRADE (pixel filter): docs/pixel-filter.md
  std::string fullColor;    // UPGRADE (full color): docs/full-color.md
  std::string sharpGround;  // UPGRADE (sharp ground): docs/sharp-terrain.md
  int frameRows = 0;        // UPGRADE (widescreen): docs/widescreen-missions.md
  std::function<void(int)> eachFrame;  // MC1-322: docs/setup-menu.md (for the tests)
  std::string videoDriver;  // UPGRADE (hardware cursor): docs/hardware-cursor.md (the driver the default follows, for the tests)
  bool logEvents = false;
  bool showWindow = false;
  bool sound = false;
  int sample = -1;
  int music = -1;
  std::string playMovie;
  bool movieInWindow = false;
  std::string showMap;
  bool mapGrid = false;
  bool mapUnits = false;
  bool mapZoomedOut = false;
};

int run_app(const AppOptions& options);
// DirectPlay3 over ENet for LinkUp's SessionManager (docs/multiplayer-port.md section 4).
void useNetDirectPlay(int port = 0);

}
