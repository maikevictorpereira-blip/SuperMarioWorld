#include "game/patches.h"

namespace smw {

std::vector<PatchResult> PatchSet::apply(snes::Cartridge& cart) const {
  std::vector<PatchResult> results;
  for (const RomPatch& p : patches_) {
    PatchResult r;
    r.name = p.name;
    if (p.expected.empty() || p.expected.size() != p.replacement.size()) {
      r.reason = "malformed patch (expected/replacement length mismatch)";
    } else if (!cart.patch(p.snesAddr, p.expected.data(), p.replacement.data(), p.expected.size())) {
      r.reason = "address is not ROM or the original bytes do not match";
    } else {
      r.applied = true;
    }
    results.push_back(std::move(r));
  }
  return results;
}

PatchSet widescreenPatches() {
  PatchSet set;
  // Intentionally empty: add RomPatch entries here once each address and its
  // original bytes have been confirmed against the SMW disassembly.
  return set;
}

}  // namespace smw
