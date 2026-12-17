// MC1-431: docs/compact.md
#include "frontend/sdl/compact.h"

#include <cstring>
#include <set>
#include <sstream>

#include "rekit/files.h"

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "../../../extern/dr_flac/dr_flac.h"

namespace sdlfe::compact {
namespace {

std::vector<std::string> split(const std::string& line) {
  std::vector<std::string> out;
  size_t at = 0;
  for (;;) {
    const size_t tab = line.find('\t', at);
    out.push_back(line.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
    if (tab == std::string::npos) return out;
    at = tab + 1;
  }
}

bool isHex64(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

void put32(std::vector<uint8_t>& v, uint32_t x) {
  for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i)));
}
void put16(std::vector<uint8_t>& v, uint32_t x) {
  for (int i = 0; i < 2; ++i) v.push_back(uint8_t(x >> (8 * i)));
}

}  // namespace

bool parse(const std::string& text, Manifest* out, std::string* why) {
  std::istringstream in(text);
  std::string line;
  if (!std::getline(in, line) || line != kFormat) return *why = "it is not a compact copy of the game", false;
  Manifest m;
  std::set<std::string> seen;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    const std::vector<std::string> f = split(line);
    if (f[0] == "game" && f.size() == 3) {
      m.gameVersion = f[2];
    } else if (f[0] == "file" && f.size() == 6) {
      File file;
      file.form = f[1], file.sha256 = f[3], file.path = f[4], file.stored = f[5];
      if (file.form != "file" && file.form != "flac" && file.form != "packets") return *why = "a file's form is unknown: " + f[1], false;
      if (f[2].empty() || f[2].find_first_not_of("0123456789") != std::string::npos || f[2].size() > 12)
        return *why = "a file's size is not a number: " + f[2], false;
      file.size = std::stoll(f[2]);
      if (!isHex64(file.sha256)) return *why = "a file's sum is not a SHA-256: " + file.path, false;
      if (!rekit::is_safe_relative(file.path) || !rekit::is_safe_relative(file.stored))
        return *why = "a path is not a plain relative one: " + file.path, false;
      if (!seen.insert(file.path).second) return *why = "a file is listed twice: " + file.path, false;
      m.files.push_back(file);
    } else if (f[0] != "made-by" && f[0] != "source" && f[0] != "encoder" && f[0] != "left-out") {
      return *why = "a line is not understood: " + line.substr(0, 40), false;
    }
  }
  if (m.files.empty()) return *why = "it lists no files", false;
  *out = m;
  return true;
}

bool flacToWav(const uint8_t* data, size_t size, std::vector<uint8_t>* wav, std::string* why) {
  drflac* flac = drflac_open_memory(data, size, nullptr);
  if (!flac) return *why = "a music file does not decode", false;
  const uint32_t channels = flac->channels, rate = flac->sampleRate;
  const uint64_t frames = flac->totalPCMFrameCount;
  if (flac->bitsPerSample != 16 || channels == 0 || channels > 2 || frames == 0 || frames * channels * 2 > 0xffffffd0ull) {
    drflac_close(flac);
    return *why = "a music file is not 16-bit PCM sound", false;
  }
  std::vector<int16_t> pcm(size_t(frames) * channels);
  const uint64_t got = drflac_read_pcm_frames_s16(flac, frames, pcm.data());
  drflac_close(flac);
  if (got != frames) return *why = "a music file ends early", false;
  const uint32_t bytes = uint32_t(frames * channels * 2);
  wav->clear();
  wav->reserve(44 + bytes);
  wav->insert(wav->end(), {'R', 'I', 'F', 'F'});
  put32(*wav, 36 + bytes);
  wav->insert(wav->end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  put32(*wav, 16);
  put16(*wav, 1);
  put16(*wav, channels);
  put32(*wav, rate);
  put32(*wav, rate * channels * 2);
  put16(*wav, channels * 2);
  put16(*wav, 16);
  wav->insert(wav->end(), {'d', 'a', 't', 'a'});
  put32(*wav, bytes);
  for (int16_t s : pcm) put16(*wav, uint16_t(s));
  return true;
}

}  // namespace sdlfe::compact
