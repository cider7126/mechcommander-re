// FIX (A): docs/fixes.md (SMACKW32.DLL).
#include "Smacker/smacker.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "GameOS/dsound.h"
#include "Lib/win32file.h"

namespace smk {

uint32_t (*clock)() = nullptr;

namespace {
dsound::Device* soundDevice = nullptr;

uint32_t now() {
  if (clock) return clock();
  using namespace std::chrono;
  return uint32_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

struct Bits {
  const uint8_t* p;
  size_t bytes;
  size_t pos = 0;

  Bits(const uint8_t* data, size_t size) : p(data), bytes(size) {}
  uint32_t bit() {
    const size_t at = pos++;
    return at < bytes * 8 ? (p[at >> 3] >> (at & 7)) & 1 : 0;
  }
  uint32_t get(int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) v |= bit() << i;
    return v;
  }
};

struct ByteTree {
  struct Node {
    int32_t child[2];
  };
  std::vector<Node> nodes;
  int32_t root = -1;
  bool present = false;

  int32_t build(Bits& b, int depth) {
    if (depth < 32 && b.bit()) {
      const int32_t at = int32_t(nodes.size());
      nodes.push_back({{0, 0}});
      const int32_t zero = build(b, depth + 1);
      const int32_t one = build(b, depth + 1);
      nodes[size_t(at)] = {{zero, one}};
      return at;
    }
    return -1 - int32_t(b.get(8));
  }
  void read(Bits& b) {
    nodes.clear();
    root = -1;
    present = b.bit() != 0;
    if (!present) return;
    root = build(b, 0);
    b.bit();
  }
  uint32_t decode(Bits& b) const {
    int32_t at = root;
    while (at >= 0) at = nodes[size_t(at)].child[b.bit()];
    return uint32_t(-1 - at);
  }
};

struct BigTree {
  struct Node {
    int32_t child[2];
  };
  struct Leaf {
    uint16_t value;
    int8_t escape;
  };
  std::vector<Node> nodes;
  std::vector<Leaf> leaves;
  int32_t root = 0;
  bool present = false;
  uint16_t escapes[3] = {};
  uint16_t last[3] = {};

  int32_t build(Bits& b, const ByteTree& lo, const ByteTree& hi, int depth) {
    if (depth < 32 && b.bit()) {
      const int32_t at = int32_t(nodes.size());
      nodes.push_back({{0, 0}});
      const int32_t zero = build(b, lo, hi, depth + 1);
      const int32_t one = build(b, lo, hi, depth + 1);
      nodes[size_t(at)] = {{zero, one}};
      return at;
    }
    const uint32_t l = lo.decode(b);
    const uint16_t v = uint16_t(l | (hi.decode(b) << 8));
    int8_t e = -1;
    for (int8_t i = 0; i < 3 && e < 0; ++i)
      if (v == escapes[i]) e = i;
    leaves.push_back({v, e});
    return -int32_t(leaves.size());
  }
  void read(Bits& b) {
    nodes.clear();
    leaves.clear();
    present = b.bit() != 0;
    if (!present) {
      leaves.push_back({0, -1});
      root = -1;
      return;
    }
    ByteTree lo, hi;
    lo.read(b);
    hi.read(b);
    for (uint16_t& e : escapes) e = uint16_t(b.get(16));
    root = build(b, lo, hi, 0);
    b.bit();
  }
  void reset() { last[0] = last[1] = last[2] = 0; }
  uint16_t decode(Bits& b) {
    int32_t at = root;
    while (at >= 0) at = nodes[size_t(at)].child[b.bit()];
    const Leaf& leaf = leaves[size_t(-1 - at)];
    const uint16_t v = leaf.escape >= 0 ? last[leaf.escape] : leaf.value;
    if (v != last[0]) {
      last[2] = last[1];
      last[1] = last[0];
      last[0] = v;
    }
    return v;
  }
};

uint8_t eightBit(uint32_t six) { return uint8_t((six & 15) * 4 + (six >> 4) * 65); }

const uint16_t RUNS[64] = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13,  14,  15,  16,
                           17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,  30,  31,  32,
                           33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45,  46,  47,  48,
                           49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 128, 256, 512, 1024, 2048};

}

