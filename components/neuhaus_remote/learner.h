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
    INCOMPLETE,    // not enough identical frames on every channel: held too short or too far away
    UNCLEAR,       // more than one key in the same press
    OTHER_REMOTE,  // address differs from the keys learned before
  } status;
  int index;
  uint8_t address[ADDRESS_LEN];
  uint8_t body[CHANNELS][BODY_LEN];
  int frames[CHANNELS];  // identical frames received per channel
};

class Learner {
 public:
  static const int MIN_FRAMES = 3;         // identical frames needed on each channel
  static const uint32_t GAP_MS = 1000;     // silence that ends a key press
  static const uint32_t FORGET_MS = 5000;  // single frames older than this are noise

  void reset() {
    keys_.clear();
    this->clear_();
  }
  const std::vector<Learned> &keys() const { return keys_; }

  // frame: address + key bytes. There is no checksum; a frame counts once it repeats exactly.
  void add(int ch, const uint8_t *frame, uint32_t now) {
    if (ch < 0 || ch >= CHANNELS || is_flat_(frame))
      return;
    auto &list = seen_[ch];
    for (auto &s : list) {
      if (memcmp(s.frame, frame, FRAME_LEN) == 0) {
        s.count++;
        s.at = now;
        active_ = true;
        last_ = now;
        return;
      }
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
  static const size_t MAX_SEEN = 40;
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
  void clear_() {
    for (auto &list : seen_)
      list.clear();
    active_ = false;
  }
  Learned evaluate_() const {
    Learned r{};
    r.index = -1;
    r.status = Learned::OK;
    const uint8_t *best[CHANNELS] = {};
    bool complete = true, clear = true;
    for (int ch = 0; ch < CHANNELS; ch++) {
      int second = 0;
      for (auto &s : seen_[ch]) {
        if (s.count > r.frames[ch]) {
          second = r.frames[ch];
          r.frames[ch] = s.count;
          best[ch] = s.frame;
        } else if (s.count > second) {
          second = s.count;
        }
      }
      if (r.frames[ch] < MIN_FRAMES)
        complete = false;
      if (second > 1 && second * 2 >= r.frames[ch])
        clear = false;
    }
    if (!clear || !complete) {
      r.status = !clear ? Learned::UNCLEAR : Learned::INCOMPLETE;
      return r;
    }
    memcpy(r.address, best[0], ADDRESS_LEN);
    for (int ch = 0; ch < CHANNELS; ch++) {
      if (memcmp(best[ch], r.address, ADDRESS_LEN) != 0)
        r.status = Learned::UNCLEAR;
      memcpy(r.body[ch], best[ch] + ADDRESS_LEN, BODY_LEN);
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
