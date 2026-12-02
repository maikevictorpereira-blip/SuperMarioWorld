#include "game/rewind.h"

namespace smw {

namespace {

void putVarint(std::vector<uint8_t>& out, size_t v) {
  while (v >= 0x80) { out.push_back(uint8_t(v | 0x80)); v >>= 7; }
  out.push_back(uint8_t(v));
}

size_t getVarint(const std::vector<uint8_t>& in, size_t& pos) {
  size_t v = 0;
  int shift = 0;
  while (pos < in.size()) {
    uint8_t b = in[pos++];
    v |= size_t(b & 0x7F) << shift;
    if (!(b & 0x80)) break;
    shift += 7;
  }
  return v;
}

// Encodes `x` as repeated (zero-run, literal-length, literal bytes) groups.
std::vector<uint8_t> encode(const std::vector<uint8_t>& x) {
  std::vector<uint8_t> out;
  const size_t n = x.size();
  size_t i = 0;
  while (i < n) {
    size_t z = 0;
    while (i + z < n && x[i + z] == 0) z++;
    size_t j = i + z, l = 0;
    while (j + l < n && x[j + l] != 0) l++;
    putVarint(out, z);
    putVarint(out, l);
    out.insert(out.end(), x.begin() + j, x.begin() + j + l);
    i = j + l;
  }
  return out;
}

void xorDecode(const std::vector<uint8_t>& in, std::vector<uint8_t>& dst) {
  size_t pos = 0, i = 0;
  while (pos < in.size()) {
    i += getVarint(in, pos);
    size_t l = getVarint(in, pos);
    for (size_t k = 0; k < l && pos < in.size() && i < dst.size(); k++) dst[i++] ^= in[pos++];
  }
}

}  // namespace

void RewindBuffer::clear() {
  deltas_.clear();
  last_.clear();
  bytes_ = 0;
}

void RewindBuffer::push(const std::vector<uint8_t>& state) {
  if (last_.size() != state.size()) {
    clear();
    last_ = state;
    return;
  }
  std::vector<uint8_t> x(state.size());
  for (size_t i = 0; i < x.size(); i++) x[i] = state[i] ^ last_[i];
  deltas_.push_back(encode(x));
  bytes_ += deltas_.back().size();
  last_ = state;
  while (deltas_.size() > maxSteps_) {
    bytes_ -= deltas_.front().size();
    deltas_.pop_front();
  }
}

bool RewindBuffer::pop(std::vector<uint8_t>& out) {
  if (deltas_.empty()) return false;
  xorDecode(deltas_.back(), last_);
  bytes_ -= deltas_.back().size();
  deltas_.pop_back();
  out = last_;
  return true;
}

}  // namespace smw
