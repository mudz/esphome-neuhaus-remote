#pragma once
#include "esphome/core/defines.h"
#ifdef USE_LIGHT
#include <string>
#include <vector>
#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "neuhaus_remote.h"

namespace esphome {
namespace neuhaus_remote {

// The lamp only knows relative steps and reports nothing. This class counts brightness (0 .. steps) and color
// (0 = cold .. steps = warm) and sends the keys that lead from the current to the requested values.
class NeuhausLight : public light::LightOutput, public Component {
 public:
  void set_range(int steps, float cold_mireds, float warm_mireds);
  void add_color_key(const std::string &key, float mireds) {
    this->color_keys_.push_back({key, this->to_color_(mireds)});
  }
  void set_night_exit(const std::string &key) { this->night_exit_ = key; }
  void set_remote(Remote *remote);

  light::LightTraits get_traits() override;
  void setup_state(light::LightState *state) override { this->state_ = state; }
  void write_state(light::LightState *state) override;
  void loop() override;

 protected:
  struct Values {
    int level;
    int color;
  };
  struct ColorKey {
    std::string key;
    int color;
  };

  void key_heard_(const std::string &key);
  void publish_(bool on, const Values &values);
  bool has_color_() const { return this->remote_->has_key("WARMER"); }
  int clamp_(int value) const;
  int to_color_(float mireds) const;
  const ColorKey *nearest_color_key_(int color) const;

  Remote *remote_{nullptr};
  light::LightState *state_{nullptr};
  std::string night_exit_;
  std::vector<ColorKey> color_keys_;
  int steps_{0};
  float cold_{0}, warm_{0};

  bool on_{false}, target_on_{false};
  Values now_{}, target_{};
  bool requested_on_{false};
  Values requested_{};  // the last command as it came in, to recognize the repeated calls of a transition
  Values before_night_{};
  int extra_level_{0}, extra_color_{0};             // steps beyond the end of the range, to remove any drift
  bool level_synced_{false}, color_synced_{false};  // unknown after boot, until an end of the range was reached
  bool first_state_{true};                          // the state restored at boot is taken over, not sent
  bool own_update_{false};                          // the next write_state() is our own report
  bool in_transition_{false};
  bool send_power_{false}, report_{false};
  bool night_{false}, leave_night_{false};
};

}  // namespace neuhaus_remote
}  // namespace esphome
#endif
