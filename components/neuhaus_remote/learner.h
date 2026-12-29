#pragma once
// Turns received frames into learned keys. Plain C++ without ESPHome, so it can be tested on a PC (tests/).
#include <cstdint>
#include <cstring>
#include <vector>

namespace esphome {
namespace neuhaus_remote {

static const int CHANNELS = 3;
static const int ADDRESS_LEN = 6;
static const int BODY_LEN = 10;
static const int FRAME_LEN = ADDRESS_LEN + BODY_LEN;

struct Learned {
  enum Status {
    OK,            // new key, `index` is its number (0 = first)
    DUPLICATE,     // same key as `index`
    INCOMPLETE,    // not enough matching frames on every channel: held too short or too far away
    UNCLEAR,       // more than one key in the same press
    OTHER_REMOTE,  // address differs from the keys learned before
  } status;
  int index;
  uint8_t address[ADDRESS_LEN];
  uint8_t body[CHANNELS][BODY_LEN];
  int frames[CHANNELS];  // matching frames received per channel
};

class Learner {
 public:
  // Matching frames needed on each channel. The radio listens to a channel for 70 ms at a time, which is at most 4
  // frames. With 5, every channel was heard at least twice, so two quick presses cannot be mixed into one key.
  static const int MIN_FRAMES = 5;
  // Frames this close (of 128 bits) are the same key with reception errors. Different keys of a remote were at least
  // 19 bits apart, noise more than 30.
  static const int MAX_ERRORS = 6;
  static const uint32_t GAP_MS = 1000;     // silence that ends a key press
  static const uint32_t FORGET_MS = 5000;  // single frames older than this are noise

  void reset() {
    keys_.clear();
    this->clear_();
  }
  void forget() { this->clear_(); }  // drop the frames of the current key press
  const std::vector<Learned> &keys() const { return keys_; }

  // frame: address + key bytes. For remotes the codec cannot read, so there is no checksum: only frames that repeat
  // count.
  void add(int ch, const uint8_t *frame, uint32_t now) {
    if (ch < 0 || ch >= CHANNELS || is_flat_(frame))
      return;
    auto &list = seen_[ch];
    Seen *same = nullptr;
    for (auto &s : list) {
      int d = distance_(s.frame, frame);
      if (d <= MAX_ERRORS) {
        active_ = true;
        last_ = now;
      }
      if (d == 0)
        same = &s;
    }
    if (same != nullptr) {
      same->count++;
      same->at = now;
      return;
    }
    if (list.size() >= MAX_SEEN) {  // make room: drop the oldest frame seen only once
      size_t old = list.size();
      for (size_t i = 0; i < list.size(); i++)
        if (list[i].count == 1 && (old == list.size() || (int32_t) (list[i].at - list[old].at) < 0))
          old = i;
      if (old == list.size())
        return;
      list.erase(list.begin() + old);
    }
    Seen s;
    memcpy(s.frame, frame, FRAME_LEN);
    s.count = 1;
    s.at = now;
    list.push_back(s);
  }

  // Call often. True once per finished key press, with the result in `out`.
  bool poll(uint32_t now, Learned *out) {
    if (!active_) {
      for (auto &list : seen_)
        for (size_t i = list.size(); i-- > 0;)
          if (now - list[i].at > FORGET_MS)
            list.erase(list.begin() + i);
      return false;
    }
    if (now - last_ < GAP_MS)
      return false;
    *out = this->evaluate_();
    this->clear_();
    if (out->status == Learned::OK)
      keys_.push_back(*out);
    return true;
  }

 protected:
  static const size_t MAX_SEEN = 64;
  struct Seen {
    uint8_t frame[FRAME_LEN];
    int count;
    uint32_t at;
  };

  static bool is_flat_(const uint8_t *f) {  // 00 00 .. or FF FF ..: a carrier, not a remote
    for (int i = 1; i < FRAME_LEN; i++)
      if (f[i] != f[0])
        return false;
    return true;
  }
  static int distance_(const uint8_t *a, const uint8_t *b) {
    int d = 0;
    for (int i = 0; i < FRAME_LEN; i++)
      d += __builtin_popcount(a[i] ^ b[i]);
    return d;
  }
  void clear_() {
    for (auto &list : seen_)
      list.clear();
    active_ = false;
  }
  // Frames within `errors` bits of `frame`
  static int support_(const std::vector<Seen> &list, const uint8_t *frame, int errors) {
    int n = 0;
    for (auto &s : list)
      if (distance_(s.frame, frame) <= errors)
        n += s.count;
    return n;
  }
  // Bitwise majority of all frames close to `center`. False if a bit is not decided by at least two votes.
  static bool majority_(const std::vector<Seen> &list, const uint8_t *center, uint8_t *out) {
    bool sure = true;
    memset(out, 0, FRAME_LEN);
    for (int bit = 0; bit < FRAME_LEN * 8; bit++) {
      int votes = 0;
      for (auto &s : list)
        if (distance_(s.frame, center) <= MAX_ERRORS)
          votes += (s.frame[bit / 8] >> (bit % 8)) & 1 ? s.count : -s.count;
      if (votes > 0)
        out[bit / 8] |= 1 << (bit % 8);
      if (votes > -2 && votes < 2)
        sure = false;
    }
    return sure;
  }
  Learned evaluate_() const {
    Learned r{};
    r.index = -1;
    r.status = Learned::OK;
    uint8_t code[CHANNELS][FRAME_LEN] = {};
    bool complete = true, clear = true;
    for (int ch = 0; ch < CHANNELS; ch++) {
      auto &list = seen_[ch];
      const Seen *best = nullptr;
      for (auto &s : list) {
        int n = support_(list, s.frame, MAX_ERRORS);
        if (n > r.frames[ch] || (n == r.frames[ch] && best != nullptr && s.count > best->count)) {
          r.frames[ch] = n;
          best = &s;
        }
      }
      if (best == nullptr || r.frames[ch] < MIN_FRAMES || !majority_(list, best->frame, code[ch])) {
        complete = false;
        continue;
      }
      for (auto &s : list) {  // a second key in the same press?
        int n = support_(list, s.frame, MAX_ERRORS);
        if (distance_(s.frame, code[ch]) > 2 * MAX_ERRORS && n > 1 && n * 2 >= r.frames[ch])
          clear = false;
      }
    }
    if (!clear || !complete) {
      r.status = !clear ? Learned::UNCLEAR : Learned::INCOMPLETE;
      return r;
    }
    memcpy(r.address, code[0], ADDRESS_LEN);
    for (int ch = 0; ch < CHANNELS; ch++) {
      if (memcmp(code[ch], r.address, ADDRESS_LEN) != 0)
        r.status = Learned::UNCLEAR;
      memcpy(r.body[ch], code[ch] + ADDRESS_LEN, BODY_LEN);
    }
    if (r.status != Learned::OK)
      return r;
    r.index = (int) keys_.size();
    for (size_t i = 0; i < keys_.size(); i++) {
      if (memcmp(keys_[i].address, r.address, ADDRESS_LEN) != 0) {
        r.status = Learned::OTHER_REMOTE;
        return r;
      }
      if (memcmp(keys_[i].body, r.body, sizeof(r.body)) == 0) {
        r.status = Learned::DUPLICATE;
        r.index = (int) i;
        return r;
      }
    }
    return r;
  }

  std::vector<Learned> keys_;
  std::vector<Seen> seen_[CHANNELS];
  bool active_{false};
  uint32_t last_{0};
};

}  // namespace neuhaus_remote
}  // namespace esphome
