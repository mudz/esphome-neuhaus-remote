#include "neuhaus_dual_light.h"
#ifdef USE_LIGHT
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "esphome/core/hal.h"

namespace esphome {
namespace neuhaus_remote {

static const uint32_t KEY_MS = 300;         // a normal key press
static const uint32_t STEP_MS = 200;        // one brightness or color step
static const uint32_t SELECT_GAP_MS = 300;  // pause after SELECT, so that two presses are not taken for one
static const uint32_t SETTLE_MS = 500;      // a slider sends many values: SELECT only after the last one
static const uint32_t HEARD_SELECT_MS = 4000;
static const int EXTRA_STEPS = 3;

// ---- One value ----

void NeuhausDualLight::Track::go(int value, int steps, bool repeated) {
  const bool moving = this->now != value || this->home_left > 0;
  this->target = value;
  this->home_left = 0;
  if (value == 0 || value == steps) {  // go to the end with extra steps, or with the whole range if unsure
    this->home_dir = value == 0 ? -1 : 1;
    if (repeated || !this->synced || this->lost) {
      this->home_left = steps;
    } else if (moving) {
      this->home_left = std::abs(value - this->now) + EXTRA_STEPS;
    }
  } else if (this->lost) {  // first to the nearer end, then to the value
    this->home_dir = 2 * value >= steps ? 1 : -1;
    this->home_left = steps;
  }
}

void NeuhausDualLight::Track::step(int steps) {
  this->now = std::max(0, std::min(steps, this->now + this->direction()));
  if (this->home_left > 0 && --this->home_left == 0) {
    this->now = this->home_dir > 0 ? steps : 0;
    this->synced = true;
    this->lost = false;
  }
}

void NeuhausDualLight::Track::follow(int change, int steps) {
  this->now = std::max(0, std::min(steps, this->now + change));
}

// ---- Entities ----

light::LightTraits NeuhausPartLight::get_traits() {
  auto traits = light::LightTraits();
  traits.set_supported_color_modes({light::ColorMode::COLOR_TEMPERATURE});
  traits.set_min_mireds(this->parent_->cold_);
  traits.set_max_mireds(this->parent_->warm_);
  return traits;
}

NeuhausPartLight::Shown NeuhausPartLight::read_() const {
  const auto &values = this->state_->remote_values;
  const int steps = this->parent_->steps_;
  const float cold = this->parent_->cold_, warm = this->parent_->warm_;
  auto clamp = [steps](long value) { return (int) std::max(0L, std::min((long) steps, value)); };
  return {values.is_on(), clamp(lroundf((values.get_brightness() - 0.01f) / 0.99f * steps)),
          clamp(lroundf((values.get_color_temperature() - cold) / (warm - cold) * steps))};
}

void NeuhausPartLight::write_state(light::LightState *state) {
  const Shown wanted = this->read_();
  if (this->first_state_) {
    this->first_state_ = false;
    this->own_update_ = false;
    this->shown_ = wanted;
    this->parent_->restored_();
    return;
  }
  // During a transition ESPHome repeats the same command in every loop
  const bool continued = this->in_transition_ && wanted == this->shown_;
  this->in_transition_ = state->is_transformer_active();
  const bool own = this->own_update_ && wanted == this->shown_;
  this->own_update_ = false;
  if (own || continued)
    return;
  this->parent_->command_(this->part_, wanted);
}

void NeuhausPartLight::publish_(const Shown &shown) {
  this->shown_ = shown;
  this->own_update_ = true;
  auto call = this->state_->make_call();
  call.set_state(shown.on);
  if (shown.on) {
    const float cold = this->parent_->cold_, warm = this->parent_->warm_;
    call.set_brightness(std::min(1.0f, 0.01f + 0.99f * shown.level / this->parent_->steps_));
    call.set_color_temperature(cold + (warm - cold) * shown.color / this->parent_->steps_);
  }
  call.set_transition_length(0);
  call.perform();
}

// ---- Lamp ----

void NeuhausDualLight::set_range(int steps, float cold_mireds, float warm_mireds) {
  this->set_parent(this, MAIN);
  this->steps_ = steps;
  this->cold_ = cold_mireds;
  this->warm_ = warm_mireds;
}

void NeuhausDualLight::set_remote(Remote *remote) {
  this->remote_ = remote;
  remote->add_on_step_callback([this](const std::string &key) { this->key_heard_(key); });
}

// All three entities have their state from before the restart: take it over, send nothing
void NeuhausDualLight::restored_() {
  for (auto *light : this->lights_) {
    if (light->first_state_)
      return;
  }
  this->on_ = this->target_on_ = this->shown_.on;
  int lit = 0;
  for (int i : {LOWER, UPPER}) {
    const Shown &shown = this->lights_[i]->shown_;
    this->part_state_[i].level.now = this->part_state_[i].level.target = shown.level;
    this->part_state_[i].color.now = this->part_state_[i].color.target = shown.color;
    if (shown.on)
      lit |= 1 << i;
  }
  this->lit_ = this->target_lit_ = lit != 0 ? lit : BOTH_PARTS;
  this->lit_sure_ = true;  // never send at boot
  this->ready_ = this->report_ = true;
}

void NeuhausDualLight::set_values_(int part, const Shown &wanted, const Shown &old, bool repeated) {
  auto is_end = [this](int value) { return value == 0 || value == this->steps_; };
  Light &light = this->part_state_[part];
  if (wanted.level != old.level || (repeated && is_end(wanted.level)))
    light.level.go(wanted.level, this->steps_, repeated);
  if (wanted.color != old.color || (repeated && is_end(wanted.color)))
    light.color.go(wanted.color, this->steps_, repeated);
}

// Only notes what is wanted; loop() sends the keys
void NeuhausDualLight::command_(Part part, const Shown &wanted) {
  const Shown old = this->lights_[part]->shown_;
  // The same command again: the assumed state may be wrong, so send it again
  bool repeated = wanted == old;
  this->lights_[part]->shown_ = wanted;
  this->report_ = true;
  this->command_at_ = millis();
  if (!this->ready_)
    return;
  const int bit = 1 << part;

  if (!wanted.on) {
    const int rest = this->target_lit_ & ~bit;
    if (part != MAIN && this->target_on_ && rest != 0) {  // the other light stays on
      if (repeated)
        this->lit_sure_ = false;
      this->target_lit_ = rest;
      return;
    }
    this->target_on_ = false;
    this->send_power_ = true;
    return;
  }

  if (this->night_) {  // back to the values from before NIGHT, unless new ones were chosen
    this->night_ = repeated = false;
    this->leave_night_ = true;
    this->target_lit_ = this->before_night_lit_ | (part == MAIN ? 0 : bit);
    for (int i : {LOWER, UPPER}) {
      Light &light = this->part_state_[i];
      light.level.lost = light.color.lost = true;
      light.level.go(this->before_night_[i].level.now, this->steps_, false);
      light.color.go(this->before_night_[i].color.now, this->steps_, false);
    }
    if (!this->target_on_)
      this->send_power_ = true;
    this->target_on_ = true;
  } else if (!this->target_on_) {
    this->target_on_ = this->send_power_ = true;
    this->target_lit_ = part == MAIN ? BOTH_PARTS : bit;
    this->lit_sure_ = false;  // the lamp comes on as it was: always say what should be lit
  } else {
    if (repeated) {
      this->send_power_ = true;
      this->lit_sure_ = false;
    }
    if (part != MAIN)
      this->target_lit_ |= bit;
  }
  for (int i : {LOWER, UPPER}) {
    if (part == i || (part == MAIN && (this->target_lit_ & (1 << i)) != 0))
      this->set_values_(i, wanted, old, repeated);
  }
}

// Sends at most one key per pass, so a new target takes over at once
void NeuhausDualLight::loop() {
  if (this->report_) {
    this->report_ = false;
    this->report_all_();
  }
  if (!this->ready_ || millis() - this->pause_at_ < this->pause_ms_)
    return;
  this->pause_ms_ = 0;

  if (this->send_power_) {
    this->send_power_ = false;
    this->on_ = this->target_on_;
    this->focus_ = BOTH_PARTS;
    this->send_(this->on_ ? "ON" : "OFF", KEY_MS);
    return;
  }
  if (!this->on_)
    return;
  if (this->leave_night_) {  // only BOTH ends the night light
    this->leave_night_ = false;
    this->lit_ = BOTH_PARTS;
    this->lit_sure_ = true;
    this->focus_ = BOTH_PARTS;
    this->send_("BOTH", KEY_MS);
    return;
  }
  if (this->lit_ != this->target_lit_ || !this->lit_sure_) {
    this->lit_ = this->target_lit_;
    this->lit_sure_ = true;
    this->focus_ = BOTH_PARTS;
    this->send_(this->lit_ == BOTH_PARTS ? "BOTH" : this->lit_ == 1 << UPPER ? "UP_LIGHT" : "DOWN_LIGHT", KEY_MS);
    return;
  }
  this->step_();
}

// One brightness or color step, or a key that is needed before it. False if everything is reached.
bool NeuhausDualLight::step_() {
  auto send_step = [this](bool level, int direction) {
    if (level) {
      this->send_(direction > 0 ? "PLUS" : "MINUS", STEP_MS);
    } else {
      this->send_(direction > 0 ? "WARMER" : "COLDER", STEP_MS);
    }
  };
  Light &lower = this->part_state_[LOWER], &upper = this->part_state_[UPPER];

  if (this->lit_ == BOTH_PARTS) {  // steps that both lights need
    for (bool level : {true, false}) {
      Track &a = level ? lower.level : lower.color, &b = level ? upper.level : upper.color;
      const int direction = a.direction();
      if (direction == 0 || direction != b.direction())
        continue;
      if (this->focus_ != BOTH_PARTS) {
        this->focus_ = BOTH_PARTS;
        this->send_("BOTH", KEY_MS);
        return true;
      }
      a.step(this->steps_);
      b.step(this->steps_);
      send_step(level, direction);
      return true;
    }
  }

  auto has_work = [this](int i) {
    const Light &light = this->part_state_[i];
    return (this->lit_ & (1 << i)) != 0 && (light.level.direction() != 0 || light.color.direction() != 0);
  };
  int part = this->focus_ != BOTH_PARTS && has_work(this->focus_) ? this->focus_ : LOWER;
  if (!has_work(part))
    part = UPPER;
  if (!has_work(part))
    return false;

  if (this->lit_ == BOTH_PARTS) {
    // The age counts from the first SELECT: it is not known whether other keys keep the choice alive
    const bool fresh = this->own_focus_ && millis() - this->focus_at_ < this->select_ms_;
    if (this->focus_ != BOTH_PARTS && !(fresh && (this->focus_ == part || this->focus_ == LOWER))) {
      this->focus_ = BOTH_PARTS;
      this->send_("BOTH", KEY_MS);
      return true;
    }
    // The lamp blinks at every SELECT, so choose once per change and keep the choice afterwards
    if (this->focus_ == BOTH_PARTS && millis() - this->command_at_ < SETTLE_MS)
      return false;
    if (this->focus_ != part) {  // the first SELECT chooses the lower light, the next one the upper light
      if (this->focus_ == BOTH_PARTS)
        this->focus_at_ = millis();
      this->focus_ = this->focus_ == BOTH_PARTS ? LOWER : UPPER;
      this->own_focus_ = true;
      this->send_("SELECT", STEP_MS);
      this->pause_at_ = millis();
      this->pause_ms_ = SELECT_GAP_MS;
      return true;
    }
  }
  Light &light = this->part_state_[part];
  const bool level = light.level.direction() != 0;
  Track &track = level ? light.level : light.color;
  const int direction = track.direction();
  track.step(this->steps_);
  send_step(level, direction);
  return true;
}

// A key of the original remote (once per step while held) or neuhaus_remote.press: only follow, send nothing
void NeuhausDualLight::key_heard_(const std::string &key) {
  if (!this->ready_)
    return;
  if (key == "ON" || key == "OFF") {
    this->on_ = key == "ON";
    this->focus_ = BOTH_PARTS;
  } else if (key == "NIGHT") {
    if (!this->night_) {
      this->before_night_lit_ = this->lit_;
      for (int i : {LOWER, UPPER})
        this->before_night_[i] = this->part_state_[i];
    }
    this->on_ = this->night_ = true;
    this->lit_ = 1 << UPPER;
    this->focus_ = BOTH_PARTS;
    this->part_state_[UPPER].level.now = 0;
    this->part_state_[UPPER].color.now = this->steps_;
  } else if (!this->on_) {
    return;
  } else if (key == "UP_LIGHT" || key == "DOWN_LIGHT" || key == "BOTH") {
    this->lit_ = key == "BOTH" ? BOTH_PARTS : key == "UP_LIGHT" ? 1 << UPPER : 1 << LOWER;
    this->lit_sure_ = true;
    this->focus_ = BOTH_PARTS;
    this->night_ = false;
  } else if (key == "SELECT") {
    if (this->lit_ != BOTH_PARTS)
      return;
    const bool fresh = this->focus_ != BOTH_PARTS && millis() - this->focus_at_ < HEARD_SELECT_MS;
    this->focus_ = fresh && this->focus_ == LOWER ? UPPER : LOWER;
    this->focus_at_ = millis();
    this->own_focus_ = false;
  } else {
    const bool level = key == "PLUS" || key == "MINUS";
    if (!level && key != "WARMER" && key != "COLDER")
      return;
    if (this->focus_ != BOTH_PARTS && millis() - this->focus_at_ >= HEARD_SELECT_MS)
      this->focus_ = BOTH_PARTS;
    const int change = key == "PLUS" || key == "WARMER" ? 1 : -1;
    for (int i : {LOWER, UPPER}) {
      if ((this->lit_ & (1 << i)) == 0 || (this->focus_ != BOTH_PARTS && this->focus_ != i))
        continue;
      Light &light = this->part_state_[i];
      (level ? light.level : light.color).follow(change, this->steps_);
    }
  }
  // The person at the remote decides: drop what was still to be sent
  this->target_on_ = this->on_;
  this->target_lit_ = this->lit_;
  this->send_power_ = this->leave_night_ = false;
  this->pause_ms_ = 0;
  for (auto &light : this->part_state_) {
    light.level.stop();
    light.color.stop();
  }
  this->report_ = true;
}

NeuhausPartLight::Shown NeuhausDualLight::wanted_shown_(Part part) const {
  const Light &lower = this->part_state_[LOWER], &upper = this->part_state_[UPPER];
  if (part != MAIN) {
    const Light &light = this->part_state_[part];
    return {this->target_on_ && (this->target_lit_ & (1 << part)) != 0, light.level.target, light.color.target};
  }
  if (this->target_lit_ == BOTH_PARTS) {  // the average
    return {this->target_on_, (lower.level.target + upper.level.target + 1) / 2,
            (lower.color.target + upper.color.target + 1) / 2};
  }
  const Light &light = this->target_lit_ == 1 << UPPER ? upper : lower;
  return {this->target_on_, light.level.target, light.color.target};
}

void NeuhausDualLight::report_all_() {
  if (!this->ready_)
    return;
  for (int i : {LOWER, UPPER, MAIN}) {
    const Shown shown = this->wanted_shown_((Part) i);
    if (!(shown == this->lights_[i]->shown_))
      this->lights_[i]->publish_(shown);
  }
}

}  // namespace neuhaus_remote
}  // namespace esphome
#endif