struct Decoder {
  win32::HANDLE file = nullptr;
  uint32_t storedHeight = 0;
  uint32_t frameCount = 0;
  std::vector<uint32_t> sizes;
  std::vector<uint8_t> types;
  std::vector<uint32_t> offsets;
  BigTree mmap, mclr, full, type;
  std::vector<uint8_t> frame;
  size_t videoAt = 0;
  std::vector<uint8_t> track[7];
  uint32_t wantTracks = 0;
  uint8_t remap[256];
  bool remapped = false;
  uint8_t* buffer = nullptr;
  uint32_t pitch = 0, left = 0, top = 0;
  uint32_t period = 0;
  uint32_t due = 0xffffffff;
  bool go = false;
  dsound::Buffer* sound[7] = {};
  uint32_t soundBytes[7] = {};
  uint32_t soundAt[7] = {};
  uint8_t silence[7] = {};
  // FIX (A): docs/fixes.md (SmackWait): where the sound has played to and where the frames' sound has been written to, in
  // bytes since the start, so the movie can follow the sound.
  uint32_t lastPlay[7] = {};
  uint64_t played[7] = {};
  uint64_t written[7] = {};
  bool started[7] = {};
  uint32_t startFrame[7] = {};
  uint32_t curFrame = 0;
  uint32_t advancedAt[7] = {};
};

