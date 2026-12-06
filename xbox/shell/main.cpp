// UFC3MONS Xbox One shell.
//
// One source, built three times as three separate UWP games:
//
//   UFC Undisputed 3          -> game files in D:\DevelopmentFiles\UFC3
//   UFC Undisputed 3 Reborn   -> game files in D:\DevelopmentFiles\UFC3Reborn
//   UFC Undisputed Forever    -> game files in D:\DevelopmentFiles\UFCForever
//
// The package holds only this program and its tiles. The game files stay in
// D:\DevelopmentFiles (copied there with Device Portal), so they never take
// up app storage. They are read with the *FromApp file APIs, which the
// broadFileSystemAccess capability in the manifest opens up.
//
// At start-up the shell:
//   1. sets the timer to 1 ms (the console defaults to ~15.6 ms),
//   2. checks the CPU is what the build targets (Jaguar: AVX yes, AVX2 no),
//   3. reads the memory limit (about 5 GB once the app is set to Game),
//   4. finds the game files,
//   5. hands over to the game core if one is linked (ufc_core.h); otherwise
//      it shows what it found on the TV and in LocalState\ufc_boot.txt.
//
// Press A to look for the files again, for example after copying them.
// Press X (with an ISO) to copy default.xex out of the ISO into
// <folder>\xex\default.xex: the only file the game build needs, so the
// multi-GB ISO never has to leave the console.
//
// Build-time settings (CMakeLists.txt): UFC_EDITION, UFC_TITLE, UFC_DATA_FOLDER.

#include <windows.h>
#include <fileapifromapp.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <intrin.h>
#include <xinput.h>

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "font5x7.h"
#include "ufc_core.h"
#include "xdvdfs.h"
#include "xbox_one_s.h"

#ifndef UFC_EDITION
#error "UFC_EDITION must be set (0 Original, 1 Reborn, 2 Forever)"
#endif
#ifndef UFC_TITLE
#error "UFC_TITLE must be set"
#endif
#ifndef UFC_DATA_FOLDER
#error "UFC_DATA_FOLDER must be set"
#endif

#define UFC_WIDEN2(x) L##x
#define UFC_WIDEN(x) UFC_WIDEN2(x)

// Not in the app headers, but present on the console at run time.
extern "C" __declspec(dllimport) HMODULE WINAPI GetModuleHandleW(LPCWSTR name);

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::UI::Core;

namespace {

constexpr int kEdition = UFC_EDITION;
constexpr const char* kTitle = UFC_TITLE;
constexpr const wchar_t* kDataFolder = UFC_WIDEN(UFC_DATA_FOLDER);

// --- text helpers ----------------------------------------------------------

std::string Narrow(const std::wstring& w) {
  std::string s;
  s.reserve(w.size());
  for (wchar_t c : w) s.push_back(c < 0x80 ? char(c) : '?');
  return s;
}

std::string Format(const char* format, ...) {
  char buf[512];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buf, sizeof(buf), format, args);
  va_end(args);
  return buf;
}

struct Line {
  std::string text;
  uint32_t color;
};

constexpr uint32_t Rgb(uint8_t r, uint8_t g, uint8_t b) {
  return 0xFF000000u | (uint32_t(b) << 16) | (uint32_t(g) << 8) | r;
}
constexpr uint32_t kWhite = Rgb(240, 240, 240), kGrey = Rgb(160, 160, 160),
                   kGood = Rgb(60, 220, 60), kBad = Rgb(240, 70, 60),
                   kWarn = Rgb(240, 200, 40), kGold = Rgb(212, 160, 23);

std::vector<Line> g_lines;
std::wstring g_local;
bool g_dirty = true;  // the screen needs redrawing

void Say(uint32_t color, const std::string& text) {
  g_lines.push_back({text, color});
  g_dirty = true;
}

