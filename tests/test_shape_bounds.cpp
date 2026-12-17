// Damaged shapes stay inside their table and the window (FIX (A), docs/sprites.md "Damaged shapes"). Each table,
// window and caller's buffer is its own allocation of exactly its size, so under the address sanitizer a read or
// write past one fails the run; every draw must also end.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "check.h"
#include "sprite/vfxshape.h"

namespace {

void put32(std::vector<uint8_t>& v, size_t at, uint32_t x) {
  if (v.size() < at + 4) v.resize(at + 4);
  std::memcpy(v.data() + at, &x, 4);
}
void put16(std::vector<uint8_t>& v, size_t at, uint32_t x) {
  if (v.size() < at + 2) v.resize(at + 2);
  v[at] = uint8_t(x), v[at + 1] = uint8_t(x >> 8);
}

// A VFX shape table of one shape: its box, then its rows' tokens.
std::vector<uint8_t> vfxTable(int32_t xmin, int32_t ymin, int32_t xmax, int32_t ymax, const std::vector<uint8_t>& rows) {
  std::vector<uint8_t> v = {'1', '.', '1', '0'};
  put32(v, 4, 1);
  put32(v, 8, 16);  // the shape's data
  put32(v, 12, 0);  // no colors
  put32(v, 16, 0), put32(v, 20, 0);
  put32(v, 24, uint32_t(xmin)), put32(v, 28, uint32_t(ymin)), put32(v, 32, uint32_t(xmax)), put32(v, 36, uint32_t(ymax));
  v.insert(v.end(), rows.begin(), rows.end());
  return v;
}

// A DNAH table (fastShapeDraw) of one shape: origin, rows and width, the rows' offsets, then their tokens.
std::vector<uint8_t> dnahTable(uint32_t rows, uint32_t width, const std::vector<std::vector<uint8_t>>& data) {
  std::vector<uint8_t> v = {'D', 'N', 'A', 'H'};
  put32(v, 4, 1);
  put32(v, 8, 0x10);  // the shape at 0x10
  const size_t s = 0x10;
  put16(v, s + 4, 0), put16(v, s + 6, 0);
  put32(v, s + 8, rows | width << 16);
  size_t at = 0xc + 2 * (data.size() + 1);
  for (size_t k = 0; k <= data.size(); ++k) {
    put16(v, s + 0xc + 2 * k, uint32_t(at));
    if (k < data.size()) at += data[k].size();
  }
  for (const auto& d : data) v.insert(v.end(), d.begin(), d.end());
  return v;
}

// A terrain tile: origin, rows, width, then each row's offset (and one past the last), each row an x and pixels.
std::vector<uint8_t> tile(uint8_t rows, uint8_t width, const std::vector<std::vector<uint8_t>>& data) {
  std::vector<uint8_t> v = {0, 0, rows, width};
  uint32_t at = uint32_t(4 + 4 * (data.size() + 1));
  for (size_t k = 0; k <= data.size(); ++k) {
    put32(v, 4 + 4 * k, at);
    if (k < data.size()) at += uint32_t(data[k].size());
  }
  for (const auto& d : data) v.insert(v.end(), d.begin(), d.end());
  return v;
}

// A buffer of exactly its size (one byte for an empty one, never read), registered as a table while it lives.
struct Exact {
  std::unique_ptr<uint8_t[]> data;
  size_t size;
  sprites::TableHold hold;
  explicit Exact(const std::vector<uint8_t>& v) : data(new uint8_t[v.empty() ? 1 : v.size()]), size(v.size()) {
    if (!v.empty()) std::memcpy(data.get(), v.data(), v.size());
    hold.hold(data.get(), size);
  }
};

struct Screen {
  int32_t w, h;
  std::unique_ptr<uint8_t[]> buffer;
  WINDOW window;
  Screen(int32_t w_, int32_t h_)
      : w(w_), h(h_), buffer(new uint8_t[size_t(w_) * size_t(h_)]), window{buffer.get(), w_ - 1, h_ - 1, nullptr, nullptr} {
    std::memset(buffer.get(), 0xee, size_t(w) * size_t(h));
  }
};

uint8_t xlat[256];

// Every path that draws or reads a VFX shape, in panes inside, across and past the window.
void allVfx(const std::vector<uint8_t>& table, std::mt19937& r) {
  Exact t(table);
  Screen s(40, 30);
  const PANE panes[] = {{&s.window, 0, 0, 39, 29}, {&s.window, 5, 4, 20, 18}, {&s.window, -20, -20, 80, 80},
                        {&s.window, 30, 25, 39, 29}};
  VFX_shape_lookaside(xlat);
  AG_shape_lookaside(xlat);
  for (const PANE& p0 : panes) {
    PANE p = p0;
    const int32_t x = int32_t(r() % 60) - 10, y = int32_t(r() % 50) - 10;
    VFX_shape_draw(&p, t.data.get(), 0, x, y);
    VFX_shape_translate_draw(&p, t.data.get(), 0, x, y);
    AG_shape_draw(&p, t.data.get(), 0, x, y);
    AG_shape_translate_draw(&p, t.data.get(), 0, x, y);
    AG_shape_fill(&p, t.data.get(), 0, x, y);
    AG_shape_translate_fill(&p, t.data.get(), 0, x, y);
    // AG_shape_transform's buffer is the shape's size (its largest, 0x1fa40 bytes, here).
    std::unique_ptr<uint8_t[]> temp(new uint8_t[0x1fa40]);
    AG_shape_transform(&p, t.data.get(), 0, x, y, temp.get(), int32_t(r() & 1), int32_t(r() & 1));
    AG_shape_translate_transform(&p, t.data.get(), 0, x, y, temp.get(), int32_t(r() & 1), int32_t(r() & 1));
    // VFX_shape_transform's buffer: the shape's resolution, as its caller sizes it.
    const uint32_t res = VFX_shape_resolution(t.data.get(), 0);
    const uint64_t area = uint64_t((res >> 16) & 0xffff) * (res & 0xffff);
    if (area <= 0x40000) {
      std::unique_ptr<uint8_t[]> buffer(new uint8_t[area ? area : 1]);
      VFX_shape_transform(&p, t.data.get(), 0, x, y, buffer.get(), int32_t(r() % 3600), 0x8000 + int32_t(r() % 0x20000),
                          0x10000, int32_t(r() & 1));
    }
  }
  int32_t rect[4];
  VFX_shape_visible_rectangle(t.data.get(), 0, 3, 4, 0, rect);
  VFX_shape_bounds(t.data.get(), 0);
  VFX_shape_origin(t.data.get(), 0);
  VFX_shape_minxy(t.data.get(), 0);
  std::unique_ptr<uint8_t[]> palette(new uint8_t[768]);
  VFX_shape_palette(t.data.get(), 0, palette.get());
  // The colors: the caller's array holds as many as fit in the table.
  std::unique_ptr<uint32_t[]> colors(new uint32_t[t.size / 4 + 1]());
  VFX_shape_colors(t.data.get(), 0, colors.get());
  VFX_shape_set_colors(t.data.get(), 0, colors.get());
  const int64_t count = uint32_t(VFX_shape_count(t.data.get()));
  // The lists: one entry a shape the table says it has, those inside the table at most.
  const int64_t inside = t.size >= 8 ? int64_t(t.size - 8) / 8 : 0;
  const size_t room = size_t(std::max<int64_t>(1, std::min<int64_t>(count, inside)));
  std::unique_ptr<uint32_t[]> list(new uint32_t[room]);
  VFX_shape_list(t.data.get(), list.get());
  VFX_shape_palette_list(t.data.get(), list.get());
  VFX_shape_remap_colors(t.data.get(), 0);
}

void allTiles(const std::vector<uint8_t>& dnah, const std::vector<uint8_t>& terrain, std::mt19937& r) {
  Exact d(dnah), t(terrain);
  Screen s(40, 30);
  const PANE panes[] = {{&s.window, 0, 0, 39, 29}, {&s.window, 5, 4, 20, 18}, {&s.window, -20, -20, 80, 80}};
  for (const PANE& p0 : panes) {
    PANE p = p0;
    const int32_t x = int32_t(r() % 60) - 10, y = int32_t(r() % 50) - 10;
    fastShapeDraw(&p, d.data.get(), 0, x, y, nullptr, 0);
    fastShapeDraw(&p, d.data.get(), 0, x, y, xlat, 0);
    VFX_nTile_draw(&p, t.data.get(), x, y, nullptr);
    VFX_nTile_draw(&p, t.data.get(), x, y, reinterpret_cast<uint8_t*>(intptr_t(-1)));
    VFX_nTile_draw(&p, t.data.get(), x, y, xlat);
  }
}

std::vector<uint8_t> bytes(std::mt19937& r, size_t n) {
  std::vector<uint8_t> v(n);
  for (auto& b : v) b = uint8_t(r());
  return v;
}

}  // namespace

