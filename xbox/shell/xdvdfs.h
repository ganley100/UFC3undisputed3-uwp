// Finds a file in an Xbox 360 disc image (XDVDFS), so the shell can pull
// default.xex out of the ISO on the console instead of the ISO being
// extracted on a PC and uploaded again.
//
// Header only and platform free: the caller supplies the reads.
//
// Layout: the game partition starts at one of a few fixed offsets, depending
// on the disc type. 32 sectors in, the volume descriptor starts with
// "MICROSOFT*XBOX*MEDIA", then the root directory's sector and size. A
// directory is a binary tree of entries:
//   u16 left, u16 right   (child offsets in 4-byte units, 0 or 0xFFFF = none)
//   u32 sector, u32 size  (the file's data, sectors relative to the partition)
//   u8 attributes, u8 name length, name
// All little-endian. Sectors are 2048 bytes.

#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace xdvdfs {

constexpr uint64_t kSector = 2048;
constexpr char kMagic[] = "MICROSOFT*XBOX*MEDIA";
constexpr size_t kMagicLen = 20;
constexpr uint8_t kAttrDirectory = 0x10;

// Game partition offsets: plain XISO, XGD3, XGD2, XGD1.
constexpr uint64_t kPartitions[] = {0, 0x2080000, 0xFD90000, 0x18300000};

class Reader {
 public:
  virtual ~Reader() = default;
  virtual bool Read(uint64_t offset, void* buffer, size_t size) = 0;
};

struct Entry {
  std::string name;
  uint64_t offset = 0;  // absolute byte offset of the data in the image
  uint64_t size = 0;
  bool directory = false;
};

inline uint32_t Le32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline uint16_t Le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

inline bool SameName(const std::string& a, const char* b) {
  const size_t n = std::strlen(b);
  if (a.size() != n) return false;
  for (size_t i = 0; i < n; ++i) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = char(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = char(y - 'A' + 'a');
    if (x != y) return false;
  }
  return true;
}

class Image {
 public:
  explicit Image(Reader& reader) : reader_(reader) {}

  // Finds the game partition. False if this is not an Xbox disc image.
  bool Open() {
    for (uint64_t base : kPartitions) {
      uint8_t vd[28];
      if (!reader_.Read(base + 32 * kSector, vd, sizeof(vd))) continue;
      if (std::memcmp(vd, kMagic, kMagicLen) != 0) continue;
      base_ = base;
      root_sector_ = Le32(vd + 20);
      root_size_ = Le32(vd + 24);
      return root_size_ != 0;
    }
    return false;
  }

  uint64_t partition() const { return base_; }

  // Lists one directory (the root when sector/size are 0).
  bool List(std::vector<Entry>& out, uint32_t sector = 0, uint32_t size = 0) {
    if (sector == 0 && size == 0) {
      sector = root_sector_;
      size = root_size_;
    }
    if (size == 0 || size > (64u << 20)) return false;
    std::vector<uint8_t> table(size);
    if (!reader_.Read(base_ + uint64_t(sector) * kSector, table.data(), size)) return false;
    std::vector<uint8_t> seen(size / 4 + 1, 0);
    std::vector<uint32_t> todo = {0};
    while (!todo.empty()) {
      const uint32_t at = todo.back();
      todo.pop_back();
      if (at + 14 > size || seen[at / 4]) continue;
      seen[at / 4] = 1;
      const uint8_t* e = table.data() + at;
      const uint16_t left = Le16(e), right = Le16(e + 2);
      const uint8_t attrs = e[12], name_len = e[13];
      if (left == 0xFFFF && right == 0xFFFF) continue;  // padding
      if (name_len == 0 || at + 14 + name_len > size) continue;
      Entry entry;
      entry.name.assign(reinterpret_cast<const char*>(e + 14), name_len);
      entry.offset = base_ + uint64_t(Le32(e + 4)) * kSector;
      entry.size = Le32(e + 8);
      entry.directory = attrs & kAttrDirectory;
      out.push_back(entry);
      if (left && left != 0xFFFF) todo.push_back(uint32_t(left) * 4);
      if (right && right != 0xFFFF) todo.push_back(uint32_t(right) * 4);
    }
    return true;
  }

  // Finds a file in the root directory by name (case ignored).
  bool Find(const char* name, Entry& out) {
    std::vector<Entry> root;
    if (!List(root)) return false;
    for (const Entry& e : root) {
      if (!e.directory && SameName(e.name, name)) {
        out = e;
        return true;
      }
    }
    return false;
  }

 private:
  Reader& reader_;
  uint64_t base_ = 0;
  uint32_t root_sector_ = 0, root_size_ = 0;
};

}  // namespace xdvdfs
