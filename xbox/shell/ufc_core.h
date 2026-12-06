// The seam between the UWP shell and the game itself.
//
// The shell finds the game files, sets up timing and shows status. The game
// (the UFC3MONS recompilation on a UWP build of ReXGlue) plugs in here by
// providing these two functions in a library linked with UFC_CORE_LIB. Until
// then core_stub.cpp is linked and the shell only shows what it found.

#pragma once

#include <cstdint>

extern "C" {

enum UfcEdition : int32_t {
  kUfcEditionOriginal = 0,  // UFC Undisputed 3 as released (Xbox 360)
  kUfcEditionReborn = 1,    // the UFC Undisputed Reborn mod
  kUfcEditionForever = 2,   // the UFC Undisputed Forever mod (made for PS3)
};

struct UfcLaunch {
  int32_t edition;            // UfcEdition
  const wchar_t* data_dir;    // e.g. D:\DevelopmentFiles\UFC3Reborn (read with *FromApp APIs)
  const wchar_t* entry_file;  // the file that was found: default.xex, an ISO or EBOOT.BIN
  const wchar_t* local_dir;   // the package's LocalState: saves, caches and logs go here
  void* core_window;          // ABI IUnknown* of the CoreWindow, for the D3D12 swap chain
};

// Nonzero when a real game core is linked in.
int32_t UfcCoreAvailable(void);

// Runs the game on the calling (UI) thread until it exits. The shell has
// released its swap chain before calling. Returns 0 on a normal exit.
int32_t UfcCoreRun(const UfcLaunch* launch);

}  // extern "C"