// Logging is slow on the console's storage, so the report is written once per
// scan, not per frame.
void WriteReport() {
  if (g_local.empty()) return;
  std::ofstream out(g_local + L"\\ufc_boot.txt", std::ios::trunc);
  for (const Line& l : g_lines) out << l.text << '\n';
}

// --- 1. timer ----------------------------------------------------------------

void SetOneMsTimer() {
  using NtSetTimerResolutionFn = LONG(NTAPI*)(ULONG, BOOLEAN, PULONG);
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  auto fn = ntdll ? reinterpret_cast<NtSetTimerResolutionFn>(
                        GetProcAddress(ntdll, "NtSetTimerResolution"))
                  : nullptr;
  ULONG current = 0;
  if (fn && fn(xbox_one_s::kTimerResolution100ns, TRUE, &current) >= 0) {
    Say(kGood, Format("TIMER  %.2f MS", current / 10000.0));
  } else {
    Say(kWarn, "TIMER  COULD NOT SET 1 MS, FRAME PACING MAY SUFFER");
  }
}

// --- 2. CPU -------------------------------------------------------------------

void CheckCpu() {
  int r[4]{};
  __cpuidex(r, 0, 0);  // (clang defines __cpuid as a macro)
  char vendor[13]{};
  std::memcpy(vendor + 0, &r[1], 4);
  std::memcpy(vendor + 4, &r[3], 4);
  std::memcpy(vendor + 8, &r[2], 4);
  __cpuidex(r, 1, 0);
  const bool sse42 = r[2] & (1 << 20), avx = r[2] & (1 << 28), f16c = r[2] & (1 << 29);
  __cpuidex(r, 7, 0);
  const bool avx2 = r[1] & (1 << 5);
  SYSTEM_INFO si{};
  GetNativeSystemInfo(&si);
  const bool ok = sse42 && avx && f16c;
  Say(ok ? kGood : kBad,
      Format("CPU    %s, %lu CORES VISIBLE, SSE4.2 %s AVX %s F16C %s AVX2 %s", vendor,
             si.dwNumberOfProcessors, sse42 ? "YES" : "NO", avx ? "YES" : "NO",
             f16c ? "YES" : "NO", avx2 ? "YES" : "NO"));
  if (!ok) Say(kBad, "       THIS BUILD NEEDS A JAGUAR-CLASS CPU (SSE4.2, AVX, F16C)");
}

// --- 3. memory ------------------------------------------------------------------

void CheckMemory() {
  using winrt::Windows::System::MemoryManager;
  const uint64_t limit = MemoryManager::AppMemoryUsageLimit();
  const bool game = limit >= xbox_one_s::kGameMemoryBytes - (256ull << 20);
  Say(game ? kGood : kWarn, Format("MEMORY %.2f GB LIMIT", limit / double(1ull << 30)));
  if (!game) {
    Say(kWarn, "       SET THIS APP TO GAME IN DEV HOME (VIEW BUTTON, VIEW DETAILS)");
    Say(kWarn, "       TO GET ABOUT 5 GB INSTEAD OF 1 GB");
  }
}

// --- 4. game files ------------------------------------------------------------

bool Exists(const std::wstring& path, bool* is_dir = nullptr) {
  WIN32_FILE_ATTRIBUTE_DATA a{};
  if (!GetFileAttributesExFromAppW(path.c_str(), GetFileExInfoStandard, &a)) return false;
  if (is_dir) *is_dir = a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
  return true;
}

// The first file in `dir` matching `pattern`, e.g. *.iso.
std::wstring FindOne(const std::wstring& dir, const wchar_t* pattern) {
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileExFromAppW((dir + L"\\" + pattern).c_str(), FindExInfoBasic, &fd,
                                     FindExSearchNameMatch, nullptr, 0);
  if (h == INVALID_HANDLE_VALUE) return {};
  std::wstring found;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
      found = dir + L"\\" + fd.cFileName;
      break;
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return found;
}

