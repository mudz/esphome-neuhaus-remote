#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "esphome/components/spi/spi.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "codec.h"
#include "learner.h"

namespace esphome {
namespace neuhaus_remote {

struct Key {
  std::string name;
  uint8_t body[CHANNELS][BODY_LEN];
};

class NeuhausRadio;

// One remote: its address and keys, either calculated from its ID and key numbers or as recorded codes
class Remote {
 public:
  Remote(NeuhausRadio *radio, const std::string &name) : radio_(radio), name_(name) {}
  void set_remote_id(uint8_t remote_id);
  void set_address(const std::string &address);
  void add_key(const std::string &name, uint8_t number);  // after set_remote_id()
  void add_code(const std::string &name, const std::string &code);
  bool has_key(const std::string &name) const { return this->find_(name) != nullptr; }
  // Send a key as if it was held for `ms`
  void send(const std::string &name, uint32_t ms);
  // Same, and the light entity follows as if the key came from the original remote
  void press(const std::string &name, uint32_t ms);
  // Original remote: once per key press / once per 200 ms step while held (and for press())
  void add_on_key_callback(std::function<void(std::string)> &&f) { this->on_key_.add(std::move(f)); }
  void add_on_step_callback(std::function<void(std::string)> &&f) { this->on_step_.add(std::move(f)); }

 protected:
  friend class NeuhausRadio;
  const Key *find_(const std::string &name) const;
  NeuhausRadio *radio_;
  std::string name_;
  uint8_t remote_id_{0};
  uint8_t address_[ADDRESS_LEN]{};
  std::vector<Key> keys_;
  CallbackManager<void(std::string)> on_key_, on_step_;
};

class NeuhausRadio : public Component,
                     public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST, spi::CLOCK_POLARITY_LOW, spi::CLOCK_PHASE_LEADING,
                                           spi::DATA_RATE_1MHZ> {
 public:
  void set_pa_en(GPIOPin *pin) { this->pa_ = pin; }
  void set_lna_en(GPIOPin *pin) { this->lna_ = pin; }
  void set_power(uint8_t power) { this->power_ = power; }
  // Library entry, so learn mode can name the model: they differ in the number of ON
  void add_model(const std::string &name, uint8_t on) { this->models_.push_back({name, on}); }
  void add_remote(Remote *remote) { this->remotes_.push_back(remote); }
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void send(const uint8_t *address, const Key &key, uint32_t ms);
  void learn_start();
  void learn_finish();

 protected:
  uint8_t strobe_(uint8_t s);
  uint8_t read_(uint8_t reg);
  void write_(uint8_t reg, uint8_t value);
  bool wait_idle_(uint32_t us);
  void set_channel_(int ch);
  bool send_frame_(int ch, const uint8_t *address, const Key &key);
  void rx_setup_();
  void rx_start_();
  void tx_setup_();
  void heard_(const uint8_t *frame);
  void learned_(const Learned &r);
  void learn_packet_(const Packet &packet);
  void print_remote_();

  GPIOPin *pa_{nullptr}, *lna_{nullptr};
  uint8_t power_{0xC6}, part_{0}, version_{0};
  int bad_registers_{0};
  bool ok_{false}, learning_{false};
  std::vector<Remote *> remotes_;
  std::vector<std::pair<std::string, uint8_t>> models_;
  Learner learner_;
  std::vector<uint8_t> found_keys_;  // learn mode: key numbers of the remote found_id_
  uint8_t found_id_{0};
  uint32_t packet_at_{0};
  const Key *heard_key_{nullptr};
  uint32_t heard_at_{0}, step_at_{0}, rx_since_{0};
  int rx_ch_{0};
  HighFrequencyLoopRequester high_freq_;
};

class KeyTrigger : public Trigger<std::string> {
 public:
  explicit KeyTrigger(Remote *remote) {
    remote->add_on_key_callback([this](const std::string &key) { this->trigger(key); });
  }
};

template<typename... Ts>
class PressAction : public Action<Ts...> {
 public:
  explicit PressAction(Remote *remote) : remote_(remote) {}
  TEMPLATABLE_VALUE(std::string, key)
  void set_hold(uint32_t ms) { this->hold_ = ms; }
  void play(const Ts &...x) override { this->remote_->press(this->key_.value(x...), this->hold_); }

 protected:
  Remote *remote_;
  uint32_t hold_{300};
};

template<typename... Ts>
class LearnStartAction : public Action<Ts...> {
 public:
  explicit LearnStartAction(NeuhausRadio *radio) : radio_(radio) {}
  void play(const Ts &...x) override { this->radio_->learn_start(); }

 protected:
  NeuhausRadio *radio_;
};

template<typename... Ts>
class LearnFinishAction : public Action<Ts...> {
 public:
  explicit LearnFinishAction(NeuhausRadio *radio) : radio_(radio) {}
  void play(const Ts &...x) override { this->radio_->learn_finish(); }

 protected:
  NeuhausRadio *radio_;
};

}  // namespace neuhaus_remote
}  // namespace esphome
