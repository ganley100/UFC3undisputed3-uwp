// Builds small fake Xbox 360 disc images (no game data) and checks that
// xdvdfs.h finds default.xex in each partition layout.
//
//   clang++ -std=c++20 -I xbox/shell xbox/tests/xdvdfs_test.cpp -o xdvdfs_test && ./xdvdfs_test

#include "xdvdfs.h"

#include <cstdio>
#include <cstdlib>

namespace {

struct MemReader : xdvdfs::Reader {
  std::vector<uint8_t>& image;
  explicit MemReader(std::vector<uint8_t>& i) : image(i) {}
  bool Read(uint64_t offset, void* buffer, size_t size) override {
    if (offset + size > image.size()) return false;
    std::memcpy(buffer, image.data() + offset, size);
    return true;
  }
};

void Put16(std::vector<uint8_t>& b, size_t at, uint16_t v) {
  b[at] = uint8_t(v);
  b[at + 1] = uint8_t(v >> 8);
}
void Put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) b[at + i] = uint8_t(v >> (8 * i));
}

// Writes one directory entry at `at` (bytes into the table); returns the
// offset of the next entry, 4-byte aligned.
size_t PutEntry(std::vector<uint8_t>& t, size_t at, uint16_t left, uint16_t right,
                uint32_t sector, uint32_t size, uint8_t attrs, const char* name) {
  const size_t n = std::strlen(name);
  Put16(t, at, left);
  Put16(t, at + 2, right);
  Put32(t, at + 4, sector);
  Put32(t, at + 8, size);
  t[at + 12] = attrs;
  t[at + 13] = uint8_t(n);
  std::memcpy(t.data() + at + 14, name, n);
  return (at + 14 + n + 3) & ~size_t(3);
}

std::vector<uint8_t> MakeImage(uint64_t base) {
  constexpr uint32_t kRootSector = 40, kXexSector = 41, kMediaSector = 42;
  const char payload[] = "XEX2-test-payload";
  std::vector<uint8_t> img(base + 44 * xdvdfs::kSector, 0);
  uint8_t* vd = img.data() + base + 32 * xdvdfs::kSector;
  std::memcpy(vd, xdvdfs::kMagic, xdvdfs::kMagicLen);
  std::vector<uint8_t> table(xdvdfs::kSector, 0xFF);
  // Tree: "media" (dir) at 0, left -> "default.xex", right -> "nxeart".
  size_t a = 0;
  size_t b = PutEntry(table, a, 0, 0, kMediaSector, 2048, xdvdfs::kAttrDirectory, "media");
  size_t c = PutEntry(table, b, 0, 0, kXexSector, sizeof(payload), 0x20, "default.xex");
  PutEntry(table, c, 0, 0, 43, 4, 0x20, "nxeart");
  Put16(table, a, uint16_t(b / 4));
  Put16(table, a + 2, uint16_t(c / 4));
  std::memcpy(img.data() + base + kRootSector * xdvdfs::kSector, table.data(), table.size());
  std::memcpy(img.data() + base + kXexSector * xdvdfs::kSector, payload, sizeof(payload));
  Put32(img, base + 32 * xdvdfs::kSector + 20, kRootSector);
  Put32(img, base + 32 * xdvdfs::kSector + 24, uint32_t(table.size()));
  return img;
}

int g_failures = 0;
void Check(bool ok, const char* what, uint64_t base) {
  std::printf("%s  %s (partition 0x%llX)\n", ok ? "ok  " : "FAIL", what,
              (unsigned long long)base);
  if (!ok) ++g_failures;
}

}  // namespace

int main() {
  for (uint64_t base : {uint64_t(0), uint64_t(0x2080000), uint64_t(0xFD90000)}) {
    std::vector<uint8_t> img = MakeImage(base);
    MemReader reader(img);
    xdvdfs::Image image(reader);
    Check(image.Open() && image.partition() == base, "opens", base);
    xdvdfs::Entry xex;
    Check(image.Find("DEFAULT.XEX", xex), "finds default.xex (any case)", base);
    char data[32]{};
    Check(xex.size == 18 && reader.Read(xex.offset, data, xex.size) &&
              std::strcmp(data, "XEX2-test-payload") == 0,
          "reads its data", base);
    xdvdfs::Entry none;
    Check(!image.Find("media", none), "skips directories", base);
  }
  std::vector<uint8_t> junk(1 << 20, 0);
  MemReader jr(junk);
  xdvdfs::Image ji(jr);
  Check(!ji.Open(), "rejects a non-Xbox image", 0);
  return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
