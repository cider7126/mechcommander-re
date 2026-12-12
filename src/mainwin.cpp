// The original's L:\mcx\main.cpp, the parts that only run on Windows (mainwin.h).
#include "mainwin.h"

#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "GameOS/soundrenderer.h"
#include "Lib/File.h"
#include "Lib/Packet.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/mouse.h"
#include "main.h"
#include "mission/mission.h"
#include "network/multplyr.h"

using namespace winstub;

winstub::EXCEPTION_RECORD SavedExceptRec;
winstub::CONTEXT SavedContext;

namespace {
char registryText[0x200];  // 0x0080ab44

using SymInitializeFn = BOOL (*)(HANDLE, const char*, BOOL);
using SymCleanupFn = BOOL (*)(HANDLE);
using ReadMemoryFn = BOOL (*)(HANDLE, const void*, void*, DWORD, DWORD*);
using StackWalkFn = BOOL (*)(DWORD, HANDLE, HANDLE, STACKFRAME*, void*, ReadMemoryFn, void*, void*, void*);
using SymGetSymFromAddrFn = BOOL (*)(HANDLE, DWORD, DWORD*, IMAGEHLP_SYMBOL*);
using SymGetLineFromAddrFn = BOOL (*)(HANDLE, DWORD, DWORD*, IMAGEHLP_LINE*);
using SymSetOptionsFn = DWORD (*)(DWORD);
using SymLoadModuleFn = DWORD (*)(HANDLE, HANDLE, const char*, const char*, DWORD, DWORD);
using SymUnloadModuleFn = BOOL (*)(HANDLE, DWORD);
using SendMailFn = uint32_t (*)(uint32_t, uintptr_t, MapiMessage*, uint32_t, uint32_t);

HMODULE imageHlp = nullptr;                    // 0x0080bb1c
SymInitializeFn symInitialize = nullptr;       // 0x0080ba7c
SymCleanupFn symCleanup = nullptr;             // 0x0080b6f4
StackWalkFn stackWalk = nullptr;               // 0x0080b564
void* symFunctionTableAccess = nullptr;        // 0x0080b2c0
void* symGetModuleBase = nullptr;              // 0x0080b700
SymGetSymFromAddrFn symGetSymFromAddr = nullptr;    // 0x0080ba70
SymGetLineFromAddrFn symGetLineFromAddr = nullptr;  // 0x0080b2c4
SymSetOptionsFn symSetOptions = nullptr;       // 0x0080b6f8
SymLoadModuleFn symLoadModule = nullptr;       // 0x0080b670
SymUnloadModuleFn symUnloadModule = nullptr;   // 0x0080a99c
STACKFRAME ImageHlp_sf;                        // 0x0080a9a0
IMAGEHLP_LINE ImageHlp_pline;                  // 0x0080b808
IMAGEHLP_SYMBOL symbolBuffer;                  // 0x007a5ed4
uint32_t LastOffset = 0;                       // 0x0080ba74
MapiFileDesc Attachment[2];                    // 0x0080ae90
int32_t exceptionDepth = 0;                    // 0x0080bb20
char mapiText[0x100];                          // 0x0080b704
char errorCodeText[0x100];                     // 0x0080b674
char locationText[0x100];                      // 0x0080b56c
char mapiErrorText[0x40];                      // 0x0080b970
char bugNotes[0x400];                          // 0x0080aec0

void splitPath(const char* path, char* drive, char* dir) {  // 0x00761c49 __splitpath
  drive[0] = dir[0] = 0;
  if (path[0] != 0 && path[1] == ':') {
    drive[0] = path[0];
    drive[1] = ':';
    drive[2] = 0;
    path += 2;
  }
  const char* last = nullptr;
  for (const char* p = path; *p; ++p)
    if (*p == '\\' || *p == '/') last = p;
  if (last != nullptr) {
    std::memcpy(dir, path, size_t(last - path + 1));
    dir[last - path + 1] = 0;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0075aa70 ?ReadRegistry@@YAPADPAD0@Z (ReadRegistry)
char* ReadRegistry(const char* key, const char* value) {
  HKEY opened = nullptr;
  DWORD size = 0x200;
  if (RegOpenKeyA(hkeyLocalMachine(), key, &opened) != 0) return nullptr;
  RegQueryValueExA(opened, value, nullptr, nullptr, reinterpret_cast<uint8_t*>(registryText), &size);
  RegCloseKey(opened);
  return registryText;
}

// MCX.EXE 2.99.7.2601 @ 0x0075b970 ?GetMapiError@@YAPADH@Z (GetMapiError)
const char* GetMapiError(int32_t code) {
  switch (code) {
    case 1: return "User aborted";                // 0x007a6224
    case 2: return "Failure";                     // 0x007a621c
    case 3: return "Login Failure";               // 0x007a620c
    case 4: return "Disk Full";                   // 0x007a6200
    case 5: return "Insufficient memory";         // 0x007a61ec
    case 6: return "Access denied";               // 0x007a61dc
    case 8: return "Too many sessions";           // 0x007a61c8
    case 9: return "Too many files";              // 0x007a61b8
    case 10: return "Too many recipients";        // 0x007a61a4
    case 11: return "Attachment not found";       // 0x007a618c
    case 12: return "Attachment open failure";    // 0x007a6174
    case 13: return "Attachment write failure";   // 0x007a6158
    case 14: return "Unknown recipient";          // 0x007a6144
    case 15: return "Bad reciptype";              // 0x007a6134
    case 16: return "No messages";                // 0x007a6128
    case 17: return "Invalid message";            // 0x007a6118
    case 18: return "Text too large";             // 0x007a6108
    case 19: return "Invalid session";            // 0x007a60f8
    case 20: return "Type not supported";         // 0x007a60e4
    case 21: return "Ambiguous recipient";        // 0x007a60d0
    case 22: return "Message in use";             // 0x007a60c0
    case 23: return "Network failure";            // 0x007a60b0
    case 24: return "Invalid editfields";         // 0x007a609c
    case 25: return "Invalid recips";             // 0x007a608c
    case 26: return "Not supported";              // 0x007a607c
    default: break;
  }
  std::snprintf(mapiErrorText, sizeof mapiErrorText, "Unknown error %d", code);  // 0x007a6068
  return mapiErrorText;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bac0 ?SendMail@@YAPADPAUHWND__@@PAD111@Z (SendMail)
const char* SendMail(HWND window, const char* subject, const char* text, const char* screenImage,
                     const char* logFile) {
  HMODULE mapi = LoadLibraryA("MAPI32.DLL");
  if (mapi == nullptr) return "Could not find MAPI32.DLL";
  auto send = reinterpret_cast<SendMailFn>(GetProcAddress(mapi, "MAPISendMail"));
  if (send == nullptr) return "Bad MAPI32.DLL";
  MapiMessage message{};
  message.lpszSubject = const_cast<char*>(subject);
  message.lpszNoteText = const_cast<char*>(text);
  std::memset(Attachment, 0, sizeof Attachment);
  uint32_t files = 0;
  if (screenImage != nullptr) {
    message.lpFiles = Attachment;
    Attachment[files].nPosition = 0xffffffff;
    Attachment[files].lpszPathName = const_cast<char*>(screenImage);
    Attachment[files].lpszFileName = const_cast<char*>("Screen.bmp");  // 0x007a624c
    message.nFileCount = ++files;
  }
  if (logFile != nullptr) {
    message.lpFiles = Attachment;
    Attachment[files].nPosition = 0xffffffff;
    Attachment[files].lpszPathName = const_cast<char*>(logFile);
    Attachment[files].lpszFileName = const_cast<char*>("LogFile.txt");  // 0x007a6240
    message.nFileCount = ++files;
  }
  const uint32_t result = send(0, reinterpret_cast<uintptr_t>(window), &message, 9, 0);
  if (result != 0 && result != 1) {
    std::snprintf(mapiText, sizeof mapiText, "Error '%s'\n", GetMapiError(int32_t(result)));  // 0x007a6234
    return mapiText;
  }
  FreeLibrary(mapi);
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bbe0 ?LoadImageHlp@@YA_NXZ (LoadImageHlp)
bool LoadImageHlp() {
  imageHlp = LoadLibraryA(".\\IMAGEHLP.DLL");  // 0x007a634c
  if (imageHlp == nullptr) return false;
  symInitialize = reinterpret_cast<SymInitializeFn>(GetProcAddress(imageHlp, "SymInitialize"));
  if (symInitialize == nullptr) return false;
  symCleanup = reinterpret_cast<SymCleanupFn>(GetProcAddress(imageHlp, "SymCleanup"));
  if (symCleanup == nullptr) return false;
  stackWalk = reinterpret_cast<StackWalkFn>(GetProcAddress(imageHlp, "StackWalk"));
  if (stackWalk == nullptr) return false;
  symFunctionTableAccess = GetProcAddress(imageHlp, "SymFunctionTableAccess");
  if (symFunctionTableAccess == nullptr) return false;
  symGetModuleBase = GetProcAddress(imageHlp, "SymGetModuleBase");
  if (symGetModuleBase == nullptr) return false;
  symGetSymFromAddr = reinterpret_cast<SymGetSymFromAddrFn>(GetProcAddress(imageHlp, "SymGetSymFromAddr"));
  if (symGetSymFromAddr == nullptr) return false;
  symGetLineFromAddr = reinterpret_cast<SymGetLineFromAddrFn>(GetProcAddress(imageHlp, "SymGetLineFromAddr"));
  if (symGetLineFromAddr == nullptr) return false;
  symSetOptions = reinterpret_cast<SymSetOptionsFn>(GetProcAddress(imageHlp, "SymSetOptions"));
  if (symSetOptions == nullptr) return false;
  symLoadModule = reinterpret_cast<SymLoadModuleFn>(GetProcAddress(imageHlp, "SymLoadModule"));
  if (symLoadModule == nullptr) return false;
  symUnloadModule = reinterpret_cast<SymUnloadModuleFn>(GetProcAddress(imageHlp, "SymUnloadModule"));
  return symUnloadModule != nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bd10 ?ReadMemory@@YGHPAXPBX0KPAK@Z (ReadMemory)
int32_t ReadMemory(void*, const void* base, void* buffer, uint32_t size, uint32_t* read) {
  if (IsBadReadPtr(base, size)) return 0;
  std::memcpy(buffer, base, size);
  if (read != nullptr) *read = size;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bd60 ?InitStackWalk@@YAXXZ (InitStackWalk)
void InitStackWalk() {
  ImageHlp_sf = STACKFRAME{};
  ImageHlp_sf.AddrPC.Offset = SavedContext.Eip;
  ImageHlp_sf.AddrPC.Mode = 3;
  ImageHlp_sf.AddrStack.Offset = SavedContext.Esp;
  ImageHlp_sf.AddrStack.Mode = 3;
  ImageHlp_sf.AddrFrame.Offset = SavedContext.Ebp;
  ImageHlp_sf.AddrFrame.Mode = 3;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bdb0 ?WalkStack@@YAHXZ (WalkStack)
int32_t WalkStack() {
  const BOOL walked = stackWalk(0x14c, nullptr, nullptr, &ImageHlp_sf, nullptr,
                                reinterpret_cast<ReadMemoryFn>(ReadMemory), symFunctionTableAccess, symGetModuleBase,
                                nullptr);
  return walked != 0 ? int32_t(ImageHlp_sf.AddrPC.Offset) : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bdf0 ?GetLocationFromAddress@@YAPADH@Z (GetLocationFromAddress)
const char* GetLocationFromAddress(int32_t address) {
  ImageHlp_pline.SizeOfStruct = 0x14;
  ImageHlp_pline.Key = nullptr;
  DWORD displacement = 0;
  for (int32_t back = 0; back < 0x100; ++back)
    if (symGetLineFromAddr(nullptr, DWORD(address - back), &displacement, &ImageHlp_pline)) {
      std::snprintf(locationText, sizeof locationText, "%s(%d)", ImageHlp_pline.FileName,  // 0x007a635c
                    int(ImageHlp_pline.LineNumber));
      return locationText;
    }
  return "";  // 0x007a9e60
}

// MCX.EXE 2.99.7.2601 @ 0x0075be70 ?GetSymbolFromAddress@@YAPADH@Z (GetSymbolFromAddress)
const char* GetSymbolFromAddress(int32_t address) {
  symbolBuffer.SizeOfStruct = 0x18;
  symbolBuffer.Size = 0;
  symbolBuffer.MaxNameLength = 0x200;
  symbolBuffer.Name[0] = 0;
  if (!symGetSymFromAddr(nullptr, DWORD(address), &LastOffset, &symbolBuffer)) return "";  // 0x007a9e60
  std::strcat(symbolBuffer.Name, "()");  // 0x007a636c
  if (LastOffset != 0) {
    char offset[0x20];
    std::snprintf(offset, sizeof offset, " +0x%X", LastOffset);  // 0x007a6364
    std::strcat(symbolBuffer.Name, offset);
  }
  return symbolBuffer.Name;
}

// MCX.EXE 2.99.7.2601 @ 0x0075bf40 ?InitImageHlp@@YAXXZ (InitImageHlp)
void InitImageHlp() {
  if (!LoadImageHlp()) {
    MessageBoxA(nullptr, "Could not load imagehlp.dll", "Fatal Exception", 0x30);  // 0x007a63b8, 0x007a63d4
    std::exit(0);
  }
  symSetOptions(0x32);
  const char* exePath = crashHooks.exePath ? crashHooks.exePath() : "";
  char drive[0x104], dir[0x104];
  splitPath(exePath, drive, dir);
  std::strcat(drive, dir);
  if (symInitialize(nullptr, drive, 0) == 0) {
    MessageBoxA(nullptr, "Could not Initialize .PDB file", "Exception", 0x30);  // 0x007a638c, 0x007a63ac
    std::exit(0);
  }
  if (symLoadModule(nullptr, nullptr, exePath, nullptr, 0, 0) == 0) {
    MessageBoxA(nullptr, "Could not load .PDB file", "Exception", 0x30);  // 0x007a6370
    std::exit(0);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0075c040 ?DestroyImageHlp@@YAXXZ (DestroyImageHlp)
void DestroyImageHlp() {
  if (imageHlp == nullptr) return;
  symUnloadModule(nullptr, 0);
  FreeLibrary(imageHlp);
  imageHlp = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0075e5c0 ?GetBugNotes@@YAPADPAUHWND__@@@Z (GetBugNotes)
char* GetBugNotes(HWND dialog) {
  GetDlgItemTextA(dialog, 0x3ef, bugNotes, 0x400);
  return bugNotes[0] != 0 ? bugNotes : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0075f610 ?_exception_code@@YAPADPAU_EXCEPTION_RECORD@@@Z (_exception_code)
const char* ExceptionCode(EXCEPTION_RECORD* record) {
  GetExceptionMessage(errorCodeText, int32_t(record->ExceptionCode));
  char at[0x20];
  std::snprintf(at, sizeof at, " at 0x%08X", uint32_t(reinterpret_cast<uintptr_t>(record->ExceptionAddress)));  // 0x007a7038
  std::strcat(errorCodeText, at);
  return errorCodeText;
}

// MCX.EXE 2.99.7.2601 @ 0x0075f680 ?ProcessException@@YGJPAU_EXCEPTION_POINTERS@@@Z (ProcessException)
int32_t ProcessException(EXCEPTION_POINTERS* pointers) {
  if (++exceptionDepth == 1) {
    std::memcpy(&SavedExceptRec, pointers->ExceptionRecord, 0x14 * 4);
    std::memcpy(&SavedContext, pointers->ContextRecord, 0x33 * 4);
    if (events.MPlayer != nullptr) {
      deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
      events.MPlayer = nullptr;
    }
    MouseTimerKill();
    SoundRendererUninstall();
    application->shutdownDirectDraw();
    if (artFile != nullptr) {
      artFile->close();
      artFile->PacketFile::~PacketFile();
      File::operator delete(artFile);
      artFile = nullptr;
    }
  }
  exceptionDepth = 0;
  AssertTest(0x11, ExceptionCode(&SavedExceptRec));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0075dc60 ?GetProcessorDetails@@YAXAAVFixedLengthString@@@Z (GetProcessorDetails)
void GetProcessorDetails(FixedLengthString& out) {
  const CONTEXT& c = SavedContext;
  if ((assertState.errorFlags & 0xe) == 0) {
    out << "Processor/Stack   ";  // 0x007a6ba0
    out << " EAX=" << Hex8Number(int32_t(c.Eax));  // 0x007a6b98
    out << " EBX=" << Hex8Number(int32_t(c.Ebx));  // 0x007a6b90
    out << " ECX=" << Hex8Number(int32_t(c.Ecx));  // 0x007a6b88
    out << " EDX=" << Hex8Number(int32_t(c.Edx));  // 0x007a6b80
    out << "    Flags=" << Hex8Number(int32_t(c.EFlags));  // 0x007a6b74
    out << "\n";
    out << "===============   ";  // 0x007a6b60
    out << " ESI=" << Hex8Number(int32_t(c.Esi));  // 0x007a6b58
    out << " EDI=" << Hex8Number(int32_t(c.Edi));  // 0x007a6b50
    out << " EBP=" << Hex8Number(int32_t(c.Ebp));  // 0x007a6b48
    out << " ESP=" << Hex8Number(int32_t(c.Esp));  // 0x007a6b40
    out << "    EIP=" << Hex8Number(int32_t(c.Eip)) << "\n";  // 0x007a6b34
  }
  out << "Stack\n=====\n";  // 0x007a6b24
  int32_t frames = 0;
  do {
    const int32_t address = WalkStack();
    if (address == 0) break;
    const char* symbol = GetSymbolFromAddress(address);
    const char* location = GetLocationFromAddress(address);
    out << Hex8Number(address) << " " << symbol;
    for (int32_t pad = 0x1e - int32_t(std::strlen(symbol)); pad > 0; --pad) out << " ";
    out << " " << location << "\n";
  } while (++frames < 0x10);
  if (frames == 0) out << "Could not display call stack\n";  // 0x007a6b04
}

namespace {
char dllPath[0x200];  // 0x0080b86c
char dllText[0x200];  // 0x0080ad48

bool exists(const char* path) {
  HANDLE file = CreateFileA(path, 0x80000000, 1, nullptr, 3, 0, nullptr);
  if (file == reinterpret_cast<HANDLE>(intptr_t(-1))) return false;
  CloseHandle(file);
  return true;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0075d080 ?FindDLL@@YAPADPAD@Z (FindDLL)
const char* FindDLL(const char* name) {
  char drive[0x104], dir[0x104];
  splitPath(crashHooks.exePath ? crashHooks.exePath() : "", drive, dir);
  std::snprintf(dllPath, sizeof dllPath, "%s%s%s", drive, dir, name);
  if (exists(dllPath)) return dllPath;
  GetCurrentDirectoryA(0x104, dllPath);
  std::strcat(dllPath, "\\");  // 0x007a3cec
  std::strcat(dllPath, name);
  if (exists(dllPath)) return dllPath;
  GetSystemDirectoryA(dllPath, 0x104);
  std::strcat(dllPath, "\\");
  std::strcat(dllPath, name);
  if (exists(dllPath)) return dllPath;
  GetWindowsDirectoryA(dllPath, 0x104);
  std::strcat(dllPath, "\\");
  std::strcat(dllPath, name);
  if (exists(dllPath)) return dllPath;
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0075d330 ?GetDLLInfo@@YAPADPAD@Z (GetDLLInfo)
const char* GetDLLInfo(const char* name) {
  const char* path = FindDLL(name);
  if (path == nullptr) {
    std::snprintf(dllText, sizeof dllText, "Could not find '%s'\n", name);  // 0x007a6760
    return dllText;
  }
  DWORD handle = 0;
  const DWORD size = GetFileVersionInfoSizeA(path, &handle);
  if (size == 0) {
    std::snprintf(dllText, sizeof dllText, "Could not get information for '%s'!\n", name);  // 0x007a66e0
    return dllText;
  }
  char* info = static_cast<char*>(std::malloc(size));
  GetFileVersionInfoA(path, handle, size, info);
  void* translation = nullptr;
  uint32_t length = 0;
  VerQueryValueA(info, "\\VarFileInfo\\Translation", &translation, &length);  // 0x007a6744
  const uint16_t* pair = static_cast<const uint16_t*>(translation);
  char query[0x40];
  std::snprintf(query, sizeof query, "\\StringFileInfo\\%04x%04x\\ProductVersion", pair[0], pair[1]);  // 0x007a671c
  void* version = nullptr;
  VerQueryValueA(info, query, &version, &length);
  std::snprintf(dllText, sizeof dllText, "%s\t - Version %s\n", name, static_cast<const char*>(version));  // 0x007a6708
  std::free(info);
  return dllText;
}

// MCX.EXE 2.99.7.2601 @ 0x0075d420 ?GetDLLVersions@@YAXAAVFixedLengthString@@@Z (GetDLLVersions)
void GetDLLVersions(FixedLengthString& out) {
  out << "\nDLL Version numbers\n===================\n";  // 0x007a6818
  for (const char* name : {"amstream.dll", "quartz.dll", "devenum.dll", "dsound.dll", "dinput.dll", "d3dhalf.dll",
                           "d3dim.dll", "ddraw.dll", "dplayx.dll", "dplay.dll", "ntdll.dll", "rpcrt4.dll",
                           "Ir50_32.dll"})  // 0x007a6808 to 0x007a6778
    out << GetDLLInfo(name);
}

namespace {
bool sameStart(const char* a, const char* b, size_t count) {  // 0x00778650 __strnicmp
  for (size_t i = 0; i < count; ++i) {
    const int x = std::tolower(static_cast<unsigned char>(a[i])), y = std::tolower(static_cast<unsigned char>(b[i]));
    if (x != y) return false;
    if (x == 0) return true;
  }
  return true;
}
bool sameText(const char* a, const char* b) {  // 0x00778520 __strcmpi
  return sameStart(a, b, std::strlen(a) + 1) && std::strlen(a) == std::strlen(b);
}

void scanBus(FixedLengthString& out, const char* title, const char* reject, size_t rejectLength, const char* accept,
             size_t acceptLength) {
  out << title;
  HKEY enumKey = nullptr;
  if (RegOpenKeyA(hkeyDynData(), "Config Manager\\Enum", &enumKey) != 0) return;  // 0x007a6040
  for (DWORD index = 0;; ++index) {
    char name[0x200];
    DWORD length = 0x200;
    char filetime[8];
    if (RegEnumKeyExA(enumKey, index, name, &length, nullptr, nullptr, nullptr, filetime) != 0) break;
    char path[0x200];
    std::snprintf(path, sizeof path, "Config Manager\\Enum\\%s", name);  // 0x007a6028
    HKEY configKey = nullptr;
    if (RegOpenKeyA(hkeyDynData(), path, &configKey) != 0) continue;
    char hardware[0x100] = {};
    DWORD size = 0x100;
    RegQueryValueExA(configKey, "HardWareKey", nullptr, nullptr, reinterpret_cast<uint8_t*>(hardware), &size);  // 0x007a601c
    if (!sameStart(reject, hardware, rejectLength) && sameStart(accept, hardware, acceptLength)) {
      std::snprintf(path, sizeof path, "Enum\\%s", hardware);  // 0x007a5ffc
      HKEY deviceKey = nullptr;
      if (RegOpenKeyA(hkeyLocalMachine(), path, &deviceKey) == 0) {
        char deviceClass[0x100] = {};
        size = 0x100;
        RegQueryValueExA(deviceKey, "Class", nullptr, nullptr, reinterpret_cast<uint8_t*>(deviceClass), &size);  // 0x007a5ff4
        if (!sameText("System", deviceClass) && !sameText("hdc", deviceClass) && !sameText("Unknown", deviceClass) &&
            !sameText("USB", deviceClass)) {  // 0x007a5fec, 0x007a5fe8, 0x0078e0a8, 0x007a5fe4
          char description[0x100] = {}, revision[0x100] = {}, maker[0x100] = {}, driver[0x100] = {};
          size = 0x100;
          RegQueryValueExA(deviceKey, "DeviceDesc", nullptr, nullptr, reinterpret_cast<uint8_t*>(description), &size);  // 0x007a5fd8
          size = 0x100;
          RegQueryValueExA(deviceKey, "HWRevision", nullptr, nullptr, reinterpret_cast<uint8_t*>(revision), &size);  // 0x007a5fcc
          size = 0x100;
          RegQueryValueExA(deviceKey, "Mfg", nullptr, nullptr, reinterpret_cast<uint8_t*>(maker), &size);  // 0x007a5fc8
          size = 0x100;
          RegQueryValueExA(deviceKey, "Driver", nullptr, nullptr, reinterpret_cast<uint8_t*>(driver), &size);  // 0x007a5fc0
          out << description << " (Version " << revision << ") by " << maker;  // 0x007a5fb4, 0x007a5fac
          std::snprintf(path, sizeof path, "System\\CurrentControlSet\\Services\\Class\\%s", driver);  // 0x007a5f80
          HKEY classKey = nullptr;
          if (RegOpenKeyA(hkeyLocalMachine(), path, &classKey) == 0) {
            char date[0x100] = {};
            size = 0x100;
            if (RegQueryValueExA(classKey, "DriverDate", nullptr, nullptr, reinterpret_cast<uint8_t*>(date), &size) == 0)  // 0x007a5f74
              out << ", Dated" << date;  // 0x007a5f6c
            RegCloseKey(classKey);
          }
          out << "\n";
        }
        RegCloseKey(deviceKey);
      }
    }
    RegCloseKey(configKey);
  }
  RegCloseKey(enumKey);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0075aad0 ?ScanCards@@YAXAAVFixedLengthString@@@Z (ScanCards)
void ScanCards(FixedLengthString& out) {
  scanBus(out, "\nPCI bus\n=======\n", "PCI\\IRQHOLDER", 13, "PCI\\", 4);  // 0x007a6054, 0x007a600c, 0x007a6004
  scanBus(out, "\nISA bus\n=======\n", "ISAPNP\\READDATAPORT", 0x13, "ISAPNP\\", 7);  // 0x007a5f58, 0x007a5f44, 0x007a5f3c
}

namespace {
int32_t gBitDepth = 0;                      // 0x00789f78
int32_t gWidth = 0;                         // 0x00789f70
int32_t gHeight = 0;                        // 0x00789f74
char* OffScreenPointer = nullptr;           // 0x007ab104
void* OffScreenhDIBSection = nullptr;       // 0x007aae74
LOGICALPALETTE LogicalPalette = {};         // 0x007aa3c0
int32_t ScreenImageSize = 0;                // 0x0080bb08
int32_t LogFileSize = 0;                    // 0x0080bb0c
char* GotScreenImage = nullptr;             // 0x0080bb10
char* GotLogFiles = nullptr;                // 0x0080bb14
bool bScreenDump = false;                   // 0x0080bb18
bool bLogDump = false;                      // 0x0080bb19
bool SavedOrSent = false;                   // 0x0080b568

void splitPathFull(const char* path, char* drive, char* dir, char* fname) {  // 0x00761c49 __splitpath
  splitPath(path, drive, dir);
  if (drive[0] != 0) path += 2;
  const char* name = path;
  for (const char* p = path; *p; ++p)
    if (*p == '\\' || *p == '/') name = p + 1;
  const char* dot = nullptr;
  for (const char* p = name; *p; ++p)
    if (*p == '.') dot = p;
  const size_t length = dot != nullptr ? size_t(dot - name) : std::strlen(name);
  std::memcpy(fname, name, length);
  fname[length] = 0;
}

bool writeWhole(const char* path, const void* data, DWORD size) {
  HANDLE file = CreateFileA(path, 0x40000000, 0, nullptr, 2, 0x80, nullptr);
  if (file == reinterpret_cast<HANDLE>(intptr_t(-1))) return false;
  DWORD written = 0;
  WriteFile(file, data, size, &written, nullptr);
  CloseHandle(file);
  return written == size;
}

void appendClamped(char* buffer, int32_t& position, const char* text) {
  int32_t length = int32_t(std::strlen(text)) + 1;
  if (position + length > 0x80) length = 0x80 - position;
  std::memcpy(buffer + position, text, size_t(length));
  position += length - 1;
  buffer[position] = 0;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0075c070 ?ErrorDialogProc@@YGHPAUHWND__@@IIJ@Z (ErrorDialogProc)
int WINSTUB_STDCALL ErrorDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
  (void)lParam;
  if (message == 0x110) {
    SavedOrSent = false;
    SendDlgItemMessageA(dialog, 0x3ed, 0xf1, bScreenDump ? 1 : 0, 0);
    SendDlgItemMessageA(dialog, 0x3ee, 0xf1, bLogDump ? 1 : 0, 0);
    if (GotScreenImage == nullptr) EnableWindow(GetDlgItem(dialog, 0x3ed), 0);
    if (GotLogFiles == nullptr) EnableWindow(GetDlgItem(dialog, 0x3ee), 0);
    SetWindowTextA(dialog, assertState.errorTitle);
    int32_t tabStop = 0x14;
    SendDlgItemMessageA(dialog, 0x3e9, 0xcb, 1, reinterpret_cast<LPARAM>(&tabStop));
    char text[0x1000];
    char* out = text;
    const char* in = assertState.errorMessage;
    char* const limit = text + 0xffc;
    if (*in != 0) {
      do {
        if (*in == '\n') *out++ = '\r';
        *out++ = *in++;
        if (out >= limit) break;
      } while (*in != 0);
    }
    *out = 0;
    SetDlgItemTextA(dialog, 0x3e9, text);
    if (assertState.errorFlags & 1) EnableWindow(GetDlgItem(dialog, 3), 0);
    const char* mapi = ReadRegistry("Software\\Microsoft\\Windows Messaging Subsystem", "MAPI");  // 0x007a63e4, 0x007a6414
    EnableWindow(GetDlgItem(dialog, 0x3e8), ((GetSystemMetrics(0x3f) & 1) && mapi != nullptr && mapi[0] == '1') ? 1 : 0);
    return 1;
  }
  if (message != 0x111) return 0;

  const uint32_t command = uint32_t(wParam) & 0xffff;
  if (command == 0x3e8) {
    char path[0x104];
    const char* screenPath = nullptr;
    bScreenDump = SendDlgItemMessageA(dialog, 0x3ed, 0xf0, 0, 0) == 1;
    if (bScreenDump && GotScreenImage != nullptr) {
      GetTempPathA(0x104, path);
      std::strcat(path, "Screen.bmp");  // 0x007a624c
      if (writeWhole(path, GotScreenImage, DWORD(ScreenImageSize))) screenPath = path;
    }
    const char* logPath = nullptr;
    bLogDump = SendDlgItemMessageA(dialog, 0x3ee, 0xf0, 0, 0) == 1;
    if (bLogDump && GotLogFiles != nullptr) {
      GetTempPathA(0x104, path);
      std::strcat(path, "LogFile.txt");  // 0x007a6240
      if (writeWhole(path, GotLogFiles, DWORD(LogFileSize))) logPath = path;
    }
    char* full = GetFullErrorMessage(GetBugNotes(dialog));
    char* subject = new char[0x80];
    subject[0] = 0;
    int32_t position = 0;
    appendClamped(subject, position, "BUG: ");  // 0x007a6560
    const char* notes = GetBugNotes(dialog);
    if (notes != nullptr) {
      size_t length = 0;
      while (notes[length] != 0 && notes[length] != '\r' && notes[length] != '\n') ++length;
      if (length > size_t(0x80 - 1 - position)) length = size_t(0x80 - 1 - position);
      std::strncat(subject, notes, length);
    } else {
      if (assertState.errorTitle != nullptr) appendClamped(subject, position, assertState.errorTitle);
      appendClamped(subject, position, " (");  // 0x007a655c
      if (assertState.exceptionText != nullptr) appendClamped(subject, position, assertState.exceptionText);
      appendClamped(subject, position, ")");  // 0x0078aec0
    }
    const char* error = SendMail(dialog, subject, full, screenPath, logPath);
    std::free(full);
    if (error != nullptr) {
      MessageBoxA(dialog, error, "Did not send", 0);  // 0x007a654c
      delete[] subject;
      return 1;
    }
    SavedOrSent = true;
    delete[] subject;
    return 1;
  }

  if (command == 0x3ea) {
    bScreenDump = SendDlgItemMessageA(dialog, 0x3ed, 0xf0, 0, 0) == 1;
    bLogDump = SendDlgItemMessageA(dialog, 0x3ee, 0xf0, 0, 0) == 1;
    char fileName[0x104] = {};
    OPENFILENAME ofn = {};
    ofn.lStructSize = 0x4c;
    ofn.hwndOwner = dialog;
    if (bScreenDump && GotScreenImage != nullptr) {
      ofn.lpstrFilter = (bLogDump && GotLogFiles != nullptr)
                            ? "Text,Bitmap and Log File (*.txt,*.bmp,*.log)\0*.txt\0"  // 0x007a6514
                            : "Text and Bitmap File (*.txt,*.bmp)\0*.txt\0";           // 0x007a64e8
    } else {
      ofn.lpstrFilter = (bLogDump && GotLogFiles != nullptr) ? "Text and Log File (*.txt,*.log)\0*.txt\0"  // 0x007a64c0
                                                             : "Text File (*.txt)\0*.txt\0";                // 0x007a64a4
    }
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = 0x104;
    ofn.lpstrTitle = "Save error information";  // 0x007a648c
    ofn.Flags = 0x20080e;
    ofn.lpstrDefExt = "txt";  // 0x007a6488
    if (GetSaveFileNameA(&ofn) == 0) return 1;

    bool failed = false;
    HANDLE file = CreateFileA(ofn.lpstrFile, 0x40000000, 0, nullptr, 2, 0x80, nullptr);
    if (file != reinterpret_cast<HANDLE>(intptr_t(-1))) {
      char* full = GetFullErrorMessage(GetBugNotes(dialog));
      const DWORD length = DWORD(std::strlen(full));
      DWORD written = 0;
      WriteFile(file, full, length, &written, nullptr);
      std::free(full);
      CloseHandle(file);
      if (written != length) failed = true;
    } else {
      failed = true;
    }
    char drive[4], directory[0x104], name[0x100], target[0x100];
    if (bScreenDump && GotScreenImage != nullptr) {
      splitPathFull(ofn.lpstrFile, drive, directory, name);
      std::snprintf(target, sizeof target, "%s%s%s.bmp", drive, directory, name);  // 0x007a647c
      if (!writeWhole(target, GotScreenImage, DWORD(ScreenImageSize))) failed = true;
    }
    if (bLogDump && GotLogFiles != nullptr) {
      splitPathFull(ofn.lpstrFile, drive, directory, name);
      std::snprintf(target, sizeof target, "%s%s%s.log", drive, directory, name);  // 0x007a6470
      if (!writeWhole(target, GotLogFiles, DWORD(LogFileSize))) failed = true;
    }
    if (failed) {
      MessageBoxA(dialog, "Error - Not Saved", "Save Information", 0);  // 0x007a6448, 0x007a645c
      return 1;
    }
    SavedOrSent = true;
    return 1;
  }

  if (command == 0x3eb || command == 3 || command == 0x3ec) {
    if (!SavedOrSent && GetBugNotes(dialog) != nullptr) {
      if (MessageBoxA(dialog, "Leave without saving or emailing?", "Notes", 4) == 7) return 1;  // 0x007a641c, 0x007a6440
    }
    bScreenDump = SendDlgItemMessageA(dialog, 0x3ed, 0xf0, 0, 0) == 1;
    bLogDump = SendDlgItemMessageA(dialog, 0x3ee, 0xf0, 0, 0) == 1;
    assertState.errorReturn = int32_t(command);
    if (command == 3) {
      EndDialog(dialog, 0);
      return 1;
    }
    DestroyWindow(dialog);
    return 1;
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0075e600 ?GrabScreenImage@@YAPADXZ (GrabScreenImage)
char* GrabScreenImage() {
  if (gBitDepth != 8 || OffScreenPointer == nullptr || OffScreenhDIBSection == nullptr) return nullptr;
  ScreenImageSize = (gHeight * gWidth + 0x12) * 3;
  uint8_t* image = static_cast<uint8_t*>(std::malloc(size_t(ScreenImageSize)));
  uint8_t header[0x36] = {};
  header[0] = 0x42;  // 0x4d42
  header[1] = 0x4d;
  std::memcpy(header + 2, &ScreenImageSize, 4);
  const uint32_t offBits = 0x36;
  std::memcpy(header + 10, &offBits, 4);
  const uint32_t infoSize = 0x28;
  std::memcpy(header + 0xe, &infoSize, 4);
  std::memcpy(header + 0x12, &gWidth, 4);
  std::memcpy(header + 0x16, &gHeight, 4);
  const uint16_t planes = 1, bitCount = 0x18;
  std::memcpy(header + 0x1a, &planes, 2);
  std::memcpy(header + 0x1c, &bitCount, 2);
  std::memcpy(image, header, sizeof header);

  uint8_t* out = image + 0x36;
  int32_t rows = gHeight;
  const uint8_t* row = reinterpret_cast<const uint8_t*>(OffScreenPointer) + (gHeight - 1) * gWidth;
  while (rows > 0) {
    const uint8_t* in = row;
    for (int32_t column = gWidth; column > 0; --column) {
      const PALETTEENTRY& entry = LogicalPalette.palPalEntry[*in++];
      *out++ = entry.peBlue;
      *out++ = entry.peGreen;
      *out++ = entry.peRed;
    }
    row -= gWidth;
    --rows;
  }
  return reinterpret_cast<char*>(image);
}