namespace {
Decoder* of(Smack* s) { return s->decoder; }

void readPalette(Smack* s, const uint8_t* p, size_t size) {
  uint8_t old[768];
  std::memcpy(old, s->Palette, 768);
  size_t at = 1;
  uint32_t i = 0;
  auto next = [&]() -> uint32_t { return at < size ? p[at++] : 0; };
  while (i < 256) {
    const uint32_t t = next();
    if (t & 0x80) {
      i += (t & 0x7f) + 1;
    } else if (t & 0x40) {
      uint32_t n = (t & 0x3f) + 1;
      uint32_t from = next();
      while (n-- && i < 256 && from < 256) {
        std::memcpy(s->Palette + 3 * i, old + 3 * from, 3);
        ++i;
        ++from;
      }
    } else {
      s->Palette[3 * i] = eightBit(t & 0x3f);
      s->Palette[3 * i + 1] = eightBit(next() & 0x3f);
      s->Palette[3 * i + 2] = eightBit(next() & 0x3f);
      ++i;
    }
  }
}

void readSound(Decoder* d, int k, uint32_t rate, const uint8_t* p, size_t size) {
  std::vector<uint8_t>& out = d->track[k];
  out.clear();
  if (!(rate & 0x80000000)) {
    out.assign(p, p + size);
    return;
  }
  if (size < 4) return;
  uint32_t unpacked;
  std::memcpy(&unpacked, p, 4);
  Bits b(p + 4, size - 4);
  if (!b.bit()) return;
  const int stereo = int(b.bit());
  const int sixteen = int(b.bit());
  ByteTree trees[4];
  for (int i = 0; i < (1 << (stereo + sixteen)); ++i) trees[i].read(b);
  out.resize(unpacked);
  const int channels = stereo + 1;
  if (sixteen) {
    int16_t pred[2] = {};
    for (int c = stereo; c >= 0; --c) {
      const uint32_t v = b.get(16);
      pred[c] = int16_t(((v & 0xff) << 8) | (v >> 8));
    }
    const uint32_t samples = unpacked / 2;
    for (uint32_t i = 0; i < samples; ++i) {
      const int c = int(i) % channels;
      if (i >= uint32_t(channels)) {
        const uint32_t lo = trees[2 * c].decode(b);
        const uint32_t hi = trees[2 * c + 1].decode(b);
        pred[c] = int16_t(pred[c] + int16_t(lo | (hi << 8)));
      }
      std::memcpy(&out[2 * i], &pred[c], 2);
    }
  } else {
    uint8_t pred[2] = {};
    for (int c = stereo; c >= 0; --c) pred[c] = uint8_t(b.get(8));
    for (uint32_t i = 0; i < unpacked; ++i) {
      const int c = int(i) % channels;
      if (i >= uint32_t(channels)) pred[c] = uint8_t(pred[c] + uint8_t(trees[c].decode(b)));
      out[i] = pred[c];
    }
  }
}

uint32_t lead(Decoder* d, int k) {
  return d->soundBytes[k] / 24;
}

// How far the sound has played since the last look (the ring is two seconds, and a look comes far oftener).
void poll(Decoder* d, int k) {
  dsound::Buffer* b = d->sound[k];
  uint32_t at = 0, ahead = 0;
  if (!d->started[k] || b->GetCurrentPosition(&at, &ahead) != dsound::DS_OK) return;
  const uint32_t ring = d->soundBytes[k];
  const uint32_t moved = (at + ring - d->lastPlay[k]) % ring;
  if (moved != 0) d->advancedAt[k] = now();
  d->played[k] += moved;
  d->lastPlay[k] = at;
}

void play(Decoder* d, int k) {
  dsound::Buffer* b = d->sound[k];
  const std::vector<uint8_t>& t = d->track[k];
  if (!b || t.empty()) return;
  const uint32_t ring = d->soundBytes[k];
  auto put = [&](uint32_t from, const uint8_t* src, uint8_t fill, uint32_t n) {
    void *p1, *p2;
    uint32_t n1 = 0, n2 = 0;
    if (b->Lock(from, n, &p1, &n1, &p2, &n2, 0) != dsound::DS_OK) return;
    if (src) {
      std::memcpy(p1, src, n1);
      if (n2) std::memcpy(p2, src + n1, n2);
    } else {
      std::memset(p1, fill, n1);
      if (n2) std::memset(p2, fill, n2);
    }
    b->Unlock(p1, n1, p2, n2);
  };
  poll(d, k);
  const uint32_t n = std::min<uint32_t>(uint32_t(t.size()), ring / 4 * 3);  // FIX (A): docs/fixes.md (SmackWait): the first frame's sound is more than half the ring.
  if (d->started[k] && d->written[k] < d->played[k]) {
    // FIX (A): the sound ran past what was written (a late frame): the next frames go just ahead of where it is now, so
    // they aren't played a ring late. docs/fixes.md (SmackWait).
    const uint32_t gap = ring / 50;
    const uint32_t from = d->lastPlay[k];
    put(from, nullptr, d->silence[k], std::min<uint32_t>(gap + n, ring / 2));
    d->soundAt[k] = (from + gap) % ring;
    d->written[k] = d->played[k] + gap;
  }
  put(d->soundAt[k], t.data(), 0, n);
  d->soundAt[k] = (d->soundAt[k] + n) % ring;
  d->written[k] += n;
  put(d->soundAt[k], nullptr, d->silence[k], ring / 4);
  uint32_t status = 0;
  b->GetStatus(&status);
  if (!(status & dsound::DSBSTATUS_PLAYING) && d->written[k] >= lead(d, k)) {
    d->started[k] = true;
    d->startFrame[k] = d->curFrame;
    d->lastPlay[k] = 0;
    d->played[k] = 0;
    d->advancedAt[k] = now();
    b->SetCurrentPosition(0);
    b->Play(0, 0, dsound::DSBPLAY_LOOPING);
  }
}

bool readFrame(Smack* s, uint32_t n) {
  Decoder* d = of(s);
  d->curFrame = n;
  const uint32_t size = d->sizes[n] & ~3u;
  d->frame.assign(size, 0);
  uint32_t got = 0;
  win32::SetFilePointer(d->file, int32_t(d->offsets[n]), win32::FILE_BEGIN);
  win32::ReadFile(d->file, d->frame.data(), size, &got);
  const uint8_t type = d->types[n];
  size_t at = 0;
  s->NewPalette = 0;
  if (type & 1) {
    const size_t len = at < size ? size_t(d->frame[at]) * 4 : 0;
    uint8_t before[768];
    std::memcpy(before, s->Palette, 768);
    readPalette(s, d->frame.data() + at, std::min<size_t>(len, size - at));
    s->NewPalette = std::memcmp(before, s->Palette, 768) != 0;
    at += len;
  }
  for (int k = 0; k < 7; ++k) {
    d->track[k].clear();
    if (!(type & (2 << k))) continue;
    uint32_t len = 0;
    if (at + 4 <= size) std::memcpy(&len, &d->frame[at], 4);
    if (len < 4 || at + len > size) len = uint32_t(size - at);
    if (d->wantTracks & (1u << k)) {
      readSound(d, k, s->TrackType[k], d->frame.data() + at + 4, len - 4);
      play(d, k);
    }
    at += len;
  }
  d->videoAt = std::min<size_t>(at, size);
  s->FrameNum = n;
  return true;
}

void decodeVideo(Smack* s) {
  Decoder* d = of(s);
  if (!d->buffer) return;
  Bits b(d->frame.data() + d->videoAt, d->frame.size() - d->videoAt);
  d->mmap.reset();
  d->mclr.reset();
  d->full.reset();
  d->type.reset();
  const uint32_t across = s->Width / 4;
  const uint32_t blocks = across * (d->storedHeight / 4);
  const uint32_t yflags = s->SmackerType & 6;
  const uint8_t* map = d->remap;
  auto px = [&](uint32_t c) { return d->remapped ? map[c & 0xff] : uint8_t(c); };
  uint8_t block[16];
  uint32_t at = 0;
  while (at < blocks) {
    const uint16_t t = d->type.decode(b);
    uint32_t run = RUNS[(t >> 2) & 0x3f];
    const uint32_t kind = t & 3;
    for (; run && at < blocks; --run, ++at) {
      bool draw = true;
      switch (kind) {
        case 0: {
          const uint16_t colors = d->mclr.decode(b);
          uint32_t bits = d->mmap.decode(b);
          const uint8_t one = px(colors >> 8), zero = px(colors);
          for (uint8_t& p : block) {
            p = (bits & 1) ? one : zero;
            bits >>= 1;
          }
          break;
        }
        case 1:
          for (int r = 0; r < 4; ++r) {
            uint16_t v = d->full.decode(b);
            block[4 * r + 2] = px(v);
            block[4 * r + 3] = px(v >> 8);
            v = d->full.decode(b);
            block[4 * r] = px(v);
            block[4 * r + 1] = px(v >> 8);
          }
          break;
        case 2:
          draw = false;
          break;
        default:
          std::memset(block, px(t >> 8), 16);
          break;
      }
      if (!draw) continue;
      const uint32_t x = d->left + (at % across) * 4;
      const uint32_t y = (at / across) * 4;
      for (uint32_t r = 0; r < 4; ++r) {
        const uint32_t row = yflags ? 2 * (y + r) : y + r;
        for (uint32_t twice = 0; twice < (yflags & 4 ? 2u : 1u); ++twice) {
          const uint32_t out = d->top + row + twice;
          std::memcpy(d->buffer + size_t(out) * d->pitch + x, block + 4 * r, 4);
        }
      }
    }
  }
}

}

