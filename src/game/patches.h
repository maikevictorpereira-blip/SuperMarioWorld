// patches.h - verified in-memory ROM patches. Every patch states the bytes it
// expects to replace, so a patch can never silently corrupt a different ROM
// revision or a ROM hack: if the bytes do not match, it is skipped and reported.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/cartridge.h"

namespace smw {

struct RomPatch {
  std::string name;
  uint32_t snesAddr = 0;
  std::vector<uint8_t> expected;     // bytes that must currently be there
  std::vector<uint8_t> replacement;  // same length as `expected`
};

struct PatchResult {
  std::string name;
  bool applied = false;
  std::string reason;  // why it was skipped
};

class PatchSet {
 public:
  void add(RomPatch p) { patches_.push_back(std::move(p)); }
  size_t size() const { return patches_.size(); }
  std::vector<PatchResult> apply(snes::Cartridge& cart) const;

 private:
  std::vector<RomPatch> patches_;
};

// Patches that widen sprite spawn/despawn ranges and camera limits for the
// vanilla US ROM. The table is filled in from the SMW disassembly (routine
// addresses and original bytes must be checked against it); it is empty until then.
PatchSet widescreenPatches();

}  // namespace smw
