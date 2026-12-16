// UPGRADE (sharp ground): docs/sharp-terrain.md
#include "upgrades/sharp/sharp.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <typeinfo>

#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Engine/celement.h"
#include "Engine/cepoly.h"
#include "Engine/cfont.h"
#include "Engine/elements.h"
#include "Lib/File.h"
#include "Lib/Packet.h"
#include "Lib/lzdecomp.h"
#include "Lib/win32file.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "Terrain/terrtxm.h"
#include "Terrain/vertex.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "gui/asystem.h"
#include "sprite/sprtmgr.h"
#include "upgrades/fullcolor/fullcolor.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "mission/scenario.h"

namespace upgrades::sharp {

namespace {

constexpr uint32_t SHAPE_TABLE = 0x30312e31;     // "1.10"
constexpr uint32_t OVERLAY_TABLE = 0x48414e44;   // TerrainBlock::drawOverlay 0x00749860
constexpr int32_t TEMP_BYTES = 0x1fa40;          // tempBuffer
uint8_t* const FOGGED = reinterpret_cast<uint8_t*>(intptr_t(-1));

Counts tally;

// PacketFile: docs/packetfile.md
struct Pak {
  std::vector<uint8_t> bytes;
  std::vector<uint32_t> entries;

  bool load(std::vector<uint8_t> data) {
    bytes = std::move(data);
    entries.clear();
    if (bytes.size() < 8) return false;
    uint32_t first;
    std::memcpy(&first, bytes.data() + 4, 4);
    const uint32_t count = (first >> 2) - 2;  // PacketFile::afterOpen 0x0064d050
    for (uint32_t at = 8; at < 8 + 4 * count && at + 4 <= bytes.size(); at += 4) {
      uint32_t e;
      std::memcpy(&e, bytes.data() + at, 4);
      entries.push_back(e);
    }
    return true;
  }

  std::vector<uint8_t> packet(int32_t k) const {
    std::vector<uint8_t> out;
    if (k < 0 || size_t(k) >= entries.size()) return out;
    const uint32_t kind = entries[size_t(k)] >> 29, at = entries[size_t(k)] & 0x1fffffff;
    const uint32_t next = size_t(k) + 1 < entries.size() ? entries[size_t(k) + 1] & 0x1fffffff : uint32_t(bytes.size());
    if (kind == 7 || next <= at || next > bytes.size()) return out;
    if (kind == 2) {
      uint32_t size;
      std::memcpy(&size, bytes.data() + at, 4);
      out.resize(size + 16);
      const long n = LZDecomp(out.data(), bytes.data() + at + 4, next - at - 4, size + 16);
      out.resize(n > 0 ? size_t(n) : 0);
    } else {
      out.assign(bytes.begin() + at, bytes.begin() + next);
    }
    return out;
  }
};

std::vector<uint8_t> readFile(const std::string& name) {
  std::ifstream in(win32::diskPath(name.c_str()), std::ios::binary);
  if (!in) return {};
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
}

// FIX (A) of the tile cache: docs/terrain.md
struct Pictures {
  std::map<int64_t, std::vector<uint8_t>> kept;
  void clear() {
    for (auto& [n, p] : kept)
      if (!p.empty()) sprites::forgetTable(p.data());
    kept.clear();
  }
  uint8_t* find(int64_t key, bool* known) {
    auto it = kept.find(key);
    *known = it != kept.end();
    return *known && !it->second.empty() ? it->second.data() : nullptr;
  }
  uint8_t* keep(int64_t key, std::vector<uint8_t> p) {
    std::vector<uint8_t>& slot = kept[key] = std::move(p);
    if (slot.empty()) return nullptr;
    sprites::registerTable(slot.data(), slot.size());
    return slot.data();
  }
};

// TerrainTiles::tile90File
struct TileFile {
  std::string path;
  Pak pak;
  Pictures pictures;

  void clear() {
    pictures.clear();
    pak = Pak{};
    path.clear();
  }

  bool open(const char* name) {
    if (name == nullptr) return false;
    if (path == name) return !pak.entries.empty();
    clear();
    path = name;
    if (!pak.load(readFile(name))) {
      std::fprintf(stderr, "mcg: sharp ground: %s couldn't be read\n", name);
      return false;
    }
    return true;
  }

