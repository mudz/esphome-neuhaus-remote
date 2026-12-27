#pragma once
#include <cstdint>
#include "light_output.h"

namespace esphome {
namespace light {
struct LightValues {
  bool on{false};
  float brightness{1}, mireds{0};
  bool is_on() const { return this->on; }
  float get_brightness() const { return this->brightness; }
  float get_color_temperature() const { return this->mireds; }
};
// Like ESPHome: a call changes remote_values at once, write_state() follows in the next loop
class LightState {
 public:
  struct Call {
    LightState *state;
    LightValues values;
    void set_state(bool on) { this->values.on = on; }
    void set_brightness(float brightness) { this->values.brightness = brightness; }
    void set_color_temperature(float mireds) { this->values.mireds = mireds; }
    void set_transition_length(uint32_t loops) { this->transition = loops; }
    uint32_t transition{0};
    void perform() {
      this->state->remote_values = this->values;
      this->state->pending = true;
      this->state->transition_ = this->transition;
    }
  };
  explicit LightState(LightOutput *output) : output_(output) { output->setup_state(this); }
  Call make_call() { return {this, this->remote_values}; }
  bool is_transformer_active() const { return this->transition_ > 0; }
  void loop() {
    if (this->transition_ > 0) {  // write_state() in every loop, also once after the end
      this->transition_--;
      this->pending = true;
    }
    if (this->pending) {
      this->pending = false;
      this->output_->write_state(this);
    }
  }
  LightValues remote_values;
  bool pending{false};

 protected:
  LightOutput *output_;
  uint32_t transition_{0};
};
}  // namespace light
}  // namespace esphome
