#pragma once
#include <vector>
#include "esphome/core/component.h"

namespace esphome {
namespace light {
enum class ColorMode { BRIGHTNESS, COLOR_TEMPERATURE };
class LightTraits {
 public:
  void set_supported_color_modes(const std::vector<ColorMode> &modes) { this->modes = modes; }
  void set_min_mireds(float) {}
  void set_max_mireds(float) {}
  std::vector<ColorMode> modes;
};
class LightState;
class LightOutput {
 public:
  virtual ~LightOutput() = default;
  virtual LightTraits get_traits() = 0;
  virtual void setup_state(LightState *state) {}
  virtual void write_state(LightState *state) = 0;
};
}  // namespace light
}  // namespace esphome