struct Found {
  std::wstring dir;    // the game folder
  std::wstring entry;  // the file the game starts from
  bool ps3 = false;    // a PS3 layout (EBOOT.BIN)

  bool iso() const {
    return entry.size() > 4 && _wcsicmp(entry.c_str() + entry.size() - 4, L".iso") == 0;
  }
  std::wstring xex_out() const { return dir + L"\\xex\\default.xex"; }
};

// --- copying default.xex out of the ISO --------------------------------------

class FileReader : public xdvdfs::Reader {
 public:
  explicit FileReader(const std::wstring& path)
      : h_(CreateFile2FromAppW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING,
                               nullptr)) {}
  ~FileReader() override {
    if (ok()) CloseHandle(h_);
  }
  bool ok() const { return h_ != INVALID_HANDLE_VALUE; }
  bool Read(uint64_t offset, void* buffer, size_t size) override {
    LARGE_INTEGER at;
    at.QuadPart = LONGLONG(offset);
    if (!SetFilePointerEx(h_, at, nullptr, FILE_BEGIN)) return false;
    auto* out = static_cast<uint8_t*>(buffer);
    while (size) {
      DWORD got = 0;
      const DWORD want = DWORD(std::min<size_t>(size, 1u << 30));
      if (!ReadFile(h_, out, want, &got, nullptr) || got == 0) return false;
      out += got;
      size -= got;
    }
    return true;
  }

 private:
  HANDLE h_;
};

// Copies default.xex out of the ISO next to it, into <folder>\xex.
bool CopyXexOutOfIso(const Found& f) {
  FileReader reader(f.entry);
  if (!reader.ok()) {
    Say(kBad, Format("X      CANNOT OPEN THE ISO (ERROR %lu)", GetLastError()));
    return false;
  }
  xdvdfs::Image image(reader);
  if (!image.Open()) {
    Say(kBad, "X      THIS ISO IS NOT AN XBOX 360 DISC IMAGE");
    return false;
  }
  xdvdfs::Entry xex;
  if (!image.Find("default.xex", xex)) {
    Say(kBad, "X      NO default.xex IN THE ISO");
    return false;
  }
  CreateDirectoryFromAppW((f.dir + L"\\xex").c_str(), nullptr);
  const std::wstring tmp = f.xex_out() + L".part";
  HANDLE out = CreateFile2FromAppW(tmp.c_str(), GENERIC_WRITE, 0, CREATE_ALWAYS, nullptr);
  if (out == INVALID_HANDLE_VALUE) {
    Say(kBad, Format("X      CANNOT WRITE %s (ERROR %lu)", Narrow(tmp).c_str(), GetLastError()));
    return false;
  }
  std::vector<uint8_t> buf(4u << 20);
  uint64_t done = 0;
  bool ok = true;
  while (ok && done < xex.size) {
    const size_t n = size_t(std::min<uint64_t>(buf.size(), xex.size - done));
    DWORD wrote = 0;
    ok = reader.Read(xex.offset + done, buf.data(), n) &&
         WriteFile(out, buf.data(), DWORD(n), &wrote, nullptr) && wrote == n;
    done += n;
  }
  CloseHandle(out);
  if (ok) {
    DeleteFileFromAppW(f.xex_out().c_str());
    ok = MoveFileFromAppW(tmp.c_str(), f.xex_out().c_str());
  }
  if (!ok) {
    DeleteFileFromAppW(tmp.c_str());
    Say(kBad, Format("X      COPY FAILED (ERROR %lu)", GetLastError()));
    return false;
  }
  Say(kGood, Format("X      COPIED default.xex (%.1f MB) TO", xex.size / 1048576.0));
  Say(kGood, "       " + Narrow(f.xex_out()));
  Say(kWhite, "       DOWNLOAD THAT ONE FILE WITH DEVICE PORTAL FOR THE BUILD.");
  return true;
}

