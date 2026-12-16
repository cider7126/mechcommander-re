#include <cstdio>
#include <cstring>

#include "Lib/File.h"
#include "Lib/aError.h"
#include "Vfx/sprites.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "upgrades/fullcolor/fullcolor.h"

// MCX.EXE 2.99.7.2601 @ 0x007f09d0 ?AlphaTable@@3PADA (AlphaTable)
uint8_t AlphaTable[ALPHA_COLORS * 256];
// MCX.EXE 2.99.7.2601 @ 0x008021d0 ?SpecialColor@@3PADA (SpecialColor)
uint8_t SpecialColor[ALPHA_COLORS];

namespace {
struct AlphaEntry {
  float r, g, b, source, destination;
};
}

// MCX.EXE 2.99.7.2601 @ 0x006b51b0 ?InitAlphaLookup@@YAXPAUVFX_RGB@@@Z (InitAlphaLookup)
void InitAlphaLookup(VFX_RGB* palette) {
  AlphaEntry entries[ALPHA_COLORS] = {};
  std::memset(SpecialColor, 0, sizeof SpecialColor);
  File* const file = new File;
  if (file == nullptr) return;  // FIX (A): docs/fixes.md (InitAlphaLookup).
  const int32_t result = file->open("AlphaPal.ini", READ, 50);
  Assert(result == 0, uint32_t(result), "Could not open alphapal.ini", nullptr);
  int32_t lineNumber = 0;
  char message[256];
  while (!file->eof()) {
    char line[256];
    file->readLine(reinterpret_cast<uint8_t*>(line), 0x100);
    ++lineNumber;
    if (line[0] == '#' || line[0] == ';' || line[0] == '\n' || line[0] == 0) continue;
    int index;
    if (std::sscanf(line, "%d", &index) == -1) break;
    if (index < 0 || index >= ALPHA_COLORS) {
      std::snprintf(message, sizeof message, "Invalid index field in AlphaPal.ini, line %d", lineNumber);
      Fatal(0, message, nullptr);
      continue;  // FIX (A): docs/fixes.md (InitAlphaLookup).
    }
    SpecialColor[index] = 1;
    AlphaEntry& e = entries[index];
    int again;
    if (std::sscanf(line, "%d %f %f %f %f %f", &again, &e.r, &e.g, &e.b, &e.source, &e.destination) == -1) {
      std::snprintf(message, sizeof message, "Invalid data in AlphaPal.ini, line %d", lineNumber);
      Fatal(0, message, nullptr);
    }
    if (x87Equal(e.source, 0.0) && x87Equal(e.destination, 0.0) && (e.r == 255.0f || e.g == 255.0f || e.b == 255.0f)) {  // 0x006b534f, 0x006b5363: C3 (NaN too)
      std::snprintf(message, sizeof message, "Source color cannot be 255 in Alphapal.ini!, line %d", lineNumber);
      Fatal(0, message, nullptr);
    }
  }
  file->close();
  delete file;

  upgrades::fullcolor::clearRows();  // UPGRADE (full color): docs/full-color.md
  for (int32_t i = 1; i < ALPHA_COLORS; ++i)
    if (SpecialColor[i]) upgrades::fullcolor::setRow(i, entries[i].r, entries[i].g, entries[i].b, entries[i].source, entries[i].destination);
  uint8_t* out = AlphaTable;
  for (int32_t i = 0; i < ALPHA_COLORS; ++i) {
    const AlphaEntry& e = entries[i];
    for (int32_t j = 0; j < 256; ++j, ++out) {
      if (i == 0xff || i == 0) {
        *out = uint8_t(j);
      } else if (!SpecialColor[i]) {
        *out = uint8_t(i);
      } else if (j < 10 || j > 0xf5) {
        *out = 0xff;
      } else {
        const VFX_RGB& c = palette[j];
        int32_t rgb[3];
        const float source[3] = {e.r, e.g, e.b};
        const uint8_t screen[3] = {c.r, c.g, c.b};
        for (int k = 0; k < 3; ++k) {
          const double s = double(int32_t(screen[k]) * 4);
          const double v = (x87Equal(e.source, 0.0) && x87Equal(e.destination, 0.0))  // 0x006b5436, 0x006b5445: C3
                               ? s * 255.0 / (255.0 - double(source[k]))
                               : s * double(e.destination) + double(source[k]) * double(e.source);
          int32_t n = crt_ftol(v);
          n = n < 0 ? 0 : n > 0xff ? 0xff : n;
          rgb[k] = n >> 2;
        }
        *out = FindClosest(palette, rgb[0], rgb[1], rgb[2]);
      }
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b55d0 ?FindClosest@@YAEPAUVFX_RGB@@HHH@Z (FindClosest)
uint8_t FindClosest(VFX_RGB* palette, int r, int g, int b) {
  int32_t best = 0xfd02ff;
  uint8_t found = 10;
  for (int32_t i = 10; i < 0xf6; ++i) {
    const int32_t dr = r - palette[i].r, dg = g - palette[i].g, db = b - palette[i].b;
    const int32_t d = int32_t(uint32_t(dg * dg) * 51u + uint32_t(db * db) * 10u + uint32_t(dr * dr) * 39u);
    if (best > d) {
      best = d;
      found = uint8_t(i);
      if (d == 0) break;
    }
  }
  return found;
}
