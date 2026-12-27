#pragma once
#include <functional>
#include <vector>

namespace esphome {
template<typename T>
class CallbackManager;
template<typename... Ts>
class CallbackManager<void(Ts...)> {
 public:
  void add(std::function<void(Ts...)> &&callback) { this->callbacks_.push_back(std::move(callback)); }
  void call(Ts... args) {
    for (auto &callback : this->callbacks_)
      callback(args...);
  }

 protected:
  std::vector<std::function<void(Ts...)>> callbacks_;
};
class HighFrequencyLoopRequester {};
}  // namespace esphome