// Shapes damaged the ways the game's tables are and worse: each path must end inside the table and the window.
TEST(shape_bounds_damaged) {
  const uint32_t stale = sprites::staleTables();
  std::mt19937 r(37);
  for (int i = 0; i < 256; ++i) xlat[i] = uint8_t(255 - i);
  // Rows with no end, runs and literals far wider than the box, a skip past the window, a box of 2^31 rows, a box
  // of none, a header cut short, an offset past the table, a literal whose bytes run past the table.
  allVfx(vfxTable(0, 0, 9, 9, {0x15, 1, 2}), r);
  allVfx(vfxTable(0, 0, 3, 3, {0xfe, 7, 0xff, 1, 2, 3, 0}), r);
  allVfx(vfxTable(-5, -5, 5, 5, {1, 200, 0xfe, 9, 1, 255, 0xfe, 9, 0}), r);
  allVfx(vfxTable(0, 0, 4, 0x7ffffff0, {0x06, 3, 0}), r);
  allVfx(vfxTable(0, 0, 0x7fffffff, 2, {0xfe, 3, 0xfe, 3, 0xfe, 3}), r);
  allVfx(vfxTable(3, 3, 2, 2, {}), r);
  {
    std::vector<uint8_t> v = vfxTable(0, 0, 9, 9, {0x06, 1, 0});
    v.resize(30);  // the header cut short
    allVfx(v, r);
  }
  {
    std::vector<uint8_t> v = vfxTable(0, 0, 9, 9, {0x06, 1, 0});
    put32(v, 8, 0x7fff0000);  // the shape's offset far past the table
    put32(v, 12, uint32_t(v.size() - 2));  // its colors at the table's end
    allVfx(v, r);
    put32(v, 8, uint32_t(v.size()));  // the offset at the table's end (the game's placeholders)
    put32(v, 4, 0xffffffff);  // and a count of 2^32
    allVfx(v, r);
  }
  allVfx(vfxTable(0, 0, 50, 3, {0xff, 1, 2, 3}), r);
  allVfx({'1', '.', '1', '0'}, r);
  allVfx({}, r);
  // Overlay (DNAH) and terrain tiles: rows with no end, runs past the width, offsets past the item, an item cut short.
  allTiles(dnahTable(4, 8, {{0x7f, 3}, {0xff, 1, 2}, {}, {0x05}}), tile(4, 8, {{0, 1, 2}, {200, 1}, {}, {3}}), r);
  {
    std::vector<uint8_t> d = dnahTable(3, 6, {{0x03, 1, 0x83, 1, 2, 3}, {0x06, 9}, {0x86, 1}});
    put16(d, 0x10 + 0xc + 2, 0xfff0);  // a row offset past the item
    std::vector<uint8_t> t = tile(3, 6, {{0, 1, 2, 3}, {1, 1}, {2, 2}});
    put32(t, 8, 0x7ffffff0);  // a row offset past the tile
    allTiles(d, t, r);
    d.resize(0x18);
    t.resize(6);
    allTiles(d, t, r);
  }
  allTiles({}, {}, r);
  // A box of 65,536 by 65,536 (its area 0 in 32 bits) for AG_shape_transform.
  allVfx(vfxTable(0, 0, 0xffff, 0xffff, {0x06, 3, 0}), r);
  EXPECT(sprites::staleTables() == stale);
}

