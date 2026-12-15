#pragma once
#include <cmath>
#include <cstdint>

#include "crt/rand.h"

struct vector_2d {
  float x;
  float y;
};

struct vector_3d {
  float x;
  float y;
  float z;
};

// MCX.EXE 2.99.7.2601 @ 0x00658270 ??U@YAMAAVvector_3d@@0@Z (operator|)
inline double operator|(vector_3d& a, vector_3d& b) {
  double sum = double(a.z) * double(b.z);
  sum += double(a.y) * double(b.y);
  sum += double(a.x) * double(b.x);
  return sum;
}

// MCX.EXE 2.99.7.2601 @ 0x0063de20 ??H@YA?AVvector_3d@@AAV0@0@Z (operator+, emitted in Mactor.obj)
inline vector_3d operator+(const vector_3d& a, const vector_3d& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
// MCX.EXE 2.99.7.2601 @ 0x0063de60 ??G@YA?AVvector_3d@@AAV0@0@Z (operator-, emitted in Mactor.obj)
inline vector_3d operator-(const vector_3d& a, const vector_3d& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
// MCX.EXE 2.99.7.2601 @ 0x0063dea0 ??D@YA?AVvector_3d@@ABV0@AAM@Z (operator*, a vector by a float)
inline vector_3d operator*(const vector_3d& a, const float& s) { return {a.x * s, a.y * s, a.z * s}; }

// MCX.EXE 2.99.7.2601 @ 0x0063dee0 ??Xvector_3d@@QAEAAV0@AAM@Z (vector_3d::operator*=): the scale is read through its reference for each part
inline vector_3d& operator*=(vector_3d& v, const float& s) {
  v.x = s * v.x;
  v.y = v.y * s;
  v.z = v.z * s;
  return v;
}
// MCX.EXE 2.99.7.2601 @ 0x006af3f0 ??Yvector_3d@@QAEAAV0@AAV0@@Z (vector_3d::operator+=)
inline vector_3d& operator+=(vector_3d& v, const vector_3d& w) {
  v.x = w.x + v.x;
  v.y = w.y + v.y;
  v.z = w.z + v.z;
  return v;
}
// MCX.EXE 2.99.7.2601 @ 0x006015e0 ??0vector_3d@@QAE@AAV0@@Z (vector_3d copy constructor), 0x0063df10 ??4vector_3d@@QAEAAV0@AAV0@@Z
// (vector_3d::operator=), 0x006af3d0 ??4vector_2d@@QAEAAV0@AAV0@@Z (vector_2d::operator=): the structs' own memberwise copy, never
// declared.

// MCX.EXE 2.99.7.2601 @ 0x0066ea20 ?normalize@vector_3d@@QAEXXZ (vector_3d::normalize)
inline void normalize(vector_3d& v) {
  const double length = std::sqrt(double(v.x) * double(v.x) + double(v.y) * double(v.y) + double(v.z) * double(v.z));
  if (length != 0.0) {
    v.x = float(double(v.x) / length);
    v.y = float(double(v.y) / length);
    v.z = float(double(v.z) / length);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00664a30 ?magnitude@vector_3d@@QAEMXZ (vector_3d::magnitude)
inline double magnitude(const vector_3d& v) {
  return std::sqrt(double(v.x) * double(v.x) + double(v.y) * double(v.y) + double(v.z) * double(v.z));
}

// MCX.EXE 2.99.7.2601 @ 0x00644a30 (UnitX's initializer)
inline vector_3d UnitX{1.0f, 0.0f, 0.0f};  // 0x007d8f30
// MCX.EXE 2.99.7.2601 @ 0x00644a60 (UnitY's initializer)
inline vector_3d UnitY{0.0f, 1.0f, 0.0f};  // 0x007d8f40
// MCX.EXE 2.99.7.2601 @ 0x00644a90 (UnitZ's initializer)
inline vector_3d UnitZ{0.0f, 0.0f, 1.0f};  // 0x007d8f50
// MCX.EXE 2.99.7.2601 @ 0x00644ac0 (NULL_vector_3d's initializer): never read; preserved
inline vector_3d NULL_vector_3d{0.0f, 0.0f, 0.0f};  // 0x007d8f88

// MCX.EXE 2.99.7.2601 @ 0x00644b60 ?RandomNumber@@YAJJ@Z (RandomNumber): 0 to range-1, from the C runtime's rand.
inline int32_t RandomNumber(int32_t range) { return int32_t(crt_rand() * range) >> 15; }
// MCX.EXE 2.99.7.2601 @ 0x00644bb0 ?SignedRandomNumber@@YAJJ@Z (SignedRandomNumber): -range to range-1. Never called; preserved.
inline int32_t SignedRandomNumber(int32_t range) { return RandomNumber(int32_t(uint32_t(range) + uint32_t(range))) - range; }
