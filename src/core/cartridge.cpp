#include "cartridge.h"

namespace snes {

// Scores a candidate header at `off`. Higher is more plausible.
static int scoreHeader(const std::vector<u8>& rom, size_t off, bool hi) {
  if (off + 0x40 > rom.size()) return -1;
  const u8* h = rom.data() + off;
  int score = 0;
  unsigned comp = h[0x1C] | (h[0x1D] << 8);
  unsigned sum = h[0x1E] | (h[0x1F] << 8);
  if (((comp + sum) & 0xFFFF) == 0xFFFF) score += 4;
  unsigned reset = h[0x3C] | (h[0x3D] << 8);
  if (reset >= 0x8000) score += 2;
  u8 map = h[0x15];
  if ((map & 0x01) == (hi ? 1 : 0)) score += 2;
  if ((map & 0xE0) == 0x20) score += 1;
  return score;
}

bool Cartridge::load(const u8* data, size_t size) {
  if (!data || size < 0x8000) return false;
  size_t skip = ((size & 0x7FFF) == 0x200) ? 0x200 : 0;  // strip copier header
  rom_.assign(data + skip, data + size);

  int lo = scoreHeader(rom_, 0x7FC0, false);
  int hi = scoreHeader(rom_, 0xFFC0, true);
  hirom_ = hi > lo;
  size_t off = hirom_ ? 0xFFC0 : 0x7FC0;

  title_.clear();
  for (int i = 0; i < 21; i++) {
    char c = static_cast<char>(rom_[off + i]);
    title_.push_back((c >= 0x20 && c < 0x7F) ? c : ' ');
  }
  while (!title_.empty() && title_.back() == ' ') title_.pop_back();

  sram_.clear();
  int exp = rom_[off + 0x18];
  if (exp > 0 && exp <= 8) sram_.assign(size_t(1024) << exp, 0);
  return true;
}

bool Cartridge::read(u8 bank, u16 addr, u8& v) {
  const size_t n = rom_.size();
  if (n == 0) return false;
  if (!hirom_) {
    if (((bank >= 0x70 && bank <= 0x7D) || bank >= 0xF0) && addr < 0x8000) {
      if (sram_.empty()) return false;
      v = sram_[((size_t(bank & 0x7F) - 0x70) * 0x8000 + addr) % sram_.size()];
      return true;
    }
    if (addr >= 0x8000 || (bank & 0x7F) >= 0x40) {
      v = rom_[(size_t(bank & 0x7F) * 0x8000 + (addr & 0x7FFF)) % n];
      return true;
    }
    return false;
  }
  if ((bank & 0x7F) >= 0x20 && (bank & 0x7F) <= 0x3F && addr >= 0x6000 && addr < 0x8000) {
    if (sram_.empty()) return false;
    v = sram_[(size_t(bank & 0x1F) * 0x2000 + (addr - 0x6000)) % sram_.size()];
    return true;
  }
  if (addr >= 0x8000 || (bank & 0x7F) >= 0x40) {
    v = rom_[(size_t(bank & 0x3F) * 0x10000 + addr) % n];
    return true;
  }
  return false;
}

bool Cartridge::write(u8 bank, u16 addr, u8 v) {
  if (sram_.empty()) return false;
  if (!hirom_) {
    if (((bank >= 0x70 && bank <= 0x7D) || bank >= 0xF0) && addr < 0x8000) {
      sram_[((size_t(bank & 0x7F) - 0x70) * 0x8000 + addr) % sram_.size()] = v;
      return true;
    }
    return false;
  }
  if ((bank & 0x7F) >= 0x20 && (bank & 0x7F) <= 0x3F && addr >= 0x6000 && addr < 0x8000) {
    sram_[(size_t(bank & 0x1F) * 0x2000 + (addr - 0x6000)) % sram_.size()] = v;
    return true;
  }
  return false;
}

u32 Cartridge::crc32() const {
  u32 crc = 0xFFFFFFFFu;
  for (u8 b : rom_) {
    crc ^= b;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

bool Cartridge::snesToOffset(u32 addr, size_t& off) const {
  const u8 bank = addr >> 16;
  const u16 a = addr & 0xFFFF;
  if (rom_.empty() || bank == 0x7E || bank == 0x7F) return false;
  if (!hirom_) {
    if (a < 0x8000 && (bank & 0x7F) < 0x40) return false;
    off = (size_t(bank & 0x7F) * 0x8000 + (a & 0x7FFF)) % rom_.size();
    return true;
  }
  if (a < 0x8000 && (bank & 0x7F) < 0x40) return false;
  off = (size_t(bank & 0x3F) * 0x10000 + a) % rom_.size();
  return true;
}

bool Cartridge::patch(u32 snesAddr, const u8* expected, const u8* data, size_t n) {
  size_t off;
  if (!snesToOffset(snesAddr, off) || off + n > rom_.size()) return false;
  if (expected && std::memcmp(&rom_[off], expected, n) != 0) return false;
  std::memcpy(&rom_[off], data, n);
  return true;
}

void Cartridge::serialize(Serializer& s) {
  if (!sram_.empty()) s.bytes(sram_.data(), sram_.size());
}

}  // namespace snes
