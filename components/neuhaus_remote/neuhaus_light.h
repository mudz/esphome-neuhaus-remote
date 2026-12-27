#pragma once
#include "esphome/core/defines.h"
#ifdef USE_LIGHT
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "neuhaus_remote.h"

namespace esphome {
namespace neuhaus_remote {

// Counts brightness (0..steps) and colour (0 = cold .. steps = warm) and sends the keys to reach what was asked for.
class NeuhausLight : public light::LightOutput, public Component {
 public:
  void set_range(int steps, float cold, float warm) {
    steps_ = steps; cold_ = cold; warm_ = warm;
    day_lv_ = lv_ = want_lv_ = steps;
    day_ct_ = ct_ = want_ct_ = steps / 2;
  }
  void add_color_key(const std::string &key, float mireds) { color_keys_.push_back({key, this->to_ct_(mireds)}); }
  void set_night_exit(const std::string &key) { night_exit_ = key; }
  void set_remote(Remote *remote) {
    remote_ = remote;
    remote->add_on_step_callback([this](const std::string &key) { this->applied_(key); });
  }

  light::LightTraits get_traits() override {
    auto t = light::LightTraits();
    if (this->has_color_()) {
      t.set_supported_color_modes({light::ColorMode::COLOR_TEMPERATURE});
      t.set_min_mireds(cold_);
      t.set_max_mireds(warm_);
    } else {
      t.set_supported_color_modes({light::ColorMode::BRIGHTNESS});
    }
    return t;
  }
  void setup_state(light::LightState *s) override { state_ = s; }

  void write_state(light::LightState *s) override {
    auto v = s->remote_values;
    bool on = v.is_on();
    int lv = this->clamp_(lroundf((v.get_brightness() - 0.01f) / 0.99f * steps_));
    int ct = this->has_color_() ? this->to_ct_(v.get_color_temperature()) : want_ct_;
    if (sync_) {  // our own report, nothing to send
      sync_ = false;
      return;
    }
    if (first_) {  // boot: take over the remembered state, never send
      first_ = false;
      on_ = want_on_ = on; lv_ = want_lv_ = lv; ct_ = want_ct_ = ct;
      return;
    }
    bool same = on == want_on_ && lv == want_lv_ && ct == want_ct_;
    if (on != want_on_ || same) power_ = true;  // same command again: send the key again, the state may be wrong
    want_on_ = on;
    if (on && night_) {  // back to normal light with the values from before NIGHT, unless new ones were chosen
      night_ = false; leave_night_ = true; power_ = !on_;
      if (lv == lv_) lv = day_lv_;
      if (ct == ct_) ct = day_ct_;
      report_ = true;
    }
    if (on) {  // at the ends a few extra steps remove any drift
      if (lv != want_lv_) { want_lv_ = lv; lv_extra_ = (lv == 0 || lv == steps_) ? 3 : 0; }
      if (ct != want_ct_) { want_ct_ = ct; ct_extra_ = color_keys_.empty() && (ct == 0 || ct == steps_) ? 3 : 0; }
    }
  }

  void loop() override {  // at most one key per pass, so a new target takes over at once
    if (report_ && !sync_) { report_ = false; this->publish_(want_on_, want_lv_, want_ct_); }
    const ColorKey *near = this->nearest_(want_ct_);
    if (power_) {
      power_ = false; on_ = want_on_;
      remote_->send(on_ ? "ON" : "OFF", 300);
    } else if (!on_) {
      return;
    } else if (leave_night_) {
      leave_night_ = false;
      if (!night_exit_.empty()) remote_->send(night_exit_, 300);
      if (near != nullptr) { remote_->send(near->key, 300); ct_ = near->ct; }  // NIGHT is warm: set the colour anew
    } else if (lv_ != want_lv_ || lv_extra_ > 0) {
      bool up = lv_ != want_lv_ ? want_lv_ > lv_ : want_lv_ == steps_;
      if (lv_ != want_lv_) lv_ += up ? 1 : -1; else lv_extra_--;
      remote_->send(up ? "PLUS" : "MINUS", 200);
    } else if (near != nullptr && ct_ != want_ct_ &&
               (near->ct == want_ct_ || std::abs(near->ct - want_ct_) + 1 < std::abs(ct_ - want_ct_))) {
      ct_ = near->ct;  // colour key: exact and at once, then at most a few steps
      remote_->send(near->key, 300);
    } else if (ct_ != want_ct_ || ct_extra_ > 0) {
      bool up = ct_ != want_ct_ ? want_ct_ > ct_ : want_ct_ == steps_;
      if (ct_ != want_ct_) ct_ += up ? 1 : -1; else ct_extra_--;
      remote_->send(up ? "WARMER" : "COLDER", 200);
    }
  }