// Random damage to small shapes, tiles and tables: every path must end inside them.
TEST(shape_bounds_random) {
  const uint32_t stale = sprites::staleTables();
  std::mt19937 r(370);
  for (int i = 0; i < 256; ++i) xlat[i] = uint8_t(i * 7);
  const std::vector<std::vector<uint8_t>> shapes = {
      vfxTable(-2, -1, 5, 3, {0x0c, 4, 0x07, 1, 2, 3, 0, 1, 2, 0x04, 9, 0, 0x0e, 5, 0, 0x03, 7, 0x03, 8, 0, 0x0c, 2, 0}),
      vfxTable(0, 0, 0, 0, {0x03, 0, 0}),  // an alpha shape (its rows start with the word 3)
  };
  int drawn = 0;
  for (int k = 0; k < 3000; ++k) {
    std::vector<uint8_t> v = shapes[size_t(k) % shapes.size()];
    switch (r() % 4) {
      case 0: v.resize(r() % (v.size() + 1)); break;
      case 1:
        for (int i = int(r() % 6); i >= 0; --i) v[r() % v.size()] = uint8_t(r());
        break;
      case 2: {
        const std::vector<uint8_t> more = bytes(r, r() % 64);
        v.insert(v.end(), more.begin(), more.end());
        break;
      }
      default:
        for (int i = int(r() % 3); i >= 0; --i) v[8 + r() % 32] = uint8_t(r() & 1 ? 0xff : r());
    }
    allVfx(v, r);
    std::vector<uint8_t> d = dnahTable(3, 5, {{0x02, 4, 0x83, 1, 2, 3}, {0x05, 6}, {0x81, 9, 0x04, 1}});
    std::vector<uint8_t> t = tile(3, 5, {{0, 1, 2, 3, 4, 5}, {1, 6, 7}, {0, 8, 8, 8}});
    for (int i = int(r() % 4); i >= 0; --i) d[r() % d.size()] = uint8_t(r());
    for (int i = int(r() % 4); i >= 0; --i) t[r() % t.size()] = uint8_t(r());
    if (r() % 3 == 0) d.resize(r() % (d.size() + 1));
    if (r() % 3 == 0) t.resize(r() % (t.size() + 1));
    allTiles(d, t, r);
    ++drawn;
  }
  EXPECT(drawn == 3000);
  EXPECT(sprites::staleTables() == stale);
}

