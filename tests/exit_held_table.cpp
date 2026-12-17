// A program that ends with a sprite table still held by a global (docs/fixes.md, sprites::TPtr): its exit
// code is 0 when the table registry outlives the holder's destructor.
#include <cstdint>

#include "Vfx/canvas.h"

namespace {
uint8_t table[64];
sprites::TableHold holds[4];
}

int main() {
  holds[0].hold(table, sizeof table);
  return 0;
}