// Where each game's files may be, best first. D:\DevelopmentFiles is the
// place to put them; the others are fallbacks.
std::vector<std::wstring> Roots() {
  std::vector<std::wstring> roots = {
      std::wstring(L"D:\\DevelopmentFiles\\") + kDataFolder,
      std::wstring(L"E:\\DevelopmentFiles\\") + kDataFolder,  // a USB drive
      std::wstring(L"E:\\") + kDataFolder,
  };
  if (!g_local.empty()) roots.push_back(g_local + L"\\" + kDataFolder);
  return roots;
}

bool LookIn(const std::wstring& dir, Found& f) {
  // Xbox 360 layout: the folder Reborn and the Original game extract to.
  const wchar_t* xex[] = {L"default.xex"};
  for (const wchar_t* name : xex) {
    if (Exists(dir + L"\\" + name)) {
      f = {dir, dir + L"\\" + name, false};
      return true;
    }
  }
  // A disc image, read directly (the PC launcher reads ISOs the same way).
  if (std::wstring iso = FindOne(dir, L"*.iso"); !iso.empty()) {
    f = {dir, iso, false};
    return true;
  }
  // PS3 layout, which the Forever mod ships as.
  const wchar_t* eboot[] = {L"PS3_GAME\\USRDIR\\EBOOT.BIN", L"USRDIR\\EBOOT.BIN",
                            L"EBOOT.BIN"};
  for (const wchar_t* name : eboot) {
    if (Exists(dir + L"\\" + name)) {
      f = {dir, dir + L"\\" + name, true};
      return true;
    }
  }
  return false;
}

bool FindGame(Found& f) {
  Say(kGold, "LOOKING FOR THE GAME FILES");
  bool any_dir = false;
  for (const std::wstring& root : Roots()) {
    bool is_dir = false;
    if (!Exists(root, &is_dir) || !is_dir) {
      Say(kGrey, "  " + Narrow(root) + "  (NOT THERE)");
      continue;
    }
    any_dir = true;
    if (LookIn(root, f)) {
      Say(kGood, "  " + Narrow(root));
      Say(kGood, "  FOUND " + Narrow(f.entry.substr(root.size() + 1)));
      return true;
    }
    Say(kWarn, "  " + Narrow(root) + "  (FOLDER IS THERE BUT THE GAME IS NOT)");
  }
  if (!any_dir && GetLastError() == ERROR_ACCESS_DENIED) {
    Say(kBad, "  ACCESS DENIED: THE PACKAGE NEEDS broadFileSystemAccess");
  }
  return false;
}

void ExplainMissing() {
  Say(kWhite, "");
  Say(kWhite, "COPY YOUR OWN GAME FILES WITH DEVICE PORTAL > FILE EXPLORER TO:");
  Say(kGold, "  D:\\DevelopmentFiles\\" + Narrow(kDataFolder));
  switch (kEdition) {
    case kUfcEditionOriginal:
      Say(kGrey, "  THE EXTRACTED XBOX 360 GAME (WITH default.xex), OR ITS .ISO");
      break;
    case kUfcEditionReborn:
      Say(kGrey, "  THE REBORN MOD FOLDER (WITH default.xex)");
      break;
    default:
      Say(kGrey, "  THE UFC UNDISPUTED FOREVER MOD FOLDER");
      break;
  }
  Say(kGrey, "THEN PRESS A.");
}

// --- the screen ----------------------------------------------------------------

constexpr UINT kWidth = xbox_one_s::kScreenWidth, kHeight = xbox_one_s::kScreenHeight;
constexpr UINT kBuffers = 2;
constexpr int kScale = 3, kCellW = 6 * kScale, kCellH = 11 * kScale;

std::vector<uint32_t> g_pixels(size_t(kWidth) * kHeight);

