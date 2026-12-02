// cartridge.h - ROM loading, header detection, LoROM/HiROM mapping, SRAM.
#pragma once
#include "common.h"

namespace snes {

class Cartridge {
 public:
  bool load(const u8* data, size_t size);

  // Returns true if the cartridge responds at this address.
  bool read(u8 bank, u16 addr, u8& value);
  bool write(u8 bank, u16 addr, u8 value);

  bool isHiRom() const { return hirom_; }
  const std::string& title() const { return title_; }
  size_t romSize() const { return rom_.size(); }
  const u8* romData() const { return rom_.data(); }
  u32 crc32() const;

  // Translates a SNES address to an offset in the ROM image (false if the
  // address is not ROM).
  bool snesToOffset(u32 addr, size_t& off) const;
  // Writes `n` bytes of ROM at a SNES address. If `expected` is non-null the
  // current bytes must match it, otherwise nothing is written.
  bool patch(u32 snesAddr, const u8* expected, const u8* data, size_t n);
  u8* sram() { return sram_.empty() ? nullptr : sram_.data(); }
  size_t sramSize() const { return sram_.size(); }

  void serialize(Serializer& s);  // SRAM only; ROM is never part of a state

 private:
  std::vector<u8> rom_;
  std::vector<u8> sram_;
  bool hirom_ = false;
  std::string title_;
};

}  // namespace snes