const uint8_t* trackData(Smack* s, int k, uint32_t* bytes) {
  const std::vector<uint8_t>& t = of(s)->track[k];
  *bytes = uint32_t(t.size());
  return t.data();
}

}

Smack* SmackOpen(const char* name, uint32_t flags, uint32_t extrabuf) {
  (void)extrabuf;
  win32::HANDLE f = win32::CreateFileA(name, win32::GENERIC_READ, win32::OPEN_EXISTING);
  if (!f) return nullptr;
  uint8_t head[0x68];
  uint32_t got = 0;
  if (!win32::ReadFile(f, head, sizeof head, &got) || got != sizeof head ||
      (std::memcmp(head, "SMK2", 4) != 0 && std::memcmp(head, "SMK4", 4) != 0)) {
    win32::CloseHandle(f);
    return nullptr;
  }
  auto* s = new Smack{};
  auto* d = new smk::Decoder;
  s->decoder = d;
  d->file = f;
  auto u32 = [&](size_t at) {
    uint32_t v;
    std::memcpy(&v, head + at, 4);
    return v;
  };
  s->Version = u32(0);
  s->Width = u32(4);
  d->storedHeight = u32(8);
  s->Frames = u32(12);
  s->MSPerFrame = int32_t(u32(16));
  s->SmackerType = u32(20);
  s->Height = d->storedHeight * ((s->SmackerType & 6) ? 2 : 1);
  for (int k = 0; k < 7; ++k) s->LargestInTrack[k] = u32(24 + 4 * k);
  s->tablesize = u32(0x34);
  s->codesize = u32(0x38);
  s->absize = u32(0x3c);
  s->detailsize = u32(0x40);
  s->typesize = u32(0x44);
  for (int k = 0; k < 7; ++k) s->TrackType[k] = u32(0x48 + 4 * k);
  s->OpenFlags = flags;
  d->frameCount = s->Frames + (s->SmackerType & 1);
  d->sizes.resize(d->frameCount);
  d->types.resize(d->frameCount);
  win32::ReadFile(f, d->sizes.data(), 4 * d->frameCount, &got);
  win32::ReadFile(f, d->types.data(), d->frameCount, &got);
  std::vector<uint8_t> trees(s->tablesize);
  win32::ReadFile(f, trees.data(), s->tablesize, &got);
  smk::Bits b(trees.data(), trees.size());
  d->mmap.read(b);
  d->mclr.read(b);
  d->full.read(b);
  d->type.read(b);
  uint32_t at = 0x68 + 5 * d->frameCount + s->tablesize;
  d->offsets.resize(d->frameCount);
  for (uint32_t i = 0; i < d->frameCount; ++i) {
    d->offsets[i] = at;
    at += d->sizes[i] & ~3u;
  }
  for (int k = 0; k < 7; ++k)
    if ((flags & (SMACKTRACK1 << k)) && (s->TrackType[k] & 0x40000000)) d->wantTracks |= 1u << k;
  if (d->frameCount == 0) {
    SmackClose(s);
    return nullptr;
  }
  d->period = s->MSPerFrame > 0 ? uint32_t(s->MSPerFrame) * 100 : uint32_t(-int64_t(s->MSPerFrame));
  // FIX (A): docs/fixes.md (SmackOpen).
  for (int k = 0; k < 7 && smk::soundDevice; ++k) {
    if (!(d->wantTracks & (1u << k))) continue;
    const uint32_t t = s->TrackType[k];
    dsound::WaveFormat fmt;
    fmt.formatTag = 1;
    fmt.channels = (t & 0x10000000) ? 2 : 1;
    fmt.bitsPerSample = (t & 0x20000000) ? 16 : 8;
    fmt.samplesPerSec = t & 0xffffff;
    fmt.blockAlign = uint16_t(fmt.channels * fmt.bitsPerSample / 8);
    fmt.avgBytesPerSec = fmt.samplesPerSec * fmt.blockAlign;
    dsound::BufferDesc desc;
    desc.flags = dsound::DSBCAPS_CTRLVOLUME | dsound::DSBCAPS_CTRLPAN;
    desc.bufferBytes = 2 * fmt.avgBytesPerSec;
    desc.format = &fmt;
    if (desc.bufferBytes == 0 || smk::soundDevice->CreateSoundBuffer(&desc, &d->sound[k], nullptr) != dsound::DS_OK)
      continue;
    d->soundBytes[k] = desc.bufferBytes;
    d->silence[k] = fmt.bitsPerSample == 8 ? 0x80 : 0;
    void *p1, *p2;
    uint32_t n1 = 0, n2 = 0;
    if (d->sound[k]->Lock(0, desc.bufferBytes, &p1, &n1, &p2, &n2, 0) == dsound::DS_OK) {
      std::memset(p1, d->silence[k], n1);
      d->sound[k]->Unlock(p1, n1, p2, n2);
    }
  }
  smk::readFrame(s, 0);
  return s;
}

