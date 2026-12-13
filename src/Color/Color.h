#pragma once
// The original's L:\mcx\Color\Color.cpp.
#include <cstddef>
#include <cstdint>

class FitIniFile;
class File;
class Palette;

struct VFX_RGB {
  uint8_t r, g, b;
};

class PaletteBlock {
 public:
  int16_t numColors = 0;   // +0x00
  int16_t firstWord = 0;   // +0x02
  uint8_t* rgb = nullptr;  // +0x04

  // MCX.EXE 2.99.7.2601 @ 0x006b2130 ??2PaletteBlock@@SAPAXI@Z (PaletteBlock::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006b2160 ??3PaletteBlock@@SAXPAX@Z (PaletteBlock::operator delete)
  static void operator delete(void* p) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006b2180 ?initRgbData@PaletteBlock@@QAEXPAE@Z (PaletteBlock::initRgbData)
  void initRgbData(const uint8_t* data);
  // MCX.EXE 2.99.7.2601 @ 0x006b21f0 ?destroy@PaletteBlock@@QAEXXZ (PaletteBlock::destroy)
  void destroy();
};

struct ColorRangeData {
  uint8_t baseColorIndex, maxLitColor, maxHazedColor, baseRed, baseGreen, baseBlue;
  uint8_t lightSourceFlag, depthCueFlag, calcLightSource, calcDepthCue;
};

class ColorRange {
 public:
  Palette* palette;          // +0x00
  int32_t lightSourceFlag;   // +0x04
  int32_t depthCueFlag;      // +0x08
  int32_t calcLightSource;   // +0x0c
  int32_t calcDepthCue;      // +0x10
  int32_t baseColorIndex;    // +0x14
  uint8_t baseRed;           // +0x18
  uint8_t baseGreen;         // +0x19
  uint8_t baseBlue;          // +0x1a
  int32_t maxLitColor;       // +0x1c
  int32_t maxHazedColor;     // +0x20

  // MCX.EXE 2.99.7.2601 @ 0x006b2220 ??2ColorRange@@SAPAXI@Z (ColorRange::operator new): never called; preserved
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006b2240 ??3ColorRange@@SAXPAX@Z (ColorRange::operator delete): never called; preserved
  static void operator delete(void* p) noexcept;

  ColorRange() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006b2260 ??0ColorRange@@QAE@AAUColorRangeData@@PAVPalette@@@Z (ColorRange::ColorRange)
  ColorRange(const ColorRangeData& data, Palette* owner);
  // MCX.EXE 2.99.7.2601 @ 0x006b22c0 ??0ColorRange@@QAE@JEEEJJPAVPalette@@HHHH@Z (ColorRange::ColorRange)
  ColorRange(int32_t base, uint8_t red, uint8_t green, uint8_t blue, int32_t maxLit, int32_t maxHazed, Palette* owner,
             int32_t lightSource, int32_t depthCue, int32_t calcLight, int32_t calcDepth);
};

class Palette : public PaletteBlock {
 public:
  uint32_t paletteSize = 0;          // +0x08
  uint8_t* bwPalette = nullptr;      // +0x0c
  int8_t* fadeDeltas = nullptr;      // +0x10
  uint8_t* extractPalettes = nullptr;  // +0x14
  int32_t maxFadeDelta = 0;          // +0x18
  int32_t fadeReady = 0;             // +0x1c
  int32_t fadeTarget = 0;            // +0x20
  uint8_t fadeColor[3] = {};         // +0x24
  int32_t* depthTables = nullptr;    // +0x28
  int32_t numDepthAtHazeLevelTables = 0;  // +0x2c
  int32_t* depthTable = nullptr;     // +0x30
  int32_t numDepthHazeEntries = 0;   // +0x34
  int32_t numDepthHazeEntriesShift = 0;  // +0x38
  int32_t hazePaletteOffset = 0;     // +0x3c
  char paletteFileName[8] = {};      // +0x40
  char exPaletteFileName[8] = {};    // +0x48
  char bwPaletteFileName[8] = {};    // +0x50
  char depthTableFile[8] = {};       // +0x58
  char fadeTableFile[8] = {};        // +0x60
  char allFadeTableFile[8] = {};     // +0x68
  uint8_t* paletteData = nullptr;    // +0x70
  int32_t field74 = 0;               // +0x74
  int32_t numBitmapHazeLevelsCopy = 0;  // +0x78
  int32_t numBitmapHazeLevels = 0;   // +0x7c
  int32_t numColorRanges = 0;        // +0x80
  int32_t numExtractPalettes = 0;    // +0x84
  ColorRange* colorRanges = nullptr;  // +0x88
  uint32_t numAllFadeTables = 0;     // +0x8c
  uint32_t numFadeTables = 0;        // +0x90
  uint8_t* fadeTables = nullptr;     // +0x94
  uint8_t* allFadeTables = nullptr;  // +0x98
  int32_t hazeShift = 0;             // +0x9c
  int32_t hazeOne = 0;               // +0xa0
  int32_t hazeHalf = 0;              // +0xa4
  int32_t minHazeDepth = 0;          // +0xa8
  int32_t maxHazeDepth = 0;          // +0xac
  int32_t altitudeShift = 0;         // +0xb0
  int32_t maxAltitude = 0;           // +0xb4

