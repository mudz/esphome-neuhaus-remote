#pragma once
#include "esphome/core/defines.h"
#ifdef USE_LIGHT
#include <string>
#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "neuhaus_remote.h"

namespace esphome {
namespace neuhaus_remote {

// A lamp with an upper and a lower light that are switched, dimmed and colored separately. Three light entities share
// one lamp: MAIN (everything), UPPER and LOWER. Keys used: UP_LIGHT, DOWN_LIGHT and BOTH choose what is lit. While both
// are lit, SELECT chooses what the step keys change: lower, upper, lower ... The lamp forgets that choice after a few
// seconds, and BOTH resets it at once.
enum Part { LOWER = 0, UPPER = 1, MAIN = 2 };

class NeuhausDualLight;

class NeuhausPartLight : public light::LightOutput {
 public:
  void set_parent(NeuhausDualLight *parent, Part part) {
    this->parent_ = parent;
    this->part_ = part;
  }
  light::LightTraits get_traits() override;
  void setup_state(light::LightState *state) override { this->state_ = state; }
  void write_state(light::LightState *state) override;

 protected:
  friend class NeuhausDualLight;
  struct Shown {
    bool on;
    int level, color;
    bool operator==(const Shown &o) const {
      return this->on == o.on && (!this->on || (this->level == o.level && this->color == o.color));
    }
  };
  Shown read_() const;
  void publish_(const Shown &shown);

  NeuhausDualLight *parent_{nullptr};
  Part part_{MAIN};
  light::LightState *state_{nullptr};
  Shown shown_{false, 0, 0};  // what the entity shows, as steps
  bool own_update_{false};    // the next write_state() is our own report
  bool first_state_{true};    // the state restored at boot is taken over, not sent
  bool in_transition_{false};
};

class NeuhausDualLight : public NeuhausPartLight, public Component {
 public:
  void set_range(int steps, float cold_mireds, float warm_mireds);
  void set_select_timeout(uint32_t ms) { this->select_ms_ = ms; }
  void set_part(Part part, NeuhausPartLight *light) {
    this->lights_[part] = light;
    light->set_parent(this, part);
  }
  void set_remote(Remote *remote);
  void loop() override;

 protected:
  friend class NeuhausPartLight;
  static const int BOTH_PARTS = 3;  // bit LOWER + bit UPPER

  // One value (brightness or color) of one light, counted in steps
  struct Track {
    int now{0}, target{0};
    int home_left{0}, home_dir{0};  // steps toward an end of the range, the only positions that are certain
    bool synced{false};             // an end was reached since boot
    bool lost{false};               // the position is unknown
    int direction() const {
      if (this->home_left > 0)
        return this->home_dir;
      return (this->target > this->now) - (this->target < this->now);
    }
    void go(int value, int steps, bool repeated);
    void step(int steps);
    void follow(int change, int steps);
    void stop() {
      this->target = this->now;
      this->home_left = 0;
    }
  };
  struct Light {
    Track level, color;
  };

  void command_(Part part, const NeuhausPartLight::Shown &wanted);
  void set_values_(int part, const Shown &wanted, const Shown &old, bool repeated);
  void restored_();
  void key_heard_(const std::string &key);
  Shown wanted_shown_(Part part) const;
  void report_all_();
  bool step_();
  void send_(const char *key, uint32_t ms) { this->remote_->send(key, ms); }

  Remote *remote_{nullptr};
  NeuhausPartLight *lights_[3]{nullptr, nullptr, this};
  int steps_{0};
  float cold_{0}, warm_{0};
  uint32_t select_ms_{2000};

  Light part_state_[2], before_night_[2];
  int lit_{BOTH_PARTS}, target_lit_{BOTH_PARTS}, before_night_lit_{BOTH_PARTS};  // kept while the lamp is off
  bool lit_sure_{false};                                                         // false: send the key again
  bool on_{false}, target_on_{false}, send_power_{false};
  bool night_{false}, leave_night_{false};
  bool ready_{false}, report_{false};
  int focus_{BOTH_PARTS};  // what the step keys change: LOWER, UPPER or BOTH_PARTS
  bool own_focus_{false};  // chosen by us, not on the original remote
  uint32_t focus_at_{0}, command_at_{0};
  uint32_t pause_at_{0}, pause_ms_{0};
};

}  // namespace neuhaus_remote
}  // namespace esphome
#endif