  uint8_t* picture(int32_t k) {
    bool known;
    uint8_t* p = pictures.find(k, &known);
    if (known) return p;
    ++tally.tilesRead;
    return pictures.keep(k, pak.packet(k));
  }
};

TileFile tiles90;

// SpriteManager::initMechPacketFiles 0x00642b00 (mechFiles90)
struct MechFrames {
  bool loaded = false;
  Pak parts[4];
  std::map<int32_t, Pak> files;  // part * 64 + file
  Pictures pictures;
  struct Origin {
    int32_t file, packet, part;
  };
  std::map<const uint8_t*, Origin> origins;

  void clear() {
    pictures.clear();
    files.clear();
    origins.clear();
    for (Pak& p : parts) p = Pak{};
    loaded = false;
  }

  uint8_t* twin(const uint8_t* small) {
    auto it = origins.find(small);
    if (it == origins.end()) return nullptr;
    const Origin o = it->second;
    if (!loaded) {
      static const char* const names[4] = {"legs90", "torsos90", "rArms90", "lArms90"};
      for (int i = 0; i < 4; i++) parts[i].load(readFile(std::string(spritePath) + names[i] + ".pak"));
      loaded = true;
    }
    const int64_t key = (int64_t(o.part) << 40) | (int64_t(o.file) << 20) | int64_t(o.packet);
    bool known;
    uint8_t* p = pictures.find(key, &known);
    if (known) return p == nullptr || sprites::u32at(sprites::tableAt(p)) == SHAPE_TABLE ? p : p + 6;
    auto f = files.find(o.part * 64 + o.file);
    if (f == files.end()) {
      Pak inner;
      inner.load(parts[o.part].packet(o.file));
      f = files.emplace(o.part * 64 + o.file, std::move(inner)).first;
    }
    uint8_t* block = pictures.keep(key, f->second.packet(o.packet));
    return block == nullptr || sprites::u32at(sprites::tableAt(block)) == SHAPE_TABLE ? block : block + 6;  // Shape::init 0x006b4f50's header
  }
};

MechFrames mechs90;

void noteShapeRead(const uint8_t* frames, int32_t fileNum, int32_t packet, int32_t part, int32_t from90) {
  if (part < 0 || part > 3 || from90 != 0) {
    mechs90.origins.erase(frames);
    return;
  }
  mechs90.origins[frames] = {fileNum, packet, part};
}

struct Replay {
  bool ready = false;
  int32_t presentsSince = 0;
  int32_t width = 0, height = 0;
  int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  std::vector<uint8_t> big, snapshot, tempA, tempB, shape;
  const uint8_t* bound = nullptr;
  std::vector<uint32_t> bigRgb;
} replay;

struct SavedDrawing {
  uint8_t* lookaside;
  WINDOW texture;
  PANE* pane;
  WINDOW* window;
  SavedDrawing() : lookaside(::lookaside), texture(textureWindow), pane(globalPane), window(globalWindow) {}
  ~SavedDrawing() {
    ::lookaside = lookaside;
    textureWindow = texture;
    globalPane = pane;
    globalWindow = window;
  }
};

// TerrainBlock::draw 0x007495e0, TerrainBlock::drawOverlay 0x00749860
void replayGround(Camera* camera, PANE* pane) {
  TerrainWindow* window = camera->terrainWindow;
  TerrainTiles* tiles = Terrain::terrainTiles;
  if (window == nullptr || window->tiles == nullptr || tiles == nullptr || tiles->tile90File == nullptr) return;
  if (!tiles90.open(tiles->tile90File->fileName)) return;
  const int32_t haze = camera->hazeLevel;
  for (int32_t i = 0; i < window->numTiles; i++) {
    TerrainBlock& b = window->tiles[i];
    Vertex* v0 = b.vertex(0);
    if (v0->clipped + b.vertex(1)->clipped + b.vertex(2)->clipped + b.vertex(3)->clipped == 4) continue;
    uint8_t* table = nullptr;
    bool fogged = true;
    if (haze != 0x7fff) {
      const uint32_t visible = terrainCornersSeen(b);
      if (visible != 4) table = terrainHazeTable(haze, visible);
      fogged = visible == 0;
    }
    if (fogged) table = FOGGED;
    const int32_t number = v0->precomp()->tile;
    uint8_t* picture = number < 0 || number >= tiles->numTiles ? nullptr : tiles90.picture(number);
    if (picture == nullptr) continue;
    VFX_nTile_draw(pane, picture, 2 * v0->px, 2 * v0->py, table);
    ++tally.squares;
  }
  if (haze == 0x7fff) return;
  for (int32_t i = 0; i < window->numTiles; i++) {
    TerrainBlock& b = window->tiles[i];
    Vertex* v0 = b.vertex(0);
    Vertex* v1 = b.vertex(1);
    Vertex* v2 = b.vertex(2);
    Vertex* v3 = b.vertex(3);
    if (v0->clipped + v1->clipped + v2->clipped + v3->clipped == 4) continue;
    const uint32_t visible = terrainCornersSeen(b);
    if (visible == 0) continue;
    uint8_t* table = visible != 4 ? terrainHazeTable(haze, visible) : nullptr;
    auto drawShape = [&](int32_t tile) {
      uint8_t* picture = tile < 0 || tile >= tiles->numTiles ? nullptr : tiles90.picture(tile);
      if (picture == nullptr) return true;
      uint32_t id;
      std::memcpy(&id, picture, 4);
      if (id != OVERLAY_TABLE) return false;
      fastShapeDraw(pane, picture, 0, 2 * v0->px, 2 * v0->py, table, 0);
      ++tally.overlays;
      return true;
    };
    PrecompVertex* p0 = v0->precomp();
    if (!drawShape(p0->overlayTile)) continue;
    const int32_t bms = Terrain::blocksMapSide, vbs = Terrain::verticesBlockSide;
    const int32_t col = (v0->blockNum % bms) * vbs + v0->vertexNum % vbs;
    const int32_t row = (v0->blockNum / bms) * vbs + v0->vertexNum / vbs;
    if (row < 0 || row >= GameMap->height || col < 0 || col >= GameMap->width) continue;
    const uint32_t word1 = GameMap->cellAt(row, col).word1;
    const uint32_t clanEdge = word1 >> 13 & 3, isEdge = word1 >> 11 & 3;
    auto drawEdge = [&]() {
      const uint8_t e0 = p0->elevation, e1 = v1->precomp()->elevation, e3 = v3->precomp()->elevation,
                    e2 = v2->precomp()->elevation;
      const uint8_t top = e1 <= e0 ? e1 : e0, bottom = e3 <= e2 ? e3 : e2;
      int32_t lowest;
      if (top < bottom) lowest = e0 < e1 ? e0 : e1;
      else lowest = e3 <= e2 ? e3 : e2;
      const int32_t edge = ((e0 * 3 + e1) * 3 + e2) * 3 - lowest * 40 + 0xed1 + e3;
      if (edge < 0) return true;
      return drawShape(edge);
    };
    bool cliff = false;
    if (homeTeam == innerSphereTeam) {
      if (isEdge == 2 && !drawEdge()) continue;
      if (homeTeam != innerSphereTeam || events.scenario->godMode != 0) {
        if (clanEdge == 2) {
          if (!drawEdge()) continue;
        } else if (clanEdge == 3) {
          cliff = true;
        }
      } else if (clanEdge == 3) {
        cliff = true;
      }
    } else if (clanEdge == 2) {
      if (!drawEdge()) continue;
    } else if (clanEdge == 3) {
      cliff = true;
    }
    if (!cliff && isEdge != 3) continue;
    drawShape(0xf21);
  }
}

bool isShapeTable(const uint8_t* shapes) { return sprites::u32at(sprites::tableAt(shapes)) == SHAPE_TABLE; }

// scaleDraw 0x006b4bc0
void drawFull(PANE* pane, uint8_t* shapes, int32_t frame, int32_t x, int32_t y, int32_t flip, uint8_t* table) {
  if (!isShapeTable(shapes)) return;
  const int32_t n = VFX_shape_count(shapes);
  if (n <= frame) frame = n - 1;
  const uint32_t bounds = VFX_shape_bounds(shapes, frame);
  const int32_t w = int32_t(bounds) >> 16;
  const uint32_t h = bounds & 0xffff;
  const uint32_t diff = uint32_t(w) - h, sign = uint32_t(int32_t(diff) >> 31);
  const int32_t apart = int32_t((diff ^ sign) - sign);
  if (w == 0 || h == 0 || apart >= 0x101 || w >= 0x191 || h >= 0x191) return;
  if (int32_t(h * uint32_t(w)) > 0x1fa3f) return;
  replay.shape.resize(TEMP_BYTES);
  if (table) {
    AG_shape_lookaside(table);
    if (flip == 0) AG_shape_translate_draw(pane, shapes, frame, x, y);
    else AG_shape_translate_transform(pane, shapes, frame, x, y, replay.shape.data(), flip, 1);
    return;
  }
  if (flip == 0) AG_shape_draw(pane, shapes, frame, x, y);
  else AG_shape_transform(pane, shapes, frame, x, y, replay.shape.data(), flip, 1);
}

// AG_shape_transform 0x006b7220 (its fill), CopySprite
void drawDoubled(PANE* pane, uint8_t* shapes, int32_t frame, int32_t x, int32_t y, int32_t flip, uint8_t* table) {
  if (!isShapeTable(shapes)) return;
  const int32_t n = VFX_shape_count(shapes);
  if (n <= frame) frame = n - 1;
  if (frame < 0) return;
  const sprites::TPtr d = sprites::shapeData(shapes, frame);
  const int32_t xmin = int32_t(sprites::u32at(d + 8)), ymin = int32_t(sprites::u32at(d + 0xc));
  const int32_t xmax = int32_t(sprites::u32at(d + 0x10)), ymax = int32_t(sprites::u32at(d + 0x14));
  const int64_t width = int64_t(xmax) - xmin + 1, height = int64_t(ymax) - ymin + 1;
  if (width <= 0 || height <= 0 || width * height >= TEMP_BYTES) return;
  replay.shape.assign(size_t(width * height), 0);
  WINDOW tw{replay.shape.data(), int32_t(width - 1), int32_t(height - 1), nullptr, nullptr};
  PANE tp{&tw, 0, 0, int32_t(width - 1), int32_t(height - 1)};
  if (table) {
    AG_shape_lookaside(table);
    AG_shape_translate_fill(&tp, shapes, frame, -xmin, -ymin);
  } else {
    AG_shape_fill(&tp, shapes, frame, -xmin, -ymin);
  }
  const WINDOW* w = pane->window;
  const int32_t stride = w->x_max + 1;
  const int32_t cx0 = pane->x0 < 0 ? 0 : pane->x0, cy0 = pane->y0 < 0 ? 0 : pane->y0;
  const int32_t cx1 = pane->x1 < w->x_max ? pane->x1 : w->x_max, cy1 = pane->y1 < w->y_max ? pane->y1 : w->y_max;
  for (int32_t r = 0; r < height; r++) {
    const int32_t py = cy0 + y + 2 * (ymin + r);
    for (int32_t c = 0; c < width; c++) {
      const uint8_t s = replay.shape[size_t(r * width + c)];
      const int32_t sx = xmin + c;
      const int32_t px = cx0 + (flip ? x - 2 * sx : x + 2 * sx);
      for (int32_t dy = 0; dy < 2; dy++)
        for (int32_t dx = 0; dx < 2; dx++) {
          const int32_t X = px + dx, Y = py + dy;
          if (X < cx0 || X > cx1 || Y < cy0 || Y > cy1) continue;
          const size_t at = size_t(Y) * size_t(stride) + size_t(X);
          const uint8_t dest = w->buffer[at], blended = AlphaTable[size_t(s) * 256 + dest];
          if (fullcolor::on) fullcolor::record(w->buffer, int64_t(at), s, dest, blended);  // Canvas::blend
          w->buffer[at] = blended;
        }
    }
  }
}

void viaCoverage(Element& copy, PANE* gamePane, PANE* out) {
  const size_t n = size_t(replay.width) * size_t(replay.height);
  replay.tempA.assign(n, 0x00);
  replay.tempB.assign(n, 0xff);
  WINDOW wa{replay.tempA.data(), replay.width - 1, replay.height - 1, nullptr, nullptr};
  WINDOW wb{replay.tempB.data(), replay.width - 1, replay.height - 1, nullptr, nullptr};
  PANE pa{&wa, gamePane->x0, gamePane->y0, gamePane->x1, gamePane->y1};
  PANE pb{&wb, gamePane->x0, gamePane->y0, gamePane->x1, gamePane->y1};
  globalPane = &pa;
  globalWindow = &wa;
  copy.draw();
  globalPane = &pb;
  globalWindow = &wb;
  copy.draw();
  const int32_t stride = out->window->x_max + 1;
  for (int32_t y = replay.y0; y <= replay.y1; y++)
    for (int32_t x = replay.x0; x <= replay.x1; x++) {
      const size_t i = size_t(y) * size_t(replay.width) + size_t(x);
      if (replay.tempA[i] != replay.tempB[i]) continue;
      for (int32_t dy = 0; dy < 2; dy++)
        std::memset(out->window->buffer + size_t(2 * y + dy) * size_t(stride) + size_t(2 * x), replay.tempA[i], 2);
    }
}

void replayList(PANE* gamePane, PANE* pane) {
  ElementBuffer* list = ElementList;
  if (list == nullptr) return;
  ElementGroup** g = list->order();
  for (int32_t k = list->numGroups; k > 0; --k, ++g) {
    Element** e = list->elements + (*g)->start;
    for (int32_t m = (*g)->count; m > 0; --m, ++e) {
      Element* el = *e;
      if (auto* v = dynamic_cast<VFXElement*>(el)) {
        if (v->direct == 0) {
          drawFull(pane, v->shapes, v->frame, 2 * v->x, 2 * v->y, v->flip, v->table);
          ++tally.sprites;
        } else if (uint8_t* full = mechs90.twin(v->shapes)) {
          drawFull(pane, full, v->frame, 2 * v->x, 2 * v->y, v->flip, v->table);
          ++tally.sprites;
        } else {
          drawDoubled(pane, v->shapes, v->frame, 2 * v->x, 2 * v->y, v->flip, v->table);
          ++tally.enlarged;
        }
      } else if (auto* dl = dynamic_cast<DeltaElement*>(el)) {
        if (!isShapeTable(dl->shapes)) continue;
        int32_t frame = dl->frame;
        const int32_t n = VFX_shape_count(dl->shapes);
        if (n <= frame + 1) frame = n - 2;
        drawDoubled(pane, dl->shapes, 0, 2 * dl->x, 2 * dl->y, 0, dl->table);
        drawDoubled(pane, dl->shapes, frame + 1, 2 * dl->x, 2 * dl->y, 0, dl->table);
        ++tally.enlarged;
      } else if (auto* l = dynamic_cast<LineElement*>(el)) {
        if (l->drawn != -1) continue;
        const int32_t x0 = 2 * crt_ftol(l->from.x), y0 = 2 * crt_ftol(l->from.y);
        const int32_t x1 = 2 * crt_ftol(l->to.x), y1 = 2 * crt_ftol(l->to.y);
        if (l->table) {
          VFX_line_draw(pane, x0, y0, x1, y1, 1, reinterpret_cast<intptr_t>(l->table));
        } else {
          VFX_line_draw(pane, x0, y0, x1, y1, 0, l->color);
          VFX_line_draw(pane, x0 + 1, y0, x1 + 1, y1, 0, l->color);
          VFX_line_draw(pane, x0, y0 + 1, x1, y1 + 1, 0, l->color);
        }
        ++tally.others;
      } else if (auto* ell = dynamic_cast<EllipseElement*>(el)) {
        AG_ellipse_draw(pane, 2 * crt_ftol(ell->center.x), 2 * crt_ftol(ell->center.y), 2 * crt_ftol(ell->axes.x),
                        2 * crt_ftol(ell->axes.y), ell->color);
        ++tally.others;
      } else if (auto* p = dynamic_cast<PolygonElement*>(el)) {
        PolygonElement copy = *p;
        for (SCRNVERTEX& v : copy.data.vertices) {
          v.vx *= 2;
          v.vy *= 2;
        }
        globalPane = pane;
        globalWindow = pane->window;
        copy.draw();
        ++tally.others;
      } else if (auto* f = dynamic_cast<FontElement*>(el)) {
        FontElement copy = *f;
        viaCoverage(copy, gamePane, pane);
        ++tally.others;
      } else if (auto* pe = dynamic_cast<PaneElement*>(el)) {
        PaneElement copy = *pe;
        viaCoverage(copy, gamePane, pane);
        ++tally.others;
      }
    }
  }
}

}  // namespace

bool& enabled() {
  static bool on = false;
  return on;
}

bool parse(const std::string& text, bool* out) {
  if (text == "on") *out = true;
  else if (text == "off") *out = false;
  else return false;
  return true;
}

bool readLine(const std::string& lineName, const std::string& value) {
  if (lineName != "sharp_ground") return false;
  if (!parse(value, &enabled())) std::fprintf(stderr, "mcg: sharp_ground %s not understood (on or off)\n", value.c_str());
  return true;
}

bool save(const std::string& path, bool on) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
      std::string bare = line.substr(0, line.find('#'));
      bare.erase(0, bare.find_first_not_of(" \t"));
      const bool ours = bare.compare(0, 12, "sharp_ground") == 0 &&
                        (bare.size() == 12 || bare[12] == ' ' || bare[12] == '\t' || bare[12] == '=');
      if (!ours) lines.push_back(line);
    }
  }
  if (on) lines.push_back("sharp_ground = on");
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& l : lines) out << l << '\n';
  return bool(out);
}

