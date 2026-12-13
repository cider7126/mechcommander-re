#include "Color/Color.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/win32file.h"
#include "crt/ftol.h"

char palettePath[80];
Palette* gamePalette = nullptr;
void (*activatePaletteHook)(const uint8_t* rgb, int32_t start, int32_t count) = nullptr;

int32_t Palette::lastMinDepth = -1;
int32_t Palette::lastMaxDepth = -1;
int32_t Palette::lastHazePercent = 0;

namespace {


void* heapMalloc(uint32_t size) { return systemHeap->malloc(size); }

void showPalette(const uint8_t* rgb, int32_t start, int32_t count) {
  if (activatePaletteHook) activatePaletteHook(rgb, start, count);
}

uint8_t remaining(int8_t delta, int8_t step) {
  if (delta > 0) return delta > step ? uint8_t(delta - step) : 0;
  if (delta < 0) return -int32_t(delta) > int32_t(step) ? uint8_t(delta + step) : 0;
  return 0;
}

int8_t fadeStep(int32_t maxDelta, float amount) {
  const double v = double(maxDelta) * double(amount);
  if (!(v > 0.0)) return 0;
  const int8_t step = int8_t(crt_ftol(std::floor(v)));
  return step ? step : 1;
}

}

// MCX.EXE 2.99.7.2601 @ 0x006b2130 ??2PaletteBlock@@SAPAXI@Z (PaletteBlock::operator new)
void* PaletteBlock::operator new(size_t size) noexcept {
  // FIX (A): docs/fixes.md (PaletteBlock, ElementBuffer operator new).
  return systemHeapRunning() ? heapObjectNew(systemHeap, size, size == sizeof(Palette) ? 0xb8 : 8) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2160 ??3PaletteBlock@@SAXPAX@Z (PaletteBlock::operator delete)
void PaletteBlock::operator delete(void* p) noexcept {
  if (systemHeapRunning()) heapObjectDelete(systemHeap, p);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2180 ?initRgbData@PaletteBlock@@QAEXPAE@Z (PaletteBlock::initRgbData)
void PaletteBlock::initRgbData(const uint8_t* data) {
  std::memcpy(&firstWord, data, 2);
  std::memcpy(&numColors, data + 2, 2);
  const uint32_t size = uint32_t(int32_t(numColors) * 3);
  if (!rgb && systemHeapRunning()) rgb = static_cast<uint8_t*>(heapMalloc(size));
  if (rgb) std::memcpy(rgb, data + 4, size);
}

// MCX.EXE 2.99.7.2601 @ 0x006b21f0 ?destroy@PaletteBlock@@QAEXXZ (PaletteBlock::destroy)
void PaletteBlock::destroy() {
  if (!rgb) return;
  if (systemHeapRunning()) systemHeap->free(rgb);
  rgb = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2220 ??2ColorRange@@SAPAXI@Z (ColorRange::operator new)
void* ColorRange::operator new(size_t size) noexcept {
  // FIX (A): docs/fixes.md (PaletteBlock, ElementBuffer operator new).
  return systemHeapRunning() ? heapObjectNew(systemHeap, size, 0x24) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2240 ??3ColorRange@@SAXPAX@Z (ColorRange::operator delete)
void ColorRange::operator delete(void* p) noexcept {
  if (systemHeapRunning()) heapObjectDelete(systemHeap, p);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2260 ??0ColorRange@@QAE@AAUColorRangeData@@PAVPalette@@@Z (ColorRange::ColorRange)
ColorRange::ColorRange(const ColorRangeData& d, Palette* owner)
    : palette(owner),
      lightSourceFlag(d.lightSourceFlag),
      depthCueFlag(d.depthCueFlag),
      calcLightSource(d.calcLightSource),
      calcDepthCue(d.calcDepthCue),
      baseColorIndex(d.baseColorIndex),
      baseRed(d.baseRed),
      baseGreen(d.baseGreen),
      baseBlue(d.baseBlue),
      maxLitColor(d.maxLitColor),
      maxHazedColor(d.maxHazedColor) {}

// MCX.EXE 2.99.7.2601 @ 0x006b22c0 ??0ColorRange@@QAE@JEEEJJPAVPalette@@HHHH@Z (ColorRange::ColorRange)
ColorRange::ColorRange(int32_t base, uint8_t red, uint8_t green, uint8_t blue, int32_t maxLit, int32_t maxHazed,
                       Palette* owner, int32_t lightSource, int32_t depthCue, int32_t calcLight, int32_t calcDepth)
    : palette(owner),
      lightSourceFlag(lightSource),
      depthCueFlag(depthCue),
      calcLightSource(calcLight),
      calcDepthCue(calcDepth),
      baseColorIndex(base),
      baseRed(red),
      baseGreen(green),
      baseBlue(blue),
      maxLitColor(maxLit),
      maxHazedColor(maxHazed) {}

// MCX.EXE 2.99.7.2601 @ 0x006b2b90 ?init@Palette@@QAEXXZ (Palette::init)
void Palette::init() {
  paletteData = nullptr;
  fadeDeltas = nullptr;
  bwPalette = nullptr;
  extractPalettes = nullptr;
  fadeTables = nullptr;
  depthTables = nullptr;
  colorRanges = nullptr;
  rgb = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2bc0 ?init@Palette@@QAEJPAD@Z (Palette::init)
int32_t Palette::init(const char* fileName) {
  FullPathFileName path;
  path.init(palettePath, fileName, ".fit");
  FitIniFile fit;
  int32_t result = fit.open(path, READ, 50);
  if (result == 0 && (result = fit.seekBlock("Palette")) == 0 && (result = init(fit)) == 0) {
    fit.close();
    return 0;
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2c70 ?init@Palette@@QAEJAAVFitIniFile@@@Z (Palette::init)
int32_t Palette::init(FitIniFile& fit) {
  int32_t result;
  if ((result = loadPaletteInfo(fit)) != 0) return result;
  if ((result = fit.seekBlock("Tables")) != 0) return result;
  if ((result = fit.readIdString("FadeTableFile", fadeTableFile, 8)) != 0) return result;
  if ((result = fit.readIdString("DepthTableFile", depthTableFile, 8)) != 0) return result;
  if ((result = fit.readIdString("AllFadeTableFile", allFadeTableFile, 8)) != 0) return result;
  if ((result = loadTables()) != 0) return result;
  recalculateDepthVsHazeInfo(0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2d00 ?destroy@Palette@@QAEXXZ (Palette::destroy)
void Palette::destroy() {
  PaletteBlock::destroy();
  for (void** p : {reinterpret_cast<void**>(&paletteData), reinterpret_cast<void**>(&fadeDeltas),
                   reinterpret_cast<void**>(&bwPalette), reinterpret_cast<void**>(&fadeTables),
                   reinterpret_cast<void**>(&allFadeTables), reinterpret_cast<void**>(&extractPalettes)}) {
    if (*p) {
      systemHeap->free(*p);
      *p = nullptr;
    }
  }
  systemHeap->free(depthTables);
  depthTables = nullptr;
  delete[] colorRanges;
  colorRanges = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2dd0 ?loadPaletteInfo@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadPaletteInfo)
int32_t Palette::loadPaletteInfo(FitIniFile& fit) {
  int32_t result;
  if ((result = fit.readIdLong("HazeShift", hazeShift)) != 0) return result;
  if ((result = fit.readIdLong("NumBitmapHazeLevels", numBitmapHazeLevels)) != 0) return result;
  if ((result = fit.readIdLong("NumDepthHazeEntriesShift", numDepthHazeEntriesShift)) != 0) return result;
  if ((result = fit.readIdLong("NumDepthAtHazeLevelTables", numDepthAtHazeLevelTables)) != 0) return result;
  if ((result = fit.readIdLong("AltitudeShift", altitudeShift)) != 0) return result;
  field74 = 0;
  hazeOne = int32_t(1u << (hazeShift & 31));
  hazeHalf = hazeOne >> 1;
  numBitmapHazeLevelsCopy = numBitmapHazeLevels;
  hazePaletteOffset = int32_t(uint32_t(numBitmapHazeLevels) << 8);
  numDepthHazeEntries = int32_t(1u << (numDepthHazeEntriesShift & 31));
  maxAltitude = int32_t(uint32_t(numDepthAtHazeLevelTables) << (altitudeShift & 31));
  if ((result = loadPalette(fit)) != 0) return result;
  loadBWPalette(fit);
  loadExtractPalette(fit);
  if ((result = fit.seekBlock("Ranges")) != 0) return result;
  return loadColorRanges(fit);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2ee0 ?loadColorRanges@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadColorRanges)
int32_t Palette::loadColorRanges(FitIniFile& fit) {
  int32_t result = fit.readIdLong("NumColorRanges", numColorRanges);
  if (result != 0) return result;
  colorRanges = numColorRanges > 0 ? new ColorRange[size_t(numColorRanges)] : nullptr;
  for (int32_t i = 0; i < numColorRanges; ++i) {
    char block[12];
    std::snprintf(block, sizeof block, "Range%d", i);
    if ((result = fit.seekBlock(block)) != 0) return result;
    ColorRangeData d;
    static const char* const names[10] = {"BaseColorIndex", "MaxLitColor", "MaxHazedColor", "BaseRed",
                                          "BaseGreen", "BaseBlue", "LightSourceFlag", "DepthCueFlag",
                                          "CalcLightSource", "CalcDepthCue"};
    uint8_t* fields[10] = {&d.baseColorIndex, &d.maxLitColor, &d.maxHazedColor, &d.baseRed, &d.baseGreen,
                           &d.baseBlue, &d.lightSourceFlag, &d.depthCueFlag, &d.calcLightSource, &d.calcDepthCue};
    for (int k = 0; k < 10; ++k)
      if ((result = fit.readIdUChar(names[k], *fields[k])) != 0) return result;
    colorRanges[i] = ColorRange(d, this);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3240 ?loadPalette@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadPalette)
int32_t Palette::loadPalette(FitIniFile& fit) {
  int32_t result = fit.readIdString("PaletteFileName", paletteFileName, 8);
  if (result != 0) return result;
  FullPathFileName path;
  path.init(palettePath, paletteFileName, ".pal");
  File file;
  if ((result = file.open(path, READ, 50)) != 0) return result;
  const uint32_t size = file.fileSize();
  paletteData = static_cast<uint8_t*>(heapMalloc(size));
  if (!paletteData) return NO_RAM_FOR_PALETTE;
  file.read(paletteData, int32_t(size));
  initRgbData(paletteData);
  fadeReady = 0;
  fadeTarget = -1;
  fadeColor[0] = fadeColor[1] = fadeColor[2] = 0;
  paletteSize = size;
  fadeDeltas = static_cast<int8_t*>(heapMalloc(size));
  if (!fadeDeltas) return NO_RAM_FOR_FADE_DELTAS;
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3370 ?loadPalette@Palette@@QAEJXZ (Palette::loadPalette)
int32_t Palette::loadPalette() {
  FullPathFileName path;
  path.init(palettePath, paletteFileName, ".pal");
  File file;
  int32_t result = file.open(path, READ, 50);
  if (result != 0) return result;
  const uint32_t size = file.fileSize();
  if (!paletteData && !(paletteData = static_cast<uint8_t*>(heapMalloc(size)))) return NO_RAM_FOR_PALETTE;
  file.read(paletteData, int32_t(size));
  initRgbData(paletteData);
  fadeReady = 0;
  fadeTarget = -1;
  fadeColor[0] = fadeColor[1] = fadeColor[2] = 0;
  paletteSize = size;
  if (!fadeDeltas && !(fadeDeltas = static_cast<int8_t*>(heapMalloc(size)))) return NO_RAM_FOR_FADE_DELTAS;
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3580 ?loadBWPalette@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadBWPalette)
int32_t Palette::loadBWPalette(FitIniFile& fit) {
  int32_t result = fit.readIdString("BWPaletteFileName", bwPaletteFileName, 8);
  if (result != 0) return result;
  FullPathFileName path;
  path.init(palettePath, bwPaletteFileName, ".pal");
  File file;
  if ((result = file.open(path, READ, 50)) != 0) return result;
  const uint32_t size = file.fileSize();
  bwPalette = static_cast<uint8_t*>(heapMalloc(size));
  if (!bwPalette) return NO_RAM_FOR_BW_PALETTE;
  file.read(bwPalette, int32_t(size));
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3660 ?loadBWPalette@Palette@@QAEJXZ (Palette::loadBWPalette)
int32_t Palette::loadBWPalette() {
  FullPathFileName path;
  path.init(palettePath, bwPaletteFileName, ".pal");
  File file;
  int32_t result = file.open(path, READ, 50);
  if (result != 0) return result;
  const uint32_t size = file.fileSize();
  if (!bwPalette && !(bwPalette = static_cast<uint8_t*>(heapMalloc(size)))) return NO_RAM_FOR_BW_PALETTE;
  file.read(bwPalette, int32_t(size));
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3800 ?loadExtractPalette@Palette@@IAEJAAVFitIniFile@@@Z (Palette::loadExtractPalette)
int32_t Palette::loadExtractPalette(FitIniFile& fit) {
  int32_t result = fit.readIdString("ExPaletteFileName", exPaletteFileName, 8);
  if (result != 0) return result;
  FullPathFileName path;
  path.init(palettePath, exPaletteFileName, ".pal");
  File file;
  if ((result = file.open(path, READ, 50)) != 0) return result;
  const uint32_t size = file.fileSize();
  extractPalettes = static_cast<uint8_t*>(heapMalloc(size));
  if (!extractPalettes) return NO_RAM_FOR_EXTRACT_PALETTE;
  numExtractPalettes = int32_t(size / 0x304);
  file.read(extractPalettes, int32_t(size));
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b38f0 ?loadExtractPalette@Palette@@QAEJXZ (Palette::loadExtractPalette)
int32_t Palette::loadExtractPalette() {
  FullPathFileName path;
  path.init(palettePath, exPaletteFileName, ".pal");
  File file;
  int32_t result = file.open(path, READ, 50);
  if (result != 0) return result;
  const uint32_t size = file.fileSize();
  if (!extractPalettes && !(extractPalettes = static_cast<uint8_t*>(heapMalloc(size))))
    return NO_RAM_FOR_EXTRACT_PALETTE;
  numExtractPalettes = int32_t(size / 0x304);
  file.read(extractPalettes, int32_t(size));
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b30b0 ?loadTables@Palette@@QAEJXZ (Palette::loadTables)
int32_t Palette::loadTables() {
  FullPathFileName depthPath, fadePath, allFadePath;
  depthPath.init(palettePath, depthTableFile, ".tbl");
  fadePath.init(palettePath, fadeTableFile, ".tbl");
  allFadePath.init(palettePath, allFadeTableFile, ".tbl");
  File depth, fade, allFade;
  int32_t result;
  if ((result = depth.open(depthPath, READ, 50)) != 0) return result;
  loadDepthHazeTables(depth);
  depth.close();
  if ((result = fade.open(fadePath, READ, 50)) != 0) return result;
  loadFadePalettes(fade);
  fade.close();
  if ((result = allFade.open(allFadePath, READ, 50)) != 0) return result;
  loadAllFadePalettes(allFade);
  allFade.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3ab0 ?loadDepthHazeTables@Palette@@IAEJAAVFile@@@Z (Palette::loadDepthHazeTables)
int32_t Palette::loadDepthHazeTables(File& file) {
  if (file.fileSize() != (uint32_t(numDepthAtHazeLevelTables) << (numDepthHazeEntriesShift & 31)) * 4)
    return BAD_DEPTH_TABLE_SIZE;
  depthTables = static_cast<int32_t*>(heapMalloc(file.fileSize()));
  if (!depthTables) return NO_RAM_FOR_DEPTH_TABLE;
  file.read(reinterpret_cast<uint8_t*>(depthTables), int32_t(file.fileSize()));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3b20 ?loadFadePalettes@Palette@@IAEJAAVFile@@@Z (Palette::loadFadePalettes)
int32_t Palette::loadFadePalettes(File& file) {
  const uint32_t size = file.fileSize();
  numFadeTables = size;
  fadeTables = static_cast<uint8_t*>(heapMalloc(size));
  if (!fadeTables) return NO_RAM_FOR_FADE_TABLE;
  file.read(fadeTables, int32_t(size));
  numFadeTables = size >> 8;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3b80 ?loadAllFadePalettes@Palette@@IAEJAAVFile@@@Z (Palette::loadAllFadePalettes)
int32_t Palette::loadAllFadePalettes(File& file) {
  const uint32_t size = file.fileSize();
  numAllFadeTables = size;
  allFadeTables = static_cast<uint8_t*>(heapMalloc(size));
  if (!allFadeTables) return NO_RAM_FOR_FADE_TABLE;
  file.read(allFadeTables, int32_t(size));
  numAllFadeTables = size >> 8;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b3ea0 ?copyNormalToExtractPalette@Palette@@QAEXJ@Z (Palette::copyNormalToExtractPalette)
void Palette::copyNormalToExtractPalette(int32_t which) {
  if (which < numExtractPalettes && which > -1) std::memcpy(extractPalettes + which * 0x304, paletteData, 0x304);
}


namespace {

int32_t saveFile(const char* name, const char* ext, bool backUp, const uint8_t* head, int32_t headLength,
                 const uint8_t* data, int32_t length) {
  FullPathFileName bak, path;
  if (backUp) bak.init(palettePath, name, ".bak");
  path.init(palettePath, name, ext);
  if (backUp) win32::CopyFileA(path, bak, false);
  File file;
  const int32_t result = file.create(path);
  if (result != 0) return result;
  if (headLength) file.write(head, headLength);
  // FIX (A): docs/fixes.md (the editor's saves).
  if (data && length > 0) file.write(data, length);
  file.close();
  return 0;
}

uint8_t* removeEntry(uint8_t* block, uint32_t count, int32_t which, uint32_t size) {
  auto* smaller = static_cast<uint8_t*>(heapMalloc((count - 1) * size));
  if (smaller) {
    std::memcpy(smaller, block, uint32_t(which) * size);
    std::memcpy(smaller, block, (count - 1 - uint32_t(which)) * size);
  }
  systemHeap->free(block);
  return smaller;
}

uint8_t* addEntry(uint8_t* block, uint32_t count, uint32_t size) {
  auto* larger = static_cast<uint8_t*>(heapMalloc((count + 1) * size));
  if (larger && block) std::memcpy(larger, block, count * size);
  systemHeap->free(block);
  return larger;
}

}

// MCX.EXE 2.99.7.2601 @ 0x006b34a0 ?savePalette@Palette@@QAEJXZ (Palette::savePalette)
int32_t Palette::savePalette() {
  const uint8_t head[4] = {0, 0, 0, 1};
  uint8_t colors[0x300] = {};
  // FIX (A): docs/fixes.md (Palette::savePalette).
  if (rgb) std::memcpy(colors, rgb, numColors > 0 ? std::min<uint32_t>(uint32_t(numColors) * 3, 0x300) : 0);
  return saveFile(paletteFileName, ".pal", true, head, 4, rgb ? colors : nullptr, 0x300);
}

// MCX.EXE 2.99.7.2601 @ 0x006b3730 ?saveBWPalette@Palette@@QAEJXZ (Palette::saveBWPalette)
int32_t Palette::saveBWPalette() {
  return saveFile(bwPaletteFileName, ".pal", true, nullptr, 0, bwPalette, 0x304);
}

// MCX.EXE 2.99.7.2601 @ 0x006b39d0 ?saveExtractPalette@Palette@@QAEJXZ (Palette::saveExtractPalette)
int32_t Palette::saveExtractPalette() {
  return saveFile(exPaletteFileName, ".pal", true, nullptr, 0, extractPalettes, numExtractPalettes * 0x304);
}

// MCX.EXE 2.99.7.2601 @ 0x006b3cf0 ?saveFadePalettes@Palette@@QAEJXZ (Palette::saveFadePalettes)
int32_t Palette::saveFadePalettes() {
  return saveFile(fadeTableFile, ".tbl", false, nullptr, 0, fadeTables, int32_t(numFadeTables << 8));
}

// MCX.EXE 2.99.7.2601 @ 0x006b3be0 ?addFadePalette@Palette@@QAEXXZ (Palette::addFadePalette)
void Palette::addFadePalette() {
  fadeTables = addEntry(fadeTables, numFadeTables++, 0x100);
}

// MCX.EXE 2.99.7.2601 @ 0x006b3c50 ?removeFadePalette@Palette@@QAEXJ@Z (Palette::removeFadePalette)
void Palette::removeFadePalette(int32_t which) {
  // FIX (A): docs/fixes.md (removeFadePalette).
  if (which < 0 || uint32_t(which) >= numFadeTables) return;
  fadeTables = removeEntry(fadeTables, numFadeTables--, which, 0x100);
}

// MCX.EXE 2.99.7.2601 @ 0x006b3d90 ?addExtractPalette@Palette@@QAEXXZ (Palette::addExtractPalette)
void Palette::addExtractPalette() {
  extractPalettes = addEntry(extractPalettes, uint32_t(numExtractPalettes++), 0x304);
}

// MCX.EXE 2.99.7.2601 @ 0x006b3e00 ?removeExtractPalette@Palette@@QAEXJ@Z (Palette::removeExtractPalette)
void Palette::removeExtractPalette(int32_t which) {
  // FIX (A): docs/fixes.md (removeExtractPalette).
  if (which < 0 || which >= numExtractPalettes) return;
  extractPalettes = removeEntry(extractPalettes, uint32_t(numExtractPalettes--), which, 0x304);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2a40 ?recalculateDepthVsHazeInfo@Palette@@IAEXJ@Z (Palette::recalculateDepthVsHazeInfo)
void Palette::recalculateDepthVsHazeInfo(int32_t altitude) {
  const int32_t table = altitude < maxAltitude ? altitude >> (altitudeShift & 31) : numDepthAtHazeLevelTables - 1;
  depthTable = depthTables + (int64_t(int32_t(uint32_t(table) << (numDepthHazeEntriesShift & 31))));
  minHazeDepth = depthTable[0];
  lastMinDepth = -1;
  maxHazeDepth = depthTable[numDepthHazeEntries - 1];
}

// MCX.EXE 2.99.7.2601 @ 0x006b2400 ?getHazePalette@Palette@@QAEPAEJ@Z (Palette::getHazePalette)
uint8_t* Palette::getHazePalette(int32_t level) {
  if (level == 0) return nullptr;
  if (level > 0) {
    if (level > numBitmapHazeLevels) level = numBitmapHazeLevels;
    return fadeTables + int32_t(uint32_t(level) * 0x100 - 0x100);
  }
  int32_t n = int32_t((uint32_t(level) ^ uint32_t(level >> 31)) - uint32_t(level >> 31));
  if (n > numBitmapHazeLevels) n = numBitmapHazeLevels;
  return fadeTables + int32_t(uint32_t(n) * 0x100 - 0x100 + uint32_t(hazePaletteOffset));
}

// MCX.EXE 2.99.7.2601 @ 0x006b2550 ?hazePercentAtDepth@Palette@@QAEJM@Z (Palette::hazePercentAtDepth)
int32_t Palette::hazePercentAtDepth(float depth) {
  const int32_t d = crt_ftol(std::floor(double(depth)));
  if (lastMinDepth != -1 && d >= lastMinDepth && (lastMinDepth >= maxHazeDepth || d < lastMaxDepth))
    return lastHazePercent;
  if (d < minHazeDepth) {
    lastMaxDepth = minHazeDepth;
    lastMinDepth = 0;
    lastHazePercent = 0;
    return 0;
  }
  if (d >= maxHazeDepth) {
    lastMinDepth = lastMaxDepth = maxHazeDepth;
    lastHazePercent = hazeOne;
    return hazeOne;
  }
  int32_t i = (numDepthHazeEntries >> 1) - 1;
  int32_t shift = numDepthHazeEntriesShift - 1;
  for (;;) {
    const int32_t lo = depthTable[i], hi = depthTable[i + 1];
    --shift;
    if (d >= lo && d < hi) {
      lastMinDepth = lo;
      lastMaxDepth = hi;
      break;
    }
    if (d == hi) {
      lastMinDepth = hi;
      lastMaxDepth = depthTable[i + 2];
      ++i;
      break;
    }
    i += d < lo ? int32_t(~0u << (shift & 31)) : int32_t(1u << (shift & 31));
  }
  lastHazePercent = int32_t(uint32_t(i + 1) << ((hazeShift - numDepthHazeEntriesShift) & 31));
  return lastHazePercent;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2310 ?depthHazedShadePalette@Palette@@QAEPAEJM@Z (Palette::depthHazedShadePalette)
uint8_t* Palette::depthHazedShadePalette(int32_t shade, float depth) {
  int32_t level = (((numBitmapHazeLevels + 1) * shade + 0x80) >> 8) - 1;
  const int32_t haze = hazePercentAtDepth(depth);
  if (level < 0) level = 0;
  if (haze == 0) return getHazePalette(level - numBitmapHazeLevels);
  return getHazePalette((((numBitmapHazeLevels * 2 - level) * haze + hazeHalf) >> (hazeShift & 31)) -
                        numBitmapHazeLevels + level);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2380 ?depthHazedShade@Palette@@QAEJJJMJ@Z (Palette::depthHazedShade)
int32_t Palette::depthHazedShade(int32_t range, int32_t shade, float depth, int32_t maxColor) {
  if (range < 0 || range >= numColorRanges) return 0;
  const ColorRange& r = colorRanges[range];
  if (maxColor == 0) maxColor = r.maxLitColor;
  const int32_t haze = hazePercentAtDepth(depth);
  const int32_t lit = (shade * maxColor + 0x80) >> 8;
  if (haze == 0) return r.baseColorIndex + lit;
  return r.baseColorIndex - ((haze * lit + r.palette->hazeHalf) >> (r.palette->hazeShift & 31)) + lit;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2460 ?findColorRange@Palette@@QAEJJ@Z (Palette::findColorRange)
int32_t Palette::findColorRange(int32_t color) {
  for (int32_t i = 0; i < numColorRanges; ++i) {
    const ColorRange& r = colorRanges[i];
    if (r.baseColorIndex <= color && color <= r.maxHazedColor + r.baseColorIndex) return i;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006b24d0 ?findLightToDarkColorRange@Palette@@QAEJJ@Z (Palette::findLightToDarkColorRange)
int32_t Palette::findLightToDarkColorRange(int32_t color) {
  for (int32_t i = 0; i < numColorRanges; ++i) {
    const ColorRange& r = colorRanges[i];
    if (r.baseColorIndex <= color && color <= r.maxHazedColor + r.baseColorIndex && r.lightSourceFlag &&
        r.depthCueFlag)
      return i;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006b2680 ?fullCycleOff@Palette@@QAEXXZ (Palette::fullCycleOff)
void Palette::fullCycleOff() {
  initRgbData(paletteData);
  activate(0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006b26a0 ?fadeToPalette@Palette@@QAEXAAMPAE@Z (Palette::fadeToPalette)
void Palette::fadeToPalette(float& amount, const uint8_t* target) {
  if (amount > 1.0f) amount = 1.0f;
  const uint8_t* to = target + 4;
  if (!fadeReady) {
    maxFadeDelta = 0;
    for (int32_t i = 0; i < int32_t(paletteSize) - 4; ++i) {
      const int8_t delta = int8_t(uint8_t(to[i] - paletteData[4 + i]));
      fadeDeltas[i] = delta;
      const int32_t a = int8_t(uint8_t(delta < 0 ? -delta : delta));
      if (a > maxFadeDelta) maxFadeDelta = a;
    }
    fadeReady = 1;
  }
  if (!(amount > 0.0f)) return;
  const int8_t step = fadeStep(maxFadeDelta, amount);
  uint8_t* entry = rgb;
  for (int32_t i = 0; i < 0xff; ++i, entry += 3, to += 3) {
    const uint8_t left = remaining(fadeDeltas[i], step);
    for (int k = 0; k < 3; ++k) entry[k] = uint8_t(to[k] - left);
    gamePalette->tweakPalette(i, 1, reinterpret_cast<const VFX_RGB*>(entry));
  }
  activate(0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2830 ?fadeToColor@Palette@@QAEXAAMDDD@Z (Palette::fadeToColor)
void Palette::fadeToColor(float& amount, int8_t red, int8_t green, int8_t blue) {
  if (amount > 1.0f) amount = 1.0f;
  if (fadeTarget != 2 || (red != int32_t(fadeColor[0]) && green != int32_t(fadeColor[1]) &&
                          blue != int32_t(fadeColor[2]))) {
    fadeColor[0] = uint8_t(red);
    fadeTarget = 2;
    fadeReady = 0;
    fadeColor[1] = uint8_t(green);
    fadeColor[2] = uint8_t(blue);
  }
  if (!fadeReady) {
    maxFadeDelta = 0;
    for (int32_t i = 0; i < 0x300; ++i) {
      const int8_t delta = int8_t(uint8_t(fadeColor[i % 3] - rgb[i]));
      fadeDeltas[i] = delta;
      const int32_t a = int8_t(uint8_t(delta < 0 ? -delta : delta));
      if (a > maxFadeDelta) maxFadeDelta = a;
    }
    fadeReady = 1;
  }
  if (!(amount > 0.0f)) return;
  const int8_t step = fadeStep(maxFadeDelta, amount);
  for (int32_t i = 0; i < 0x300; ++i) rgb[i] = uint8_t(fadeColor[i % 3] - remaining(fadeDeltas[i], step));
  activate(0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006b29e0 ?fadeToOriginalPalette@Palette@@QAEXAAM@Z (Palette::fadeToOriginalPalette)
void Palette::fadeToOriginalPalette(float& amount) {
  if (fadeTarget != 0) {
    fadeTarget = 0;
    fadeReady = 0;
  }
  fadeToPalette(amount, paletteData);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2a10 ?fadeToBlackAndWhite@Palette@@QAEXAAM@Z (Palette::fadeToBlackAndWhite)
void Palette::fadeToBlackAndWhite(float& amount) {
  if (fadeTarget != 1) {
    fadeTarget = 1;
    fadeReady = 0;
  }
  fadeToPalette(amount, bwPalette);
}

// MCX.EXE 2.99.7.2601 @ 0x006b2aa0 ?animate@Palette@@QAEXHH@Z (Palette::animate)
void Palette::animate(int32_t start, int32_t count) { showPalette(rgb, start, count); }

// MCX.EXE 2.99.7.2601 @ 0x006b2ac0 ?activate@Palette@@QAEXJJ@Z (Palette::activate)
void Palette::activate(int32_t which, int32_t extract) {
  if (which == 1) {
    const uint8_t* p = nullptr;
    if (extract < numExtractPalettes && extract >= 0) p = extractPalettes + 4 + extract * 0x304;
    showPalette(p, 0, 0x100);
  } else if (which == 2) {
    showPalette(bwPalette, 0, 0x100);
  } else {
    showPalette(rgb, 0, 0x100);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b2b40 ?tweakPalette@Palette@@QAEXHHPAUVFX_RGB@@@Z (Palette::tweakPalette)
void Palette::tweakPalette(int32_t start, int32_t count, const VFX_RGB* colors) {
  for (int32_t i = start; i < start + count; ++i, ++colors) std::memcpy(gamePalette->rgb + (i & 0xff) * 3, colors, 3);
}
