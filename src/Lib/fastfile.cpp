#include <cstdlib>
#include <new>

#include "Lib/ffile.h"

FastFile** fastFiles = nullptr;
int32_t numFastFiles = 0;
int32_t maxFastFiles = 0;
int32_t ffLastError = 0;

// MCX.EXE 2.99.7.2601 @ 0x00644bd0 ?FastFileInit@@YAHPAD@Z (FastFileInit)
int FastFileInit(const char* fname) {
  if (numFastFiles == maxFastFiles) {
    ffLastError = -1;
    return 0;
  }
  FastFile* ff = new FastFile;
  fastFiles[numFastFiles] = ff;
  int32_t result = ff->open(fname);
  if (result != 0) {
    ffLastError = result;
    return 0;
  }
  numFastFiles++;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00644c50 ?FastFileFini@@YAXXZ (FastFileFini)
void FastFileFini() {
  if (fastFiles) {
    for (int32_t i = 0; i < maxFastFiles; i++) {
      if (!fastFiles[i]) continue;  // FIX (bug): docs/fixes.md (FastFileFini).
      fastFiles[i]->close();
      delete fastFiles[i];
      fastFiles[i] = nullptr;
    }
  }
  std::free(fastFiles);
  fastFiles = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00644cc0 ?FastFileFind@@YAPAVFastFile@@PAD@Z (FastFileFind)
FastFile* FastFileFind(const char* fname) {
  if (fastFiles) {
    for (int32_t i = 0; i < numFastFiles; i++)
      if (fastFiles[i]->openFast(fname) != -1) return fastFiles[i];
  }
  return nullptr;
}