void DrawString(int col, int row, const std::string& text, uint32_t color) {
  int x0 = 60 + col * kCellW;
  const int y0 = 50 + row * kCellH;
  for (char ch : text) {
    int c = std::toupper(static_cast<unsigned char>(ch));
    if (c < 0x20 || c > 0x5F) c = '?';
    for (int x = 0; x < 5; ++x) {
      for (int y = 0; y < 7; ++y) {
        if (!(kFont5x7[c - 0x20][x] >> y & 1)) continue;
        for (int a = 0; a < kScale; ++a) {
          for (int b = 0; b < kScale; ++b) {
            const int px = x0 + x * kScale + b, py = y0 + y * kScale + a;
            if (px >= 0 && px < int(kWidth) && py >= 0 && py < int(kHeight)) {
              g_pixels[size_t(py) * kWidth + px] = color;
            }
          }
        }
      }
    }
    x0 += kCellW;
  }
}

void DrawScreen() {
  std::fill(g_pixels.begin(), g_pixels.end(), Rgb(10, 10, 14));
  DrawString(0, 0, kTitle, kGold);
  int row = 2;
  for (const Line& l : g_lines) DrawString(0, row++, l.text, l.color);
}

// --- D3D12: the status screen is drawn on the CPU and copied in --------------

template <typename T>
void Release(T*& p) {
  if (p) p->Release();
  p = nullptr;
}

struct Gpu {
  ID3D12Device* device = nullptr;
  ID3D12CommandQueue* queue = nullptr;
  ID3D12CommandAllocator* allocator = nullptr;
  ID3D12GraphicsCommandList* list = nullptr;
  ID3D12Fence* fence = nullptr;
  HANDLE fence_event = nullptr;
  UINT64 fence_value = 0;
  ID3D12Resource* upload = nullptr;
  uint8_t* upload_ptr = nullptr;
  IDXGISwapChain3* swap = nullptr;
  ID3D12Resource* back[kBuffers] = {};

  void Shutdown() {
    if (queue && fence) {
      queue->Signal(fence, ++fence_value);
      fence->SetEventOnCompletion(fence_value, fence_event);
      WaitForSingleObjectEx(fence_event, 1000, FALSE);
    }
    for (auto*& b : back) Release(b);
    Release(swap);
    if (upload) upload->Unmap(0, nullptr);
    Release(upload);
    Release(fence);
    Release(list);
    Release(allocator);
    Release(queue);
    Release(device);
    if (fence_event) CloseHandle(fence_event);
    fence_event = nullptr;
  }
};

bool InitGpu(Gpu& g, const CoreWindow& window) {
  HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.device));
  if (FAILED(hr)) {
    Say(kBad, Format("GPU    D3D12CreateDevice FAILED %08lX", hr));
    return false;
  }
  D3D12_COMMAND_QUEUE_DESC qd{};
  qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  if (FAILED(hr = g.device->CreateCommandQueue(&qd, IID_PPV_ARGS(&g.queue))) ||
      FAILED(hr = g.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                   IID_PPV_ARGS(&g.allocator))) ||
      FAILED(hr = g.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g.allocator,
                                              nullptr, IID_PPV_ARGS(&g.list))) ||
      FAILED(hr = g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g.fence)))) {
    Say(kBad, Format("GPU    COMMAND SETUP FAILED %08lX", hr));
    return false;
  }
  g.list->Close();
  g.fence_event = CreateEventExW(nullptr, nullptr, 0, EVENT_ALL_ACCESS);

  D3D12_HEAP_PROPERTIES heap{};
  heap.Type = D3D12_HEAP_TYPE_UPLOAD;
  D3D12_RESOURCE_DESC rd{};
  rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  rd.Width = UINT64(kWidth) * kHeight * 4;
  rd.Height = 1;
  rd.DepthOrArraySize = 1;
  rd.MipLevels = 1;
  rd.SampleDesc.Count = 1;
  rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  if (FAILED(hr = g.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd,
                                                    D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                    IID_PPV_ARGS(&g.upload))) ||
      FAILED(hr = g.upload->Map(0, nullptr, reinterpret_cast<void**>(&g.upload_ptr)))) {
    Say(kBad, Format("GPU    UPLOAD BUFFER FAILED %08lX", hr));
    return false;
  }

  IDXGIFactory2* factory = nullptr;
  if (FAILED(hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)))) {
    Say(kBad, Format("GPU    CreateDXGIFactory2 FAILED %08lX", hr));
    return false;
  }
  DXGI_SWAP_CHAIN_DESC1 sd{};
  sd.Width = kWidth;
  sd.Height = kHeight;
  sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = kBuffers;
  sd.Scaling = DXGI_SCALING_STRETCH;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
  IDXGISwapChain1* swap1 = nullptr;
  hr = factory->CreateSwapChainForCoreWindow(
      g.queue, static_cast<::IUnknown*>(winrt::get_abi(window)), &sd, nullptr, &swap1);
  Release(factory);
  if (FAILED(hr) || FAILED(hr = swap1->QueryInterface(IID_PPV_ARGS(&g.swap)))) {
    Release(swap1);
    Say(kBad, Format("GPU    SWAP CHAIN FAILED %08lX", hr));
    return false;
  }
  Release(swap1);
  for (UINT i = 0; i < kBuffers; ++i) {
    if (FAILED(hr = g.swap->GetBuffer(i, IID_PPV_ARGS(&g.back[i])))) {
      Say(kBad, Format("GPU    GetBuffer FAILED %08lX", hr));
      return false;
    }
  }
  return true;
}