  static int32_t lastMinDepth;     // 0x00794134
  static int32_t lastMaxDepth;     // 0x00794138
  static int32_t lastHazePercent;  // 0x007f09ac

  // MCX.EXE 2.99.7.2601 @ 0x006b2b90 ?init@Palette@@QAEXXZ (Palette::init)
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x006b2bc0 ?init@Palette@@QAEJPAD@Z (Palette::init)
  int32_t init(const char* fileName);
  // MCX.EXE 2.99.7.2601 @ 0x006b2c70 ?init@Palette@@QAEJAAVFitIniFile@@@Z (Palette::init)
  int32_t init(FitIniFile& fit);
  // MCX.EXE 2.99.7.2601 @ 0x006b2d00 ?destroy@Palette@@QAEXXZ (Palette::destroy)
  void destroy();

  // MCX.EXE 2.99.7.2601 @ 0x006b3370 ?loadPalette@Palette@@QAEJXZ (Palette::loadPalette)
  int32_t loadPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b3660 ?loadBWPalette@Palette@@QAEJXZ (Palette::loadBWPalette)
  int32_t loadBWPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b38f0 ?loadExtractPalette@Palette@@QAEJXZ (Palette::loadExtractPalette)
  int32_t loadExtractPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b30b0 ?loadTables@Palette@@QAEJXZ (Palette::loadTables)
  int32_t loadTables();
  // MCX.EXE 2.99.7.2601 @ 0x006b3ea0 ?copyNormalToExtractPalette@Palette@@QAEXJ@Z (Palette::copyNormalToExtractPalette)
  void copyNormalToExtractPalette(int32_t which);

  // MCX.EXE 2.99.7.2601 @ 0x006b34a0 ?savePalette@Palette@@QAEJXZ (Palette::savePalette)
  int32_t savePalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b3730 ?saveBWPalette@Palette@@QAEJXZ (Palette::saveBWPalette)
  int32_t saveBWPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b39d0 ?saveExtractPalette@Palette@@QAEJXZ (Palette::saveExtractPalette)
  int32_t saveExtractPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b3cf0 ?saveFadePalettes@Palette@@QAEJXZ (Palette::saveFadePalettes)
  int32_t saveFadePalettes();
  // MCX.EXE 2.99.7.2601 @ 0x006b3be0 ?addFadePalette@Palette@@QAEXXZ (Palette::addFadePalette)
  void addFadePalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b3c50 ?removeFadePalette@Palette@@QAEXJ@Z (Palette::removeFadePalette)
  void removeFadePalette(int32_t which);
  // MCX.EXE 2.99.7.2601 @ 0x006b3d90 ?addExtractPalette@Palette@@QAEXXZ (Palette::addExtractPalette)
  void addExtractPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006b3e00 ?removeExtractPalette@Palette@@QAEXJ@Z (Palette::removeExtractPalette)
  void removeExtractPalette(int32_t which);

  // MCX.EXE 2.99.7.2601 @ 0x006b2400 ?getHazePalette@Palette@@QAEPAEJ@Z (Palette::getHazePalette)
  uint8_t* getHazePalette(int32_t level);
  // MCX.EXE 2.99.7.2601 @ 0x006b2550 ?hazePercentAtDepth@Palette@@QAEJM@Z (Palette::hazePercentAtDepth)
  int32_t hazePercentAtDepth(float depth);
  // MCX.EXE 2.99.7.2601 @ 0x006b2310 ?depthHazedShadePalette@Palette@@QAEPAEJM@Z (Palette::depthHazedShadePalette)
  uint8_t* depthHazedShadePalette(int32_t shade, float depth);
  // MCX.EXE 2.99.7.2601 @ 0x006b2380 ?depthHazedShade@Palette@@QAEJJJMJ@Z (Palette::depthHazedShade)
  int32_t depthHazedShade(int32_t range, int32_t shade, float depth, int32_t maxColor);
  // MCX.EXE 2.99.7.2601 @ 0x006b2460 ?findColorRange@Palette@@QAEJJ@Z (Palette::findColorRange)
  int32_t findColorRange(int32_t color);
  // MCX.EXE 2.99.7.2601 @ 0x006b24d0 ?findLightToDarkColorRange@Palette@@QAEJJ@Z (Palette::findLightToDarkColorRange)
  int32_t findLightToDarkColorRange(int32_t color);
  // MCX.EXE 2.99.7.2601 @ 0x006b2a40 ?recalculateDepthVsHazeInfo@Palette@@IAEXJ@Z (Palette::recalculateDepthVsHazeInfo)
  void recalculateDepthVsHazeInfo(int32_t altitude);