void reset() {
  replay.ready = false;
  if (replay.bound) fullcolor::unbind(replay.bound);  // UPGRADE (full color): docs/full-color.md
  replay.bound = nullptr;
  tiles90.clear();
  mechs90.clear();
  shapeReadHook = enabled() ? noteShapeRead : nullptr;
}

const Counts& counts() { return tally; }

void afterList(Camera* camera) {
  replay.ready = false;
  if (!enabled() || camera == nullptr || camera->cameraScale != 1 || globalPane == nullptr) return;
  const auto start = std::chrono::steady_clock::now();
  PANE* gamePane = globalPane;
  WINDOW* gameWindow = gamePane->window;
  replay.width = gameWindow->x_max + 1;
  replay.height = gameWindow->y_max + 1;
  replay.x0 = gamePane->x0 < 0 ? 0 : gamePane->x0;
  replay.y0 = gamePane->y0 < 0 ? 0 : gamePane->y0;
  replay.x1 = gamePane->x1 > gameWindow->x_max ? gameWindow->x_max : gamePane->x1;
  replay.y1 = gamePane->y1 > gameWindow->y_max ? gameWindow->y_max : gamePane->y1;
  const size_t n = size_t(replay.width) * size_t(replay.height);
  replay.snapshot.assign(gameWindow->buffer, gameWindow->buffer + n);
  replay.big.assign(n * 4, 0);
  const uint8_t* bind = fullcolor::on ? replay.big.data() : nullptr;  // UPGRADE (full color): docs/full-color.md
  if (replay.bound && replay.bound != bind) fullcolor::unbind(replay.bound);
  if (bind) fullcolor::bind(bind, int64_t(n * 4));
  replay.bound = bind;
  WINDOW bigWindow{replay.big.data(), 2 * replay.width - 1, 2 * replay.height - 1, nullptr, nullptr};
  PANE bigPane{&bigWindow, 2 * gamePane->x0, 2 * gamePane->y0, 2 * gamePane->x1 + 1, 2 * gamePane->y1 + 1};
  {
    SavedDrawing saved;
    replayGround(camera, &bigPane);
    replayList(gamePane, &bigPane);
  }
  replay.ready = true;
  replay.presentsSince = 0;
  ++tally.replays;
  tally.lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  tally.replayMs += tally.lastMs;
}

