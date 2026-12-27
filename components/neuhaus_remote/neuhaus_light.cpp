#include "neuhaus_light.h"
#ifdef USE_LIGHT
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace esphome {
namespace neuhaus_remote {

static const uint32_t KEY_MS = 300;   // a normal key press
static const uint32_t STEP_MS = 200;  // one brightness or color step
static const int EXTRA_STEPS = 3;

void NeuhausLight::set_range(int steps, float cold_mireds, float warm_mireds) {
  this->steps_ = steps;
  this->cold_ = cold_mireds;
  this->warm_ = warm_mireds;
  this->now_ = this->target_ = this->before_night_ = {steps, steps / 2};
}

void NeuhausLight::set_remote(Remote *remote) {
  this->remote_ = remote;
  remote->add_on_step_callback([this](const std::string &key) { this->key_heard_(key); });
}

light::LightTraits NeuhausLight::get_traits() {
  auto traits = light::LightTraits();
  if (this->has_color_()) {
    traits.set_supported_color_modes({light::ColorMode::COLOR_TEMPERATURE});
    traits.set_min_mireds(this->cold_);
    traits.set_max_mireds(this->warm_);
  } else {
    traits.set_supported_color_modes({light::ColorMode::BRIGHTNESS});
  }
  return traits;
}

// Only notes what is wanted; loop() sends the keys
void NeuhausLight::write_state(light::LightState *state) {
  if (this->own_update_) {
    this->own_update_ = false;
    this->in_transition_ = false;
    return;
  }
  const auto &values = state->remote_values;
  const bool on = values.is_on();
  Values wanted;
  wanted.level = this->clamp_(lroundf((values.get_brightness() - 0.01f) / 0.99f * this->steps_));
  wanted.color = this->has_color_() ? this->to_color_(values.get_color_temperature()) : this->target_.color;

  // During a transition ESPHome repeats the same command in every loop
  const bool continued = this->in_transition_ && on == this->requested_on_ && wanted.level == this->requested_.level &&
                         wanted.color == this->requested_.color;
  this->in_transition_ = state->is_transformer_active();
  this->requested_on_ = on;
  this->requested_ = wanted;
  if (continued)
    return;

  if (this->first_state_) {
    this->first_state_ = false;
    this->on_ = this->target_on_ = on;
    this->now_ = this->target_ = wanted;
    return;
  }

  // The same command again: send the power key again, because the assumed state may be wrong
  const bool repeated =
      on == this->target_on_ && wanted.level == this->target_.level && wanted.color == this->target_.color;
  if (on != this->target_on_ || repeated)
    this->send_power_ = true;
  this->target_on_ = on;
  if (!on)
    return;

  if (this->night_) {  // back to the values from before NIGHT, unless new ones were chosen
    this->night_ = false;
    this->leave_night_ = true;
    this->send_power_ = !this->on_;
    if (wanted.level == this->now_.level)
      wanted.level = this->before_night_.level;
    if (wanted.color == this->now_.color)
      wanted.color = this->before_night_.color;
    this->report_ = true;
  }
  // The ends of the range are the only positions that are certain. Go there with a few extra steps, or with the whole
  // range if the position is unknown or the user asks for the same end again.
  auto extra_steps = [this, repeated](int value, int old_value, bool synced) {
    if (value != 0 && value != this->steps_)
      return 0;
    if (repeated || !synced)
      return this->steps_;
    return value != old_value ? EXTRA_STEPS : 0;
  };
  this->extra_level_ = extra_steps(wanted.level, this->target_.level, this->level_synced_);
  if (this->color_keys_.empty()) {
    this->extra_color_ = this->has_color_() ? extra_steps(wanted.color, this->target_.color, this->color_synced_) : 0;
  } else {  // a color key is exact, sending it once more is enough
    this->extra_color_ = wanted.color == this->target_.color && (repeated || !this->color_synced_) ? 1 : 0;
  }
  this->target_ = wanted;
}

// Sends at most one key per pass, so a new target takes over at once
void NeuhausLight::loop() {
  if (this->report_ && !this->own_update_) {
    this->report_ = false;
    this->publish_(this->target_on_, this->target_);
  }

  if (this->send_power_) {
    this->send_power_ = false;
    this->on_ = this->target_on_;
    this->remote_->send(this->on_ ? "ON" : "OFF", KEY_MS);
    return;
  }
  if (!this->on_)
    return;

  const ColorKey *color_key = this->nearest_color_key_(this->target_.color);
  if (this->leave_night_) {
    this->leave_night_ = false;
    if (!this->night_exit_.empty())
      this->remote_->send(this->night_exit_, KEY_MS);
    if (color_key != nullptr) {  // night light is warm: set the color anew
      this->remote_->send(color_key->key, KEY_MS);
      this->now_.color = color_key->color;
    }
    return;
  }

  if (this->now_.level != this->target_.level || this->extra_level_ > 0) {
    bool up = this->target_.level == this->steps_;
    if (this->now_.level != this->target_.level) {
      up = this->target_.level > this->now_.level;
      this->now_.level += up ? 1 : -1;
    } else {
      this->level_synced_ = --this->extra_level_ == 0;
    }
    this->remote_->send(up ? "PLUS" : "MINUS", STEP_MS);
    return;
  }

  // A color key is exact and immediate. Use it if it hits the target or saves steps.
  if (color_key != nullptr && this->extra_color_ > 0 && this->now_.color == this->target_.color) {
    this->extra_color_ = 0;
    if (color_key->color == this->target_.color) {
      this->color_synced_ = true;
      this->remote_->send(color_key->key, KEY_MS);
    }
    return;
  }
  if (color_key != nullptr && this->now_.color != this->target_.color) {
    const int steps_after = std::abs(color_key->color - this->target_.color);
    if (steps_after == 0 || steps_after + 1 < std::abs(this->now_.color - this->target_.color)) {
      this->now_.color = color_key->color;
      this->color_synced_ = true;
      this->remote_->send(color_key->key, KEY_MS);
      return;
    }
  }
  if (this->now_.color != this->target_.color || this->extra_color_ > 0) {
    bool up = this->target_.color == this->steps_;
    if (this->now_.color != this->target_.color) {
      up = this->target_.color > this->now_.color;
      this->now_.color += up ? 1 : -1;
    } else {
      this->color_synced_ = --this->extra_color_ == 0;
    }
    this->remote_->send(up ? "WARMER" : "COLDER", STEP_MS);
  }
}

// A key of the original remote (once per step while held) or neuhaus_remote.press: only follow, send nothing
void NeuhausLight::key_heard_(const std::string &key) {
  if (this->state_ == nullptr || this->first_state_)
    return;
  const bool old_on = this->on_;
  const Values old = this->now_;

  if (key == "ON") {
    this->on_ = true;
  } else if (key == "OFF") {
    this->on_ = false;
  } else if (key == "NIGHT") {
    if (!this->night_)
      this->before_night_ = this->now_;
    this->on_ = this->night_ = true;
    this->now_ = {0, this->steps_};
  } else if (key == "PLUS") {
    this->now_.level = this->clamp_(this->now_.level + 1);
  } else if (key == "MINUS") {
    this->now_.level = this->clamp_(this->now_.level - 1);
  } else if (key == "WARMER") {
    this->now_.color = this->clamp_(this->now_.color + 1);
  } else if (key == "COLDER") {
    this->now_.color = this->clamp_(this->now_.color - 1);
  } else {
    if (key == this->night_exit_)
      this->night_ = false;
    auto hit = std::find_if(this->color_keys_.begin(), this->color_keys_.end(),
                            [&key](const ColorKey &color_key) { return color_key.key == key; });
    if (hit == this->color_keys_.end())
      return;
    this->now_.color = hit->color;
  }

  this->target_on_ = this->on_;
  this->target_ = this->now_;
  this->extra_level_ = this->extra_color_ = 0;
  this->send_power_ = false;
  const bool changed = this->on_ != old_on || this->now_.level != old.level || this->now_.color != old.color;
  if (!changed && this->state_->remote_values.is_on() == this->on_)
    return;
  this->leave_night_ = false;
  this->publish_(this->on_, this->now_);
}

void NeuhausLight::publish_(bool on, const Values &values) {
  this->own_update_ = true;
  auto call = this->state_->make_call();
  call.set_state(on);
  if (on) {
    call.set_brightness(std::min(1.0f, 0.01f + 0.99f * values.level / this->steps_));
    if (this->has_color_())
      call.set_color_temperature(this->cold_ + (this->warm_ - this->cold_) * values.color / this->steps_);
  }
  call.set_transition_length(0);
  call.perform();
}

int NeuhausLight::clamp_(int value) const { return std::max(0, std::min(this->steps_, value)); }

int NeuhausLight::to_color_(float mireds) const {
  return this->clamp_(lroundf((mireds - this->cold_) / (this->warm_ - this->cold_) * this->steps_));
}

const NeuhausLight::ColorKey *NeuhausLight::nearest_color_key_(int color) const {
  const ColorKey *best = nullptr;
  for (const auto &color_key : this->color_keys_) {
    if (best == nullptr || std::abs(color_key.color - color) < std::abs(best->color - color))
      best = &color_key;
  }
  return best;
}

}  // namespace neuhaus_remote
}  // namespace esphome
#endif