  // MCX.EXE 2.99.7.2601 @ 0x006b2670 ?fullCycleOn@Palette@@QAEXXZ (Palette::fullCycleOn)
  void fullCycleOn() {}
  // MCX.EXE 2.99.7.2601 @ 0x006b2680 ?fullCycleOff@Palette@@QAEXXZ (Palette::fullCycleOff)
  void fullCycleOff();
  // MCX.EXE 2.99.7.2601 @ 0x006b26a0 ?fadeToPalette@Palette@@QAEXAAMPAE@Z (Palette::fadeToPalette)
  void fadeToPalette(float& amount, const uint8_t* target);
  // MCX.EXE 2.99.7.2601 @ 0x006b2830 ?fadeToColor@Palette@@QAEXAAMDDD@Z (Palette::fadeToColor)
  void fadeToColor(float& amount, int8_t red, int8_t green, int8_t blue);
  // MCX.EXE 2.99.7.2601 @ 0x006b29e0 ?fadeToOriginalPalette@Palette@@QAEXAAM@Z (Palette::fadeToOriginalPalette)
  void fadeToOriginalPalette(float& amount);
  // MCX.EXE 2.99.7.2601 @ 0x006b2a10 ?fadeToBlackAndWhite@Palette@@QAEXAAM@Z (Palette::fadeToBlackAndWhite)
  void fadeToBlackAndWhite(float& amount);
  // MCX.EXE 2.99.7.2601 @ 0x006b2aa0 ?animate@Palette@@QAEXHH@Z (Palette::animate)
  void animate(int32_t start, int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x006b2ac0 ?activate@Palette@@QAEXJJ@Z (Palette::activate)
  void activate(int32_t which, int32_t extract);
  // MCX.EXE 2.99.7.2601 @ 0x006b2b40 ?tweakPalette@Palette@@QAEXHHPAUVFX_RGB@@@Z (Palette::tweakPalette)
  void tweakPalette(int32_t start, int32_t count, const VFX_RGB* colors);

 protected:
  // MCX.EXE 2.99.7.2601 @ 0x006b2dd0 ?loadPaletteInfo@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadPaletteInfo)
  int32_t loadPaletteInfo(FitIniFile& fit);
  // MCX.EXE 2.99.7.2601 @ 0x006b2ee0 ?loadColorRanges@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadColorRanges)
  int32_t loadColorRanges(FitIniFile& fit);
  // MCX.EXE 2.99.7.2601 @ 0x006b3240 ?loadPalette@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadPalette)
  int32_t loadPalette(FitIniFile& fit);
  // MCX.EXE 2.99.7.2601 @ 0x006b3580 ?loadBWPalette@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadBWPalette)
  int32_t loadBWPalette(FitIniFile& fit);
  // MCX.EXE 2.99.7.2601 @ 0x006b3800 ?loadExtractPalette@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadExtractPalette)
  int32_t loadExtractPalette(FitIniFile& fit);
  // MCX.EXE 2.99.7.2601 @ 0x006b3ab0 ?loadDepthHazeTables@Palette@@IAEJAAVFile@@@Z (Palette::loadDepthHazeTables)
  int32_t loadDepthHazeTables(File& file);
  // MCX.EXE 2.99.7.2601 @ 0x006b3b20 ?loadFadePalettes@Palette@@IAEJAAVFile@@@Z (Palette::loadFadePalettes)
  int32_t loadFadePalettes(File& file);
  // MCX.EXE 2.99.7.2601 @ 0x006b3b80 ?loadAllFadePalettes@Palette@@IAEJAAVFile@@@Z (Palette::loadAllFadePalettes)
  int32_t loadAllFadePalettes(File& file);
};

constexpr int32_t NO_RAM_FOR_PALETTE = -0x5425ffff;
constexpr int32_t NO_RAM_FOR_FADE_DELTAS = -0x5425fffe;
constexpr int32_t NO_RAM_FOR_BW_PALETTE = -0x5425fffd;
constexpr int32_t BAD_DEPTH_TABLE_SIZE = -0x5425fffc;
constexpr int32_t NO_RAM_FOR_DEPTH_TABLE = -0x5425fffb;
constexpr int32_t NO_RAM_FOR_FADE_TABLE = -0x5425fffa;
constexpr int32_t NO_RAM_FOR_EXTRACT_PALETTE = -0x5425fff9;

extern char palettePath[80];  // 0x007aaf3c
extern Palette* gamePalette;  // 0x007f09a8

// aSystem::activatePalette (0x006151c0).
extern void (*activatePaletteHook)(const uint8_t* rgb, int32_t start, int32_t count);
