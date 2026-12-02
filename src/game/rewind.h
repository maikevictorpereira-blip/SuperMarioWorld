// rewind.h - frame-by-frame rewind history. Each step stores only the XOR of two
// consecutive save states (run-length coded), so a long history stays small.
// XOR is its own inverse, so going back one step is one XOR with the newest delta.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace smw {

class RewindBuffer {
 public:
  explicit RewindBuffer(size_t maxSteps = 1800) : maxSteps_(maxSteps) {}

  void clear();
  // Records the state reached after a frame. All states must be the same size.
  void push(const std::vector<uint8_t>& state);
  // Steps one frame back; `out` receives the earlier state. False when empty.
  bool pop(std::vector<uint8_t>& out);

  size_t steps() const { return deltas_.size(); }
  size_t bytesUsed() const { return bytes_; }

 private:
  std::deque<std::vector<uint8_t>> deltas_;
  std::vector<uint8_t> last_;
  size_t maxSteps_;
  size_t bytes_ = 0;
};

}  // namespace smw
