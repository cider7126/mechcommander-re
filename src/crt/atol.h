#pragma once
// _atol 0x007602bd, _atoi 0x00760348, _atof 0x007615f0.
// FIX (A): docs/fixes.md (crtAtol).
#include <cstdint>
#include <cstdlib>
#include <string>

inline bool crtIsSpace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
inline bool crtIsDigit(int c) { return c >= '0' && c <= '9'; }

inline int32_t crtAtol(const char* s) {
  while (crtIsSpace(static_cast<unsigned char>(*s))) s++;
  char sign = *s;
  if (*s == '-' || *s == '+') s++;
  uint32_t total = 0;
  while (crtIsDigit(static_cast<unsigned char>(*s))) total = total * 10 + uint32_t(*s++ - '0');
  return int32_t(sign == '-' ? 0u - total : total);
}

inline double crtAtof(const char* s) {
  while (crtIsSpace(static_cast<unsigned char>(*s))) s++;
  std::string num;
  if (*s == '-' || *s == '+') num += *s++;
  size_t digits = 0;
  while (crtIsDigit(static_cast<unsigned char>(*s))) num += *s++, digits++;
  if (*s == '.') {
    num += *s++;
    while (crtIsDigit(static_cast<unsigned char>(*s))) num += *s++, digits++;
  }
  if (!digits) return 0.0;
  if (*s == 'e' || *s == 'E' || *s == 'd' || *s == 'D') {
    const char* e = s + 1;
    std::string exp = "e";
    if (*e == '-' || *e == '+') exp += *e++;
    if (crtIsDigit(static_cast<unsigned char>(*e))) {
      while (crtIsDigit(static_cast<unsigned char>(*e))) exp += *e++;
      num += exp;
    }
  }
  const double value = std::strtod(num.c_str(), nullptr);
  return value == 0.0 ? 0.0 : value;
}