void SmackClose(Smack* s) {
  if (!s) return;
  for (dsound::Buffer*& b : s->decoder->sound) {
    if (!b) continue;
    b->Stop();
    b->Release();
    b = nullptr;
  }
  if (s->decoder->file) win32::CloseHandle(s->decoder->file);
  delete s->decoder;
  delete s;
}

void SmackToBuffer(Smack* s, uint32_t left, uint32_t top, uint32_t pitch, uint32_t height, void* buf,
                   uint32_t flags) {
  (void)flags;
  smk::Decoder* d = s->decoder;
  d->buffer = static_cast<uint8_t*>(buf);
  d->left = left;
  d->top = top;
  d->pitch = pitch;
  (void)height;
  s->LeftOfs = left;
  s->TopOfs = top;
}

uint32_t SmackDoFrame(Smack* s) {
  smk::decodeVideo(s);
  return 0;
}

void SmackNextFrame(Smack* s) {
  const uint32_t n = s->FrameNum + 1;
  s->decoder->go = false;
  smk::readFrame(s, n < s->Frames ? n : 0);
}

uint32_t SmackToBufferRect(Smack* s, uint32_t surfaceType) {
  (void)s;
  (void)surfaceType;
  return 0;
}

// FIX (A): docs/fixes.md (SmackWait).
uint32_t SmackWait(Smack* s) {
  if (!s) return 0;
  smk::Decoder* d = s->decoder;
  if (d->go) return 0;
  const uint32_t t = smk::now() * 100;
  if (d->due == 0xffffffff) {
    d->due = t + d->period;
    return 1;
  }
  // FIX (A): docs/fixes.md (SmackWait): with sound playing, the next frame is due when the sound has played to within
  // a lead of what is written, as the library had it; with the sound stalled for a second, or none, the clock.
  for (int k = 0; k < 7; ++k) {
    if (!d->started[k] || !d->sound[k]) continue;
    smk::poll(d, k);
    if (smk::now() - d->advancedAt[k] > 1000) break;
    // The next frame is due when the sound has played as far as that frame's place in it (the frames' sound counted from
    // the one it started at), a little short of it when the sound written ahead is less than the lead.
    const int64_t n = int64_t(s->FrameNum) + 1 - int64_t(d->startFrame[k]);
    const uint64_t frameBytes = uint64_t(d->soundBytes[k] / 2) * d->period / 100000;
    const int64_t after = int64_t(d->written[k]) + int64_t(frameBytes) - n * int64_t(frameBytes);
    const int64_t shortBy = std::max<int64_t>(0, int64_t(smk::lead(d, k)) - after);
    if (int64_t(d->played[k]) + shortBy < n * int64_t(frameBytes)) return 1;
    d->due = t + d->period;
    d->go = true;
    return 0;
  }
  if (t < d->due) return 1;
  d->due += d->period;
  if (t - d->due > d->period) d->due = t + d->period;
  if (d->period) d->go = true;
  return 0;
}