void Barrier(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES from,
             D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER b{};
  b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition.pResource = r;
  b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  b.Transition.StateBefore = from;
  b.Transition.StateAfter = to;
  list->ResourceBarrier(1, &b);
}

void Present(Gpu& g) {
  std::memcpy(g.upload_ptr, g_pixels.data(), g_pixels.size() * 4);
  ID3D12Resource* back = g.back[g.swap->GetCurrentBackBufferIndex()];
  g.allocator->Reset();
  g.list->Reset(g.allocator, nullptr);
  Barrier(g.list, back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
  D3D12_TEXTURE_COPY_LOCATION dst{};
  dst.pResource = back;
  dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  D3D12_TEXTURE_COPY_LOCATION src{};
  src.pResource = g.upload;
  src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  src.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, kWidth, kHeight, 1, kWidth * 4};
  g.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
  Barrier(g.list, back, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
  g.list->Close();
  ID3D12CommandList* lists[] = {g.list};
  g.queue->ExecuteCommandLists(1, lists);
  // Sync interval 1: unpaced presents on the console get dropped (measured).
  g.swap->Present(1, 0);
  g.queue->Signal(g.fence, ++g.fence_value);
  if (g.fence->GetCompletedValue() < g.fence_value) {
    g.fence->SetEventOnCompletion(g.fence_value, g.fence_event);
    WaitForSingleObjectEx(g.fence_event, 1000, FALSE);
  }
}

// --- the app ----------------------------------------------------------------------

struct App : implements<App, IFrameworkViewSource, IFrameworkView> {
  IFrameworkView CreateView() { return *this; }
  void Initialize(const CoreApplicationView&) {}
  void Load(const hstring&) {}
  void Uninitialize() {}

  void SetWindow(const CoreWindow& window) {
    window_ = window;
    window.Closed([this](auto&&, auto&&) { closed_ = true; });
  }

  // Everything before the file search, done once.
  void Preflight() {
    try {
      g_local = std::wstring(
          winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
    } catch (...) {
    }
    SetOneMsTimer();
    CheckCpu();
    CheckMemory();
    Say(UfcCoreAvailable() ? kGood : kWarn,
        UfcCoreAvailable() ? "CORE   GAME CORE LINKED"
                           : "CORE   NO GAME CORE IN THIS BUILD (FILE CHECK ONLY)");
    preflight_ = g_lines;
  }

  // Looks for the files and, if the core is there, starts the game.
  // Returns true when the game ran.
  bool Scan() {
    g_lines = preflight_;
    g_dirty = true;
    Say(kWhite, "");
    Found f;
    if (!FindGame(f)) {
      ExplainMissing();
      WriteReport();
      return false;
    }
    found_ = f;
    if (f.iso()) {
      if (Exists(f.xex_out())) {
        Say(kGood, "  default.xex ALREADY COPIED OUT: " + Narrow(f.xex_out()));
      } else {
        Say(kGold, "  PRESS X TO COPY default.xex OUT OF THE ISO (FOR THE BUILD)");
      }
    }
    if (kEdition == kUfcEditionForever && f.ps3) {
      Say(kWarn, "");
      Say(kWarn, "THIS IS THE PS3 LAYOUT (EBOOT.BIN). THE GAME CORE IS THE XBOX 360");
      Say(kWarn, "RECOMPILATION, SO IT CANNOT RUN PS3 CODE. IT WILL NEED THE 360");
      Say(kWarn, "default.xex IN THIS FOLDER WITH THE MOD'S FILES.");
    }
    if (!UfcCoreAvailable()) {
      Say(kWhite, "");
      Say(kWhite, "THE FILES ARE IN PLACE. THIS BUILD HAS NO GAME CORE YET, SO IT");
      Say(kWhite, "STOPS HERE. SEE xbox/README.md.");
      WriteReport();
      return false;
    }
    WriteReport();
    if (f.ps3) return false;

    // Hand the window over to the game.
    gpu_.Shutdown();
    have_gpu_ = false;
    UfcLaunch launch{};
    launch.edition = kEdition;
    launch.data_dir = f.dir.c_str();
    launch.entry_file = f.entry.c_str();
    launch.local_dir = g_local.c_str();
    launch.core_window = winrt::get_abi(window_);
    const int32_t rc = UfcCoreRun(&launch);
    g_lines = preflight_;
    Say(rc == 0 ? kGood : kBad, Format("THE GAME EXITED WITH CODE %d", rc));
    WriteReport();
    have_gpu_ = InitGpu(gpu_, window_);
    return true;
  }

  void Run() {
    window_.Activate();
    Preflight();
    have_gpu_ = InitGpu(gpu_, window_);
    Scan();

    bool a_was_down = false, x_was_down = false;
    while (!closed_) {
      window_.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
      bool a_down = false, x_down = false;
      for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        XINPUT_STATE st{};
        if (XInputGetState(i, &st) == ERROR_SUCCESS &&
            (st.Gamepad.wButtons & XINPUT_GAMEPAD_A)) {
          a_down = true;
        }
        if (XInputGetState(i, &st) == ERROR_SUCCESS &&
            (st.Gamepad.wButtons & XINPUT_GAMEPAD_X)) {
          x_down = true;
        }
      }
      if (a_down && !a_was_down) Scan();
      a_was_down = a_down;
      if (x_down && !x_was_down && found_.iso()) {
        Say(kWhite, "");
        Say(kGold, "X      COPYING default.xex OUT OF THE ISO ...");
        if (have_gpu_) {
          DrawScreen();
          Present(gpu_);
        }
        g_lines.pop_back();
        CopyXexOutOfIso(found_);
        WriteReport();
      }
      x_was_down = x_down;
      if (have_gpu_) {
        // Redraw the pixels only when the text changed (overlays drawn at full
        // rate cost OpenJam real frame time on the One S).
        if (g_dirty) {
          DrawScreen();
          g_dirty = false;
        }
        Present(gpu_);
      } else {
        Sleep(16);
      }
    }
    gpu_.Shutdown();
  }

  CoreWindow window_{nullptr};
  bool closed_ = false;
  bool have_gpu_ = false;
  Gpu gpu_;
  std::vector<Line> preflight_;
  Found found_;
};

}  // namespace

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  CoreApplication::Run(make<App>());
  return 0;
}
