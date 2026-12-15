#pragma once
// __cftof 0x0076401c.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

inline std::string crtFixed(double x, int precision) {
  std::string digits;
  int decpt;
  if (!std::isfinite(x)) {
    uint64_t u;
    std::memcpy(&u, &x, 8);
    bool indefinite = std::isnan(x) && u == 0xfff8000000000000ull;
    digits = std::isinf(x) ? "1#INF" : indefinite ? "1#IND" : "1#QNAN";
    decpt = 1;
  } else {
    char e[40];
    std::snprintf(e, sizeof e, "%.16e", std::fabs(x));
    digits = std::string(1, e[0]) + std::string(e + 2, 16);
    decpt = std::atoi(std::strchr(e, 'e') + 1) + 1;
    if (x == 0) decpt = 1;
  }
  int n = decpt + precision;
  if (n < 0) {
    digits.clear();
  } else if (n < int(digits.size())) {
    bool up = digits[size_t(n)] >= '5';
    digits.resize(size_t(n));
    if (up) {
      int i = n - 1;
      for (; i >= 0 && digits[size_t(i)] == '9'; --i) digits[size_t(i)] = '0';
      if (i >= 0) {
        digits[size_t(i)]++;
      } else {
        digits.insert(digits.begin(), '1');
        decpt++;
        digits.pop_back();
        if (n == 0) digits = "1";
      }
    }
  }
  auto digit = [&](int i) { return i >= 0 && i < int(digits.size()) ? digits[size_t(i)] : '0'; };
  std::string out = std::signbit(x) && x != 0 ? "-" : "";
  if (decpt <= 0) out += '0';
  for (int i = 0; i < decpt; ++i) out += digit(i);
  if (precision > 0) {
    out += '.';
    for (int i = 0; i < precision; ++i) out += digit(decpt + i);
  }
  return out;
}

// __cftog 0x007640fa.
inline std::string crtG(double x, int precision) {
  if (precision == 0) precision = 1;
  if (!std::isfinite(x)) {
    std::string s = crtFixed(x, precision - 1);
    while (s.back() == '0') s.pop_back();
    return s;
  }
  std::string digits;
  int decpt = 1;
  if (x != 0) {
    char e[40];
    std::snprintf(e, sizeof e, "%.16e", std::fabs(x));
    digits = std::string(1, e[0]) + std::string(e + 2, 16);
    decpt = std::atoi(std::strchr(e, 'e') + 1) + 1;
    if (precision < int(digits.size())) {
      bool up = digits[size_t(precision)] >= '5';
      digits.resize(size_t(precision));
      if (up) {
        int i = precision - 1;
        for (; i >= 0 && digits[size_t(i)] == '9'; --i) digits[size_t(i)] = '0';
        if (i >= 0) {
          digits[size_t(i)]++;
        } else {
          digits.insert(digits.begin(), '1');
          digits.pop_back();
          decpt++;
        }
      }
    }
  } else {
    digits = "0";
  }
  while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
  std::string out = std::signbit(x) && x != 0 ? "-" : "";
  const int magnitude = decpt - 1;
  if (magnitude < -4 || magnitude >= precision) {
    out += digits[0];
    if (digits.size() > 1) out += '.' + digits.substr(1);
    char exp[8];
    std::snprintf(exp, sizeof exp, "e%c%03d", magnitude < 0 ? '-' : '+', magnitude < 0 ? -magnitude : magnitude);
    return out + exp;
  }
  if (decpt <= 0) {
    out += "0." + std::string(size_t(-decpt), '0') + digits;
  } else if (decpt >= int(digits.size())) {
    out += digits + std::string(size_t(decpt) - digits.size(), '0');
  } else {
    out += digits.substr(0, size_t(decpt)) + '.' + digits.substr(size_t(decpt));
  }
  return out;
}

// __output 0x0076436a, "%0W.Pf".
inline std::string crtFixedZeroPad(double x, int width, int precision) {
  std::string s = crtFixed(x, precision);
  const size_t sign = !s.empty() && s[0] == '-' ? 1 : 0;
  if (int(s.size()) < width) s.insert(sign, size_t(width) - s.size(), '0');
  return s;
}