void SmackColorRemap(Smack* s, const void* pal, uint32_t count, uint32_t paltype) {
  if (!s) return;
  smk::Decoder* d = s->decoder;
  if (count > 256) count = 256;
  uint32_t r = 0, g = 1, b = 2, step = 3;
  if (paltype & 4) {
    step = 4;
    if (paltype & 8) r = 1, g = 2, b = 3;
  }
  if (paltype & 2) std::swap(r, b);
  if (paltype & 1) r *= 2, g *= 2, b *= 2, step *= 2;
  const uint8_t* p = static_cast<const uint8_t*>(pal);
  uint8_t pick = 0;
  for (uint32_t i = 0; i < 256; ++i) {
    const int32_t mr = s->Palette[3 * i], mg = s->Palette[3 * i + 1], mb = s->Palette[3 * i + 2];
    uint32_t best = 0xffffffff;
    uint32_t at = i * step;
    for (uint32_t k = 0; k < count; ++k, at += step) {
      if (at >= count * step) at = 0;
      const int32_t dr = mr - p[at + r], dg = mg - p[at + g], db = mb - p[at + b];
      const uint32_t dist = uint32_t(dr * dr) + uint32_t(dg * dg) + uint32_t(db * db);
      if (dist < best) {
        pick = uint8_t(at / step);
        if (dist == 0) break;
        best = dist;
      }
    }
    d->remap[i] = pick;
  }
  d->remapped = true;
}

int32_t SmackDDSurfaceType(void* surface) {
  (void)surface;
  return -1;
}

uint8_t SmackSoundUseDirectSound(dsound::Device* device) {
  smk::soundDevice = device;
  return 1;
}
