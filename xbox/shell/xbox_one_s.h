// Xbox One S facts the UWP builds are tuned for.
//
// Source: the OpenJam Xbox One launcher session (NBA JAM OFE, a ReXGlue
// recompilation running as a UWP game on this user's Xbox One S), which
// measured some of these on the console and took the rest from public specs.
// Each value says which.

#pragma once

#include <cstdint>

namespace xbox_one_s {

// --- CPU: AMD Jaguar (btver2), "Edmonton" SoC -----------------------------
// 8 cores at 1.75 GHz in two clusters of 4 (public spec). A game does not get
// all 8. OpenJam's process peaked at ~3.6 cores busy (measured), so the
// runtime should not count on more than about 4 busy threads.
inline constexpr int kCoresTotal = 8;
inline constexpr int kCoreClockMHz = 1750;
inline constexpr int kBusyThreadBudget = 4;

// ISA: SSE..SSE4.2, AVX (128-bit execution units), F16C, BMI1, MOVBE, AES,
// PCLMUL, POPCNT, LZCNT. No AVX2, FMA or BMI2: emitting them crashes with an
// illegal instruction (measured). Build with -march=btver2.
#if defined(__AVX2__) || defined(__FMA__) || defined(__BMI2__)
#error "Built with AVX2/FMA/BMI2: the Xbox One's Jaguar CPU does not have them. Use -march=btver2."
#endif

// --- GPU ---------------------------------------------------------------------
// 12 GCN compute units at 914 MHz, ~1.4 TFLOPS (public spec). Direct3D 12
// works from a UWP game in Dev Mode (measured); Vulkan does not exist there.
// Adapter "SraKmd", vendor 0x1414, device 0xD000; resource binding tier 3,
// tiled resources tier 2; no ROVs (measured).
inline constexpr int kComputeUnits = 12;
inline constexpr int kGpuClockMHz = 914;
inline constexpr uint32_t kAdapterVendor = 0x1414;
inline constexpr uint32_t kAdapterDevice = 0xD000;

// CoreWindow surface (measured).
inline constexpr uint32_t kScreenWidth = 1920;
inline constexpr uint32_t kScreenHeight = 1080;

// --- Memory --------------------------------------------------------------------
// 8 GB DDR3 + 32 MB ESRAM in total (public spec). In Dev Mode a package set
// to "Game" in Dev Home gets about 5 GB; set to "App" it gets about 1 GB.
inline constexpr uint64_t kGameMemoryBytes = 5ull << 30;
inline constexpr uint64_t kAppMemoryBytes = 1ull << 30;

// --- Timing --------------------------------------------------------------------
// The timer defaults to ~15.6 ms, which wrecks Sleep(1) and frame pacing
// (measured). The shell asks for 1 ms (in 100 ns units) at start-up.
inline constexpr unsigned long kTimerResolution100ns = 10000;

}  // namespace xbox_one_s
