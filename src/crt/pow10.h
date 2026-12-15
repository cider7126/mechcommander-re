#pragma once
// __CIpow 0x00760d80 for 10 to the n, -40 <= n <= 20 (control word 0x27f).
// FIX (A): docs/fixes.md (crtPow10).
#include <cmath>
#include <cstdint>
#include <cstring>

inline double crtPow10(int32_t n) {
  static const uint64_t bits[61] = {
    0x37a16c262777578full,
    0x37d5c72fb1552d8eull,
    0x380b38fb9daa78c9ull,
    0x3841039d428a8b64ull,
    0x38754484932d2e58ull,
    0x38aa95a5b7f879c5ull,
    0x38e09d8792fb4c30ull,
    0x3914c4e977ba1f1dull,
    0x3949f623d5a8a706ull,
    0x398039d665896878ull,
    0x39b4484bfeebc277ull,
    0x39e95a5efea6b336ull,
    0x3a1fb0f6be505fd3ull,
    0x3a53ce9a36f23bfdull,
    0x3a88c240c4aecad7ull,
    0x3abef2d0f5da7db4ull,
    0x3af357c299a88e73ull,
    0x3b282db34012b22full,
    0x3b5e392010175ee1ull,
    0x3b92e3b40a0e9b30ull,
    0x3bc79ca10c92421aull,
    0x3bfd83c94fb6d29dull,
    0x3c32725dd1d243a0ull,
    0x3c670ef54646d485ull,
    0x3c9cd2b297d889a3ull,
    0x3cd203af9ee75604ull,
    0x3d06849b86a12b82ull,
    0x3d3c25c26849765full,
    0x3d719799812de9f9ull,
    0x3da5fd7fe1796494ull,
    0x3ddb7cdfd9d7bdb5ull,
    0x3e112e0be826d68full,
    0x3e45798ee2308c31ull,
    0x3e7ad7f29abcaf39ull,
    0x3eb0c6f7a0b5ed82ull,
    0x3ee4f8b588e368eeull,
    0x3f1a36e2eb1c4327ull,
    0x3f50624dd2f1a9f6ull,
    0x3f847ae147ae1479ull,
    0x3fb9999999999998ull,
    0x3ff0000000000000ull,
    0x4024000000000001ull,
    0x4059000000000003ull,
    0x408f40000000000bull,
    0x40c3880000000004ull,
    0x40f86a0000000002ull,
    0x412e848000000015ull,
    0x416312d00000000bull,
    0x4197d7840000000aull,
    0x41cdcd6500000009ull,
    0x4202a05f20000004ull,
    0x42374876e8000002ull,
    0x426d1a94a2000027ull,
    0x42a2309ce5400016ull,
    0x42d6bcc41e900019ull,
    0x430c6bf52634001cull,
    0x4341c37937e0800full,
    0x4376345785d8a011ull,
    0x43abc16d674ec811ull,
    0x43e158e460913d09ull,
    0x4415af1d78b58c48ull};
  if (n < -40 || n > 20) return std::pow(10.0, double(n));
  double value;
  std::memcpy(&value, &bits[n + 40], sizeof value);
  return value;
}
