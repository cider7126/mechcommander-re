#pragma once
// FIX (A): docs/fixes.md (sprites::TPtr).
#include <cstdint>
#include <cstring>

#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "upgrades/fullcolor/fullcolor.h"

namespace sprites {

struct Canvas {
  uint8_t* buffer;
  int64_t size;
  explicit Canvas(const WINDOW* w) : buffer(w->buffer), size(0) {
    const int64_t width = int64_t(w->x_max) + 1, height = int64_t(w->y_max) + 1;
    if (width > 0 && height > 0) size = width * height;
  }
  bool inside(int64_t p) const { return p >= 0 && p < size; }
  void put(int64_t p, uint8_t v) const {
    if (inside(p)) buffer[p] = v;
  }
  uint8_t get(int64_t p) const { return inside(p) ? buffer[p] : 0; }
  // AlphaTable's blend of row `row` over the pixel at p (what the original's lookup gives); UPGRADE (full color):
  // docs/full-color.md keeps the exact color beside it when the setting is on.
  uint8_t blend(int64_t p, uint32_t row) const {
    const uint8_t dest = get(p);
    const uint8_t out = AlphaTable[row << 8 | dest];
    if (upgrades::fullcolor::on && inside(p)) upgrades::fullcolor::record(buffer, p, row, dest, out);
    return out;
  }
};

inline uint32_t u32at(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
inline uint16_t u16at(const uint8_t* p) {
  uint16_t v;
  std::memcpy(&v, p, 2);
  return v;
}
inline int64_t off32(uint32_t v) { return int64_t(int32_t(v)); }

// FIX (A): docs/fixes.md (sprites::Canvas).

void registerTable(const void* base, size_t size);
void forgetTable(const void* base);
void forgetTablesIn(const void* base, size_t size);
uint32_t staleTables();
size_t registeredTables();
bool assertOnStaleTables(bool on);

struct TPtr {
  const uint8_t* base = nullptr;
  int64_t size = 0;
  int64_t off = 0;

  uint8_t at(int64_t k) const {
    const int64_t i = off + k;
    return i >= 0 && i < size ? base[i] : 0;
  }
  uint8_t operator*() const { return at(0); }
  uint8_t operator[](int64_t k) const { return at(k); }
  TPtr& operator++() {
    ++off;
    return *this;
  }
  TPtr operator++(int) {
    TPtr t = *this;
    ++off;
    return t;
  }
  TPtr& operator+=(int64_t n) {
    off += n;
    return *this;
  }
  TPtr& operator-=(int64_t n) {
    off -= n;
    return *this;
  }
  TPtr operator+(int64_t n) const { return TPtr{base, size, off + n}; }
  TPtr operator-(int64_t n) const { return TPtr{base, size, off - n}; }
  int64_t operator-(const TPtr& o) const { return off - o.off; }
  bool operator==(const TPtr& o) const { return off == o.off; }
  bool operator!=(const TPtr& o) const { return off != o.off; }
  bool operator<(const TPtr& o) const { return off < o.off; }
  bool past() const { return off < 0 || off >= size; }
  int64_t left() const { return off >= 0 && off < size ? size - off : 0; }
  bool holds(int64_t k, int64_t n) const { return off + k >= 0 && n >= 0 && off + k + n <= size; }
  uint8_t* writable(int64_t k) const { return const_cast<uint8_t*>(base) + off + k; }
};

TPtr tableAt(const void* p);

inline uint32_t u32at(const TPtr& p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
inline uint16_t u16at(const TPtr& p) { return uint16_t(p[0] | p[1] << 8); }

inline TPtr shapeData(const void* table, int32_t shape) {
  const TPtr t = tableAt(table);
  return t + u32at(t + int32_t(uint32_t(shape) * 8 + 8));
}

class TableHold {
 public:
  TableHold() = default;
  TableHold(const TableHold&) = delete;
  TableHold& operator=(const TableHold&) = delete;
  ~TableHold() { release(); }
  void hold(const void* base, size_t size) {
    release();
    registerTable(base, size);
    base_ = base;
  }
  void release() {
    if (base_) forgetTable(base_);
    base_ = nullptr;
  }

 private:
  const void* base_ = nullptr;
};

}