void noteShown(double ms) {
  tally.showMs += ms;
  ++tally.shows;
}

bool compose(const uint8_t* frame, int32_t width, int32_t height, const uint32_t* frameRgb, const uint32_t* lut,
             const uint8_t* colors, std::vector<uint32_t>& out) {
  if (!enabled() || !replay.ready || width != replay.width || height != replay.height) return false;
  if (++replay.presentsSince > 2) {
    replay.ready = false;
    return false;
  }
  const size_t W = size_t(width) * 2, n = W * size_t(height) * 2;
  replay.bigRgb.resize(n);
  for (size_t i = 0; i < n; ++i) replay.bigRgb[i] = lut[replay.big[i]];
  if (replay.bound) fullcolor::apply(replay.big.data(), int64_t(n), colors, replay.bigRgb.data());  // UPGRADE (full color): docs/full-color.md
  out.resize(n);
  for (int32_t y = 0; y < height; y++)
    for (int32_t x = 0; x < width; x++) {
      const size_t i = size_t(y) * size_t(width) + size_t(x);
      const bool field = x >= replay.x0 && x <= replay.x1 && y >= replay.y0 && y <= replay.y1 &&
                         frame[i] == replay.snapshot[i];
      for (int32_t dy = 0; dy < 2; dy++) {
        const size_t at = size_t(2 * y + dy) * W + size_t(2 * x);
        if (field) {
          out[at] = replay.bigRgb[at];
          out[at + 1] = replay.bigRgb[at + 1];
        } else {
          out[at] = out[at + 1] = frameRgb[i];
        }
      }
    }
  return true;
}

}  // namespace upgrades::sharp
