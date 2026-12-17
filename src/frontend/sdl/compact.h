#pragma once
// MC1-431: the compact original (docs/compact.md): a manifest of plain text, and the music's FLAC.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sdlfe::compact {

constexpr const char* kManifestName = "mcg-compact.txt";
constexpr const char* kFormat = "mcg-compact 1";

// One file of the install the compact makes. form: "file" (stored as it is at `stored`), "flac" (a music WAV, stored
// as FLAC at `stored`) or "packets" (a packet file, stored as the folder `stored` that mcgpak unpacked). `sha256`
// and `size` are the finished file's, the disc install's.
struct File {
  std::string form, sha256, path, stored;
  int64_t size = 0;
};

struct Manifest {
  std::string gameVersion;
  std::vector<File> files;
};

// The manifest's text: false with `why` when it is not this format, or a line is not understood, or a path is not
// a safe relative one, or two lines name the same file.
bool parse(const std::string& text, Manifest* out, std::string* why);

// The WAV a music FLAC stands for: the 44-byte header of a PCM file and its samples. False with `why` when the FLAC
// does not decode or is not 16-bit.
bool flacToWav(const uint8_t* data, size_t size, std::vector<uint8_t>* wav, std::string* why);

}  // namespace sdlfe::compact