 protected:
  struct ColorKey { std::string key; int ct; };

  // A key of the original remote (once per step while held) or neuhaus_remote.press: only update the state
  void applied_(const std::string &k) {
    if (state_ == nullptr || first_) return;
    bool on0 = on_; int lv0 = lv_, ct0 = ct_;
    if (k == "ON") on_ = true;
    else if (k == "OFF") on_ = false;
    else if (k == "NIGHT") {
      if (!night_) { day_lv_ = lv_; day_ct_ = ct_; }
      on_ = night_ = true; lv_ = 0; ct_ = steps_;
    }
    else if (k == "PLUS") lv_ = this->clamp_(lv_ + 1);
    else if (k == "MINUS") lv_ = this->clamp_(lv_ - 1);
    else if (k == "WARMER") ct_ = this->clamp_(ct_ + 1);
    else if (k == "COLDER") ct_ = this->clamp_(ct_ - 1);
    else {
      if (k == night_exit_) night_ = false;
      const ColorKey *hit = nullptr;
      for (auto &q : color_keys_) if (k == q.key) hit = &q;
      if (hit == nullptr) return;
      ct_ = hit->ct;
    }
    want_on_ = on_; want_lv_ = lv_; want_ct_ = ct_; lv_extra_ = ct_extra_ = 0; power_ = false;
    if (on_ == on0 && lv_ == lv0 && ct_ == ct0 && state_->remote_values.is_on() == on_) return;  // nothing new
    leave_night_ = false;
    this->publish_(on_, lv_, ct_);
  }
  void publish_(bool on, int lv, int ct) {
    sync_ = true;
    auto c = state_->make_call();
    c.set_state(on);
    if (on) {
      c.set_brightness(std::min(1.0f, 0.01f + 0.99f * lv / steps_));
      if (this->has_color_()) c.set_color_temperature(cold_ + (warm_ - cold_) * ct / steps_);
    }
    c.set_transition_length(0);
    c.perform();
  }
  bool has_color_() const { return remote_->has_key("WARMER"); }
  int clamp_(int v) const { return std::max(0, std::min(steps_, v)); }
  int to_ct_(float mireds) const { return this->clamp_(lroundf((mireds - cold_) / (warm_ - cold_) * steps_)); }
  const ColorKey *nearest_(int ct) const {
    const ColorKey *b = nullptr;
    for (auto &q : color_keys_) if (b == nullptr || std::abs(q.ct - ct) < std::abs(b->ct - ct)) b = &q;
    return b;
  }

  Remote *remote_{nullptr};
  light::LightState *state_{nullptr};
  std::string night_exit_;
  std::vector<ColorKey> color_keys_;
  int steps_{14};
  float cold_{153}, warm_{370};
  bool first_{true}, sync_{false}, on_{false}, want_on_{false}, power_{false};
  bool night_{false}, leave_night_{false}, report_{false};
  int day_lv_{14}, day_ct_{7};
  int lv_{14}, want_lv_{14}, lv_extra_{0}, ct_{7}, want_ct_{7}, ct_extra_{0};
};

}  // namespace neuhaus_remote
}  // namespace esphome
#endif