// The registry: a table nobody registered draws nothing, a forgotten one neither; a range registered over one never
// forgotten is counted (and asserts, in debug and sanitizer builds, unless turned off); a block held twice stays until
// both let go; a Shape holds its block.
TEST(shape_bounds_registry) {
  const std::vector<uint8_t> table = vfxTable(0, 0, 3, 0, {0x08, 7, 0});
  Screen s(8, 2);
  PANE p{&s.window, 0, 0, 7, 1};
  std::unique_ptr<uint8_t[]> t(new uint8_t[table.size()]);
  std::memcpy(t.get(), table.data(), table.size());
  VFX_shape_draw(&p, t.get(), 0, 0, 0);
  EXPECT(s.buffer[0] == 0xee);  // unregistered: nothing
  sprites::registerTable(t.get(), table.size());
  VFX_shape_draw(&p, t.get(), 0, 0, 0);
  EXPECT(s.buffer[0] == 7 && s.buffer[3] == 7 && s.buffer[4] == 0xee);
  EXPECT(VFX_shape_count(t.get()) == 1);
  sprites::registerTable(t.get(), table.size());  // a second holder of the same block
  sprites::forgetTable(t.get());
  EXPECT(VFX_shape_count(t.get()) == 1);
  sprites::forgetTable(t.get());
  EXPECT(VFX_shape_count(t.get()) == 0);  // forgotten (the last range found isn't kept past a forget)
  std::memset(s.buffer.get(), 0xee, 16);
  AG_shape_draw(&p, t.get(), 0, 0, 0);
  EXPECT(s.buffer[0] == 0xee);
  // A stale range: registered over without a forget.
  const bool was = sprites::assertOnStaleTables(false);
  const uint32_t before = sprites::staleTables();
  sprites::registerTable(t.get(), table.size());
  sprites::registerTable(t.get() + 4, 8);
  EXPECT(sprites::staleTables() == before + 1);
  EXPECT(VFX_shape_count(t.get()) == 0);  // the old range replaced
  sprites::forgetTable(t.get() + 4);
  sprites::assertOnStaleTables(was);
  // A Shape holds its block from init, and lets go when it drops the table or ends.
  {
    Shape shape;
    EXPECT(shape.init(t.get(), nullptr, int32_t(table.size())) == 0);
    EXPECT(VFX_shape_count(t.get()) == 1);
  }
  EXPECT(VFX_shape_count(t.get()) == 0);
  {
    Shape shape;
    EXPECT(shape.init(t.get(), nullptr, 12) == -3);  // the first shape at the size or past: the table dropped
    EXPECT(VFX_shape_count(t.get()) == 0);
  }
  EXPECT(sprites::staleTables() == before + 1);
  // The cache: two tables drawn in turn, each its own.
  const std::vector<uint8_t> other = vfxTable(0, 0, 1, 0, {0x04, 9, 0});
  Exact a(table), b(other);
  std::memset(s.buffer.get(), 0xee, 16);
  VFX_shape_draw(&p, a.data.get(), 0, 0, 0);
  VFX_shape_draw(&p, b.data.get(), 0, 0, 1);
  EXPECT(s.buffer[0] == 7 && s.buffer[8] == 9 && s.buffer[9] == 9 && s.buffer[10] == 0xee);
}

// A global holding a table at exit: the registry is still there when its destructor runs (a crash is a signal, not 0).
TEST(shape_table_held_at_exit) { EXPECT(std::system("\"" MCG_EXIT_HELD_PATH "\"") == 0); }
