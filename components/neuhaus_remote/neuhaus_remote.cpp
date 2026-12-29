#include "neuhaus_remote.h"
#include <algorithm>
#include <cstring>
#include "esphome/core/application.h"
#include "esphome/core/log.h"

namespace esphome {
namespace neuhaus_remote {

static const char *const TAG = "neuhaus_remote";

// On air: 55 19 90 12 | 6 bytes address | 10 bytes key. See docs/protocol.md
static const uint8_t PREAMBLE[] = {0x00, 0x00, 0x55, 0x19, 0x90, 0x12};
static const uint8_t PACKET_LEN = sizeof(PREAMBLE) + FRAME_LEN;
static const uint32_t MHZ[CHANNELS] = {2405, 2419, 2476};
static const uint32_t PERIOD_US = 21140;  // the original repeats a frame this often on each channel
static const uint32_t STEP_MS = 200;      // the lamp makes one step per 200 ms while a key is held
static const uint32_t DWELL_MS = 70;      // listening time per channel, about three periods

enum : uint8_t {
  SRES = 0x30,
  SRX = 0x34,
  STX = 0x35,
  SIDLE = 0x36,
  SFRX = 0x3A,
  SFTX = 0x3B,
  PATABLE = 0x3E,
  FIFO = 0x3F
};
enum : uint8_t { PARTNUM = 0xF0, VERSION = 0xF1, MARCSTATE = 0xF5, TXBYTES = 0xFA, RXBYTES = 0xFB };

static std::string to_hex(const uint8_t *data, size_t len) {
  std::string s;
  char buf[3];
  for (size_t i = 0; i < len; i++) {
    snprintf(buf, sizeof(buf), "%02X", data[i]);
    s += buf;
  }
  return s;
}

// ---- Remote ----

void Remote::set_remote_id(uint8_t remote_id) {
  uint8_t frame[FRAME_LEN];
  Codec::encode({remote_id, 0, 0}, frame);
  memcpy(this->address_, frame, ADDRESS_LEN);  // does not depend on the key
  this->remote_id_ = remote_id;
}
void Remote::set_address(const std::string &address) { parse_hex(address, this->address_, ADDRESS_LEN); }
void Remote::add_key(const std::string &name, uint8_t number) {
  Key key;
  key.name = name;
  for (int ch = 0; ch < CHANNELS; ch++) {
    uint8_t frame[FRAME_LEN];
    Codec::encode({this->remote_id_, number, ch}, frame);
    memcpy(key.body[ch], frame + ADDRESS_LEN, BODY_LEN);
  }
  this->keys_.push_back(key);
}
void Remote::add_code(const std::string &name, const std::string &code) {
  Key key;
  key.name = name;
  parse_hex(code, &key.body[0][0], CHANNELS * BODY_LEN);
  this->keys_.push_back(key);
}
const Key *Remote::find_(const std::string &name) const {
  for (auto &key : this->keys_)
    if (key.name == name)
      return &key;
  return nullptr;
}
void Remote::send(const std::string &name, uint32_t ms) {
  const Key *key = this->find_(name);
  if (key == nullptr) {
    ESP_LOGE(TAG, "%s has no key %s, nothing sent", this->name_.c_str(), name.c_str());
    return;
  }
  this->radio_->send(this->address_, *key, ms);
}
void Remote::press(const std::string &name, uint32_t ms) {
  this->send(name, ms);
  if (this->has_key(name))
    this->on_step_.call(name);
}

// ---- CC2500 ----

uint8_t NeuhausRadio::strobe_(uint8_t s) {
  this->enable();
  uint8_t v = this->transfer_byte(s);
  this->disable();
  return v;
}
uint8_t NeuhausRadio::read_(uint8_t reg) {
  this->enable();
  this->transfer_byte(reg);
  uint8_t v = this->transfer_byte(0);
  this->disable();
  return v;
}
void NeuhausRadio::write_(uint8_t reg, uint8_t value) {
  this->enable();
  this->transfer_byte(reg);
  this->transfer_byte(value);
  this->disable();
}
bool NeuhausRadio::wait_idle_(uint32_t us) {
  uint32_t t0 = micros();
  while (micros() - t0 < us)
    if ((this->read_(MARCSTATE) & 0x1F) == 0x01)
      return true;
  return false;
}
void NeuhausRadio::set_channel_(int ch) {
  uint32_t f = (uint32_t) ((MHZ[ch] * 1000000ULL * 65536ULL + 13000000ULL) / 26000000ULL);
  this->write_(0x0D, f >> 16);
  this->write_(0x0E, f >> 8);
  this->write_(0x0F, f);
}

void NeuhausRadio::setup() {
  this->pa_->setup();
  this->pa_->digital_write(false);
  this->lna_->setup();
  this->lna_->digital_write(false);
  this->spi_setup();
  this->strobe_(SRES);
  delay(2);
  this->part_ = this->read_(PARTNUM);
  this->version_ = this->read_(VERSION);
  // 249.94 kBaud 2-FSK, 228.5 kHz deviation, fixed length, no CRC; preamble and sync word are sent as data
  static const uint8_t REGS[][2] = {
      {0x00, 0x2F}, {0x02, 0x2F}, {0x03, 0x07}, {0x06, PACKET_LEN}, {0x07, 0x00}, {0x08, 0x00}, {0x0A, 0x00},
      {0x0B, 0x12}, {0x0C, 0x00}, {0x10, 0x2D}, {0x11, 0x3B},       {0x12, 0x00}, {0x13, 0x02}, {0x14, 0xF8},
      {0x15, 0x71}, {0x17, 0x00}, {0x18, 0x18}, {0x21, 0xB6},       {0x22, 0x10}, {0x23, 0xEA}, {0x24, 0x0A},
      {0x25, 0x00}, {0x26, 0x11}, {0x2C, 0x88}, {0x2D, 0x31},       {0x2E, 0x0B}};
  for (auto &r : REGS)
    this->write_(r[0], r[1]);
  for (auto &r : REGS)
    if (r[0] < 0x23 && this->read_(0x80 | r[0]) != r[1])
      this->bad_registers_++;
  this->write_(PATABLE, 0x00);
  this->ok_ = this->part_ == 0x80 && this->version_ == 0x03 && this->bad_registers_ == 0;
  if (!this->ok_) {
    this->mark_failed();
    return;
  }
  this->rx_setup_();
  this->rx_start_();
  this->high_freq_.start();
  if (this->remotes_.empty())
    this->learn_start();
}

void NeuhausRadio::dump_config() {
  ESP_LOGCONFIG(TAG, "Neuhaus remote:");
  if (!this->ok_) {
    ESP_LOGE(TAG,
             "  CC2500 not found: part 0x%02X (should be 0x80), version 0x%02X (should be 0x03), %d registers wrong. "
             "Check the wiring and the 3.3 V supply",
             this->part_, this->version_, this->bad_registers_);
    return;
  }
  ESP_LOGCONFIG(TAG, "  CC2500 ok, TX power 0x%02X", this->power_);
  for (auto *remote : this->remotes_)
    ESP_LOGCONFIG(TAG, "  Remote '%s' with %u keys", remote->name_.c_str(), (unsigned) remote->keys_.size());
  if (this->learning_)
    ESP_LOGCONFIG(TAG, "  Learn mode is on");
}

// ---- Receive ----

void NeuhausRadio::rx_setup_() {
  // Sync word 90 12, then address and key bytes, plus two status bytes from the chip
  static const uint8_t REGS[][2] = {{0x04, 0x90}, {0x05, 0x12}, {0x06, FRAME_LEN}, {0x07, 0x04}, {0x12, 0x02},
                                    {0x19, 0x1D}, {0x1A, 0x1C}, {0x1B, 0xC7},      {0x1C, 0x40}, {0x1D, 0xB0}};
  this->pa_->digital_write(false);
  this->strobe_(SIDLE);
  for (auto &r : REGS)
    this->write_(r[0], r[1]);
  this->write_(PATABLE, 0x00);
  this->lna_->digital_write(true);
}
void NeuhausRadio::rx_start_() {
  this->strobe_(SIDLE);
  this->strobe_(SFRX);
  this->set_channel_(this->rx_ch_);
  this->strobe_(SRX);
}

void NeuhausRadio::loop() {
  if (!this->ok_)
    return;
  uint8_t state = this->read_(MARCSTATE) & 0x1F;
  if (state == 0x01 || state == 0x11) {  // packet finished (idle) or RX overflow
    if (state == 0x01 && (this->read_(RXBYTES) & 0x7F) >= FRAME_LEN + 2) {
      uint8_t b[FRAME_LEN + 2];
      this->enable();
      this->transfer_byte(0xC0 | FIFO);
      for (auto &x : b)
        x = this->transfer_byte(0);
      this->disable();
      int rssi = (int8_t) b[FRAME_LEN] / 2 - 71;
      if (this->learning_) {
        ESP_LOGD(TAG, "RX %u MHz %s %d dBm", (unsigned) MHZ[this->rx_ch_], to_hex(b, FRAME_LEN).c_str(), rssi);
        Packet packet;
        if (Codec::decode(b, &packet)) {
          this->learn_packet_(packet);
        } else if (this->found_keys_.empty() || millis() - this->packet_at_ > 2000) {
          this->learner_.add(this->rx_ch_, b, millis());
        }
      } else {
        this->heard_(b);
      }
    }
    this->rx_start_();
  }
  uint32_t now = millis();
  if (now - this->rx_since_ >= DWELL_MS) {
    this->rx_since_ = now;
    this->rx_ch_ = (this->rx_ch_ + 1) % CHANNELS;
    this->rx_start_();
  }
  Learned result;
  if (this->learning_ && this->learner_.poll(now, &result))
    this->learned_(result);
}

void NeuhausRadio::heard_(const uint8_t *frame) {
  for (auto *remote : this->remotes_) {
    int address_errors = 0;
    for (int i = 0; i < ADDRESS_LEN; i++)
      address_errors += __builtin_popcount(frame[i] ^ remote->address_[i]);
    if (address_errors > Learner::MAX_ERRORS)
      continue;
    for (auto &key : remote->keys_) {
      int errors = address_errors;
      for (int i = 0; i < BODY_LEN; i++)
        errors += __builtin_popcount(frame[ADDRESS_LEN + i] ^ key.body[this->rx_ch_][i]);
      if (errors > Learner::MAX_ERRORS)
        continue;
      uint32_t now = millis();
      bool fresh = &key != this->heard_key_ || now - this->heard_at_ > 600;  // no gap: still held
      this->heard_key_ = &key;
      this->heard_at_ = now;
      if (fresh)
        this->step_at_ = now;
      if (fresh || now - this->step_at_ >= STEP_MS) {
        if (!fresh)
          this->step_at_ += STEP_MS;
        remote->on_step_.call(key.name);
      }
      if (fresh) {
        ESP_LOGI(TAG, "Original remote '%s': %s", remote->name_.c_str(), key.name.c_str());
        remote->on_key_.call(key.name);
      }
      return;
    }
  }
}

// ---- Learn mode ----

void NeuhausRadio::learn_start() {
  if (!this->ok_) {
    ESP_LOGE(TAG, "Radio not ok, learn mode not started");
    return;
  }
  this->learner_.reset();
  this->found_keys_.clear();
  this->learning_ = true;
  ESP_LOGW(TAG, "LEARN MODE. Hold ON of the original remote for 2 seconds, 1 to 2 m from the antenna.");
}

// A frame the codec can read: sum and CRC are right, so one is enough
void NeuhausRadio::learn_packet_(const Packet &packet) {
  this->packet_at_ = millis();
  this->learner_.forget();
  if (!this->found_keys_.empty() && packet.remote_id != this->found_id_) {
    ESP_LOGW(TAG, "This is another remote");
    this->found_keys_.clear();
  }
  this->found_id_ = packet.remote_id;
  auto &keys = this->found_keys_;
  if (std::find(keys.begin(), keys.end(), packet.key) != keys.end())
    return;
  keys.push_back(packet.key);
  this->print_remote_();
}

void NeuhausRadio::print_remote_() {
  auto &keys = this->found_keys_;
  auto model = std::find_if(this->models_.begin(), this->models_.end(),
                            [&keys](auto &m) { return std::find(keys.begin(), keys.end(), m.second) != keys.end(); });
  if (model != this->models_.end()) {
    ESP_LOGW(TAG, "Remote found, looks like %s. If your lamp is another one, see the documentation.",
             model->first.c_str());
  } else {
    std::string names;
    for (auto &m : this->models_)
      names += (names.empty() ? "" : ", ") + m.first;
    ESP_LOGW(TAG, "Remote found, but this is not ON of a lamp in the library. Another key? Then press ON.");
    ESP_LOGW(TAG, "It was ON, and your lamp is one of these: %s? Then add 'model:' and keep only ON below 'keys:'.",
             names.c_str());
    ESP_LOGW(TAG, "Otherwise your lamp is new: press the other keys too, note the order, and rename them.");
  }
  ESP_LOGW(TAG, "Copy this below 'neuhaus_remote:' and keep it private: it controls your lamp.");
  ESP_LOGW(TAG, "  remotes:");
  ESP_LOGW(TAG, "    - id: my_remote");
  ESP_LOGW(TAG, "      remote_id: 0x%02X", this->found_id_);
  if (model != this->models_.end()) {
    ESP_LOGW(TAG, "      model: %s", model->first.c_str());
    return;
  }
  ESP_LOGW(TAG, "      keys:");
  for (size_t i = 0; i < keys.size(); i++)
    ESP_LOGW(TAG, "        \"KEY_%u\": 0x%02X", (unsigned) i + 1, keys[i]);
}

void NeuhausRadio::learned_(const Learned &r) {
  switch (r.status) {
    case Learned::OK:
      if (r.index == 0)
        ESP_LOGW(TAG,
                 "Unknown kind of remote: hold every key for 2 seconds, note the order, then press 'Learn finish'.");
      ESP_LOGW(TAG, "KEY_%d learned (%d/%d/%d frames). Next key.", r.index + 1, r.frames[0], r.frames[1], r.frames[2]);
      break;
    case Learned::DUPLICATE:
      ESP_LOGW(TAG, "This is KEY_%d again. Next key.", r.index + 1);
      break;
    case Learned::INCOMPLETE:
      ESP_LOGW(TAG, "Not enough received (%d/%d/%d frames). Hold the same key longer.", r.frames[0], r.frames[1],
               r.frames[2]);
      break;
    case Learned::UNCLEAR:
      ESP_LOGW(TAG, "More than one key received. Wait a moment, then hold the same key again.");
      break;
    case Learned::OTHER_REMOTE:
      ESP_LOGW(TAG, "This is another remote, ignored. Learn one remote at a time.");
      break;
  }
}

void NeuhausRadio::learn_finish() {
  if (!this->learning_) {
    ESP_LOGW(TAG, "Learn mode is not on");
    return;
  }
  auto &keys = this->learner_.keys();
  if (!this->found_keys_.empty()) {
    this->print_remote_();
    this->learning_ = this->remotes_.empty();
    return;
  }
  if (keys.empty()) {
    ESP_LOGW(TAG, "No key learned yet, learn mode stays on");
    return;
  }
  ESP_LOGW(TAG, "Copy this below 'neuhaus_remote:' and rename the keys. Keep it private: it controls your lamp.");
  ESP_LOGW(TAG, "  remotes:");
  ESP_LOGW(TAG, "    - id: my_remote");
  ESP_LOGW(TAG, "      address: \"%s\"", to_hex(keys[0].address, ADDRESS_LEN).c_str());
  ESP_LOGW(TAG, "      keys:");
  for (auto &k : keys)
    ESP_LOGW(TAG, "        \"KEY_%d\": \"%s\"", k.index + 1, to_hex(&k.body[0][0], CHANNELS * BODY_LEN).c_str());
  // Without a configured remote there is nothing else to do: stay in learn mode, so keys can be added
  this->learning_ = this->remotes_.empty();
}

// ---- Send ----

void NeuhausRadio::tx_setup_() {
  this->lna_->digital_write(false);
  this->strobe_(SIDLE);
  this->write_(0x06, PACKET_LEN);
  this->write_(0x07, 0x00);
  this->write_(0x12, 0x00);
  this->write_(PATABLE, this->power_);
}

bool NeuhausRadio::send_frame_(int ch, const uint8_t *address, const Key &key) {
  this->strobe_(SIDLE);
  this->strobe_(SFTX);
  this->set_channel_(ch);
  this->enable();
  this->transfer_byte(0x40 | FIFO);
  for (uint8_t b : PREAMBLE)
    this->transfer_byte(b);
  for (int i = 0; i < ADDRESS_LEN; i++)
    this->transfer_byte(address[i]);
  for (uint8_t b : key.body[ch])
    this->transfer_byte(b);
  this->disable();
  this->pa_->digital_write(true);
  this->strobe_(STX);  // calibrates (0.8 ms), sends (0.7 ms), returns to idle
  delayMicroseconds(1200);
  bool done = this->wait_idle_(3000);
  this->pa_->digital_write(false);
  bool sent = done && this->read_(TXBYTES) == 0;
  if (!done)
    this->strobe_(SIDLE);
  return sent;
}

void NeuhausRadio::send(const uint8_t *address, const Key &key, uint32_t ms) {
  if (!this->ok_) {
    ESP_LOGE(TAG, "Radio not ok, nothing sent");
    return;
  }
  ms = std::min<uint32_t>(ms, 2000);
  this->tx_setup_();
  uint32_t good = 0, n = 0, t0 = micros();
  while (true) {
    uint32_t due = n * (uint64_t) PERIOD_US / CHANNELS;
    if (due >= ms * 1000)
      break;
    int32_t wait = (int32_t) (due - (micros() - t0));
    if (wait > 0)
      delayMicroseconds(wait);
    if (this->send_frame_(n % CHANNELS, address, key))
      good++;
    if (++n % 30 == 0)
      App.feed_wdt();
  }
  this->strobe_(SIDLE);
  this->rx_setup_();
  this->rx_start_();
  ESP_LOGD(TAG, "Sent %s: %u of %u frames in %u ms", key.name.c_str(), (unsigned) good, (unsigned) n,
           (unsigned) ((micros() - t0) / 1000));
}

}  // namespace neuhaus_remote
}  // namespace esphome
