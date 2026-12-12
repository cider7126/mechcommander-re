#pragma once
// FIX (A): docs/fixes.md (win32stub).
#include <cstdint>

namespace winstub {

using HWND = void*;
using HMODULE = void*;
using HKEY = void*;
using HANDLE = void*;
using DWORD = uint32_t;
using LONG = int32_t;
using BOOL = int32_t;
using WORD = uint16_t;
using FARPROC = void*;

inline HKEY hkeyLocalMachine() { return reinterpret_cast<HKEY>(uintptr_t(0x80000002)); }

inline HMODULE LoadLibraryA(const char*) { return nullptr; }
inline FARPROC GetProcAddress(HMODULE, const char*) { return nullptr; }
inline BOOL FreeLibrary(HMODULE) { return 0; }
inline LONG RegOpenKeyA(HKEY, const char*, HKEY*) { return 2; }
inline LONG RegQueryValueExA(HKEY, const char*, DWORD*, DWORD*, uint8_t*, DWORD*) { return 2; }
inline LONG RegCloseKey(HKEY) { return 0; }
inline LONG RegOpenKeyExA(HKEY, const char*, DWORD, DWORD, HKEY*) { return 2; }
inline LONG RegSetValueExA(HKEY, const char*, DWORD, DWORD, const uint8_t*, DWORD) { return 2; }
inline BOOL IsBadReadPtr(const void*, uint32_t) { return 1; }
inline int MessageBoxA(HWND, const char*, const char*, uint32_t) { return 0; }
inline HKEY hkeyDynData() { return reinterpret_cast<HKEY>(uintptr_t(0x80000006)); }
inline LONG RegEnumKeyExA(HKEY, DWORD, char*, DWORD*, DWORD*, char*, DWORD*, void*) { return 259; }
inline HANDLE CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE) {
  return reinterpret_cast<HANDLE>(intptr_t(-1));
}
inline BOOL CloseHandle(HANDLE) { return 0; }
inline DWORD GetCurrentDirectoryA(DWORD, char*) { return 0; }
inline uint32_t GetSystemDirectoryA(char*, uint32_t) { return 0; }
inline uint32_t GetWindowsDirectoryA(char*, uint32_t) { return 0; }
inline DWORD GetFileVersionInfoSizeA(const char*, DWORD*) { return 0; }
inline BOOL GetFileVersionInfoA(const char*, DWORD, DWORD, void*) { return 0; }
inline BOOL VerQueryValueA(const void*, const char*, void**, uint32_t*) { return 0; }
inline uint32_t GetDlgItemTextA(HWND, int, char*, int) { return 0; }

using UINT = uint32_t;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;

#ifdef _WIN32
#define WINSTUB_STDCALL __stdcall
#else
#define WINSTUB_STDCALL
#endif

inline LRESULT SendDlgItemMessageA(HWND, int, UINT, WPARAM, LPARAM) { return 0; }
inline DWORD GetTempPathA(DWORD, char*) { return 0; }
inline BOOL WriteFile(HANDLE, const void*, DWORD, DWORD* written, void*) {
  if (written != nullptr) *written = 0;
  return 0;
}
inline BOOL EndDialog(HWND, intptr_t) { return 0; }
using DLGPROC = intptr_t(WINSTUB_STDCALL*)(HWND, UINT, WPARAM, LPARAM);
inline intptr_t DialogBoxParamA(void*, const char*, HWND, DLGPROC, LPARAM) { return 0; }
inline BOOL DestroyWindow(HWND) { return 0; }
inline BOOL EnableWindow(HWND, BOOL) { return 0; }
inline HWND GetDlgItem(HWND, int) { return nullptr; }
inline BOOL SetWindowTextA(HWND, const char*) { return 0; }
inline BOOL SetDlgItemTextA(HWND, int, const char*) { return 0; }
inline int GetSystemMetrics(int) { return 0; }

struct OPENFILENAME {
  DWORD lStructSize;
  HWND hwndOwner;
  void* hInstance;
  const char* lpstrFilter;
  char* lpstrCustomFilter;
  DWORD nMaxCustFilter;
  DWORD nFilterIndex;
  char* lpstrFile;
  DWORD nMaxFile;
  char* lpstrFileTitle;
  DWORD nMaxFileTitle;
  const char* lpstrInitialDir;
  const char* lpstrTitle;
  DWORD Flags;
  WORD nFileOffset;
  WORD nFileExtension;
  const char* lpstrDefExt;
  LPARAM lCustData;
  void* lpfnHook;
  const char* lpTemplateName;
};
inline BOOL GetSaveFileNameA(OPENFILENAME*) { return 0; }

struct PALETTEENTRY {
  uint8_t peRed, peGreen, peBlue, peFlags;
};
struct LOGICALPALETTE {
  WORD palVersion;
  WORD palNumEntries;
  PALETTEENTRY palPalEntry[256];
};

struct MapiFileDesc {
  uint32_t ulReserved;
  uint32_t flFlags;
  uint32_t nPosition;
  char* lpszPathName;
  char* lpszFileName;
  void* lpFileType;
};
struct MapiMessage {
  uint32_t ulReserved;
  char* lpszSubject;
  char* lpszNoteText;
  char* lpszMessageType;
  char* lpszDateReceived;
  char* lpszConversationID;
  uint32_t flFlags;
  void* lpOriginator;
  uint32_t nRecipCount;
  void* lpRecips;
  uint32_t nFileCount;
  MapiFileDesc* lpFiles;
};

struct IMAGEHLP_SYMBOL {
  DWORD SizeOfStruct;
  DWORD Address;
  DWORD Size;
  DWORD Flags;
  DWORD MaxNameLength;
  char Name[0x200];
};
struct IMAGEHLP_LINE {
  DWORD SizeOfStruct;
  void* Key;
  DWORD LineNumber;
  char* FileName;
  DWORD Address;
};
struct ADDRESS {
  DWORD Offset;
  WORD Segment;
  DWORD Mode;
};
struct STACKFRAME {
  ADDRESS AddrPC, AddrReturn, AddrFrame, AddrStack, AddrBStore;
  void* FuncTableEntry;
  DWORD Params[4];
  BOOL Far, Virtual;
  DWORD Reserved[3];
  uint8_t KdHelp[0x28];
};

struct CONTEXT {
  DWORD ContextFlags;
  DWORD Dr0, Dr1, Dr2, Dr3, Dr6, Dr7;
  uint8_t FloatSave[0x70];
  DWORD SegGs, SegFs, SegEs, SegDs;
  DWORD Edi, Esi, Ebx, Edx, Ecx, Eax;
  DWORD Ebp, Eip, SegCs, EFlags, Esp, SegSs;
  uint8_t ExtendedRegisters[512];
};
struct EXCEPTION_RECORD {
  DWORD ExceptionCode;
  DWORD ExceptionFlags;
  EXCEPTION_RECORD* ExceptionRecord;
  void* ExceptionAddress;
  DWORD NumberParameters;
  DWORD ExceptionInformation[15];
};
struct EXCEPTION_POINTERS {
  EXCEPTION_RECORD* ExceptionRecord;
  CONTEXT* ContextRecord;
};

}  // namespace winstub
