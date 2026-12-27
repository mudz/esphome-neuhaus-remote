#pragma once
#define TEMPLATABLE_VALUE(type, name)

namespace esphome {
template<typename... Ts>
class Trigger {
 public:
  void trigger(const Ts &...) {}
};
template<typename... Ts>
class Action {
 public:
  virtual ~Action() = default;
  virtual void play(const Ts &...x) = 0;
};
}  // namespace esphome
